# Barcelona Pavilion — Pure C++17 CPU Physically Based Path Tracer

![Barcelona Pavilion Daylight — 1600x850 @ 1024 spp](results/pavilion/pavilion_day.png)

A complete, concise, high-performance **CPU multithreaded physically based path tracer** written entirely **from scratch in pure C++17** with **zero third-party C++ libraries** (standard C++17 + OpenMP only), built for **Advanced Computer Graphics (Topic 1: Image Rendering — Barcelona Pavilion)**.

Our renderer ingests the full **5.31M unique / 97.20M instanced-triangle** PBRT-v4 **Barcelona Pavilion** scene (43 instanced birch & poplar trees, Roman travertine, onyx & green Tinos marble, chrome columns, leather Barcelona chairs, rippling pool water, HDR skies, and night blackbody lamps) and implements **every Basic Task (B01–B10)** plus **every Optional Task (A1–A5: 10 pts by Guancheng Du; B1–B8: 10 pts by Shuaize Liu — 20/20 pts total)**.

---

## Visual Highlights

| Daylight (`pavilion_day`, 1600×850 @ 1024 spp, 148.9 s) | Custom Golden Hour (`pavilion_warm`, 1600×850 @ 1024 spp, 162.7 s) |
|---|---|
| ![Pavilion Day](results/pavilion/pavilion_day.png) | ![Pavilion Warm](results/pavilion/pavilion_warm.png) |

| Architectural Night (`pavilion_night`, 1600×850 @ 1024 spp, 300.7 s) | Morning Courtyard Mist (`pavilion_mist`, 1280×680 @ 512 spp, 56.1 s) |
|---|---|
| ![Pavilion Night](results/pavilion/pavilion_night.png) | ![Pavilion Mist](results/pavilion/pavilion_mist.png) |

### Key Optional Feature Showcases

| Chromatic Dispersion (A5 — Cauchy Prism + SF11 + Diamond) | Multi-Layer BSDF (B2 — Stochastic Coating + TIR + Glaze) |
|---|---|
| ![Chromatic Dispersion](results/comparisons/cmp_a5_dispersion.png) | ![Multi-Layer BSDF](results/opt_b/b2_layered_compare.png) |

| Veach MIS Benchmark (A3 — BSDF vs NEE vs Power MIS) | Volumetric Blackbody Emission (B7 — Zero External Lights) |
|---|---|
| ![Veach MIS](results/comparisons/cmp_a3_veach_mis.png) | ![Volumetric Emission](results/comparisons/cmp_b7_volume_emission.png) |

---

## Verified Quantitative Highlights

| Verification / Benchmark | Key Measured Result | Detailed Doc |
|---|---|---|
| **SAH BVH vs. Median BVH (A1)** on 97.2M-tri Pavilion (300k rays) | **0 mismatches**, **4.80×** fewer prim tests/ray (`19.07 → 3.97`), **3.19×** fewer node visits, **2.74×** faster 1T trace, **1.73×** faster full 192T render (**114+ Mrays/s**) | [`docs/opt_A1_sah_bvh.md`](docs/opt_A1_sah_bvh.md) |
| **HDR Environment Importance Sampling (A2)** vs. Uniform (64 spp) | **+20.74 dB PSNR** (`0.2446 → 0.0225` sRGB RMSE, **10.89×** lower error, ~118× variance reduction!) for both Equal-Area Octahedral & Lat–Long $\sin\theta$ | [`docs/opt_A2_hdr_environment_lighting.md`](docs/opt_A2_hdr_environment_lighting.md) |
| **Veach Multiple Importance Sampling (A3)** (32 spp & Equal Time) | Power MIS ($\beta=2$) reaches **18.89 dB** vs. BSDF-only (**9.73 dB**, `+9.16 dB`) & NEE-only (**17.12 dB**, `+1.77 dB`), outperforming both at equal time | [`docs/opt_A3_multiple_importance_sampling.md`](docs/opt_A3_multiple_importance_sampling.md) |
| **Adaptive Anisotropic EWA Mipmap (A4)** (1 spp vs. 256-spp GT) | Strict monotonic RMSE reduction: Point (`13.09 dB`) → Bilinear (`13.33 dB`) → Trilinear (`14.26 dB`) → **Anisotropic EWA (`14.31 dB`)** + false-color level vis | [`docs/opt_A4_adaptive_mipmap.md`](docs/opt_A4_adaptive_mipmap.md) |
| **Russian Roulette Unbiasedness (B01)** (Cornell Box, 512 spp) | **1.77× faster** (`5.79 s → 3.28 s`), relative mean luminance diff **`+0.01%`** (exact unbiasedness!) | [`docs/basic_01_path_tracer_and_materials.md`](docs/basic_01_path_tracer_and_materials.md) |
| **Multi-Layer BSDF White-Furnace Check (B2)** (200k samples) | Pure-white substrate hemispherical reflectance $R_h =$ **`0.9969`** ($0^\circ$), **`1.0019`** ($45^\circ$), **`0.9970`** ($75^\circ$) — exact energy conservation! | [`docs/opt_B2_multi_layer_material.md`](docs/opt_B2_multi_layer_material.md) |
| **Inhomogeneous Ratio Tracking Convergence (B6)** vs. Analytical | Exact $O(1/\sqrt{N})$ convergence (`0.0717 → 0.0334 → 0.0139 → 0.0068 → 0.0034 → 0.0017`) with **`+0.000065`** signed bias at $N=1024$ | [`docs/opt_B6_inhomogeneous_volume.md`](docs/opt_B6_inhomogeneous_volume.md) |

