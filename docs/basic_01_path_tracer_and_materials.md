# Basic Task B01: Core Path Tracer, Diffuse & Mirror BSDFs, Importance Sampling, and Russian Roulette

## 1. Overview & Objectives

This document covers the foundational light-transport engine of our pure C++17 CPU path tracer:
- Monte Carlo integration of the **Rendering Equation** (Kajiya 1986) using an iterative, stack-safe, multithreaded OpenMP path loop (`PathTracer::trace_path`).
- Physically valid **Lambertian Diffuse** and **Ideal Specular Mirror** BSDFs with exact cosine-weighted hemisphere importance sampling and Dirac delta reflection handling.
- **Unbiased Russian Roulette (RR)** path termination using throughput-adaptive survival probability, guaranteeing zero energy bias while accelerating interior/multi-bounce scenes.

---

## 2. Mathematical Background

### 2.1 The Rendering Equation
At a surface point $\mathbf{x}$ with shading normal $\mathbf{n}$ and outgoing view direction $\omega_o$, the outgoing radiance $L_o(\mathbf{x}, \omega_o)$ satisfies:

$$
L_o(\mathbf{x}, \omega_o) = L_e(\mathbf{x}, \omega_o) + \int_{\mathcal{S}^2} f_r(\mathbf{x}, \omega_i, \omega_o)\, L_i(\mathbf{x}, \omega_i)\, |\cos\theta_i|\, \mathrm{d}\omega_i
$$

By unrolling this integral into a path sum over bounce depth $k = 0, 1, \dots$ and replacing each integral with a 1-sample Monte Carlo estimator drawn from $p(\omega_i)$, the path throughput $\beta$ updates multiplicatively at each bounce:

$$
\beta_{k+1} = \beta_k \cdot \frac{f_r(\omega_i, \omega_o)\, |\cos\theta_i|}{p(\omega_i)}
$$

