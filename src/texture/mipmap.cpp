#include "texture/mipmap.h"

#include <algorithm>
#include <cmath>

namespace pt {

static int next_power_of_two(int v) {
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

static bool is_power_of_two(int v) {
    return v > 0 && (v & (v - 1)) == 0;
}

MipMap::MipMap(const Image& img, float max_anisotropy) {
    build(img, max_anisotropy);
}

void MipMap::build(const Image& img, float max_anisotropy) {
    pyramid_.clear();
    max_anisotropy_ = std::max(1.0f, max_anisotropy);

    // Precompute Gaussian EWA filter kernel LUT: w(r^2) = exp(-alpha * r^2) - exp(-alpha)
    constexpr float alpha = 2.0f;
    float exp_neg_alpha = std::exp(-alpha);
    for (int i = 0; i < WEIGHT_LUT_SIZE; ++i) {
        float r2 = static_cast<float>(i) / static_cast<float>(WEIGHT_LUT_SIZE - 1);
        weight_lut_[i] = std::exp(-alpha * r2) - exp_neg_alpha;
    }

    if (img.empty()) return;

    // Resample to power-of-two if needed (capped at 2048 so huge 4K bark textures build cleanly & fast)
    int w = img.width;
    int h = img.height;
    int target_w = std::min(2048, is_power_of_two(w) ? w : next_power_of_two(w));
    int target_h = std::min(2048, is_power_of_two(h) ? h : next_power_of_two(h));
    // If NPOT and upsampling would exceed 2x size unnecessarily, pick nearest power of two
    if (!is_power_of_two(w) && target_w > w && (target_w / 2) >= w * 3 / 4) target_w /= 2;
    if (!is_power_of_two(h) && target_h > h && (target_h / 2) >= h * 3 / 4) target_h /= 2;

    Image base(target_w, target_h);
    if (target_w == w && target_h == h) {
        base = img;
    } else {
        // Bilinear resample in linear color space
        for (int y = 0; y < target_h; ++y) {
            float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(h) / static_cast<float>(target_h) - 0.5f;
            int y0 = static_cast<int>(std::floor(fy));
            float ty = fy - y0;
            int y0c = ((y0 % h) + h) % h;
            int y1c = ((y0 + 1) % h + h) % h;
            for (int x = 0; x < target_w; ++x) {
                float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(w) / static_cast<float>(target_w) - 0.5f;
                int x0 = static_cast<int>(std::floor(fx));
                float tx = fx - x0;
                int x0c = ((x0 % w) + w) % w;
                int x1c = ((x0 + 1) % w + w) % w;
                base.at(x, y) =
                    img.at(x0c, y0c) * ((1.0f - tx) * (1.0f - ty)) +
                    img.at(x1c, y0c) * (tx * (1.0f - ty)) +
                    img.at(x0c, y1c) * ((1.0f - tx) * ty) +
                    img.at(x1c, y1c) * (tx * ty);
            }
        }
    }

    pyramid_.push_back(std::move(base));

    // Build mip levels down to 1x1 via energy-preserving linear 2x2 box downsampling
    while (pyramid_.back().width > 1 || pyramid_.back().height > 1) {
        const Image& prev = pyramid_.back();
        int nw = std::max(1, prev.width / 2);
        int nh = std::max(1, prev.height / 2);
        Image next(nw, nh);
        for (int y = 0; y < nh; ++y) {
            int sy0 = std::min(2 * y, prev.height - 1);
            int sy1 = std::min(2 * y + 1, prev.height - 1);
            for (int x = 0; x < nw; ++x) {
                int sx0 = std::min(2 * x, prev.width - 1);
                int sx1 = std::min(2 * x + 1, prev.width - 1);
                next.at(x, y) = (prev.at(sx0, sy0) + prev.at(sx1, sy0) +
                                 prev.at(sx0, sy1) + prev.at(sx1, sy1)) * 0.25f;
            }
        }
        pyramid_.push_back(std::move(next));
    }
}

Vec3 MipMap::texel(int level, int x, int y) const {
    const Image& img = pyramid_[level];
    int wx = ((x % img.width) + img.width) % img.width;
    int wy = ((y % img.height) + img.height) % img.height;
    return img.at(wx, wy);
}

Vec3 MipMap::sample_bilinear(int level, const Vec2& uv) const {
    const Image& img = pyramid_[level];
    float u = uv.x - std::floor(uv.x);
    float v = uv.y - std::floor(uv.y);
    float fx = u * static_cast<float>(img.width) - 0.5f;
    float fy = v * static_cast<float>(img.height) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);

    return texel(level, x0,     y0    ) * ((1.0f - tx) * (1.0f - ty)) +
           texel(level, x0 + 1, y0    ) * (tx * (1.0f - ty)) +
           texel(level, x0,     y0 + 1) * ((1.0f - tx) * ty) +
           texel(level, x0 + 1, y0 + 1) * (tx * ty);
}

// Elliptically Weighted Average (Heckbert 1989 / PBRT-v4 §10.4.3)
Vec3 MipMap::sample_ewa(int level, const Vec2& uv, const Vec2& dst0_in, const Vec2& dst1_in) const {
    int max_lvl = static_cast<int>(pyramid_.size()) - 1;
    if (level >= max_lvl) return texel(max_lvl, 0, 0);
    if (level < 0) level = 0;

    const Image& img = pyramid_[level];
    float w = static_cast<float>(img.width);
    float h = static_cast<float>(img.height);

    float u = uv.x - std::floor(uv.x);
    float v = uv.y - std::floor(uv.y);
    float su = u * w - 0.5f;
    float sv = v * h - 0.5f;

    Vec2 dst0(dst0_in.x * w, dst0_in.y * h);
    Vec2 dst1(dst1_in.x * w, dst1_in.y * h);

    // Compute ellipse quadratic form coefficients A*s^2 + B*s*t + C*t^2 < F
    float A = dst0.y * dst0.y + dst1.y * dst1.y + 1.0f;
    float B = -2.0f * (dst0.x * dst0.y + dst1.x * dst1.y);
    float C = dst0.x * dst0.x + dst1.x * dst1.x + 1.0f;
    float inv_F = 1.0f / std::max(1e-8f, A * C - 0.25f * B * B);
    A *= inv_F;
    B *= inv_F;
    C *= inv_F;

    float det = -B * B + 4.0f * A * C;
    if (det <= 1e-10f) return sample_bilinear(level, uv);
    float inv_det = 1.0f / det;
    float u_sqrt = std::sqrt(std::max(0.0f, det * C));
    float v_sqrt = std::sqrt(std::max(0.0f, A * det));

    int s0 = static_cast<int>(std::ceil(su - 2.0f * inv_det * u_sqrt));
    int s1 = static_cast<int>(std::floor(su + 2.0f * inv_det * u_sqrt));
    int t0 = static_cast<int>(std::ceil(sv - 2.0f * inv_det * v_sqrt));
    int t1 = static_cast<int>(std::floor(sv + 2.0f * inv_det * v_sqrt));

    // Safety cap to avoid pathological extreme footprints stalling a pixel
    if ((s1 - s0 + 1) * (t1 - t0 + 1) > 256) {
        return sample_bilinear(level, uv);
    }

    Vec3 sum(0.0f);
    float sum_w = 0.0f;
    for (int it = t0; it <= t1; ++it) {
        float tt = static_cast<float>(it) - sv;
        for (int is = s0; is <= s1; ++is) {
            float ss = static_cast<float>(is) - su;
            float r2 = A * ss * ss + B * ss * tt + C * tt * tt;
            if (r2 < 1.0f) {
                int idx = std::min(WEIGHT_LUT_SIZE - 1,
                                   std::max(0, static_cast<int>(r2 * WEIGHT_LUT_SIZE)));
                float weight = weight_lut_[idx];
                sum += texel(level, is, it) * weight;
                sum_w += weight;
            }
        }
    }
    return sum_w > 0.0f ? (sum / sum_w) : sample_bilinear(level, uv);
}

float MipMap::compute_level(float dudx, float dvdx, float dudy, float dvdy,
                            TextureFilterMode mode) const {
    if (pyramid_.empty()) return 0.0f;
    int max_lvl = static_cast<int>(pyramid_.size()) - 1;
    if (mode == TextureFilterMode::Point || mode == TextureFilterMode::Bilinear) return 0.0f;

    float w = static_cast<float>(pyramid_[0].width);
    float h = static_cast<float>(pyramid_[0].height);

    if (mode == TextureFilterMode::Trilinear) {
        float lx = std::sqrt(dudx * dudx * w * w + dvdx * dvdx * h * h);
        float ly = std::sqrt(dudy * dudy * w * w + dvdy * dvdy * h * h);
        float width = std::max(lx, ly);
        if (width <= 1e-8f) return 0.0f;
        return clampf(std::log2(width), 0.0f, static_cast<float>(max_lvl));
    }

    // EWA anisotropic level selection using minor axis of footprint ellipse
    Vec2 dst0(dudx, dvdx);
    Vec2 dst1(dudy, dvdy);
    float len0 = std::sqrt(dst0.x * dst0.x * w * w + dst0.y * dst0.y * h * h);
    float len1 = std::sqrt(dst1.x * dst1.x * w * w + dst1.y * dst1.y * h * h);
    float major_len = std::max(len0, len1);
    float minor_len = std::min(len0, len1);
    if (major_len <= 1e-8f) return 0.0f;
    if (minor_len * max_anisotropy_ < major_len) {
        minor_len = major_len / max_anisotropy_;
    }
    if (minor_len <= 1e-8f) return 0.0f;
    return clampf(std::log2(minor_len), 0.0f, static_cast<float>(max_lvl));
}

Vec3 MipMap::lookup(const Vec2& uv, float dudx, float dvdx, float dudy, float dvdy,
                    TextureFilterMode mode) const {
    if (pyramid_.empty()) return Vec3(1.0f, 0.0f, 1.0f);
    int max_lvl = static_cast<int>(pyramid_.size()) - 1;

    if (mode == TextureFilterMode::Point) {
        float u = uv.x - std::floor(uv.x);
        float v = uv.y - std::floor(uv.y);
        int x = static_cast<int>(std::floor(u * pyramid_[0].width));
        int y = static_cast<int>(std::floor(v * pyramid_[0].height));
        return texel(0, x, y);
    }

    if (mode == TextureFilterMode::Bilinear) {
        return sample_bilinear(0, uv);
    }

    // Check if differentials are zero (e.g. secondary diffuse bounce without differentials)
    bool zero_diff = (dudx == 0.0f && dvdx == 0.0f && dudy == 0.0f && dvdy == 0.0f);
    if (zero_diff) {
        return sample_bilinear(0, uv);
    }

    if (mode == TextureFilterMode::Trilinear) {
        float lvl = compute_level(dudx, dvdx, dudy, dvdy, TextureFilterMode::Trilinear);
        int l0 = static_cast<int>(std::floor(lvl));
        if (l0 >= max_lvl) return texel(max_lvl, 0, 0);
        float frac = lvl - static_cast<float>(l0);
        return vlerp(sample_bilinear(l0, uv), sample_bilinear(l0 + 1, uv), frac);
    }

    // Adaptive Anisotropic EWA
    Vec2 dst0(dudx, dvdx);
    Vec2 dst1(dudy, dvdy);
    float w = static_cast<float>(pyramid_[0].width);
    float h = static_cast<float>(pyramid_[0].height);
    float len0 = std::sqrt(dst0.x * dst0.x * w * w + dst0.y * dst0.y * h * h);
    float len1 = std::sqrt(dst1.x * dst1.x * w * w + dst1.y * dst1.y * h * h);
    if (len0 < len1) {
        std::swap(dst0, dst1);
        std::swap(len0, len1);
    }
    float major_len = len0;
    float minor_len = len1;
    if (major_len <= 1e-8f) return sample_bilinear(0, uv);

    // Clamp eccentricity by scaling minor axis up when anisotropy exceeds max_anisotropy_
    if (minor_len * max_anisotropy_ < major_len && minor_len > 0.0f) {
        float scale = major_len / (minor_len * max_anisotropy_);
        dst1 = dst1 * scale;
        minor_len *= scale;
    } else if (minor_len <= 1e-8f) {
        // Degenerate 1D footprint -> construct orthogonal minor axis
        dst1 = Vec2(-dst0.y, dst0.x) / max_anisotropy_;
        minor_len = major_len / max_anisotropy_;
    }

    float lvl = clampf(std::log2(std::max(minor_len, 1e-8f)), 0.0f, static_cast<float>(max_lvl));
    int l0 = static_cast<int>(std::floor(lvl));
    if (l0 >= max_lvl) return texel(max_lvl, 0, 0);
    float frac = lvl - static_cast<float>(l0);
    Vec3 c0 = sample_ewa(l0, uv, dst0, dst1);
    Vec3 c1 = sample_ewa(l0 + 1, uv, dst0, dst1);
    return vlerp(c0, c1, frac);
}

} // namespace pt
