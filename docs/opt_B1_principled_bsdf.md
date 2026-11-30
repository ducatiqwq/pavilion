# Optional Task B1: Principled BSDF (2 pts — Shuaize Liu)

## 1. Overview & Motivation

Modern physically based renderers (Disney 2012/2015, Blender Cycles, PBRT-v4) unify matte dielectrics, glossy plastics, painted surfaces, leather, stone, and bare metals into a single artist-friendly, energy-conserving **Principled BSDF** driven by intuitive physical parameters:
- `base_color` ($\mathbf{C} \in [0, 1]^3$)
- `metallic` ($m \in [0, 1]$): continuously blends dielectric diffuse+specular behavior into pure colored conductor reflection
- `roughness` ($r \in [0, 1]$): remapped perceptually via $\alpha = \max(r^2, 0.002)$
- `ior` ($\eta$, default $1.5$): governs dielectric base reflectance $F_0 = \left(\frac{\eta - 1}{\eta + 1}\right)^2$
- `sheen` (velvety grazing retro-reflection for fabrics/leather)
- `clearcoat` & `clearcoat_roughness` (secondary glossy dielectric coat lobe)

In the Barcelona Pavilion, our Principled BSDF powers the iconic **white Barcelona leather chairs** (`leather_white`), **travertine courtyard pavers** (`pavet`), **concrete**, **pebbles**, and **grass**.

---

## 2. Mathematical Formulation

### 2.1 Four-Lobe Physically Based Architecture
Given unit surface normal $\mathbf{n}$, outgoing direction $\omega_o$, incoming direction $\omega_i$, and half-vector $\mathbf{h} = \mathrm{normalize}(\omega_i + \omega_o)$:

1. **Burley Diffuse Lobe (Dielectric weight $1 - m$)**:
   Improves over flat Lambertian by capturing grazing retro-reflection on rough surfaces:
   $$
   F_{D90} = 0.5 + 2\, r\, (\omega_i \cdot \mathbf{h})^2
   $$
   $$
   f_{\text{diff}}(\omega_i, \omega_o) = \frac{\mathbf{C}}{\pi} \Big(1 + (F_{D90} - 1)(1 - \cos\theta_i)^5\Big)\Big(1 + (F_{D90} - 1)(1 - \cos\theta_o)^5\Big)
   $$

2. **GGX Microfacet Specular Lobe (Height-Correlated Smith Masking-Shadowing)**:
   - Metallic-interpolated Fresnel $F_0$:
     $$
     \mathbf{F}_0 = \mathrm{lerp}\!\left(\left(\frac{\eta - 1}{\eta + 1}\right)^2 \mathbf{1},\; \mathbf{C},\; m\right), \qquad
     \mathbf{F}(\omega_o \cdot \mathbf{h}) = \mathbf{F}_0 + (\mathbf{1} - \mathbf{F}_0)\big(1 - (\omega_o \cdot \mathbf{h})\big)^5
     $$
   - Isotropic GGX Normal Distribution Function $D_{\text{GGX}}(\mathbf{h})$ and Height-Correlated Smith $G_2(\omega_i, \omega_o)$:
     $$
     D(\mathbf{h}) = \frac{\alpha^2}{\pi\big((\mathbf{n}\cdot\mathbf{h})^2(\alpha^2 - 1) + 1\big)^2}, \qquad
     G_2(\omega_i, \omega_o) = \frac{1}{1 + \Lambda(\omega_i) + \Lambda(\omega_o)}, \qquad
     \Lambda(\omega) = \frac{-1 + \sqrt{1 + \alpha^2 \tan^2\theta}}{2}
     $$
   - Cook–Torrance microfacet BRDF:
     $$
     f_{\text{spec}}(\omega_i, \omega_o) = \frac{\mathbf{F}(\omega_o \cdot \mathbf{h})\, D(\mathbf{h})\, G_2(\omega_i, \omega_o)}{4\,|\mathbf{n}\cdot\omega_i|\,|\mathbf{n}\cdot\omega_o|}
     $$

