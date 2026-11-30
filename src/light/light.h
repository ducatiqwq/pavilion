#pragma once

#include "accel/primitive.h"
#include "core/math.h"
#include "core/rng.h"
#include <vector>

namespace pt {

struct LightSample {
    Vec3 wi;          // Direction from shading point toward light (unit vector)
    Vec3 Li;          // Emitted radiance (or intensity/dist^2 for point light)
    float pdf = 0.0f; // Solid-angle PDF (1.0 for delta lights)
    float dist = INF; // Distance to light sample point
    bool is_delta = false;

    bool valid() const { return pdf > 0.0f && !Li.is_zero() && Li.is_finite(); }
};

// Basic Task B06: Point Light
struct PointLight {
    Vec3 position;
    Vec3 intensity; // Radiant intensity (W/sr)

    LightSample sample(const Vec3& ref_p) const;
};

// Basic Task B06: Area Light (supports both Triangle Mesh emitters and Sphere emitters)
class AreaLight {
public:
    enum class ShapeType { TriangleMesh, Sphere };

    ShapeType shape_type = ShapeType::TriangleMesh;
    Vec3 radiance = Vec3(1.0f);
    bool two_sided = true;

    // For TriangleMesh emitter
    int mesh_id = -1;
    std::vector<float> tri_area_cdf; // cumulative normalized area distribution
    float total_area = 0.0f;

    // For Sphere emitter
    Vec3 sphere_center;
    float sphere_radius = 0.1f;

    void init_mesh(int mesh_idx, const TriangleMesh& mesh, const Vec3& L, bool two_sided_ = true);
    void init_sphere(const Vec3& center, float radius, const Vec3& L);

    Vec3 eval_emission(const Vec3& n_light, const Vec3& w_out) const {
        if (two_sided || dot(n_light, w_out) > 0.0f) return radiance;
        return Vec3(0.0f);
    }

    LightSample sample(const Vec3& ref_p, const std::vector<TriangleMesh>& meshes, RNG& rng) const;

    // Solid-angle PDF of sampling direction wi from ref_p hitting point p_light with normal n_light
    float pdf_li(const Vec3& ref_p, const Vec3& p_light, const Vec3& n_light) const;
};

} // namespace pt
