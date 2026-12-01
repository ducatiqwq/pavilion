# Optional Task B8: Scene Composition, Tidiness & Barcelona Pavilion Showcase (1 pt — Shuaize Liu)

## 1. Overview & Artistic Direction

All 10 Basic Tasks (B01–B10) and 12 Technical Optional Tasks (A1–A5, B1–B7) converge into our signature architectural showcase: **Ludwig Mies van der Rohe's 1929 Barcelona Pavilion** (modeled by Hamza Cheggour, CC-BY, distributed in PBRT-v4 format; **5,311,719 unique triangles** expanding to **97,203,711 instanced triangles** across **43 birch & poplar trees**).

Rather than producing a single flat render, we curated **four distinct atmospheric lighting moods** and **four architectural material close-ups**, carefully calibrating:
- PBRT-v4 `Film "iso"` photographic exposure (`ISO 500` daylight, `ISO 250` night) and ACES filmic tone mapping (`ToneMapMode::ACES`) to preserve bright travertine highlights without clipping while retaining deep reflective marble contrast.
- Physically matched BSDF assignments for every architectural material:
  - **Roman Travertine walls, bench & terrace pavers** (`pavet`, `concrete`): Principled BSDF (B1) + Height/Bump Mapping (B4) + optional live swap to our custom Procedural Travertine (B05).
  - **Onyx Doré & Tinos Green Marble walls** (`marble`, `marmol_verde`, `wood`): Stochastic Multi-Layer Coating-over-Substrate BSDF (B2) with exact internal Fresnel/TIR energy conservation.
  - **Iconic Barcelona Chairs** (`leather_white`): Principled BSDF (B1) with velvet sheen & soft leather clearcoat.
  - **Cruciform Chrome Columns** (`metal`): GGX Microfacet Conductor with physical aluminum/chrome complex IOR $(\eta, k)$.
  - **Reflecting Pool & Curtain Glass** (`water`, `glass_architectural`): Exact Fresnel Dielectric BSDF (B02) + Tangent-Space Water Ripple Normal Map (B3).
  - **43 Instanced Birch & Poplar Trees**: Two-level BLAS/TLAS 16-bin SAH BVH (A1) + DiffuseTransmission + Consistent Alpha-Masked Foliage Shadows (B10).
  - **Global Illumination**: 2D Luminance HDR Environment Importance Sampling (A2) + Veach Power-Heuristic MIS (A3) + Adaptive Anisotropic EWA Mipmapping (A4) + Thin-Lens DoF (B08) + Unbiased Inhomogeneous Morning Mist (B6).

---

## 2. Hero Showcase Gallery (Four Distinct Lighting Moods)

### 2.1 Side-by-Side Lighting & Atmosphere Comparison
![Barcelona Pavilion 4-Way Lighting Comparison](../results/comparisons/cmp_b8_pavilion_lighting.png)

### 2.2 Full-Resolution Renders (`1600×850` @ 1024 SPP on 192 CPU Threads)

All Pavilion hero and close-up renders leverage our full physically grounded variance-reduction pipeline: 3×3 bilinear-support max-filtered HDR EnvMap CDF (eliminating sun-border $L_i/p$ spikes), solid-angle cone sphere light sampling, deterministic all-light NEE ($\le 4$ lights), PBRT-v4 $\eta^2$ `etaScale` Russian Roulette compensation, Cranley-Patterson 14-dim Halton QMC path dimensions, Fresnel shadow-ray transmission across thin architectural glass & pool water, Kaplanyan path roughness regularization (`--regularize`), separate indirect bounce clamping (`--indirect-clamp`), and our pure-C++17 albedo-demodulated variance-guided À-Trous wavelet denoiser (`--denoise`).

| View | Resolution & SPP | Render Time | Throughput | Key Highlighted Features |
|---|---|---:|---:|---|
| **`pavilion_day`** | `1600×850`, 1024 spp | **148.88 s** | **102.36 Mrays/s** | Official daylight (`sky.exr`, ISO 500), crisp sun shadows, refracted pebbles, alpha foliage |
| **`pavilion_warm`** | `1600×850`, 1024 spp | **162.72 s** | **100.47 Mrays/s** | Custom low-angle golden-hour HDR sky (`sky_warm.pfm`), custom diagonal composition, amber reflections |
| **`pavilion_night`** | `1600×850`, 1024 spp | **300.66 s** | **108.45 Mrays/s** | Midnight sky (`night.exr`, ISO 250) + 3500 K interior blackbody lights + 2500 K floating pool lantern |
| **`pavilion_mist`** | `1280×680`, 512 spp | **56.11 s** | **86.87 Mrays/s** | Unbiased Delta/Ratio-tracked inhomogeneous morning mist (`HeightFogFBM`, B6) across courtyard |

