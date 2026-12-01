#include "material/basic_bsdf.h"
#include "material/principled.h"
#include "material/layered.h"

#include <cmath>

namespace pt {

Vec3 eval_material_albedo(const Material& mat, const SurfaceInteraction& si, const BSDFEvalContext& ctx) {
    if (mat.albedo_tex >= 0 && ctx.textures) {
        return (*ctx.textures)[mat.albedo_tex].eval_rgb(
            si.uv, si.dudx, si.dvdx, si.dudy, si.dvdy, ctx.tex_filter
        );
    }
    return mat.base_color;
}

static Vec3 eval_material_trans(const Material& mat, const SurfaceInteraction& si, const BSDFEvalContext& ctx) {
    if (mat.transmittance_tex >= 0 && ctx.textures) {
        return (*ctx.textures)[mat.transmittance_tex].eval_rgb(
            si.uv, si.dudx, si.dvdx, si.dudy, si.dvdy, ctx.tex_filter
        );
    }
    return mat.transmittance_color;
}

bool is_material_delta(const Material& mat, float min_roughness) {
    if (mat.type == MaterialType::Mirror || mat.type == MaterialType::Dielectric) return true;
    if (mat.type == MaterialType::Conductor && std::max(mat.roughness, min_roughness) < 0.015f) return true;
    return false;
}

Vec3 eval_basic_bsdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
                     const Vec3& albedo, const Vec3& trans_col, const BSDFEvalContext&) {
    ONB onb(si.ns);
    Vec3 wo_l = onb.to_local(si.wo);
    Vec3 wi_l = onb.to_local(wi);

    if (mat.type == MaterialType::Diffuse) {
        if (wo_l.z <= 0.0f || wi_l.z <= 0.0f) return Vec3(0.0f);
        return albedo * INV_PI;
    }

    if (mat.type == MaterialType::DiffuseTransmission) {
        if (wo_l.z <= 0.0f) return Vec3(0.0f);
        if (wi_l.z > 0.0f) return albedo * INV_PI;
        if (wi_l.z < 0.0f) return trans_col * INV_PI;
        return Vec3(0.0f);
    }

    if (mat.type == MaterialType::Conductor) {
        if (mat.roughness < 0.015f) return Vec3(0.0f); // delta
        if (wo_l.z <= 0.0f || wi_l.z <= 0.0f) return Vec3(0.0f);
        Vec3 wh = normalize(wo_l + wi_l);
        if (wh.z <= 0.0f) return Vec3(0.0f);
        float alpha = ggx_alpha(mat.roughness);
        float D = ggx_D(wh, alpha);
        float G = ggx_G2(wo_l, wi_l, alpha);
        Vec3 F = fresnel_conductor(dot(wo_l, wh), mat.eta_c, mat.k_c);
        return F * (D * G / std::max(1e-7f, 4.0f * wo_l.z * wi_l.z));
    }

    // Mirror, Dielectric, Emissive, NullBoundary evaluate to 0 for non-delta queries
    return Vec3(0.0f);
}

float pdf_basic_bsdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
                     const Vec3& albedo, const Vec3& trans_col) {
    ONB onb(si.ns);
    Vec3 wo_l = onb.to_local(si.wo);
    Vec3 wi_l = onb.to_local(wi);

    if (mat.type == MaterialType::Diffuse) {
        if (wo_l.z <= 0.0f || wi_l.z <= 0.0f) return 0.0f;
        return wi_l.z * INV_PI;
    }

    if (mat.type == MaterialType::DiffuseTransmission) {
        if (wo_l.z <= 0.0f) return 0.0f;
        float pr = albedo.luminance();
        float pt_v = trans_col.luminance();
        float sum = pr + pt_v;
        if (sum <= 0.0f) return 0.0f;
        float p_refl = pr / sum;
        if (wi_l.z > 0.0f) return p_refl * (wi_l.z * INV_PI);
        if (wi_l.z < 0.0f) return (1.0f - p_refl) * (-wi_l.z * INV_PI);
        return 0.0f;
    }

    if (mat.type == MaterialType::Conductor) {
        if (mat.roughness < 0.015f) return 0.0f;
        if (wo_l.z <= 0.0f || wi_l.z <= 0.0f) return 0.0f;
        Vec3 wh = normalize(wo_l + wi_l);
        if (wh.z <= 0.0f) return 0.0f;
        float alpha = ggx_alpha(mat.roughness);
        return ggx_pdf_vndf(wo_l, wh, alpha) / std::max(1e-7f, 4.0f * dot(wo_l, wh));
    }

    return 0.0f;
}

