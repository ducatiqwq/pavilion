# Optional Task B5: Homogeneous Volume Rendering — Beer–Lambert Attenuation & Henyey–Greenstein Phase (1 pt — Shuaize Liu)

## 1. Overview & Motivation

Empty-space surface path tracing assumes radiance travels unattenuated through vacuum. Real atmospheric environments—foggy architectural galleries, sunlit dust shafts ("god rays"), mist, and smoke—interact with light throughout 3D space via **absorption** ($\boldsymbol{\sigma}_a$) and **scattering** ($\boldsymbol{\sigma}_s$).

We implement physically based **Homogeneous Participating Media (`MediumType::Homogeneous`)** fully coupled with our surface path tracer and NEE/MIS lighting, supporting:
- Exact **Beer–Lambert exponential transmittance** $T_r(t) = e^{-\boldsymbol{\sigma}_t t}$,
- Exact **exponential free-flight distance importance sampling**,
- **Multiple scattering** inside bounded or unbounded volumes, and
- Full **Henyey–Greenstein (HG) anisotropic phase function** across isotropic ($g = 0$), forward-scattering ($g > 0$, mist/aerosols), and back-scattering ($g < 0$) regimes!

---

## 2. Mathematical Formulation (Volume Rendering Equation)

Along a ray $\mathbf{x}(t) = \mathbf{o} + t\omega$ through a homogeneous medium with constant absorption $\boldsymbol{\sigma}_a$, scattering $\boldsymbol{\sigma}_s$, and extinction $\boldsymbol{\sigma}_t = \boldsymbol{\sigma}_a + \boldsymbol{\sigma}_s$:

### 2.1 Beer–Lambert Law & Free-Flight Sampling
1. **Transmittance** over segment length $d$:
   $$
   \mathbf{T}_r(d) = \exp(-\boldsymbol{\sigma}_t\, d)
   $$
2. **Exact Exponential Free-Flight Sampling**: Pick a spectral channel $c \in \{R, G, B\}$ uniformly and draw a candidate scatter distance:
   $$
   t_{\text{scatter}} = -\frac{\ln(1 - \xi)}{\sigma_{t,c}}
   $$
   - If $t_{\text{scatter}} < t_{\max}$ (where $t_{\max}$ is the distance to the next surface or volume boundary exit): **in-volume scattering occurs** at $\mathbf{x}_s = \mathbf{o} + t_{\text{scatter}}\omega$ with throughput weight:
     $$
     \mathbf{w}_{\text{med}} = \frac{\boldsymbol{\sigma}_s\,\mathbf{T}_r(t_{\text{scatter}})}{\frac{1}{3}\sum_k \sigma_{t,k}\, T_{r,k}(t_{\text{scatter}})}
     $$
     (Notice for achromatic extinction $\sigma_{t,R}=\sigma_{t,G}=\sigma_{t,B}=\sigma_t$, this simplifies cleanly to the single-scattering albedo $\alpha = \sigma_s / \sigma_t$!)
   - Otherwise, the ray **exits or hits the surface** at $t_{\max}$ with exact survival weight $\mathbf{w}_{\text{surf}} = \frac{\mathbf{T}_r(t_{\max})}{\frac{1}{3}\sum_k T_{r,k}(t_{\max})}$.

