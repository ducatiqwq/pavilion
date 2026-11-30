# Optional Task B7: Volumetric Emission — Self-Luminous Blackbody Participating Media (1 pt — Shuaize Liu)

## 1. Overview & Motivation

Fire, incandescent plasma, glowing nebulae, and heated gas plumes do not merely absorb and scatter external light—they **emit light directly from within every 3D point of the volume** as a spatially varying volumetric source $L_e(\mathbf{x})$ governed by local temperature $T(\mathbf{x})$ (Planck's blackbody law) and local absorbing density $\sigma_a(\mathbf{x})$ (Kirchhoff's law of thermal radiation).

We extend our null-scattering Delta Tracking volume integrator to include **exact unbiased volumetric emission** (`Medium::eval_emission()`, `DensityFieldType::EmissionPlume`), so a glowing 3D fire/plasma plume illuminates an otherwise completely dark room with **zero external surface or point lights**—producing soft volumetric halos, smooth fiery color gradients (white-hot core $\to$ golden-orange mid-shell $\to$ deep crimson fringe), glossy reflections, and soft shadows!

---

## 2. Mathematical Formulation (Emissive Radiative Transfer Equation)

Including volumetric emission $\boldsymbol{\sigma}_a(\mathbf{x})\, \mathbf{L}_e(\mathbf{x})$ in the Radiative Transfer Equation (RTE):

$$
L(\mathbf{x}, \omega) = \mathbf{T}_r(t_{\max})\, L_{\text{surf}}(\mathbf{x}_{t_{\max}}, \omega) + \int_{0}^{t_{\max}} \mathbf{T}_r(t)\Big[\boldsymbol{\sigma}_a(\mathbf{x}_t)\, \mathbf{L}_e(\mathbf{x}_t) + \boldsymbol{\sigma}_s(\mathbf{x}_t)\, L_s(\mathbf{x}_t, \omega)\Big]\,\mathrm{d}t
$$

### 2.1 Unbiased Null-Scattering Emission Integration (Kutz et al. 2017 / PBRT-v4)
Inside our Delta Tracking loop with majorant $\bar{\sigma}_t$:
- At every tentative free-flight step $t_k$ sampled from $\bar{\sigma}_t e^{-\bar{\sigma}_t \Delta t}$ inside $[t_{\text{enter}}, t_{\text{exit}}]$:
  - By Kirchhoff's law & the null-scattering decomposition $\bar{\sigma}_t = \sigma_a(\mathbf{x}) + \sigma_s(\mathbf{x}) + \sigma_n(\mathbf{x})$, the unbiased probability of encountering emission at $\mathbf{x}_k$ is proportional to $\sigma_a(\mathbf{x}_k) / \bar{\sigma}_t$, or equivalently we can accumulate the exact analytical expected emission contribution **at every null-scattering step** (splitting variance reduction, **zero bias**!):
    $$
    \Delta \mathbf{L} = \boldsymbol{\beta} \cdot \frac{\boldsymbol{\sigma}_a(\mathbf{x}_k)\, \mathbf{L}_e(\mathbf{x}_k)}{\bar{\sigma}_t}
    $$
    and then resolve the remaining real scattering vs. null continuation cleanly!
- **Proof of Unbiasedness**: Since the expected number of tentative steps in an infinitesimal interval $[t, t+\mathrm{d}t]$ given survival to $t$ is $\mathbf{T}_r(t)\,\bar{\sigma}_t\,\mathrm{d}t$, multiplying by $\frac{\boldsymbol{\sigma}_a(\mathbf{x}_t)\,\mathbf{L}_e(\mathbf{x}_t)}{\bar{\sigma}_t}$ cancels $\bar{\sigma}_t$ identically and integrates directly to $\int_0^{t_{\max}} \mathbf{T}_r(t)\,\boldsymbol{\sigma}_a(\mathbf{x}_t)\,\mathbf{L}_e(\mathbf{x}_t)\,\mathrm{d}t$!

### 2.2 Spatially Varying Blackbody Temperature Field (`EmissionPlume`)
At local 3D coordinate $\mathbf{p}$ relative to the plume center (normalized radius $r \in [0, 1]$ warped by 3D turbulent fBM `fbm_3d`):
1. Compute radial core factor $c(\mathbf{p}) = \max(0,\, 1 - (r + 0.28\,(\mathrm{fbm}_3(\mathbf{p}) - 0.5)))^2$.
2. Map core factor to physical Kelvin temperature:
   $$
   T(\mathbf{p}) = 1400\text{ K} + 3100\text{ K} \cdot c(\mathbf{p}) \in [1400\text{ K},\; 4500\text{ K}]
   $$
3. Evaluate physical Planckian radiance via `blackbody_rgb(T(p))` scaled by $c(\mathbf{p})^{1.5}$:
   - **Hot center ($T \approx 4500\text{ K}$)**: Incandescent white-gold core.
   - **Mid turbulent wisps ($T \approx 2600\text{ K}$)**: Luminous amber-orange flame.
   - **Outer cooling envelope ($T \approx 1500\text{ K}$)**: Soft translucent deep-red ember halo!

Because both primary camera rays AND indirect bounce rays from the diffuse walls, matte left sphere, and metallic right sphere pass through this same volumetric integrator, the glowing fire plume naturally illuminates the entire chamber!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Planckian Blackbody Radiance -> RGB | `src/core/spectrum.h` | `blackbody_radiance()`, `blackbody_rgb()` |
| Spatially Varying `EmissionPlume` Field & Null-Scattering Emission | `src/medium/medium.h`, `src/medium/medium.cpp` | `Medium::eval_emission()`, `Medium::sample()` (`has_emission`, `emission_accum`) |
| Emission Accumulation in Path Loop | `src/integrator/pathtracer.cpp` | `L += throughput * ms.emission` inside `PathTracer::trace_path()` |
| Dark-Chamber Plume vs. Surface Light Scene | `src/scene/test_scenes.cpp` | `build_volume_emission()` |

---

## 4. Visual Validation (`volume_emission` Scene — Zero External Lights!)

Our `volume_emission` scene places a matte sphere (left), stone plinth (center), and polished metallic sphere (right) inside a completely dark stone chamber with **ZERO external surface or environment lights**, comparing:
- **Left (`surface_ref`)**: A conventional opaque glowing surface sphere of equal average brightness (hard crisp circular edge, zero volumetric translucency).
- **Right (`plume`)**: Our **Self-Luminous 3D Blackbody Volumetric Fire Plume** (`Medium::has_emission = true`).

Commands:
```bash
./build/pavilion_pt --scene volume_emission --vol-field surface_ref --width 720 --height 500 --spp 320 --out results/opt_b/b7_vol_surface_ref
./build/pavilion_pt --scene volume_emission --vol-field plume       --width 720 --height 500 --spp 384 --clamp 15 --out results/opt_b/b7_vol_emission
```

![Volumetric Emission vs Surface Emitter Comparison](../results/comparisons/cmp_b7_volume_emission.png)

**Observations**:
- **Left (`Surface Area Light`)**: Razor-sharp geometric silhouette and uniform white surface emission; sharp reflection of the disk in the right metallic sphere.
- **Right (`Volumetric Blackbody Fire Plume`)**:
  - Soft, turbulent, semi-transparent 3D flame boundary with physically graded blackbody temperature color (white-hot center $\to$ glowing amber $\to$ soft red-orange corona).
  - Real global illumination radiated from the 3D volume alone onto the matte left sphere, floor plinth (with soft volumetric shadow underneath!), dark stone walls, and **a genuine glowing fuzzy volumetric reflection** inside the polished right metallic sphere!
