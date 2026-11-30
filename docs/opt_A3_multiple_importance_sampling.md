# Optional Task A3: Multiple Importance Sampling — Veach MIS (2 pts — Guancheng Du)

## 1. Overview & Motivation

Single-strategy Monte Carlo sampling inevitably suffers extreme variance on certain light–material combinations:
- **BSDF Importance Sampling Only (`--integrator bsdf`)**: Excels on near-mirror glossy surfaces looking at large soft emitters, but produces catastrophic noise on rough/matte surfaces lit by small intense lights (almost no BSDF rays ever land on a tiny emitter).
- **Light Sampling / Next Event Estimation Only (`--integrator nee`)**: Excels on diffuse surfaces and tiny high-intensity lights (like the Barcelona Pavilion sun or night candles), but produces terrible variance on low-roughness glossy surfaces lit by large area lights (most points sampled on the large light lie far outside the narrow GGX specular lobe!).

Following **Eric Veach (1997)**, we unify **BSDF sampling** and **Light/Environment sampling (NEE)** with **Multiple Importance Sampling (MIS)** using both the **Balance Heuristic** ($\beta = 1$) and the **Power Heuristic** ($\beta = 2$), achieving low variance across *every* combination of emitter size and surface roughness simultaneously.

---

## 2. Mathematical Formulation

Given two sampling strategies $p_1(\omega)$ (light/environment NEE) and $p_2(\omega)$ (BSDF sampling) with 1 sample drawn from each per bounce, the combined unbiased MIS estimator is:

$$
\hat{I}_{\text{MIS}} = w_1(\omega_1)\,\frac{f(\omega_1)}{p_1(\omega_1)} + w_2(\omega_2)\,\frac{f(\omega_2)}{p_2(\omega_2)}
$$

where the weighting functions satisfy the partition of unity $w_1(\omega) + w_2(\omega) = 1$ whenever $f(\omega) \ne 0$:

- **Balance Heuristic ($\beta = 1$)**:
  $$
  w_i^{\text{bal}}(\omega) = \frac{p_i(\omega)}{p_1(\omega) + p_2(\omega)}
  $$
- **Power Heuristic ($\beta = 2$, default)**:
  $$
  w_i^{\text{pow}}(\omega) = \frac{p_i(\omega)^2}{p_1(\omega)^2 + p_2(\omega)^2}
  $$

### Critical Unbiasedness Invariants Verified in Our Integrator
1. **Unified Solid-Angle PDFs**: Both `Scene::light_pdf_area/env()` and `bsdf_pdf()` return probability densities strictly in **solid angle** ($\mathrm{sr}^{-1}$) including light-selection discrete probabilities ($p_{\text{choose}}$).
2. **Exact Delta-Event Handling**: When a bounce comes from a Dirac delta BSDF (`Mirror`, `Dielectric`, `prev_was_delta = true`), NEE is skipped at that vertex (`p_light` cannot match a delta direction), and the next emitter hit receives MIS weight **`w = 1.0`**. Conversely, delta lights (`PointLight`) receive NEE MIS weight **`w = 1.0`** since BSDF sampling has probability 0 of hitting them.
3. **Zero Double-Counting**: Direct emission hit on primary rays (`depth == 0`) or after delta bounces adds full $L_e$; on non-delta bounces under `MIS`, it adds $w_{\text{bsdf}} \cdot L_e$ while `NEEOnly` suppresses indirect emitter hits entirely (`w = 0`).

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Balance & Power Heuristic Weights | `src/integrator/pathtracer.h` | `mis_weight(pdf_a, pdf_b, heuristic)` |
| Three Integrator Modes (`BSDFOnly`, `NEEOnly`, `MIS`) | `src/integrator/pathtracer.cpp` | `PathTracer::trace_path()`, `PathTracer::estimate_direct_surface()` |
| Exact Light & EnvMap Solid-Angle PDFs | `src/light/light.cpp`, `src/light/envmap.cpp` | `AreaLight::pdf_li()`, `EnvMap::pdf()` |
| Exact Analytic BSDF PDFs | `src/material/basic_bsdf.cpp`, `principled.cpp`, `layered.cpp` | `bsdf_pdf()`, `principled_pdf()`, `layered_pdf()` |
| Classic Veach 4-Light / 4-Plate Scene | `src/scene/test_scenes.cpp` | `build_veach_mis()` |