### 2.2 Henyey–Greenstein Phase Function ($g \in (-1, 1)$)
The angular scattering probability density depends solely on the cosine $\cos\theta = \omega_{\text{in}} \cdot \omega_{\text{out}}$ (where $\omega_{\text{in}} = -\omega_o$ is the ray's forward direction):

$$
p_{\text{HG}}(\cos\theta;\, g) = \frac{1}{4\pi}\,\frac{1 - g^2}{\big(1 + g^2 - 2g\cos\theta\big)^{3/2}}
$$

**Exact Inverse-CDF Sampling**: Given $\xi_1, \xi_2 \in [0, 1)$,
$$
\cos\theta = \begin{cases}
1 - 2\xi_1, & |g| < 10^{-3} \;\text{(isotropic)} \\[6pt]
\dfrac{1}{2g}\left(1 + g^2 - \left(\dfrac{1 - g^2}{1 - g + 2g\xi_1}\right)^2\right), & \text{otherwise}
\end{cases}
$$
with uniform azimuth $\phi = 2\pi\xi_2$ around the forward ray axis!

### 2.3 Volumetric Next Event Estimation (NEE) & Multiple Scattering
At every in-volume scatter event $\mathbf{x}_s$, `PathTracer::estimate_direct_medium()`:
1. Samples a light/envmap direction $\omega_L$,
2. Evaluates visibility **and volumetric transmittance** $T_r(\mathbf{x}_s, \mathbf{y}_L)$ along the shadow ray through the medium (`Scene::transmittance()`),
3. Weights by $p_{\text{HG}}(\omega_{\text{in}} \cdot \omega_L;\, g)$ (and MIS with phase sampling),
4. Then samples a new continuation direction $\omega_{\text{next}} \sim p_{\text{HG}}$ to trace full **unbiased multiple scattering**!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Henyey–Greenstein Phase Eval & Sampler | `src/medium/medium.h`, `src/medium/medium.cpp` | `phase_hg()`, `sample_phase_hg()` |
| Homogeneous Transmittance & Free-Flight | `src/medium/medium.cpp` | `Medium::transmittance()`, `Medium::sample()` (`MediumType::Homogeneous`) |
| Volumetric Path Loop & Medium NEE | `src/integrator/pathtracer.cpp` | `PathTracer::trace_path()`, `PathTracer::estimate_direct_medium()` |
| Slatted Skylight Hall Validation Scene | `src/scene/test_scenes.cpp` | `build_volume_homo()` |

---

## 4. Visual Validation (`volume_homo` Scene — God Rays & Phase Anisotropy)

Our `volume_homo` architectural colonnade has three ceiling skylights letting angled golden sunbeams pour down onto three receding terracotta marker spheres (`z = -3.5, -7.2, -11.0`):

```bash
./build/pavilion_pt --scene volume_homo --enable-volumes 0            --width 800 --height 450 --spp 192 --out results/opt_b/b5_vol_off
./build/pavilion_pt --scene volume_homo --enable-volumes 1 --vol-g 0.0  --width 800 --height 450 --spp 320 --out results/opt_b/b5_vol_iso
./build/pavilion_pt --scene volume_homo --enable-volumes 1 --vol-g 0.65 --width 800 --height 450 --spp 320 --out results/opt_b/b5_vol_fwd
./build/pavilion_pt --scene volume_homo --enable-volumes 1 --vol-g -0.50 --width 800 --height 450 --spp 320 --out results/opt_b/b5_vol_back
```

![Homogeneous Volume Rendering Comparison](../results/comparisons/cmp_b5_volume_homo.png)

**Observations**:
- **Top-Left (`No Volume`)**: Vacuum reference—pure dark shadow between skylight pools on the walls/floor, all three receding spheres equally crisp with zero atmospheric attenuation.
- **Top-Right (`Isotropic, g = 0.0`)**: Distinct volumetric light shafts slice diagonally through the dark colonnade, and the three receding terracotta spheres smoothly fade into atmospheric depth haze via Beer–Lambert attenuation $e^{-\sigma_t d}$!
- **Bottom-Left (`Forward Scattering, g = +0.65`)**: Notice how the volumetric scatter glow intensifies strongly when looking toward the bright forward-lit sky portals (characteristic of real water droplets/mist/dust!).
- **Bottom-Right (`Back Scattering, g = -0.50`)**: Light preferentially scatters *back* toward the overhead lamps, altering shaft contrast and deepening the mid-hall silhouette compared to $g = +0.65$!
