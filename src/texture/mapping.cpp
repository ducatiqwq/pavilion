#include "texture/mapping.h"

#include <cmath>

namespace pt {

// Ensure perturbed shading normal remains valid relative to geometric normal & view ray
// to prevent grazing-angle black shadow-terminator artifacts.
static Vec3 sanitize_shading_normal(const Vec3& ns_new, const Vec3& ng, const Vec3& wo) {
    Vec3 n = normalize(ns_new);
    if (!n.is_finite() || n.length_sq() < 1e-6f) return ng;
    // Keep in same hemisphere as geometric normal
    if (dot(n, ng) < 0.05f) {
        n = normalize(vlerp(ng, n, 0.5f));
        if (dot(n, ng) < 0.05f) n = ng;
    }
    // If grazing view ray drops below the perturbed shading horizon, gently blend toward ng
    if (dot(n, wo) < 0.02f && dot(ng, wo) > 0.0f) {
        float w = clampf((0.02f - dot(n, wo)) / std::max(1e-4f, dot(ng, wo) - dot(n, wo)), 0.0f, 1.0f);
        n = normalize(vlerp(n, ng, w));
    }
    return n;
}

void apply_normal_map(SurfaceInteraction& si, const Texture& normal_tex, float strength) {
    if (strength <= 0.0f) return;

    // Sample tangent-space normal map linearly (Bilinear, no gamma!)
    Vec3 map_01 = normal_tex.eval_rgb(si.uv, 0, 0, 0, 0, TextureFilterMode::Bilinear);
    Vec3 nt(
        (map_01.x * 2.0f - 1.0f) * strength,
        (map_01.y * 2.0f - 1.0f) * strength,
        std::max(0.01f, map_01.z * 2.0f - 1.0f)
    );
    nt = normalize(nt);

    // Build orthonormal TBN basis from shading normal and UV partials
    Vec3 N = normalize(si.ns);
    Vec3 T = si.dpdu - N * dot(si.dpdu, N);
    Vec3 B;
    if (T.length_sq() > 1e-10f) {
        T = normalize(T);
        B = cross(N, T);
        if (dot(B, si.dpdv) < 0.0f) B = -B;
    } else {
        ONB onb(N);
        T = onb.t;
        B = onb.b;
    }

    Vec3 ns_world = normalize(T * nt.x + B * nt.y + N * nt.z);
    si.ns = sanitize_shading_normal(ns_world, si.ng, si.wo);
}

void apply_bump_map(SurfaceInteraction& si, const Texture& height_tex, float bump_scale) {
    if (std::abs(bump_scale) < 1e-7f) return;

    // Central finite differences in texture space
    Vec2 step = height_tex.finite_diff_step();
    float du = std::max(1e-5f, step.x);
    float dv = std::max(1e-5f, step.y);

    float hu_p = height_tex.eval_float(Vec2(si.uv.x + du, si.uv.y));
    float hu_m = height_tex.eval_float(Vec2(si.uv.x - du, si.uv.y));
    float hv_p = height_tex.eval_float(Vec2(si.uv.x, si.uv.y + dv));
    float hv_m = height_tex.eval_float(Vec2(si.uv.x, si.uv.y - dv));

    // Scale gradient cleanly relative to texel spacing so bump_scale is resolution-independent
    float dhdu = (hu_p - hu_m) / (2.0f * du);
    float dhdv = (hv_p - hv_m) / (2.0f * dv);

    // Orthonormalize surface tangent basis so bump amplitude is scale-invariant across meshes
    Vec3 N = normalize(si.ns);
    Vec3 tu = si.dpdu - N * dot(si.dpdu, N);
    Vec3 tv = si.dpdv - N * dot(si.dpdv, N);
    float lu = tu.length();
    float lv = tv.length();
    if (lu < 1e-6f || lv < 1e-6f) {
        ONB onb(N);
        tu = onb.t;
        tv = onb.b;
        lu = lv = 1.0f;
    } else {
        tu /= lu;
        tv /= lv;
        // Re-orthogonalize tv against tu while preserving handedness
        Vec3 b_ortho = cross(N, tu);
        tv = (dot(b_ortho, tv) >= 0.0f) ? b_ortho : -b_ortho;
    }

    // Displaced surface p'(u,v) = p(u,v) + bump_scale * h(u,v) * N
    // => dp'/du = tu + (bump_scale / lu_eff) * dhdu * N
    // Normalize by world-space UV density clamped for stability across diverse meshes
    float world_scale_u = clampf(lu, 0.25f, 4.0f);
    float world_scale_v = clampf(lv, 0.25f, 4.0f);
    Vec3 dpd_u = tu + N * (bump_scale * dhdu / world_scale_u);
    Vec3 dpd_v = tv + N * (bump_scale * dhdv / world_scale_v);

    Vec3 ns_world = cross(dpd_u, dpd_v);
    if (dot(ns_world, N) < 0.0f) ns_world = -ns_world;
    si.ns = sanitize_shading_normal(ns_world, si.ng, si.wo);
}

} // namespace pt
