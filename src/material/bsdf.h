#pragma once

#include "core/math.h"
#include "core/ray.h"
#include "core/rng.h"
#include "core/spectrum.h"
#include "texture/texture.h"
#include <cstdint>
#include <vector>

namespace pt {

enum BxDFType : uint32_t {
    BXDF_NONE         = 0,
    BXDF_REFLECTION   = 1 << 0,
    BXDF_TRANSMISSION = 1 << 1,
    BXDF_DIFFUSE      = 1 << 2,
    BXDF_GLOSSY       = 1 << 3,
    BXDF_SPECULAR     = 1 << 4
};

struct BSDFSample {
    Vec3 wi;              // Sampled incoming direction (world space)
    Vec3 f;               // BSDF value (or for delta events: reflectance/transmittance weight * pdf)
    float pdf = 0.0f;     // Solid-angle PDF (or discrete selection prob if is_delta)
    bool is_delta = false;
    bool is_transmission = false;
    float eta = 1.0f;     // Relative IOR eta_i / eta_t for dielectric transmission (etaScale RR tracking)
    uint32_t flags = BXDF_NONE;

    bool valid() const { return pdf > 0.0f && f.is_finite() && !f.is_zero(); }
};

enum class MaterialType {
    Diffuse = 0,             // Basic B01
    Mirror = 1,              // Basic B01
    Dielectric = 2,          // Basic B02 + Optional A5 (Chromatic Dispersion)
    Conductor = 3,           // Physically-based complex-IOR metal (GGX or smooth)
    DiffuseTransmission = 4, // Translucent thin foliage (PBRT tree leaves)
    Principled = 5,          // Optional B1 (Disney/Principled BSDF)
    Layered = 6,             // Optional B2 (Stochastic Multi-Layer Coating-over-Substrate BSDF)
    Emissive = 7,            // Pure diffuse emitter
    NullBoundary = 8         // Invisible medium interface boundary (Volumes B5-B7)
};

enum class LayeredSubstrateType {
    Diffuse = 0,
    Conductor = 1
};

struct Material {
    MaterialType type = MaterialType::Diffuse;

    // Shared parameters
    Vec3 base_color = Vec3(0.8f);
    Vec3 transmittance_color = Vec3(0.0f);
    Vec3 emission = Vec3(0.0f);
    float roughness = 0.3f;
    float metallic = 0.0f;
    float ior = 1.5f;
    float sheen = 0.0f;
    float clearcoat = 0.0f;
    float clearcoat_roughness = 0.08f;
    float transmission = 0.0f;

    // Conductor complex IOR (default: Aluminum)
    Vec3 eta_c = Vec3(1.657f, 0.880f, 0.521f);
    Vec3 k_c   = Vec3(9.224f, 6.270f, 4.837f);

    // Chromatic Dispersion (Task A5)
    DispersionParams dispersion;

    // Multi-Layer BSDF parameters (Task B2)
    float coat_ior = 1.5f;
    float coat_roughness = 0.04f;
    float coat_thickness = 1.0f;
    Vec3 coat_absorption = Vec3(0.0f); // sigma_a for Beer-Lambert tinting
    LayeredSubstrateType substrate_type = LayeredSubstrateType::Diffuse;
    float substrate_roughness = 0.25f;
    int layered_max_bounces = 8;

    // Texture slots (-1 = unused)
    int albedo_tex = -1;
    int transmittance_tex = -1;
    int normal_tex = -1;      // Task B3: Normal Mapping
    int bump_tex = -1;        // Task B4: Height / Bump Mapping
    float normal_strength = 1.0f;
    float bump_scale = 0.01f;

