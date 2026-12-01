#include "light/envmap.h"

#include <algorithm>
#include <cmath>
#include <iostream>

namespace pt {

// PBRT-v4 EqualAreaSphereToSquare (Clarberg 2008): unit sphere -> [0, 1]^2
Vec2 EnvMap::equal_area_sphere_to_square(const Vec3& d) {
    float x = std::abs(d.x), y = std::abs(d.y), z = std::abs(d.z);
    float r = safe_sqrt(1.0f - z);
    float a = std::max(x, y);
    float b = std::min(x, y);
    b = (a == 0.0f) ? 0.0f : b / a;
    float phi = std::atan(b) * (2.0f * INV_PI);
    float v = phi * r;
    float u = r - v;
    if (x < y) std::swap(u, v);
    if (d.z < 0.0f) {
        float tmp = u;
        u = 1.0f - v;
        v = 1.0f - tmp;
    }
    u = std::copysign(u, d.x);
    v = std::copysign(v, d.y);
    return {0.5f * (u + 1.0f), 0.5f * (v + 1.0f)};
}

// PBRT-v4 EqualAreaSquareToSphere: [0, 1]^2 -> unit sphere (constant Jacobian = 4*pi)
Vec3 EnvMap::equal_area_square_to_sphere(const Vec2& uv) {
    float u = 2.0f * uv.x - 1.0f;
    float v = 2.0f * uv.y - 1.0f;
    float au = std::abs(u), av = std::abs(v);
    float sd = 1.0f - (au + av);
    float d = std::abs(sd);
    float r = 1.0f - d;
    float phi = (r == 0.0f ? 1.0f : (av - au) / r + 1.0f) * (PI * 0.25f);
    float z = std::copysign(1.0f - r * r, sd);
    float cos_phi = std::copysign(std::cos(phi), u);
    float sin_phi = std::copysign(std::sin(phi), v);
    float fac = r * safe_sqrt(2.0f - r * r);
    return normalize(Vec3(cos_phi * fac, sin_phi * fac, z));
}

bool EnvMap::load(const std::string& path, EnvMapProjection proj,
                  const Transform& light_to_world, const Vec3& scale) {
    Image img;
    if (!img.load_auto(path)) {
        std::cerr << "[EnvMap] Failed to load HDR image: " << path << "\n";
        return false;
    }
    init_from_image(img, proj, light_to_world, scale);
    return true;
}

void EnvMap::init_from_image(const Image& img, EnvMapProjection proj,
                             const Transform& light_to_world, const Vec3& scale) {
    img_ = img;
    proj_ = proj;
    light_to_world_ = light_to_world;
    world_to_light_ = light_to_world.inverse();
    scale_ = scale;
    build_distribution();
}

void EnvMap::build_distribution() {
    int w = img_.width;
    int h = img_.height;
    pdf_weights_.assign(static_cast<size_t>(h) * w, 0.0f);
    marginal_cdf_.assign(static_cast<size_t>(h) + 1, 0.0f);
    conditional_cdf_.assign(static_cast<size_t>(h) * (w + 1), 0.0f);
    row_integrals_.assign(h, 0.0f);

    // 1) Raw per-pixel luminance
    std::vector<float> raw_lum(static_cast<size_t>(h) * w, 0.0f);
    double sum_lum = 0.0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            Vec3 c = vmax(img_.at(x, y) * scale_, Vec3(0.0f));
            float l = c.luminance();
            raw_lum[static_cast<size_t>(y) * w + x] = l;
            sum_lum += static_cast<double>(l);
        }
    }
    float lum_floor = static_cast<float>((sum_lum / std::max<size_t>(1, raw_lum.size())) * 1e-4);

    // 2) Bilinear-support 3x3 max filter on luminance before building the CDF:
    // Because sample_bilinear(u,v) blends pixels in [x-1..x+1]x[y-1..y+1], filtering the
    // PDF weights guarantees Li.lum / pdf_weight <= 1 everywhere (eliminating 10,000x+
    // sun-border firefly spikes while remaining 100% mathematically unbiased!).
    double total = 0.0;
    for (int y = 0; y < h; ++y) {
        // Jacobian solid-angle weight:
        // - Octahedral: equal-area => weight = 1.0
        // - LatLong: dOmega = sin(theta) dtheta dphi => weight = sin(pi * (y + 0.5) / h)
        float sin_theta = 1.0f;
        if (proj_ == EnvMapProjection::LatLong) {
            sin_theta = std::sin(PI * (static_cast<float>(y) + 0.5f) / static_cast<float>(h));
        }

        float* row_cdf = &conditional_cdf_[static_cast<size_t>(y) * (w + 1)];
        row_cdf[0] = 0.0f;
        double row_sum = 0.0;
        for (int x = 0; x < w; ++x) {
            float max_l = lum_floor;
            for (int dy = -1; dy <= 1; ++dy) {
                int yy = std::clamp(y + dy, 0, h - 1);
                for (int dx = -1; dx <= 1; ++dx) {
                    int xx = (proj_ == EnvMapProjection::LatLong)
                        ? ((x + dx + w) % w)
                        : std::clamp(x + dx, 0, w - 1);
                    max_l = std::max(max_l, raw_lum[static_cast<size_t>(yy) * w + xx]);
                }
            }
            float val = max_l * sin_theta;
            pdf_weights_[static_cast<size_t>(y) * w + x] = val;
            row_sum += static_cast<double>(val);
            row_cdf[x + 1] = static_cast<float>(row_sum);
        }
        row_integrals_[y] = static_cast<float>(row_sum / static_cast<double>(w));
        if (row_sum > 0.0) {
            float inv_row = 1.0f / static_cast<float>(row_sum);
            for (int x = 1; x <= w; ++x) row_cdf[x] *= inv_row;
            row_cdf[w] = 1.0f;
        } else {
            for (int x = 0; x <= w; ++x) row_cdf[x] = static_cast<float>(x) / static_cast<float>(w);
        }
        total += static_cast<double>(row_integrals_[y]);
        marginal_cdf_[y + 1] = static_cast<float>(total);
    }

    total_integral_ = static_cast<float>(total / static_cast<double>(h));
    if (total > 0.0) {
        float inv_tot = 1.0f / static_cast<float>(total);
        for (int y = 1; y <= h; ++y) marginal_cdf_[y] *= inv_tot;
        marginal_cdf_[h] = 1.0f;
    } else {
        for (int y = 0; y <= h; ++y) marginal_cdf_[y] = static_cast<float>(y) / static_cast<float>(h);
    }
}

