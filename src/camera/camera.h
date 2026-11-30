#pragma once

#include "core/math.h"
#include "core/ray.h"
#include "core/rng.h"

namespace pt {

enum class AAMode {
    None = 0,            // Pixel center only (aliased baseline for Task B07)
    Jittered = 1,        // Uniform random sub-pixel jitter
    StratifiedHalton = 2 // Low-discrepancy Halton + Cranley-Patterson shift (Task B07)
};

enum class PixelFilterMode {
    Box = 0,
    Tent = 1,
    Gaussian = 2,
    Mitchell = 3         // Mitchell-Netravali (B=1/3, C=1/3) cubic filter
};

// Perspective Camera with:
// - PBRT-v4 compatible framing (LookAt + Scale + FOV)
// - Sub-pixel anti-aliasing & reconstruction filters (Basic Task B07)
// - Thin-Lens Depth of Field (Basic Task B08)
// - Shutter Time Sampling for Motion Blur (Basic Task B09)
// - Screen-space Ray Differentials for Adaptive Mipmapping (Optional Task A4)
class Camera {
public:
    Camera() = default;

    // Standard look-at setup (right-handed camera looking from eye -> target)
    void setup_lookat(const Vec3& eye, const Vec3& target, const Vec3& up,
                      float fov_deg, int width, int height,
                      float lens_radius = 0.0f, float focal_distance = 10.0f,
                      float shutter_open = 0.0f, float shutter_close = 1.0f);

    // PBRT-v4 camera setup from accumulated camera_to_world transform (+Z forward, +Y up)
    void setup_pbrt(const Transform& camera_to_world, float fov_deg, int width, int height,
                    float lens_radius = 0.0f, float focal_distance = 10.0f,
                    float shutter_open = 0.0f, float shutter_close = 1.0f);

    // Generate primary ray + ray differentials + reconstruction filter weight
    RayDifferential generate_ray(int px, int py, uint64_t sample_idx,
                                 AAMode aa_mode, PixelFilterMode filter_mode,
                                 bool enable_dof, bool enable_motion_blur,
                                 RNG& rng, float& out_filter_weight) const;

    int width() const { return width_; }
    int height() const { return height_; }
    float lens_radius() const { return lens_radius_; }
    float focal_distance() const { return focal_distance_; }

    void set_dof(float lens_r, float focal_d) { lens_radius_ = lens_r; focal_distance_ = focal_d; }
    void set_resolution(int w, int h);

private:
    Ray generate_pinhole_ray_cam(float sx, float sy) const;
    static float eval_filter_weight(float dx, float dy, PixelFilterMode mode);

    Transform cam_to_world_;
    float fov_deg_ = 45.0f;
    int width_ = 800;
    int height_ = 600;
    float screen_w_ = 1.0f;
    float screen_h_ = 1.0f;
    float lens_radius_ = 0.0f;
    float focal_distance_ = 10.0f;
    float shutter_open_ = 0.0f;
    float shutter_close_ = 1.0f;
};

} // namespace pt
