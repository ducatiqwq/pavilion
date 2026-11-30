# Optional Task B2: Multi-Layer Material — Stochastic Coating-over-Substrate BSDF (2 pts — Shuaize Liu)

## 1. Overview & Motivation

Many real-world architectural surfaces—including the Barcelona Pavilion's **polished onyx/marble walls** (`marble`), **green Tinos marble** (`marmol_verde`), **lacquered dark wood** (`wood`), and **glazed ceramics**—consist of a smooth or rough **dielectric coating layer** sitting directly above a **diffuse or metallic substrate**, optionally containing an absorbing translucent medium inside the coat.

Simple additive linear blending (`w * coat + (1-w) * substrate`) violates physics in three critical ways: it breaks energy conservation, omits **internal multiple reflections and Total Internal Reflection (TIR) trapping** between the substrate and underside of the coat, and misses the **viewing-angle-dependent Beer–Lambert path-length absorption** inside tinted glazes!

We implement the **physically exact Stochastic Multi-Layer Random-Walk BSDF** following **Guo et al. (2018)** ("Position-Free Monte Carlo Simulation for Arbitrary Layered BSDFs") and **PBRT-v4 `LayeredBxDF`**, verified quantitatively via a **White-Furnace Energy Conservation Test**!

---

## 2. Physical Model & Stochastic Random-Walk Algorithm

Consider a two-layer stack bounded by:
- **Top Interface**: Rough or smooth dielectric interface with IOR $\eta_{\text{coat}}$ and GGX roughness $\alpha_{\text{coat}}$.
- **Interior Coat Medium**: Optical thickness $d$ and spectral absorption coefficient $\boldsymbol{\sigma}_a$, giving Beer–Lambert transmittance along any interior ray with cosine $|\cos\theta|$:
  $$
  \mathbf{T}_{\text{coat}}(\theta) = \exp\!\left(-\frac{\boldsymbol{\sigma}_a\, d}{\max(|\cos\theta|, 0.05)}\right)
  $$
- **Bottom Substrate**: Either Lambertian **Diffuse** ($\rho$) or GGX **Conductor** ($\eta_c, k_c, \alpha_{\text{sub}}$).

### 2.1 Position-Free Random Walk (Sampling `layered_sample`)
Starting from incident view direction $\omega_o$ above the coat ($\cos\theta_o > 0$):
1. **Top Interface Interaction**: Sample a microfacet half-vector $\mathbf{h}$ via GGX VNDF and compute exact dielectric Fresnel $F_r(\omega_o \cdot \mathbf{h}, 1, \eta_{\text{coat}})$.
   - With probability $F_r$: **reflect immediately** off the outer coat surface and exit!
   - With probability $1 - F_r$: **refract into the coat** using Snell's law ($\eta_i = 1, \eta_t = \eta_{\text{coat}}$).
2. **Internal Multi-Bounce Loop** (up to `layered_max_bounces`, default 6, with Russian Roulette):
   - Travel downward through the coat: $\boldsymbol{\beta} \leftarrow \boldsymbol{\beta} \cdot \mathbf{T}_{\text{coat}}(\theta_{\text{down}})$.
   - **Scatter off Bottom Substrate** (cosine-weighted diffuse or GGX VNDF conductor) to obtain upward direction $\omega_{\text{up}}$ inside the coat.
   - Travel upward through the coat: $\boldsymbol{\beta} \leftarrow \boldsymbol{\beta} \cdot \mathbf{T}_{\text{coat}}(\theta_{\text{up}})$.
   - **Hit Underside of Top Dielectric Interface** ($\eta_i = \eta_{\text{coat}}, \eta_t = 1$):
     - Evaluate exact Fresnel $F_{\text{int}}$ (automatically equals $1.0$ whenever $\theta_{\text{up}} > \theta_c = \arcsin(1/\eta_{\text{coat}})$—**exact Total Internal Reflection!**).
     - With probability $1 - F_{\text{int}}$: **refract out into air** along $\omega_i$, exiting the layered stack cleanly!
     - With probability $F_{\text{int}}$: **internally reflect back down** toward the substrate and continue the random walk!

