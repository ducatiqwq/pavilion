#!/usr/bin/env python3
"""
Prepare downloaded PBRT-v4 textures (PNG, JPEG, EXR) into fast, lossless,
zero-dependency binary PFM cache files under assets/cache/, so our pure-C++17
path tracer loads every texture with zero external C++ image dependencies.

Also generates:
  - assets/cache/barcelona-pavilion/textures/sky_warm.pfm
      Warm golden-hour low-angle HDR environment map (equal-area octahedral)
      derived from sky.exr for our custom warm-lighting pavilion view.
  - assets/cache/barcelona-pavilion/textures/sky_latlong.pfm
      Equirectangular (2:1 lat-long) projection of sky.exr for testing
      lat-long solid-angle sin(theta) importance sampling alongside octahedral.
  - assets/cache/barcelona-pavilion/textures/water_normal.pfm
      Tangent-space ripple normal map derived from water-raindrop.png + waves.
"""
import struct
import zlib
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS_DIR = ROOT / "assets"
CACHE_DIR = ASSETS_DIR / "cache"


def srgb_to_linear(c: np.ndarray) -> np.ndarray:
    return np.where(c <= 0.04045, c / 12.92, np.power(np.maximum((c + 0.055) / 1.055, 0.0), 2.4))


def write_pfm_rgb(path: Path, rgb: np.ndarray):
    path.parent.mkdir(parents=True, exist_ok=True)
    h, w, c = rgb.shape
    assert c == 3
    flipped = np.ascontiguousarray(rgb[::-1, :, :], dtype="<f4")
    with open(path, "wb") as f:
        f.write(f"PF\n{w} {h}\n-1.0\n".encode("ascii"))
        f.write(flipped.tobytes())


def write_pfm_gray(path: Path, gray: np.ndarray):
    path.parent.mkdir(parents=True, exist_ok=True)
    h, w = gray.shape
    flipped = np.ascontiguousarray(gray[::-1, :], dtype="<f4")
    with open(path, "wb") as f:
        f.write(f"Pf\n{w} {h}\n-1.0\n".encode("ascii"))
        f.write(flipped.tobytes())


def read_exr_zip_half(path: Path) -> np.ndarray:
    """Pure-Python OpenEXR ZIP/ZIPS/NONE HALF/FLOAT scanline decoder."""
    data = path.read_bytes()
    if data[:4] != b"\x76\x2f\x31\x01":
        raise RuntimeError(f"Not a valid OpenEXR file: {path}")
    pos = 8
    attrs = {}
    while data[pos] != 0:
        end = data.index(b"\x00", pos)
        name = data[pos:end].decode("ascii")
        pos = end + 1
        end = data.index(b"\x00", pos)
        atype = data[pos:end].decode("ascii")
        pos = end + 1
        size = struct.unpack_from("<I", data, pos)[0]
        pos += 4
        val = data[pos : pos + size]
        pos += size
        attrs[name] = (atype, val)
    pos += 1

    ch_data = attrs["channels"][1]
    cpos = 0
    channels = []
    while ch_data[cpos] != 0:
        end = ch_data.index(b"\x00", cpos)
        cname = ch_data[cpos:end].decode("ascii")
        cpos = end + 1
        ptype = struct.unpack_from("<i", ch_data, cpos)[0]
        cpos += 16
        channels.append((cname, ptype))

    x0, y0, x1, y1 = struct.unpack("<iiii", attrs["dataWindow"][1])
    w, h = x1 - x0 + 1, y1 - y0 + 1
    comp = attrs["compression"][1][0]
    lines_per_block = 16 if comp == 3 else 1
    nblocks = (h + lines_per_block - 1) // lines_per_block
    offsets = struct.unpack_from(f"<{nblocks}Q", data, pos)

    img = {c[0]: np.zeros((h, w), dtype=np.float32) for c in channels}
    for off in offsets:
        y_start, psize = struct.unpack_from("<ii", data, off)
        raw = data[off + 8 : off + 8 + psize]
        if comp in (2, 3):
            raw = zlib.decompress(raw)
            arr = np.frombuffer(raw, dtype=np.uint8)
            # Vectorized OpenEXR horizontal predictor inverse:
            # t[0] = arr[0]; t[i] = (t[i-1] + arr[i] - 128) mod 256
            delta = arr.astype(np.int32)
            delta[1:] -= 128
            t = (np.cumsum(delta) & 0xFF).astype(np.uint8)
            half = (len(t) + 1) // 2
            out = np.empty_like(t)
            out[0::2] = t[:half]
            out[1::2] = t[half:]
            raw = out.tobytes()

        nlines = min(lines_per_block, y1 - y_start + 1)
        # Assume uniform HALF (ptype==1) or FLOAT (ptype==2) across channels
        dtype = "<f2" if channels[0][1] == 1 else "<f4"
        buf = np.frombuffer(raw, dtype=dtype).reshape(nlines, len(channels), w)
        for ci, (cname, _) in enumerate(channels):
            img[cname][y_start - y0 : y_start - y0 + nlines, :] = buf[:, ci, :].astype(np.float32)

    rgb = np.stack([img["R"], img["G"], img["B"]], axis=-1)
    rgb = np.nan_to_num(rgb, nan=0.0, posinf=0.0, neginf=0.0)
    return np.maximum(rgb, 0.0).astype(np.float32)


