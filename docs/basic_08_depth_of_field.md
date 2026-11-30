# Basic Task B08: Thin-Lens Depth of Field (DoF)

## 1. Overview & Objectives

Real photographic cameras gather light through a finite circular aperture rather than an infinitesimal pinhole, rendering objects at the **focal distance** $d_f$ razor-sharp while defocusing foreground and background objects into soft circular **bokeh** disks (Circles of Confusion). We implement a physically accurate **Thin-Lens Camera Model** integrated seamlessly with both our synthetic scenes and PBRT-v4's `Camera "perspective" "float lensradius" ... "float focaldistance" ...` directives (including the Barcelona Pavilion's `lensradius = 0.0125`, `focaldistance = 15`).

---

## 2. Mathematical Formulation

Given a pinhole camera ray in camera space with origin $\mathbf{o}_c = (0, 0, 0)$ and unit direction $\mathbf{d}_c$ (aligned along the camera view axis $\pm z$):

1. **Focal Plane Intersection**: Find the point $\mathbf{p}_{\text{focus}}$ where the pinhole ray intersects the plane parallel to the sensor at depth $d_f$:
   $$
   t_{\text{focus}} = \frac{d_f}{|\mathbf{d}_c \cdot \hat{\mathbf{z}}_c|}, \qquad \mathbf{p}_{\text{focus}} = t_{\text{focus}}\,\mathbf{d}_c
   $$
2. **Concentric Aperture Disk Sampling (Shirley & Chiu)**: Map a uniform 2D random sample $\mathbf{u} \in [0, 1)^2$ with low distortion onto a unit disk $(u_d, v_d)$ and scale by lens radius $R_{\text{lens}}$:
   $$
   \mathbf{o}_{\text{lens}} = (R_{\text{lens}}\, u_d,\; R_{\text{lens}}\, v_d,\; 0)
   $$
3. **Defocused Camera Ray**: Connect the sampled aperture point directly to the focal point:
   $$
   \mathbf{d}_{\text{lens}} = \mathrm{normalize}(\mathbf{p}_{\text{focus}} - \mathbf{o}_{\text{lens}})
   $$
4. **Circle of Confusion Radius**: An object at depth $z$ exhibits a blur disk of radius proportional to $R_{\text{lens}} \frac{|z - d_f|}{z}$, vanishing identically when $z = d_f$ or $R_{\text{lens}} = 0$ (pinhole limit).

When transforming to world space, ray differentials (`rx_origin`, `ry_origin`, `rx_dir`, `ry_dir`) are propagated around the same lens origin so Adaptive Mipmapping (A4) remains geometrically consistent with DoF!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Low-Distortion Concentric Disk | `src/core/math.h` | `concentric_sample_disk()` |
| Thin-Lens Ray Generation | `src/camera/camera.h`, `src/camera/camera.cpp` | `Camera::set_dof()`, `Camera::generate_ray()` |
| PBRT Lens Parameter Parsing | `src/scene/pbrt_loader.cpp` | Reads `"float lensradius"` and `"float focaldistance"` |
| CLI Overrides | `src/main.cpp` | `--enable-dof`, `--lens-radius`, `--focal-dist` |

---

## 4. Experimental Validation: Focal-Plane Rack-Focus Sweep

Using the `depth_of_field` scene (5 colorful glossy spheres receding along depth $z$, backed by 3 glowing point-like bokeh spheres on a travertine courtyard floor):

```bash
./build/pavilion_pt --scene depth_of_field --enable-dof 0                                     --width 800 --height 480 --spp 128 --out results/basic/b08_dof_pinhole
./build/pavilion_pt --scene depth_of_field --enable-dof 1 --lens-radius 0.16 --focal-dist 4.2 --width 800 --height 480 --spp 192 --out results/basic/b08_dof_near
./build/pavilion_pt --scene depth_of_field --enable-dof 1 --lens-radius 0.16 --focal-dist 6.2 --width 800 --height 480 --spp 192 --out results/basic/b08_dof_mid
./build/pavilion_pt --scene depth_of_field --enable-dof 1 --lens-radius 0.18 --focal-dist 8.4 --width 800 --height 480 --spp 192 --out results/basic/b08_dof_far
```

![Thin-Lens Depth of Field Comparison](../results/comparisons/cmp_b08_dof.png)

**Observations**:
- **Top-Left (Pinhole, $R=0$)**: Infinite depth of field—every sphere from foreground red to distant purple and the background light points are uniformly sharp.
- **Top-Right (Near Focus, $d_f = 4.2$)**: The foreground red sphere and near travertine seams are razor-sharp, while the distant cyan/blue/purple spheres melt into soft defocus and the three background emitters expand into large, crisp **circular bokeh disks**.
- **Bottom-Left (Mid Focus, $d_f = 6.2$)**: Focus shifts smoothly onto the yellow/cyan mid-ground spheres; both foreground red and background purple soften symmetrically.
- **Bottom-Right (Far Focus, $d_f = 8.4$)**: Distant cyan/blue/purple spheres snap into crisp focus while the foreground red sphere blurs heavily.
