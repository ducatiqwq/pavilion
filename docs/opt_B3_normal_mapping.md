# Optional Task B3: Normal Mapping — Tangent-Space Orthonormal TBN & Water Ripples (1 pt — Shuaize Liu)

## 1. Overview & Motivation

Modeling microscopic surface waves (such as ripples across the Barcelona Pavilion's reflecting pool) with millions of tiny triangles is memory-prohibitive. **Tangent-Space Normal Mapping** encodes high-resolution surface normal directions directly in an RGB texture where $(R, G, B) \in [0, 1]^3$ maps to local tangent-space vector $\mathbf{n}_t \in [-1, 1]^3$, transforming it into world space via an orthonormal **Tangent–Bitangent–Normal (TBN)** frame without altering underlying geometry.

*(Note: Normal Mapping [B3] and Height/Bump Mapping [B4] are implemented as completely independent subsystems with separate texture slots, parameters, CLI toggles, and dedicated validation scenes!)*

---

## 2. Mathematical Formulation

### 2.1 Orthonormal TBN Frame Construction (Gram–Schmidt Orthogonalization)
At any hit point $\mathbf{p}$ on a triangle mesh or analytical UV sphere with interpolated shading normal $\mathbf{n}_s$ and geometric tangent $\frac{\partial \mathbf{p}}{\partial u}$ (computed from triangle edge/UV Jacobian or spherical longitude derivative):

1. Orthogonalize tangent $\mathbf{T}$ against shading normal $\mathbf{n}_s$ (Gram–Schmidt) to ensure exact orthogonality even across curved/sheared UV maps:
   $$
   \mathbf{T} = \mathrm{normalize}\!\left(\frac{\partial \mathbf{p}}{\partial u} - \left(\frac{\partial \mathbf{p}}{\partial u} \cdot \mathbf{n}_s\right)\mathbf{n}_s\right)
   $$
2. Construct right-handed bitangent $\mathbf{B} = \mathrm{normalize}(\mathbf{n}_s \times \mathbf{T})$ (matching the sign of $\frac{\partial \mathbf{p}}{\partial v}$ when available).

### 2.2 Decoding, Strength Scaling & Hemisphere Safety
1. Sample RGB normal map texel $\mathbf{c} \in [0, 1]^3$ (using adaptive filtering) and decode to $[-1, 1]^3$:
   $$
   \mathbf{n}_t = \mathrm{normalize}\!\Big((2 c_x - 1)\cdot s,\;\; (2 c_y - 1)\cdot s,\;\; \max(2 c_z - 1,\, 0.05)\Big)
   $$
   where $s = \text{normal\_strength} \ge 0$ controls perturbation amplitude cleanly ($s = 0$ recovers the exact unperturbed shading normal $\mathbf{n}_s$).
2. Transform into world space:
   $$
   \mathbf{n}'_s = \mathrm{normalize}\!\big(n_{t,x}\,\mathbf{T} + n_{t,y}\,\mathbf{B} + n_{t,z}\,\mathbf{n}_s\big)
   $$
3. **Black-Rim Prevention**: Guarantee $\mathbf{n}'_s$ stays in the same hemisphere as the geometric normal ($\mathbf{n}'_s \cdot \mathbf{n}_g > 0$) and bend gracefully if needed so grazing-angle specular reflections never produce black shadow-terminator artifacts.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Tangent-Space Normal Map Applicator | `src/texture/mapping.h`, `src/texture/mapping.cpp` | `apply_normal_map(si, tex, strength, filter)` |
| Procedural Analytical Ripple Normal Map | `src/texture/procedural.cpp` | `eval_ripple_normal(uv, freq, amp)` |
| Barcelona Pool Ripple Normal Map Generator | `scripts/prepare_assets.py` | `build_water_normal_map()` $\to$ `water_normal.pfm` |
| Independent Toggle in Path Tracer | `src/integrator/pathtracer.cpp` | `cfg.enable_normal_map` (`--enable-normal-map 0/1`) |

---

## 4. Visual Validation (`normal_map_test` & Barcelona Pavilion Pool)

### 4.1 Standalone Normal Map OFF vs. ON Comparison (`normal_map_test`)
Our validation scene combines a **flat 2-triangle glossy water slab** using `water_normal.pfm` and a **curved metallic UV sphere** using a procedural tangent-space wave normal map, lit by our golden-hour HDR sky (`sky_warm.pfm`):

```bash
./build/pavilion_pt --scene normal_map_test --enable-normal-map 0                      --width 800 --height 450 --spp 256 --out results/opt_b/b3_normal_off
./build/pavilion_pt --scene normal_map_test --enable-normal-map 1 --normal-strength 1.0 --width 800 --height 450 --spp 256 --out results/opt_b/b3_normal_on
```

![Normal Mapping OFF vs ON Comparison](../results/comparisons/cmp_b3_normal_map.png)

**Observations**:
- **Left (`Normal Mapping OFF`)**: Both the 2-triangle pool plane and the brass sphere show completely smooth, unperturbed mirror-like specular reflections.
- **Right (`Normal Mapping ON`)**:
  - The identical 2-triangle water plane breaks into realistic, sun-glinting **organic water ripples**!
  - The curved brass sphere displays seamless, distortion-free 3D tangent-space embossed wave reflections across its entire curved surface (verifying exact Gram–Schmidt TBN frame orthogonality on curved UVs!) while its geometric silhouette remains perfectly spherical!

### 4.2 Barcelona Pavilion Pool Close-Up
In the Barcelona Pavilion (`pavilion_day`, `pavilion_warm`, `pavilion_closeup_pool`), `water_normal.pfm` is attached to the dielectric `water` material (`ior = 1.333`, `normal_strength = 0.22`), gently rippling both the reflected travertine portico and the refracted river pebbles below:

![Pavilion Pool Normal-Mapped Water](../results/pavilion/pavilion_closeup_pool.png)