def equal_area_square_to_sphere(u: np.ndarray, v: np.ndarray):
    """PBRT-v4 EqualAreaSquareToSphere (Clarberg 2008): maps [0,1]^2 -> unit (x,y,z)."""
    su = 2.0 * u - 1.0
    sv = 2.0 * v - 1.0
    au = np.abs(su)
    av = np.abs(sv)
    sd = 1.0 - (au + av)
    d = 1.0 - np.abs(sd)
    r = 1.0 - d
    # phi in [0, pi/2]
    phi = np.where(r == 0.0, 1.0, (av - au) / np.where(r == 0.0, 1.0, r) + 1.0) * (np.pi / 4.0)
    z = np.copysign(1.0 - r * r, sd)
    cos_phi = np.copysign(np.cos(phi), su)
    sin_phi = np.copysign(np.sin(phi), sv)
    fac = r * np.sqrt(np.maximum(2.0 - r * r, 0.0))
    return cos_phi * fac, sin_phi * fac, z


def equal_area_sphere_to_square(x: np.ndarray, y: np.ndarray, z: np.ndarray):
    """PBRT-v4 EqualAreaSphereToSquare: maps unit (x,y,z) -> [0,1]^2."""
    ax, ay, az = np.abs(x), np.abs(y), np.abs(z)
    r = np.sqrt(np.maximum(1.0 - az, 0.0))
    a = np.maximum(ax, ay)
    b = np.minimum(ax, ay)
    b = np.where(a == 0.0, 0.0, b / np.where(a == 0.0, 1.0, a))
    # atan(b) * 2 / pi
    phi = np.arctan(b) * (2.0 / np.pi)
    # Handle swap when ax < ay
    v = phi * r
    u = r - v
    swap = ax < ay
    u_s = np.where(swap, v, u)
    v_s = np.where(swap, u, v)
    # Fold lower hemisphere across diamond diagonal
    u_f = np.where(z < 0.0, 1.0 - v_s, u_s)
    v_f = np.where(z < 0.0, 1.0 - u_s, v_s)
    su = np.copysign(u_f, x)
    sv = np.copysign(v_f, y)
    return 0.5 * (su + 1.0), 0.5 * (sv + 1.0)


def sample_bilinear(img: np.ndarray, u: np.ndarray, v: np.ndarray) -> np.ndarray:
    h, w, _ = img.shape
    fx = np.clip(u * w - 0.5, 0.0, w - 1.0001)
    fy = np.clip(v * h - 0.5, 0.0, h - 1.0001)
    x0 = fx.astype(np.int32)
    y0 = fy.astype(np.int32)
    x1 = np.minimum(x0 + 1, w - 1)
    y1 = np.minimum(y0 + 1, h - 1)
    tx = (fx - x0)[:, :, None]
    ty = (fy - y0)[:, :, None]
    return (
        img[y0, x0] * (1 - tx) * (1 - ty)
        + img[y0, x1] * tx * (1 - ty)
        + img[y1, x0] * (1 - tx) * ty
        + img[y1, x1] * tx * ty
    )


