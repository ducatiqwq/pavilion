#include "integrator/pathtracer.h"
#include "integrator/denoiser.h"
#include "core/spectrum.h"
#include "texture/mapping.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <omp.h>

namespace pt {

// False-color heatmap for Task A4 adaptive mipmap level visualization (blue=lvl0 -> cyan -> green -> yellow -> red)
static Vec3 mip_level_heatmap(float lvl) {
    float t = clampf(lvl / 6.0f, 0.0f, 1.0f);
    if (t < 0.25f) return vlerp(Vec3(0.05f, 0.15f, 0.85f), Vec3(0.05f, 0.80f, 0.90f), t * 4.0f);
    if (t < 0.50f) return vlerp(Vec3(0.05f, 0.80f, 0.90f), Vec3(0.10f, 0.85f, 0.20f), (t - 0.25f) * 4.0f);
    if (t < 0.75f) return vlerp(Vec3(0.10f, 0.85f, 0.20f), Vec3(0.95f, 0.85f, 0.05f), (t - 0.50f) * 4.0f);
    return vlerp(Vec3(0.95f, 0.85f, 0.05f), Vec3(0.95f, 0.10f, 0.05f), (t - 0.75f) * 4.0f);
}

Vec3 PathTracer::estimate_direct_surface(const Scene& scene, const SurfaceInteraction& si,
                                         const Material& mat, const BSDFEvalContext& ctx,
                                         float ray_time, const RenderConfig& cfg, RNG& rng, BVHStats& stats) {
    Vec3 Ld(0.0f);

    // 1) Delta Point Lights (Task B06): always evaluated directly (cannot be hit by BSDF rays)
    for (const auto& pl : scene.point_lights) {
        LightSample ls = pl.sample(si.p);
        if (!ls.valid()) continue;
        float ndotl = std::abs(dot(si.ns, ls.wi));
        if (ndotl < 1e-6f) continue;

        Vec3 f = bsdf_eval(mat, si, ls.wi, ctx, rng);
        if (f.is_zero()) continue;

        Ray shadow_ray(si.offset_origin(ls.wi), ls.wi, 1e-4f, ls.dist - 2e-4f, ray_time);
        Vec3 Tr = scene.visibility_transmittance(shadow_ray, cfg.enable_alpha_test, cfg.enable_volumes, rng, &stats);
        if (!Tr.is_zero()) {
            Ld += f * ls.Li * Tr * (ndotl / ls.pdf);
        }
    }

    // 2) Non-Delta Lights (Area Lights + HDR Environment Map) with Multiple Importance Sampling (Task A3)
    int n_area = static_cast<int>(scene.area_lights.size());
    int n_non_delta = n_area + (scene.has_envmap ? 1 : 0);
    if (n_non_delta == 0) return Ld;

    auto eval_one_light = [&](int idx, float pick_prob) {
        LightSample ls;
        bool is_env = (idx == n_area);
        if (is_env) {
            ls = scene.envmap.sample(rng, cfg.env_sampling);
        } else {
            ls = scene.area_lights[idx].sample(si.p, scene.meshes, rng);
        }
        if (!ls.valid()) return;

        float light_pdf = ls.pdf * pick_prob;
        Vec3 f = bsdf_eval(mat, si, ls.wi, ctx, rng);
        float ndotl = std::abs(dot(si.ns, ls.wi));
        if (!f.is_zero() && ndotl > 1e-6f && light_pdf > 1e-10f) {
            float t_max = is_env ? INF : (ls.dist - 3e-4f);
            Ray shadow_ray(si.offset_origin(ls.wi), ls.wi, 1e-4f, t_max, ray_time);
            Vec3 Tr = scene.visibility_transmittance(shadow_ray, cfg.enable_alpha_test, cfg.enable_volumes, rng, &stats);
            if (!Tr.is_zero()) {
                float w = 1.0f;
                if (cfg.integrator == IntegratorMode::MIS) {
                    float b_pdf = bsdf_pdf(mat, si, ls.wi, ctx);
                    w = mis_weight(1, light_pdf, 1, b_pdf, cfg.mis_heuristic);
                }
                Ld += f * ls.Li * Tr * (ndotl * w / light_pdf);
            }
        }
    };

    // Deterministic all-light NEE when <= 4 lights (eliminates light-selection variance, 100% unbiased!)
    if (n_non_delta <= 4) {
        for (int idx = 0; idx < n_non_delta; ++idx) {
            eval_one_light(idx, 1.0f);
        }
    } else {
        int pick = std::min(n_non_delta - 1, static_cast<int>(rng.next_float() * n_non_delta));
        eval_one_light(pick, 1.0f / static_cast<float>(n_non_delta));
    }

    return Ld;
}

Vec3 PathTracer::estimate_direct_medium(const Scene& scene, const Vec3& p, const Vec3& dir_in,
                                        const Medium& med, float ray_time, const RenderConfig& cfg,
                                        RNG& rng, BVHStats& stats) {
    Vec3 Ld(0.0f);

    // 1) Point Lights
    for (const auto& pl : scene.point_lights) {
        LightSample ls = pl.sample(p);
        if (!ls.valid()) continue;
        float phase = hg_eval(dot(dir_in, ls.wi), med.g);
        if (phase <= 1e-8f) continue;
        Ray shadow_ray(p, ls.wi, 1e-4f, ls.dist - 2e-4f, ray_time);
        Vec3 Tr = scene.visibility_transmittance(shadow_ray, cfg.enable_alpha_test, cfg.enable_volumes, rng, &stats);
        if (!Tr.is_zero()) {
            Ld += ls.Li * Tr * (phase / ls.pdf);
        }
    }

    // 2) Area Lights + HDR EnvMap
    int n_area = static_cast<int>(scene.area_lights.size());
    int n_non_delta = n_area + (scene.has_envmap ? 1 : 0);
    if (n_non_delta == 0) return Ld;

    auto eval_one_light_med = [&](int idx, float pick_prob) {
        LightSample ls;
        bool is_env = (idx == n_area);
        if (is_env) {
            ls = scene.envmap.sample(rng, cfg.env_sampling);
        } else {
            ls = scene.area_lights[idx].sample(p, scene.meshes, rng);
        }
        if (!ls.valid()) return;

        float light_pdf = ls.pdf * pick_prob;
        float phase = hg_eval(dot(dir_in, ls.wi), med.g);
        if (phase > 1e-8f && light_pdf > 1e-10f) {
            float t_max = is_env ? INF : (ls.dist - 3e-4f);
            Ray shadow_ray(p, ls.wi, 1e-4f, t_max, ray_time);
            Vec3 Tr = scene.visibility_transmittance(shadow_ray, cfg.enable_alpha_test, cfg.enable_volumes, rng, &stats);
            if (!Tr.is_zero()) {
                float w = 1.0f;
                if (cfg.integrator == IntegratorMode::MIS) {
                    w = mis_weight(1, light_pdf, 1, phase, cfg.mis_heuristic);
                }
                Ld += ls.Li * Tr * (phase * w / light_pdf);
            }
        }
    };

    if (n_non_delta <= 4) {
        for (int idx = 0; idx < n_non_delta; ++idx) {
            eval_one_light_med(idx, 1.0f);
        }
    } else {
        int pick = std::min(n_non_delta - 1, static_cast<int>(rng.next_float() * n_non_delta));
        eval_one_light_med(pick, 1.0f / static_cast<float>(n_non_delta));
    }

    return Ld;
}

static inline void add_radiance(Vec3& L_direct, Vec3& L_indirect,
                                const Vec3& contrib, bool is_indirect) {
    if (!contrib.is_finite() || contrib.is_zero()) return;
    if (is_indirect) L_indirect += contrib;
    else             L_direct   += contrib;
}

Vec3 PathTracer::trace_path(const Scene& scene, RayDifferential ray,
                            const RenderConfig& cfg, RNG& rng, BVHStats& stats,
                            PrimarySampleInfo* primary_info) {
    Vec3 L_direct(0.0f);
    Vec3 L_indirect(0.0f);
    Vec3 beta(1.0f);
    float eta_scale = 1.0f; // PBRT-v4 §14.4.1 radiance-scaling compensation for Russian Roulette!
    bool specular_bounce = true;
    bool has_non_specular = false;
    bool skip_caustic_light_hit = false;
    float prev_bsdf_pdf = 1.0f;
    Vec3 prev_p = ray.o;

    int n_area = static_cast<int>(scene.area_lights.size());
    int n_non_delta = n_area + (scene.has_envmap ? 1 : 0);
    float light_pick_prob = n_non_delta > 0
        ? ((n_non_delta <= 4) ? 1.0f : (1.0f / static_cast<float>(n_non_delta)))
        : 0.0f;

    BSDFEvalContext ctx;
    ctx.textures = &scene.textures;
    ctx.tex_filter = cfg.tex_filter;
    ctx.enable_dispersion = cfg.enable_dispersion;

    for (int depth = 0; depth < cfg.max_depth; ++depth) {
        ctx.min_roughness = (cfg.regularize_roughness && has_non_specular) ? 0.32f : 0.0f;

        SurfaceInteraction si;
        bool hit = scene.intersect(ray, si, cfg.enable_alpha_test, &stats);
        float hit_t = hit ? si.t : INF;

        // --- Volumetric Media Participation (Optional Tasks B5, B6, B7) ---
        if (cfg.enable_volumes && !scene.media.empty()) {
            bool any_scatter = false;
            int scatter_med_idx = -1;
            float nearest_scatter_t = hit_t;
            MediumSample chosen_ms;

            for (int mi = 0; mi < static_cast<int>(scene.media.size()); ++mi) {
                MediumSample ms = scene.media[mi].sample(ray, nearest_scatter_t, rng);
                if (!ms.emission.is_zero()) {
                    add_radiance(L_direct, L_indirect, beta * ms.emission, has_non_specular);
                }
                if (ms.scattered) {
                    float st = (ms.p - ray.o).length();
                    if (st < nearest_scatter_t) {
                        nearest_scatter_t = st;
                        scatter_med_idx = mi;
                        chosen_ms = ms;
                        any_scatter = true;
                    }
                } else {
                    beta *= ms.weight;
                }
            }

            if (any_scatter) {
                const Medium& med = scene.media[scatter_med_idx];
                beta *= chosen_ms.weight;
                if (beta.max_component() < 1e-6f) break;

                // Direct lighting (NEE) from volume scatter event
                if (cfg.integrator != IntegratorMode::BSDFOnly) {
                    Vec3 Ld_med = beta * estimate_direct_medium(scene, chosen_ms.p, ray.d, med, ray.time, cfg, rng, stats);
                    add_radiance(L_direct, L_indirect, Ld_med, has_non_specular);
                }

                // Sample Henyey-Greenstein phase function for next ray direction
                float phase_pdf = 0.0f;
                Vec3 next_dir = hg_sample(ray.d, med.g, rng.next_2d(), phase_pdf);
                prev_p = chosen_ms.p;
                prev_bsdf_pdf = phase_pdf;
                specular_bounce = false;
                has_non_specular = true;
                skip_caustic_light_hit = false;

                ray = RayDifferential(Ray(chosen_ms.p, next_dir, 1e-4f, INF, ray.time, ray.wavelength));

                if (cfg.enable_rr && depth >= cfg.rr_start_depth) {
                    float rr_val = (beta * eta_scale).max_component();
                    if (rr_val < 1.0f) {
                        float q = clampf(rr_val, 0.20f, 0.95f);
                        if (rng.next_float() >= q) break;
                        beta /= q;
                    }
                }
                continue;
            }

            if (beta.max_component() < 1e-6f) break;
        }

        // --- Ray Escaped Scene -> Evaluate HDR Environment Map (Task A2) ---
        if (!hit) {
            if (!skip_caustic_light_hit) {
                if (scene.has_envmap) {
                    Vec3 Le = scene.envmap.eval(ray.d);
                    if (!Le.is_zero()) {
                        if (depth == 0 || specular_bounce || cfg.integrator == IntegratorMode::BSDFOnly) {
                            add_radiance(L_direct, L_indirect, beta * Le, has_non_specular);
                        } else if (cfg.integrator == IntegratorMode::MIS) {
                            float env_pdf = scene.envmap.pdf_li(ray.d, cfg.env_sampling) * light_pick_prob;
                            float w = mis_weight(1, prev_bsdf_pdf, 1, env_pdf, cfg.mis_heuristic);
                            add_radiance(L_direct, L_indirect, beta * Le * w, has_non_specular);
                        }
                    }
                } else if (depth == 0 || specular_bounce) {
                    add_radiance(L_direct, L_indirect, beta * scene.background_color, has_non_specular);
                }
            }
            break;
        }

        // Compute screen-space UV ray differentials for Adaptive Mipmapping (Task A4)
        si.compute_differentials(ray);

        const Material& mat = scene.materials[std::clamp(si.mat_id, 0, static_cast<int>(scene.materials.size()) - 1)];

        // Diagnostic Mode for Task A4: Mipmap level false-color visualization on primary hit
        if (cfg.visualize_mipmap && depth == 0) {
            if (mat.albedo_tex >= 0) {
                float lvl = scene.textures[mat.albedo_tex].eval_mip_level(
                    si.dudx, si.dvdx, si.dudy, si.dvdy, cfg.tex_filter);
                return mip_level_heatmap(lvl);
            }
            return Vec3(0.08f);
        }

        // Apply independent Normal Mapping (Task B3) and Height/Bump Mapping (Task B4)
        if (cfg.enable_normal_map && mat.normal_tex >= 0) {
            apply_normal_map(si, scene.textures[mat.normal_tex], mat.normal_strength);
        }
        if (cfg.enable_bump_map && mat.bump_tex >= 0) {
            apply_bump_map(si, scene.textures[mat.bump_tex], mat.bump_scale);
        }

        // Capture primary G-buffer features for optional edge-preserving À-Trous denoising
        if (primary_info && depth == 0) {
            primary_info->normal = si.ns;
            primary_info->depth = si.t;
            bool is_emissive = (mat.type == MaterialType::Emissive || si.area_light_id >= 0 || !mat.emission.is_zero());
            bool is_gloss_delta = (is_material_delta(mat) || (mat.type == MaterialType::Conductor && mat.roughness < 0.15f));
            if (is_emissive) {
                primary_info->surf_cls = 1;
                primary_info->albedo = Vec3(1.0f);
            } else if (is_gloss_delta) {
                primary_info->surf_cls = 2;
                primary_info->albedo = Vec3(1.0f);
            } else {
                primary_info->surf_cls = 0;
                primary_info->albedo = eval_material_albedo(mat, si, ctx);
            }
        }

        // --- Hit Area Light Emitter ---
        if (si.area_light_id >= 0) {
            if (!skip_caustic_light_hit) {
                const AreaLight& al = scene.area_lights[si.area_light_id];
                Vec3 Le = al.eval_emission(si.ng, si.wo);
                if (!Le.is_zero()) {
                    if (depth == 0 || specular_bounce || cfg.integrator == IntegratorMode::BSDFOnly) {
                        add_radiance(L_direct, L_indirect, beta * Le, has_non_specular);
                    } else if (cfg.integrator == IntegratorMode::MIS) {
                        float l_pdf = al.pdf_li(prev_p, si.p, si.ng) * light_pick_prob;
                        float w = mis_weight(1, prev_bsdf_pdf, 1, l_pdf, cfg.mis_heuristic);
                        add_radiance(L_direct, L_indirect, beta * Le * w, has_non_specular);
                    }
                }
            }
            if (mat.type == MaterialType::Emissive) break;
        } else if (!mat.emission.is_zero()) {
            if (!skip_caustic_light_hit) {
                add_radiance(L_direct, L_indirect, beta * mat.emission, has_non_specular);
            }
            if (mat.type == MaterialType::Emissive) break;
        }

        // --- Delayed Hero-Wavelength Activation for Chromatic Dispersion (Optional Task A5) ---
        if (cfg.enable_dispersion && mat.dispersion.model != DispersionModel::None && ray.wavelength <= 0.0f) {
            float lambda = LAMBDA_MIN + (LAMBDA_MAX - LAMBDA_MIN) * rng.next_float();
            ray.wavelength = lambda;
            beta *= wavelength_to_rgb_weight(lambda);
        }
        ctx.wavelength = ray.wavelength;

        bool delta_mat = is_material_delta(mat, ctx.min_roughness);

        // --- Direct Lighting (Next-Event Estimation + MIS) ---
        if (!delta_mat && cfg.integrator != IntegratorMode::BSDFOnly) {
            Vec3 Ld = beta * estimate_direct_surface(scene, si, mat, ctx, ray.time, cfg, rng, stats);
            add_radiance(L_direct, L_indirect, Ld, has_non_specular);
        }

        // --- Sample BSDF for Next Bounce ---
        BSDFSample bs = bsdf_sample(mat, si, ctx, rng);
        if (!bs.valid()) break;

        if (bs.is_delta) {
            beta *= bs.f / bs.pdf;
            if (bs.is_transmission && bs.eta != 1.0f) {
                eta_scale /= (bs.eta * bs.eta);
            }
            specular_bounce = true;
            prev_bsdf_pdf = 1.0f;
            // Avoid double-counting & SDS caustic fireflies when transmitting through
            // shadow_transparent glass/water AFTER a diffuse bounce (NEE already handled it!)
            if (has_non_specular && mat.shadow_transparent && bs.is_transmission) {
                skip_caustic_light_hit = true;
            }
        } else {
            float ndotwi = std::abs(dot(si.ns, bs.wi));
            beta *= bs.f * (ndotwi / bs.pdf);
            specular_bounce = false;
            has_non_specular = true;
            skip_caustic_light_hit = false;
            prev_bsdf_pdf = bs.pdf;
        }

        if (!beta.is_finite() || beta.max_component() < 1e-6f) break;

        // Spawn next ray (propagating time & hero wavelength!)
        Vec3 next_o = si.offset_origin(bs.wi);
        RayDifferential next_ray(Ray(next_o, bs.wi, 1e-4f, INF, ray.time, ray.wavelength));

        // Propagate ray differentials across mirror reflections (Igehy 1999) for sharp reflection mipmapping
        if (ray.has_differentials && (bs.flags & BXDF_SPECULAR) && (bs.flags & BXDF_REFLECTION)) {
            next_ray.has_differentials = true;
            next_ray.rx_o = next_o;
            next_ray.ry_o = next_o;
            next_ray.rx_d = normalize(reflect(-ray.rx_d, si.ns));
            next_ray.ry_d = normalize(reflect(-ray.ry_d, si.ns));
        }

        prev_p = si.p;
        ray = next_ray;

        // --- Russian Roulette Path Termination (Basic Task B01, with PBRT-v4 etaScale!) ---
        if (cfg.enable_rr && depth >= cfg.rr_start_depth) {
            float rr_val = (beta * eta_scale).max_component();
            if (rr_val < 1.0f) {
                float q = clampf(rr_val, 0.20f, 0.95f);
                if (rng.next_float() >= q) break;
                beta /= q;
            }
        }
    }

    // Clamp total post-diffuse indirect bounce radiance separately from direct/specular light
    if (cfg.indirect_clamp > 0.0f) {
        float lum_ind = L_indirect.luminance();
        if (lum_ind > cfg.indirect_clamp) {
            L_indirect *= (cfg.indirect_clamp / lum_ind);
        }
    }
    Vec3 L = L_direct + L_indirect;

    if (!L.is_finite()) return Vec3(0.0f);
    if (cfg.firefly_clamp > 0.0f) {
        float lum = L.luminance();
        if (lum > cfg.firefly_clamp) L *= (cfg.firefly_clamp / lum);
    }
    return vmax(L, Vec3(0.0f));
}

RenderStats PathTracer::render(const Scene& scene, const RenderConfig& cfg, Image& out_image) {
    out_image = Image(cfg.width, cfg.height, Vec3(0.0f));
    Camera cam = scene.camera;
    cam.set_resolution(cfg.width, cfg.height);

    int num_threads = cfg.threads > 0 ? cfg.threads : omp_get_max_threads();
    omp_set_num_threads(num_threads);

    auto t0 = std::chrono::steady_clock::now();

    uint64_t total_nodes = 0, total_aabb = 0, total_prims = 0, total_rays = 0;

    GBuffer gbuf;
    if (cfg.denoise) gbuf.resize(cfg.width, cfg.height);

    #pragma omp parallel reduction(+:total_nodes, total_aabb, total_prims, total_rays)
    {
        BVHStats local_stats;
        #pragma omp for schedule(dynamic, 4)
        for (int y = 0; y < cfg.height; ++y) {
            for (int x = 0; x < cfg.width; ++x) {
                Vec3 accum_L(0.0f);
                float accum_w = 0.0f;

                // Per-pixel Cranley-Patterson random shift vector for 14-dim Halton QMC
                float qmc_shifts[16];
                uint64_t pix_seed = splitmix64(cfg.seed ^ ((static_cast<uint64_t>(y) << 32) | static_cast<uint64_t>(x)));
                RNG shift_rng(pix_seed, pix_seed ^ 0x9e3779b97f4a7c15ULL);
                for (int d = 0; d < 16; ++d) qmc_shifts[d] = shift_rng.next_float();

                // Optional primary G-buffer & Welford online sample variance (for --denoise)
                Vec3 accum_alb(0.0f), accum_norm(0.0f);
                float accum_depth = 0.0f;
                int cls_votes[3] = {0, 0, 0};
                double welford_mean = 0.0, welford_m2 = 0.0;

                for (int s = 0; s < cfg.spp; ++s) {
                    uint64_t stream = (static_cast<uint64_t>(y) * cfg.width + x) * 1000003ULL + s;
                    RNG rng(splitmix64(cfg.seed ^ stream), splitmix64(stream + 17));
                    if (cfg.aa_mode == AAMode::StratifiedHalton) {
                        rng.enable_qmc(static_cast<uint64_t>(s) + 1ULL, qmc_shifts, 2);
                    }

                    float fw = 1.0f;
                    RayDifferential rd = cam.generate_ray(
                        x, y, static_cast<uint64_t>(s),
                        cfg.aa_mode, cfg.pixel_filter,
                        cfg.enable_dof, cfg.enable_motion_blur,
                        rng, fw
                    );

                    PrimarySampleInfo pinfo;
                    Vec3 sample_L = trace_path(scene, rd, cfg, rng, local_stats, cfg.denoise ? &pinfo : nullptr);
                    accum_L += sample_L * fw;
                    accum_w += fw;

                    if (cfg.denoise) {
                        accum_alb += pinfo.albedo * fw;
                        accum_norm += pinfo.normal * fw;
                        accum_depth += pinfo.depth * fw;
                        cls_votes[std::min<uint8_t>(2, pinfo.surf_cls)]++;

                        double lum = static_cast<double>(sample_L.luminance());
                        double delta = lum - welford_mean;
                        welford_mean += delta / static_cast<double>(s + 1);
                        double delta2 = lum - welford_mean;
                        welford_m2 += delta * delta2;
                    }
                }

                float inv_w = (accum_w > 0.0f) ? (1.0f / accum_w) : 0.0f;
                out_image.at(x, y) = accum_L * inv_w;

                if (cfg.denoise) {
                    size_t idx = static_cast<size_t>(y) * cfg.width + x;
                    gbuf.albedo[idx] = accum_alb * inv_w;
                    Vec3 n_avg = accum_norm * inv_w;
                    gbuf.normal[idx] = (n_avg.length_sq() > 1e-8f) ? normalize(n_avg) : Vec3(0.0f);
                    gbuf.depth[idx] = accum_depth * inv_w;
                    uint8_t maj_cls = 0;
                    if (cls_votes[1] >= cls_votes[0] && cls_votes[1] >= cls_votes[2]) maj_cls = 1;
                    else if (cls_votes[2] >= cls_votes[0] && cls_votes[2] >= cls_votes[1]) maj_cls = 2;
                    gbuf.surf_cls[idx] = maj_cls;
                    // Exact variance of the pixel mean: Var(L_bar) = sample_var / N
                    double sample_var = (cfg.spp > 1) ? (welford_m2 / static_cast<double>(cfg.spp - 1)) : 0.0;
                    gbuf.mean_var[idx] = static_cast<float>(sample_var / std::max(1, cfg.spp));
                }
            }
        }
        total_nodes += local_stats.node_visits;
        total_aabb  += local_stats.aabb_tests;
        total_prims += local_stats.prim_tests;
        total_rays  += local_stats.rays_traced;
    }

    if (cfg.denoise) {
        denoise_atrous_gbuffer(out_image, gbuf, cfg.denoise_passes, cfg.denoise_phi);
    }

    auto t1 = std::chrono::steady_clock::now();
    RenderStats rs;
    rs.render_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    rs.bvh_stats.node_visits = total_nodes;
    rs.bvh_stats.aabb_tests  = total_aabb;
    rs.bvh_stats.prim_tests  = total_prims;
    rs.bvh_stats.rays_traced = total_rays;
    rs.total_paths = static_cast<uint64_t>(cfg.width) * cfg.height * cfg.spp;
    return rs;
}

} // namespace pt