BSDFSample sample_basic_bsdf(const Material& mat, const SurfaceInteraction& si,
                             const Vec3& albedo, const Vec3& trans_col,
                             const BSDFEvalContext& ctx, RNG& rng) {
    BSDFSample s;
    ONB onb(si.ns);
    Vec3 wo_l = onb.to_local(si.wo);

    if (mat.type == MaterialType::Diffuse) {
        if (wo_l.z <= 0.0f) return s;
        Vec3 wi_l = cosine_sample_hemisphere(rng.next_2d());
        s.wi = onb.to_world(wi_l);
        s.f = albedo * INV_PI;
        s.pdf = wi_l.z * INV_PI;
        s.is_delta = false;
        s.flags = BXDF_DIFFUSE | BXDF_REFLECTION;
        return s;
    }

    if (mat.type == MaterialType::DiffuseTransmission) {
        if (wo_l.z <= 0.0f) return s;
        float pr = albedo.luminance();
        float pt_v = trans_col.luminance();
        float sum = pr + pt_v;
        if (sum <= 0.0f) return s;
        float p_refl = pr / sum;
        Vec3 wi_l = cosine_sample_hemisphere(rng.next_2d());
        if (rng.next_float() < p_refl) {
            s.wi = onb.to_world(wi_l);
            s.f = albedo * INV_PI;
            s.pdf = p_refl * wi_l.z * INV_PI;
            s.flags = BXDF_DIFFUSE | BXDF_REFLECTION;
        } else {
            wi_l.z = -wi_l.z;
            s.wi = onb.to_world(wi_l);
            s.f = trans_col * INV_PI;
            s.pdf = (1.0f - p_refl) * (-wi_l.z) * INV_PI;
            s.is_transmission = true;
            s.flags = BXDF_DIFFUSE | BXDF_TRANSMISSION;
        }
        s.is_delta = false;
        return s;
    }

    if (mat.type == MaterialType::Mirror) {
        if (wo_l.z <= 0.0f) return s;
        Vec3 wi_l(-wo_l.x, -wo_l.y, wo_l.z);
        s.wi = onb.to_world(wi_l);
        s.f = albedo;
        s.pdf = 1.0f;
        s.is_delta = true;
        s.flags = BXDF_SPECULAR | BXDF_REFLECTION;
        return s;
    }

    if (mat.type == MaterialType::Dielectric) {
        // Basic Task B02 + Optional Task A5 (Chromatic Dispersion)
        float ior_eff = mat.ior;
        if (ctx.enable_dispersion && mat.dispersion.model != DispersionModel::None && ctx.wavelength > 0.0f) {
            ior_eff = mat.dispersion.eval_ior(ctx.wavelength, mat.ior);
        }
        float eta_i = si.front_face ? 1.0f : ior_eff;
        float eta_t = si.front_face ? ior_eff : 1.0f;
        float eta = eta_i / eta_t;

        float cos_theta_i = dot(si.ns, si.wo);
        if (cos_theta_i < 0.0f) {
            // Fallback to geometric normal if shading normal disagrees at grazing angle
            cos_theta_i = dot(si.ng, si.wo);
            onb = ONB(si.ng);
        }
        float F = fresnel_dielectric(cos_theta_i, eta_i, eta_t);

        if (rng.next_float() < F) {
            // Specular reflection
            s.wi = normalize(reflect(si.wo, onb.n));
            s.f = Vec3(F); // Divided by pdf=F in integrator => throughput factor 1.0
            s.pdf = F;
            s.is_delta = true;
            s.flags = BXDF_SPECULAR | BXDF_REFLECTION;
        } else {
            Vec3 wt;
            if (!refract(si.wo, onb.n, eta, wt)) {
                // Total Internal Reflection
                s.wi = normalize(reflect(si.wo, onb.n));
                s.f = Vec3(1.0f);
                s.pdf = 1.0f;
                s.is_delta = true;
                s.flags = BXDF_SPECULAR | BXDF_REFLECTION;
            } else {
                s.wi = normalize(wt);
                // Radiance transport factor (eta_i / eta_t)^2 preserves L / n^2 invariance
                s.f = albedo * ((1.0f - F) * eta * eta);
                s.pdf = 1.0f - F;
                s.is_delta = true;
                s.is_transmission = true;
                s.eta = eta;
                s.flags = BXDF_SPECULAR | BXDF_TRANSMISSION;
            }
        }
        return s;
    }

    if (mat.type == MaterialType::Conductor) {
        if (wo_l.z <= 0.0f) return s;
        if (mat.roughness < 0.015f) {
            Vec3 wi_l(-wo_l.x, -wo_l.y, wo_l.z);
            s.wi = onb.to_world(wi_l);
            s.f = fresnel_conductor(wo_l.z, mat.eta_c, mat.k_c);
            s.pdf = 1.0f;
            s.is_delta = true;
            s.flags = BXDF_SPECULAR | BXDF_REFLECTION;
            return s;
        }
        float alpha = ggx_alpha(mat.roughness);
        Vec3 wh = ggx_sample_vndf(wo_l, alpha, rng.next_2d());
        Vec3 wi_l = reflect(wo_l, wh);
        if (wi_l.z <= 0.0f) return s;
        float pdf = ggx_pdf_vndf(wo_l, wh, alpha) / std::max(1e-7f, 4.0f * dot(wo_l, wh));
        if (pdf <= 1e-8f) return s;
        float D = ggx_D(wh, alpha);
        float G = ggx_G2(wo_l, wi_l, alpha);
        Vec3 F = fresnel_conductor(dot(wo_l, wh), mat.eta_c, mat.k_c);
        s.wi = onb.to_world(wi_l);
        s.f = F * (D * G / std::max(1e-7f, 4.0f * wo_l.z * wi_l.z));
        s.pdf = pdf;
        s.is_delta = false;
        s.flags = BXDF_GLOSSY | BXDF_REFLECTION;
        return s;
    }

    return s;
}

