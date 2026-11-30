# Optional Task B4: Height / Bump Mapping — Displaced-Tangent Finite-Difference Perturbation (1 pt — Shuaize Liu)

## 1. Overview & Motivation

Unlike Normal Mapping (B3, which reads pre-baked 3-channel tangent-space normal vectors), **Height / Bump Mapping** operates directly on **single-channel scalar height / displacement fields** $h(u, v) \in \mathbb{R}$—such as the Barcelona Pavilion's real travertine stone relief map (`textures/Mies-BCN_M081bump.png`) and our procedural Roman Travertine mortar-and-pore height field (`TextureType::ProceduralTravertineHeight`).

Height/bump mapping dynamically differentiates $h(u, v)$ at shading time using **central finite differences** and perturbs the surface tangents analytically via Blinn's displaced-surface formula, enabling arbitrary continuous relief scaling (`--bump-scale`) without re-baking textures!

---

## 2. Mathematical Formulation (Blinn's Displaced-Surface Normal)

Consider a virtual displaced surface $\mathbf{p}'(u, v)$ shifted along the unit shading normal $\mathbf{n}_s$ by height $s \cdot h(u, v)$:

$$
\mathbf{p}'(u, v) = \mathbf{p}(u, v) + s\, h(u, v)\,\mathbf{n}_s(u, v)
$$

Differentiating $\mathbf{p}'$ with respect to surface coordinates $(u, v)$ (dropping the small second-order curvature term $s\,h\,\partial \mathbf{n}_s$):

$$
\frac{\partial \mathbf{p}'}{\partial u} \approx \frac{\partial \mathbf{p}}{\partial u} + s\,\frac{\partial h}{\partial u}\,\mathbf{n}_s, \qquad
\frac{\partial \mathbf{p}'}{\partial v} \approx \frac{\partial \mathbf{p}}{\partial v} + s\,\frac{\partial h}{\partial v}\,\mathbf{n}_s
$$

### 2.1 Central Finite-Difference Gradient Estimation
We sample the scalar height texture at four symmetric offsets around $(u, v)$ with adaptive step size $(\Delta u, \Delta v)$ (derived from texture resolution for image height maps or fixed fine $\epsilon = 0.0015$ for analytic procedural height fields):

$$
\frac{\partial h}{\partial u} \approx \frac{h(u + \Delta u, v) - h(u - \Delta u, v)}{2\,\Delta u}, \qquad
\frac{\partial h}{\partial v} \approx \frac{h(u, v + \Delta v) - h(u, v - \Delta v)}{2\,\Delta v}
$$

### 2.2 Perturbed Shading Normal & Scale Invariance
Taking the cross product of the displaced tangent vectors yields the exact perturbed shading normal:

$$
\mathbf{n}'_s = \mathrm{normalize}\!\left(\frac{\partial \mathbf{p}'}{\partial u} \times \frac{\partial \mathbf{p}'}{\partial v}\right)
$$

In orthonormal surface tangent basis $(\mathbf{T}, \mathbf{B}, \mathbf{n}_s)$ with metric normalization by $\|\partial \mathbf{p}/\partial u\|$ and $\|\partial \mathbf{p}/\partial v\|$, this simplifies cleanly to:

$$
\mathbf{n}'_s = \mathrm{normalize}\!\left(\mathbf{n}_s - s\,\frac{\partial h/\partial u}{\|\partial \mathbf{p}/\partial u\|}\,\mathbf{T} - s\,\frac{\partial h/\partial v}{\|\partial \mathbf{p}/\partial v\|}\,\mathbf{B}\right)
$$

We clamp extreme slope magnitudes and enforce $\mathbf{n}'_s \cdot \mathbf{n}_g > 0$ so grazing lighting never flips normals below the geometric horizon.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Central-Difference Bump Perturbation | `src/texture/mapping.h`, `src/texture/mapping.cpp` | `apply_bump_map(si, height_tex, bump_scale)` |
| Procedural Travertine Height Field | `src/texture/procedural.cpp` | `eval_travertine_height(uv)` |
| Raw Linear Grayscale Height Extraction | `scripts/prepare_assets.py` | Writes `Mies-BCN_M081bump.raw.pfm` without sRGB gamma distortion! |
| PBRT `"texture displacement"` Binding | `src/scene/pbrt_loader.cpp` | Attaches `pavet-bump` to `pavet` material with `bump_scale = 0.018` |
| Independent CLI Toggle & Scale | `src/main.cpp` | `--enable-bump-map 0/1`, `--bump-scale <float>` |

---

## 4. Visual Validation (`bump_map_test` & Barcelona Pavilion Travertine)

Our `bump_map_test` scene places a low grazing raking light from the left across:
- **Left Slab**: Real Barcelona Pavilion travertine texture (`Mies-BCN_M081.png`) + real height map (`Mies-BCN_M081bump.png`).
- **Right Slab & Center Sphere**: Our custom procedural Roman Travertine color + procedural height field (`Texture::make_travertine_height`).

Commands:
```bash
./build/pavilion_pt --scene bump_map_test --enable-bump-map 0                   --width 800 --height 450 --spp 256 --out results/opt_b/b4_bump_off
./build/pavilion_pt --scene bump_map_test --enable-bump-map 1 --bump-scale 0.035 --width 800 --height 450 --spp 256 --out results/opt_b/b4_bump_on
./build/pavilion_pt --scene bump_map_test --enable-bump-map 1 --bump-scale 0.075 --width 800 --height 450 --spp 256 --out results/opt_b/b4_bump_strong
```

![Height / Bump Mapping Comparison](../results/comparisons/cmp_b4_bump_map.png)

**Observations**:
- **Left (`Bump OFF`)**: Both travertine slabs and the sphere appear smooth and glossy-flat—the specular highlight glides uniformly across tile joints with zero tactile relief.
- **Center (`Bump ON, scale = 0.035`)**: Grazing light immediately catches every recessed stone mortar bevel, natural travertine mineral ridge, and porous cavity on **both** the real Barcelona `Mies-BCN_M081bump.png` map (left slab) and our procedural travertine height field (right slab & sphere)!
- **Right (`Bump Strong, scale = 0.075`)**: Deepens relief contrast cleanly and monotonically with `bump_scale`, proving exact analytical gradient scaling with zero black terminator artifacts.