---

## Project Architecture

```text
pavilion/
├── CMakeLists.txt               # Pure C++17 + OpenMP build (zero external C++ libs)
├── src/
│   ├── core/                    # math.h, ray.h (differentials + wavelength + time), rng.h (PCG32/Halton),
│   │                            # spectrum.h (CIE 1931 + Cauchy/Sellmeier + Blackbody), aabb.h, image.h/.cpp (PFM/HDR/PNG)
│   ├── accel/                   # primitive.h (Tri/Sphere/Animated Instance), bvh.h/.cpp (32B Linear BLAS/TLAS Median + 16-bin SAH)
│   ├── texture/                 # mipmap.h/.cpp (Point/Bilinear/Trilinear/EWA), procedural.h/.cpp (Travertine/fBM/Leaf),
│   │                            # texture.h/.cpp, mapping.h/.cpp (Normal Map B3 + Height/Bump Map B4)
│   ├── material/                # bsdf.h (Fresnel/GGX VNDF), basic_bsdf.h/.cpp, principled.h/.cpp (B1), layered.h/.cpp (B2)
│   ├── light/                   # light.h/.cpp (Point + Mesh/Sphere Area), envmap.h/.cpp (Octahedral + LatLong 2D IS)
│   ├── camera/                  # camera.h/.cpp (PBRT camera, AA Halton/Filters, Thin-Lens DoF, Shutter Motion Blur, Ray Diffs)
│   ├── medium/                  # medium.h/.cpp (Homogeneous B5, Inhomogeneous Delta/Ratio Tracking B6, Volumetric Emission B7)
│   ├── scene/                   # ply_loader.h/.cpp, pbrt_loader.h/.cpp, scene.h/.cpp, test_scenes.h/.cpp (25 scenes!)
│   ├── integrator/              # pathtracer.h/.cpp (Unified MIS/RR+etaScale/QMC/Regularization), denoiser.h/.cpp (G-Buffer À-Trous)
│   └── main.cpp                 # Unified CLI + --verify-bvh, --verify-volume, --verify-furnace
├── assets/                      # Official barcelona-pavilion/ (138 files) + referenced landscape/ trees (35 files)
├── scripts/
│   ├── download_assets.py       # Re-downloads official PBRT-v4 barcelona-pavilion & landscape assets
│   ├── prepare_assets.py        # Builds lossless binary PFM cache (assets/cache/) + sky_warm/sky_latlong/water_normal
│   ├── run_all_experiments.sh   # Reproduces every verification, quantitative benchmark, comparison, & hero render
│   └── analyze_metrics.py       # Computes linear-PFM RMSE/PSNR and builds all 18 annotated comparison panels
├── results/                     # All rendered PNGs, 18 comparison panels, verification logs & metrics_report.json
└── docs/                        # Complete technical documentation: 23 dedicated per-task Markdown reports!
```