#### Hero 1: Barcelona Pavilion — Crisp Mediterranean Daylight (`pavilion_day`)
```bash
./build/pavilion_pt --scene pavilion_day --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 --out results/pavilion/pavilion_day
```
![Barcelona Pavilion Daylight 1600x850](../results/pavilion/pavilion_day.png)

#### Hero 2: Barcelona Pavilion — Custom Warm Golden Hour (`pavilion_warm`)
```bash
./build/pavilion_pt --scene pavilion_warm --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --denoise-passes 3 --denoise-phi 2.2 --out results/pavilion/pavilion_warm
```
![Barcelona Pavilion Golden Hour 1600x850](../results/pavilion/pavilion_warm.png)

#### Hero 3: Barcelona Pavilion — Architectural Night & Floating Candle Lantern (`pavilion_night`)
```bash
./build/pavilion_pt --scene pavilion_night --width 1600 --height 850 --spp 1024 --max-depth 10 --rr-start 5 --regularize --indirect-clamp 1.0 --clamp 20 --denoise --denoise-passes 3 --denoise-phi 3.0 --out results/pavilion/pavilion_night
```
![Barcelona Pavilion Night 1600x850](../results/pavilion/pavilion_night.png)

#### Hero 4: Barcelona Pavilion — Morning Courtyard Mist (`pavilion_mist`)
```bash
./build/pavilion_pt --scene pavilion_mist --width 1280 --height 680 --spp 512 --max-depth 10 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 20 --denoise --denoise-passes 3 --denoise-phi 2.5 --out results/pavilion/pavilion_mist
```
![Barcelona Pavilion Morning Mist](../results/pavilion/pavilion_mist.png)

---

## 3. Architectural Material Close-Ups (`960×600` @ 512 SPP)

```bash
./build/pavilion_pt --scene pavilion_closeup_pool       --width 960 --height 600 --spp 512 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --out results/pavilion/pavilion_closeup_pool
./build/pavilion_pt --scene pavilion_closeup_marble     --width 960 --height 600 --spp 512 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --out results/pavilion/pavilion_closeup_marble
./build/pavilion_pt --scene pavilion_closeup_travertine --width 960 --height 600 --spp 512 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --out results/pavilion/pavilion_closeup_travertine
./build/pavilion_pt --scene pavilion_closeup_travertine --procedural-travertine --width 960 --height 600 --spp 512 --rr-start 5 --regularize --indirect-clamp 2.5 --clamp 25 --denoise --out results/pavilion/pavilion_closeup_travertine_proc
```

![Barcelona Pavilion Material Close-Ups](../results/comparisons/cmp_b8_pavilion_closeups.png)

- **Top-Left (`Pool Water Ripples`)**: Crisp water surface tension along the submerged travertine coping, gently distorted reflections of the pavilion roof & chairs, and Snell-refracted river pebbles underneath (B02 + B3).
- **Top-Right (`Interior Chairs, Chrome & Coated Marble`)**: White leather Barcelona chairs on mirror-polished chrome cantilever frames, glossy Multi-Layer coated marble wall, and sunlit travertine pavers (B1 + B2).
- **Bottom-Left vs. Bottom-Right (`Real Travertine + Bump` vs. `Procedural Travertine`)**: Seamless architectural fidelity comparing the scanned `Mies-BCN_M081` + `Mies-BCN_M081bump` textures (B4) against our analytic procedural Roman Travertine masonry shader (B05) directly inside the full Barcelona Pavilion!

---

## 4. Attribution & Credits
- **Barcelona Pavilion 3D Scene & Textures**: Modeled by **Hamza Cheggour** (CC-BY), converted and distributed via [mmp/pbrt-v4-scenes](https://github.com/mmp/pbrt-v4-scenes/tree/master/barcelona-pavilion).
- **All C++17 rendering algorithms, BVH, PLY/PBRT parsers, mipmapping/EWA, BSDFs, volumetric media, lighting/camera systems, procedural shaders, PNG encoder, and validation scenes**: Implemented completely from scratch with **zero third-party C++ libraries**.
