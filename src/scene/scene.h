#pragma once

#include "accel/bvh.h"
#include "accel/primitive.h"
#include "camera/camera.h"
#include "light/envmap.h"
#include "light/light.h"
#include "material/bsdf.h"
#include "medium/medium.h"
#include "texture/texture.h"

#include <string>
#include <vector>

namespace pt {

class Scene {
public:
    std::vector<TriangleMesh> meshes;
    std::vector<Sphere> spheres;
    std::vector<ObjectTemplate> objects;
    std::vector<Instance> instances;

    std::vector<Texture> textures;
    std::vector<Material> materials;
    std::vector<PointLight> point_lights;
    std::vector<AreaLight> area_lights;
    std::vector<Medium> media;

    EnvMap envmap;
    bool has_envmap = false;
    Vec3 background_color = Vec3(0.0f);
    float default_exposure = 1.0f;
    bool has_dispersive_material = false;
    bool has_shadow_transparent = false;

    Camera camera;
    BVH bvh;

    // Convenience builders
    int add_texture(const Texture& t) { textures.push_back(t); return static_cast<int>(textures.size()) - 1; }
    int add_material(const Material& m) {
        if (m.dispersion.model != DispersionModel::None) has_dispersive_material = true;
        if (m.shadow_transparent) has_shadow_transparent = true;
        materials.push_back(m);
        return static_cast<int>(materials.size()) - 1;
    }
    int add_mesh(TriangleMesh mesh) { meshes.push_back(std::move(mesh)); return static_cast<int>(meshes.size()) - 1; }
    int add_sphere(const Sphere& s) { spheres.push_back(s); return static_cast<int>(spheres.size()) - 1; }
    int add_point_light(const Vec3& pos, const Vec3& intensity) {
        point_lights.push_back({pos, intensity});
        return static_cast<int>(point_lights.size()) - 1;
    }
    int add_area_light_quad(const Vec3& corner, const Vec3& u_edge, const Vec3& v_edge,
                            const Vec3& emission, bool two_sided = true);
    int add_area_light_sphere(const Vec3& center, float radius, const Vec3& emission);
    int add_medium(const Medium& m) { media.push_back(m); return static_cast<int>(media.size()) - 1; }

    // Procedural primitive helpers
    static TriangleMesh make_quad(const Vec3& p0, const Vec3& u_edge, const Vec3& v_edge,
                                  int mat_id, float uv_scale_u = 1.0f, float uv_scale_v = 1.0f,
                                  int alpha_tex_id = -1);
    static TriangleMesh make_box(const Vec3& bmin, const Vec3& bmax, int mat_id, float uv_scale = 1.0f);
    static TriangleMesh make_prism(const Vec3& center, float width, float height, float depth, int mat_id);
    static TriangleMesh make_uv_sphere_mesh(const Vec3& center, float radius, int mat_id, int segs = 32, int rings = 16);

    // Build / rebuild two-level BVH (BLAS for every ObjectTemplate + TLAS for scene)
    BVHBuildMetrics build_bvh(BVHSplitMethod method = BVHSplitMethod::SAH);

    // Alpha cutout callback helper (Task B10)
    bool eval_alpha_pass(int alpha_tex_id, const Vec2& uv) const;

    bool intersect(const Ray& ray, SurfaceInteraction& si,
                   bool enable_alpha_test = true, BVHStats* stats = nullptr) const;

    bool occluded(const Ray& ray,
                  bool enable_alpha_test = true, BVHStats* stats = nullptr) const;

    // Evaluates shadow visibility * transmittance through all active volumetric media
    Vec3 visibility_transmittance(const Ray& shadow_ray, bool enable_alpha_test,
                                  bool enable_volumes, RNG& rng, BVHStats* stats = nullptr) const;

    uint64_t total_triangle_count() const;
    uint64_t total_instanced_triangle_count() const;
};

} // namespace pt
