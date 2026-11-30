# Basic Task B02: Transmissive Dielectric Material (Fresnel Reflection, Refraction & TIR)

## 1. Overview & Objectives

This task implements a physically accurate **smooth transmissive dielectric BSDF** (`MaterialType::Dielectric`) supporting transparent media such as architectural glass (`glass_architectural`, $\eta = 1.52$) and the Barcelona Pavilion's reflecting pool (`water`, $\eta = 1.333$). Key physical requirements:
- Exact **unpolarized Fresnel dielectric equations** (not merely Schlick approximation) governing the reflection/refraction energy split.
- Exact **Snell's law refraction** with automatic front-face vs. back-face IOR ratio inversion ($\eta_i / \eta_t$).
- Exact **Total Internal Reflection (TIR)** when light exits a denser medium above the critical angle $\theta_c = \arcsin(\eta_t / \eta_i)$.
- **Non-symmetric radiance scaling** $(\eta_i / \eta_t)^2$ on refraction (essential for energy conservation in radiance transport) and proper tracking of `eta_scale` for Russian Roulette.

---

## 2. Mathematical Background

### 2.1 Snell's Law & Critical Angle (TIR)
When a ray with unit outgoing direction $\omega_o$ (pointing *away* from the hit point toward the viewer) strikes a smooth interface with unit outward normal $\mathbf{n}$:
- If $\omega_o \cdot \mathbf{n} > 0$, the ray is **entering** the medium: $\eta_i = 1.0$, $\eta_t = \eta$, $\mathbf{n}' = \mathbf{n}$.
- If $\omega_o \cdot \mathbf{n} < 0$, the ray is **exiting** the medium: $\eta_i = \eta$, $\eta_t = 1.0$, $\mathbf{n}' = -\mathbf{n}$.

Let $\eta_{\text{rel}} = \eta_i / \eta_t$ and $\cos\theta_i = |\omega_o \cdot \mathbf{n}'|$. By Snell's law:

$$
\sin^2\theta_t = \eta_{\text{rel}}^2 (1 - \cos^2\theta_i)
$$

- If $\sin^2\theta_t \ge 1$, **Total Internal Reflection** occurs ($F_r = 1.0$) and the ray reflects purely along $\omega_r = 2(\omega_o \cdot \mathbf{n}')\mathbf{n}' - \omega_o$.
- Otherwise, $\cos\theta_t = \sqrt{1 - \sin^2\theta_t}$ and the transmitted direction is:

$$
\omega_t = -\eta_{\text{rel}}\,\omega_o + (\eta_{\text{rel}}\cos\theta_i - \cos\theta_t)\,\mathbf{n}'
$$

### 2.2 Exact Unpolarized Fresnel Reflectance
For parallel ($r_\parallel$) and perpendicular ($r_\perp$) polarizations:

$$
r_\parallel = \frac{\eta_t \cos\theta_i - \eta_i \cos\theta_t}{\eta_t \cos\theta_i + \eta_i \cos\theta_t}, \qquad
r_\perp = \frac{\eta_i \cos\theta_i - \eta_t \cos\theta_t}{\eta_i \cos\theta_i + \eta_t \cos\theta_t}
$$

$$
F_r(\cos\theta_i, \eta_i, \eta_t) = \frac{1}{2}\left(r_\parallel^2 + r_\perp^2\right)
$$

### 2.3 Stochastic Fresnel Importance Sampling & Radiance Scaling
We stochastically choose reflection with probability $p_r = F_r$ and refraction with probability $p_t = 1 - F_r$:
- **Reflection**: $\text{weight} = \frac{F_r}{p_r} = 1$, ray offset to the **same** side of $\mathbf{n}_g$.
- **Refraction**: For radiance transport (camera rays), solid angle compresses across the boundary by $(\eta_i/\eta_t)^2$, so:
  $$
  \text{weight} = \mathbf{T}_{\text{tint}} \cdot \frac{1 - F_r}{1 - p_r} \cdot \left(\frac{\eta_i}{\eta_t}\right)^2 = \mathbf{T}_{\text{tint}} \cdot \left(\frac{\eta_i}{\eta_t}\right)^2
  $$
  and the ray origin is offset to the **opposite** side of $\mathbf{n}_g$ (`dot(wi, ng) < 0`). Notice that upon exiting a solid glass object back into air, the two factors $(\frac{1}{\eta})^2 \cdot (\frac{\eta}{1})^2 = 1$ cancel cleanly!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Exact Fresnel Dielectric | `src/material/bsdf.h` | `fresnel_dielectric(cos_theta_i, eta_i, eta_t)` |
| Vector Refraction Helper | `src/core/math.h` | `refract_dir(wo, n, eta_ratio, wt)` |
| Dielectric Sampling & Dispersion Hook | `src/material/basic_bsdf.cpp` | `bsdf_sample()` under `MaterialType::Dielectric` |
| Side-Aware Ray Offset & `eta_scale` | `src/integrator/pathtracer.cpp` | `offset_ray_origin(si.p, si.ng, wi)`, `eta_scale *= bs.eta_ratio` |

---

## 4. Visual Verification & Pavilion Integration

### 4.1 Standalone Dielectric Validation (`basic_materials`)
Command:
```bash
./build/pavilion_pt --scene basic_materials --width 960 --height 540 --spp 256 --out results/basic/b01_b02_materials
```

![Basic Materials Dielectric Sphere](../results/basic/b01_b02_materials.png)

Observe on the right glass sphere ($\eta = 1.52$):
1. **Inverted refracted image** of the cyan sphere positioned behind it, distorted radially according to Snell's law.
2. **Fresnel grazing boost**: the center transmits almost transparently (~4% reflectance at normal incidence), while the silhouette rim gleams with high Fresnel reflection and internal TIR caustics.
3. **Caustic bright patch** focused on the checkerboard floor directly beneath the glass sphere.

### 4.2 Barcelona Pavilion Water Pool & Architectural Glass
In the Barcelona Pavilion (`pavilion_day`, `pavilion_closeup_pool`), both the architectural glass curtain walls ($\eta = 1.52$) and the reflecting pool water surface ($\eta = 1.333$, paired with normal mapping from [Optional Task B3](./opt_B3_normal_mapping.md)) use this exact dielectric BSDF. Notice in the pool close-up how grazing angles reflect the travertine portico and sky while steeper viewing angles transmit cleanly to reveal the refracted underwater river pebbles:

![Pavilion Pool Dielectric Refraction & Reflection](../results/pavilion/pavilion_closeup_pool.png)
