# Optional Task A1: Surface Area Heuristic (SAH) BVH Acceleration (2 pts — Guancheng Du)

## 1. Overview & Motivation

In complex architectural scenes like the **Barcelona Pavilion** (**5,311,719 unique triangles**, **97,203,711 instanced triangles** across 43 birch/poplar trees alongside large floor/wall slabs), primitive sizes and spatial densities vary by more than five orders of magnitude. Naive equal-count median splitting ([Basic Task B04](./basic_04_bvh_median.md)) creates overlapping bounding boxes with massive empty space, forcing rays to test dozens of irrelevant nodes and triangles.

We implement a **16-Bin Surface Area Heuristic (SAH) BVH** across all 3 coordinate axes (Wald 2007), integrated directly into our two-level BLAS + TLAS architecture and instrumented with exact theoretical SAH cost, node visits, AABB tests, primitive tests, and end-to-end render wall-clock timing.

---

## 2. Mathematical Derivation: Surface Area Heuristic (SAH)

By Cauchy's surface area theorem (Crofton's formula in 3D), the probability that a random uniformly distributed ray intersecting a convex parent bounding box $P$ also intersects a convex child bounding box $C \subseteq P$ equals the ratio of their surface areas:

$$
P(\text{hit } C \mid \text{hit } P) = \frac{S(C)}{S(P)}
$$

Therefore, partitioning $N$ primitives inside parent box $P$ into left subset $L$ ($N_L$ primitives, box $B_L$) and right subset $R$ ($N_R$ primitives, box $B_R$) has expected ray-intersection cost:

$$
C_{\text{SAH}}(L, R) = C_{\text{trav}} + \frac{S(B_L)}{S(P)}\, N_L\, C_{\text{isect}} + \frac{S(B_R)}{S(P)}\, N_R\, C_{\text{isect}}
$$

where we calibrate $C_{\text{trav}} = 0.125$ and $C_{\text{isect}} = 1.0$ (standard PBRT-v4 cost weights). If the best split cost across all candidate planes exceeds the leaf cost $C_{\text{leaf}} = N \cdot C_{\text{isect}}$ (and $N \le \text{max\_leaf}$), we terminate early and form a leaf.

### 2.1 $O(N)$ Binned SAH Evaluation ($K = 16$ Bins $\times$ 3 Axes)
Evaluating all $N - 1$ sorted splits costs $O(N \log^2 N)$. Instead, we project primitive centroids along each axis $a \in \{x, y, z\}$ into $K = 16$ uniform spatial bins in $O(N)$:
1. For each bin $b \in \{0, \dots, 15\}$, maintain primitive count $n_b$ and merged bounding box $\mathcal{B}_b$.
2. Run a forward prefix sweep ($b = 0 \dots 14$) and backward suffix sweep ($b = 15 \dots 1$) to compute $(N_L^{(k)}, B_L^{(k)})$ and $(N_R^{(k)}, B_R^{(k)})$ for all $K - 1 = 15$ candidate split planes in $O(K)$ time!
3. Select the globally minimal-cost `(best_axis, best_split)` across all $3 \times 15 = 45$ candidate partitions, then partition the primitive array in-place in $O(N)$ via `std::partition`.

### 2.2 Global Tree Quality Metric
After construction, `BVH::compute_sah_cost()` computes the exact theoretical expected traversal cost of the entire built hierarchy:

$$
\mathrm{SAH\_Cost}(\text{tree}) = \frac{1}{S(B_{\text{root}})} \left( \sum_{v \in \text{interior}} S(B_v)\, C_{\text{trav}} + \sum_{\ell \in \text{leaves}} S(B_\ell)\, N_\ell\, C_{\text{isect}} \right)
$$

---

## 3. Code Implementation Breakdown

| Component | File | Key Symbols |
|---|---|---|
| 16-Bin SAH Partitioner | `src/accel/bvh.cpp` | `BVH::build_recursive()` (`BVHSplitMethod::SAH`, `constexpr int N_BUCKETS = 16`) |
| Theoretical SAH Cost Evaluator | `src/accel/bvh.cpp` | `BVH::compute_sah_cost()` |
| Two-Level BLAS + TLAS Build | `src/scene/scene.cpp` | `Scene::build_bvh(BVHSplitMethod)` |
| Automated Verification & Benchmark | `src/main.cpp` | `run_bvh_benchmark()` (`--verify-bvh --scene pavilion_day --bvh-rays 300000`) |

---

## 4. Quantitative Benchmark & Verification Results

### 4.1 Automated Hit-Consistency & Traversal Benchmark (300,000 Camera Rays on Full Barcelona Pavilion)
Command:
```bash
./build/pavilion_pt --verify-bvh --scene pavilion_day --bvh-rays 300000
```
- **Scene complexity**: `5,311,719` unique triangles, **`97,203,711` instanced triangles**, `43` instances.
- **Exact geometric consistency**: **0 hit mismatches out of 300,000 rays** between Median BVH and SAH BVH (and **0 mismatches** vs. Brute Force on `basic_materials` over 50,000 rays).

| Metric | Median BVH (Baseline B04) | 16-Bin SAH BVH (Task A1) | Speedup / Improvement |
|---|---:|---:|---:|
| Build time (ms) | 1,406.475 ms | 3,152.080 ms | 0.45× (amortized over millions of rays) |
| Total nodes / leaves | 2,691,999 / 1,346,001 | 3,454,629 / 1,727,316 | Deeper spatial specialization |
| Max tree depth | 20 | 29 | Adaptive depth where geometry is dense |
| **Theoretical SAH cost** | 24.974 | **12.023** | **2.08× lower cost** |
| **Node visits / ray** | 80.661 | **25.266** | **3.19× fewer visits** |
| **AABB tests / ray** | 152.823 | **49.013** | **3.12× fewer AABB tests** |
| **Primitive tests / ray** | 19.066 | **3.974** | **4.80× fewer triangle tests** |
| **Trace time (1 thread, 300k rays)** | 334.028 ms | **121.921 ms** | **2.74× faster ray tracing!** |

### 4.2 End-to-End Full Path-Tracing Render Benchmark (192 Threads, `960×510`, 32 spp)
Commands:
```bash
./build/pavilion_pt --scene pavilion_day --bvh median --width 960 --height 510 --spp 32 --out results/opt_a/a1_pavilion_median
./build/pavilion_pt --scene pavilion_day --bvh sah    --width 960 --height 510 --spp 32 --out results/opt_a/a1_pavilion_sah
```

| BVH Mode | Full Render Time (192T) | Ray Throughput | Node Visits / Ray | Prim Tests / Ray | End-to-End Speedup |
|---|---:|---:|---:|---:|---:|
| Median BVH (`--bvh median`) | 2.72 s | 43.49 Mrays/s | 51.28 | 14.72 | 1.00× |
| **16-Bin SAH BVH (`--bvh sah`)** | **1.57 s** | **79.35 Mrays/s** | **19.74** | **3.91** | **1.73× faster (1.82× Mrays/s!)** |

At production quality (`1600×850`, 512 spp), the 1.75 s extra SAH build cost saves over **35+ seconds of rendering time per frame**, enabling our final 512-spp 97M-triangle Barcelona Pavilion renders to complete in just **48.5 s (114.2 Mrays/s)**!
