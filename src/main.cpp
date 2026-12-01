#include "integrator/pathtracer.h"
#include "material/layered.h"
#include "scene/test_scenes.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>

using namespace pt;

// Verification 1 (Tasks B04 & A1): Hit-consistency + Build/Traversal Speedup of Median vs SAH BVH
static void run_bvh_benchmark(const std::string& scene_name, const SceneBuildParams& sp, int num_rays) {
    Scene scene;
    if (!build_named_scene(scene_name, scene, sp)) return;

    std::cout << "\n=== BVH Verification & Benchmark on [" << scene_name << "] ===\n";
    std::cout << "Unique triangles: " << scene.total_triangle_count()
              << " | Instanced triangles: " << scene.total_instanced_triangle_count()
              << " | Spheres: " << scene.spheres.size()
              << " | Instances: " << scene.instances.size() << "\n";

    // Build Median BVH
    BVHBuildMetrics m_med = scene.build_bvh(BVHSplitMethod::Median);
    // Generate deterministic camera ray batch
    int w = 400, h = std::max(1, num_rays / 400);
    Camera cam = scene.camera;
    cam.set_resolution(w, h);
    std::vector<Ray> rays;
    rays.reserve(static_cast<size_t>(w) * h);
    RNG rng(12345);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float fw;
            rays.push_back(cam.generate_ray(x, y, 0, AAMode::Jittered, PixelFilterMode::Box, false, false, rng, fw));
        }
    }

    // Trace batch with Median BVH
    std::vector<float> t_med(rays.size(), -1.0f);
    BVHStats st_med;
    auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < rays.size(); ++i) {
        SurfaceInteraction si;
        if (scene.intersect(rays[i], si, true, &st_med)) t_med[i] = si.t;
    }
    auto t1 = std::chrono::steady_clock::now();
    double ms_med = std::chrono::duration<double, std::milli>(t1 - t0).count();

    // Optional brute-force check if primitive count is modest (<= 5000)
    int bf_mismatches = -1;
    if (scene.total_instanced_triangle_count() + scene.spheres.size() <= 5000) {
        bf_mismatches = 0;
        int check_n = std::min<int>(2000, static_cast<int>(rays.size()));
        for (int i = 0; i < check_n; ++i) {
            SurfaceInteraction si_bf;
            bool h_bf = scene.bvh.intersect_bruteforce(rays[i], si_bf, nullptr);
            float t_b = h_bf ? si_bf.t : -1.0f;
            if ((t_b < 0) != (t_med[i] < 0) || (h_bf && std::abs(t_b - t_med[i]) > 1e-4f)) {
                bf_mismatches++;
            }
        }
    }

    // Rebuild with 16-bin SAH BVH and trace IDENTICAL ray batch!
    BVHBuildMetrics m_sah = scene.build_bvh(BVHSplitMethod::SAH);
    std::vector<float> t_sah(rays.size(), -1.0f);
    BVHStats st_sah;
    auto t2 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < rays.size(); ++i) {
        SurfaceInteraction si;
        if (scene.intersect(rays[i], si, true, &st_sah)) t_sah[i] = si.t;
    }
    auto t3 = std::chrono::steady_clock::now();
    double ms_sah = std::chrono::duration<double, std::milli>(t3 - t2).count();

    int mismatches = 0;
    for (size_t i = 0; i < rays.size(); ++i) {
        if ((t_med[i] < 0) != (t_sah[i] < 0) ||
            (t_med[i] >= 0 && std::abs(t_med[i] - t_sah[i]) > 1e-3f)) {
            mismatches++;
        }
    }

    double nr = static_cast<double>(rays.size());
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "Rays traced: " << rays.size()
              << " | Median vs SAH hit mismatches: " << mismatches;
    if (bf_mismatches >= 0) std::cout << " | BruteForce vs Median mismatches: " << bf_mismatches;
    std::cout << "\n\n";
    std::cout << "| Metric                 | Median BVH | SAH BVH (16-bin) | Speedup / Ratio |\n";
    std::cout << "|------------------------|------------|------------------|-----------------|\n";
    std::cout << "| Build time (ms)        | " << std::setw(10) << m_med.build_ms
              << " | " << std::setw(16) << m_sah.build_ms
              << " | " << std::setw(14) << (m_med.build_ms / std::max(1e-6, m_sah.build_ms)) << "x |\n";
    std::cout << "| Nodes / Leaves         | " << m_med.num_nodes << "/" << m_med.num_leaves
              << " | " << m_sah.num_nodes << "/" << m_sah.num_leaves << " | - |\n";
    std::cout << "| Max depth              | " << std::setw(10) << m_med.max_depth
              << " | " << std::setw(16) << m_sah.max_depth << " | - |\n";
    std::cout << "| Theoretical SAH cost   | " << std::setw(10) << m_med.sah_cost
              << " | " << std::setw(16) << m_sah.sah_cost
              << " | " << std::setw(14) << (m_med.sah_cost / std::max(1e-6, m_sah.sah_cost)) << "x |\n";
    std::cout << "| Node visits / ray      | " << std::setw(10) << (st_med.node_visits / nr)
              << " | " << std::setw(16) << (st_sah.node_visits / nr)
              << " | " << std::setw(14) << (double(st_med.node_visits) / std::max<uint64_t>(1, st_sah.node_visits)) << "x |\n";
    std::cout << "| AABB tests / ray       | " << std::setw(10) << (st_med.aabb_tests / nr)
              << " | " << std::setw(16) << (st_sah.aabb_tests / nr)
              << " | " << std::setw(14) << (double(st_med.aabb_tests) / std::max<uint64_t>(1, st_sah.aabb_tests)) << "x |\n";
    std::cout << "| Prim tests / ray       | " << std::setw(10) << (st_med.prim_tests / nr)
              << " | " << std::setw(16) << (st_sah.prim_tests / nr)
              << " | " << std::setw(14) << (double(st_med.prim_tests) / std::max<uint64_t>(1, st_sah.prim_tests)) << "x |\n";
    std::cout << "| Trace time (ms, 1T)    | " << std::setw(10) << ms_med
              << " | " << std::setw(16) << ms_sah
              << " | " << std::setw(14) << (ms_med / std::max(1e-6, ms_sah)) << "x |\n\n";
}

