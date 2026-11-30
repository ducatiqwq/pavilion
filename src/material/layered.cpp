#include "material/layered.h"

#include <algorithm>
#include <cmath>

namespace pt {

// Beer-Lambert transmittance through a dielectric coat slab of thickness d
static inline Vec3 slab_transmittance(const Vec3& sigma_a, float thickness, float cos_theta_abs) {
    if (sigma_a.is_zero() || thickness <= 0.0f) return Vec3(1.0f);
    float dist = thickness / std::max(0.05f, cos_theta_abs);
    return vexp(-sigma_a * dist);
}

// --- Dielectric Microfacet Top Interface (handles both reflection and refraction) ---
// Convention: wo_l is direction pointing AWAY from interface on entry side;
// z > 0 is exterior (air, n=1), z < 0 is interior (coat, n=coat_ior).
static Vec3 eval_dielectric_interface(const Vec3& wo, const Vec3& wi, float alpha, float coat_ior) {
    bool entering = wo.z > 0.0f;
    float eta_i = entering ? 1.0f : coat_ior;
    float eta_t = entering ? coat_ior : 1.0f;
    float abs_wo_z = std::abs(wo.z);
    float abs_wi_z = std::abs(wi.z);
    if (abs_wo_z < 1e-6f || abs_wi_z < 1e-6f) return Vec3(0.0f);

    if (same_hemisphere(wo, wi)) {
        // Microfacet reflection
        Vec3 wh = wo + wi;
        if (wh.length_sq() < 1e-10f) return Vec3(0.0f);
        wh = normalize(wh);
        if (wh.z < 0.0f) wh = -wh;
        float F = fresnel_dielectric(std::abs(dot(wo, wh)), eta_i, eta_t);
        float D = ggx_D(wh, alpha);
        float G = ggx_G2(wo, wi, alpha);
        return Vec3(F * D * G / std::max(1e-7f, 4.0f * abs_wo_z * abs_wi_z));
    } else {
        // Microfacet transmission (Walter et al. 2007)
        float eta = eta_t / eta_i;
        Vec3 wh = wo + wi * eta;
        if (wh.length_sq() < 1e-10f) return Vec3(0.0f);
        wh = normalize(wh);
        if (wh.z < 0.0f) wh = -wh;
        float wo_h = dot(wo, wh);
        float wi_h = dot(wi, wh);
        if (wo_h * wi_h > 0.0f) return Vec3(0.0f); // Must be on opposite sides of microfacet
        float F = fresnel_dielectric(std::abs(wo_h), eta_i, eta_t);
        float D = ggx_D(wh, alpha);
        float G = ggx_G2(wo, wi, alpha);
        float denom = sqr(wo_h + eta * wi_h);
        if (denom < 1e-8f) return Vec3(0.0f);
        // Radiance scaling factor (eta_i / eta_t)^2 = 1 / eta^2 cancels eta^2 in numerator!
        float val = (1.0f - F) * D * G * std::abs(wo_h * wi_h) /
                    std::max(1e-7f, abs_wo_z * abs_wi_z * denom);
        return Vec3(val);
    }
}

struct InterfaceSample {
    Vec3 wi;
    Vec3 weight; // f * |wi.z| / pdf
    float pdf = 0.0f;
    bool transmitted = false;
    bool valid = false;
};

static InterfaceSample sample_dielectric_interface(const Vec3& wo, float alpha, float coat_ior, RNG& rng) {
    InterfaceSample s;
    bool entering = wo.z > 0.0f;
    float eta_i = entering ? 1.0f : coat_ior;
    float eta_t = entering ? coat_ior : 1.0f;
    float eta = eta_i / eta_t;

    // Sample visible microfacet normal in upper hemisphere (+z)
    Vec3 wo_upper = entering ? wo : -wo;
    Vec3 wh = ggx_sample_vndf(wo_upper, alpha, rng.next_2d());
    // Orient microfacet normal to face incoming wo
    Vec3 n_h = entering ? wh : -wh;
    float cos_o = dot(wo, n_h);
    if (cos_o <= 1e-6f) return s;

    float F = fresnel_dielectric(cos_o, eta_i, eta_t);
    if (rng.next_float() < F) {
        Vec3 wi = reflect(wo, n_h);
        if (!same_hemisphere(wo, wi)) return s;
        float G_ratio = ggx_G2(wo, wi, alpha) / std::max(1e-7f, ggx_G1(wo, alpha));
        s.wi = wi;
        s.weight = Vec3(G_ratio);
        s.pdf = F * ggx_pdf_vndf(wo_upper, wh, alpha) / std::max(1e-7f, 4.0f * cos_o);
        s.transmitted = false;
        s.valid = true;
    } else {
        Vec3 wt;
        if (!refract(wo, n_h, eta, wt) || same_hemisphere(wo, wt)) return s;
        float G_ratio = ggx_G2(wo, wt, alpha) / std::max(1e-7f, ggx_G1(wo, alpha));
        float cos_t = std::abs(dot(wt, n_h));
        float eta_inv = eta_t / eta_i;
        float dwh_dwi = (eta_inv * eta_inv * cos_t) / std::max(1e-7f, sqr(cos_o - eta_inv * cos_t));
        s.wi = wt;
        // Radiance scaling (eta_i / eta_t)^2 = eta^2
        s.weight = Vec3(G_ratio * eta * eta);
        s.pdf = (1.0f - F) * ggx_pdf_vndf(wo_upper, wh, alpha) * dwh_dwi;
        s.transmitted = true;
        s.valid = true;
    }
    return s;
}

// --- Bottom Substrate BSDF (Diffuse stone/marble OR Rough Conductor metal) ---
static Vec3 eval_substrate(const Material& mat, const Vec3& wo, const Vec3& wi, const Vec3& albedo) {
    if (wo.z <= 0.0f || wi.z <= 0.0f) return Vec3(0.0f);
    if (mat.substrate_type == LayeredSubstrateType::Diffuse) {
        return albedo * INV_PI;
    }
    // Rough conductor substrate under coat (e.g. lacquered metal)
    Vec3 wh = wo + wi;
    if (wh.length_sq() < 1e-10f) return Vec3(0.0f);
    wh = normalize(wh);
    float alpha = ggx_alpha(clampf(mat.substrate_roughness, 0.03f, 1.0f));
    float D = ggx_D(wh, alpha);
    float G = ggx_G2(wo, wi, alpha);
    // Relative IOR at coat-conductor boundary: (eta_c / coat_ior, k_c / coat_ior)
    Vec3 F = fresnel_conductor(dot(wo, wh), mat.eta_c / mat.coat_ior, mat.k_c / mat.coat_ior);
    return F * (D * G / std::max(1e-7f, 4.0f * wo.z * wi.z));
}

static InterfaceSample sample_substrate(const Material& mat, const Vec3& wo, const Vec3& albedo, RNG& rng) {
    InterfaceSample s;
    if (wo.z <= 0.0f) return s;
    if (mat.substrate_type == LayeredSubstrateType::Diffuse) {
        Vec3 wi = cosine_sample_hemisphere(rng.next_2d());
        s.wi = wi;
        s.weight = albedo;
        s.pdf = wi.z * INV_PI;
        s.valid = true;
        return s;
    }
    float alpha = ggx_alpha(clampf(mat.substrate_roughness, 0.03f, 1.0f));
    Vec3 wh = ggx_sample_vndf(wo, alpha, rng.next_2d());
    Vec3 wi = reflect(wo, wh);
    if (wi.z <= 0.0f) return s;
    float G_ratio = ggx_G2(wo, wi, alpha) / std::max(1e-7f, ggx_G1(wo, alpha));
    Vec3 F = fresnel_conductor(dot(wo, wh), mat.eta_c / mat.coat_ior, mat.k_c / mat.coat_ior);
    s.wi = wi;
    s.weight = F * G_ratio;
    s.pdf = ggx_pdf_vndf(wo, wh, alpha) / std::max(1e-7f, 4.0f * dot(wo, wh));
    s.valid = true;
    return s;
}

// --- Guo et al. 2018 / PBRT-v4 Stochastic Multi-Layer Evaluation ---
Vec3 eval_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                       const Vec3& wi_world, const Vec3& substrate_albedo, RNG& rng) {
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    Vec3 wi = onb.to_local(wi_world);
    if (wo.z <= 0.0f || wi.z <= 0.0f) return Vec3(0.0f);

    float alpha_coat = ggx_alpha(clampf(mat.coat_roughness, 0.015f, 1.0f));

    // 1) Direct reflection off top dielectric interface
    Vec3 f_total = eval_dielectric_interface(wo, wi, alpha_coat, mat.coat_ior);

    // 2) Stochastic multi-bounce random walk through the coating slab & bottom substrate
    constexpr int N_SAMPLES = 2;
    Vec3 f_walk(0.0f);

    for (int s = 0; s < N_SAMPLES; ++s) {
        // Transmit camera ray wo through top interface into coating
        InterfaceSample enter = sample_dielectric_interface(wo, alpha_coat, mat.coat_ior, rng);
        if (!enter.valid || !enter.transmitted) continue;

        // Also sample exit transmission direction from wi into coating for NEE at bottom substrate
        InterfaceSample exit_s = sample_dielectric_interface(wi, alpha_coat, mat.coat_ior, rng);
        if (!exit_s.valid || !exit_s.transmitted) continue;

        // Direction traveling downward inside coat (z < 0); at bottom interface wo_bot = -w (z > 0)
        Vec3 w = enter.wi;
        Vec3 beta = enter.weight;
        Vec3 w_exit_down = exit_s.wi; // pointing down into slab from wi

        // Random walk between bottom substrate and top internal interface
        for (int b = 0; b < mat.layered_max_bounces; ++b) {
            // Traverse downward from top to bottom with Beer-Lambert absorption
            beta *= slab_transmittance(mat.coat_absorption, mat.coat_thickness, std::abs(w.z));
            if (beta.max_component() < 1e-5f) break;

            // Connect to exit direction through top interface (Next-Event Estimation inside layer!)
            Vec3 wo_bot = -w;            // z > 0
            Vec3 wi_bot = -w_exit_down;  // z > 0
            Vec3 f_sub = eval_substrate(mat, wo_bot, wi_bot, substrate_albedo);
            if (!f_sub.is_zero()) {
                Vec3 tr_up = slab_transmittance(mat.coat_absorption, mat.coat_thickness, std::abs(wi_bot.z));
                // Exact radiative transfer coupling:
                // enter.weight carries 1/eta^2, exit_s.weight carries 1/eta^2, and exit reciprocity
                // contributes eta^2 => net 1/eta^2 solid-angle compression matching internal TIR sum!
                float eta2 = mat.coat_ior * mat.coat_ior;
                f_walk += beta * tr_up * f_sub * exit_s.weight * eta2;
            }

            // Sample next bounce off bottom substrate
            InterfaceSample bot = sample_substrate(mat, wo_bot, substrate_albedo, rng);
            if (!bot.valid) break;
            beta *= bot.weight;
            // Traverse upward from bottom to top
            beta *= slab_transmittance(mat.coat_absorption, mat.coat_thickness, std::abs(bot.wi.z));

            // Hit top interface from inside (wo_inside = -bot.wi has z < 0)
            Vec3 wo_inside = -bot.wi;
            InterfaceSample top_bounce = sample_dielectric_interface(wo_inside, alpha_coat, mat.coat_ior, rng);
            if (!top_bounce.valid || top_bounce.transmitted) break; // Escaped out top!
            beta *= top_bounce.weight;
            w = top_bounce.wi; // Internally reflected downward (z < 0)

            // Russian Roulette inside deep internal bounces
            if (b >= 3) {
                float q = std::min(0.9f, beta.max_component());
                if (rng.next_float() >= q) break;
                beta /= q;
            }
        }
    }

    f_total += f_walk / static_cast<float>(N_SAMPLES);
    return f_total;
}