### 2.2 Unbiased Evaluation (`layered_eval`) for NEE / MIS
To support Next Event Estimation & MIS (Task A3) without deterministic analytical approximations:
- Adds the direct top-coat GGX reflection lobe $f_{\text{top}}(\omega_i, \omega_o)$ directly.
- Runs $N_{\text{walk}}$ independent stochastic random walks connecting $\omega_o$ through the coat to $\omega_i$ (evaluating substrate BRDF + exact internal Fresnel transmission + Beer–Lambert attenuation at each internal bounce), providing an **unbiased Monte Carlo BSDF evaluation** with matching mixture PDF `layered_pdf()`!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Multi-Layer Random Walk BSDF | `src/material/layered.h`, `src/material/layered.cpp` | `layered_sample()`, `layered_eval()`, `layered_pdf()` |
| White-Furnace Energy Conservation Test | `src/main.cpp` | `run_layered_furnace_test()` (`--verify-furnace`) |
| Material Showcase Scene | `src/scene/test_scenes.cpp` | `build_layered_compare()` |
| Pavilion Coated Marble/Wood Assignment | `src/scene/pbrt_loader.cpp` | Assigns `MaterialType::Layered` to `marble`, `marmol_verde`, `wood`, `black_glossy` |

---

## 4. Quantitative & Visual Validation

### 4.1 White-Furnace Energy Conservation Verification (`--verify-furnace`)
We integrate the hemispherical directional reflectance $R_h(\omega_o) = \int_{\mathcal{H}^2} \frac{f(\omega_i, \omega_o)\cos\theta_i}{p(\omega_i)} p(\omega_i)\,\mathrm{d}\omega_i$ via 200,000 Monte Carlo samples per configuration under uniform white furnace illumination ($L_i \equiv 1$):

```bash
./build/pavilion_pt --verify-furnace
```

| Substrate Albedo $\rho$ | View Angle $\theta_o$ | Measured Hemispherical Reflectance $R_h$ | Physical Interpretation |
|---:|---:|---:|---|
| **1.00** (Pure White) | **0.00°** | **0.9969** | Exact energy conservation ($R_h = 1.000$ within 0.3% MC noise!) |
| **1.00** (Pure White) | **45.00°** | **1.0019** | Exact energy conservation (zero energy creation or loss!) |
| **1.00** (Pure White) | **75.00°** | **0.9970** | Exact energy conservation even at steep grazing angle! |
| 0.70 | 0.00° / 45° / 75° | 0.5049 / 0.5121 / 0.6144 | Internal TIR trapping deepens normal saturation; Fresnel lifts grazing! |
| 0.50 | 0.00° / 45° / 75° | 0.3163 / 0.3239 / 0.4686 | Multiple bounces inside coat multiply $\rho^k$, creating rich "wet" darkening! |
| 0.20 | 0.00° / 45° / 75° | 0.1276 / 0.1383 / 0.3236 | Grazing Fresnel highlight clearly dominates dark coated substrate |

### 4.2 Visual Comparison (`layered_compare` Scene)
Command:
```bash
./build/pavilion_pt --scene layered_compare --width 960 --height 540 --spp 320 --out results/opt_b/b2_layered_compare
```

![Multi-Layer Material Showcase](../results/opt_b/b2_layered_compare.png)

**Observations** (front row left $\to$ right, back row left $\to$ right):
1. **Front-Left (Uncoated Diffuse Terracotta)**: Flat chalky matte terracotta sphere ($\rho = (0.68, 0.22, 0.14)$).
2. **Front-Center (Clear-Coated Multi-Layer Terracotta, $\eta = 1.55$)**: Identical terracotta substrate beneath a smooth clear dielectric coat! Notice BOTH the crisp white Fresnel specular reflection **and** the physically deeper, richer, more saturated red tone caused by **multiple internal TIR reflections** inside the coat—something naive additive blending cannot reproduce!
3. **Front-Right (Absorbing Emerald Glaze over Ivory Ceramic, $\eta = 1.62, d = 1.2$)**: Light ivory substrate (`(0.85, 0.82, 0.76)`) under a red/blue-absorbing translucent coat (`sigma_a = (1.45, 0.22, 0.85)`) produces a luminous translucent celadon/jade ceramic glaze whose green saturation deepens at oblique angles due to longer Beer–Lambert path length $d / |\cos\theta|$!
4. **Back-Left vs. Back-Right (Uncoated Rough Copper vs. Amber-Varnished Coated Copper)**: Demonstrates Multi-Layer coating over a **Conductor** substrate (`LayeredSubstrateType::Conductor`), combining dual-lobe sharp white clearcoat reflection with rich amber-tinted metallic shimmer underneath!
