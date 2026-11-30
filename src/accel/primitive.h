#pragma once

#include "core/aabb.h"
#include "core/math.h"
#include "core/ray.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace pt {

class BVH;

struct TriangleMesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec2> uvs;
    std::vector<uint32_t> indices; // 3 indices per triangle

    int mat_id = 0;
    int area_light_id = -1;
    int alpha_tex_id = -1;
    int medium_interior = -1;
    int medium_exterior = -1;

    uint32_t tri_count() const { return static_cast<uint32_t>(indices.size() / 3); }

    AABB tri_bounds(uint32_t tri_idx) const {
        uint32_t i0 = indices[3 * tri_idx + 0];
        uint32_t i1 = indices[3 * tri_idx + 1];
        uint32_t i2 = indices[3 * tri_idx + 2];
        AABB b(positions[i0]);
        b.expand(positions[i1]);
        b.expand(positions[i2]);
        return b;
    }

    bool intersect_triangle(uint32_t tri_idx, const Ray& ray, float t_max,
                            float& out_t, float& out_b1, float& out_b2, Vec2& out_uv) const {
        uint32_t i0 = indices[3 * tri_idx + 0];
        uint32_t i1 = indices[3 * tri_idx + 1];
        uint32_t i2 = indices[3 * tri_idx + 2];
        const Vec3& p0 = positions[i0];
        const Vec3& p1 = positions[i1];
        const Vec3& p2 = positions[i2];

        Vec3 e1 = p1 - p0;
        Vec3 e2 = p2 - p0;
        Vec3 pvec = cross(ray.d, e2);
        float det = dot(e1, pvec);
        if (std::abs(det) < 1e-10f) return false;
        float inv_det = 1.0f / det;

        Vec3 tvec = ray.o - p0;
        float b1 = dot(tvec, pvec) * inv_det;
        if (b1 < 0.0f || b1 > 1.0f) return false;

        Vec3 qvec = cross(tvec, e1);
        float b2 = dot(ray.d, qvec) * inv_det;
        if (b2 < 0.0f || b1 + b2 > 1.0f) return false;

        float t = dot(e2, qvec) * inv_det;
        if (t < ray.t_min || t > t_max) return false;

        out_t = t;
        out_b1 = b1;
        out_b2 = b2;
        if (!uvs.empty()) {
            float b0 = 1.0f - b1 - b2;
            out_uv = uvs[i0] * b0 + uvs[i1] * b1 + uvs[i2] * b2;
        } else {
            out_uv = {b1, b2};
        }
        return true;
    }

    void fill_interaction(uint32_t tri_idx, const Ray& ray, float t, float b1, float b2,
                          SurfaceInteraction& si) const {
        uint32_t i0 = indices[3 * tri_idx + 0];
        uint32_t i1 = indices[3 * tri_idx + 1];
        uint32_t i2 = indices[3 * tri_idx + 2];
        const Vec3& p0 = positions[i0];
        const Vec3& p1 = positions[i1];
        const Vec3& p2 = positions[i2];
        float b0 = 1.0f - b1 - b2;

        si.t = t;
        si.p = p0 * b0 + p1 * b1 + p2 * b2;
        si.wo = normalize(-ray.d);

        Vec3 e1 = p1 - p0;
        Vec3 e2 = p2 - p0;
        Vec3 ng = normalize(cross(e1, e2));
        if (ng.length_sq() < 1e-12f) ng = Vec3(0, 1, 0);

        Vec3 ns = ng;
        if (!normals.empty()) {
            Vec3 interp_n = normals[i0] * b0 + normals[i1] * b1 + normals[i2] * b2;
            if (interp_n.length_sq() > 1e-12f) ns = normalize(interp_n);
        }

        Vec2 uv0(0, 0), uv1(1, 0), uv2(0, 1);
        if (!uvs.empty()) {
            uv0 = uvs[i0]; uv1 = uvs[i1]; uv2 = uvs[i2];
        }
        si.uv = uv0 * b0 + uv1 * b1 + uv2 * b2;

        // Compute tangent partials dpdu, dpdv from UV triangle
        Vec2 duv1 = uv1 - uv0;
        Vec2 duv2 = uv2 - uv0;
        float det = duv1.x * duv2.y - duv1.y * duv2.x;
        if (std::abs(det) > 1e-8f) {
            float inv_det = 1.0f / det;
            si.dpdu = (e1 * duv2.y - e2 * duv1.y) * inv_det;
            si.dpdv = (e2 * duv1.x - e1 * duv2.x) * inv_det;
        } else {
            ONB onb(ng);
            si.dpdu = onb.t;
            si.dpdv = onb.b;
        }

        // Front-face convention relative to geometric normal (and flip shading normal consistently)
        si.front_face = dot(ray.d, ng) < 0.0f;
        si.ng = si.front_face ? ng : -ng;
        si.ns = dot(ns, si.ng) >= 0.0f ? ns : -ns;

        si.mat_id = mat_id;
        si.area_light_id = area_light_id;
        si.alpha_tex_id = alpha_tex_id;
        si.medium_interior = medium_interior;
        si.medium_exterior = medium_exterior;
    }
};

