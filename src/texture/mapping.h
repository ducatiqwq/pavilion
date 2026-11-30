#pragma once

#include "core/ray.h"
#include "texture/texture.h"

namespace pt {

// Tangent-space Normal Mapping (Optional Task B3)
// Builds orthonormal TBN frame from si.ns and si.dpdu/si.dpdv, samples tangent-space
// normal map RGB in [0,1]^3 -> [-1,1]^3, scales xy by strength, and updates si.ns.
void apply_normal_map(SurfaceInteraction& si, const Texture& normal_tex, float strength = 1.0f);

// Displaced-tangent Height / Bump Mapping (Optional Task B4)
// Evaluates central finite differences (dh/du, dh/dv) of scalar height texture and
// perturbs shading normal via Blinn/PBRT displaced tangent cross-product.
void apply_bump_map(SurfaceInteraction& si, const Texture& height_tex, float bump_scale = 0.01f);

} // namespace pt
