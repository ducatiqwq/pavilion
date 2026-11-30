#pragma once

#include "core/image.h"
#include "core/math.h"
#include <vector>

namespace pt {

enum class TextureFilterMode {
    Point = 0,
    Bilinear = 1,
    Trilinear = 2,
    EWA = 3        // Optional Task A4: Adaptive Anisotropic Elliptically Weighted Average
};

// Mipmap pyramid supporting Point, Bilinear, Isotropic Trilinear, and Adaptive Anisotropic EWA (Task A4)
class MipMap {
public:
    MipMap() = default;
    explicit MipMap(const Image& img, float max_anisotropy = 8.0f);

    void build(const Image& img, float max_anisotropy = 8.0f);
    bool empty() const { return pyramid_.empty(); }
    int num_levels() const { return static_cast<int>(pyramid_.size()); }
    int base_width() const { return pyramid_.empty() ? 0 : pyramid_[0].width; }
    int base_height() const { return pyramid_.empty() ? 0 : pyramid_[0].height; }

    Vec3 lookup(const Vec2& uv, float dudx, float dvdx, float dudy, float dvdy,
                TextureFilterMode mode = TextureFilterMode::EWA) const;

    // Diagnostic: returns chosen floating-point mip level for false-color heatmap visualization
    float compute_level(float dudx, float dvdx, float dudy, float dvdy,
                        TextureFilterMode mode) const;

private:
    Vec3 texel(int level, int x, int y) const;
    Vec3 sample_bilinear(int level, const Vec2& uv) const;
    Vec3 sample_ewa(int level, const Vec2& uv, const Vec2& dst0, const Vec2& dst1) const;

    std::vector<Image> pyramid_;
    float max_anisotropy_ = 8.0f;
    static constexpr int WEIGHT_LUT_SIZE = 128;
    float weight_lut_[WEIGHT_LUT_SIZE];
};

} // namespace pt
