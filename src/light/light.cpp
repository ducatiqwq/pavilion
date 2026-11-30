#include "light/light.h"

#include <algorithm>
#include <cmath>

namespace pt {

LightSample PointLight::sample(const Vec3& ref_p) const {
    LightSample s;
    Vec3 diff = position - ref_p;
    float dist2 = diff.length_sq();
    if (dist2 < 1e-10f) return s;
    float dist = std::sqrt(dist2);
    s.wi = diff / dist;
    s.dist = dist;
    s.Li = intensity / dist2;
    s.pdf = 1.0f;
    s.is_delta = true;
    return s;
}

void AreaLight::init_mesh(int mesh_idx, const TriangleMesh& mesh, const Vec3& L, bool two_sided_) {
    shape_type = ShapeType::TriangleMesh;
    mesh_id = mesh_idx;
    radiance = L;
    two_sided = two_sided_;

    uint32_t nt = mesh.tri_count();
    tri_area_cdf.resize(nt);
    double acc = 0.0;
    for (uint32_t i = 0; i < nt; ++i) {
        const Vec3& p0 = mesh.positions[mesh.indices[3 * i + 0]];
        const Vec3& p1 = mesh.positions[mesh.indices[3 * i + 1]];
        const Vec3& p2 = mesh.positions[mesh.indices[3 * i + 2]];
        double area = 0.5 * static_cast<double>(cross(p1 - p0, p2 - p0).length());
        acc += area;
        tri_area_cdf[i] = static_cast<float>(acc);
    }
    total_area = static_cast<float>(acc);
    if (total_area > 0.0f) {
        for (float& v : tri_area_cdf) v /= total_area;
        if (!tri_area_cdf.empty()) tri_area_cdf.back() = 1.0f;
    }
}

void AreaLight::init_sphere(const Vec3& center, float radius, const Vec3& L) {
    shape_type = ShapeType::Sphere;
    sphere_center = center;
    sphere_radius = radius;
    radiance = L;
    two_sided = true;
    total_area = 4.0f * PI * radius * radius;
}

LightSample AreaLight::sample(const Vec3& ref_p, const std::vector<TriangleMesh>& meshes, RNG& rng) const {
    LightSample s;
    if (total_area <= 1e-10f) return s;

    Vec3 p_light, n_light;
    if (shape_type == ShapeType::TriangleMesh) {
        const TriangleMesh& mesh = meshes[mesh_id];
        if (tri_area_cdf.empty()) return s;
        float u_tri = rng.next_float();
        auto it = std::lower_bound(tri_area_cdf.begin(), tri_area_cdf.end(), u_tri);
        uint32_t ti = static_cast<uint32_t>(std::min<ptrdiff_t>(
            it - tri_area_cdf.begin(), static_cast<ptrdiff_t>(tri_area_cdf.size()) - 1));

        const Vec3& p0 = mesh.positions[mesh.indices[3 * ti + 0]];
        const Vec3& p1 = mesh.positions[mesh.indices[3 * ti + 1]];
        const Vec3& p2 = mesh.positions[mesh.indices[3 * ti + 2]];

        // Uniform triangle sampling
        Vec2 u = rng.next_2d();
        float su0 = safe_sqrt(u.x);
        float b0 = 1.0f - su0;
        float b1 = u.y * su0;
        float b2 = 1.0f - b0 - b1;
        p_light = p0 * b0 + p1 * b1 + p2 * b2;
        n_light = normalize(cross(p1 - p0, p2 - p0));
    } else {
        // Uniform sphere surface sampling (exact area PDF = 1 / (4*pi*r^2))
        Vec3 dir = uniform_sample_sphere(rng.next_2d());
        p_light = sphere_center + dir * sphere_radius;
        n_light = dir;
    }

    Vec3 diff = p_light - ref_p;
    float dist2 = diff.length_sq();
    if (dist2 < 1e-10f) return s;
    float dist = std::sqrt(dist2);
    Vec3 wi = diff / dist;

    float cos_l = dot(n_light, -wi);
    if (!two_sided && cos_l <= 0.0f) return s;
    float abs_cos_l = std::abs(cos_l);
    if (abs_cos_l < 1e-6f) return s;

    s.wi = wi;
    s.dist = dist;
    s.Li = radiance;
    // Area measure dA -> Solid-angle measure dOmega: p_omega = dist^2 / (A * |cos(theta_L)|)
    s.pdf = dist2 / (total_area * abs_cos_l);
    s.is_delta = false;
    return s;
}

float AreaLight::pdf_li(const Vec3& ref_p, const Vec3& p_light, const Vec3& n_light) const {
    if (total_area <= 1e-10f) return 0.0f;
    Vec3 diff = p_light - ref_p;
    float dist2 = diff.length_sq();
    if (dist2 < 1e-10f) return 0.0f;
    Vec3 wi = diff / std::sqrt(dist2);
    float cos_l = dot(n_light, -wi);
    if (!two_sided && cos_l <= 0.0f) return 0.0f;
    float abs_cos_l = std::abs(cos_l);
    if (abs_cos_l < 1e-6f) return 0.0f;
    return dist2 / (total_area * abs_cos_l);
}

} // namespace pt
