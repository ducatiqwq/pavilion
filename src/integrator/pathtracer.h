#pragma once

#include "core/image.h"
#include "scene/scene.h"
#include <cstdint>

namespace pt {

enum class IntegratorMode {
    BSDFOnly = 0, // Pure BSDF path tracing (no NEE)
    NEEOnly = 1,  // Direct light sampling only (no BSDF hit on non-delta lights)
    MIS = 2       // Optional Task A3: Multiple Importance Sampling (NEE + BSDF)
};

enum class MISHeuristic {
    Power = 0,    // Veach power heuristic (beta = 2)
    Balance = 1   // Veach balance heuristic (beta = 1)
};

struct RenderConfig {
    int width = 800;
    int height = 600;
    int spp = 64;
    int max_depth = 10;
    int rr_start_depth = 3;
    bool enable_rr = true;
    uint64_t seed = 42;
    int threads = 0; // 0 = auto (OpenMP max threads)

    BVHSplitMethod bvh_method = BVHSplitMethod::SAH;
    IntegratorMode integrator = IntegratorMode::MIS;
    MISHeuristic mis_heuristic = MISHeuristic::Power;
    EnvSamplingMode env_sampling = EnvSamplingMode::Importance;

    AAMode aa_mode = AAMode::StratifiedHalton;
    PixelFilterMode pixel_filter = PixelFilterMode::Gaussian;
    TextureFilterMode tex_filter = TextureFilterMode::EWA;
    bool visualize_mipmap = false;

    bool enable_dof = true;
    bool enable_motion_blur = true;
    bool enable_alpha_test = true;
    bool enable_normal_map = true;
    bool enable_bump_map = true;
    bool enable_dispersion = true;
    bool enable_volumes = true;

    float exposure = 1.0f;
    ToneMapMode tonemap = ToneMapMode::ACES;
    float firefly_clamp = 0.0f;       // 0 = disabled (strictly unbiased!)
    float indirect_clamp = 0.0f;      // 0 = disabled; clamps only post-diffuse indirect bounces
    bool regularize_roughness = false; // Kaplanyan 2013 / PBRT-v4 path roughness regularization
    bool denoise = false;             // Pure-C++17 G-Buffer Albedo-Demodulated À-Trous denoiser
    int denoise_passes = 3;
    float denoise_phi = 2.8f;
};

struct RenderStats {
    double render_ms = 0.0;
    BVHStats bvh_stats;
    uint64_t total_paths = 0;
};

struct PrimarySampleInfo {
    Vec3 albedo = Vec3(1.0f);
    Vec3 normal = Vec3(0.0f);
    float depth = 1e4f;
    uint8_t surf_cls = 1; // 0 = diffuse/rough, 1 = sky/emissive, 2 = glass/water/mirror/chrome
};

class PathTracer {
public:
    static RenderStats render(const Scene& scene, const RenderConfig& cfg, Image& out_image);

private:
    static Vec3 trace_path(const Scene& scene, RayDifferential ray,
                           const RenderConfig& cfg, RNG& rng, BVHStats& stats,
                           PrimarySampleInfo* primary_info = nullptr);

    static Vec3 estimate_direct_surface(const Scene& scene, const SurfaceInteraction& si,
                                        const Material& mat, const BSDFEvalContext& ctx,
                                        float ray_time, const RenderConfig& cfg, RNG& rng, BVHStats& stats);

    static Vec3 estimate_direct_medium(const Scene& scene, const Vec3& p, const Vec3& dir_in,
                                       const Medium& med, float ray_time, const RenderConfig& cfg,
                                       RNG& rng, BVHStats& stats);

    static float mis_weight(int nf, float pdf_f, int ng, float pdf_g, MISHeuristic h) {
        return (h == MISHeuristic::Power)
            ? power_heuristic(nf, pdf_f, ng, pdf_g)
            : balance_heuristic(nf, pdf_f, ng, pdf_g);
    }
};

} // namespace pt