    // Architectural shadow-ray Fresnel transmission (e.g., thin window glass & pool water)
    bool shadow_transparent = false;
};

// --- Exact Fresnel Equations ---
inline float fresnel_dielectric(float cos_theta_i, float eta_i, float eta_t) {
    cos_theta_i = clampf(cos_theta_i, -1.0f, 1.0f);
    if (cos_theta_i < 0.0f) {
        std::swap(eta_i, eta_t);
        cos_theta_i = -cos_theta_i;
    }
    float sin_theta_i = safe_sqrt(1.0f - cos_theta_i * cos_theta_i);
    float sin_theta_t = (eta_i / eta_t) * sin_theta_i;
    if (sin_theta_t >= 1.0f) return 1.0f; // Total internal reflection
    float cos_theta_t = safe_sqrt(1.0f - sin_theta_t * sin_theta_t);

    float r_parl = ((eta_t * cos_theta_i) - (eta_i * cos_theta_t)) /
                   ((eta_t * cos_theta_i) + (eta_i * cos_theta_t));
    float r_perp = ((eta_i * cos_theta_i) - (eta_t * cos_theta_t)) /
                   ((eta_i * cos_theta_i) + (eta_t * cos_theta_t));
    return 0.5f * (r_parl * r_parl + r_perp * r_perp);
}

inline Vec3 fresnel_conductor(float cos_theta_i, const Vec3& eta, const Vec3& k) {
    cos_theta_i = clampf(cos_theta_i, 0.0f, 1.0f);
    float cos2 = cos_theta_i * cos_theta_i;
    float sin2 = 1.0f - cos2;
    Vec3 eta2 = eta * eta;
    Vec3 k2 = k * k;

    Vec3 t0 = eta2 - k2 - Vec3(sin2);
    Vec3 a2_plus_b2 = vsqrt(t0 * t0 + eta2 * k2 * 4.0f);
    Vec3 t1 = a2_plus_b2 + Vec3(cos2);
    Vec3 a = vsqrt((a2_plus_b2 + t0) * 0.5f);
    Vec3 t2 = a * (2.0f * cos_theta_i);
    Vec3 rs = (t1 - t2) / vmax(t1 + t2, Vec3(1e-8f));

    Vec3 t3 = a2_plus_b2 * cos2 + Vec3(sin2 * sin2);
    Vec3 t4 = t2 * sin2;
    Vec3 rp = rs * ((t3 - t4) / vmax(t3 + t4, Vec3(1e-8f)));
    return (rp + rs) * 0.5f;
}

inline Vec3 fresnel_schlick(float cos_theta, const Vec3& F0) {
    float m = clampf(1.0f - cos_theta, 0.0f, 1.0f);
    float m2 = m * m;
    float m5 = m2 * m2 * m;
    return F0 + (Vec3(1.0f) - F0) * m5;
}

inline float fresnel_schlick_scalar(float cos_theta, float F0) {
    float m = clampf(1.0f - cos_theta, 0.0f, 1.0f);
    float m2 = m * m;
    return F0 + (1.0f - F0) * (m2 * m2 * m);
}

// --- Isotropic GGX (Trowbridge-Reitz) Microfacet Utilities ---
inline float ggx_alpha(float roughness) {
    float r = clampf(roughness, 0.005f, 1.0f);
    return std::max(0.001f, r * r);
}

inline float ggx_D(const Vec3& wh, float alpha) {
    if (wh.z <= 0.0f) return 0.0f;
    float a2 = alpha * alpha;
    float denom = wh.z * wh.z * (a2 - 1.0f) + 1.0f;
    return a2 / std::max(1e-12f, PI * denom * denom);
}

inline float ggx_lambda(const Vec3& w, float alpha) {
    float abs_tan = std::abs(tan_theta(w));
    if (!std::isfinite(abs_tan)) return 0.0f;
    float a2_tan2 = sqr(alpha * abs_tan);
    return 0.5f * (-1.0f + std::sqrt(1.0f + a2_tan2));
}

inline float ggx_G1(const Vec3& w, float alpha) {
    return 1.0f / (1.0f + ggx_lambda(w, alpha));
}

inline float ggx_G2(const Vec3& wo, const Vec3& wi, float alpha) {
    return 1.0f / (1.0f + ggx_lambda(wo, alpha) + ggx_lambda(wi, alpha));
}

// Heitz (2018) GGX Visible Normal Distribution Function (VNDF) Sampling
inline Vec3 ggx_sample_vndf(const Vec3& wo_local, float alpha, const Vec2& u) {
    // Stretch view direction into hemisphere configuration
    Vec3 v = normalize(Vec3(alpha * wo_local.x, alpha * wo_local.y, wo_local.z));
    if (v.z < 0.0f) v = -v;

    // Orthonormal basis around v
    float lensq = v.x * v.x + v.y * v.y;
    Vec3 t1 = lensq > 1e-8f ? Vec3(-v.y, v.x, 0.0f) / std::sqrt(lensq) : Vec3(1.0f, 0.0f, 0.0f);
    Vec3 t2 = cross(v, t1);

    // Sample point with polar coordinates on projected disk
    float r = safe_sqrt(u.x);
    float phi = TWO_PI * u.y;
    float p1 = r * std::cos(phi);
    float p2 = r * std::sin(phi);
    float s = 0.5f * (1.0f + v.z);
    p2 = (1.0f - s) * safe_sqrt(1.0f - p1 * p1) + s * p2;

    // Compute normal in stretched space and unstretch
    Vec3 nh = t1 * p1 + t2 * p2 + v * safe_sqrt(1.0f - p1 * p1 - p2 * p2);
    return normalize(Vec3(alpha * nh.x, alpha * nh.y, std::max(1e-6f, nh.z)));
}

inline float ggx_pdf_vndf(const Vec3& wo_local, const Vec3& wh, float alpha) {
    float abs_wo_z = std::abs(wo_local.z);
    if (abs_wo_z < 1e-7f || wh.z <= 0.0f) return 0.0f;
    return ggx_G1(wo_local, alpha) * std::max(0.0f, dot(wo_local, wh)) * ggx_D(wh, alpha) / abs_wo_z;
}

// --- Material Evaluation Context ---
struct BSDFEvalContext {
    const std::vector<Texture>* textures = nullptr;
    TextureFilterMode tex_filter = TextureFilterMode::EWA;
    bool enable_dispersion = true;
    float wavelength = 0.0f;    // nm (0 = RGB mode)
    float min_roughness = 0.0f; // Kaplanyan 2013 / PBRT-v4 path roughness regularization floor
};

// Unified BSDF dispatch functions (called by PathTracer)
Vec3 eval_material_albedo(const Material& mat, const SurfaceInteraction& si, const BSDFEvalContext& ctx);
bool is_material_delta(const Material& mat, float min_roughness = 0.0f);
Vec3 bsdf_eval(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
               const BSDFEvalContext& ctx, RNG& rng);
float bsdf_pdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
               const BSDFEvalContext& ctx);
BSDFSample bsdf_sample(const Material& mat, const SurfaceInteraction& si,
                       const BSDFEvalContext& ctx, RNG& rng);

} // namespace pt