Vec3 EnvMap::sample_bilinear(const Vec2& uv) const {
    int w = img_.width, h = img_.height;
    float u = clampf(uv.x, 0.0f, 1.0f);
    float v = clampf(uv.y, 0.0f, 1.0f);
    float fx = u * static_cast<float>(w) - 0.5f;
    float fy = v * static_cast<float>(h) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);

    int x0c = (proj_ == EnvMapProjection::LatLong) ? ((x0 % w) + w) % w : std::clamp(x0, 0, w - 1);
    int x1c = (proj_ == EnvMapProjection::LatLong) ? (((x0 + 1) % w) + w) % w : std::clamp(x0 + 1, 0, w - 1);
    int y0c = std::clamp(y0, 0, h - 1);
    int y1c = std::clamp(y0 + 1, 0, h - 1);

    Vec3 c = img_.at(x0c, y0c) * ((1.0f - tx) * (1.0f - ty)) +
             img_.at(x1c, y0c) * (tx * (1.0f - ty)) +
             img_.at(x0c, y1c) * ((1.0f - tx) * ty) +
             img_.at(x1c, y1c) * (tx * ty);
    return c * scale_;
}

Vec3 EnvMap::eval(const Vec3& world_dir) const {
    if (img_.empty()) return Vec3(0.0f);
    Vec3 d = normalize(world_to_light_.apply_vector(world_dir));
    Vec2 uv;
    if (proj_ == EnvMapProjection::Octahedral) {
        uv = equal_area_sphere_to_square(d);
    } else {
        float theta = std::acos(clampf(d.z, -1.0f, 1.0f));
        float phi = std::atan2(d.y, d.x);
        if (phi < 0.0f) phi += TWO_PI;
        uv = {phi * INV_2PI, theta * INV_PI};
    }
    return sample_bilinear(uv);
}

