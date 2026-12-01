#pragma once

#include "core/image.h"
#include "core/math.h"
#include "core/rng.h"
#include "light/light.h"
#include <string>
#include <vector>

namespace pt {

enum class EnvMapProjection {
    Octahedral = 0, // PBRT-v4 Equal-Area Octahedral mapping (sky.exr, night.exr)
    LatLong = 1     // Standard 2:1 Equirectangular mapping (theta in [0,pi], phi in [0,2pi])
};

enum class EnvSamplingMode {
    Uniform = 0,    // Baseline uniform sphere sampling (p = 1 / 4pi)
    Importance = 1  // Optional Task A2: 2D luminance * solid-angle CDF importance sampling
};

// Optional Task A2 (Guancheng Du): HDR Environment Map Lighting
class EnvMap {
public:
    EnvMap() = default;

    bool load(const std::string& path,
              EnvMapProjection proj = EnvMapProjection::Octahedral,
              const Transform& light_to_world = Transform(),
              const Vec3& scale = Vec3(1.0f));

    // Also allow initializing from a procedural/in-memory HDR image
    void init_from_image(const Image& img,
                         EnvMapProjection proj,
                         const Transform& light_to_world = Transform(),
                         const Vec3& scale = Vec3(1.0f));

    bool valid() const { return !img_.empty(); }
    int width() const { return img_.width; }
    int height() const { return img_.height; }
    EnvMapProjection projection() const { return proj_; }

    Vec3 eval(const Vec3& world_dir) const;
    LightSample sample(RNG& rng, EnvSamplingMode mode = EnvSamplingMode::Importance) const;
    float pdf_li(const Vec3& world_dir, EnvSamplingMode mode = EnvSamplingMode::Importance) const;

    // Equal-area octahedral helpers (Clarberg 2008 / PBRT-v4 §3.8.3)
    static Vec2 equal_area_sphere_to_square(const Vec3& d);
    static Vec3 equal_area_square_to_sphere(const Vec2& uv);

private:
    void build_distribution();
    Vec3 sample_bilinear(const Vec2& uv) const;

    Image img_;
    EnvMapProjection proj_ = EnvMapProjection::Octahedral;
    Transform light_to_world_;
    Transform world_to_light_;
    Vec3 scale_ = Vec3(1.0f);

    // 2D piecewise-constant importance distribution (3x3 bilinear-support filtered weights)
    std::vector<float> pdf_weights_;     // size H * W (filtered luminance * sin_theta)
    std::vector<float> marginal_cdf_;    // size H + 1
    std::vector<float> conditional_cdf_; // size H * (W + 1)
    std::vector<float> row_integrals_;   // size H
    float total_integral_ = 0.0f;
};

} // namespace pt