---

## 4. Quantitative & Visual Validation (Classic Veach 1997 Benchmark)

Our `veach_mis` scene places **4 spherical area lights** of increasing radius (`r = 0.045, 0.135, 0.32, 0.72`) with **equal total emitted power** above **4 tilted metallic plates** of increasing GGX roughness (`0.025, 0.085, 0.22, 0.48`).

```bash
# Ground-truth reference (2048 spp MIS)
./build/pavilion_pt --scene veach_mis --integrator mis --mis-heuristic power --width 800 --height 600 --spp 2048 --max-depth 4 --save-pfm --out results/opt_a/a3_veach_ref

# Equal-SPP (32 spp) comparison
./build/pavilion_pt --scene veach_mis --integrator bsdf --width 800 --height 600 --spp 32 --max-depth 4 --save-pfm --out results/opt_a/a3_veach_bsdf_32
./build/pavilion_pt --scene veach_mis --integrator nee  --width 800 --height 600 --spp 32 --max-depth 4 --save-pfm --out results/opt_a/a3_veach_nee_32
./build/pavilion_pt --scene veach_mis --integrator mis --mis-heuristic balance --width 800 --height 600 --spp 32 --max-depth 4 --save-pfm --out results/opt_a/a3_veach_mis_balance_32
./build/pavilion_pt --scene veach_mis --integrator mis --mis-heuristic power   --width 800 --height 600 --spp 32 --max-depth 4 --save-pfm --out results/opt_a/a3_veach_mis_power_32
```

### Measured Error vs. 2,048-spp Reference (Linear `.pfm` Radiance)

| Strategy | Regime | SPP | Wall Time (192T) | Linear RMSE | sRGB RMSE | PSNR (dB) |
|---|---|---:|---:|---:|---:|---:|
| BSDF Sampling Only | Equal SPP | 32 | 0.14 s | 0.79356 | 0.32624 | 9.73 dB |
| NEE / Light Sampling Only | Equal SPP | 32 | 0.22 s | 0.55891 | 0.13932 | 17.12 dB |
| **MIS Balance Heuristic ($\beta=1$)** | Equal SPP | 32 | 0.22 s | **0.34031** | 0.11536 | 18.76 dB |
| **MIS Power Heuristic ($\beta=2$)** | Equal SPP | 32 | 0.21 s | **0.34708** | **0.11358** | **18.89 dB** |
| BSDF Sampling Only | Equal Time | 64 | 0.27 s | 0.74670 | 0.30279 | 10.38 dB |
| NEE / Light Sampling Only | Equal Time | 48 | 0.32 s | 0.50430 | 0.11734 | 18.61 dB |
| **MIS Power Heuristic ($\beta=2$)** | **Equal Time** | **32** | **0.23 s** | **0.34368** | **0.11371** | **18.88 dB** |

![Veach MIS Equal-SPP Comparison](../results/comparisons/cmp_a3_veach_mis.png)

**Analysis**:
- **BSDF Only (Top-Left)**: Clean highlight of the huge right light on the near-mirror top plate, but utterly noisy on the small left lights and rough bottom plates (9.73 dB).
- **NEE Only (Top-Right)**: Clean diffuse floor and small lights, but severely noisy on the smooth top plate reflecting the large right light (17.12 dB).
- **MIS Power Heuristic (Bottom-Left)**: Automatically selects the superior strategy at every pixel—clean across **all 4 lights and all 4 plates simultaneously**, beating both BSDF-only (+9.16 dB) and NEE-only (+1.77 dB) at equal SPP AND beating 2×-SPP BSDF-only and 1.5×-SPP NEE-only in **less wall-clock time**!