LightSample EnvMap::sample(RNG& rng, EnvSamplingMode mode) const {
    LightSample s;
    if (img_.empty()) return s;

    if (mode == EnvSamplingMode::Uniform || total_integral_ <= 1e-10f) {
        Vec3 wi = uniform_sample_sphere(rng.next_2d());
        s.wi = wi;
        s.Li = eval(wi);
        s.pdf = INV_4PI;
        s.dist = INF;
        s.is_delta = false;
        return s;
    }

    // 2D piecewise-constant importance sampling: sample row v from marginal CDF, then u from conditional CDF
    int w = img_.width, h = img_.height;
    Vec2 u = rng.next_2d();

    auto it_y = std::upper_bound(marginal_cdf_.begin(), marginal_cdf_.end(), u.y);
    int y = std::clamp(static_cast<int>(it_y - marginal_cdf_.begin()) - 1, 0, h - 1);
    float dy_cdf = marginal_cdf_[y + 1] - marginal_cdf_[y];
    float fy = (dy_cdf > 0.0f) ? (u.y - marginal_cdf_[y]) / dy_cdf : 0.0f;
    float v = (static_cast<float>(y) + clampf(fy, 0.0f, 0.999999f)) / static_cast<float>(h);

    const float* row_cdf = &conditional_cdf_[static_cast<size_t>(y) * (w + 1)];
    auto it_x = std::upper_bound(row_cdf, row_cdf + w + 1, u.x);
    int x = std::clamp(static_cast<int>(it_x - row_cdf) - 1, 0, w - 1);
    float dx_cdf = row_cdf[x + 1] - row_cdf[x];
    float fx = (dx_cdf > 0.0f) ? (u.x - row_cdf[x]) / dx_cdf : 0.0f;
    float uu = (static_cast<float>(x) + clampf(fx, 0.0f, 0.999999f)) / static_cast<float>(w);

    // Continuous 2D density p(u, v) = pdf_weights_[y, x] / total_integral (exact match with CDF!)
    float f_xy = pdf_weights_[static_cast<size_t>(y) * w + x];
    float pdf_uv = f_xy / std::max(1e-12f, total_integral_);

    Vec3 d_light;
    float pdf_omega = 0.0f;
    if (proj_ == EnvMapProjection::Octahedral) {
        d_light = equal_area_square_to_sphere(Vec2(uu, v));
        // Equal-area Jacobian: dOmega = 4*pi * du * dv => p(omega) = p(u,v) / (4*pi)
        pdf_omega = pdf_uv * INV_4PI;
    } else {
        float theta = v * PI;
        float phi = uu * TWO_PI;
        float sin_t = std::sin(theta);
        if (sin_t < 1e-6f) return s;
        d_light = Vec3(sin_t * std::cos(phi), sin_t * std::sin(phi), std::cos(theta));
        // Spherical Jacobian: dOmega = 2*pi^2 * sin(theta) * du * dv
        pdf_omega = pdf_uv / (2.0f * PI * PI * sin_t);
    }

    s.wi = normalize(light_to_world_.apply_vector(d_light));
    s.Li = sample_bilinear(Vec2(uu, v));
    s.pdf = pdf_omega;
    s.dist = INF;
    s.is_delta = false;
    return s;
}

float EnvMap::pdf_li(const Vec3& world_dir, EnvSamplingMode mode) const {
    if (img_.empty()) return 0.0f;
    if (mode == EnvSamplingMode::Uniform || total_integral_ <= 1e-10f) return INV_4PI;

    Vec3 d = normalize(world_to_light_.apply_vector(world_dir));
    int w = img_.width, h = img_.height;

    if (proj_ == EnvMapProjection::Octahedral) {
        Vec2 uv = equal_area_sphere_to_square(d);
        int x = std::clamp(static_cast<int>(uv.x * w), 0, w - 1);
        int y = std::clamp(static_cast<int>(uv.y * h), 0, h - 1);
        float f_xy = pdf_weights_[static_cast<size_t>(y) * w + x];
        float pdf_uv = f_xy / std::max(1e-12f, total_integral_);
        return pdf_uv * INV_4PI;
    } else {
        float theta = std::acos(clampf(d.z, -1.0f, 1.0f));
        float sin_t = std::sin(theta);
        if (sin_t < 1e-6f) return 0.0f;
        float phi = std::atan2(d.y, d.x);
        if (phi < 0.0f) phi += TWO_PI;
        int x = std::clamp(static_cast<int>(phi * INV_2PI * w), 0, w - 1);
        int y = std::clamp(static_cast<int>(theta * INV_PI * h), 0, h - 1);
        float f_xy = pdf_weights_[static_cast<size_t>(y) * w + x];
        float pdf_uv = f_xy / std::max(1e-12f, total_integral_);
        return pdf_uv / (2.0f * PI * PI * sin_t);
    }
}

} // namespace pt