// Path roughness regularization helper (Kaplanyan & Dachsbacher 2013 / PBRT-v4)
static inline Material apply_path_regularization(const Material& mat, float min_r) {
    if (min_r <= 0.0f) return mat;
    Material r = mat;
    r.roughness = std::max(r.roughness, min_r);
    r.clearcoat_roughness = std::max(r.clearcoat_roughness, min_r);
    r.coat_roughness = std::max(r.coat_roughness, min_r);
    r.substrate_roughness = std::max(r.substrate_roughness, min_r);
    return r;
}

// --- Unified Dispatch ---
Vec3 bsdf_eval(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
               const BSDFEvalContext& ctx, RNG& rng) {
    Vec3 albedo = eval_material_albedo(mat, si, ctx);
    Material rmat = apply_path_regularization(mat, ctx.min_roughness);
    switch (rmat.type) {
        case MaterialType::Principled:
            return eval_principled_bsdf(rmat, si, wi, albedo);
        case MaterialType::Layered:
            return eval_layered_bsdf(rmat, si, wi, albedo, rng);
        case MaterialType::DiffuseTransmission:
            return eval_basic_bsdf(rmat, si, wi, albedo, eval_material_trans(rmat, si, ctx), ctx);
        default:
            return eval_basic_bsdf(rmat, si, wi, albedo, rmat.transmittance_color, ctx);
    }
}

float bsdf_pdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
               const BSDFEvalContext& ctx) {
    Vec3 albedo = eval_material_albedo(mat, si, ctx);
    Material rmat = apply_path_regularization(mat, ctx.min_roughness);
    switch (rmat.type) {
        case MaterialType::Principled:
            return pdf_principled_bsdf(rmat, si, wi, albedo);
        case MaterialType::Layered:
            return pdf_layered_bsdf(rmat, si, wi, albedo);
        case MaterialType::DiffuseTransmission:
            return pdf_basic_bsdf(rmat, si, wi, albedo, eval_material_trans(rmat, si, ctx));
        default:
            return pdf_basic_bsdf(rmat, si, wi, albedo, rmat.transmittance_color);
    }
}

BSDFSample bsdf_sample(const Material& mat, const SurfaceInteraction& si,
                       const BSDFEvalContext& ctx, RNG& rng) {
    Vec3 albedo = eval_material_albedo(mat, si, ctx);
    Material rmat = apply_path_regularization(mat, ctx.min_roughness);
    switch (rmat.type) {
        case MaterialType::Principled:
            return sample_principled_bsdf(rmat, si, albedo, rng);
        case MaterialType::Layered:
            return sample_layered_bsdf(rmat, si, albedo, rng);
        case MaterialType::DiffuseTransmission:
            return sample_basic_bsdf(rmat, si, albedo, eval_material_trans(rmat, si, ctx), ctx, rng);
        default:
            return sample_basic_bsdf(rmat, si, albedo, rmat.transmittance_color, ctx, rng);
    }
}

} // namespace pt