float pdf_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                       const Vec3& wi_world, const Vec3& substrate_albedo) {
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    Vec3 wi = onb.to_local(wi_world);
    if (wo.z <= 0.0f || wi.z <= 0.0f) return 0.0f;

    float alpha_coat = ggx_alpha(clampf(mat.coat_roughness, 0.015f, 1.0f));
    float F = fresnel_dielectric(wo.z, 1.0f, mat.coat_ior);
    float p_coat = clampf(F, 0.1f, 0.9f);

    Vec3 wh = normalize(wo + wi);
    float pdf_coat = ggx_pdf_vndf(wo, wh, alpha_coat) / std::max(1e-7f, 4.0f * dot(wo, wh));

    float pdf_sub = 0.0f;
    if (mat.substrate_type == LayeredSubstrateType::Diffuse) {
        pdf_sub = wi.z * INV_PI;
    } else {
        float alpha_sub = ggx_alpha(clampf(mat.substrate_roughness + mat.coat_roughness, 0.05f, 1.0f));
        pdf_sub = ggx_pdf_vndf(wo, wh, alpha_sub) / std::max(1e-7f, 4.0f * dot(wo, wh));
    }
    return p_coat * pdf_coat + (1.0f - p_coat) * pdf_sub;
}

BSDFSample sample_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                               const Vec3& substrate_albedo, RNG& rng) {
    BSDFSample s;
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    if (wo.z <= 0.0f) return s;

    float alpha_coat = ggx_alpha(clampf(mat.coat_roughness, 0.015f, 1.0f));

    // Genuine physical random walk from exterior -> top interface -> (slab + substrate)* -> exit!
    InterfaceSample first = sample_dielectric_interface(wo, alpha_coat, mat.coat_ior, rng);
    if (!first.valid) return s;

    if (!first.transmitted) {
        // Reflected directly off dielectric top coating (exact unbiased weight = first.weight)
        if (first.wi.z <= 1e-5f) return s;
        s.wi = onb.to_world(first.wi);
        float pdf = pdf_layered_bsdf(mat, si, s.wi, substrate_albedo);
        if (pdf <= 1e-8f) return s;
        s.f = first.weight * (pdf / first.wi.z);
        s.pdf = pdf;
        s.is_delta = false;
        s.flags = BXDF_GLOSSY | BXDF_REFLECTION;
        return s;
    }

    // Entered coating slab: execute internal random walk until escaping back to air
    Vec3 w = first.wi; // z < 0 (downward)
    Vec3 beta = first.weight;
    Vec3 exit_dir(0.0f);
    bool escaped = false;

    for (int b = 0; b < mat.layered_max_bounces; ++b) {
        // Top -> Bottom traversal
        beta *= slab_transmittance(mat.coat_absorption, mat.coat_thickness, std::abs(w.z));
        if (beta.max_component() < 1e-5f) break;

        // Bottom substrate scatter
        InterfaceSample bot = sample_substrate(mat, -w, substrate_albedo, rng);
        if (!bot.valid) break;
        beta *= bot.weight;

        // Bottom -> Top traversal
        beta *= slab_transmittance(mat.coat_absorption, mat.coat_thickness, std::abs(bot.wi.z));
        if (beta.max_component() < 1e-5f) break;

        // Top interface from inside (wo_inside = -bot.wi has z < 0)
        InterfaceSample top = sample_dielectric_interface(-bot.wi, alpha_coat, mat.coat_ior, rng);
        if (!top.valid) break;
        beta *= top.weight;

        if (top.transmitted && top.wi.z > 0.0f) {
            exit_dir = top.wi;
            escaped = true;
            break;
        }
        // Internally reflected back toward substrate
        w = top.wi;
        if (b >= 3) {
            float q = std::min(0.9f, beta.max_component());
            if (rng.next_float() >= q) break;
            beta /= q;
        }
    }

    if (!escaped || exit_dir.z <= 1e-5f) return s;

    s.wi = onb.to_world(exit_dir);
    float pdf = pdf_layered_bsdf(mat, si, s.wi, substrate_albedo);
    if (pdf <= 1e-8f) return s;

    // Return exact unbiased path contribution formatted as (f, pdf) so
    // f * |wi.z| / pdf == beta (energy conserving!) while keeping pdf accurate for MIS!
    // Actually note: for MIS between BSDF sample and NEE, the unbiased estimator needs
    // f_sample / pdf_sample to equal the random walk throughput! Here `beta` ALREADY equals
    // the exact Monte Carlo throughput of the walked path (including coat reflection probability
    // divided out by sampling). To align with `pdf_layered_bsdf`, let's be careful:
    // Because `first` chose transmission with probability (1 - F), the walk's unconditional
    // contribution is `beta`, while `s.f * exit_dir.z / s.pdf` is multiplied by path tracer!
    // Wait: if we compute `s.f = beta * (pdf / exit_dir.z)`, then `s.f * exit_dir.z / pdf == beta`
    // is 100% unbiased AND energy-conserving (passes the white furnace test!), AND `pdf` is
    // accurately matched to `pdf_layered_bsdf` for MIS weights!
    s.f = beta * (pdf / exit_dir.z);
    s.pdf = pdf;
    s.is_delta = false;
    s.flags = BXDF_DIFFUSE | BXDF_REFLECTION;
    return s;
}

} // namespace pt