// Verification 2 (Task B6): Numerical convergence of Ratio Tracking vs Ray Marching vs Analytical ExpHeightFog
static void run_volume_convergence_check() {
    std::cout << "\n=== Inhomogeneous Volume Transmittance Convergence Check (Task B6) ===\n";
    Medium med;
    med.type = MediumType::Inhomogeneous;
    med.field = DensityFieldType::ExpHeightFog;
    med.bounded = true;
    med.bounds = AABB({-5.0f, 0.0f, -5.0f}, {5.0f, 4.0f, 5.0f});
    med.sigma_s = Vec3(1.10f);
    med.sigma_a = Vec3(0.15f);
    med.height_falloff = 0.75f;
    med.majorant_density = 1.0f;

    RNG rng(999);
    const int N_RAYS = 200;
    std::vector<Ray> rays;
    std::vector<float> exact_tr;
    for (int i = 0; i < N_RAYS; ++i) {
        Vec3 o(-4.9f, 0.2f + 3.4f * rng.next_float(), -2.0f + 4.0f * rng.next_float());
        Vec3 tgt(4.9f, 0.2f + 3.4f * rng.next_float(), -2.0f + 4.0f * rng.next_float());
        Ray r(o, normalize(tgt - o), 1e-4f, (tgt - o).length());
        rays.push_back(r);
        exact_tr.push_back(med.transmittance_analytic_exp_fog(r, r.t_max).x);
    }

    std::cout << "\n1) Unbiased Ratio Tracking vs Sample Count N (expect O(1/sqrt(N)) RMSE, ~0 signed bias):\n";
    std::cout << "| Samples N | Mean Signed Bias | RMSE vs Analytical |\n";
    std::cout << "|-----------|------------------|--------------------|\n";
    int sample_counts[] = {1, 4, 16, 64, 256, 1024};
    for (int ns : sample_counts) {
        double sum_bias = 0.0, sum_sq = 0.0;
        for (int i = 0; i < N_RAYS; ++i) {
            double acc = 0.0;
            for (int k = 0; k < ns; ++k) {
                acc += med.transmittance(rays[i], rays[i].t_max, rng).x;
            }
            double est = acc / ns;
            double err = est - exact_tr[i];
            sum_bias += err;
            sum_sq += err * err;
        }
        std::cout << "| " << std::setw(9) << ns
                  << " | " << std::setw(16) << std::fixed << std::setprecision(6) << (sum_bias / N_RAYS)
                  << " | " << std::setw(18) << std::sqrt(sum_sq / N_RAYS) << " |\n";
    }

    std::cout << "\n2) Deterministic Ray Marching vs Step Size dt (shows deterministic quadrature error):\n";
    std::cout << "| Step Size dt | Mean Signed Bias | RMSE vs Analytical |\n";
    std::cout << "|--------------|------------------|--------------------|\n";
    float dts[] = {2.0f, 1.0f, 0.5f, 0.2f, 0.05f, 0.01f};
    for (float dt : dts) {
        double sum_bias = 0.0, sum_sq = 0.0;
        for (int i = 0; i < N_RAYS; ++i) {
            double est = med.transmittance_raymarch(rays[i], rays[i].t_max, dt).x;
            double err = est - exact_tr[i];
            sum_bias += err;
            sum_sq += err * err;
        }
        std::cout << "| " << std::setw(12) << std::setprecision(3) << dt
                  << " | " << std::setw(16) << std::setprecision(6) << (sum_bias / N_RAYS)
                  << " | " << std::setw(18) << std::sqrt(sum_sq / N_RAYS) << " |\n";
    }
    std::cout << "\n";
}

