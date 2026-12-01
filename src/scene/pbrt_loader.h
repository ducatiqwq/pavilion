#pragma once

#include "scene/scene.h"
#include <string>

namespace pt {

struct PbrtLoadOptions {
    std::string assets_root = "assets";
    std::string cache_root = "assets/cache";
    std::string envmap_override;          // Optional override path for HDR envmap (e.g. sky_warm.pfm)
    EnvMapProjection env_proj_override = EnvMapProjection::Octahedral;
    bool override_env_proj = false;
    bool use_procedural_travertine = false; // Optional showcase blending custom procedural travertine
    bool add_courtyard_plants = false;      // Optional extra foreground alpha-masked plant cards
    bool load_trees = true;                 // Toggle instanced background birch/linden trees
    bool basic_only = false;                // Strictly Basic Tasks (B01-B10) only: no HDR envmap, Principled, Layered, Normal/Bump
};

// Pure C++17 PBRT-v4 subset scene loader for barcelona-pavilion (Task B03)
bool load_pbrt_scene(const std::string& pbrt_file, Scene& scene, const PbrtLoadOptions& opts = {});

} // namespace pt