---

## Quick Start: Build, Verify & Render

### 1. Prepare Fast Binary PFM Texture Cache (one-time, ~20 seconds)
```bash
python3 scripts/prepare_assets.py
```

### 2. Build Pure C++17 Renderer (Release + `-march=native` + OpenMP)
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### 3. Run Automated Mathematical Verification Suites
```bash
./build/pavilion_pt --verify-furnace --verify-volume
./build/pavilion_pt --verify-bvh --scene basic_materials --bvh-rays 50000
./build/pavilion_pt --verify-bvh --scene pavilion_day --bvh-rays 300000
```

### 4. Render Any of the 25 Built-In Scenes
```bash
# List all 25 scenes
./build/pavilion_pt --list-scenes

# Render Barcelona Pavilion Daylight (1600x850 @ 1024 spp with variance reduction + G-buffer À-Trous polish)
./build/pavilion_pt --scene pavilion_day --width 1600 --height 850 --spp 1024 --max-depth 10 \
  --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --out results/pavilion/pavilion_day

# Or reproduce EVERY single benchmark, comparison strip, and Pavilion render end-to-end:
./scripts/run_all_experiments.sh
```

---

## Complete Per-Task Documentation Index

See **[`docs/README.md`](docs/README.md)** for the complete indexed directory of all **23 per-task Markdown documents** covering:
- **Basic Tasks B01–B10**: [`basic_01`](docs/basic_01_path_tracer_and_materials.md) · [`basic_02`](docs/basic_02_transmissive_dielectric.md) · [`basic_03`](docs/basic_03_scene_and_mesh_pipeline.md) · [`basic_04`](docs/basic_04_bvh_median.md) · [`basic_05`](docs/basic_05_color_and_procedural_textures.md) · [`basic_06`](docs/basic_06_point_and_area_lights.md) · [`basic_07`](docs/basic_07_anti_aliasing.md) · [`basic_08`](docs/basic_08_depth_of_field.md) · [`basic_09`](docs/basic_09_motion_blur.md) · [`basic_10`](docs/basic_10_alpha_shadow.md)
- **Optional Tasks A1–A5 (Guancheng Du, 10 pts)**: [`A1 SAH BVH`](docs/opt_A1_sah_bvh.md) · [`A2 HDR Envmap IS`](docs/opt_A2_hdr_environment_lighting.md) · [`A3 Veach MIS`](docs/opt_A3_multiple_importance_sampling.md) · [`A4 Adaptive Mipmap/EWA`](docs/opt_A4_adaptive_mipmap.md) · [`A5 Chromatic Dispersion`](docs/opt_A5_chromatic_dispersion.md)
- **Optional Tasks B1–B8 (Shuaize Liu, 10 pts)**: [`B1 Principled BSDF`](docs/opt_B1_principled_bsdf.md) · [`B2 Multi-Layer BSDF`](docs/opt_B2_multi_layer_material.md) · [`B3 Normal Mapping`](docs/opt_B3_normal_mapping.md) · [`B4 Height/Bump Mapping`](docs/opt_B4_height_bump_mapping.md) · [`B5 Homogeneous Volume`](docs/opt_B5_homogeneous_volume.md) · [`B6 Inhomogeneous Volume`](docs/opt_B6_inhomogeneous_volume.md) · [`B7 Volumetric Emission`](docs/opt_B7_volumetric_emission.md) · [`B8 Barcelona Pavilion Showcase`](docs/opt_B8_scene_composition_and_showcase.md)

---

## Credits & Attribution
- **Barcelona Pavilion 3D Model & Textures**: **Hamza Cheggour** (CC-BY), PBRT-v4 conversion via [mmp/pbrt-v4-scenes](https://github.com/mmp/pbrt-v4-scenes/tree/master/barcelona-pavilion).
- **Renderer Authors**: **Guancheng Du** (Optional Tasks A1–A5 + Shared Core) & **Shuaize Liu** (Optional Tasks B1–B8 + Shared Core).
