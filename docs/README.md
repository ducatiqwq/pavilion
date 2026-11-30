# Technical Documentation Index — Barcelona Pavilion C++17 Path Tracer

Welcome to the complete per-task technical documentation for our pure C++17 CPU multithreaded path tracer (**zero third-party C++ libraries**), covering **every Basic Task (B01–B10)** and **every Optional Task (A1–A5 by Guancheng Du, 10 pts; B1–B8 by Shuaize Liu, 10 pts — 20/20 pts total)**.

Every single document below includes:
1. Physical & mathematical derivations,
2. Exact source-file and symbol breakdown,
3. Reproducible CLI commands,
4. Quantitative verification benchmarks / metrics directly from our runs, and
5. Side-by-side visual comparisons and high-SPP renders.

---

## 1. Basic Tasks (Shared Core Foundation — 10 Documents)

| ID | Topic | Key Implementation Files | Documentation |
|---|---|---|---|
| **B01** | Core Path Tracer, Diffuse & Mirror BSDF, Importance Sampling & Unbiased Russian Roulette (`1.77×` speedup, `+0.01%` bias) | `src/integrator/pathtracer.cpp`, `src/material/basic_bsdf.cpp` | [`basic_01_path_tracer_and_materials.md`](./basic_01_path_tracer_and_materials.md) |
| **B02** | Transmissive Dielectric Material — Exact Fresnel, Snell's Law, TIR & $(\eta_i/\eta_t)^2$ Scaling | `src/material/bsdf.h`, `src/material/basic_bsdf.cpp` | [`basic_02_transmissive_dielectric.md`](./basic_02_transmissive_dielectric.md) |
| **B03** | Scene Creation, Pure-C++ Binary/ASCII PLY Loader & PBRT-v4 Subset Parser (97.2M instanced tris) | `src/scene/ply_loader.cpp`, `src/scene/pbrt_loader.cpp`, `src/scene/scene.cpp` | [`basic_03_scene_and_mesh_pipeline.md`](./basic_03_scene_and_mesh_pipeline.md) |
| **B04** | Baseline Acceleration Structure — Two-Level Median-Split BVH (32-byte nodes, 0 mismatches vs. Brute Force) | `src/accel/bvh.h`, `src/accel/bvh.cpp`, `src/core/aabb.h` | [`basic_04_bvh_median.md`](./basic_04_bvh_median.md) |
| **B05** | Mapped Color Textures & Custom Procedural Roman Barcelona Travertine Masonry | `src/texture/procedural.cpp`, `src/texture/texture.cpp` | [`basic_05_color_and_procedural_textures.md`](./basic_05_color_and_procedural_textures.md) |
| **B06** | Direct Lighting — Point Lights & Area Lights (Triangle Mesh, Sphere & Blackbody) | `src/light/light.cpp`, `src/core/spectrum.h` | [`basic_06_point_and_area_lights.md`](./basic_06_point_and_area_lights.md) |
| **B07** | Anti-Aliasing — Stratified Halton Sub-Pixel Sampling & Box/Tent/Gaussian/Mitchell Filters | `src/camera/camera.cpp`, `src/core/rng.h` | [`basic_07_anti_aliasing.md`](./basic_07_anti_aliasing.md) |
| **B08** | Thin-Lens Depth of Field — Concentric Aperture Sampling & Focal-Plane Rack Focus | `src/camera/camera.cpp`, `src/core/math.h` | [`basic_08_depth_of_field.md`](./basic_08_depth_of_field.md) |
| **B09** | Motion Blur — Shutter-Time Sampling & Animated Two-Level BVH Instances (Blurred Shadows) | `src/accel/primitive.h`, `src/accel/bvh.cpp`, `src/camera/camera.cpp` | [`basic_09_motion_blur.md`](./basic_09_motion_blur.md) |
| **B10** | Alpha-Masked Geometry & Consistent In-Traversal Alpha Shadows (43 Instanced Pavilion Trees) | `src/accel/bvh.cpp`, `src/scene/scene.cpp` | [`basic_10_alpha_shadow.md`](./basic_10_alpha_shadow.md) |

---

## 2. Optional Tasks — Guancheng Du (Member A, 10 pts — 5 Documents)

