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

    if (shape_type == ShapeType::Sphere) {
        Vec3 to_center = sphere_center - ref_p;
        float dc2 = to_center.length_sq();
        float r2 = sphere_radius * sphere_radius;

        // Exact solid-angle cone sampling when shading point is strictly outside the sphere!
        // Guarantees 100% visible front-cap hits and constant solid-angle PDF (zero grazing spikes).
        if (dc2 > r2 * 1.002f) {
            float dc = std::sqrt(dc2);
            Vec3 wc = to_center / dc;
            float sin2_theta_max = std::min(1.0f, r2 / dc2);
            float cos_theta_max = safe_sqrt(1.0f - sin2_theta_max);
            // Numerically stable 1 - cos_theta_max even for tiny distant spheres
            float one_minus_cos = (sin2_theta_max < 1e-3f)
                ? (sin2_theta_max / (1.0f + cos_theta_max))
                : (1.0f - cos_theta_max);
            if (one_minus_cos <= 1e-12f) return s;

            Vec2 u = rng.next_2d();
            float cos_theta = 1.0f - u.x * one_minus_cos;
            float sin2_theta = std::max(0.0f, 1.0f - cos_theta * cos_theta);
            float sin_theta = std::sqrt(sin2_theta);
            float phi = TWO_PI * u.y;

            ONB onb(wc);
            Vec3 wi = normalize(onb.to_world(Vec3(sin_theta * std::cos(phi),
                                                  sin_theta * std::sin(phi),
                                                  cos_theta)));

            // Exact distance along wi to front surface of sphere
            float disc = std::max(0.0f, r2 - dc2 * sin2_theta);
            float dist = std::max(1e-4f, dc * cos_theta - std::sqrt(disc));

            s.wi = wi;
            s.dist = dist;
            s.Li = radiance;
            s.pdf = 1.0f / (TWO_PI * one_minus_cos);
            s.is_delta = false;
            return s;
        }
    }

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
        // Fallback when shading point is inside/on sphere surface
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

    if (shape_type == ShapeType::Sphere) {
        Vec3 to_center = sphere_center - ref_p;
        float dc2 = to_center.length_sq();
        float r2 = sphere_radius * sphere_radius;
        if (dc2 > r2 * 1.002f) {
            float sin2_theta_max = std::min(1.0f, r2 / dc2);
            float cos_theta_max = safe_sqrt(1.0f - sin2_theta_max);
            float one_minus_cos = (sin2_theta_max < 1e-3f)
                ? (sin2_theta_max / (1.0f + cos_theta_max))
                : (1.0f - cos_theta_max);
            if (one_minus_cos <= 1e-12f) return 0.0f;
            return 1.0f / (TWO_PI * one_minus_cos);
        }
    }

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