### 2.2 Diffuse & Mirror BSDFs
1. **Lambertian Diffuse (`MaterialType::Diffuse`)**:
   - Constant reflectance $f_r(\omega_i, \omega_o) = \frac{\rho}{\pi}$, where $\rho \in [0, 1]^3$ is the linear RGB albedo.
   - **Cosine-weighted hemisphere importance sampling** (Malley's method: concentric disk sample mapped to hemisphere) produces PDF $p(\omega_i) = \frac{\cos\theta_i}{\pi}$.
   - Substituting into the throughput weight cancels both $\pi$ and $\cos\theta_i$ identically:
     $$
     \frac{f_r(\omega_i, \omega_o)\,\cos\theta_i}{p(\omega_i)} = \frac{(\rho/\pi)\cos\theta_i}{\cos\theta_i/\pi} = \rho
     $$
2. **Ideal Specular Mirror (`MaterialType::Mirror`)**:
   - Reflection direction $\omega_i = 2(\omega_o \cdot \mathbf{n})\mathbf{n} - \omega_o$ modeled as a Dirac delta BSDF $f_r(\omega_i, \omega_o) = \rho\,\frac{\delta(\omega_i - \mathrm{reflect}(\omega_o, \mathbf{n}))}{|\cos\theta_i|}$.
   - Sampled deterministically with `is_delta = true`, returning throughput multiplier $\rho$ directly and setting `prev_was_delta = true` so subsequent hits on emitters are never double-counted with Next Event Estimation (NEE).

### 2.3 Unbiased Russian Roulette Termination
Truncating paths at a fixed low depth introduces dark bias in high-albedo interiors (such as the Cornell Box or Pavilion portico). Russian Roulette instead terminates paths probabilistically for depth $d \ge d_{\text{start}}$ with survival probability:

$$
q = \min\!\left(\max(\beta_R, \beta_G, \beta_B) \cdot \eta_{\text{scale}}^2,\; 0.95\right)
$$

- With probability $1 - q$, the path terminates (returning 0 for remaining bounces).
- With probability $q$, the path continues and throughput is rescaled to $\beta \leftarrow \beta / q$.
- **Expected value proof of unbiasedness**:
  $$
  \mathbb{E}[\hat{L}_{\text{RR}}] = q \cdot \left(\frac{L}{q}\right) + (1 - q) \cdot 0 = L
  $$

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Core path loop & RR | `src/integrator/pathtracer.cpp` | `PathTracer::render()`, `PathTracer::trace_path()` |
| Diffuse & Mirror BSDFs | `src/material/basic_bsdf.h`, `src/material/basic_bsdf.cpp` | `bsdf_eval()`, `bsdf_sample()`, `bsdf_pdf()` |
| Orthonormal Basis & Cosine Sampling | `src/core/math.h` | `ONB::from_normal()`, `cosine_sample_hemisphere()`, `concentric_sample_disk()` |
| Deterministic Parallel RNG | `src/core/rng.h` | `RNG` (PCG32 seeded per pixel/sample), `halton_2d()` |
| Tone Mapping & PNG Writer | `src/core/image.cpp` | `Image::save_png()` (ACES filmic + sRGB encoding), `Image::save_pfm()` |

**Key Engineering Details**:
- **Multithreading**: OpenMP `#pragma omp parallel for schedule(dynamic, 1)` over scanlines with thread-local `BVHStats` accumulation (zero false sharing, achieving **294–421 Mrays/s** on small scenes and **114+ Mrays/s** on the 97M-triangle Barcelona Pavilion).
- **Double-sided shading consistency**: Ray hits flip the shading normal $\mathbf{n}_s$ onto the side of $\omega_o$ for opaque surfaces while preserving geometric normal $\mathbf{n}_g$ for offset rays (`offset_ray_origin`) to prevent self-intersection acne.
- **Clamped survival probability**: Capping $q \le 0.95$ guarantees finite expected path length even inside near-white interiors.

---

## 4. Experimental Validation & Results

### 4.1 Diffuse, Mirror, and Dielectric Reference Scene
Command:
```bash
./build/pavilion_pt --scene basic_materials --width 960 --height 540 --spp 256 --out results/basic/b01_b02_materials
```

![Basic Materials Showcase](../results/basic/b01_b02_materials.png)

*Left: Lambertian terracotta diffuse sphere (smooth cosine-weighted indirect bounce and soft floor color bleeding). Center: Perfect specular mirror sphere reflecting the checkerboard floor, diffuse sphere, overhead area lights, and glass sphere. Right: Refractive dielectric glass sphere (detailed in [Basic Task B02](./basic_02_transmissive_dielectric.md)).*

### 4.2 Unbiased Russian Roulette Verification (Cornell Box, 512 spp, `max_depth = 12`)
Commands:
```bash
# Russian Roulette OFF (fixed depth 12)
./build/pavilion_pt --scene cornell_lights --light-mode large_area --width 640 --height 480 \
  --spp 512 --max-depth 12 --no-rr --seed 101 --save-pfm --out results/basic/b01_rr_off

# Russian Roulette ON (starts at depth 3)
./build/pavilion_pt --scene cornell_lights --light-mode large_area --width 640 --height 480 \
  --spp 512 --max-depth 12 --rr-start 3 --seed 202 --save-pfm --out results/basic/b01_rr_on
```

| Configuration | Resolution & SPP | Render Time (192T) | Throughput | Linear RMSE vs RR OFF | PSNR (sRGB) | Rel. Mean Luminance Diff |
|---|---:|---:|---:|---:|---:|---:|
| RR OFF (`max_depth=12`) | `640×480`, 512 spp | **5.79 s** | 294.07 Mrays/s | 0.00000 (ref) | $\infty$ | 0.00% |
| RR ON (`rr_start=3`) | `640×480`, 512 spp | **3.28 s** (**1.77× faster**) | 311.18 Mrays/s | **0.02350** | **29.45 dB** | **+0.01%** |

![Russian Roulette Comparison](../results/comparisons/cmp_b01_russian_roulette.png)

**Conclusion**: Russian Roulette achieves a **1.77× wall-clock speedup** on the multi-bounce Cornell Box while matching the fixed-depth reference mean luminance to **+0.01%** (pure unbiased Monte Carlo convergence with zero energy loss).
