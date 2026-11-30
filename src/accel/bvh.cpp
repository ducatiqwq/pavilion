#include "accel/bvh.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace pt {

AABB BVH::prim_bounds(const PrimitiveRef& ref) const {
    if (ref.type == PrimType::Triangle) {
        return (*geom_.meshes)[ref.obj_idx].tri_bounds(ref.tri_idx);
    } else if (ref.type == PrimType::Sphere) {
        return (*geom_.spheres)[ref.obj_idx].bounds();
    } else {
        return (*geom_.instances)[ref.obj_idx].world_bounds;
    }
}

BVHBuildMetrics BVH::build(const GeometryStore& geom,
                           std::vector<PrimitiveRef> prims,
                           BVHSplitMethod method,
                           int max_leaf_prims) {
    auto t0 = std::chrono::steady_clock::now();
    geom_ = geom;
    prims_.clear();
    nodes_.clear();
    metrics_ = BVHBuildMetrics{};
    metrics_.method = method;
    metrics_.num_primitives = static_cast<uint32_t>(prims.size());

    if (prims.empty()) return metrics_;

    std::vector<BuildPrim> build_prims;
    build_prims.reserve(prims.size());
    for (const auto& p : prims) {
        AABB b = prim_bounds(p);
        build_prims.push_back({p, b, b.centroid()});
    }

    prims_.reserve(prims.size());
    nodes_.reserve(std::max<size_t>(2, prims.size() * 2));

    build_recursive(build_prims, 0, static_cast<uint32_t>(build_prims.size()), 0, method, max_leaf_prims);

    auto t1 = std::chrono::steady_clock::now();
    metrics_.build_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    metrics_.num_nodes = static_cast<uint32_t>(nodes_.size());

    // Compute exact theoretical SAH cost of the constructed tree for diagnostic comparison
    double root_sa = std::max<double>(1e-12, nodes_[0].bounds.surface_area());
    double total_cost = 0.0;
    for (const auto& n : nodes_) {
        double p_hit = n.bounds.surface_area() / root_sa;
        if (n.prim_count > 0) {
            total_cost += p_hit * static_cast<double>(n.prim_count);
        } else {
            total_cost += p_hit * 0.5; // traversal cost relative to 1.0 prim intersection
        }
    }
    metrics_.sah_cost = total_cost;
    return metrics_;
}

