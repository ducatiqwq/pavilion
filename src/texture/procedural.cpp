#include "texture/procedural.h"

#include <cmath>
#include <cstdint>

namespace pt {

static inline float hash21(int ix, int iy) {
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u + static_cast<uint32_t>(iy) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

static inline float hash31(int ix, int iy, int iz) {
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u
               + static_cast<uint32_t>(iy) * 668265263u
               + static_cast<uint32_t>(iz) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

static inline float smooth5(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

float value_noise_2d(float x, float y) {
    int ix = static_cast<int>(std::floor(x));
    int iy = static_cast<int>(std::floor(y));
    float fx = smooth5(x - static_cast<float>(ix));
    float fy = smooth5(y - static_cast<float>(iy));

    float v00 = hash21(ix,     iy    );
    float v10 = hash21(ix + 1, iy    );
    float v01 = hash21(ix,     iy + 1);
    float v11 = hash21(ix + 1, iy + 1);
    return lerpf(lerpf(v00, v10, fx), lerpf(v01, v11, fx), fy);
}

float fbm_2d(float x, float y, int octaves, float lacunarity, float gain) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * value_noise_2d(x * freq, y * freq);
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

float value_noise_3d(const Vec3& p) {
    int ix = static_cast<int>(std::floor(p.x));
    int iy = static_cast<int>(std::floor(p.y));
    int iz = static_cast<int>(std::floor(p.z));
    float fx = smooth5(p.x - static_cast<float>(ix));
    float fy = smooth5(p.y - static_cast<float>(iy));
    float fz = smooth5(p.z - static_cast<float>(iz));

    float c000 = hash31(ix,     iy,     iz    );
    float c100 = hash31(ix + 1, iy,     iz    );
    float c010 = hash31(ix,     iy + 1, iz    );
    float c110 = hash31(ix + 1, iy + 1, iz    );
    float c001 = hash31(ix,     iy,     iz + 1);
    float c101 = hash31(ix + 1, iy,     iz + 1);
    float c011 = hash31(ix,     iy + 1, iz + 1);
    float c111 = hash31(ix + 1, iy + 1, iz + 1);

    float c00 = lerpf(c000, c100, fx);
    float c10 = lerpf(c010, c110, fx);
    float c01 = lerpf(c001, c101, fx);
    float c11 = lerpf(c011, c111, fx);
    return lerpf(lerpf(c00, c10, fy), lerpf(c01, c11, fy), fz);
}

float fbm_3d(const Vec3& p, int octaves, float lacunarity, float gain) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * value_noise_3d(p * freq);
        norm += amp;
        freq *= lacunarity;
        amp *= gain;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}

// Custom Barcelona Travertine Tile Texture (Basic Task B05)
static void travertine_eval(const Vec2& uv, float scale, Vec3& out_color, float& out_height) {
    // 2:1 rectangular ashlar travertine slabs (classic Mies van der Rohe courtyard pattern)
    float u = uv.x * scale * 2.0f;
    float v = uv.y * scale * 4.0f;
    int row = static_cast<int>(std::floor(v));
    float stagger = (row & 1) ? 0.5f : 0.0f;
    float us = u + stagger;
    int col = static_cast<int>(std::floor(us));

    float fu = us - std::floor(us);
    float fv = v - std::floor(v);

    // Distance to nearest tile border for crisp beveled mortar groove
    float du = std::min(fu, 1.0f - fu);
    float dv = std::min(fv, 1.0f - fv) * 0.5f; // compensate 2:1 aspect ratio
    float edge_dist = std::min(du, dv);
    constexpr float grout_w = 0.014f;
    constexpr float bevel_w = 0.028f;
    float tile_mask = clampf((edge_dist - grout_w) / (bevel_w - grout_w), 0.0f, 1.0f);
    tile_mask = tile_mask * tile_mask * (3.0f - 2.0f * tile_mask);

    // Per-tile deterministic seed so adjacent travertine slabs look cut from different quarry blocks
    float tile_h1 = hash21(col, row);
    float tile_h2 = hash21(col + 173, row - 91);
    float off_x = tile_h1 * 37.3f;
    float off_y = tile_h2 * 53.7f;

    // Domain-warped sedimentary travertine veins (horizontal bands with organic turbulence)
    float sx = (fu * 2.2f) + off_x;
    float sy = (fv * 6.5f) + off_y;
    float warp_x = fbm_2d(sx * 1.4f, sy * 0.9f, 4) * 1.3f;
    float warp_y = fbm_2d(sx * 1.1f + 9.2f, sy * 1.3f + 4.7f, 4) * 1.1f;

    float strata = std::sin((sy + warp_y * 2.2f) * 3.14159f + fbm_2d(sx + warp_x, sy, 5) * 4.2f);
    float vein = 0.5f + 0.5f * strata;
    float fine_grain = fbm_2d(sx * 6.0f + warp_x * 2.0f, sy * 10.0f, 4);

    // Characteristic travertine mineral cavities / pores
    float pore_n = fbm_2d(sx * 9.5f, sy * 18.0f + warp_y, 3);
    float pore = clampf((0.30f - pore_n) / 0.14f, 0.0f, 1.0f);

    // Linear warm Mediterranean travertine palette (cream -> golden sand -> darker mineral band)
    Vec3 c_cream(0.62f, 0.53f, 0.40f);
    Vec3 c_warm (0.48f, 0.38f, 0.26f);
    Vec3 c_vein (0.31f, 0.24f, 0.16f);
    Vec3 c_grout(0.14f, 0.12f, 0.10f);

    Vec3 stone = vlerp(c_warm, c_cream, clampf(vein * 0.75f + fine_grain * 0.25f, 0.0f, 1.0f));
    float dark_band = std::pow(1.0f - vein, 4.0f);
    stone = vlerp(stone, c_vein, dark_band * 0.55f);

    // Per-slab natural quarry variation (+-12% brightness, subtle warm/cool shift)
    float slab_var = 0.88f + 0.24f * tile_h1;
    Vec3 slab_tint(1.0f + 0.06f * (tile_h2 - 0.5f), 1.0f, 1.0f - 0.08f * (tile_h2 - 0.5f));
    stone = stone * slab_tint * slab_var;

    // Darken pores slightly
    stone = stone * (1.0f - 0.35f * pore);

    out_color = vlerp(c_grout, stone, tile_mask);
    out_height = tile_mask * (0.75f + 0.18f * fine_grain + 0.07f * vein - 0.28f * pore);
}

Vec3 procedural_travertine_color(const Vec2& uv, float scale) {
    Vec3 c;
    float h;
    travertine_eval(uv, scale, c, h);
    return c;
}

float procedural_travertine_height(const Vec2& uv, float scale) {
    Vec3 c;
    float h;
    travertine_eval(uv, scale, c, h);
    return h;
}

Vec3 procedural_ripple_normal_01(const Vec2& uv, float freq, float strength) {
    // Analytic gradient of multi-directional water waves + circular pool ripples
    float u = uv.x * TWO_PI * freq;
    float v = uv.y * TWO_PI * freq;
    float dhdu = 0.45f * std::cos(u + 0.7f * v)
               + 0.30f * 1.7f * std::cos(1.7f * u - 1.3f * v + 1.2f)
               - 0.20f * 2.5f * std::sin(2.5f * u + 2.1f * v + 0.4f)
               + 0.12f * 3.8f * std::cos(3.8f * u - 3.2f * v + 2.1f);
    float dhdv = 0.45f * 0.7f * std::cos(u + 0.7f * v)
               - 0.30f * 1.3f * std::cos(1.7f * u - 1.3f * v + 1.2f)
               - 0.20f * 2.1f * std::sin(2.5f * u + 2.1f * v + 0.4f)
               - 0.12f * 3.2f * std::cos(3.8f * u - 3.2f * v + 2.1f);
    Vec3 n = normalize(Vec3(-dhdu * strength, -dhdv * strength, 1.0f));
    return n * 0.5f + Vec3(0.5f);
}

float procedural_stone_relief_height(const Vec2& uv, float scale) {
    return procedural_travertine_height(uv, scale);
}

} // namespace pt
