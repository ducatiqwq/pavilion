#include "texture/texture.h"
#include "texture/procedural.h"
#include <cmath>

namespace pt {

static float sample_gray_bilinear(const GrayImage& img, const Vec2& uv) {
    if (img.empty()) return 1.0f;
    float u = uv.x - std::floor(uv.x);
    float v = uv.y - std::floor(uv.y);
    // PBRT UV v=0 at bottom vs image y=0 at top: flip v consistently
    v = 1.0f - v;
    float fx = u * static_cast<float>(img.width) - 0.5f;
    float fy = v * static_cast<float>(img.height) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);

    auto at_wrap = [&](int x, int y) {
        int wx = ((x % img.width) + img.width) % img.width;
        int wy = ((y % img.height) + img.height) % img.height;
        return img.at(wx, wy);
    };

    return at_wrap(x0,     y0    ) * ((1.0f - tx) * (1.0f - ty)) +
           at_wrap(x0 + 1, y0    ) * (tx * (1.0f - ty)) +
           at_wrap(x0,     y0 + 1) * ((1.0f - tx) * ty) +
           at_wrap(x0 + 1, y0 + 1) * (tx * ty);
}

// Procedural botanical leaf cutout silhouette (for standalone alpha-shadow test scene B10)
static float procedural_leaf_mask(const Vec2& uv) {
    float x = uv.x * 2.0f - 1.0f; // [-1, 1]
    float y = uv.y;               // [0, 1] from stem to tip
    if (y < 0.04f || y > 0.96f) return 0.0f;
    // Stem at bottom
    if (y < 0.18f) {
        return std::abs(x) < 0.035f ? 1.0f : 0.0f;
    }
    // Serrated botanical leaf profile + fenestration cutouts (Monstera / fern-inspired)
    float t = (y - 0.16f) / 0.80f;
    float width = 0.72f * std::sin(std::pow(clampf(t, 0.0f, 1.0f), 0.75f) * PI);
    // Add subtle serrated edge lobes
    width *= (1.0f + 0.08f * std::sin(t * 28.0f));
    float ax = std::abs(x);
    if (ax > width) return 0.0f;

    // Add 3 pairs of clean oval fenestration cutouts along the blade for dramatic light shafts
    for (int k = 0; k < 3; ++k) {
        float cy = 0.36f + k * 0.19f;
        float cx = 0.25f * (1.0f - 0.18f * k);
        float dx = (ax - cx) / 0.13f;
        float dy = (y - cy) / 0.042f;
        if (dx * dx + dy * dy < 1.0f) return 0.0f;
    }
    return 1.0f;
}

Vec3 Texture::eval_rgb(const Vec2& uv, float dudx, float dvdx,
                       float dudy, float dvdy,
                       TextureFilterMode filter) const {
    Vec2 suv(uv.x * uv_scale.x, uv.y * uv_scale.y);
    switch (type) {
        case TextureType::Constant:
            return color_a * scale_rgb;
        case TextureType::ImageColor: {
            if (!mipmap || mipmap->empty()) return color_a * scale_rgb;
            // Flip V for PBRT convention (v=0 bottom -> image y=0 top)
            Vec2 fuv(suv.x, 1.0f - suv.y);
            Vec3 c = mipmap->lookup(fuv,
                                    dudx * uv_scale.x, -dvdx * uv_scale.y,
                                    dudy * uv_scale.x, -dvdy * uv_scale.y,
                                    filter);
            return c * scale_rgb;
        }
        case TextureType::ImageGray: {
            float g = gray_img ? sample_gray_bilinear(*gray_img, suv) * float_param : float_param;
            return Vec3(g) * scale_rgb;
        }
        case TextureType::Checker: {
            int ix = static_cast<int>(std::floor(suv.x));
            int iy = static_cast<int>(std::floor(suv.y));
            return (((ix + iy) & 1) == 0 ? color_a : color_b) * scale_rgb;
        }
        case TextureType::ProceduralTravertine:
            return procedural_travertine_color(uv, float_param) * scale_rgb;
        case TextureType::ProceduralTravertineHeight: {
            float h = procedural_travertine_height(uv, float_param);
            return Vec3(h) * scale_rgb;
        }
        case TextureType::ProceduralRippleNormal:
            return procedural_ripple_normal_01(uv, uv_scale.x, float_param);
        case TextureType::ProceduralLeafAlpha: {
            float m = procedural_leaf_mask(uv);
            return Vec3(m);
        }
    }
    return color_a;
}

float Texture::eval_float(const Vec2& uv) const {
    Vec2 suv(uv.x * uv_scale.x, uv.y * uv_scale.y);
    switch (type) {
        case TextureType::Constant:
            return color_a.luminance() * float_param;
        case TextureType::ImageGray:
            return gray_img ? sample_gray_bilinear(*gray_img, suv) * float_param : float_param;
        case TextureType::ImageColor: {
            if (!mipmap || mipmap->empty()) return float_param;
            Vec2 fuv(suv.x, 1.0f - suv.y);
            return mipmap->lookup(fuv, 0, 0, 0, 0, TextureFilterMode::Bilinear).luminance() * float_param;
        }
        case TextureType::ProceduralTravertineHeight:
        case TextureType::ProceduralTravertine:
            return procedural_travertine_height(uv, float_param);
        case TextureType::ProceduralLeafAlpha:
            return procedural_leaf_mask(uv);
        default:
            return eval_rgb(uv).luminance();
    }
}

Vec2 Texture::finite_diff_step() const {
    if (type == TextureType::ImageGray && gray_img && !gray_img->empty()) {
        return Vec2(1.0f / static_cast<float>(gray_img->width),
                    1.0f / static_cast<float>(gray_img->height));
    }
    if (type == TextureType::ImageColor && mipmap && !mipmap->empty()) {
        return Vec2(1.0f / static_cast<float>(mipmap->base_width()),
                    1.0f / static_cast<float>(mipmap->base_height()));
    }
    return Vec2(0.001f, 0.001f);
}

float Texture::eval_mip_level(float dudx, float dvdx, float dudy, float dvdy,
                              TextureFilterMode filter) const {
    if (type == TextureType::ImageColor && mipmap && !mipmap->empty()) {
        return mipmap->compute_level(dudx * uv_scale.x, -dvdx * uv_scale.y,
                                     dudy * uv_scale.x, -dvdy * uv_scale.y,
                                     filter);
    }
    return 0.0f;
}

} // namespace pt