def build_warm_sky_and_latlong(sky_rgb: np.ndarray, warm_dst: Path, latlong_dst: Path):
    """Build:
    1) sky_warm.pfm: golden-hour low-angle equal-area octahedral HDR sky
       (rotates sun closer to horizon and applies Rayleigh/Mie warm golden tint).
    2) sky_latlong.pfm: 2048x1024 equirectangular lat-long version of sky.exr.
    """
    h, w, _ = sky_rgb.shape
    # Notice PBRT-v4 stores octahedral image with v=0 at top row (y=0) or bottom row:
    # In sky_preview.png, sun is near bottom of diamond (row ~ 0.85*h, col ~ 0.5*w).
    # In EqualAreaSquareToSphere, (u=0.5, v=0.85) -> su=0, sv=+0.7 -> y > 0, z > 0.
    # Let's check: tilting around X-axis lowers the sun in the +y,+z quadrant toward z -> 0!
    u_grid = (np.arange(w, dtype=np.float32) + 0.5) / w
    v_grid = (np.arange(h, dtype=np.float32) + 0.5) / h
    U, V = np.meshgrid(u_grid, v_grid)
    dx, dy, dz = equal_area_square_to_sphere(U, V)

    # Rotate direction by +20 deg around X-axis (so to sample where original sun was, inverse rotate -20 deg)
    # and +25 deg around Z-axis for dramatic raking side-light across the pavilion!
    ang_x = np.deg2rad(-22.0)
    ang_z = np.deg2rad(20.0)
    # Inverse azimuth rotation around Z
    cz, sz = np.cos(-ang_z), np.sin(-ang_z)
    rx = cz * dx - sz * dy
    ry = sz * dx + cz * dy
    rz = dz
    # Inverse tilt around X (tilts original higher sun down toward horizon!)
    cx, sx = np.cos(-ang_x), np.sin(-ang_x)
    sx2 = rx
    sy2 = cx * ry - sx * rz
    sz2 = sx * ry + cx * rz

    # Keep lower hemisphere black (ground)
    su, sv = equal_area_sphere_to_square(sx2, sy2, np.maximum(sz2, 0.0001))
    sampled = sample_bilinear(sky_rgb, su, sv)
    # Zero out lower hemisphere (dz < 0) cleanly
    sampled = np.where(dz[:, :, None] >= 0.0, sampled, 0.0)

    # Apply physically-motivated golden hour atmosphere tint based on elevation dz = sin(elev)
    elev = np.clip(dz, 0.0, 1.0)[:, :, None]
    horizon_glow = np.exp(-((elev / 0.25) ** 2))
    lum = (0.2126 * sampled[:, :, 0] + 0.7152 * sampled[:, :, 1] + 0.0722 * sampled[:, :, 2])[:, :, None]
    sun_mask = np.clip((lum - 5.0) / 30.0, 0.0, 1.0)

    sky_tint = (
        np.array([1.35, 0.72, 0.34], dtype=np.float32) * horizon_glow
        + np.array([0.48, 0.52, 0.78], dtype=np.float32) * (1.0 - horizon_glow)
    )
    warm = sampled * sky_tint * 1.15
    # Warm golden sun disk
    warm = warm * (1.0 - sun_mask) + sampled * np.array([1.75, 0.92, 0.36], dtype=np.float32) * sun_mask
    # Add soft warm horizon haze glow
    warm = np.where(dz[:, :, None] >= 0.0, warm + horizon_glow * np.array([0.14, 0.06, 0.02], dtype=np.float32), 0.0)
    write_pfm_rgb(warm_dst, np.maximum(warm, 0.0).astype(np.float32))

    # 2) Equirectangular lat-long 2048x1024 projection of sky.exr
    lw, lh = 2048, 1024
    lu = (np.arange(lw, dtype=np.float32) + 0.5) / lw
    lv = (np.arange(lh, dtype=np.float32) + 0.5) / lh
    LU, LV = np.meshgrid(lu, lv)
    theta = LV * np.pi          # 0 at zenith (+z), pi at nadir (-z)
    phi = LU * 2.0 * np.pi      # [0, 2pi)
    lx = np.sin(theta) * np.cos(phi)
    ly = np.sin(theta) * np.sin(phi)
    lz = np.cos(theta)
    eu, ev = equal_area_sphere_to_square(lx, ly, lz)
    latlong = sample_bilinear(sky_rgb, eu, ev)
    write_pfm_rgb(latlong_dst, np.maximum(latlong, 0.0).astype(np.float32))