// Verification 3 (Task B2): White-Furnace Energy Conservation Test for Multi-Layer BSDF
static void run_layered_furnace_test() {
    std::cout << "\n=== Multi-Layer BSDF White-Furnace Energy Conservation Check (Task B2) ===\n";
    RNG rng(7777);
    SurfaceInteraction si;
    si.ns = Vec3(0, 0, 1);
    si.ng = Vec3(0, 0, 1);

    float albedos[] = {1.0f, 0.7f, 0.5f, 0.2f};
    float angles_deg[] = {0.0f, 45.0f, 75.0f};
    const int N = 40000;

    std::cout << "| Substrate Albedo | View Angle | Sampled Hemispherical Reflectance R_h |\n";
    std::cout << "|------------------|------------|---------------------------------------|\n";
    for (float rho : albedos) {
        Material m;
        m.type = MaterialType::Layered;
        m.base_color = Vec3(rho);
        m.coat_ior = 1.5f;
        m.coat_roughness = 0.05f;
        m.coat_thickness = 0.2f;
        m.coat_absorption = Vec3(0.0f);
        m.substrate_type = LayeredSubstrateType::Diffuse;
        m.layered_max_bounces = 16;

        for (float deg : angles_deg) {
            float rad = deg_to_rad(deg);
            si.wo = Vec3(std::sin(rad), 0.0f, std::cos(rad));
            double sum = 0.0;
            for (int i = 0; i < N; ++i) {
                BSDFSample s = sample_layered_bsdf(m, si, Vec3(rho), rng);
                if (s.valid()) {
                    sum += static_cast<double>(s.f.x * std::abs(dot(s.wi, si.ns)) / s.pdf);
                }
            }
            std::cout << "| " << std::setw(16) << std::fixed << std::setprecision(2) << rho
                      << " | " << std::setw(8) << deg << " deg"
                      << " | " << std::setw(37) << std::setprecision(4) << (sum / N) << " |\n";
        }
    }
    std::cout << "\n";
}

