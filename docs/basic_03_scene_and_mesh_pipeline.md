# Basic Task B03: Scene Creation, Pure-C++ PLY Loader & PBRT-v4 Subset Parser

## 1. Overview & Objectives

To render the iconic **Mies van der Rohe Barcelona Pavilion** (originally modeled by Hamza Cheggour, CC-BY, distributed in PBRT-v4 format) with **zero third-party C++ libraries**, we built a complete, self-contained geometry and scene ingestion pipeline from scratch in pure C++17:
- **Zero-dependency Binary & ASCII PLY Mesh Loader** (`ply_loader.h/.cpp`) supporting arbitrary vertex layouts (`x, y, z`, `nx, ny, nz`, `u, v`/`s, t`, variable integer/float property widths, and multi-vertex polygon fan triangulation).
- **Recursive PBRT-v4 Subset Parser** (`pbrt_loader.h/.cpp`) supporting `Film`, `LookAt`, `Camera`, `Scale`/`Translate`/`Rotate`, nested `AttributeBegin/End` and `TransformBegin/End` stacks, `Include`, `Texture` (`imagemap` & `scale`), `MakeNamedMaterial`/`NamedMaterial`, `LightSource "infinite"`, `AreaLightSource "diffuse"` (RGB & `blackbody`), `Shape "plymesh"` (with `alpha` masks), `Shape "sphere"`, and `ObjectBegin`/`ObjectEnd`/`ObjectInstance` instancing.
- **Two-Level Scene Representation** (`scene.h/.cpp`) hosting both unique geometry meshes and instanced foliage templates (**5,311,719 unique triangles** expanding to **97,203,711 instanced triangles** across **43 tree instances** in the full Barcelona Pavilion!).

---

## 2. Asset Pipeline & Scene Statistics

### 2.1 Asset Acquisition & Lossless PFM Cache
1. `scripts/download_assets.py` downloads all **138** official files from `mmp/pbrt-v4-scenes/barcelona-pavilion/` plus the exact **35** referenced `../landscape/` birch & poplar tree meshes/textures (`Betula_pendula`, `Populus_alba`) directly cited by `geometry.pbrt`.
2. `scripts/prepare_assets.py` pre-converts PNG/JPG/EXR textures into fast, lossless, zero-dependency binary PFM files under `assets/cache/` (including a pure-Python OpenEXR ZIP-HALF decoder for `sky.exr` and `night.exr`, linearizing sRGB color textures while preserving raw linear values for height/alpha maps).

### 2.2 Full Barcelona Pavilion Scene Complexity

| Scene Variant | Unique Triangles | Instanced Triangles | Tree Instances | Area Lights | EnvMap | Load Time |
|---|---:|---:|---:|---:|---|---:|
| `pavilion_day` | 5,311,719 | **97,203,711** | 43 | 0 | `sky.exr` (2048² Octahedral) | 2.61 s |
| `pavilion_warm` | 5,311,719 | **97,203,711** | 43 | 0 | `sky_warm.pfm` (custom) | 2.51 s |
| `pavilion_night` | 5,313,703 | **97,205,695** | 43 | 3 (2 spheres + lantern candles) | `night.exr` (2048² Octahedral) | 2.67 s |

---

## 3. Code Implementation Breakdown

| Component | File | Key Responsibilities |
|---|---|---|
| Binary/ASCII PLY Loader | `src/scene/ply_loader.h`, `src/scene/ply_loader.cpp` | Parses PLY headers dynamically (`float`/`double`/`uchar`/`short`/`int`/`uint`), reads little-endian binary or ASCII payloads, applies CTM transform to positions & inverse-transpose normals, fans $n$-gons into triangles. |
| PBRT-v4 Tokenizer & Parser | `src/scene/pbrt_loader.h`, `src/scene/pbrt_loader.cpp` | Strips `#` comments, parses typed parameter arrays (`"float iso"`, `"rgb reflectance"`, `"blackbody L"`, `"texture alpha"`), maintains graphics state & transform stacks, resolves `Include` files recursively, maps PBRT materials to our BSDF suite. |
| Scene & Procedural Primitives | `src/scene/scene.h`, `src/scene/scene.cpp` | Holds meshes, analytical spheres, `ObjectTemplate` BLAS library, `Instance` TLAS transforms (static & motion-blurred), lights, media, textures, and procedural mesh builders (`make_quad`, `make_box`, `make_prism`, `make_uv_sphere_mesh`). |
| 25 Validation & Pavilion Scenes | `src/scene/test_scenes.h`, `src/scene/test_scenes.cpp` | Unified registry (`--list-scenes`) exposing all 18 unit/ablation test scenes plus 7 Barcelona Pavilion hero/close-up variants. |

### Material Mapping for Barcelona Pavilion
- `coateddiffuse` (`marble`, `marmol_verde`, `wood`, `black_glossy`) $\rightarrow$ **Stochastic Multi-Layer BSDF (B2)**.
- `coateddiffuse` (`pavet`, `concrete`, `grass`, `pebbles.ground`) & `measured` (`leather_white`) $\rightarrow$ **Principled BSDF (B1)** with height/bump mapping (`Mies-BCN_M081bump.png`, B4).
- `conductor` (`metal`, cruciform chrome columns) $\rightarrow$ **GGX Microfacet Conductor** with physical aluminum/chrome $(\eta, k)$.
- `dielectric` (`water`, `glass_architectural`) $\rightarrow$ **Exact Dielectric BSDF (B02)** with tangent-space water ripple normal map (B3).
- `diffusetransmission` (tree foliage) $\rightarrow$ **Two-sided Diffuse Transmission** with RGBA alpha-cutout masks (B10).

---

## 4. Reproducing the Scene Load & Render

```bash
# List all 25 available scenes
./build/pavilion_pt --list-scenes

# Render the full 97M-triangle Barcelona Pavilion in daylight
./build/pavilion_pt --scene pavilion_day --width 1600 --height 850 --spp 512 --out results/pavilion/pavilion_day
```

![Barcelona Pavilion Full Scene](../results/pavilion/pavilion_day.png)
