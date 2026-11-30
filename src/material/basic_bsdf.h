#pragma once

#include "material/bsdf.h"

namespace pt {

// Basic BSDFs (Tasks B01, B02, A5, plus Conductor & DiffuseTransmission)
Vec3 eval_basic_bsdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
                     const Vec3& albedo, const Vec3& trans_col, const BSDFEvalContext& ctx);
float pdf_basic_bsdf(const Material& mat, const SurfaceInteraction& si, const Vec3& wi,
                     const Vec3& albedo, const Vec3& trans_col);
BSDFSample sample_basic_bsdf(const Material& mat, const SurfaceInteraction& si,
                             const Vec3& albedo, const Vec3& trans_col,
                             const BSDFEvalContext& ctx, RNG& rng);

} // namespace pt
