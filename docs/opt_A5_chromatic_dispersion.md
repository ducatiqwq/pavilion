# Optional Task A5: Chromatic Dispersion — Spectral Refraction & CIE 1931 Colorimetry (2 pts — Guancheng Du)

## 1. Overview & Motivation

Standard RGB path tracers evaluate Snell's law using a single wavelength-independent index of refraction $\eta$, causing glass prisms, crystal lenses, and gemstones to refract white light achromatically. In reality, optical glass obeys **normal dispersion** ($\mathrm{d}n / \mathrm{d}\lambda < 0$): shorter blue/violet wavelengths ($\lambda \approx 400\text{ nm}$) bend more steeply than longer red wavelengths ($\lambda \approx 700\text{ nm}$), splitting white light into a continuous visible rainbow spectrum!

We implement unbiased **Hero-Wavelength Stochastic Spectral Dispersion** integrated cleanly into our RGB path tracer using both the **Cauchy** and **3-Term Sellmeier** physical dispersion equations and analytic **CIE 1931 $2^\circ$ Standard Observer** color-matching curves.

---

## 2. Mathematical Formulation

### 2.1 Physical Dispersion Curves $n(\lambda)$ ($\lambda$ in $\mu\text{m}$)
1. **Cauchy Dispersion Equation** (optical flint prism & diamond):
   $$
   n(\lambda) = A + \frac{B}{\lambda^2} + \frac{C}{\lambda^4}
   $$
2. **3-Term Sellmeier Equation** (exact optical glass catalog — Schott BK7 crown & SF11 dense flint):
   $$
   n^2(\lambda) = 1 + \sum_{k=1}^{3} \frac{B_k\,\lambda^2}{\lambda^2 - C_k}
   $$

| Material Preset | Model | $n(656\text{ nm, C-red})$ | $n(588\text{ nm, d-yellow})$ | $n(486\text{ nm, F-blue})$ | Abbe Number $V_d$ |
|---|---|---:|---:|---:|---:|
| Schott BK7 Crown (`bk7_crown`) | Sellmeier | 1.5143 | 1.5168 | 1.5224 | 64.2 |
| Schott SF11 Dense Flint (`sf11_flint`) | Sellmeier | 1.7760 | 1.7847 | 1.8065 | 25.8 |
| Diamond (`diamond`) | Cauchy | 2.414 | 2.424 | 2.448 | 70.6 |
| Optical Flint Prism (`strong_prism_cauchy`) | Cauchy | 1.491 | 1.511 | 1.560 | — |

### 2.2 Stochastic Single-Wavelength Path Splitting & Energy-Neutral CIE 1931 Conversion
To remain 100% unbiased with **zero extra ray overhead** on non-dispersive paths:
1. Every ray starts polychromatic (`ray.wavelength_nm = 0.0f`).
2. The **first time** a ray encounters a dispersive dielectric surface (`mat.dispersion.is_dispersive()` and `--enable-dispersion 1`), it draws a random visible wavelength uniformly over $\lambda \sim \mathcal{U}(380, 780)\text{ nm}$ and locks `ray.wavelength_nm = lambda` for the remainder of that path (so entering AND exiting the prism/sphere use the exact same wavelength $\lambda$!).
3. We evaluate the analytic CIE 1931 XYZ color-matching functions $(\bar{x}(\lambda), \bar{y}(\lambda), \bar{z}(\lambda))$ (Wyman et al. 2013 piecewise-Gaussian fit), convert to linear sRGB via the standard D65 matrix, clamp negative out-of-gamut lobes, and multiply path throughput $\beta$ by the **energy-normalized spectral weight**:
   $$
   \mathbf{w}_{\text{RGB}}(\lambda) = \frac{\max\!\big(\mathbf{0},\; \mathbf{M}_{\text{XYZ}\to\text{sRGB}}\,[\bar{x}(\lambda), \bar{y}(\lambda), \bar{z}(\lambda)]^T\big)}{\frac{1}{400}\int_{380}^{780} \max\!\big(\mathbf{0},\; \mathbf{M}_{\text{XYZ}\to\text{sRGB}}\,[\bar{x}(\lambda'), \bar{y}(\lambda'), \bar{z}(\lambda')]^T\big)\,\mathrm{d}\lambda'}
   $$
   By construction, $\mathbb{E}_\lambda[\mathbf{w}_{\text{RGB}}(\lambda)] = (1, 1, 1)$ **identically**! Thus, when dispersion is zero ($n(\lambda) = \text{const}$), achromatic white light integrates back to pure neutral white with zero color tint!
4. Both Fresnel reflectance $F_r(\cos\theta_i, n(\lambda))$ and Snell's law refraction angle $\theta_t(\lambda)$ are evaluated at the exact wavelength-dependent IOR $n(\lambda)$.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| CIE 1931 XYZ, sRGB Normalization, Cauchy & Sellmeier | `src/core/spectrum.h` | `cie1931_xyz()`, `wavelength_to_rgb_weight()`, `DispersionParams::eval_ior()` |
| Per-Ray Wavelength Tracking | `src/core/ray.h` | `Ray::wavelength_nm` |
| Spectral Dielectric Sampling | `src/material/basic_bsdf.cpp` | `bsdf_sample()` under `MaterialType::Dielectric` |
| Path Throughput Spectral Lock-In | `src/integrator/pathtracer.cpp` | Updates `ray.wavelength_nm` & `throughput *= wavelength_to_rgb_weight(lambda)` |
| Optical Prism + SF11 + Diamond Benchmark | `src/scene/test_scenes.cpp` | `build_dispersion_prism()` |

---

## 4. Visual Validation (`dispersion_prism` Scene)

Our `dispersion_prism` optical bench places a **Cauchy triangular crystal prism** flanked by a **Schott SF11 dense flint sphere** (left) and a **Diamond sphere** (right) in front of crisp high-contrast white studio slit bars:

```bash
# Achromatic dielectric reference (dispersion OFF)
./build/pavilion_pt --scene dispersion_prism --enable-dispersion 0 --width 960 --height 540 --spp 384 --max-depth 12 --out results/opt_a/a5_dispersion_off

# Full spectral chromatic dispersion (dispersion ON)
./build/pavilion_pt --scene dispersion_prism --enable-dispersion 1 --width 960 --height 540 --spp 512 --max-depth 12 --out results/opt_a/a5_dispersion_on
```

![Chromatic Dispersion OFF vs ON Comparison](../results/comparisons/cmp_a5_dispersion.png)

**Observations**:
- **Left (`Dispersion OFF`)**: All refracted light bars through the prism, SF11 sphere, and diamond sphere remain strictly monochrome white/grey.
- **Right (`Dispersion ON`)**:
  - The center triangular prism splits the white background slit bars symmetrically into a **blazing, continuous full-spectrum rainbow (Red $\to$ Orange $\to$ Yellow $\to$ Green $\to$ Cyan $\to$ Blue $\to$ Violet)** with zero missing violet bands and casts a vivid prismatic caustic rainbow across the front prism base & checkered table!
  - Notice how the **left SF11 dense flint sphere** and **right high-IOR diamond sphere** exhibit realistic chromatic dispersion fringes ("fire") along their refracted light edges and curved caustic reflections!
