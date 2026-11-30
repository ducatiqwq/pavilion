#pragma once

#include "core/aabb.h"
#include "core/math.h"
#include "core/ray.h"
#include "core/rng.h"

namespace pt {

// Henyey-Greenstein phase function (cos_theta = dot(dir_in, dir_out), +1 = forward)
float hg_eval(float cos_theta, float g);
Vec3 hg_sample(const Vec3& dir_in, float g, const Vec2& u, float& out_pdf);

enum class MediumType {
    Homogeneous = 0,    // Optional Task B5 (Shuaize Liu)
    Inhomogeneous = 1   // Optional Task B6 + B7 (Shuaize Liu)
};

enum class DensityFieldType {
    Constant = 0,
    ExpHeightFog = 1,   // rho(y) = exp(-height_falloff * (y - y_min)) -> analytic reference!
    TurbulentCloud = 2, // 3D spherical/box fBM cloud plume
    HeightFogFBM = 3,   // Courtyard ground mist: exp height decay * 3D fBM wisps
    EmissivePlume = 4   // Task B7: glowing volumetric blackbody plasma/flame cloud
};

struct MediumSample {
    bool scattered = false;
    Vec3 p;                   // Scatter position in world space
    Vec3 weight = Vec3(1.0f); // Throughput multiplier (transmittance/pdf or sigma_s*T/pdf)
    Vec3 emission = Vec3(0.0f); // Accumulated volumetric emission along ray segment (Task B7)
};

// Unified Volumetric Medium supporting:
// - Homogeneous Beer-Lambert + Henyey-Greenstein (Task B5)
// - Inhomogeneous 3D Density Fields + Delta/Ratio Tracking (Task B6)
// - Spatially Varying Blackbody Volumetric Emission (Task B7)
class Medium {
public:
    MediumType type = MediumType::Homogeneous;
    DensityFieldType field = DensityFieldType::Constant;

    bool bounded = true;
    AABB bounds;

    Vec3 sigma_a = Vec3(0.02f); // Base absorption coefficient (m^-1)
    Vec3 sigma_s = Vec3(0.08f); // Base scattering coefficient (m^-1)
    float g = 0.0f;             // Henyey-Greenstein anisotropy in (-1, 1)

    // Inhomogeneous field parameters
    float majorant_density = 1.0f;
    float height_falloff = 1.0f;
    float noise_freq = 1.2f;
    float noise_threshold = 0.35f;

    // Volumetric Emission parameters (Task B7)
    bool has_emission = false;
    Vec3 emission_color = Vec3(0.0f); // Constant or scale multiplier
    float emission_scale = 1.0f;
    float min_temp_k = 1400.0f;
    float max_temp_k = 4800.0f;

    // Evaluate local normalized density rho(p) in [0, majorant_density]
    float eval_density(const Vec3& p) const;

    // Evaluate local volumetric emission source term (W / (m^3 * sr))
    Vec3 eval_emission(const Vec3& p) const;

    // Sample free-flight distance along ray segment [ray.t_min, t_max]
    MediumSample sample(const Ray& ray, float t_max, RNG& rng) const;

    // Evaluate transmittance T(ray.o -> ray.at(t_max))
    // Uses exact Beer-Lambert for Homogeneous, unbiased Ratio Tracking for Inhomogeneous.
    Vec3 transmittance(const Ray& ray, float t_max, RNG& rng) const;

    // Diagnostic helpers for Task B6 numerical convergence verification
    Vec3 transmittance_raymarch(const Ray& ray, float t_max, float step_size) const;
    Vec3 transmittance_analytic_exp_fog(const Ray& ray, float t_max) const;

private:
    bool clip_segment(const Ray& ray, float t_max, float& t0, float& t1) const;
};

} // namespace pt