uint32_t BVH::build_recursive(std::vector<BuildPrim>& build_prims,
                              uint32_t start, uint32_t end,
                              uint32_t depth,
                              BVHSplitMethod method,
                              int max_leaf_prims) {
    metrics_.max_depth = std::max(metrics_.max_depth, depth);
    uint32_t node_idx = static_cast<uint32_t>(nodes_.size());
    nodes_.push_back(LinearBVHNode{});

    AABB bounds;
    AABB centroid_bounds;
    for (uint32_t i = start; i < end; ++i) {
        bounds.expand(build_prims[i].bounds);
        centroid_bounds.expand(build_prims[i].centroid);
    }

    uint32_t count = end - start;
    auto make_leaf = [&]() {
        uint32_t offset = static_cast<uint32_t>(prims_.size());
        for (uint32_t i = start; i < end; ++i) {
            prims_.push_back(build_prims[i].ref);
        }
        nodes_[node_idx].bounds = bounds;
        nodes_[node_idx].prim_offset = offset;
        nodes_[node_idx].prim_count = static_cast<uint16_t>(std::min<uint32_t>(count, 65535));
        nodes_[node_idx].axis = 0;
        metrics_.num_leaves++;
        return node_idx;
    };

    if (count <= static_cast<uint32_t>(max_leaf_prims) || depth >= 60) {
        return make_leaf();
    }

    int axis = centroid_bounds.max_extent();
    if (centroid_bounds.bmax[axis] - centroid_bounds.bmin[axis] < 1e-7f) {
        return make_leaf();
    }

    uint32_t mid = (start + end) / 2;

    if (method == BVHSplitMethod::Median || count <= 4) {
        // Basic Task B04: Object-median split along longest centroid extent
        std::nth_element(
            build_prims.begin() + start,
            build_prims.begin() + mid,
            build_prims.begin() + end,
            [axis](const BuildPrim& a, const BuildPrim& b) {
                return a.centroid[axis] < b.centroid[axis];
            }
        );
    } else {
        // Optional Task A1: 16-Bin Surface Area Heuristic (SAH) across all 3 axes
        constexpr int NUM_BINS = 16;
        struct Bin {
            AABB bounds;
            uint32_t count = 0;
        };

        float parent_sa = std::max(1e-12f, bounds.surface_area());
        constexpr float C_TRAV = 0.25f;
        constexpr float C_ISECT = 1.0f;
        float leaf_cost = static_cast<float>(count) * C_ISECT;

        float best_cost = INF;
        int best_axis = -1;
        int best_split = -1;

        for (int ax = 0; ax < 3; ++ax) {
            float extent = centroid_bounds.bmax[ax] - centroid_bounds.bmin[ax];
            if (extent < 1e-7f) continue;

            Bin bins[NUM_BINS];
            float inv_ext = static_cast<float>(NUM_BINS) / extent;
            for (uint32_t i = start; i < end; ++i) {
                int b = static_cast<int>((build_prims[i].centroid[ax] - centroid_bounds.bmin[ax]) * inv_ext);
                if (b >= NUM_BINS) b = NUM_BINS - 1;
                if (b < 0) b = 0;
                bins[b].count++;
                bins[b].bounds.expand(build_prims[i].bounds);
            }

            // Prefix/suffix sweeps for O(NUM_BINS) SAH cost evaluation
            AABB left_box[NUM_BINS - 1];
            uint32_t left_cnt[NUM_BINS - 1];
            AABB acc_b;
            uint32_t acc_c = 0;
            for (int i = 0; i < NUM_BINS - 1; ++i) {
                acc_b.expand(bins[i].bounds);
                acc_c += bins[i].count;
                left_box[i] = acc_b;
                left_cnt[i] = acc_c;
            }

            acc_b = AABB();
            acc_c = 0;
            for (int i = NUM_BINS - 1; i >= 1; --i) {
                acc_b.expand(bins[i].bounds);
                acc_c += bins[i].count;
                uint32_t lc = left_cnt[i - 1];
                uint32_t rc = acc_c;
                if (lc == 0 || rc == 0) continue;
                float cost = C_TRAV + C_ISECT * (
                    left_box[i - 1].surface_area() * static_cast<float>(lc) +
                    acc_b.surface_area() * static_cast<float>(rc)
                ) / parent_sa;
                if (cost < best_cost) {
                    best_cost = cost;
                    best_axis = ax;
                    best_split = i;
                }
            }
        }

        if (best_axis == -1 || (best_cost >= leaf_cost && count <= 16)) {
            return make_leaf();
        }

        axis = best_axis;
        float extent = centroid_bounds.bmax[axis] - centroid_bounds.bmin[axis];
        float inv_ext = static_cast<float>(NUM_BINS) / extent;
        auto it = std::partition(
            build_prims.begin() + start,
            build_prims.begin() + end,
            [&](const BuildPrim& p) {
                int b = static_cast<int>((p.centroid[axis] - centroid_bounds.bmin[axis]) * inv_ext);
                if (b >= NUM_BINS) b = NUM_BINS - 1;
                if (b < 0) b = 0;
                return b < best_split;
            }
        );
        mid = static_cast<uint32_t>(it - build_prims.begin());
        if (mid == start || mid == end) {
            mid = (start + end) / 2;
            std::nth_element(
                build_prims.begin() + start,
                build_prims.begin() + mid,
                build_prims.begin() + end,
                [axis](const BuildPrim& a, const BuildPrim& b) {
                    return a.centroid[axis] < b.centroid[axis];
                }
            );
        }
    }

    // Left child is always stored immediately at node_idx + 1 (DFS preorder layout)
    build_recursive(build_prims, start, mid, depth + 1, method, max_leaf_prims);
    uint32_t right_idx = build_recursive(build_prims, mid, end, depth + 1, method, max_leaf_prims);

    nodes_[node_idx].bounds = bounds;
    nodes_[node_idx].second_child = right_idx;
    nodes_[node_idx].prim_count = 0;
    nodes_[node_idx].axis = static_cast<uint8_t>(axis);
    return node_idx;
}

