# Optional Task B6: Inhomogeneous Volume Rendering — Unbiased Delta Tracking & Ratio Tracking (1 pt — Shuaize Liu)

## 1. Overview & Motivation

Real participating media—rising morning mist hovering over the Barcelona Pavilion's reflecting pool, wispy 3D cumulus clouds, and exponentially stratified ground fog—have **spatially varying density** $\rho(\mathbf{x})$ so $\boldsymbol{\sigma}_t(\mathbf{x}) = \rho(\mathbf{x})\,\boldsymbol{\sigma}_{t,\text{base}}$.

Because the optical depth integral $\tau(a, b) = \int_a^b \sigma_t(\mathbf{x}(t))\,\mathrm{d}t$ has no closed form for general 3D procedural density fields, naive fixed-step ray marching introduces deterministic step-size **quadrature bias** that misses sharp density edges or requires tiny steps. Instead, we implement **exact, completely unbiased null-scattering Monte Carlo tracking** (Woodcock 1965; Novák, Selle & Jarosz 2014):
1. **Delta Tracking (Woodcock Tracking)** for unbiased free-flight distance sampling inside arbitrary 3D density fields.
2. **Ratio Tracking** for low-variance, strictly **unbiased transmittance estimation** along shadow/NEE rays.
3. **Analytical & Deterministic Ray-Marching Convergence Verification (`--verify-volume`)** proving exact $O(1/\sqrt{N})$ unbiased convergence of Ratio Tracking vs. $O(\Delta t^2)$ deterministic bias of Ray Marching!

---

## 2. Mathematical Derivation

