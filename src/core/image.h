#pragma once

#include "core/math.h"
#include <string>
#include <vector>

namespace pt {

enum class ToneMapMode {
    ACES = 0,
    Reinhard = 1,
    Clamp = 2
};

struct Image {
    int width = 0;
    int height = 0;
    std::vector<Vec3> pixels; // Row-major, top-to-bottom (y=0 is top)

    Image() = default;
    Image(int w, int h, const Vec3& fill = Vec3(0.0f))
        : width(w), height(h), pixels(static_cast<size_t>(w) * h, fill) {}

    bool empty() const { return width <= 0 || height <= 0 || pixels.empty(); }

    Vec3& at(int x, int y) { return pixels[static_cast<size_t>(y) * width + x]; }
    const Vec3& at(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x]; }

    // Pure-C++ loaders (PFM, Radiance HDR, PPM P6)
    bool load_pfm(const std::string& path);
    bool load_hdr(const std::string& path);
    bool load_ppm(const std::string& path);
    bool load_auto(const std::string& path);

    // Pure-C++ writers (PFM linear HDR, PPM, and zero-dependency standard PNG)
    bool save_pfm(const std::string& path) const;
    bool save_ppm(const std::string& path, float exposure = 1.0f, ToneMapMode tm = ToneMapMode::ACES) const;
    bool save_png(const std::string& path, float exposure = 1.0f, ToneMapMode tm = ToneMapMode::ACES) const;
};

struct GrayImage {
    int width = 0;
    int height = 0;
    std::vector<float> pixels;

    GrayImage() = default;
    GrayImage(int w, int h, float fill = 0.0f)
        : width(w), height(h), pixels(static_cast<size_t>(w) * h, fill) {}

    bool empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
    float& at(int x, int y) { return pixels[static_cast<size_t>(y) * width + x]; }
    float at(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x]; }

    bool load_pfm(const std::string& path);
};

Vec3 tonemap_pixel(const Vec3& lin_rgb, float exposure, ToneMapMode mode);

} // namespace pt