bool BVH::intersect_prim(const PrimitiveRef& ref, const Ray& ray, float t_max,
                         SurfaceInteraction& si,
                         const AlphaTestFn* alpha_test,
                         BVHStats* stats) const {
    if (stats) stats->prim_tests++;

    if (ref.type == PrimType::Triangle) {
        const TriangleMesh& mesh = (*geom_.meshes)[ref.obj_idx];
        float t, b1, b2;
        Vec2 uv;
        if (!mesh.intersect_triangle(ref.tri_idx, ray, t_max, t, b1, b2, uv)) return false;
        if (alpha_test && mesh.alpha_tex_id >= 0) {
            if (!(*alpha_test)(mesh.alpha_tex_id, uv)) return false;
        }
        mesh.fill_interaction(ref.tri_idx, ray, t, b1, b2, si);
        return true;
    } else if (ref.type == PrimType::Sphere) {
        const Sphere& sph = (*geom_.spheres)[ref.obj_idx];
        SurfaceInteraction tmp;
        if (!sph.intersect(ray, t_max, tmp)) return false;
        if (alpha_test && sph.alpha_tex_id >= 0) {
            if (!(*alpha_test)(sph.alpha_tex_id, tmp.uv)) return false;
        }
        si = tmp;
        return true;
    } else {
        // Two-level instancing + time-varying Motion Blur (B09)
        const Instance& inst = (*geom_.instances)[ref.obj_idx];
        const ObjectTemplate& obj = (*geom_.objects)[inst.object_id];
        if (!obj.bvh || obj.bvh->empty()) return false;

        Transform xf = inst.transform_at(ray.time);
        Transform inv_xf = xf.inverse();

        Ray local_ray = ray;
        local_ray.o = inv_xf.apply_point(ray.o);
        local_ray.d = inv_xf.apply_vector(ray.d);
        local_ray.t_max = t_max;

        SurfaceInteraction local_si;
        if (!obj.bvh->intersect(local_ray, local_si, alpha_test, stats)) return false;

        // Transform surface interaction back to world space
        si = local_si;
        si.p = xf.apply_point(local_si.p);
        si.ng = normalize(xf.apply_normal(local_si.ng));
        si.ns = normalize(xf.apply_normal(local_si.ns));
        si.dpdu = xf.apply_vector(local_si.dpdu);
        si.dpdv = xf.apply_vector(local_si.dpdv);
        si.wo = normalize(-ray.d);
        // Ensure normals face incoming ray consistently after potential negative-scale transform
        si.front_face = local_si.front_face;
        if (dot(ray.d, si.ng) > 0.0f) si.ng = -si.ng;
        if (dot(si.ns, si.ng) < 0.0f) si.ns = -si.ns;
        if (inst.override_mat_id >= 0) si.mat_id = inst.override_mat_id;
        return true;
    }
}

bool BVH::occluded_prim(const PrimitiveRef& ref, const Ray& ray, float t_max,
                        const AlphaTestFn* alpha_test,
                        BVHStats* stats) const {
    if (stats) stats->prim_tests++;

    if (ref.type == PrimType::Triangle) {
        const TriangleMesh& mesh = (*geom_.meshes)[ref.obj_idx];
        float t, b1, b2;
        Vec2 uv;
        if (!mesh.intersect_triangle(ref.tri_idx, ray, t_max, t, b1, b2, uv)) return false;
        if (alpha_test && mesh.alpha_tex_id >= 0) {
            return (*alpha_test)(mesh.alpha_tex_id, uv);
        }
        return true;
    } else if (ref.type == PrimType::Sphere) {
        const Sphere& sph = (*geom_.spheres)[ref.obj_idx];
        SurfaceInteraction tmp;
        if (!sph.intersect(ray, t_max, tmp)) return false;
        if (alpha_test && sph.alpha_tex_id >= 0) {
            return (*alpha_test)(sph.alpha_tex_id, tmp.uv);
        }
        return true;
    } else {
        const Instance& inst = (*geom_.instances)[ref.obj_idx];
        const ObjectTemplate& obj = (*geom_.objects)[inst.object_id];
        if (!obj.bvh || obj.bvh->empty()) return false;

        Transform xf = inst.transform_at(ray.time);
        Transform inv_xf = xf.inverse();

        Ray local_ray = ray;
        local_ray.o = inv_xf.apply_point(ray.o);
        local_ray.d = inv_xf.apply_vector(ray.d);
        local_ray.t_max = t_max;
        return obj.bvh->occluded(local_ray, alpha_test, stats);
    }
}

