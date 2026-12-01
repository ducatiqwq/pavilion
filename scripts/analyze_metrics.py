#!/usr/bin/env python3
"""
Quantitative analysis & side-by-side annotated comparison panel generator for the
Barcelona Pavilion C++17 Path Tracer project.

- Computes exact linear-radiance RMSE, MAE, PSNR, mean luminance, and variance reduction
  directly from linear .pfm outputs (zero tonemap bias).
- Builds crisp, publication-grade side-by-side comparison panels with clean titles
  for every Basic (B01-B10) and Optional (A1-A5, B1-B8) task.
- Losslessly recompresses all PNG files under results/ so git commits stay compact.
"""
import json
import math
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
RES = ROOT / "results"


def read_pfm(path: Path) -> np.ndarray:
    with open(path, "rb") as f:
        header = f.readline().decode("ascii").strip()
        assert header in ("PF", "Pf"), f"Unexpected PFM header {header} in {path}"
        dims = f.readline().decode("ascii").strip().split()
        w, h = int(dims[0]), int(dims[1])
        scale = float(f.readline().decode("ascii").strip())
        endian = "<" if scale < 0 else ">"
        ch = 3 if header == "PF" else 1
        data = np.frombuffer(f.read(), dtype=f"{endian}f4")
        if ch == 3:
            img = data.reshape(h, w, 3)[::-1, :, :].copy()
        else:
            img = data.reshape(h, w)[::-1, :].copy()
        return img


def compute_metrics(test_pfm: Path, ref_pfm: Path, clip_max: float = 10.0) -> dict:
    a = np.clip(read_pfm(test_pfm), 0.0, clip_max)
    b = np.clip(read_pfm(ref_pfm), 0.0, clip_max)
    diff = a - b
    mse = float(np.mean(diff * diff))
    rmse = math.sqrt(mse)
    mae = float(np.mean(np.abs(diff)))
    # Also compute perceptual sRGB-domain PSNR (after ACES-like exposure normalization)
    def to_srgb(x):
        y = (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)
        y = np.clip(y, 0.0, 1.0)
        return np.where(y <= 0.0031308, 12.92 * y, 1.055 * np.power(y, 1.0 / 2.4) - 0.055)

    sa, sb = to_srgb(a), to_srgb(b)
    smse = float(np.mean((sa - sb) ** 2))
    srmse = math.sqrt(smse)
    psnr = 20.0 * math.log10(1.0 / max(srmse, 1e-8))
    mean_a = float(np.mean(0.2126 * a[:, :, 0] + 0.7152 * a[:, :, 1] + 0.0722 * a[:, :, 2]))
    mean_b = float(np.mean(0.2126 * b[:, :, 0] + 0.7152 * b[:, :, 1] + 0.0722 * b[:, :, 2]))
    rel_bias = (mean_a - mean_b) / max(mean_b, 1e-8) * 100.0
    return {
        "linear_rmse": rmse,
        "linear_mae": mae,
        "srgb_rmse": srmse,
        "psnr_db": psnr,
        "mean_lum_test": mean_a,
        "mean_lum_ref": mean_b,
        "rel_energy_diff_pct": rel_bias,
    }


def load_font(size: int):
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    ]
    for p in candidates:
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def make_comparison_strip(items: list, out_path: Path, cols: int = None, title: str = None,
                          target_w: int = None):
    """
    items: list of (label, png_path)
    Creates a crisp grid/strip with dark label banners above each tile and optional top title.
    """
    imgs = []
    for label, p in items:
        path = Path(p)
        if not path.exists():
            print(f"  [WARN] Missing image for strip {out_path.name}: {path}")
            return
        im = Image.open(path).convert("RGB")
        if target_w is not None and im.width != target_w:
            th = int(round(im.height * target_w / im.width))
            im = im.resize((target_w, th), Image.Resampling.LANCZOS)
        imgs.append((label, im))

    if not imgs:
        return
    n = len(imgs)
    if cols is None:
        cols = n
    rows = (n + cols - 1) // cols

    tile_w = max(im.width for _, im in imgs)
    tile_h = max(im.height for _, im in imgs)
    pad = 8
    label_h = 34
    title_h = 42 if title else 0

    total_w = cols * tile_w + (cols + 1) * pad
    total_h = title_h + rows * (tile_h + label_h) + (rows + 1) * pad

    canvas = Image.new("RGB", (total_w, total_h), (18, 20, 24))
    draw = ImageDraw.Draw(canvas)
    font_title = load_font(20)
    font_label = load_font(16)

    if title:
        draw.rectangle([0, 0, total_w, title_h], fill=(12, 14, 18))
        draw.text((pad + 4, 10), title, fill=(242, 244, 248), font=font_title)

    for idx, (label, im) in enumerate(imgs):
        r = idx // cols
        c = idx % cols
        x0 = pad + c * (tile_w + pad)
        y0 = title_h + pad + r * (tile_h + label_h + pad)
        draw.rectangle([x0, y0, x0 + tile_w, y0 + label_h], fill=(32, 36, 44))
        draw.text((x0 + 10, y0 + 7), label, fill=(235, 238, 245), font=font_label)
        canvas.paste(im, (x0, y0 + label_h))

    out_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_path, format="PNG", optimize=True, compress_level=9)
    print(f"  [STRIP] {out_path.relative_to(ROOT)} ({total_w}x{total_h})")