struct Sphere {
    Vec3 center;
    float radius = 1.0f;
    int mat_id = 0;
    int area_light_id = -1;
    int alpha_tex_id = -1;
    int medium_interior = -1;
    int medium_exterior = -1;

    AABB bounds() const {
        Vec3 r(radius);
        return AABB(center - r, center + r);
    }

    bool intersect(const Ray& ray, float t_max, SurfaceInteraction& si) const {
        Vec3 oc = ray.o - center;
        float a = dot(ray.d, ray.d);
        float half_b = dot(oc, ray.d);
        float c = dot(oc, oc) - radius * radius;
        float disc = half_b * half_b - a * c;
        if (disc < 0.0f) return false;
        float sq = std::sqrt(disc);
        float root = (-half_b - sq) / a;
        if (root < ray.t_min || root > t_max) {
            root = (-half_b + sq) / a;
            if (root < ray.t_min || root > t_max) return false;
        }

        si.t = root;
        si.p = ray.at(root);
        si.wo = normalize(-ray.d);
        Vec3 outward = (si.p - center) / radius;
        // Re-project onto exact sphere surface to reduce floating-point drift
        si.p = center + outward * radius;

        si.front_face = dot(ray.d, outward) < 0.0f;
        si.ng = si.front_face ? outward : -outward;
        si.ns = si.ng;

        // Spherical UV parameterization (y-up)
        float theta = std::acos(clampf(outward.y, -1.0f, 1.0f));
        float phi = std::atan2(outward.z, outward.x);
        if (phi < 0.0f) phi += TWO_PI;
        si.uv = {phi * INV_2PI, theta * INV_PI};

        // Analytic partials dp/du, dp/dv
        float sin_t = std::max(1e-6f, std::sin(theta));
        si.dpdu = Vec3(-TWO_PI * radius * sin_t * std::sin(phi), 0.0f, TWO_PI * radius * sin_t * std::cos(phi));
        si.dpdv = Vec3(PI * radius * std::cos(theta) * std::cos(phi),
                       -PI * radius * sin_t,
                       PI * radius * std::cos(theta) * std::sin(phi));

        si.mat_id = mat_id;
        si.area_light_id = area_light_id;
        si.alpha_tex_id = alpha_tex_id;
        si.medium_interior = medium_interior;
        si.medium_exterior = medium_exterior;
        return true;
    }
};

struct ObjectTemplate {
    std::vector<TriangleMesh> meshes;
    std::vector<Sphere> spheres;
    std::shared_ptr<BVH> bvh;
    AABB local_bounds;
};

struct Instance {
    int object_id = -1;
    Transform xform_t0;
    Transform xform_t1;
    bool is_animated = false;
    int override_mat_id = -1;
    AABB world_bounds;

    Transform transform_at(float time) const {
        if (!is_animated) return xform_t0;
        return Transform::lerp(xform_t0, xform_t1, clampf(time, 0.0f, 1.0f));
    }
};

enum class PrimType : uint8_t {
    Triangle = 0,
    Sphere = 1,
    Instance = 2
};

struct PrimitiveRef {
    PrimType type = PrimType::Triangle;
    int32_t obj_idx = 0;   // mesh_id, sphere_idx, or instance_idx
    uint32_t tri_idx = 0;  // triangle index inside mesh
};

} // namespace pt