bool BVH::intersect(const Ray& ray, SurfaceInteraction& si,
                    const AlphaTestFn* alpha_test,
                    BVHStats* stats) const {
    if (nodes_.empty()) return false;
    if (stats) stats->rays_traced++;

    Vec3 inv_d(
        std::abs(ray.d.x) > 1e-12f ? 1.0f / ray.d.x : std::copysign(1e12f, ray.d.x),
        std::abs(ray.d.y) > 1e-12f ? 1.0f / ray.d.y : std::copysign(1e12f, ray.d.y),
        std::abs(ray.d.z) > 1e-12f ? 1.0f / ray.d.z : std::copysign(1e12f, ray.d.z)
    );

    float t_best = ray.t_max;
    bool hit = false;

    uint32_t stack[64];
    float stack_t[64];
    int sp = 0;

    float root_t = 0.0f;
    if (stats) stats->aabb_tests++;
    if (!nodes_[0].bounds.intersect(ray, inv_d, t_best, root_t)) return false;

    uint32_t cur = 0;
    while (true) {
        if (stats) stats->node_visits++;
        const LinearBVHNode& node = nodes_[cur];
        if (node.prim_count > 0) {
            for (uint32_t i = 0; i < node.prim_count; ++i) {
                SurfaceInteraction tmp;
                if (intersect_prim(prims_[node.prim_offset + i], ray, t_best, tmp, alpha_test, stats)) {
                    t_best = tmp.t;
                    si = tmp;
                    hit = true;
                }
            }
            // Pop next valid node whose entry distance is still closer than t_best
            while (sp > 0) {
                --sp;
                if (stack_t[sp] <= t_best) {
                    cur = stack[sp];
                    goto next_iter;
                }
            }
            break;
        } else {
            uint32_t c0 = cur + 1;
            uint32_t c1 = node.second_child;
            float t0 = 0.0f, t1 = 0.0f;
            if (stats) stats->aabb_tests += 2;
            bool h0 = nodes_[c0].bounds.intersect(ray, inv_d, t_best, t0);
            bool h1 = nodes_[c1].bounds.intersect(ray, inv_d, t_best, t1);

            if (h0 && h1) {
                // Front-to-back ordered traversal: push farther child, visit nearer child first
                if (t0 <= t1) {
                    stack[sp] = c1; stack_t[sp] = t1; ++sp;
                    cur = c0;
                } else {
                    stack[sp] = c0; stack_t[sp] = t0; ++sp;
                    cur = c1;
                }
                continue;
            } else if (h0) {
                cur = c0;
                continue;
            } else if (h1) {
                cur = c1;
                continue;
            }
            while (sp > 0) {
                --sp;
                if (stack_t[sp] <= t_best) {
                    cur = stack[sp];
                    goto next_iter;
                }
            }
            break;
        }
    next_iter:;
    }
    return hit;
}

bool BVH::occluded(const Ray& ray,
                   const AlphaTestFn* alpha_test,
                   BVHStats* stats) const {
    if (nodes_.empty()) return false;
    if (stats) stats->rays_traced++;

    Vec3 inv_d(
        std::abs(ray.d.x) > 1e-12f ? 1.0f / ray.d.x : std::copysign(1e12f, ray.d.x),
        std::abs(ray.d.y) > 1e-12f ? 1.0f / ray.d.y : std::copysign(1e12f, ray.d.y),
        std::abs(ray.d.z) > 1e-12f ? 1.0f / ray.d.z : std::copysign(1e12f, ray.d.z)
    );

    float t_max = ray.t_max;
    float root_t = 0.0f;
    if (stats) stats->aabb_tests++;
    if (!nodes_[0].bounds.intersect(ray, inv_d, t_max, root_t)) return false;

    uint32_t stack[64];
    int sp = 0;
    uint32_t cur = 0;

    while (true) {
        if (stats) stats->node_visits++;
        const LinearBVHNode& node = nodes_[cur];
        if (node.prim_count > 0) {
            for (uint32_t i = 0; i < node.prim_count; ++i) {
                if (occluded_prim(prims_[node.prim_offset + i], ray, t_max, alpha_test, stats)) {
                    return true;
                }
            }
            if (sp == 0) return false;
            cur = stack[--sp];
        } else {
            uint32_t c0 = cur + 1;
            uint32_t c1 = node.second_child;
            float t0 = 0.0f, t1 = 0.0f;
            if (stats) stats->aabb_tests += 2;
            bool h0 = nodes_[c0].bounds.intersect(ray, inv_d, t_max, t0);
            bool h1 = nodes_[c1].bounds.intersect(ray, inv_d, t_max, t1);
            if (h0 && h1) {
                if (t0 <= t1) { stack[sp++] = c1; cur = c0; }
                else          { stack[sp++] = c0; cur = c1; }
            } else if (h0) {
                cur = c0;
            } else if (h1) {
                cur = c1;
            } else {
                if (sp == 0) return false;
                cur = stack[--sp];
            }
        }
    }
}

bool BVH::intersect_bruteforce(const Ray& ray, SurfaceInteraction& si,
                               const AlphaTestFn* alpha_test) const {
    float t_best = ray.t_max;
    bool hit = false;
    for (const auto& ref : prims_) {
        SurfaceInteraction tmp;
        if (intersect_prim(ref, ray, t_best, tmp, alpha_test, nullptr)) {
            t_best = tmp.t;
            si = tmp;
            hit = true;
        }
    }
    return hit;
}

} // namespace pt
