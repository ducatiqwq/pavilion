#pragma once

#include "core/image.h"
#include "core/math.h"
#include <vector>

namespace pt {

// Per-pixel primary G-buffer + Welford variance guide for edge-preserving denoising
struct GBuffer {
    int width = 0;
    int height = 0;
    std::vector<Vec3> albedo;     // Demodulation reflectance (Vec3(1) for sky/specular/emissive)
    std::vector<Vec3> normal;     // Unit primary shading normal (Vec3(0) for sky miss)
    std::vector<float> depth;     // Primary linear hit distance (1e4 for sky miss)
    std::vector<float> mean_var;  // Estimated variance of pixel mean luminance: Var(L) / N
    std::vector<uint8_t> surf_cls; // 0 = diffuse/rough (demodulate), 1 = sky/emissive (skip), 2 = glass/water/chrome (tight filter)

    void resize(int w, int h) {
        width = w;
        height = h;
        size_t n = static_cast<size_t>(w) * h;
        albedo.assign(n, Vec3(1.0f));
        normal.assign(n, Vec3(0.0f));
        depth.assign(n, 1e4f);
        mean_var.assign(n, 0.0f);
        surf_cls.assign(n, 1);
    }
};

// Pure-C++17 Albedo-Demodulated, Variance-Guided Edge-Avoiding À-Trous Wavelet Denoiser
// (Dammertz et al. 2010 + Schied et al. 2017 SVGF edge-stopping & albedo demodulation).
// Preserves sharp textures, architectural geometry edges, chrome highlights & water ripples
// while removing residual Monte Carlo indirect-illumination noise.
void denoise_atrous_gbuffer(Image& color, const GBuffer& gb,
                            int num_passes = 3, float phi_illum = 2.8f);

} // namespace pt
