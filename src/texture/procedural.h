#pragma once

#include "core/math.h"

namespace pt {

// Pure C++ procedural noise & custom non-trivial Barcelona Travertine stone texture (Task B05)
// Also provides 3D Perlin/fBM noise for Inhomogeneous Volumes (Task B6).

float value_noise_2d(float x, float y);
float fbm_2d(float x, float y, int octaves = 5, float lacunarity = 2.02f, float gain = 0.5f);

float value_noise_3d(const Vec3& p);
float fbm_3d(const Vec3& p, int octaves = 4, float lacunarity = 2.0f, float gain = 0.5f);

// Custom non-trivial procedural architectural travertine tile texture:
// - Staggered ashlar stone tile courses with recessed mortar seams
// - Per-tile natural warm travertine hue/value variation
// - Domain-warped stratified sedimentary veining + mineral travertine pores
Vec3 procedural_travertine_color(const Vec2& uv, float scale = 1.0f);
float procedural_travertine_height(const Vec2& uv, float scale = 1.0f);

// Procedural tangent-space water ripple normal (in [0, 1]^3 encoding) for Normal Mapping tests (Task B3)
Vec3 procedural_ripple_normal_01(const Vec2& uv, float freq = 6.0f, float strength = 0.45f);

// Procedural architectural cobble/brick relief height in [0, 1] for Height/Bump Mapping tests (Task B4)
float procedural_stone_relief_height(const Vec2& uv, float scale = 4.0f);

} // namespace pt
