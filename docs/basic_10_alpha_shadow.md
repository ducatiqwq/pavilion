# Basic Task B10: Alpha-Masked Geometry & Consistent Alpha Shadows

## 1. Overview & Objectives

Architectural foliage—such as the **43 birch (`Betula_pendula`) and white poplar (`Populus_alba`) trees** surrounding the Barcelona Pavilion—uses low-polygon leaf cards paired with high-resolution RGBA **alpha cutout masks** (`*_co.png`). Without consistent alpha testing on **both primary/bounce rays AND shadow/transmittance rays**, every leaf renders as an opaque black-bordered square card casting blocky rectangular shadows.

We implement fully consistent **stochastic & deterministic alpha-mask culling** directly inside the BVH traversal loop (`BVH::intersect` and `BVH::intersect_any`), ensuring that:
1. Transparent texels ($\alpha(\mathbf{u}) < 0.5$) are completely ignored as if no triangle existed—without terminating traversal or prematurely shrinking `ray.t_max`.
2. **Both visibility rays (primary, reflection, refraction) and shadow/NEE/volume transmittance rays** evaluate the exact same alpha callback, producing crisp, hole-accurate leaf silhouettes and dappled tree shadows.

---

## 2. Algorithm & Traversal Consistency

### 2.1 Why Naive Post-Hit Alpha Testing Fails
If alpha testing were deferred until *after* `BVH::intersect()` returned the closest hit, a ray hitting the transparent corner of a foreground leaf card would have to spawn a continuation ray repeatedly—wasting bounces, hitting `max_depth` inside dense tree canopies, and breaking `intersect_any()` shadow rays!

### 2.2 In-Traversal Alpha Rejection (`AlphaTestFn`)
Instead, our BVH accepts an optional `AlphaTestFn` predicate evaluated immediately upon a Möller–Trumbore triangle intersection *before* accepting the hit or tightening `ray.t_max`:

```cpp
// Inside BVH::intersect() and BVH::intersect_any()
if (alpha_test && mesh.alpha_tex_id >= 0) {
    Vec2 uv = mesh.interp_uv(tri_idx, hit_u, hit_v);
    if (!alpha_test(mesh.alpha_tex_id, uv)) {
        continue; // Transparent texel: ignore hit and keep traversing BVH!
    }
}
```
- **Zero extra bounce depth consumed** even when a sunlight shadow ray passes through 20 overlapping birch leaf cards in the Barcelona Pavilion canopy!
- **Identical alpha callback in `Scene::intersect()` AND `Scene::occluded()` / `Scene::transmittance()`**: Guarantees 100% geometric consistency between visible leaf cutouts and cast shadows.
- **Asset pipeline support**: `scripts/prepare_assets.py` automatically detects RGBA textures (`has_alpha = True`) and extracts the exact linear alpha channel into `*.alpha.pfm`, which `pbrt_loader.cpp` binds directly to PBRT's `"texture alpha"` shape parameter!

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Alpha Channel Extraction | `scripts/prepare_assets.py` | `convert_ldr()` writing `*.alpha.pfm` |
| Procedural Fenestrated Leaf Mask | `src/texture/procedural.cpp` | `eval_procedural_leaf_alpha(uv)` (serrated leaf with botanical perforations!) |
| In-Traversal Alpha Callback | `src/accel/bvh.h`, `src/accel/bvh.cpp` | `AlphaTestFn`, tested in `intersect()` & `intersect_any()` |
| Scene Intersection & Shadow Hook | `src/scene/scene.cpp` | `Scene::make_alpha_tester()`, `Scene::intersect()`, `Scene::occluded()` |
| PBRT `"texture alpha"` Binding | `src/scene/pbrt_loader.cpp` | `mesh.alpha_tex_id = find_tex(pm, "alpha")` |

---

## 4. Experimental Validation (`alpha_shadow` Scene & Barcelona Pavilion)

Our `alpha_shadow` validation scene suspends two foliage cards in front of a sunlit Roman Travertine wall:
- **Left Card**: Procedural serrated leaf with **6 interior circular perforations** (`Texture::make_procedural_leaf_alpha()`).
- **Right Card**: Real Barcelona Pavilion **birch leaf texture + RGBA alpha mask** (`Betula_pendula_lf_02_su_co.png`).

Commands:
```bash
./build/pavilion_pt --scene alpha_shadow --enable-alpha 0 --width 800 --height 450 --spp 192 --out results/basic/b10_alpha_off
./build/pavilion_pt --scene alpha_shadow --enable-alpha 1 --width 800 --height 450 --spp 192 --out results/basic/b10_alpha_on
```

![Alpha Shadows OFF vs ON Comparison](../results/comparisons/cmp_b10_alpha_shadow.png)

**Observations**:
- **Left (`Alpha Test OFF`)**: Both cards render as opaque rectangular quads (with solid black corners on the birch leaf) and cast ugly rectangular shadows onto the wall and floor.
- **Right (`Alpha Test ON`)**: Both leaves cut out cleanly along serrated organic contours—light shines right through the **6 circular holes** in the left leaf, casting **exact hole-perforated leaf shadows** on the travertine wall and floor, and the real Barcelona birch leaf casts a delicate petiole + jagged-edge botanical shadow!

This exact mechanism drives all **43 instanced trees (~92M foliage triangles)** in our Barcelona Pavilion renders, letting dappled Mediterranean sunlight filter naturally through the birch and poplar canopies!
