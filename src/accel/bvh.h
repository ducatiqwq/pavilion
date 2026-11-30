#pragma once

#include "accel/primitive.h"
#include "core/aabb.h"
#include "core/ray.h"
#include <cstdint>
#include <functional>
#include <vector>

namespace pt {

enum class BVHSplitMethod {
    Median = 0, // Basic Task B04: spatial/object median split
    SAH = 1     // Optional Task A1: Binned Surface Area Heuristic
};

struct BVHStats {
    uint64_t node_visits = 0;
    uint64_t aabb_tests = 0;
    uint64_t prim_tests = 0;
    uint64_t rays_traced = 0;
};

struct BVHBuildMetrics {
    BVHSplitMethod method = BVHSplitMethod::SAH;
    uint32_t num_primitives = 0;
    uint32_t num_nodes = 0;
    uint32_t num_leaves = 0;
    uint32_t max_depth = 0;
    double build_ms = 0.0;
    double sah_cost = 0.0;
};

// Compact 32-byte linear BVH node for cache-friendly traversal
struct alignas(32) LinearBVHNode {
    AABB bounds;
    union {
        uint32_t prim_offset;    // leaf: start offset into ordered prims
        uint32_t second_child;   // interior: index of right child (left child is node_idx + 1)
    };
    uint16_t prim_count;         // 0 => interior node, >0 => leaf
    uint8_t axis;                // split axis (0=x, 1=y, 2=z)
    uint8_t pad;
};

// Callback for alpha cutout tests during BVH traversal (Task B10)
using AlphaTestFn = std::function<bool(int alpha_tex_id, const Vec2& uv)>;

// Geometry store referenced by a BVH (either top-level Scene or an ObjectTemplate)
struct GeometryStore {
    const std::vector<TriangleMesh>* meshes = nullptr;
    const std::vector<Sphere>* spheres = nullptr;
    const std::vector<Instance>* instances = nullptr;
    const std::vector<ObjectTemplate>* objects = nullptr;
};

class BVH {
public:
    BVH() = default;

    BVHBuildMetrics build(const GeometryStore& geom,
                          std::vector<PrimitiveRef> prims,
                          BVHSplitMethod method = BVHSplitMethod::SAH,
                          int max_leaf_prims = 4);

    bool intersect(const Ray& ray, SurfaceInteraction& si,
                   const AlphaTestFn* alpha_test = nullptr,
                   BVHStats* stats = nullptr) const;

    bool occluded(const Ray& ray,
                  const AlphaTestFn* alpha_test = nullptr,
                  BVHStats* stats = nullptr) const;

    // Brute-force reference intersection for verifying BVH hit consistency (Tasks B04 & A1)
    bool intersect_bruteforce(const Ray& ray, SurfaceInteraction& si,
                              const AlphaTestFn* alpha_test = nullptr) const;

    AABB world_bounds() const {
        return nodes_.empty() ? AABB() : nodes_[0].bounds;
    }

    const BVHBuildMetrics& metrics() const { return metrics_; }
    bool empty() const { return nodes_.empty(); }

private:
    struct BuildPrim {
        PrimitiveRef ref;
        AABB bounds;
        Vec3 centroid;
    };

    uint32_t build_recursive(std::vector<BuildPrim>& build_prims,
                             uint32_t start, uint32_t end,
                             uint32_t depth,
                             BVHSplitMethod method,
                             int max_leaf_prims);

    bool intersect_prim(const PrimitiveRef& ref, const Ray& ray, float t_max,
                        SurfaceInteraction& si,
                        const AlphaTestFn* alpha_test,
                        BVHStats* stats) const;

    bool occluded_prim(const PrimitiveRef& ref, const Ray& ray, float t_max,
                       const AlphaTestFn* alpha_test,
                       BVHStats* stats) const;

    AABB prim_bounds(const PrimitiveRef& ref) const;

    GeometryStore geom_;
    std::vector<PrimitiveRef> prims_;
    std::vector<LinearBVHNode> nodes_;
    BVHBuildMetrics metrics_;
};

} // namespace pt
