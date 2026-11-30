# Basic Task B07: Anti-Aliasing — Sub-Pixel Sampling & Reconstruction Filters

## 1. Overview & Objectives

Point-sampling each pixel at its center (`1 spp`) violates the Nyquist–Shannon sampling theorem on geometric silhouettes, thin architectural mullions, and high-frequency textures, causing severe staircase "jaggies" and moiré artifacts. We implement a full camera anti-aliasing pipeline supporting:
1. **Sub-Pixel Sampling Patterns (`AAMode`)**:
   - `None`: Deterministic pixel-center sampling `(0.5, 0.5)` (aliasing control baseline).
   - `Jittered`: Random uniform sub-pixel jitter within each pixel cell.
   - `StratifiedHalton`: Low-discrepancy 2D **Halton quasi-Monte Carlo sequence** (base 2 & base 3) with **Cranley–Patterson per-pixel random toroidal shift**, reducing discrepancy dramatically over pure pseudo-random sampling while avoiding structured moiré grids.
2. **Pixel Reconstruction Filters (`PixelFilterMode`)**:
   - `Box` ($r = 0.5$): Uniform averaging.
   - `Tent` ($r = 1.0$): Linearly decaying triangle filter.
   - `Gaussian` ($r = 1.5$, $\alpha = 2.0$): Smooth bell-curve attenuation ($w(x) = e^{-\alpha x^2} - e^{-\alpha r^2}$).
   - `Mitchell` ($r = 2.0$, $B = C = 1/3$): **Mitchell–Netravali cubic filter** offering an optimal perceptual balance between crisp edge sharpness and minimal ringing.

---

## 2. Mathematical Background

### 2.1 Halton Sequence with Cranley–Patterson Shift
For sample index $s \in \{0, \dots, N-1\}$, the radical inverse $\Phi_b(s)$ reflects the base-$b$ digits of $s$ across the decimal point into $[0, 1)$. To eliminate coherent structured artifacts across neighboring pixels while keeping every pixel's samples maximally well-distributed, we apply a per-pixel random shift $(\xi_x, \xi_y) \in [0, 1)^2$:

$$
u_s = \big(\Phi_2(s) + \xi_x\big) \bmod 1, \qquad v_s = \big(\Phi_3(s) + \xi_y\big) \bmod 1
$$

### 2.2 Importance-Weighted Pixel Reconstruction
For a filter $f(\Delta x, \Delta y)$ with support $[-r, r]^2$, we sample sub-pixel offsets $(\Delta x, \Delta y) \in [-r, r]^2$ and accumulate weighted radiance normalized by total filter weight:

$$
I(x, y) = \frac{\sum_{s=0}^{N-1} f(\Delta x_s, \Delta y_s)\, L_s}{\sum_{s=0}^{N-1} f(\Delta x_s, \Delta y_s)}
$$

For **Mitchell–Netravali** ($B = C = \frac{1}{3}$), the 1D kernel is:

$$
k(x) = \frac{1}{6} \begin{cases}
(12 - 9B - 6C)|x|^3 + (-18 + 12B + 6C)|x|^2 + (6 - 2B), & |x| < 1 \\
(-B - 6C)|x|^3 + (6B + 30C)|x|^2 + (-12B - 48C)|x| + (8B + 24C), & 1 \le |x| < 2 \\
0, & |x| \ge 2
\end{cases}
$$

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Radical Inverse & Halton 2D | `src/core/rng.h` | `radical_inverse()`, `halton_2d()` |
| Sub-Pixel Offsets & 4 Filter Kernels | `src/camera/camera.h`, `src/camera/camera.cpp` | `AAMode`, `PixelFilterMode`, `Camera::eval_filter()`, `Camera::generate_ray()` |
| Weighted Pixel Accumulation | `src/integrator/pathtracer.cpp` | `weight_sum` normalization per pixel in `PathTracer::render()` |

---

## 4. Experimental Validation (`anti_aliasing` Scene)

We designed the `anti_aliasing` stress-test scene with **sub-pixel-width tilted wire lattice bars**, a receding **high-contrast checkerboard floor**, and a **smooth metallic sphere** reflecting both:

```bash
./build/pavilion_pt --scene anti_aliasing --aa none   --filter box      --width 800 --height 480 --spp 1  --out results/basic/b07_aa_none_1spp
./build/pavilion_pt --scene anti_aliasing --aa jitter --filter box      --width 800 --height 480 --spp 16 --out results/basic/b07_aa_jitter_16spp
./build/pavilion_pt --scene anti_aliasing --aa halton --filter gaussian --width 800 --height 480 --spp 64 --out results/basic/b07_aa_halton_64spp
./build/pavilion_pt --scene anti_aliasing --aa halton --filter mitchell --width 800 --height 480 --spp 64 --out results/basic/b07_aa_mitchell_64spp
```

### Full Frame Comparison
![Anti-Aliasing Full Comparison](../results/comparisons/cmp_b07_aa_full.png)

### 2× Nearest-Neighbor Zoomed Detail (Thin Wires, Sphere Silhouette & Checkerboard)
![Anti-Aliasing 2x Zoomed Comparison](../results/comparisons/cmp_b07_aa_zoom.png)

**Observations**:
- **No AA (1 spp center)**: Thin slanted wires break into dashed jagged segments; sphere rim and checkerboard horizon exhibit harsh staircase aliasing.
- **Jittered (16 spp Box)**: Eliminates wire breakup and checkerboard moiré dramatically, though minor pixel-box blur and noise remain.
- **Stratified Halton (64 spp Gaussian vs. Mitchell)**: Completely smooth silhouettes, continuous sub-pixel wires, and clean floor perspective; **Gaussian** yields ultra-smooth transitions while **Mitchell–Netravali** preserves slightly crisper edge acutance on the wire lattice and specular highlights.
