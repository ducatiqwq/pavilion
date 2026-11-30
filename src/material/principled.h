#pragma once

#include "material/bsdf.h"

namespace pt {

// Optional Task B1 (Shuaize Liu): Disney / Principled BSDF
// Combines Burley retro-reflective diffuse, GGX metallic/dielectric specular
// with VNDF importance sampling (Heitz 2018), grazing sheen, and optional clearcoat.
Vec3 eval_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                          const Vec3& wi, const Vec3& base_color);

float pdf_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                          const Vec3& wi, const Vec3& base_color);

BSDFSample sample_principled_bsdf(const Material& mat, const SurfaceInteraction& si,
                                  const Vec3& base_color, RNG& rng);

} // namespace pt
