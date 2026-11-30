# Optional Task A2: HDR Environment Lighting & Importance Sampling (2 pts — Guancheng Du)

## 1. Overview & Motivation

Real outdoor architectural scenes like the Barcelona Pavilion are illuminated by **High Dynamic Range (HDR) environment maps** (`sky.exr`, `night.exr`, and our custom `sky_warm.pfm`). In `sky.exr`, the Mediterranean sun disk occupies less than $0.005\%$ of the sphere yet reaches peak radiance **`18,706.2`**—over **430,000× brighter** than the median sky pixel (`0.0429`)!

Sampling directions uniformly over the sphere almost never hits the sun disk, causing catastrophic variance, missing shadows, and heavy fireflies. We implement **exact 2D Marginal–Conditional Luminance & Solid-Angle Importance Sampling** supporting **both**:
1. **PBRT-v4 Equal-Area Octahedral Mapping** (Clarberg 2008, constant solid-angle Jacobian $J = 4\pi$, natively used by `barcelona-pavilion/textures/sky.exr` & `night.exr`), and
2. **Equirectangular Lat–Long Mapping** ($2:1$ spherical coordinates with exact $\sin\theta$ solid-angle Jacobian weighting, verified on `sky_latlong.pfm`).

---

## 2. Mathematical Derivation

### 2.1 Spherical Projections & Solid-Angle Jacobians
1. **Equal-Area Octahedral Mapping** (`EnvMapProjection::Octahedral`):
   Maps the unit sphere $\mathcal{S}^2$ bijectively onto $[0, 1]^2$ with **uniform area preservation** everywhere (zero polar distortion):
   $$
   \mathrm{d}\omega = 4\pi\,\mathrm{d}u\,\mathrm{d}v \quad \Longrightarrow \quad p_\omega(\omega) = \frac{p_{uv}(u, v)}{4\pi}
   $$
2. **Equirectangular Lat–Long Mapping** (`EnvMapProjection::LatLong`):
   Maps $(u, v) \in [0, 1]^2 \mapsto (\phi, \theta) = (2\pi u, \pi v)$, where the spherical surface element shrinks toward the poles:
   $$
   \mathrm{d}\omega = 2\pi^2 \sin\theta\,\mathrm{d}u\,\mathrm{d}v \quad \Longrightarrow \quad p_\omega(\omega) = \frac{p_{uv}(u, v)}{2\pi^2 \sin\theta}
   $$

### 2.2 2D Piecewise-Constant Marginal–Conditional Inversion Sampling
For an $W \times H$ HDR image with linear RGB radiance $L(x, y)$, we assign each pixel weight proportional to **luminance $\times$ solid-angle Jacobian**:

$$
f(x, y) = \mathrm{Lum}\!\big(L(x, y)\big) \cdot J(y), \qquad
J(y) = \begin{cases} 1, & \text{Octahedral} \\ \sin\!\big(\pi (y + 0.5)/H\big), & \text{Lat–Long} \end{cases}
$$

We precompute:
- **Conditional row CDFs** $P(x \mid y)$ for each row $y \in \{0, \dots, H-1\}$ and row averages $I_y = \frac{1}{W} \sum_{x=0}^{W-1} f(x, y)$.
- **Marginal row CDF** $P(y)$ over rows with global average $I_{\text{tot}} = \frac{1}{H} \sum_{y=0}^{H-1} I_y$.

To draw a sample from $\mathbf{u} = (\xi_1, \xi_2) \in [0, 1)^2$:
1. Binary-search `marginal_cdf_` with $\xi_2$ to select row $y$ and sub-texel offset $v \in [y/H, (y+1)/H]$.
2. Binary-search `conditional_cdf_[y]` with $\xi_1$ to select column $x$ and sub-texel offset $u \in [x/W, (x+1)/W]$.
3. Map $(u, v) \mapsto \omega_{\text{light}} \mapsto \omega_{\text{world}}$ via the projection inverse and light-to-world transform.
4. Compute the exact matching PDF (used identically by `EnvMap::pdf()` for MIS in Task A3!):
   $$
   p_{uv}(u, v) = \frac{f(x, y)}{I_{\text{tot}}}, \qquad
   p_\omega(\omega) = \begin{cases} \dfrac{p_{uv}(u, v)}{4\pi}, & \text{Octahedral} \\[8pt] \dfrac{p_{uv}(u, v)}{2\pi^2 \sin\theta}, & \text{Lat–Long} \end{cases}
   $$

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Equal-Area Octahedral Bijection | `src/light/envmap.cpp` | `EnvMap::equal_area_sphere_to_square()`, `EnvMap::equal_area_square_to_sphere()` |
| 2D Marginal/Conditional CDF Builder | `src/light/envmap.cpp` | `EnvMap::build_distribution()` |
| Uniform & Importance Sampling + Exact PDF | `src/light/envmap.h`, `src/light/envmap.cpp` | `EnvMap::eval()`, `EnvMap::sample()`, `EnvMap::pdf()` |
| OpenEXR ZIP-HALF Decoder & Lat-Long / Warm Sky Gen | `scripts/prepare_assets.py` | `read_exr_zip_half()`, `build_warm_sky_and_latlong()` |
| MIS Integration with BSDF | `src/integrator/pathtracer.cpp` | Environment NEE + background miss MIS weight |