def convert_ldr(src: Path, dst_rgb: Path, dst_alpha: Path, dst_raw: Path):
    im = Image.open(src)
    has_alpha = im.mode in ("RGBA", "LA") or ("transparency" in im.info)
    rgba = im.convert("RGBA")
    arr = np.asarray(rgba, dtype=np.float32) / 255.0
    rgb_srgb = arr[:, :, :3]
    rgb_lin = srgb_to_linear(rgb_srgb).astype(np.float32)
    write_pfm_rgb(dst_rgb, rgb_lin)

    gray_raw = (0.299 * rgb_srgb[:, :, 0] + 0.587 * rgb_srgb[:, :, 1] + 0.114 * rgb_srgb[:, :, 2]).astype(np.float32)
    write_pfm_gray(dst_raw, gray_raw)

    if has_alpha:
        write_pfm_gray(dst_alpha, arr[:, :, 3].astype(np.float32))


def build_water_normal_map(height_src: Path, dst: Path):
    im = Image.open(height_src).convert("L")
    h_arr = np.asarray(im, dtype=np.float32) / 255.0
    h_arr = cv2.GaussianBlur(h_arr, (5, 5), 1.0)
    H, W = h_arr.shape
    u = np.linspace(0, 2 * np.pi, W, endpoint=False, dtype=np.float32)[None, :]
    v = np.linspace(0, 2 * np.pi, H, endpoint=False, dtype=np.float32)[:, None]
    ripples = (
        0.22 * np.sin(3 * u + 2 * v)
        + 0.14 * np.sin(5 * u - 4 * v + 1.1)
        + 0.09 * np.cos(7 * u + 6 * v + 2.3)
        + 0.06 * np.sin(11 * u - 9 * v + 0.5)
    )
    combined = 0.55 * h_arr + 0.45 * (0.5 + ripples)
    dh_du = (np.roll(combined, -1, axis=1) - np.roll(combined, 1, axis=1)) * 0.5
    dh_dv = (np.roll(combined, -1, axis=0) - np.roll(combined, 1, axis=0)) * 0.5
    strength = 3.2
    nx = -dh_du * strength
    ny = -dh_dv * strength
    nz = np.ones_like(combined)
    norm = np.sqrt(nx * nx + ny * ny + nz * nz) + 1e-8
    normal_01 = np.stack([nx / norm * 0.5 + 0.5, ny / norm * 0.5 + 0.5, nz / norm * 0.5 + 0.5], axis=-1)
    write_pfm_rgb(dst, normal_01.astype(np.float32))


def main():
    tex_exts = {".png", ".jpg", ".jpeg", ".exr"}
    files = sorted(
        p for p in ASSETS_DIR.rglob("*")
        if p.is_file() and p.suffix.lower() in tex_exts and "cache" not in p.parts
    )
    print(f"Converting {len(files)} texture files to binary PFM cache...")
    sky_rgb = None
    for src in files:
        rel = src.relative_to(ASSETS_DIR)
        stem = CACHE_DIR / rel.with_suffix("")
        dst_rgb = Path(str(stem) + ".pfm")
        dst_alpha = Path(str(stem) + ".alpha.pfm")
        dst_raw = Path(str(stem) + ".raw.pfm")
        if src.suffix.lower() == ".exr":
            rgb = read_exr_zip_half(src)
            write_pfm_rgb(dst_rgb, rgb)
            if src.name == "sky.exr":
                sky_rgb = rgb
            print(f"  EXR -> {dst_rgb.relative_to(ROOT)} ({rgb.shape[1]}x{rgb.shape[0]}, max={rgb.max():.1f})")
        else:
            convert_ldr(src, dst_rgb, dst_alpha, dst_raw)
            alpha_tag = " +alpha" if dst_alpha.exists() else ""
            print(f"  LDR -> {dst_rgb.relative_to(ROOT)}{alpha_tag}")

    if sky_rgb is not None:
        warm_dst = CACHE_DIR / "barcelona-pavilion" / "textures" / "sky_warm.pfm"
        latlong_dst = CACHE_DIR / "barcelona-pavilion" / "textures" / "sky_latlong.pfm"
        build_warm_sky_and_latlong(sky_rgb, warm_dst, latlong_dst)
        print(f"  GEN -> {warm_dst.relative_to(ROOT)}")
        print(f"  GEN -> {latlong_dst.relative_to(ROOT)}")

    water_src = ASSETS_DIR / "barcelona-pavilion" / "textures" / "water-raindrop.png"
    if water_src.exists():
        water_n_dst = CACHE_DIR / "barcelona-pavilion" / "textures" / "water_normal.pfm"
        build_water_normal_map(water_src, water_n_dst)
        print(f"  GEN -> {water_n_dst.relative_to(ROOT)}")

    print("Asset preparation complete.")


if __name__ == "__main__":
    main()