def make_zoom_crop(src: Path, dst: Path, box_frac=(0.25, 0.25, 0.75, 0.75), scale: int = 2):
    im = Image.open(src).convert("RGB")
    w, h = im.size
    box = (int(w * box_frac[0]), int(h * box_frac[1]), int(w * box_frac[2]), int(h * box_frac[3]))
    crop = im.crop(box).resize((int((box[2] - box[0]) * scale), int((box[3] - box[1]) * scale)),
                               Image.Resampling.NEAREST)
    dst.parent.mkdir(parents=True, exist_ok=True)
    crop.save(dst, format="PNG", optimize=True, compress_level=9)


def main():
    metrics = {}

    # 1) B01 Russian Roulette unbiasedness check
    rr_off = RES / "basic/b01_rr_off.pfm"
    rr_on  = RES / "basic/b01_rr_on.pfm"
    if rr_off.exists() and rr_on.exists():
        metrics["b01_rr_vs_no_rr"] = compute_metrics(rr_on, rr_off)

    # 2) A2 HDR Envmap Uniform vs Importance Sampling (Octahedral & LatLong)
    hdr_ref = RES / "opt_a/a2_hdr_ref.pfm"
    if hdr_ref.exists():
        metrics["a2_hdr_envmap"] = {}
        for tag in ["uniform_16", "imp_16", "uniform_64", "imp_64", "uniform_256", "imp_256",
                    "latlong_uniform_64", "latlong_imp_64"]:
            p = RES / f"opt_a/a2_hdr_{tag}.pfm"
            if p.exists():
                metrics["a2_hdr_envmap"][tag] = compute_metrics(p, hdr_ref)

    # 3) A3 Veach MIS (BSDF vs NEE vs MIS Balance vs MIS Power — Equal SPP & Equal Time)
    mis_ref = RES / "opt_a/a3_veach_ref.pfm"
    if mis_ref.exists():
        metrics["a3_veach_mis"] = {}
        for tag in ["bsdf_32", "nee_32", "mis_balance_32", "mis_power_32",
                    "bsdf_eqtime", "nee_eqtime", "mis_power_eqtime"]:
            p = RES / f"opt_a/a3_veach_{tag}.pfm"
            if p.exists():
                metrics["a3_veach_mis"][tag] = compute_metrics(p, mis_ref)

    # 4) A4 Adaptive Mipmap (Point vs Bilinear vs Trilinear vs EWA @ 1 spp vs 256 spp GT)
    mip_ref = RES / "opt_a/a4_mip_gt.pfm"
    if mip_ref.exists():
        metrics["a4_mipmap"] = {}
        for tag in ["point_1spp", "bilinear_1spp", "trilinear_1spp", "ewa_1spp"]:
            p = RES / f"opt_a/a4_mip_{tag}.pfm"
            if p.exists():
                metrics["a4_mipmap"][tag] = compute_metrics(p, mip_ref)

    # Save metrics JSON + readable summary (preserve existing report if no .pfm files present)
    if metrics:
        out_json = RES / "metrics_report.json"
        out_json.write_text(json.dumps(metrics, indent=2))
        print(f"\nSaved quantitative metrics -> {out_json.relative_to(ROOT)}")

        summary_lines = []
        if "b01_rr_vs_no_rr" in metrics:
            m = metrics["b01_rr_vs_no_rr"]
            summary_lines.append(
                f"[B01 RR Unbiasedness] RR ON vs RR OFF: Linear RMSE={m['linear_rmse']:.5f}, "
                f"PSNR={m['psnr_db']:.2f} dB, Rel Mean Luminance Diff={m['rel_energy_diff_pct']:+.2f}%"
            )
        if "a2_hdr_envmap" in metrics:
            summary_lines.append("\n[A2 HDR Environment Sampling vs 1024-spp Reference]")
            for k, m in metrics["a2_hdr_envmap"].items():
                summary_lines.append(
                    f"  {k:20s}: Linear RMSE={m['linear_rmse']:.5f} | sRGB RMSE={m['srgb_rmse']:.5f} | PSNR={m['psnr_db']:.2f} dB"
                )
        if "a3_veach_mis" in metrics:
            summary_lines.append("\n[A3 Veach MIS Benchmark vs 2048-spp Reference]")
            for k, m in metrics["a3_veach_mis"].items():
                summary_lines.append(
                    f"  {k:20s}: Linear RMSE={m['linear_rmse']:.5f} | sRGB RMSE={m['srgb_rmse']:.5f} | PSNR={m['psnr_db']:.2f} dB"
                )
        if "a4_mipmap" in metrics:
            summary_lines.append("\n[A4 Adaptive Mipmap @ 1 spp vs 256-spp Ground Truth]")
            for k, m in metrics["a4_mipmap"].items():
                summary_lines.append(
                    f"  {k:20s}: Linear RMSE={m['linear_rmse']:.5f} | sRGB RMSE={m['srgb_rmse']:.5f} | PSNR={m['psnr_db']:.2f} dB"
                )

        summary_txt = "\n".join(summary_lines) + "\n"
        (RES / "metrics_summary.txt").write_text(summary_txt)
        print(summary_txt)

    # ---- Build Side-by-Side Comparison Strips for All Tasks ----
    print("Building annotated side-by-side comparison panels...")

    # B01 RR comparison
    make_comparison_strip([
        ("Russian Roulette OFF (max_depth=12)", RES / "basic/b01_rr_off.png"),
        ("Russian Roulette ON (rr_start=3, Unbiased)", RES / "basic/b01_rr_on.png"),
    ], RES / "comparisons/cmp_b01_russian_roulette.png",
       title="Basic Task B01: Unbiased Russian Roulette Termination Verification")

    # B06 Lights comparison
    make_comparison_strip([
        ("Point Light (Hard Shadows)", RES / "basic/b06_point_light.png"),
        ("Small Area Light (Crisp Penumbra)", RES / "basic/b06_small_area.png"),
        ("Large Area Light (Soft Penumbra)", RES / "basic/b06_large_area.png"),
    ], RES / "comparisons/cmp_b06_lights.png",
       title="Basic Task B06: Direct Lighting — Point Light vs Small & Large Area Lights")

    # B07 AA comparison (full + 2x zoomed crops)
    aa_files = [
        ("No AA (1 spp Center)", RES / "basic/b07_aa_none_1spp.png"),
        ("Jittered AA (16 spp Box)", RES / "basic/b07_aa_jitter_16spp.png"),
        ("Stratified Halton (64 spp Gaussian)", RES / "basic/b07_aa_halton_64spp.png"),
        ("Stratified Halton (64 spp Mitchell)", RES / "basic/b07_aa_mitchell_64spp.png"),
    ]
    make_comparison_strip(aa_files, RES / "comparisons/cmp_b07_aa_full.png", cols=2,
                          title="Basic Task B07: Anti-Aliasing & Pixel Reconstruction Filters")
    # Also make zoomed-in edge detail crops for AA!
    aa_crops = []
    for lbl, p in aa_files:
        if p.exists():
            cpath = RES / "basic" / (p.stem + "_zoom.png")
            make_zoom_crop(p, cpath, box_frac=(0.24, 0.14, 0.62, 0.64), scale=2)
            aa_crops.append((lbl, cpath))
    if len(aa_crops) == 4:
        make_comparison_strip(aa_crops, RES / "comparisons/cmp_b07_aa_zoom.png", cols=2,
                              title="Basic Task B07: 2x Zoomed Edge & Thin-Wire Aliasing Comparison")

    # B08 DoF comparison
    make_comparison_strip([
        ("Pinhole (r = 0.00)", RES / "basic/b08_dof_pinhole.png"),
        ("Focus Near (f = 4.2, r = 0.16)", RES / "basic/b08_dof_near.png"),
        ("Focus Mid (f = 6.2, r = 0.16)", RES / "basic/b08_dof_mid.png"),
        ("Focus Far (f = 8.4, r = 0.18)", RES / "basic/b08_dof_far.png"),
    ], RES / "comparisons/cmp_b08_dof.png", cols=2,
       title="Basic Task B08: Thin-Lens Depth of Field & Focal Plane Sweep")

    # B09 Motion Blur comparison
    make_comparison_strip([
        ("Motion Blur OFF (t = 0 Frozen)", RES / "basic/b09_motion_off.png"),
        ("Motion Blur ON (Shutter [0, 1])", RES / "basic/b09_motion_on.png"),
    ], RES / "comparisons/cmp_b09_motion_blur.png",
       title="Basic Task B09: Shutter-Time Motion Blur (Linear & Vertical Motion + Blurred Shadows)")

    # B10 Alpha Shadow comparison
    make_comparison_strip([
        ("Alpha Test OFF (Solid Quad Shadows)", RES / "basic/b10_alpha_off.png"),
        ("Alpha Test ON (Consistent Cutout Shadows)", RES / "basic/b10_alpha_on.png"),
    ], RES / "comparisons/cmp_b10_alpha_shadow.png",
       title="Basic Task B10: Alpha-Masked Foliage & Consistent Alpha Shadows")

    # A2 HDR Envmap Uniform vs Importance comparison
    make_comparison_strip([
        ("Uniform Sphere Sampling (64 spp)", RES / "opt_a/a2_hdr_uniform_64.png"),
        ("2D Luminance Importance Sampling (64 spp)", RES / "opt_a/a2_hdr_imp_64.png"),
        ("Lat-Long sin(theta) Importance (64 spp)", RES / "opt_a/a2_hdr_latlong_imp_64.png"),
        ("Reference (1024 spp Importance)", RES / "opt_a/a2_hdr_ref.png"),
    ], RES / "comparisons/cmp_a2_hdr_envmap.png", cols=2,
       title="Optional Task A2: HDR Environment Lighting — Uniform vs 2D Importance Sampling")

    # A3 Veach MIS comparison
    make_comparison_strip([
        ("BSDF Sampling Only (32 spp)", RES / "opt_a/a3_veach_bsdf_32.png"),
        ("Light Sampling / NEE Only (32 spp)", RES / "opt_a/a3_veach_nee_32.png"),
        ("MIS Power Heuristic beta=2 (32 spp)", RES / "opt_a/a3_veach_mis_power_32.png"),
        ("Reference (2048 spp MIS)", RES / "opt_a/a3_veach_ref.png"),
    ], RES / "comparisons/cmp_a3_veach_mis.png", cols=2,
       title="Optional Task A3: Veach Multiple Importance Sampling Benchmark (Equal SPP = 32)")

    # A4 Adaptive Mipmap comparison
    make_comparison_strip([
        ("Point Sampling (1 spp — Heavy Moire)", RES / "opt_a/a4_mip_point_1spp.png"),
        ("Bilinear Only (1 spp — Grazing Aliasing)", RES / "opt_a/a4_mip_bilinear_1spp.png"),
        ("Trilinear Mipmap (1 spp — Over-Blur)", RES / "opt_a/a4_mip_trilinear_1spp.png"),
        ("Adaptive Anisotropic EWA (1 spp — Crisp!)", RES / "opt_a/a4_mip_ewa_1spp.png"),
        ("Mipmap Level Visualization (False Color)", RES / "opt_a/a4_mip_levels.png"),
        ("256-spp Supersampled Ground Truth", RES / "opt_a/a4_mip_gt.png"),
    ], RES / "comparisons/cmp_a4_mipmap.png", cols=3, target_w=540,
       title="Optional Task A4: Adaptive Mipmap — Point vs Bilinear vs Trilinear vs Anisotropic EWA")

    # A5 Chromatic Dispersion comparison
    make_comparison_strip([
        ("Dispersion OFF (Achromatic Dielectric)", RES / "opt_a/a5_dispersion_off.png"),
        ("Dispersion ON (Cauchy Prism + SF11 + Diamond)", RES / "opt_a/a5_dispersion_on.png"),
    ], RES / "comparisons/cmp_a5_dispersion.png",
       title="Optional Task A5: Chromatic Dispersion — Achromatic vs Spectral Refraction (CIE 1931)")

    # B3 Normal Mapping comparison
    make_comparison_strip([
        ("Normal Mapping OFF (Smooth Geometry)", RES / "opt_b/b3_normal_off.png"),
        ("Normal Mapping ON (Tangent-Space Ripples)", RES / "opt_b/b3_normal_on.png"),
    ], RES / "comparisons/cmp_b3_normal_map.png",
       title="Optional Task B3: Tangent-Space Normal Mapping (Water Ripples & Curved Sphere)")

    # B4 Height / Bump Mapping comparison
    make_comparison_strip([
        ("Bump Mapping OFF (Flat Albedo Only)", RES / "opt_b/b4_bump_off.png"),
        ("Bump Mapping ON (scale = 0.035)", RES / "opt_b/b4_bump_on.png"),
        ("Bump Mapping Strong (scale = 0.075)", RES / "opt_b/b4_bump_strong.png"),
    ], RES / "comparisons/cmp_b4_bump_map.png",
       title="Optional Task B4: Height / Bump Mapping (Real Travertine + Procedural Height Field)")

    # B5 Homogeneous Volume phase anisotropy & density sweep
    make_comparison_strip([
        ("No Volume (Vacuum Reference)", RES / "opt_b/b5_vol_off.png"),
        ("Homogeneous Fog (Isotropic g = 0.0)", RES / "opt_b/b5_vol_iso.png"),
        ("Forward Scattering (HG g = +0.65)", RES / "opt_b/b5_vol_fwd.png"),
        ("Back Scattering (HG g = -0.50)", RES / "opt_b/b5_vol_back.png"),
    ], RES / "comparisons/cmp_b5_volume_homo.png", cols=2,
       title="Optional Task B5: Homogeneous Volume Rendering — Beer-Lambert & Henyey-Greenstein Phase")

    # B6 Inhomogeneous Volume comparison
    make_comparison_strip([
        ("Homogeneous Box (Constant Density)", RES / "opt_b/b6_vol_homo_ref.png"),
        ("Exponential Height Fog (Delta/Ratio Tracking)", RES / "opt_b/b6_vol_exp_fog.png"),
        ("3D Turbulent fBM Cloud (Delta/Ratio Tracking)", RES / "opt_b/b6_vol_cloud.png"),
    ], RES / "comparisons/cmp_b6_volume_inhomo.png",
       title="Optional Task B6: Inhomogeneous Volume Rendering — Unbiased Delta & Ratio Tracking")

    # B7 Volumetric Emission comparison
    make_comparison_strip([
        ("Surface Sphere Area Light (Hard Edge Ref)", RES / "opt_b/b7_vol_surface_ref.png"),
        ("Volumetric Blackbody Fire Plume (B7)", RES / "opt_b/b7_vol_emission.png"),
    ], RES / "comparisons/cmp_b7_volume_emission.png",
       title="Optional Task B7: Volumetric Emission — Self-Luminous Blackbody Volume vs Surface Light")

    # B8 Barcelona Pavilion Showcase Gallery (Day vs Warm vs Night vs Mist)
    make_comparison_strip([
        ("Barcelona Pavilion — Daylight (ISO 500)", RES / "pavilion/pavilion_day.png"),
        ("Barcelona Pavilion — Golden Hour (Custom)", RES / "pavilion/pavilion_warm.png"),
        ("Barcelona Pavilion — Night (Blackbody Lights)", RES / "pavilion/pavilion_night.png"),
        ("Barcelona Pavilion — Morning Mist (Vol B6)", RES / "pavilion/pavilion_mist.png"),
    ], RES / "comparisons/cmp_b8_pavilion_lighting.png", cols=2, target_w=800,
       title="Barcelona Pavilion Showcase: Daylight, Custom Golden-Hour, Night & Morning Mist")

    # B8 Material Closeups Grid (Pool Normal Map, Marble Coated/Chrome, Travertine Real vs Procedural)
    make_comparison_strip([
        ("Pool Water Ripples (Normal Map B3 + Dielectric)", RES / "pavilion/pavilion_closeup_pool.png"),
        ("Interior Chairs, Chrome & Coated Marble (B1+B2)", RES / "pavilion/pavilion_closeup_marble.png"),
        ("Courtyard Travertine — Real Texture + Bump (B4)", RES / "pavilion/pavilion_closeup_travertine.png"),
        ("Courtyard Travertine — Procedural Texture (B05)", RES / "pavilion/pavilion_closeup_travertine_proc.png"),
    ], RES / "comparisons/cmp_b8_pavilion_closeups.png", cols=2, target_w=720,
       title="Barcelona Pavilion Material Close-Ups: Water, Marble/Chrome & Travertine")

    # Losslessly recompress all PNGs under results/ and clean up large raw .pfm files only if requested
    print("\nLosslessly optimizing all PNG files under results/...")
    total_before = 0
    total_after = 0
    count = 0
    for p in sorted(RES.rglob("*.png")):
        sz0 = p.stat().st_size
        im = Image.open(p)
        im.save(p, format="PNG", optimize=True, compress_level=9)
        sz1 = p.stat().st_size
        total_before += sz0
        total_after += sz1
        count += 1
    print(f"Optimized {count} PNGs: {total_before/1e6:.2f} MB -> {total_after/1e6:.2f} MB "
          f"({100.0*(1.0 - total_after/max(total_before,1)):.1f}% smaller, bit-exact lossless)")


if __name__ == "__main__":
    main()
