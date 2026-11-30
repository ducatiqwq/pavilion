#pragma once

#include "core/image.h"
#include "core/math.h"
#include "texture/mipmap.h"
#include <memory>
#include <string>

namespace pt {

enum class TextureType {
    Constant = 0,
    ImageColor = 1,
    ImageGray = 2,
    Checker = 3,
    ProceduralTravertine = 4,
    ProceduralTravertineHeight = 5,
    ProceduralRippleNormal = 6,
    ProceduralLeafAlpha = 7
};

class Texture {
public:
    TextureType type = TextureType::Constant;
    Vec3 color_a = Vec3(1.0f);
    Vec3 color_b = Vec3(0.1f);
    Vec3 scale_rgb = Vec3(1.0f);
    Vec2 uv_scale = Vec2(1.0f, 1.0f);
    float float_param = 1.0f;

    std::shared_ptr<MipMap> mipmap;
    std::shared_ptr<GrayImage> gray_img;

    static Texture make_constant(const Vec3& c) {
        Texture t;
        t.type = TextureType::Constant;
        t.color_a = c;
        return t;
    }

    static Texture make_checker(const Vec3& a, const Vec3& b, float scale = 8.0f) {
        Texture t;
        t.type = TextureType::Checker;
        t.color_a = a;
        t.color_b = b;
        t.uv_scale = Vec2(scale, scale);
        return t;
    }

    static Texture make_travertine(float scale = 1.0f) {
        Texture t;
        t.type = TextureType::ProceduralTravertine;
        t.float_param = scale;
        return t;
    }

    static Texture make_travertine_height(float scale = 1.0f) {
        Texture t;
        t.type = TextureType::ProceduralTravertineHeight;
        t.float_param = scale;
        return t;
    }

    static Texture make_ripple_normal(float freq = 6.0f, float strength = 0.35f) {
        Texture t;
        t.type = TextureType::ProceduralRippleNormal;
        t.uv_scale = Vec2(freq, freq);
        t.float_param = strength;
        return t;
    }

    static Texture make_image_color(std::shared_ptr<MipMap> mm, const Vec3& scale = Vec3(1.0f),
                                    const Vec2& uv_sc = Vec2(1.0f, 1.0f)) {
        Texture t;
        t.type = TextureType::ImageColor;
        t.mipmap = std::move(mm);
        t.scale_rgb = scale;
        t.uv_scale = uv_sc;
        return t;
    }

    static Texture make_image_gray(std::shared_ptr<GrayImage> gi, float scale = 1.0f,
                                   const Vec2& uv_sc = Vec2(1.0f, 1.0f)) {
        Texture t;
        t.type = TextureType::ImageGray;
        t.gray_img = std::move(gi);
        t.float_param = scale;
        t.uv_scale = uv_sc;
        return t;
    }

    static Texture make_procedural_leaf_alpha() {
        Texture t;
        t.type = TextureType::ProceduralLeafAlpha;
        return t;
    }

    Vec3 eval_rgb(const Vec2& uv, float dudx = 0.0f, float dvdx = 0.0f,
                  float dudy = 0.0f, float dvdy = 0.0f,
                  TextureFilterMode filter = TextureFilterMode::EWA) const;

    float eval_float(const Vec2& uv) const;

    // Texel step size for height/bump finite differences (Task B4)
    Vec2 finite_diff_step() const;

    // For Task A4 mip-level visualization
    float eval_mip_level(float dudx, float dvdx, float dudy, float dvdy,
                         TextureFilterMode filter) const;
};

} // namespace pt