---

## 4. Quantitative & Visual Validation (`hdr_envmap` Scene)

We render `hdr_envmap` (diffuse white, mirror chrome, and glossy blue spheres illuminated purely by Barcelona Pavilion's real `sky.exr` with max radiance `18,706.2`) using **Uniform Sphere Sampling** vs. **2D Luminance Importance Sampling** (both Octahedral and Lat–Long) against a **1,024-spp Reference**:

```bash
# Reference (1024 spp)
./build/pavilion_pt --scene hdr_envmap --env-proj octahedral --env-sampling importance --width 640 --height 360 --spp 1024 --save-pfm --out results/opt_a/a2_hdr_ref

# Uniform vs Importance comparison (16, 64, 256 spp) + LatLong verification
./build/pavilion_pt --scene hdr_envmap --env-proj octahedral --env-sampling uniform    --width 640 --height 360 --spp 64 --save-pfm --out results/opt_a/a2_hdr_uniform_64
./build/pavilion_pt --scene hdr_envmap --env-proj octahedral --env-sampling importance --width 640 --height 360 --spp 64 --save-pfm --out results/opt_a/a2_hdr_imp_64
./build/pavilion_pt --scene hdr_envmap --env-proj latlong    --env-sampling importance --width 640 --height 360 --spp 64 --save-pfm --out results/opt_a/a2_hdr_latlong_imp_64
```

### Measured Error vs. 1,024-spp Reference (from Linear `.pfm` Radiance)

| Sampling Strategy | Projection | SPP | Linear RMSE | sRGB RMSE | PSNR (dB) | RMSE Reduction vs. Uniform |
|---|---|---:|---:|---:|---:|---:|
| Uniform Sphere | Octahedral | 16 | 0.53748 | 0.25416 | 11.90 dB | 1.00× |
| **2D Luminance Importance** | **Octahedral** | **16** | **0.28314** | **0.03864** | **28.26 dB** | **6.58× lower sRGB RMSE (+16.36 dB!)** |
| Uniform Sphere | Octahedral | 64 | 0.62019 | 0.24457 | 12.23 dB | 1.00× |
| **2D Luminance Importance** | **Octahedral** | **64** | **0.28515** | **0.02246** | **32.97 dB** | **10.89× lower sRGB RMSE (+20.74 dB!)** |
| Uniform Sphere | Lat–Long | 64 | 0.64837 | 0.24451 | 12.23 dB | 1.00× |
| **2D $\sin\theta$ Importance** | **Lat–Long** | **64** | **0.30075** | **0.02539** | **31.91 dB** | **9.63× lower sRGB RMSE (+19.68 dB!)** |
| Uniform Sphere | Octahedral | 256 | 0.80969 | 0.24111 | 12.36 dB | 1.00× |
| **2D Luminance Importance** | **Octahedral** | **256** | **0.30465** | **0.01739** | **35.19 dB** | **13.86× lower sRGB RMSE (+22.83 dB!)** |

![HDR Environment Lighting Uniform vs Importance Comparison](../results/comparisons/cmp_a2_hdr_envmap.png)

**Analysis**: Under uniform sampling, even at 64–256 spp most pixels never sample the tiny $18{,}706$-radiance sun disk, resulting in severe under-illumination, missing sun shadows, and explosive fireflies whenever a rare ray happens to strike the sun (which is why unclipped linear RMSE of uniform sampling even *increases* temporarily when a 18,706 outlier hits!). With 2D Luminance Importance Sampling (both Octahedral and Lat–Long $\sin\theta$), crisp direct sun shadows and bright sky reflections converge cleanly at just **16–64 spp**, achieving a **>20 dB PSNR improvement (~118× variance reduction at 64 spp!)**.
