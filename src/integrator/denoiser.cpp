#include "integrator/denoiser.h"

#include <algorithm>
#include <cmath>
#include <omp.h>

namespace pt {

void denoise_atrous_gbuffer(Image& color, const GBuffer& gb,
                            int num_passes, float phi_illum) {
    int w = color.width;
    int h = color.height;
    if (w <= 0 || h <= 0 || gb.width != w || gb.height != h) return;
    size_t n = static_cast<size_t>(w) * h;

    // 1) Albedo demodulation: separate smooth illumination from high-frequency texture albedo
    //    For sky / emissive / pure glass / chrome (gb.is_spec == 1), albedo is Vec3(1) => untouched.
    std::vector<Vec3> illum(n);
    std::vector<Vec3> denom(n);
    std::vector<float> var_buf(n);

    #pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            Vec3 c = vmax(color.at(x, y), Vec3(0.0f));
            Vec3 d = (gb.surf_cls[idx] != 0) ? Vec3(1.0f) : vmax(gb.albedo[idx], Vec3(0.06f));
            denom[idx] = d;
            illum[idx] = c / d;

            float d_lum = std::max(0.06f, d.luminance());
            var_buf[idx] = gb.mean_var[idx] / (d_lum * d_lum);
        }
    }

    // 2) Geometry-aware 3x3 firefly outlier guard on demodulated illumination:
    //    Clamps ONLY isolated single-pixel spikes that sit on the SAME smooth surface
    //    (same class, normal & depth), preventing any outlier from blooming during À-Trous
    //    while keeping sky, direct lantern flames, and multi-pixel lamps 100% untouched!
    std::vector<Vec3> cleaned = illum;
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            uint8_t cls = gb.surf_cls[idx];
            if (cls == 1) continue; // Never clamp sky or direct emissive sources

            const Vec3& nc = gb.normal[idx];
            float zc = gb.depth[idx];
            float lc = illum[idx].luminance();
            if (lc <= 1e-6f) continue;

            float nbr_lums[9];
            int cnt = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                int yy = y + dy;
                if (yy < 0 || yy >= h) continue;
                for (int dx = -1; dx <= 1; ++dx) {
                    if (dx == 0 && dy == 0) continue;
                    int xx = x + dx;
                    if (xx < 0 || xx >= w) continue;
                    size_t q = static_cast<size_t>(yy) * w + xx;
                    if (gb.surf_cls[q] != cls) continue;
                    if (dot(nc, gb.normal[q]) < 0.85f) continue;
                    if (std::abs(zc - gb.depth[q]) > 0.15f * std::max(0.25f, zc)) continue;
                    nbr_lums[cnt++] = illum[q].luminance();
                }
            }
            if (cnt >= 4) {
                std::sort(nbr_lums, nbr_lums + cnt);
                float med = nbr_lums[cnt / 2];
                float mult = (cls == 2) ? 2.3f : 2.1f;
                float add_eps = (cls == 2) ? 0.020f : 0.030f;
                float hi_cap = std::max(med * mult, med + add_eps);
                if (lc > hi_cap) {
                    cleaned[idx] = illum[idx] * (hi_cap / lc);
                }
            }
        }
    }
    illum.swap(cleaned);

    // 3) Multi-pass Edge-Avoiding À-Trous Wavelet Filter (5x5 B3-spline kernel)
    static constexpr float K1D[5] = {1.0f / 16.0f, 1.0f / 4.0f, 3.0f / 8.0f, 1.0f / 4.0f, 1.0f / 16.0f};
    std::vector<Vec3> next_illum(n);
    std::vector<float> next_var(n);

    for (int pass = 0; pass < num_passes; ++pass) {
        int step = 1 << pass; // 1, 2, 4, ...

        #pragma omp parallel for schedule(static)
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                size_t idx = static_cast<size_t>(y) * w + x;
                uint8_t cls = gb.surf_cls[idx];

                // Never filter sky / direct emissive lights
                if (cls == 1) {
                    next_illum[idx] = illum[idx];
                    next_var[idx] = var_buf[idx];
                    continue;
                }

                const Vec3& ic = illum[idx];
                const Vec3& nc = gb.normal[idx];
                const Vec3& ac = gb.albedo[idx];
                float zc = gb.depth[idx];
                float lc = ic.luminance();

                // Estimate local variance via 3x3 Gaussian average (SVGF stabilization)
                float v_filt = 0.0f, v_wsum = 0.0f;
                for (int dy = -1; dy <= 1; ++dy) {
                    int yy = std::clamp(y + dy, 0, h - 1);
                    for (int dx = -1; dx <= 1; ++dx) {
                        int xx = std::clamp(x + dx, 0, w - 1);
                        float kw = (dx == 0 && dy == 0) ? 0.25f : ((dx == 0 || dy == 0) ? 0.125f : 0.0625f);
                        v_filt += kw * var_buf[static_cast<size_t>(yy) * w + xx];
                        v_wsum += kw;
                    }
                }
                float std_dev = std::sqrt(std::max(0.0f, v_filt / std::max(1e-8f, v_wsum)));
                // Tighter edge-stopping on glass/water so reflections & ripples stay crisp
                float phi_eff = (cls == 2) ? (phi_illum * 0.65f) : phi_illum;
                float sigma_l = phi_eff * std_dev + 1e-5f;
                float inv_sigma_z = 1.0f / (0.035f * std::max(0.15f, zc) * static_cast<float>(step));
                float inv_2sigma_a2 = 1.0f / (2.0f * 0.14f * 0.14f);

                Vec3 sum_c = ic * (K1D[2] * K1D[2]);
                float sum_v = var_buf[idx] * (K1D[2] * K1D[2]) * (K1D[2] * K1D[2]);
                float sum_w = K1D[2] * K1D[2];

                for (int ky = -2; ky <= 2; ++ky) {
                    int yy = y + ky * step;
                    if (yy < 0 || yy >= h) continue;
                    for (int kx = -2; kx <= 2; ++kx) {
                        if (kx == 0 && ky == 0) continue;
                        int xx = x + kx * step;
                        if (xx < 0 || xx >= w) continue;

                        size_t q = static_cast<size_t>(yy) * w + xx;
                        if (gb.surf_cls[q] != cls) continue;

                        // Normal edge-stopping (sharply stops across corners & surface creases)
                        float ndot = std::max(0.0f, dot(nc, gb.normal[q]));
                        if (ndot < 0.70f) continue;
                        float wn = std::pow(ndot, 32.0f);

                        // Depth edge-stopping (sharply stops across silhouettes & slats)
                        float dz = std::abs(zc - gb.depth[q]);
                        float wz = std::exp(-dz * inv_sigma_z);

                        // Albedo edge-stopping (stops across distinct materials)
                        Vec3 da = ac - gb.albedo[q];
                        float wa = std::exp(-da.length_sq() * inv_2sigma_a2);

                        // SVGF variance-adaptive illumination edge-stopping
                        float dl = std::abs(lc - illum[q].luminance());
                        float wl = std::exp(-dl / sigma_l);

                        float w_tot = K1D[ky + 2] * K1D[kx + 2] * wn * wz * wa * wl;
                        sum_c += illum[q] * w_tot;
                        sum_v += var_buf[q] * (w_tot * w_tot);
                        sum_w += w_tot;
                    }
                }

                float inv_w = 1.0f / std::max(1e-10f, sum_w);
                next_illum[idx] = sum_c * inv_w;
                next_var[idx] = sum_v * (inv_w * inv_w);
            }
        }
        illum.swap(next_illum);
        var_buf.swap(next_var);
    }

    // 4) Albedo remodulation: restore 100% crisp texture & surface detail
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            color.at(x, y) = vmax(illum[idx] * denom[idx], Vec3(0.0f));
        }
    }
}

} // namespace pt
