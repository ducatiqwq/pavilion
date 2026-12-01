#include "scene/scene.h"

#include <cmath>

namespace pt {

TriangleMesh Scene::make_quad(const Vec3& p0, const Vec3& u_edge, const Vec3& v_edge,
                              int mat_id, float uv_scale_u, float uv_scale_v, int alpha_tex_id) {
    TriangleMesh m;
    m.mat_id = mat_id;
    m.alpha_tex_id = alpha_tex_id;
    Vec3 n = normalize(cross(u_edge, v_edge));
    m.positions = {p0, p0 + u_edge, p0 + u_edge + v_edge, p0 + v_edge};
    m.normals = {n, n, n, n};
    m.uvs = {
        {0.0f, 0.0f},
        {uv_scale_u, 0.0f},
        {uv_scale_u, uv_scale_v},
        {0.0f, uv_scale_v}
    };
    m.indices = {0, 1, 2, 0, 2, 3};
    return m;
}

TriangleMesh Scene::make_box(const Vec3& mn, const Vec3& mx, int mat_id, float uv_scale) {
    TriangleMesh m;
    m.mat_id = mat_id;
    auto add_face = [&](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& n) {
        uint32_t base = static_cast<uint32_t>(m.positions.size());
        m.positions.push_back(a); m.positions.push_back(b);
        m.positions.push_back(c); m.positions.push_back(d);
        for (int i = 0; i < 4; ++i) m.normals.push_back(n);
        m.uvs.push_back({0, 0}); m.uvs.push_back({uv_scale, 0});
        m.uvs.push_back({uv_scale, uv_scale}); m.uvs.push_back({0, uv_scale});
        m.indices.push_back(base + 0); m.indices.push_back(base + 1); m.indices.push_back(base + 2);
        m.indices.push_back(base + 0); m.indices.push_back(base + 2); m.indices.push_back(base + 3);
    };
    // +Z, -Z, +X, -X, +Y, -Y (outward normals)
    add_face({mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}, {0, 0, 1});
    add_face({mx.x, mn.y, mn.z}, {mn.x, mn.y, mn.z}, {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {0, 0, -1});
    add_face({mx.x, mn.y, mx.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {1, 0, 0});
    add_face({mn.x, mn.y, mn.z}, {mn.x, mn.y, mx.z}, {mn.x, mx.y, mx.z}, {mn.x, mx.y, mn.z}, {-1, 0, 0});
    add_face({mn.x, mx.y, mx.z}, {mx.x, mx.y, mx.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {0, 1, 0});
    add_face({mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z}, {0, -1, 0});
    return m;
}

TriangleMesh Scene::make_prism(const Vec3& center, float width, float height, float depth, int mat_id) {
    // Equilateral triangular optical prism (axis along Y, triangle in XZ plane, apex pointing +Z)
    TriangleMesh m;
    m.mat_id = mat_id;
    float hw = width * 0.5f;
    float hh = height * 0.5f;
    float r_z = depth * 0.5f;

    Vec3 a0(center.x - hw, center.y - hh, center.z - r_z);
    Vec3 b0(center.x + hw, center.y - hh, center.z - r_z);
    Vec3 c0(center.x,      center.y - hh, center.z + r_z);

    Vec3 a1(a0.x, center.y + hh, a0.z);
    Vec3 b1(b0.x, center.y + hh, b0.z);
    Vec3 c1(c0.x, center.y + hh, c0.z);

    auto add_tri = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2) {
        uint32_t base = static_cast<uint32_t>(m.positions.size());
        Vec3 n = normalize(cross(p1 - p0, p2 - p0));
        m.positions.push_back(p0); m.positions.push_back(p1); m.positions.push_back(p2);
        m.normals.push_back(n); m.normals.push_back(n); m.normals.push_back(n);
        m.uvs.push_back({0, 0}); m.uvs.push_back({1, 0}); m.uvs.push_back({0.5f, 1});
        m.indices.push_back(base); m.indices.push_back(base + 1); m.indices.push_back(base + 2);
    };
    auto add_quad = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3) {
        add_tri(p0, p1, p2);
        add_tri(p0, p2, p3);
    };

    // Outward-facing faces (CCW from outside)
    add_tri(a1, c1, b1); // Top (+Y)
    add_tri(a0, b0, c0); // Bottom (-Y)
    add_quad(a0, a1, b1, b0); // Back face (-Z)
    add_quad(b0, b1, c1, c0); // Right angled face
    add_quad(c0, c1, a1, a0); // Left angled face
    return m;
}

TriangleMesh Scene::make_uv_sphere_mesh(const Vec3& center, float radius, int mat_id, int segs, int rings) {
    TriangleMesh m;
    m.mat_id = mat_id;
    for (int y = 0; y <= rings; ++y) {
        float v = static_cast<float>(y) / static_cast<float>(rings);
        float theta = v * PI;
        for (int x = 0; x <= segs; ++x) {
            float u = static_cast<float>(x) / static_cast<float>(segs);
            float phi = u * TWO_PI;
            Vec3 n(std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi));
            m.positions.push_back(center + n * radius);
            m.normals.push_back(n);
            m.uvs.push_back({u, 1.0f - v});
        }
    }
    int stride = segs + 1;
    for (int y = 0; y < rings; ++y) {
        for (int x = 0; x < segs; ++x) {
            uint32_t i0 = y * stride + x;
            uint32_t i1 = i0 + 1;
            uint32_t i2 = i0 + stride;
            uint32_t i3 = i2 + 1;
            m.indices.push_back(i0); m.indices.push_back(i2); m.indices.push_back(i1);
            m.indices.push_back(i1); m.indices.push_back(i2); m.indices.push_back(i3);
        }
    }
    return m;
}

int Scene::add_area_light_quad(const Vec3& corner, const Vec3& u_edge, const Vec3& v_edge,
                               const Vec3& emission, bool two_sided) {
    Material em;
    em.type = MaterialType::Emissive;
    em.emission = emission;
    int mat_id = add_material(em);

    TriangleMesh q = make_quad(corner, u_edge, v_edge, mat_id);
    int al_id = static_cast<int>(area_lights.size());
    q.area_light_id = al_id;
    int mesh_id = add_mesh(std::move(q));

    AreaLight al;
    al.init_mesh(mesh_id, meshes[mesh_id], emission, two_sided);
    area_lights.push_back(std::move(al));
    return al_id;
}

int Scene::add_area_light_sphere(const Vec3& center, float radius, const Vec3& emission) {
    Material em;
    em.type = MaterialType::Emissive;
    em.emission = emission;
    int mat_id = add_material(em);

    int al_id = static_cast<int>(area_lights.size());
    Sphere sp;
    sp.center = center;
    sp.radius = radius;
    sp.mat_id = mat_id;
    sp.area_light_id = al_id;
    add_sphere(sp);

    AreaLight al;
    al.init_sphere(center, radius, emission);
    area_lights.push_back(std::move(al));
    return al_id;
}

BVHBuildMetrics Scene::build_bvh(BVHSplitMethod method) {
    // 1) Build BLAS for every ObjectTemplate
    double total_build_ms = 0.0;
    uint32_t total_nodes = 0, total_leaves = 0, max_depth = 0;

    for (auto& obj : objects) {
        std::vector<PrimitiveRef> obj_prims;
        for (int mi = 0; mi < static_cast<int>(obj.meshes.size()); ++mi) {
            uint32_t nt = obj.meshes[mi].tri_count();
            for (uint32_t ti = 0; ti < nt; ++ti) {
                obj_prims.push_back({PrimType::Triangle, mi, ti});
            }
        }
        for (int si = 0; si < static_cast<int>(obj.spheres.size()); ++si) {
            obj_prims.push_back({PrimType::Sphere, si, 0});
        }
        GeometryStore store;
        store.meshes = &obj.meshes;
        store.spheres = &obj.spheres;
        obj.bvh = std::make_shared<BVH>();
        BVHBuildMetrics bm = obj.bvh->build(store, std::move(obj_prims), method, 4);
        obj.local_bounds = obj.bvh->world_bounds();
        total_build_ms += bm.build_ms;
        total_nodes += bm.num_nodes;
        total_leaves += bm.num_leaves;
        max_depth = std::max(max_depth, bm.max_depth);
    }

    // Update world bounds of all instances (expanding across motion-blur shutter interval!)
    for (auto& inst : instances) {
        if (inst.object_id < 0 || inst.object_id >= static_cast<int>(objects.size())) continue;
        const AABB& lb = objects[inst.object_id].local_bounds;
        if (!inst.is_animated) {
            inst.world_bounds = AABB::transform(lb, inst.xform_t0);
        } else {
            AABB wb;
            constexpr int STEPS = 8;
            for (int i = 0; i <= STEPS; ++i) {
                float t = static_cast<float>(i) / static_cast<float>(STEPS);
                wb.expand(AABB::transform(lb, inst.transform_at(t)));
            }
            inst.world_bounds = wb;
        }
    }

    // 2) Build top-level BVH (TLAS) over direct meshes + spheres + instances
    std::vector<PrimitiveRef> top_prims;
    for (int mi = 0; mi < static_cast<int>(meshes.size()); ++mi) {
        uint32_t nt = meshes[mi].tri_count();
        for (uint32_t ti = 0; ti < nt; ++ti) {
            top_prims.push_back({PrimType::Triangle, mi, ti});
        }
    }
    for (int si = 0; si < static_cast<int>(spheres.size()); ++si) {
        top_prims.push_back({PrimType::Sphere, si, 0});
    }
    for (int ii = 0; ii < static_cast<int>(instances.size()); ++ii) {
        top_prims.push_back({PrimType::Instance, ii, 0});
    }

    GeometryStore top_store;
    top_store.meshes = &meshes;
    top_store.spheres = &spheres;
    top_store.instances = &instances;
    top_store.objects = &objects;

    BVHBuildMetrics top_m = bvh.build(top_store, std::move(top_prims), method, 4);
    top_m.build_ms += total_build_ms;
    top_m.num_nodes += total_nodes;
    top_m.num_leaves += total_leaves;
    top_m.max_depth = std::max(top_m.max_depth, max_depth);
    return top_m;
}

bool Scene::eval_alpha_pass(int alpha_tex_id, const Vec2& uv) const {
    if (alpha_tex_id < 0 || alpha_tex_id >= static_cast<int>(textures.size())) return true;
    return textures[alpha_tex_id].eval_float(uv) >= 0.5f;
}

bool Scene::intersect(const Ray& ray, SurfaceInteraction& si,
                      bool enable_alpha_test, BVHStats* stats) const {
    if (enable_alpha_test) {
        AlphaTestFn fn = [this](int tex_id, const Vec2& uv) {
            return eval_alpha_pass(tex_id, uv);
        };
        return bvh.intersect(ray, si, &fn, stats);
    }
    return bvh.intersect(ray, si, nullptr, stats);
}

bool Scene::occluded(const Ray& ray, bool enable_alpha_test, BVHStats* stats) const {
    if (enable_alpha_test) {
        AlphaTestFn fn = [this](int tex_id, const Vec2& uv) {
            return eval_alpha_pass(tex_id, uv);
        };
        return bvh.occluded(ray, &fn, stats);
    }
    return bvh.occluded(ray, nullptr, stats);
}

Vec3 Scene::visibility_transmittance(const Ray& shadow_ray, bool enable_alpha_test,
                                     bool enable_volumes, RNG& rng, BVHStats* stats) const {
    Vec3 Tr(1.0f);

    if (!has_shadow_transparent) {
        if (occluded(shadow_ray, enable_alpha_test, stats)) {
            return Vec3(0.0f);
        }
    } else {
        // Architectural shadow-ray Fresnel transmission across thin glass panes & pool water
        Ray cur = shadow_ray;
        constexpr int MAX_HOPS = 8;
        bool blocked = false;
        for (int hop = 0; hop < MAX_HOPS; ++hop) {
            SurfaceInteraction si;
            if (!intersect(cur, si, enable_alpha_test, stats)) {
                break; // Clear line of sight to light!
            }
            int mid = std::clamp(si.mat_id, 0, static_cast<int>(materials.size()) - 1);
            const Material& mat = materials[mid];
            if (!mat.shadow_transparent) {
                blocked = true;
                break;
            }
            float cos_i = std::abs(dot(si.ng, cur.d));
            float F = fresnel_dielectric(cos_i, 1.0f, mat.ior);
            Tr *= mat.base_color * (1.0f - F);
            if (Tr.max_component() < 1e-4f) {
                blocked = true;
                break;
            }
            float step = si.t + 2e-4f;
            if (std::isfinite(cur.t_max)) {
                cur.t_max -= step;
                if (cur.t_max <= 1e-4f) break;
            }
            cur.o = si.p + cur.d * 2e-4f;
            cur.t_min = 1e-4f;
            if (hop == MAX_HOPS - 1) blocked = true;
        }
        if (blocked) return Vec3(0.0f);
    }

    if (enable_volumes) {
        for (const auto& med : media) {
            Tr *= med.transmittance(shadow_ray, shadow_ray.t_max, rng);
            if (Tr.max_component() < 1e-6f) return Vec3(0.0f);
        }
    }
    return Tr;
}

uint64_t Scene::total_triangle_count() const {
    uint64_t n = 0;
    for (const auto& m : meshes) n += m.tri_count();
    for (const auto& o : objects)
        for (const auto& m : o.meshes) n += m.tri_count();
    return n;
}

uint64_t Scene::total_instanced_triangle_count() const {
    uint64_t n = 0;
    for (const auto& m : meshes) n += m.tri_count();
    for (const auto& inst : instances) {
        if (inst.object_id >= 0 && inst.object_id < static_cast<int>(objects.size())) {
            for (const auto& m : objects[inst.object_id].meshes) n += m.tri_count();
        }
    }
    return n;
}

} // namespace pt