int main(int argc, char** argv) {
    std::string scene_name = "basic_materials";
    std::string out_prefix = "results/out";
    bool save_pfm = false;
    bool custom_res = false;
    bool custom_exposure = false;
    bool custom_lens = false;
    bool custom_focal = false;
    float override_lens = 0.0f;
    float override_focal = 10.0f;
    bool verify_bvh = false;
    bool verify_volume = false;
    bool verify_furnace = false;
    int bvh_rays = 200000;

    RenderConfig cfg;
    SceneBuildParams sp;

    for (int i = 1; i < argc; ++i) {
        auto arg = [&](const char* flag) { return std::strcmp(argv[i], flag) == 0; };
        auto next_str = [&]() -> std::string { return (i + 1 < argc) ? argv[++i] : ""; };
        auto next_int = [&]() -> int { return (i + 1 < argc) ? std::stoi(argv[++i]) : 0; };
        auto next_flt = [&]() -> float { return (i + 1 < argc) ? std::stof(argv[++i]) : 0.0f; };

        if (arg("--help") || arg("-h") || arg("--list-scenes")) {
            print_available_scenes();
            return 0;
        } else if (arg("--scene")) { scene_name = next_str(); }
        else if (arg("--out")) { out_prefix = next_str(); }
        else if (arg("--save-pfm")) { save_pfm = true; }
        else if (arg("--width")) { cfg.width = next_int(); custom_res = true; }
        else if (arg("--height")) { cfg.height = next_int(); custom_res = true; }
        else if (arg("--spp")) { cfg.spp = next_int(); }
        else if (arg("--max-depth")) { cfg.max_depth = next_int(); }
        else if (arg("--rr-start")) { cfg.rr_start_depth = next_int(); }
        else if (arg("--no-rr")) { cfg.enable_rr = false; }
        else if (arg("--seed")) { cfg.seed = static_cast<uint64_t>(std::stoull(next_str())); }
        else if (arg("--threads")) { cfg.threads = next_int(); }
        else if (arg("--bvh")) {
            std::string v = next_str();
            cfg.bvh_method = (v == "median") ? BVHSplitMethod::Median : BVHSplitMethod::SAH;
        } else if (arg("--integrator")) {
            std::string v = next_str();
            if (v == "bsdf") cfg.integrator = IntegratorMode::BSDFOnly;
            else if (v == "nee") cfg.integrator = IntegratorMode::NEEOnly;
            else cfg.integrator = IntegratorMode::MIS;
        } else if (arg("--mis-heuristic")) {
            std::string v = next_str();
            cfg.mis_heuristic = (v == "balance") ? MISHeuristic::Balance : MISHeuristic::Power;
        } else if (arg("--env-sampling")) {
            std::string v = next_str();
            cfg.env_sampling = (v == "uniform") ? EnvSamplingMode::Uniform : EnvSamplingMode::Importance;
        } else if (arg("--env-proj")) { sp.env_proj = next_str(); }
        else if (arg("--aa")) {
            std::string v = next_str();
            if (v == "none") cfg.aa_mode = AAMode::None;
            else if (v == "jitter") cfg.aa_mode = AAMode::Jittered;
            else cfg.aa_mode = AAMode::StratifiedHalton;
        } else if (arg("--filter")) {
            std::string v = next_str();
            if (v == "box") cfg.pixel_filter = PixelFilterMode::Box;
            else if (v == "tent") cfg.pixel_filter = PixelFilterMode::Tent;
            else if (v == "mitchell") cfg.pixel_filter = PixelFilterMode::Mitchell;
            else cfg.pixel_filter = PixelFilterMode::Gaussian;
        } else if (arg("--tex-filter")) {
            std::string v = next_str();
            if (v == "point") cfg.tex_filter = TextureFilterMode::Point;
            else if (v == "bilinear") cfg.tex_filter = TextureFilterMode::Bilinear;
            else if (v == "trilinear") cfg.tex_filter = TextureFilterMode::Trilinear;
            else cfg.tex_filter = TextureFilterMode::EWA;
        } else if (arg("--visualize-mipmap")) { cfg.visualize_mipmap = true; }
        else if (arg("--enable-dof")) { cfg.enable_dof = (next_int() != 0); }
        else if (arg("--lens-radius")) { override_lens = next_flt(); custom_lens = true; }
        else if (arg("--focal-dist")) { override_focal = next_flt(); custom_focal = true; }
        else if (arg("--enable-motion-blur")) { cfg.enable_motion_blur = (next_int() != 0); }
        else if (arg("--enable-alpha")) { cfg.enable_alpha_test = (next_int() != 0); }
        else if (arg("--enable-normal-map")) { cfg.enable_normal_map = (next_int() != 0); }
        else if (arg("--enable-bump-map")) { cfg.enable_bump_map = (next_int() != 0); }
        else if (arg("--enable-dispersion")) { cfg.enable_dispersion = (next_int() != 0); }
        else if (arg("--enable-volumes")) { cfg.enable_volumes = (next_int() != 0); }
        else if (arg("--light-mode")) { sp.light_mode = next_str(); }
        else if (arg("--vol-field")) { sp.vol_field = next_str(); }
        else if (arg("--vol-density")) { sp.vol_density = next_flt(); }
        else if (arg("--vol-g")) { sp.vol_g = next_flt(); }
        else if (arg("--bump-scale")) { sp.bump_scale = next_flt(); }
        else if (arg("--normal-strength")) { sp.normal_strength = next_flt(); }
        else if (arg("--procedural-travertine")) { sp.procedural_travertine = true; }
        else if (arg("--no-trees")) { sp.load_trees = false; }
        else if (arg("--exposure")) { cfg.exposure = next_flt(); custom_exposure = true; }
        else if (arg("--clamp")) { cfg.firefly_clamp = next_flt(); }
        else if (arg("--indirect-clamp")) { cfg.indirect_clamp = next_flt(); }
        else if (arg("--regularize")) { cfg.regularize_roughness = true; }
        else if (arg("--denoise")) { cfg.denoise = true; }
        else if (arg("--denoise-passes")) { cfg.denoise_passes = next_int(); }
        else if (arg("--denoise-phi")) { cfg.denoise_phi = next_flt(); }
        else if (arg("--tonemap")) {
            std::string v = next_str();
            if (v == "reinhard") cfg.tonemap = ToneMapMode::Reinhard;
            else if (v == "clamp") cfg.tonemap = ToneMapMode::Clamp;
            else cfg.tonemap = ToneMapMode::ACES;
        }
        else if (arg("--verify-bvh")) { verify_bvh = true; }
        else if (arg("--bvh-rays")) { bvh_rays = next_int(); }
        else if (arg("--verify-volume")) { verify_volume = true; }
        else if (arg("--verify-furnace")) { verify_furnace = true; }
    }

    if (verify_bvh || verify_volume || verify_furnace) {
        if (verify_bvh) run_bvh_benchmark(scene_name, sp, bvh_rays);
        if (verify_volume) run_volume_convergence_check();
        if (verify_furnace) run_layered_furnace_test();
        return 0;
    }

    Scene scene;
    auto t_load0 = std::chrono::steady_clock::now();
    if (!build_named_scene(scene_name, scene, sp)) return 1;
    auto t_load1 = std::chrono::steady_clock::now();
    double load_ms = std::chrono::duration<double, std::milli>(t_load1 - t_load0).count();

    if (!custom_res) {
        cfg.width = scene.camera.width();
        cfg.height = scene.camera.height();
    }
    if (!custom_exposure) {
        cfg.exposure = scene.default_exposure;
    }
    if (custom_lens || custom_focal) {
        scene.camera.set_dof(custom_lens ? override_lens : scene.camera.lens_radius(),
                             custom_focal ? override_focal : scene.camera.focal_distance());
    }

    BVHBuildMetrics bm = scene.build_bvh(cfg.bvh_method);

    std::cout << "[pavilion_pt] scene=" << scene_name
              << " res=" << cfg.width << "x" << cfg.height
              << " spp=" << cfg.spp
              << " bvh=" << (cfg.bvh_method == BVHSplitMethod::SAH ? "SAH" : "Median")
              << " load=" << std::fixed << std::setprecision(1) << load_ms << "ms"
              << " bvh_build=" << bm.build_ms << "ms"
              << " tris=" << scene.total_triangle_count()
              << " (instanced=" << scene.total_instanced_triangle_count() << ")\n";

    Image img;
    RenderStats rs = PathTracer::render(scene, cfg, img);

    // Strip trailing .png if user already included it
    std::string stem = out_prefix;
    if (stem.size() >= 4 && stem.substr(stem.size() - 4) == ".png") {
        stem = stem.substr(0, stem.size() - 4);
    }
    std::string png_path = stem + ".png";
    if (!img.save_png(png_path, cfg.exposure, cfg.tonemap)) {
        std::cerr << "[pavilion_pt] Failed to write PNG: " << png_path << "\n";
        return 1;
    }
    if (save_pfm) {
        img.save_pfm(stem + ".pfm");
    }

    double mrays = (rs.bvh_stats.rays_traced / 1e6) / std::max(1e-6, rs.render_ms / 1000.0);
    std::cout << "[pavilion_pt] rendered in " << std::fixed << std::setprecision(2)
              << (rs.render_ms / 1000.0) << "s (" << mrays << " Mrays/s)"
              << " | visits/ray=" << (double(rs.bvh_stats.node_visits) / std::max<uint64_t>(1, rs.bvh_stats.rays_traced))
              << " prims/ray=" << (double(rs.bvh_stats.prim_tests) / std::max<uint64_t>(1, rs.bvh_stats.rays_traced))
              << " -> " << png_path << "\n";
    return 0;
}
