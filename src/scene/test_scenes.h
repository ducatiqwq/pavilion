#pragma once

#include "scene/scene.h"
#include <string>

namespace pt {

struct SceneBuildParams {
    std::string light_mode = "area_large"; // point | area_small | area_large
    std::string vol_field = "cloud";       // homo | exp | cloud | mist | plume | surface_ref
    std::string env_proj = "octahedral";   // octahedral | latlong
    float vol_density = 0.14f;
    float vol_g = 0.45f;
    float bump_scale = 0.035f;
    float normal_strength = 1.0f;
    bool procedural_travertine = false;
    bool load_trees = true;
};

// Build any built-in validation scene or Barcelona Pavilion scene variant by name.
bool build_named_scene(const std::string& name, Scene& scene, const SceneBuildParams& params = {});

void print_available_scenes();

} // namespace pt