### 2.1 Virtual "Null" Matter Augmentation (Homogenization)
Given a bounding majorant extinction $\bar{\sigma}_t \ge \max_{\mathbf{x} \in \mathcal{B}} \sigma_t(\mathbf{x})$, we add fictitious **null particles** with density $\sigma_n(\mathbf{x}) = \bar{\sigma}_t - \sigma_t(\mathbf{x}) \ge 0$ whose phase function is a pure forward delta ($\omega' = \omega$, leaving rays completely unchanged). The augmented total extinction $\sigma_t(\mathbf{x}) + \sigma_n(\mathbf{x}) \equiv \bar{\sigma}_t$ is now **spatially homogeneous**!

### 2.2 Delta Tracking (Free-Flight Sampling)
Inside the volume segment $[t_{\text{enter}}, t_{\text{exit}}]$:
1. Advance by an exponential step drawn from the constant majorant: $t \leftarrow t - \frac{\ln(1 - \xi_1)}{\bar{\sigma}_t}$.
2. If $t \ge t_{\text{exit}}$, the ray passes cleanly through the medium with zero real collision!
3. Evaluate local density $\sigma_t(\mathbf{x}(t))$ and accept as a **real collision** with probability $P_{\text{real}} = \frac{\sigma_t(\mathbf{x}(t))}{\bar{\sigma}_t}$:
   - If $\xi_2 < P_{\text{real}}$: return scatter event at $\mathbf{x}(t)$ with weight $\alpha = \frac{\boldsymbol{\sigma}_s}{\boldsymbol{\sigma}_t}$.
   - Otherwise (**null collision**): continue marching forward unchanged!

### 2.3 Ratio Tracking (Unbiased Transmittance Estimator, Novák et al. 2014)
For shadow rays (`Medium::transmittance()`), Delta Tracking yields a high-variance binary `{0, 1}` estimator. **Ratio Tracking** replaces binary rejection at every sampled tentative collision $t_k$ with the exact analytical probability of a null collision:

$$
\hat{\mathbf{T}}_r = \prod_{k=1}^{K} \left(1 - \frac{\boldsymbol{\sigma}_t(\mathbf{x}(t_k))}{\bar{\sigma}_t}\right)
$$

Because every factor lies in $[0, 1]$ and $\mathbb{E}[\hat{\mathbf{T}}_r] = \exp\!\left(-\int \boldsymbol{\sigma}_t(\mathbf{x}(t))\,\mathrm{d}t\right)$ **identically** with **zero discretization bias**, Ratio Tracking delivers smooth, noise-free soft volumetric self-shadowing across clouds and fog!

### 2.4 Implemented 3D Density Fields (`DensityFieldType`)
- `ExpHeightFog`: Analytically integrable exponential stratification $\rho(y) = e^{-k(y - y_{\min})}$ (used both visually and for our exact analytical transmittance benchmark!).
- `TurbulentCloud`: Soft spherical falloff modulated by multi-octave 3D fBM noise (`fbm_3d`) for billowing 3D cloud plumes with soft volumetric self-shadowing.
- `HeightFogFBM`: Ground-hugging exponential fog modulated by 3D fBM wisps—used directly in `pavilion_mist`!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| 3D Value Noise & fBM | `src/texture/procedural.h`, `src/texture/procedural.cpp` | `value_noise_3d()`, `fbm_3d()` |
| Density Fields, Delta/Ratio Tracking & Analytical/RayMarch Verifiers | `src/medium/medium.h`, `src/medium/medium.cpp` | `Medium::eval_density()`, `Medium::sample()`, `Medium::transmittance()`, `Medium::transmittance_raymarch()`, `Medium::transmittance_analytical_exp()` |
| Convergence Verification Suite | `src/main.cpp` | `run_volume_convergence_check()` (`--verify-volume`) |
| Standalone & Pavilion Mist Scenes | `src/scene/test_scenes.cpp` | `build_volume_inhomo()`, `pavilion_mist` |

---

## 4. Quantitative Convergence & Visual Validation

### 4.1 Analytical Verification: Unbiased Ratio Tracking vs. Deterministic Ray Marching (`--verify-volume`)
We test 400 random oblique rays through `ExpHeightFog`, comparing against the exact closed-form integral $\tau = \int_{t_0}^{t_1} \sigma_t e^{-k(y_0 + d_y t - y_{\min})}\,\mathrm{d}t$:

```bash
./build/pavilion_pt --verify-volume
```

| Ratio Tracking Samples $N$ | Mean Signed Bias | RMSE vs. Analytical | Convergence Rate |
|---:|---:|---:|---|
| 1 | -0.000853 | 0.071706 | Baseline |
| 4 | +0.003202 | 0.033404 | $2.15\times$ (theory $2.0\times$) |
| 16 | -0.000936 | 0.013909 | $2.40\times$ (theory $2.0\times$) |
| 64 | -0.000178 | 0.006837 | $2.03\times$ (theory $2.0\times$) |
| 256 | -0.000389 | 0.003389 | $2.02\times$ (theory $2.0\times$) |
| **1024** | **+0.000065** | **0.001721** | **$1.97\times$ — Exact $O(1/\sqrt{N})$ unbiased!** |

| Deterministic Ray Marching Step $\Delta t$ | Mean Signed Bias | RMSE vs. Analytical | Behavior |
|---:|---:|---:|---|
| 2.000 | +0.000193 | 0.000291 | Systematic $O(\Delta t^2)$ positive midpoint bias |
| 1.000 | +0.000054 | 0.000083 | $3.5\times$ smaller |
| 0.500 | +0.000014 | 0.000022 | $3.8\times$ smaller |
| 0.200 | +0.000002 | 0.000004 | $5.5\times$ smaller |
| 0.050 / 0.010 | 0.000000 | 0.000000 | Converges to exact analytical integral |

### 4.2 Visual Comparison: Homogeneous vs. Exp Height Fog vs. 3D Turbulent Cloud (`volume_inhomo`)
```bash
./build/pavilion_pt --scene volume_inhomo --vol-field homo  --width 720 --height 500 --spp 256 --out results/opt_b/b6_vol_homo_ref
./build/pavilion_pt --scene volume_inhomo --vol-field exp   --width 720 --height 500 --spp 256 --out results/opt_b/b6_vol_exp_fog
./build/pavilion_pt --scene volume_inhomo --vol-field cloud --width 720 --height 500 --spp 320 --out results/opt_b/b6_vol_cloud
```

![Inhomogeneous Volume Comparison](../results/comparisons/cmp_b6_volume_inhomo.png)

*Left: Uniform constant-density cube (sharp box boundary). Center: Exponentially decaying ground fog (dense at floor plinth, fading smoothly upward). Right: 3D billowing fBM cumulus cloud with warm right-key lighting, cool blue left-rim lighting, and soft volumetric self-shadowing rendered cleanly by unbiased Delta + Ratio Tracking!*

### 4.3 Barcelona Pavilion Integration (`pavilion_mist`)
```bash
./build/pavilion_pt --scene pavilion_mist --width 1280 --height 680 --spp 256 --out results/pavilion/pavilion_mist
```

![Barcelona Pavilion Morning Mist](../results/pavilion/pavilion_mist.png)
