#include "medium/medium.h"
#include "core/spectrum.h"
#include "texture/procedural.h"

#include <algorithm>
#include <cmath>

namespace pt {

float hg_eval(float cos_theta, float g) {
    g = clampf(g, -0.99f, 0.99f);
    float denom = 1.0f + g * g - 2.0f * g * cos_theta;
    return INV_4PI * (1.0f - g * g) / std::max(1e-7f, denom * std::sqrt(std::max(1e-7f, denom)));
}

Vec3 hg_sample(const Vec3& dir_in, float g, const Vec2& u, float& out_pdf) {
    g = clampf(g, -0.99f, 0.99f);
    float cos_theta;
    if (std::abs(g) < 1e-3f) {
        cos_theta = 1.0f - 2.0f * u.x;
    } else {
        float sqr_term = (1.0f - g * g) / (1.0f - g + 2.0f * g * u.x);
        cos_theta = clampf((1.0f + g * g - sqr_term * sqr_term) / (2.0f * g), -1.0f, 1.0f);
    }
    float sin_theta = safe_sqrt(1.0f - cos_theta * cos_theta);
    float phi = TWO_PI * u.y;
    ONB onb(normalize(dir_in));
    Vec3 dir_out = onb.to_world(spherical_direction(sin_theta, cos_theta, phi));
    out_pdf = hg_eval(cos_theta, g);
    return normalize(dir_out);
}

bool Medium::clip_segment(const Ray& ray, float t_max, float& t0, float& t1) const {
    if (!bounded) {
        t0 = ray.t_min;
        t1 = std::min(t_max, 200.0f); // Practical atmospheric bound for infinite sky rays
        return t1 > t0;
    }
    Ray clipped = ray;
    clipped.t_max = t_max;
    if (!bounds.intersect_interval(clipped, t0, t1)) return false;
    return t1 > t0 + 1e-6f;
}

float Medium::eval_density(const Vec3& p) const {
    if (type == MediumType::Homogeneous || field == DensityFieldType::Constant) {
        return 1.0f;
    }
    Vec3 rel = bounds.offset(p); // [0, 1]^3 inside bounds
    if (rel.x < 0.0f || rel.x > 1.0f || rel.y < 0.0f || rel.y > 1.0f || rel.z < 0.0f || rel.z > 1.0f) {
        return 0.0f;
    }

    if (field == DensityFieldType::ExpHeightFog) {
        float h = std::max(0.0f, p.y - bounds.bmin.y);
        return clampf(std::exp(-height_falloff * h), 0.0f, majorant_density);
    }

    if (field == DensityFieldType::TurbulentCloud) {
        // Soft spherical envelope modulated by 3D multi-octave fBM turbulence
        Vec3 c = (rel - Vec3(0.5f)) * 2.0f; // [-1, 1]^3
        float r2 = c.length_sq();
        if (r2 >= 1.0f) return 0.0f;
        float envelope = sqr(1.0f - r2);
        float n = fbm_3d(p * noise_freq + Vec3(3.1f, 1.7f, 5.3f), 4, 2.05f, 0.5f);
        float shaped = clampf((n - noise_threshold) / std::max(0.05f, 1.0f - noise_threshold), 0.0f, 1.0f);
        return clampf(envelope * shaped * 2.2f, 0.0f, majorant_density);
    }

    if (field == DensityFieldType::HeightFogFBM) {
        float h = std::max(0.0f, p.y - bounds.bmin.y);
        float exp_h = std::exp(-height_falloff * h);
        // Smooth horizontal edge falloff near box border
        float ex = std::min(rel.x, 1.0f - rel.x) * 6.0f;
        float ez = std::min(rel.z, 1.0f - rel.z) * 6.0f;
        float edge = clampf(std::min(ex, ez), 0.0f, 1.0f);
        float n = fbm_3d(p * noise_freq + Vec3(0.0f, 2.3f, 1.1f), 4);
        float wisps = clampf((n - noise_threshold) / std::max(0.05f, 1.0f - noise_threshold), 0.0f, 1.0f);
        return clampf(exp_h * edge * (0.25f + 1.45f * wisps), 0.0f, majorant_density);
    }

    if (field == DensityFieldType::EmissivePlume) {
        // Rising flame/plasma plume: dense hot core at bottom-center tapering upward with 3D turbulence
        Vec3 c = (rel - Vec3(0.5f)) * 2.0f;
        // Domain-warp position with 3D fBM for organic flame wisps
        float wx = (fbm_3d(p * noise_freq + Vec3(1.2f, 0.4f, 2.7f), 3) - 0.5f) * 0.55f;
        float wz = (fbm_3d(p * noise_freq + Vec3(4.8f, 1.9f, 0.3f), 3) - 0.5f) * 0.55f;
        float radial2 = sqr(c.x + wx) + sqr(c.z + wz) + sqr(c.y * 0.95f);
        if (radial2 >= 1.0f) return 0.0f;
        float core = std::pow(1.0f - radial2, 1.6f);
        float detail = 0.55f + 0.90f * fbm_3d(p * (noise_freq * 1.8f), 4);
        return clampf(core * detail, 0.0f, majorant_density);
    }

    return 1.0f;
}

Vec3 Medium::eval_emission(const Vec3& p) const {
    if (!has_emission) return Vec3(0.0f);
    if (type == MediumType::Homogeneous || field == DensityFieldType::Constant) {
        return emission_color * emission_scale;
    }

    Vec3 rel = bounds.offset(p);
    if (rel.x < 0.0f || rel.x > 1.0f || rel.y < 0.0f || rel.y > 1.0f || rel.z < 0.0f || rel.z > 1.0f) {
        return Vec3(0.0f);
    }

    if (field == DensityFieldType::EmissivePlume) {
        Vec3 c = (rel - Vec3(0.5f)) * 2.0f;
        float wx = (fbm_3d(p * noise_freq + Vec3(1.2f, 0.4f, 2.7f), 3) - 0.5f) * 0.55f;
        float wz = (fbm_3d(p * noise_freq + Vec3(4.8f, 1.9f, 0.3f), 3) - 0.5f) * 0.55f;
        float radial2 = sqr(c.x + wx) + sqr(c.z + wz) + sqr(c.y * 0.95f);
        if (radial2 >= 1.0f) return Vec3(0.0f);
        float heat = std::pow(clampf(1.0f - radial2, 0.0f, 1.0f), 1.35f);
        float turb = 0.65f + 0.70f * fbm_3d(p * (noise_freq * 2.2f) + Vec3(7.1f, 3.3f, 2.9f), 4);
        float t_norm = clampf(heat * turb, 0.0f, 1.0f);
        if (t_norm < 0.08f) return Vec3(0.0f);

        float temp_k = lerpf(min_temp_k, max_temp_k, t_norm);
        // Stefan-Boltzmann-inspired visual intensity falloff (smoothly glowing bright core -> warm ember edge)
        float intensity = emission_scale * std::pow(t_norm, 2.2f);
        return blackbody_rgb(temp_k) * intensity;
    }

    float d = eval_density(p);
    return emission_color * (emission_scale * d);
}

MediumSample Medium::sample(const Ray& ray, float t_max, RNG& rng) const {
    MediumSample ms;
    float t0 = 0.0f, t1 = 0.0f;
    if (!clip_segment(ray, t_max, t0, t1)) return ms;
    float seg_len = t1 - t0;

    if (type == MediumType::Homogeneous) {
        // Optional Task B5: Exact Homogeneous Beer-Lambert & channel-weighted exponential free-flight
        Vec3 sigma_t = sigma_a + sigma_s;
        if (sigma_t.max_component() < 1e-8f) {
            if (has_emission) {
                ms.emission = emission_color * (emission_scale * seg_len);
            }
            return ms;
        }

        // Uniformly select spectral channel for free-flight distance sampling
        int ch = std::min(2, static_cast<int>(rng.next_float() * 3.0f));
        float st_ch = std::max(1e-8f, sigma_t[ch]);
        float dt = -std::log(std::max(1e-7f, 1.0f - rng.next_float())) / st_ch;
        bool sampled_medium = (dt < seg_len);
        float dist = sampled_medium ? dt : seg_len;

        Vec3 Tr = vexp(-sigma_t * dist);

        // Analytical volumetric emission along homogeneous path segment [0, dist] (Task B7)
        if (has_emission) {
            Vec3 Le = emission_color * emission_scale;
            Vec3 em(0.0f);
            for (int c = 0; c < 3; ++c) {
                if (sigma_t[c] > 1e-6f) {
                    em[c] = Le[c] * (1.0f - Tr[c]) / sigma_t[c];
                } else {
                    em[c] = Le[c] * dist;
                }
            }
            ms.emission = em;
        }

        if (sampled_medium) {
            // Multiple-channel PDF: (1/3) * sum_k (sigma_t[k] * Tr[k])
            Vec3 density = sigma_t * Tr;
            float pdf = density.avg();
            if (pdf <= 1e-12f) {
                ms.scattered = false;
                ms.weight = Vec3(0.0f);
                return ms;
            }
            ms.scattered = true;
            ms.p = ray.at(t0 + dist);
            ms.weight = (Tr * sigma_s) / pdf;
        } else {
            // Exited segment without scattering; survival probability = (1/3) * sum_k Tr[k]
            float pdf = Tr.avg();
            ms.scattered = false;
            ms.weight = (pdf > 1e-12f) ? (Tr / pdf) : Vec3(0.0f);
        }
        return ms;
    }

    // Optional Tasks B6 & B7: Inhomogeneous Volume via Unbiased Delta Tracking (Woodcock Tracking)
    Vec3 sigma_t_base = sigma_a + sigma_s;
    float majorant = std::max(1e-6f, sigma_t_base.max_component() * majorant_density);
    // For purely emissive low-extinction plumes, ensure a reasonable majorant for smooth emission sampling
    if (has_emission) majorant = std::max(majorant, 1.5f);

    float t = t0;
    Vec3 em_acc(0.0f);
    Vec3 tr_w(1.0f);
    constexpr int MAX_STEPS = 4096;

    for (int step = 0; step < MAX_STEPS; ++step) {
        t -= std::log(std::max(1e-7f, 1.0f - rng.next_float())) / majorant;
        if (t >= t1) {
            // Exited medium boundary without real scattering event
            ms.scattered = false;
            ms.weight = tr_w;
            ms.emission = em_acc;
            return ms;
        }

        Vec3 p = ray.at(t);
        float rho = eval_density(p);
        Vec3 local_sa = sigma_a * rho;
        Vec3 local_ss = sigma_s * rho;
        Vec3 local_st = local_sa + local_ss;

        // Unbiased null-scattering volumetric emission estimator (Miller et al. 2019):
        // E[sum_i Tr(t0, x_i) * L_e(x_i) / majorant] = integral_{t0}^{t1} T(t0, s) * L_e(s) ds
        if (has_emission) {
            Vec3 le = eval_emission(p);
            if (!le.is_zero()) {
                em_acc += tr_w * (le / majorant);
            }
        }

        float p_real = clampf(local_st.max_component() / majorant, 0.0f, 1.0f);
        if (rng.next_float() < p_real) {
            // Real interaction! Weight by single-scattering albedo * channel ratio
            float st_max = std::max(1e-8f, local_st.max_component());
            Vec3 w_scatter(
                local_st.x > 1e-8f ? local_ss.x / st_max : 0.0f,
                local_st.y > 1e-8f ? local_ss.y / st_max : 0.0f,
                local_st.z > 1e-8f ? local_ss.z / st_max : 0.0f
            );
            ms.scattered = true;
            ms.p = p;
            ms.weight = tr_w * w_scatter;
            ms.emission = em_acc;
            return ms;
        }
        // Null collision: update spectral weight (exact identity 1.0 for achromatic media)
        float p_null = std::max(1e-6f, 1.0f - p_real);
        tr_w *= vmax(Vec3(0.0f), Vec3(1.0f) - local_st / majorant) / p_null;
    }

    ms.scattered = false;
    ms.weight = tr_w;
    ms.emission = em_acc;
    return ms;
}

Vec3 Medium::transmittance(const Ray& ray, float t_max, RNG& rng) const {
    float t0 = 0.0f, t1 = 0.0f;
    if (!clip_segment(ray, t_max, t0, t1)) return Vec3(1.0f);

    if (type == MediumType::Homogeneous) {
        Vec3 sigma_t = sigma_a + sigma_s;
        return vexp(-sigma_t * (t1 - t0));
    }

    // Optional Task B6: Unbiased Ratio Tracking (Novak et al. 2014)
    Vec3 sigma_t_base = sigma_a + sigma_s;
    float majorant = sigma_t_base.max_component() * majorant_density;
    if (majorant < 1e-8f) return Vec3(1.0f);

    Vec3 Tr(1.0f);
    float t = t0;
    constexpr int MAX_STEPS = 4096;
    for (int step = 0; step < MAX_STEPS; ++step) {
        t -= std::log(std::max(1e-7f, 1.0f - rng.next_float())) / majorant;
        if (t >= t1) break;
        float rho = eval_density(ray.at(t));
        Vec3 local_st = sigma_t_base * rho;
        Tr *= vmax(Vec3(0.0f), Vec3(1.0f) - local_st / majorant);
        if (Tr.max_component() < 1e-5f) return Vec3(0.0f);
    }
    return Tr;
}

Vec3 Medium::transmittance_raymarch(const Ray& ray, float t_max, float step_size) const {
    float t0 = 0.0f, t1 = 0.0f;
    if (!clip_segment(ray, t_max, t0, t1)) return Vec3(1.0f);
    Vec3 sigma_t_base = sigma_a + sigma_s;
    float len = t1 - t0;
    int n = std::max(1, static_cast<int>(std::ceil(len / std::max(1e-4f, step_size))));
    float dt = len / static_cast<float>(n);
    float tau = 0.0f;
    for (int i = 0; i < n; ++i) {
        float tm = t0 + (static_cast<float>(i) + 0.5f) * dt;
        tau += eval_density(ray.at(tm)) * dt;
    }
    return vexp(-sigma_t_base * tau);
}

Vec3 Medium::transmittance_analytic_exp_fog(const Ray& ray, float t_max) const {
    float t0 = 0.0f, t1 = 0.0f;
    if (!clip_segment(ray, t_max, t0, t1)) return Vec3(1.0f);
    Vec3 sigma_t_base = sigma_a + sigma_s;
    float y0 = std::max(0.0f, ray.at(t0).y - bounds.bmin.y);
    float y1 = std::max(0.0f, ray.at(t1).y - bounds.bmin.y);
    float dy = ray.d.y;
    float len = t1 - t0;
    float tau = 0.0f;
    if (std::abs(height_falloff * dy) < 1e-5f) {
        tau = std::exp(-height_falloff * y0) * len;
    } else {
        // Exact integral of exp(-k * (y0 + dy * s)) ds for s in [0, len]
        tau = (std::exp(-height_falloff * y0) - std::exp(-height_falloff * y1)) / (height_falloff * dy);
    }
    return vexp(-sigma_t_base * std::max(0.0f, tau));
}

} // namespace pt
