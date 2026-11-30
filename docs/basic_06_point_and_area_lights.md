# Basic Task B06: Direct Lighting — Point Lights & Area Lights (Mesh, Sphere & Blackbody)

## 1. Overview & Objectives

Realistic scenes rely on diverse light emitters ranging from singular delta point lights (casting razor-sharp hard shadows) to finite-size physical **Area Lights** (producing natural soft penumbras whose softness scales with emitter solid angle). We implement:
1. **Point Lights (`PointLight`)**: Isotropic point sources with physically accurate $1/r^2$ inverse-square falloff and delta-light NEE integration (handled without double-counting in MIS).
2. **Triangle-Mesh Area Lights (`AreaLight`, `AreaLightShape::TriangleMesh`)**: Arbitrary emissive triangle meshes (such as rectangular ceiling softboxes and the Barcelona Pavilion's floating candle-flame meshes `mesh_00005.ply`), sampled proportionally to triangle surface area via a prebuilt **1D area CDF + binary search**.
3. **Spherical Area Lights (`AreaLight`, `AreaLightShape::Sphere`)**: Analytical glowing spheres (such as the interior fixtures in `pavilion-night.pbrt` and the four emitters in Veach's MIS benchmark), sampled uniformly over visible/full sphere surface area and converted cleanly to solid-angle PDF.
4. **Physical Blackbody Radiators**: Planckian spectral radiance integrated against CIE 1931 color matching functions (`blackbody_rgb(kelvin)`), supporting `pavilion-night.pbrt`'s 2500 K candle flames and 3500 K architectural interior fixtures.

---

## 2. Mathematical Formulation

### 2.1 Point Light Direct Illumination
For a point light at $\mathbf{p}_L$ with radiant intensity $\mathbf{I}$ (W/sr), the incident radiance along $\omega_i = (\mathbf{p}_L - \mathbf{x}) / d$ where $d = \|\mathbf{p}_L - \mathbf{x}\|$ is:

$$
L_{\text{dir}}(\mathbf{x}, \omega_o) = V(\mathbf{x}, \mathbf{p}_L) \cdot f_r(\mathbf{x}, \omega_i, \omega_o) \cdot \frac{\mathbf{I}\,|\cos\theta_i|}{d^2}
$$

Because a point light has zero area ($p_{\text{bsdf}}(\omega_i)$ can never hit it), its MIS weight is identically $w = 1$.

### 2.2 Area Light Surface Sampling & Solid-Angle PDF Conversion
For an area light with total surface area $A$ and uniform surface emission $L_e$:
1. Sample a point $\mathbf{y}$ uniformly on the emitter with area PDF $p_A(\mathbf{y}) = 1/A$:
   - **Triangle mesh**: Pick triangle $k$ with probability $A_k / A$ via binary search on `tri_cdf_`, then draw uniform barycentric coordinates $(1-\sqrt{u_1}, \sqrt{u_1}(1-u_2), \sqrt{u_1}u_2)$.
   - **Sphere**: Draw uniform unit normal $\mathbf{n}_L$ via `uniform_sample_sphere(u)`, $\mathbf{y} = \mathbf{c} + R\mathbf{n}_L$, $A = 4\pi R^2$.
2. Convert the area PDF to solid-angle PDF at shading point $\mathbf{x}$ with $d = \|\mathbf{y}-\mathbf{x}\|$ and emitter cosine $\cos\theta_L = |\mathbf{n}_L \cdot (-\omega_i)|$:

$$
p_\omega(\omega_i) = \frac{d^2}{A\,|\cos\theta_L|}
$$

3. Evaluate the direct lighting contribution with full visibility (including volumetric transmittance $T_r$ and alpha-shadow testing) and MIS weight $w_{\text{light}}$ (see [Optional Task A3](./opt_A3_multiple_importance_sampling.md)):

$$
\Delta L = w_{\text{light}} \cdot V(\mathbf{x}, \mathbf{y})\, T_r(\mathbf{x}, \mathbf{y}) \cdot \frac{f_r(\mathbf{x}, \omega_i, \omega_o)\, L_e\, |\cos\theta_i|}{p_{\text{choose}} \cdot p_\omega(\omega_i)}
$$

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Point & Area Light Classes | `src/light/light.h`, `src/light/light.cpp` | `PointLight::sample()`, `AreaLight::init_mesh()`, `AreaLight::init_sphere()`, `AreaLight::sample()`, `AreaLight::pdf_li()` |
| Blackbody Spectrum -> Linear RGB | `src/core/spectrum.h` | `blackbody_radiance()`, `blackbody_rgb(kelvin)` |
| Direct Illumination & Shadow Rays | `src/integrator/pathtracer.cpp` | `PathTracer::estimate_direct_surface()`, `Scene::transmittance()` |
| PBRT `AreaLightSource` Ingestion | `src/scene/pbrt_loader.cpp` | `handle_shape()` creating mesh & sphere `AreaLight` entries with `blackbody L` |

---

## 4. Experimental Validation: Hard vs. Soft Penumbra Comparison

Using `cornell_lights`, we keep **total luminous power constant** while changing only the emitter type and surface area:

```bash
./build/pavilion_pt --scene cornell_lights --light-mode point      --width 640 --height 480 --spp 256 --out results/basic/b06_point_light
./build/pavilion_pt --scene cornell_lights --light-mode small_area --width 640 --height 480 --spp 256 --out results/basic/b06_small_area
./build/pavilion_pt --scene cornell_lights --light-mode large_area --width 640 --height 480 --spp 256 --out results/basic/b06_large_area
```

![Point vs Small Area vs Large Area Light Comparison](../results/comparisons/cmp_b06_lights.png)

**Observations**:
- **Left (`point`)**: Zero-area point emitter casts **razor-sharp, infinitely hard shadow boundaries** behind the box and matte sphere (and produces no directly visible ceiling luminaire reflection in the glass sphere).
- **Center (`small_area`)**: Compact ceiling fixture introduces a tight, crisp penumbra and a crisp bright square specular reflection in the glass sphere.
- **Right (`large_area`)**: Wide ceiling softbox produces broad, smooth, physically soft shadow penumbras and enlarged glossy highlights with identical overall box brightness.

In the Barcelona Pavilion night scene (`pavilion_night`), all three PBRT blackbody area lights (`3500 K` interior spheres + `2500 K` multi-triangle floating wood lantern flames) illuminate the marble interior and reflect warmly across the dark pool:

![Pavilion Night Blackbody Area Lights](../results/pavilion/pavilion_night.png)
