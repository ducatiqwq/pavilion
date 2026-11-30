# Basic Task B04: Baseline Acceleration Structure — Median-Split BVH

## 1. Overview & Objectives

Tracing hundreds of millions of rays against the **97.2-million-triangle** Barcelona Pavilion is completely intractable with $O(N)$ brute-force intersection. As our baseline acceleration structure (which also serves as the exact control baseline against our 16-bin SAH BVH in [Optional Task A1](./opt_A1_sah_bvh.md)), we implement a **Two-Level Bounding Volume Hierarchy (BLAS + TLAS)** using **longest-axis spatial/object median splitting**, cache-aligned **32-byte linear nodes**, and fast **slab-method ray-AABB intersection** with front-to-back child ordering.

---

## 2. Algorithm & Data Structure Design

### 2.1 Compact 32-Byte Linear Node Layout
Every node in the flattened DFS pre-order array occupies exactly **32 bytes** (half a CPU cache line):
```cpp
struct alignas(32) BVHNode {
    AABB bounds;            // 24 bytes (min.xyz, max.xyz)
    uint32_t offset;        // leaf: first_prim_offset | interior: second_child_index
    uint16_t prim_count;    // >0 for leaf, 0 for interior
    uint8_t  axis;          // split axis (0=X, 1=Y, 2=Z)
    uint8_t  pad;
};
```
Because nodes are laid out in depth-first pre-order, the left child of an interior node `idx` is **always** `idx + 1`, so only the right child index (`offset`) needs to be stored.

### 2.2 Median-Split Construction (`BVHSplitMethod::Median`)
At each build step over primitive range `[start, end)`:
1. Compute the bounding box `node_bounds` of all primitives and the bounding box `centroid_bounds` of their centroids.
2. Select the longest axis `axis = centroid_bounds.longest_axis()`.
3. Partition the primitive slice around the midpoint `mid = (start + end) / 2` in $O(N)$ expected time via `std::nth_element` comparing `centroid[axis]`.
4. Stop recursion and create a leaf when `count <= max_leaf_size` (default 4) or centroid extent collapses.

### 2.3 Two-Level Instancing (BLAS + TLAS)
- **BLAS (Bottom-Level Acceleration Structure)**: Each unique `ObjectTemplate` (e.g., each birch/poplar tree species with hundreds of thousands of leaf triangles) builds its own local-space BVH once.
- **TLAS (Top-Level Acceleration Structure)**: Stores world-space scene meshes, analytical spheres, and `Instance` primitives whose AABBs conservatively enclose their animated `[t0, t1]` world transforms. When a ray hits an `Instance`, it transforms into local space at `ray.time` and traverses the shared BLAS—enabling **97.2M instanced triangles** in minimal RAM!

### 2.4 Slab Traversal with Front-to-Back Ordering & Instrumentation
- Uses precomputed `inv_dir` and sign bits `dir_is_neg[3]` for branch-free slab AABB tests (`AABB::intersect`).
- When both children are hit, pushes the farther child onto a fixed 64-entry thread-local stack and immediately descends into the nearer child (maximizing early `ray.t_max` culling).
- Supports transparent alpha-mask callbacks (`AlphaTestFn`) for consistent alpha shadows (B10) and tracks exact per-ray `node_visits`, `aabb_tests`, and `prim_tests` counters.

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| AABB & Slab Intersector | `src/core/aabb.h` | `AABB::expand()`, `AABB::surface_area()`, `AABB::intersect()` |
| Triangles, Spheres & Instances | `src/accel/primitive.h` | `intersect_triangle_mt()` (Möller–Trumbore), `intersect_sphere()`, `Instance` |
| Linear BVH & Brute-Force Ref | `src/accel/bvh.h`, `src/accel/bvh.cpp` | `BVH::build()`, `BVH::intersect()`, `BVH::intersect_any()`, `BVH::intersect_bruteforce()`, `BVH::compute_sah_cost()` |
| Two-Level BLAS/TLAS Assembly | `src/scene/scene.cpp` | `Scene::build_bvh()` |

---

## 4. Correctness Verification & Baseline Performance

We verify exact geometric equivalence by tracing identical deterministic camera ray batches against Brute-Force, Median BVH, and SAH BVH:

```bash
# Verify 0 mismatches vs Brute-Force on basic_materials (50,000 rays)
./build/pavilion_pt --verify-bvh --scene basic_materials --bvh-rays 50000

# Verify & benchmark Median BVH on full 97.2M-triangle Barcelona Pavilion (300,000 rays)
./build/pavilion_pt --verify-bvh --scene pavilion_day --bvh-rays 300000
```

| Scene | Primitives (Instanced) | Rays Checked | Brute-Force vs Median Mismatches | Median Build Time | Median Nodes / Leaves | Median Max Depth | Node Visits / Ray | Prim Tests / Ray | 1T Trace Time |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `basic_materials` | 6 tris + 4 spheres | 50,000 | **0** | 0.009 ms | 7 / 4 | 2 | 4.333 | 3.978 | 6.396 ms |
| `pavilion_day` | 97,203,711 tris (43 inst.) | 300,000 | **0** (vs SAH) | **1,406.5 ms** | 2,691,999 / 1,346,001 | 20 | 80.661 | 19.066 | 334.028 ms |

End-to-end 192-thread render of `pavilion_day` (`960×510`, 32 spp) with Median BVH completes in **2.72 s (43.49 Mrays/s)**. See [Optional Task A1: SAH BVH](./opt_A1_sah_bvh.md) for how 16-bin Surface Area Heuristic splitting cuts primitive tests by **4.80×** and accelerates trace time by **2.74×**!
