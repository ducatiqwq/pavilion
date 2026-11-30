# Basic Task B09: Motion Blur — Shutter-Time Sampling & Animated Two-Level Instances

## 1. Overview & Objectives

Physical cameras keep their shutter open over a finite exposure interval $[t_0, t_1]$ during which moving objects translate and cast smoothly blurred shadows and reflections. We implement unbiased **Monte Carlo Motion Blur** integrated throughout the entire ray-tracing pipeline:
- **Camera Shutter Sampling**: Each primary ray draws a uniform shutter timestamp $t \in [t_{\text{open}}, t_{\text{close}}]$ (`ray.time`) that is preserved along **every** child path ray, shadow ray (`NEE`), and volumetric scatter ray!
- **Animated Two-Level BVH Instances**: Each `Instance` stores keyframe transforms `xform_t0` and `xform_t1`. During TLAS BVH construction, its world AABB conservatively encloses the union of both endpoint bounds (and intermediate motion sweep).
- **Exact Time-Interpolated Traversal**: During intersection, the ray is transformed into object space using the exact interpolated transform $M(t) = \mathrm{lerp}(M_0, M_1, t)$ and intersected against the static BLAS. Because shadow rays inherit `ray.time`, **cast shadows and mirror reflections of moving objects blur in exact physical synchronization with the object itself!**

---

## 2. Mathematical Formulation

For a pixel integrating radiance over exposure window $[t_0, t_1]$:

$$
I(x, y) = \frac{1}{t_1 - t_0} \int_{t_0}^{t_1} L(x, y, t)\, \mathrm{d}t \approx \frac{1}{N} \sum_{s=0}^{N-1} L(x, y, t_s), \qquad t_s \sim \mathcal{U}(t_0, t_1)
$$

For an animated rigid instance translating from $\mathbf{T}_0$ at $t=0$ to $\mathbf{T}_1$ at $t=1$:
1. **Conservative Motion AABB**:
   $$
   \mathcal{B}_{\text{motion}} = \mathrm{AABB}(M(0)\,\mathcal{B}_{\text{local}}) \cup \mathrm{AABB}(M(1)\,\mathcal{B}_{\text{local}})
   $$
   (For pure translation/uniform scale, the convex hull of endpoints is exact; for general transforms we sample intermediate timestamps along $[0, 1]$.)
2. **Intersection at Ray Timestamp $t$**:
   $$
   \mathbf{r}_{\text{local}}(t) = M(t)^{-1} \mathbf{r}_{\text{world}}
   $$
   Hit positions and shading normals are transformed back to world space via $M(t)$ and $(M(t)^{-1})^T$.
3. **Shadow & Bounce Synchronization**: Every secondary bounce ray and NEE shadow ray copies `ray.time = parent_ray.time`, ensuring a ray at timestamp $t$ sees every moving object at the exact same instant $t$.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Ray Timestamp Field | `src/core/ray.h` | `Ray::time` |
| Shutter Sampling | `src/camera/camera.cpp` | `Camera::generate_ray()` sampling `t = lerp(shutter_open_, shutter_close_, u)` |
| Animated Instance Transform & Bounds | `src/accel/primitive.h` | `Instance::xform_at(float t)`, `Instance::world_bounds()` |
| Time-Aware BVH Intersection | `src/accel/bvh.cpp` | `PrimType::Instance` branch in `intersect()` & `intersect_any()` |
| Timestamp Propagation Across All Rays | `src/integrator/pathtracer.cpp` | Propagated to shadow rays (`estimate_direct_surface/medium`) and bounce rays |

---

## 4. Experimental Validation (`motion_blur` Scene)

Our `motion_blur` validation scene places three spheres on a sunlit travertine courtyard:
1. **Left (Blue)**: Static control sphere (`is_animated = false`) — must remain 100% razor-sharp!
2. **Center (Terracotta)**: Fast horizontal linear motion (`dx = +2.4` over shutter `[0, 1]`).
3. **Right (Gold Metal)**: Fast vertical bouncing motion (`dy = +1.9` over shutter `[0, 1]`).

Commands:
```bash
./build/pavilion_pt --scene motion_blur --enable-motion-blur 0 --width 800 --height 450 --spp 192 --out results/basic/b09_motion_off
./build/pavilion_pt --scene motion_blur --enable-motion-blur 1 --width 800 --height 450 --spp 256 --out results/basic/b09_motion_on
```

![Motion Blur OFF vs ON Comparison](../results/comparisons/cmp_b09_motion_blur.png)

**Observations**:
- **Left (`Motion Blur OFF`, frozen at $t = 0$)**: All three spheres and their cast shadows on the travertine pavers are completely sharp and stationary.
- **Right (`Motion Blur ON`, shutter $[0, 1]$)**:
  - The **static blue sphere** stays completely sharp, proving zero unintended blur on stationary geometry.
  - The **terracotta sphere** streaks smoothly horizontally across the frame, and its **shadow on the travertine floor streaks smoothly along with it** (confirming synchronized `ray.time` on shadow rays!).
  - The **golden metallic sphere** stretches cleanly upward in a vertical motion trail with preserved specular reflections.
