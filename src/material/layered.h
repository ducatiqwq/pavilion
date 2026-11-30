#pragma once

#include "material/bsdf.h"

namespace pt {

// Optional Task B2 (Shuaize Liu): Physically-Based Multi-Layer Material
// Implements a stochastic 1D Monte Carlo random walk (Guo et al. 2018 / PBRT-v4 LayeredBxDF)
// between a dielectric microfacet top coating (IOR, roughness, thickness, Beer-Lambert absorption)
// and an underlying substrate BSDF (Diffuse stone/marble or Rough Conductor metal).

Vec3 eval_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                       const Vec3& wi, const Vec3& substrate_albedo, RNG& rng);

float pdf_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                       const Vec3& wi, const Vec3& substrate_albedo);

BSDFSample sample_layered_bsdf(const Material& mat, const SurfaceInteraction& si,
                               const Vec3& substrate_albedo, RNG& rng);

} // namespace pt
