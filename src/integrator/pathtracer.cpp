#include "integrator/pathtracer.h"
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

    // Pick one non-delta light uniformly (selection probability = 1 / n_non_delta)
    int pick = std::min(n_non_delta - 1, static_cast<int>(rng.next_float() * n_non_delta));
    float pick_prob = 1.0f / static_cast<float>(n_non_delta);

    LightSample ls;
    bool is_env = (pick == n_area);
    if (is_env) {
        ls = scene.envmap.sample(rng, cfg.env_sampling);
    } else {
        ls = scene.area_lights[pick].sample(si.p, scene.meshes, rng);
    }

    if (ls.valid()) {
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

    int pick = std::min(n_non_delta - 1, static_cast<int>(rng.next_float() * n_non_delta));
    float pick_prob = 1.0f / static_cast<float>(n_non_delta);

    LightSample ls;
    bool is_env = (pick == n_area);
    if (is_env) {
        ls = scene.envmap.sample(rng, cfg.env_sampling);
    } else {
        ls = scene.area_lights[pick].sample(p, scene.meshes, rng);
    }

    if (ls.valid()) {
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
    }

    return Ld;
}

Vec3 PathTracer::trace_path(const Scene& scene, RayDifferential ray,
                            const RenderConfig& cfg, RNG& rng, BVHStats& stats) {
    Vec3 L(0.0f);
    Vec3 beta(1.0f);
    bool specular_bounce = true;
    float prev_bsdf_pdf = 1.0f;
    Vec3 prev_p = ray.o;

    int n_area = static_cast<int>(scene.area_lights.size());
    int n_non_delta = n_area + (scene.has_envmap ? 1 : 0);
    float light_pick_prob = n_non_delta > 0 ? (1.0f / static_cast<float>(n_non_delta)) : 0.0f;

    BSDFEvalContext ctx;
    ctx.textures = &scene.textures;
    ctx.tex_filter = cfg.tex_filter;
    ctx.enable_dispersion = cfg.enable_dispersion;

    for (int depth = 0; depth < cfg.max_depth; ++depth) {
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
                    L += beta * ms.emission;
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
                    L += beta * estimate_direct_medium(scene, chosen_ms.p, ray.d, med, ray.time, cfg, rng, stats);
                }

                // Sample Henyey-Greenstein phase function for next ray direction
                float phase_pdf = 0.0f;
                Vec3 next_dir = hg_sample(ray.d, med.g, rng.next_2d(), phase_pdf);
                prev_p = chosen_ms.p;
                prev_bsdf_pdf = phase_pdf;
                specular_bounce = false;

                ray = RayDifferential(Ray(chosen_ms.p, next_dir, 1e-4f, INF, ray.time, ray.wavelength));

                if (cfg.enable_rr && depth >= cfg.rr_start_depth) {
                    float q = clampf(beta.max_component(), 0.05f, 0.95f);
                    if (rng.next_float() >= q) break;
                    beta /= q;
                }
                continue;
            }

            if (beta.max_component() < 1e-6f) break;
        }

        // --- Ray Escaped Scene -> Evaluate HDR Environment Map (Task A2) ---
        if (!hit) {
            if (scene.has_envmap) {
                Vec3 Le = scene.envmap.eval(ray.d);
                if (!Le.is_zero()) {
                    if (depth == 0 || specular_bounce || cfg.integrator == IntegratorMode::BSDFOnly) {
                        L += beta * Le;
                    } else if (cfg.integrator == IntegratorMode::MIS) {
                        float env_pdf = scene.envmap.pdf_li(ray.d, cfg.env_sampling) * light_pick_prob;
                        float w = mis_weight(1, prev_bsdf_pdf, 1, env_pdf, cfg.mis_heuristic);
                        L += beta * Le * w;
                    }
                }
            } else if (depth == 0 || specular_bounce) {
                L += beta * scene.background_color;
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

        // --- Hit Area Light Emitter ---
        if (si.area_light_id >= 0) {
            const AreaLight& al = scene.area_lights[si.area_light_id];
            Vec3 Le = al.eval_emission(si.ng, si.wo);
            if (!Le.is_zero()) {
                if (depth == 0 || specular_bounce || cfg.integrator == IntegratorMode::BSDFOnly) {
                    L += beta * Le;
                } else if (cfg.integrator == IntegratorMode::MIS) {
                    float l_pdf = al.pdf_li(prev_p, si.p, si.ng) * light_pick_prob;
                    float w = mis_weight(1, prev_bsdf_pdf, 1, l_pdf, cfg.mis_heuristic);
                    L += beta * Le * w;
                }
            }
            if (mat.type == MaterialType::Emissive) break;
        } else if (!mat.emission.is_zero()) {
            L += beta * mat.emission;
            if (mat.type == MaterialType::Emissive) break;
        }

        // --- Delayed Hero-Wavelength Activation for Chromatic Dispersion (Optional Task A5) ---
        if (cfg.enable_dispersion && mat.dispersion.model != DispersionModel::None && ray.wavelength <= 0.0f) {
            float lambda = LAMBDA_MIN + (LAMBDA_MAX - LAMBDA_MIN) * rng.next_float();
            ray.wavelength = lambda;
            beta *= wavelength_to_rgb_weight(lambda);
        }
        ctx.wavelength = ray.wavelength;

        bool delta_mat = is_material_delta(mat);

        // --- Direct Lighting (Next-Event Estimation + MIS) ---
        if (!delta_mat && cfg.integrator != IntegratorMode::BSDFOnly) {
            L += beta * estimate_direct_surface(scene, si, mat, ctx, ray.time, cfg, rng, stats);
        }

        // --- Sample BSDF for Next Bounce ---
        BSDFSample bs = bsdf_sample(mat, si, ctx, rng);
        if (!bs.valid()) break;

        if (bs.is_delta) {
            beta *= bs.f / bs.pdf;
            specular_bounce = true;
            prev_bsdf_pdf = 1.0f;
        } else {
            float ndotwi = std::abs(dot(si.ns, bs.wi));
            beta *= bs.f * (ndotwi / bs.pdf);
            specular_bounce = false;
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

        // --- Russian Roulette Path Termination (Basic Task B01) ---
        if (cfg.enable_rr && depth >= cfg.rr_start_depth) {
            float q = clampf(beta.max_component(), 0.05f, 0.95f);
            if (rng.next_float() >= q) break;
            beta /= q;
        }
    }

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

    #pragma omp parallel reduction(+:total_nodes, total_aabb, total_prims, total_rays)
    {
        BVHStats local_stats;
        #pragma omp for schedule(dynamic, 4)
        for (int y = 0; y < cfg.height; ++y) {
            for (int x = 0; x < cfg.width; ++x) {
                Vec3 accum_L(0.0f);
                float accum_w = 0.0f;

                for (int s = 0; s < cfg.spp; ++s) {
                    uint64_t stream = (static_cast<uint64_t>(y) * cfg.width + x) * 1000003ULL + s;
                    RNG rng(splitmix64(cfg.seed ^ stream), splitmix64(stream + 17));

                    float fw = 1.0f;
                    RayDifferential rd = cam.generate_ray(
                        x, y, static_cast<uint64_t>(s),
                        cfg.aa_mode, cfg.pixel_filter,
                        cfg.enable_dof, cfg.enable_motion_blur,
                        rng, fw
                    );

                    Vec3 sample_L = trace_path(scene, rd, cfg, rng, local_stats);
                    accum_L += sample_L * fw;
                    accum_w += fw;
                }

                out_image.at(x, y) = (accum_w > 0.0f) ? (accum_L / accum_w) : Vec3(0.0f);
            }
        }
        total_nodes += local_stats.node_visits;
        total_aabb  += local_stats.aabb_tests;
        total_prims += local_stats.prim_tests;
        total_rays  += local_stats.rays_traced;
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
