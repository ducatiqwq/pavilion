# Basic Task B05: Mapped Color Textures & Custom Procedural Barcelona Travertine Texture

## 1. Overview & Objectives

Textures bring architectural realism to both synthetic test scenes and the Barcelona Pavilion. Our texture subsystem implements:
1. **UV-Mapped Image Textures** loaded from linearized PFM caches with wrapping, RGB scaling, UV tiling, and full mipmap/EWA filtering support (see [Optional Task A4](./opt_A4_adaptive_mipmap.md)) — used across all real Barcelona Pavilion assets (`Mies-BCN_M081.png` travertine, `Mies-BCN_M01.png` onyx/marble, `Mies-BCN_M11.png` Tinos green marble, `wood.png`, `rocks.png`, and birch/poplar bark & leaf textures).
2. **Non-Trivial Custom Procedural Texture: Roman Barcelona Travertine Masonry (`TextureType::ProceduralTravertine`)**: Designed specifically to match the iconic warm cream/beige ashlar Roman travertine slabs lining Mies van der Rohe's pavilion walls, terrace floor, and courtyard bench — accompanied by a synchronized **procedural height field** (`TextureType::ProceduralTravertineHeight`) for height/bump relief (B4).

---

## 2. Procedural Barcelona Travertine Design

Unlike a trivial checkerboard, real Roman travertine exhibits four distinct multi-scale visual features that we synthesize analytically in `eval_travertine_color(u, v)` and `eval_travertine_height(u, v)`:

1. **Running-Bond Ashlar Slab Grid**:
   - Tiles UV space into rectangular masonry courses with half-slab row stagger (`row & 1 ? 0.5 : 0.0`).
   - Assigns each tile a deterministic pseudo-random hash `(cell_id)` that varies slab warmth, brightness, and vein phase so adjacent blocks never look repeated.
2. **Beveled Recessed Mortar Seams**:
   - Computes smooth distance to horizontal and vertical slab edges; creates slightly recessed, darker warm-grey mortar grooves (`mortar_mask`) that also carve crisp negative relief into the companion height map.
3. **Domain-Warped Sedimentary Travertine Veining**:
   - Warps the vertical coordinate $v$ with low-frequency 2D fBM (`fbm2(u*2.5, v*1.2, 4)`) and modulates layered horizontal bands (`sin(warped_v * freq)` + anisotropic stretched fBM `fbm2(u*6.0, v*22.0, 5)`) to reproduce natural limestone mineral strata.
4. **Characteristic Travertine Micro-Pores (Pitting)**:
   - High-frequency thresholded cellular/value noise stretched horizontally (`noise2(u*32, v*95)`) carves subtle dark sedimentary cavities characteristic of honed Roman travertine.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| Noise, fBM & Travertine Generators | `src/texture/procedural.h`, `src/texture/procedural.cpp` | `value_noise_2d()`, `fbm_2d()`, `fbm_3d()`, `eval_travertine_color()`, `eval_travertine_height()`, `eval_procedural_leaf_alpha()` |
| Unified Texture Interface | `src/texture/texture.h`, `src/texture/texture.cpp` | `Texture::eval_color()`, `Texture::eval_float()`, `Texture::make_image_color()`, `Texture::make_travertine()`, `Texture::make_travertine_height()` |
| Live Pavilion Toggle | `src/scene/pbrt_loader.cpp` | `--procedural-travertine` CLI flag swaps `pavet` slabs directly to procedural travertine! |

---

## 4. Visual Validation

### 4.1 Dedicated Texture Showcase (`procedural_texture`)
Command:
```bash
./build/pavilion_pt --scene procedural_texture --width 960 --height 540 --spp 256 --out results/basic/b05_procedural_travertine
```

![Mapped & Procedural Travertine Textures](../results/basic/b05_procedural_travertine.png)

*Wall, floor, and pedestal: our custom procedural Roman Travertine color + height relief texture (notice per-block tonal variation, staggered mortar joints, and horizontal sedimentary veining). Left sphere: real Barcelona Pavilion green Tinos marble (`Mies-BCN_M11.png`) with glossy coat. Right sphere: real Barcelona Pavilion wood (`wood.png`).*

### 4.2 Direct Integration into the Real Barcelona Pavilion Courtyard
Passing `--procedural-travertine` seamlessly replaces the pavilion's travertine courtyard pavers with our procedural shader:
```bash
./build/pavilion_pt --scene pavilion_closeup_travertine --width 960 --height 600 --spp 256 --out results/pavilion/pavilion_closeup_travertine
./build/pavilion_pt --scene pavilion_closeup_travertine --procedural-travertine --width 960 --height 600 --spp 256 --out results/pavilion/pavilion_closeup_travertine_proc
```

See the bottom two panels of the Pavilion close-up sheet (`Real Texture + Bump` vs. `Procedural Travertine`):

![Pavilion Travertine Real vs Procedural Comparison](../results/comparisons/cmp_b8_pavilion_closeups.png)