3. **Grazing Sheen Lobe**: $f_{\text{sheen}} = \text{sheen} \cdot (1 - m) \cdot \mathbf{C}_{\text{sheen}}\,(1 - (\omega_i \cdot \mathbf{h}))^5$.
4. **Clearcoat Lobe**: Secondary isotropic GGX microfacet layer with fixed dielectric $\eta_{\text{cc}} = 1.5$ ($F_0 = 0.04$) and $\alpha_{\text{cc}} = \mathrm{lerp}(0.001, 0.1, r_{\text{cc}}^2)$.

### 2.2 Exact GGX VNDF Importance Sampling (Heitz 2018)
Rather than sampling raw $D(\mathbf{h})$ (which generates massive grazing-angle variance when $G_1$ drops), we sample the **Distribution of Visible Normals (VNDF)** $D_{\omega_o}(\mathbf{h}) = \frac{G_1(\omega_o)\,\max(0, \omega_o \cdot \mathbf{h})\,D(\mathbf{h})}{|\mathbf{n}\cdot\omega_o|}$ via Heitz (2018)'s ellipsoid-stretching algorithm:
- Reflection direction PDF: $p_{\text{spec}}(\omega_i) = \frac{D_{\omega_o}(\mathbf{h})}{4\,(\omega_o \cdot \mathbf{h})}$.
- Combined multi-lobe mixture PDF:
  $$
  p(\omega_i) = w_{\text{diff}}\,\frac{\cos\theta_i}{\pi} + w_{\text{spec}}\,p_{\text{spec}}(\omega_i) + w_{\text{cc}}\,p_{\text{cc}}(\omega_i)
  $$
  with exact lobe-selection probabilities shared identically between `principled_sample()` and `principled_pdf()` so MIS (Task A3) is 100% unbiased!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| GGX $D$, $G_1$, $G_2$, Schlick & VNDF Sampler | `src/material/bsdf.h` | `ggx_D()`, `ggx_G1()`, `ggx_G2()`, `ggx_sample_vndf()`, `ggx_vndf_pdf()` |
| Full Principled BSDF Eval/Sample/PDF | `src/material/principled.h`, `src/material/principled.cpp` | `principled_eval()`, `principled_sample()`, `principled_pdf()` |
| 5×5 Metallic × Roughness Validation Scene | `src/scene/test_scenes.cpp` | `build_principled_grid()` |

---

## 4. Visual Validation (`principled_grid` & Barcelona Pavilion Chairs)

### 4.1 5×5 Metallic × Roughness Parameter Sweep
Command:
```bash
./build/pavilion_pt --scene principled_grid --width 800 --height 800 --spp 256 --out results/opt_b/b1_principled_grid
```

![Principled BSDF 5x5 Metallic x Roughness Grid](../results/opt_b/b1_principled_grid.png)

*Columns (left $\to$ right): `roughness` = `0.06, 0.25, 0.48, 0.72, 0.95`. Rows (bottom $\to$ top): `metallic` = `0.00, 0.25, 0.50, 0.75, 1.00` (warm bronze/gold `base_color = (0.84, 0.58, 0.24)`).*
- **Bottom row (`metallic = 0.0`)**: Pure dielectric—white neutral Fresnel highlights over warm Burley diffuse shading, smoothly widening from mirror-like plastic (`r = 0.06`) to chalky matte (`r = 0.95`).
- **Top row (`metallic = 1.0`)**: Pure conductor—zero diffuse lobe, specular reflections tinted deeply by `base_color`, smoothly transitioning from mirror-polished gold (`r = 0.06`) to brushed satin bronze (`r = 0.48`) to rough sandblasted metal (`r = 0.95`).
- **Energy conservation & VNDF stability**: Zero grazing fireflies or artificial brightening even at `r = 0.95`!

### 4.2 Barcelona Pavilion Integration (`leather_white` & Travertine)
Observe the iconic white leather Barcelona chairs (`sheen = 0.20`, `clearcoat = 0.15`, `roughness = 0.36`) and honed travertine terrace floor in `pavilion_closeup_marble`:

![Pavilion Barcelona Chairs Principled BSDF](../results/pavilion/pavilion_closeup_marble.png)
