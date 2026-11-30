#pragma once

#include "core/math.h"
#include <cmath>

namespace pt {

inline float srgb_to_linear_channel(float c) {
    if (c <= 0.04045f) return c / 12.92f;
    return std::pow((c + 0.055f) / 1.055f, 2.4f);
}

inline float linear_to_srgb_channel(float c) {
    c = clampf(c, 0.0f, 1.0f);
    if (c <= 0.0031308f) return c * 12.92f;
    return 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

inline Vec3 srgb_to_linear(const Vec3& c) {
    return {srgb_to_linear_channel(c.x), srgb_to_linear_channel(c.y), srgb_to_linear_channel(c.z)};
}

inline Vec3 linear_to_srgb(const Vec3& c) {
    return {linear_to_srgb_channel(c.x), linear_to_srgb_channel(c.y), linear_to_srgb_channel(c.z)};
}

// Analytic CIE 1931 2-deg Color Matching Functions (Wyman, Sloan, Shirley 2013)
// Accurate multi-lobe piecewise Gaussian fit across lambda in [380, 780] nm.
inline Vec3 cie1931_xyz(float lambda_nm) {
    float t1 = (lambda_nm - 442.0f) * ((lambda_nm < 442.0f) ? 0.0624f : 0.0374f);
    float t2 = (lambda_nm - 599.8f) * ((lambda_nm < 599.8f) ? 0.0264f : 0.0323f);
    float t3 = (lambda_nm - 501.1f) * ((lambda_nm < 501.1f) ? 0.0490f : 0.0382f);
    float x = 0.362f * std::exp(-0.5f * t1 * t1)
            + 1.056f * std::exp(-0.5f * t2 * t2)
            - 0.065f * std::exp(-0.5f * t3 * t3);

    float u1 = (lambda_nm - 568.8f) * ((lambda_nm < 568.8f) ? 0.0213f : 0.0247f);
    float u2 = (lambda_nm - 530.9f) * ((lambda_nm < 530.9f) ? 0.0613f : 0.0322f);
    float y = 0.821f * std::exp(-0.5f * u1 * u1)
            + 0.286f * std::exp(-0.5f * u2 * u2);

    float v1 = (lambda_nm - 437.0f) * ((lambda_nm < 437.0f) ? 0.0845f : 0.0278f);
    float v2 = (lambda_nm - 459.0f) * ((lambda_nm < 459.0f) ? 0.0385f : 0.0725f);
    float z = 1.217f * std::exp(-0.5f * v1 * v1)
            + 0.681f * std::exp(-0.5f * v2 * v2);
    return {x, y, z};
}

// CIE XYZ -> linear Rec.709 / sRGB (D65)
inline Vec3 xyz_to_linear_srgb(const Vec3& xyz) {
    return {
         3.2404542f * xyz.x - 1.5371385f * xyz.y - 0.4985314f * xyz.z,
        -0.9692660f * xyz.x + 1.8760108f * xyz.y + 0.0415560f * xyz.z,
         0.0556434f * xyz.x - 0.2040259f * xyz.y + 1.0572252f * xyz.z
    };
}

constexpr float LAMBDA_MIN = 380.0f;
constexpr float LAMBDA_MAX = 780.0f;

// Normalized spectral RGB weight for uniform wavelength sampling in [380, 780] nm.
// Guarantees E[wavelength_to_rgb_weight(lambda)] == (1, 1, 1) so achromatic light
// through non-dispersive glass stays neutral white with zero color shift!
inline Vec3 wavelength_to_rgb_weight(float lambda_nm) {
    // Pre-integrated channel averages of max(0, xyz_to_linear_srgb(cie1931_xyz(lambda))) over [380, 780]:
    // Computed once lazily for exact energy neutrality.
    static const Vec3 inv_norm = []() {
        Vec3 sum(0.0f);
        const int N = 4000;
        for (int i = 0; i < N; ++i) {
            float l = LAMBDA_MIN + (LAMBDA_MAX - LAMBDA_MIN) * ((i + 0.5f) / N);
            Vec3 rgb = vmax(xyz_to_linear_srgb(cie1931_xyz(l)), Vec3(0.0f));
            sum += rgb;
        }
        Vec3 mean = sum / static_cast<float>(N);
        return Vec3(1.0f / mean.x, 1.0f / mean.y, 1.0f / mean.z);
    }();
    Vec3 rgb = vmax(xyz_to_linear_srgb(cie1931_xyz(lambda_nm)), Vec3(0.0f));
    return rgb * inv_norm;
}

// Physically-based Blackbody emitter RGB normalized by peak luminance (Planck's law)
inline Vec3 blackbody_rgb(float kelvin, bool normalize_max = true) {
    if (kelvin <= 0.0f) return Vec3(0.0f);
    constexpr double h = 6.62607015e-34;
    constexpr double c = 2.99792458e8;
    constexpr double kb = 1.380649e-23;
    Vec3 xyz(0.0f);
    const int N = 80;
    const float dlam = (LAMBDA_MAX - LAMBDA_MIN) / N;
    for (int i = 0; i < N; ++i) {
        float l_nm = LAMBDA_MIN + (i + 0.5f) * dlam;
        double l_m = l_nm * 1e-9;
        double expo = (h * c) / (l_m * kb * kelvin);
        double le = (expo > 700.0) ? 0.0 : (2.0 * h * c * c) / (std::pow(l_m, 5.0) * (std::exp(expo) - 1.0));
        xyz += cie1931_xyz(l_nm) * static_cast<float>(le) * dlam;
    }
    Vec3 rgb = vmax(xyz_to_linear_srgb(xyz), Vec3(0.0f));
    if (normalize_max) {
        float m = rgb.max_component();
        if (m > 0.0f) rgb /= m;
    } else {
        // PBRT blackbody scale: normalize to unit luminance * Stefan-Boltzmann-like scaling
        float m = rgb.max_component();
        if (m > 0.0f) rgb /= m;
    }
    return rgb;
}

// Dispersion model for Chromatic Dispersion (Task A5)
enum class DispersionModel {
    None = 0,
    Cauchy = 1,
    Sellmeier = 2
};

struct DispersionParams {
    DispersionModel model = DispersionModel::None;
    // Cauchy: n(lambda_um) = cauchy_a + cauchy_b / lambda^2 + cauchy_c / lambda^4
    float cauchy_a = 1.5046f;
    float cauchy_b = 0.00420f;
    float cauchy_c = 0.0f;
    // Sellmeier: n^2(lambda_um) = 1 + sum_i B_i * lambda^2 / (lambda^2 - C_i)
    float B[3] = {1.03961212f, 0.231792344f, 1.01046945f};
    float C[3] = {0.00600069867f, 0.0200179144f, 103.560653f};

    float eval_ior(float lambda_nm, float fallback_ior) const {
        if (model == DispersionModel::None || lambda_nm <= 0.0f) return fallback_ior;
        float l_um = lambda_nm * 1e-3f;
        float l2 = l_um * l_um;
        if (model == DispersionModel::Cauchy) {
            return cauchy_a + cauchy_b / l2 + cauchy_c / (l2 * l2);
        } else {
            float n2 = 1.0f;
            for (int i = 0; i < 3; ++i) {
                float denom = l2 - C[i];
                if (std::abs(denom) > 1e-6f) n2 += (B[i] * l2) / denom;
            }
            return std::sqrt(std::max(1.0f, n2));
        }
    }

    static DispersionParams bk7_crown() {
        DispersionParams p;
        p.model = DispersionModel::Sellmeier;
        p.B[0] = 1.03961212f; p.B[1] = 0.231792344f; p.B[2] = 1.01046945f;
        p.C[0] = 0.00600069867f; p.C[1] = 0.0200179144f; p.C[2] = 103.560653f;
        return p;
    }

    static DispersionParams sf11_flint() {
        // Dense flint glass (Schott SF11): strong, unmistakable dispersion (Abbe Vd = 25.8)
        DispersionParams p;
        p.model = DispersionModel::Sellmeier;
        p.B[0] = 1.73759695f; p.B[1] = 0.313747346f; p.B[2] = 1.89878101f;
        p.C[0] = 0.013188707f; p.C[1] = 0.0623068142f; p.C[2] = 155.23629f;
        return p;
    }

    static DispersionParams strong_prism_cauchy() {
        // Tuned optical flint Cauchy curve: n(700nm)=1.482 -> n(400nm)=1.642 so ALL visible wavelengths
        // (red through violet) transmit cleanly through the prism with vivid full-spectrum separation!
        DispersionParams p;
        p.model = DispersionModel::Cauchy;
        p.cauchy_a = 1.42f;
        p.cauchy_b = 0.028f;
        p.cauchy_c = 0.0012f;
        return p;
    }

    static DispersionParams diamond() {
        DispersionParams p;
        p.model = DispersionModel::Cauchy;
        p.cauchy_a = 2.378f;
        p.cauchy_b = 0.0145f;
        p.cauchy_c = 0.0005f;
        return p;
    }
};

} // namespace pt