| ID | Points | Topic & Verified Quantitative Result | Key Files | Documentation |
|---|---:|---|---|---|
| **A1** | 2 pts | **16-Bin SAH BVH**: `4.80×` fewer prim tests/ray, `2.74×` faster 1T trace, `1.73×` faster full 192T render, `0/300,000` mismatches on 97.2M-tri Pavilion | `src/accel/bvh.cpp` | [`opt_A1_sah_bvh.md`](./opt_A1_sah_bvh.md) |
| **A2** | 2 pts | **HDR Environment Lighting & 2D Importance Sampling** (Equal-Area Octahedral + Lat–Long $\sin\theta$): **+20.74 dB PSNR** (`10.89×` lower sRGB RMSE at 64 spp) | `src/light/envmap.cpp` | [`opt_A2_hdr_environment_lighting.md`](./opt_A2_hdr_environment_lighting.md) |
| **A3** | 2 pts | **Multiple Importance Sampling (Veach MIS — Balance & Power $\beta=2$)**: Beats both BSDF-only (`+9.16 dB`) & NEE-only (`+1.77 dB`) at equal SPP and equal time | `src/integrator/pathtracer.cpp` | [`opt_A3_multiple_importance_sampling.md`](./opt_A3_multiple_importance_sampling.md) |
| **A4** | 2 pts | **Adaptive Mipmap Algorithm (Ray Differentials + Trilinear + Anisotropic EWA + Level Vis)**: Monotonic 1-spp RMSE reduction (`Point -> Bilinear -> Trilinear -> EWA`) | `src/texture/mipmap.cpp`, `src/accel/bvh.cpp` | [`opt_A4_adaptive_mipmap.md`](./opt_A4_adaptive_mipmap.md) |
| **A5** | 2 pts | **Chromatic Dispersion (Cauchy & 3-Term Sellmeier + CIE 1931 Hero-Wavelength Sampling)**: Full-spectrum continuous rainbow splitting in prism, SF11 & Diamond | `src/core/spectrum.h`, `src/material/basic_bsdf.cpp` | [`opt_A5_chromatic_dispersion.md`](./opt_A5_chromatic_dispersion.md) |

---

## 3. Optional Tasks — Shuaize Liu (Member B, 10 pts — 8 Documents)

| ID | Points | Topic & Verified Quantitative Result | Key Files | Documentation |
|---|---:|---|---|---|
| **B1** | 2 pts | **Principled BSDF** (Burley Diffuse + GGX VNDF Specular + Metallic + Sheen + Clearcoat): Full 5×5 parameter grid & Barcelona leather chairs | `src/material/principled.cpp`, `src/material/bsdf.h` | [`opt_B1_principled_bsdf.md`](./opt_B1_principled_bsdf.md) |
| **B2** | 2 pts | **Multi-Layer Material** (Guo et al. 2018 Stochastic Random-Walk Coating + TIR + Absorption): White-furnace $R_h = 0.997\text{–}1.002$ across $0^\circ\text{–}75^\circ$ | `src/material/layered.cpp` | [`opt_B2_multi_layer_material.md`](./opt_B2_multi_layer_material.md) |
| **B3** | 1 pt | **Normal Mapping**: Gram–Schmidt Orthonormal TBN + Barcelona Pool Ripples & Curved Sphere | `src/texture/mapping.cpp` | [`opt_B3_normal_mapping.md`](./opt_B3_normal_mapping.md) |
| **B4** | 1 pt | **Height / Bump Mapping**: Central Finite-Difference Displaced-Tangent Perturbation (`Mies-BCN_M081bump.png` + Procedural Travertine Height) | `src/texture/mapping.cpp`, `src/texture/procedural.cpp` | [`opt_B4_height_bump_mapping.md`](./opt_B4_height_bump_mapping.md) |
| **B5** | 1 pt | **Homogeneous Volume Rendering**: Beer–Lambert Transmittance, Free-Flight Sampling & Henyey–Greenstein Phase ($g = 0, +0.65, -0.50$) | `src/medium/medium.cpp`, `src/integrator/pathtracer.cpp` | [`opt_B5_homogeneous_volume.md`](./opt_B5_homogeneous_volume.md) |
| **B6** | 1 pt | **Inhomogeneous Volume Rendering**: 3D fBM Fields + Unbiased Delta & Ratio Tracking (exact $O(1/\sqrt{N})$ convergence vs. analytical integral) | `src/medium/medium.cpp` | [`opt_B6_inhomogeneous_volume.md`](./opt_B6_inhomogeneous_volume.md) |
| **B7** | 1 pt | **Volumetric Emission**: Null-Scattering Self-Luminous Blackbody 3D Fire Plume (Zero External Lights!) | `src/medium/medium.cpp`, `src/core/spectrum.h` | [`opt_B7_volumetric_emission.md`](./opt_B7_volumetric_emission.md) |
| **B8** | 1 pt | **Scene Tidiness & Barcelona Pavilion Showcase**: Daylight, Custom Golden-Hour, Night, Morning Mist (`1600×850` @ 512 spp) & 4 Material Close-Ups | `src/scene/test_scenes.cpp`, `src/scene/pbrt_loader.cpp` | [`opt_B8_scene_composition_and_showcase.md`](./opt_B8_scene_composition_and_showcase.md) |

---

## 4. Reference Course Documents & Attribution
- Original course specification & task guides preserved in `./docs/`: `project_announcement.pdf`, `ACG_Midterm_Proposal_Barcelona_Pavilion.pdf`, `ACG_A_Guancheng_Du_Task_Guide.docx`, `ACG_B_Shuaize_Liu_Task_Guide.docx`.
- **Barcelona Pavilion 3D Assets**: Modeled by **Hamza Cheggour** (CC-BY), obtained from [mmp/pbrt-v4-scenes](https://github.com/mmp/pbrt-v4-scenes/tree/master/barcelona-pavilion).
