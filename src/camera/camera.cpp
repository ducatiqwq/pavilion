#include "camera/camera.h"

#include <cmath>

namespace pt {

void Camera::set_resolution(int w, int h) {
    width_ = w;
    height_ = h;
    // PBRT-v4 FOV convention: fov applies to the SHORTER image axis!
    float aspect = static_cast<float>(width_) / static_cast<float>(height_);
    float tan_half = std::tan(deg_to_rad(fov_deg_) * 0.5f);
    if (aspect >= 1.0f) {
        screen_h_ = tan_half;
        screen_w_ = tan_half * aspect;
    } else {
        screen_w_ = tan_half;
        screen_h_ = tan_half / aspect;
    }
}

void Camera::setup_lookat(const Vec3& eye, const Vec3& target, const Vec3& up,
                          float fov_deg, int width, int height,
                          float lens_radius, float focal_distance,
                          float shutter_open, float shutter_close) {
    // Build camera_to_world with +Z forward, +Y up, +X right (standard image x right, y down)
    Vec3 forward = normalize(target - eye);
    Vec3 right = normalize(cross(forward, normalize(up)));
    Vec3 true_up = cross(right, forward);

    Mat4 c2w;
    c2w.m[0][0] = right.x;  c2w.m[0][1] = true_up.x; c2w.m[0][2] = forward.x; c2w.m[0][3] = eye.x;
    c2w.m[1][0] = right.y;  c2w.m[1][1] = true_up.y; c2w.m[1][2] = forward.y; c2w.m[1][3] = eye.y;
    c2w.m[2][0] = right.z;  c2w.m[2][1] = true_up.z; c2w.m[2][2] = forward.z; c2w.m[2][3] = eye.z;
    c2w.m[3][3] = 1.0f;

    cam_to_world_ = Transform(c2w);
    fov_deg_ = fov_deg;
    lens_radius_ = lens_radius;
    focal_distance_ = focal_distance;
    shutter_open_ = shutter_open;
    shutter_close_ = shutter_close;
    set_resolution(width, height);
}

void Camera::setup_pbrt(const Transform& camera_to_world, float fov_deg, int width, int height,
                        float lens_radius, float focal_distance,
                        float shutter_open, float shutter_close) {
    cam_to_world_ = camera_to_world;
    fov_deg_ = fov_deg;
    lens_radius_ = lens_radius;
    focal_distance_ = focal_distance;
    shutter_open_ = shutter_open;
    shutter_close_ = shutter_close;
    set_resolution(width, height);
}

Ray Camera::generate_pinhole_ray_cam(float sx, float sy) const {
    // Raster (sx in [0,W], sy in [0,H] top-down) -> camera screen space (+X right, +Y up, +Z forward)
    float ndc_x = (sx / static_cast<float>(width_)) * 2.0f - 1.0f;
    float ndc_y = 1.0f - (sy / static_cast<float>(height_)) * 2.0f;
    Vec3 d_cam = normalize(Vec3(ndc_x * screen_w_, ndc_y * screen_h_, 1.0f));
    return Ray(Vec3(0.0f), d_cam);
}

static float mitchell_1d(float x) {
    x = std::abs(x);
    constexpr float B = 1.0f / 3.0f;
    constexpr float C = 1.0f / 3.0f;
    if (x < 1.0f) {
        return ((12.0f - 9.0f * B - 6.0f * C) * x * x * x +
                (-18.0f + 12.0f * B + 6.0f * C) * x * x +
                (6.0f - 2.0f * B)) * (1.0f / 6.0f);
    }
    if (x < 2.0f) {
        return ((-B - 6.0f * C) * x * x * x +
                (6.0f * B + 30.0f * C) * x * x +
                (-12.0f * B - 48.0f * C) * x +
                (8.0f * B + 24.0f * C)) * (1.0f / 6.0f);
    }
    return 0.0f;
}

float Camera::eval_filter_weight(float dx, float dy, PixelFilterMode mode) {
    // dx, dy in [-r, r] where r = 0.5 for Box, 1.0 for Tent/Gaussian/Mitchell
    switch (mode) {
        case PixelFilterMode::Box:
            return 1.0f;
        case PixelFilterMode::Tent:
            return std::max(0.0f, 1.0f - std::abs(dx)) * std::max(0.0f, 1.0f - std::abs(dy));
        case PixelFilterMode::Gaussian: {
            constexpr float alpha = 2.0f;
            float e_rad = std::exp(-alpha);
            float gx = std::max(0.0f, std::exp(-alpha * dx * dx) - e_rad);
            float gy = std::max(0.0f, std::exp(-alpha * dy * dy) - e_rad);
            return gx * gy;
        }
        case PixelFilterMode::Mitchell: {
            // Clamp negative ringing lobes cleanly to >= 0 for HDR path tracing stability
            float wx = std::max(0.0f, mitchell_1d(dx * 2.0f));
            float wy = std::max(0.0f, mitchell_1d(dy * 2.0f));
            return wx * wy;
        }
    }
    return 1.0f;
}

RayDifferential Camera::generate_ray(int px, int py, uint64_t sample_idx,
                                     AAMode aa_mode, PixelFilterMode filter_mode,
                                     bool enable_dof, bool enable_motion_blur,
                                     RNG& rng, float& out_filter_weight) const {
    float jx = 0.5f, jy = 0.5f;
    float filter_radius = (filter_mode == PixelFilterMode::Box || aa_mode == AAMode::None) ? 0.5f : 0.85f;

    if (aa_mode == AAMode::Jittered) {
        jx = 0.5f + (rng.next_float() * 2.0f - 1.0f) * filter_radius;
        jy = 0.5f + (rng.next_float() * 2.0f - 1.0f) * filter_radius;
    } else if (aa_mode == AAMode::StratifiedHalton) {
        // Cranley-Patterson shifted low-discrepancy Halton sequence per pixel
        uint64_t pix_hash = splitmix64((static_cast<uint64_t>(py) << 32) | static_cast<uint64_t>(px));
        float shift_x = static_cast<float>(pix_hash & 0xFFFFFFu) / static_cast<float>(0x1000000u);
        float shift_y = static_cast<float>((pix_hash >> 24) & 0xFFFFFFu) / static_cast<float>(0x1000000u);
        float hx = halton_cranley_patterson(0, sample_idx + 1, shift_x);
        float hy = halton_cranley_patterson(1, sample_idx + 1, shift_y);
        jx = 0.5f + (hx * 2.0f - 1.0f) * filter_radius;
        jy = 0.5f + (hy * 2.0f - 1.0f) * filter_radius;
    }

    float dx = (jx - 0.5f) / std::max(0.5f, filter_radius);
    float dy = (jy - 0.5f) / std::max(0.5f, filter_radius);
    out_filter_weight = (aa_mode == AAMode::None) ? 1.0f : eval_filter_weight(dx, dy, filter_mode);
    if (out_filter_weight < 1e-5f) out_filter_weight = 1e-5f;

    float sx = static_cast<float>(px) + jx;
    float sy = static_cast<float>(py) + jy;

    Ray r_cam  = generate_pinhole_ray_cam(sx, sy);
    Ray rx_cam = generate_pinhole_ray_cam(sx + 1.0f, sy);
    Ray ry_cam = generate_pinhole_ray_cam(sx, sy + 1.0f);

    // Basic Task B08: Thin-Lens Depth of Field
    if (enable_dof && lens_radius_ > 0.0f) {
        Vec2 lens_uv = concentric_sample_disk(rng.next_2d()) * lens_radius_;
        Vec3 p_lens(lens_uv.x, lens_uv.y, 0.0f);

        auto apply_thin_lens = [&](Ray& rc) {
            float ft = focal_distance_ / std::max(1e-6f, rc.d.z);
            Vec3 p_focus = rc.o + rc.d * ft;
            rc.o = p_lens;
            rc.d = normalize(p_focus - p_lens);
        };
        apply_thin_lens(r_cam);
        apply_thin_lens(rx_cam);
        apply_thin_lens(ry_cam);
    }

    // Basic Task B09: Shutter Time Sampling for Motion Blur
    float ray_time = shutter_open_;
    if (enable_motion_blur && shutter_close_ > shutter_open_) {
        ray_time = lerpf(shutter_open_, shutter_close_, rng.next_float());
    }

    // Transform primary ray and differential rays into world space
    RayDifferential rd;
    rd.o = cam_to_world_.apply_point(r_cam.o);
    rd.d = normalize(cam_to_world_.apply_vector(r_cam.d));
    rd.t_min = 1e-4f;
    rd.t_max = INF;
    rd.time = ray_time;

    rd.has_differentials = true;
    rd.rx_o = cam_to_world_.apply_point(rx_cam.o);
    rd.rx_d = normalize(cam_to_world_.apply_vector(rx_cam.d));
    rd.ry_o = cam_to_world_.apply_point(ry_cam.o);
    rd.ry_d = normalize(cam_to_world_.apply_vector(ry_cam.d));
    return rd;
}

} // namespace pt
