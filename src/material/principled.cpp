#include "material/principled.h"

#include <algorithm>
#include <cmath>

namespace pt {

// Compute sampling lobe selection probabilities for Principled BSDF
static void principled_lobe_weights(const Material& mat, const Vec3& base_color,
                                    float wo_z, float& p_diff, float& p_spec, float& p_cc) {
    float metallic = clampf(mat.metallic, 0.0f, 1.0f);
    float f0_d = sqr((mat.ior - 1.0f) / (mat.ior + 1.0f));
    Vec3 F0 = vlerp(Vec3(f0_d), base_color, metallic);
    float F_approx = fresnel_schlick(std::max(0.0f, wo_z), F0).luminance();

    float w_diff = (1.0f - metallic) * std::max(0.05f, base_color.luminance()) * (1.0f - F_approx * 0.5f);
    float w_spec = std::max(0.08f, F_approx);
    float w_cc   = mat.clearcoat > 0.0f ? 0.25f * mat.clearcoat * fresnel_schlick_scalar(std::max(0.0f, wo_z), 0.04f) : 0.0f;

    float sum = w_diff + w_spec + w_cc;
    if (sum <= 1e-8f) {
        p_diff = 1.0f; p_spec = 0.0f; p_cc = 0.0f;
        return;
    }
    p_diff = w_diff / sum;
    p_spec = w_spec / sum;
    p_cc   = w_cc   / sum;
}

Vec3 eval_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                          const Vec3& wi, const Vec3& base_color) {
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    Vec3 wl = onb.to_local(wi);
    if (wo.z <= 0.0f || wl.z <= 0.0f) return Vec3(0.0f);

    Vec3 wh = wo + wl;
    if (wh.length_sq() < 1e-10f) return Vec3(0.0f);
    wh = normalize(wh);

    float cos_d = clampf(dot(wl, wh), 0.0f, 1.0f);
    float metallic = clampf(mat.metallic, 0.0f, 1.0f);
    float rough = clampf(mat.roughness, 0.02f, 1.0f);
    float alpha = ggx_alpha(rough);

    // 1) Burley (2012) retro-reflective diffuse BRDF
    Vec3 f_diff(0.0f);
    if (metallic < 1.0f) {
        float fd90 = 0.5f + 2.0f * rough * cos_d * cos_d;
        auto schlick_pow5 = [](float c) {
            float m = clampf(1.0f - c, 0.0f, 1.0f);
            float m2 = m * m;
            return m2 * m2 * m;
        };
        float fl = 1.0f + (fd90 - 1.0f) * schlick_pow5(wl.z);
        float fv = 1.0f + (fd90 - 1.0f) * schlick_pow5(wo.z);
        f_diff = base_color * (INV_PI * fl * fv);

        // Grazing sheen component (velvet / fabric edge highlight)
        if (mat.sheen > 0.0f) {
            float lum = base_color.luminance();
            Vec3 tint = lum > 1e-4f ? base_color / lum : Vec3(1.0f);
            Vec3 sheen_col = vlerp(Vec3(1.0f), tint, 0.5f);
            f_diff += sheen_col * (mat.sheen * schlick_pow5(cos_d) * INV_PI);
        }
        f_diff *= (1.0f - metallic);
    }

    // 2) GGX Microfacet Specular BRDF (dielectric + metallic F0 blend)
    float f0_dielectric = sqr((mat.ior - 1.0f) / (mat.ior + 1.0f));
    Vec3 F0 = vlerp(Vec3(f0_dielectric), base_color, metallic);
    Vec3 F = fresnel_schlick(cos_d, F0);
    float D = ggx_D(wh, alpha);
    float G = ggx_G2(wo, wl, alpha);
    Vec3 f_spec = F * (D * G / std::max(1e-7f, 4.0f * wo.z * wl.z));

    // Energy conservation: attenuate diffuse by dielectric Fresnel transmission (1 - F_dielectric)
    if (metallic < 1.0f) {
        float F_d = fresnel_schlick_scalar(cos_d, f0_dielectric);
        f_diff *= (1.0f - F_d);
    }

    // 3) Optional Clearcoat GGX lobe (fixed IOR = 1.5 => F0 = 0.04)
    Vec3 f_cc(0.0f);
    if (mat.clearcoat > 0.0f) {
        float alpha_cc = ggx_alpha(clampf(mat.clearcoat_roughness, 0.02f, 1.0f));
        float F_cc = fresnel_schlick_scalar(cos_d, 0.04f);
        float D_cc = ggx_D(wh, alpha_cc);
        float G_cc = ggx_G2(wo, wl, alpha_cc);
        f_cc = Vec3(0.25f * mat.clearcoat * F_cc * D_cc * G_cc / std::max(1e-7f, 4.0f * wo.z * wl.z));
    }

    return f_diff + f_spec + f_cc;
}

float pdf_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                          const Vec3& wi, const Vec3& base_color) {
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    Vec3 wl = onb.to_local(wi);
    if (wo.z <= 0.0f || wl.z <= 0.0f) return 0.0f;

    Vec3 wh = wo + wl;
    if (wh.length_sq() < 1e-10f) return 0.0f;
    wh = normalize(wh);

    float p_diff, p_spec, p_cc;
    principled_lobe_weights(mat, base_color, wo.z, p_diff, p_spec, p_cc);

    float pdf_diff = wl.z * INV_PI;
    float alpha = ggx_alpha(clampf(mat.roughness, 0.02f, 1.0f));
    float pdf_spec = ggx_pdf_vndf(wo, wh, alpha) / std::max(1e-7f, 4.0f * dot(wo, wh));

    float pdf_cc = 0.0f;
    if (p_cc > 0.0f) {
        float alpha_cc = ggx_alpha(clampf(mat.clearcoat_roughness, 0.02f, 1.0f));
        pdf_cc = ggx_pdf_vndf(wo, wh, alpha_cc) / std::max(1e-7f, 4.0f * dot(wo, wh));
    }

    return p_diff * pdf_diff + p_spec * pdf_spec + p_cc * pdf_cc;
}

BSDFSample sample_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                                  const Vec3& base_color, RNG& rng) {
    BSDFSample s;
    ONB onb(si.ns);
    Vec3 wo = onb.to_local(si.wo);
    if (wo.z <= 0.0f) return s;

    float p_diff, p_spec, p_cc;
    principled_lobe_weights(mat, base_color, wo.z, p_diff, p_spec, p_cc);

    float u_sel = rng.next_float();
    Vec2 u = rng.next_2d();
    Vec3 wl;

    if (u_sel < p_diff) {
        wl = cosine_sample_hemisphere(u);
        s.flags = BXDF_DIFFUSE | BXDF_REFLECTION;
    } else if (u_sel < p_diff + p_spec) {
        float alpha = ggx_alpha(clampf(mat.roughness, 0.02f, 1.0f));
        Vec3 wh = ggx_sample_vndf(wo, alpha, u);
        wl = reflect(wo, wh);
        s.flags = BXDF_GLOSSY | BXDF_REFLECTION;
    } else {
        float alpha_cc = ggx_alpha(clampf(mat.clearcoat_roughness, 0.02f, 1.0f));
        Vec3 wh = ggx_sample_vndf(wo, alpha_cc, u);
        wl = reflect(wo, wh);
        s.flags = BXDF_GLOSSY | BXDF_REFLECTION;
    }

    if (wl.z <= 0.0f) return s;

    s.wi = onb.to_world(wl);
    s.f = eval_principled_bsdf(mat, si, s.wi, base_color);
    s.pdf = pdf_principled_bsdf(mat, si, s.wi, base_color);
    s.is_delta = false;
    return s;
}

} // namespace pt
