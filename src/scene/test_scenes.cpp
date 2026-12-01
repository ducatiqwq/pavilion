#include "scene/test_scenes.h"
#include "scene/pbrt_loader.h"
#include "core/spectrum.h"

#include <cmath>
#include <iostream>

namespace pt {

namespace {

// Helper: load a cached PFM texture into scene as a MipMap color texture
int load_cached_color_tex(Scene& s, const std::string& pfm_path,
                          const Vec3& scale = Vec3(1.0f), const Vec2& uv_sc = Vec2(1.0f, 1.0f)) {
    Image img;
    if (!img.load_pfm(pfm_path)) return -1;
    auto mm = std::make_shared<MipMap>(img, 8.0f);
    return s.add_texture(Texture::make_image_color(mm, scale, uv_sc));
}

int load_cached_gray_tex(Scene& s, const std::string& pfm_path,
                         float scale = 1.0f, const Vec2& uv_sc = Vec2(1.0f, 1.0f)) {
    auto gi = std::make_shared<GrayImage>();
    if (!gi->load_pfm(pfm_path)) return -1;
    return s.add_texture(Texture::make_image_gray(gi, scale, uv_sc));
}

// Helper: create a crisp 512x512 rasterized high-frequency checkerboard MipMap image (for Task A4)
int make_raster_checker_mipmap(Scene& s, int res = 512, int tiles = 16, const Vec2& uv_sc = Vec2(1.0f, 1.0f)) {
    Image img(res, res);
    int cell = std::max(1, res / tiles);
    for (int y = 0; y < res; ++y) {
        for (int x = 0; x < res; ++x) {
            bool dark = (((x / cell) + (y / cell)) & 1) != 0;
            // Subtle accent grid line every 4 tiles for visual clarity
            bool border = ((x % (cell * 4)) < 2) || ((y % (cell * 4)) < 2);
            if (border) img.at(x, y) = Vec3(0.65f, 0.22f, 0.14f);
            else img.at(x, y) = dark ? Vec3(0.06f, 0.07f, 0.09f) : Vec3(0.86f, 0.84f, 0.78f);
        }
    }
    auto mm = std::make_shared<MipMap>(img, 8.0f);
    return s.add_texture(Texture::make_image_color(mm, Vec3(1.0f), uv_sc));
}

// Helper: create a soft studio HDR envmap in-memory (gradient sky + overhead softboxes)
void setup_studio_envmap(Scene& s, float intensity = 1.0f) {
    int w = 256, h = 128;
    Image env(w, h);
    for (int y = 0; y < h; ++y) {
        float v = (y + 0.5f) / h;
        float theta = v * PI;
        for (int x = 0; x < w; ++x) {
            float u = (x + 0.5f) / w;
            float phi = u * TWO_PI;
            Vec3 d(std::sin(theta) * std::cos(phi), std::sin(theta) * std::sin(phi), std::cos(theta));
            // Smooth studio dome gradient (z = up in light space -> rotated to +Y in world)
            float up = clampf(d.z * 0.5f + 0.5f, 0.0f, 1.0f);
            Vec3 col = vlerp(Vec3(0.08f, 0.09f, 0.11f), Vec3(0.32f, 0.36f, 0.44f), up);
            // Warm key softbox
            Vec3 key_dir = normalize(Vec3(0.65f, 0.45f, 0.62f));
            if (dot(d, key_dir) > 0.91f) col += Vec3(6.5f, 5.8f, 4.9f);
            // Cool rim softbox
            Vec3 rim_dir = normalize(Vec3(-0.70f, -0.35f, 0.52f));
            if (dot(d, rim_dir) > 0.92f) col += Vec3(2.8f, 3.6f, 5.0f);
            env.at(x, y) = col * intensity;
        }
    }
    Transform l2w = Transform::rotate(-90.0f, Vec3(1, 0, 0));
    s.envmap.init_from_image(env, EnvMapProjection::LatLong, l2w, Vec3(1.0f));
    s.has_envmap = true;
}

// 1) Basic Materials Joint Test (B01 Diffuse + Mirror + B02 Dielectric Glass)
void build_basic_materials(Scene& s) {
    int chk_tex = s.add_texture(Texture::make_checker(Vec3(0.75f, 0.72f, 0.66f), Vec3(0.16f, 0.17f, 0.19f), 14.0f));
    Material floor_mat;
    floor_mat.type = MaterialType::Diffuse;
    floor_mat.albedo_tex = chk_tex;
    int m_floor = s.add_material(floor_mat);

    Material back_mat;
    back_mat.type = MaterialType::Diffuse;
    back_mat.base_color = Vec3(0.62f, 0.64f, 0.68f);
    int m_back = s.add_material(back_mat);

    Material diff_mat;
    diff_mat.type = MaterialType::Diffuse;
    diff_mat.base_color = Vec3(0.76f, 0.24f, 0.16f);
    int m_diff = s.add_material(diff_mat);

    Material mir_mat;
    mir_mat.type = MaterialType::Mirror;
    mir_mat.base_color = Vec3(0.96f, 0.97f, 0.98f);
    int m_mirror = s.add_material(mir_mat);

    Material glass_mat;
    glass_mat.type = MaterialType::Dielectric;
    glass_mat.base_color = Vec3(0.99f, 0.995f, 1.0f);
    glass_mat.ior = 1.52f;
    int m_glass = s.add_material(glass_mat);

    Material hollow_accent;
    hollow_accent.type = MaterialType::Diffuse;
    hollow_accent.base_color = Vec3(0.16f, 0.48f, 0.62f);
    int m_blue = s.add_material(hollow_accent);

    // Floor & backdrop
    s.add_mesh(Scene::make_quad({-12, 0, -12}, {24, 0, 0}, {0, 0, 24}, m_floor));
    s.add_mesh(Scene::make_quad({-12, 0, -6}, {24, 0, 0}, {0, 12, 0}, m_back));

    // Three hero spheres: Diffuse (left), Ideal Mirror (center-back), Dielectric Glass (right)
    s.add_sphere({{-2.1f, 0.95f, -0.4f}, 0.95f, m_diff});
    s.add_sphere({{0.0f, 1.05f, -1.2f}, 1.05f, m_mirror});
    s.add_sphere({{2.05f, 0.95f, 0.1f}, 0.95f, m_glass});
    // Small colored sphere behind glass to show crisp inverted refraction!
    s.add_sphere({{2.55f, 0.45f, -2.4f}, 0.45f, m_blue});

    // Overhead warm area light + cool side fill
    s.add_area_light_quad({-2.5f, 5.2f, -1.0f}, {5.0f, 0, 0}, {0, 0, 3.2f}, Vec3(7.5f, 7.1f, 6.4f), true);
    s.add_point_light({-5.5f, 3.5f, 4.5f}, Vec3(14.0f, 16.5f, 21.0f));

    setup_studio_envmap(s, 0.35f);
    s.camera.setup_lookat({0.0f, 2.2f, 6.2f}, {0.0f, 0.9f, -0.5f}, {0, 1, 0}, 40.0f, 960, 540);
}

// 2) Cornell Box: Point Light vs Small Area Light vs Large Area Light (B06 + B01 RR)
void build_cornell_lights(Scene& s, const SceneBuildParams& p) {
    auto add_diff = [&](const Vec3& c) {
        Material m; m.type = MaterialType::Diffuse; m.base_color = c;
        return s.add_material(m);
    };
    int m_white = add_diff({0.73f, 0.72f, 0.70f});
    int m_red   = add_diff({0.68f, 0.11f, 0.09f});
    int m_green = add_diff({0.13f, 0.48f, 0.15f});
    int m_stone = add_diff({0.62f, 0.56f, 0.48f});

    Material m_gl; m_gl.type = MaterialType::Dielectric; m_gl.ior = 1.5f; m_gl.base_color = Vec3(0.99f);
    int id_glass = s.add_material(m_gl);

    // Room: x in [-2.5, 2.5], y in [0, 5.0], z in [-5.0, 0.0]
    s.add_mesh(Scene::make_quad({-2.5f, 0, -5.0f}, {5.0f, 0, 0}, {0, 0, 5.0f}, m_white)); // Floor
    s.add_mesh(Scene::make_quad({-2.5f, 5, 0.0f}, {5.0f, 0, 0}, {0, 0, -5.0f}, m_white)); // Ceiling
    s.add_mesh(Scene::make_quad({-2.5f, 0, -5.0f}, {5.0f, 0, 0}, {0, 5.0f, 0}, m_white)); // Back
    s.add_mesh(Scene::make_quad({-2.5f, 0, 0.0f}, {0, 0, -5.0f}, {0, 5.0f, 0}, m_red));   // Left
    s.add_mesh(Scene::make_quad({2.5f, 0, -5.0f}, {0, 0, 5.0f}, {0, 5.0f, 0}, m_green));  // Right

    // Tall block + matte sphere + glass sphere to show crisp hard vs soft shadows & color bleeding
    s.add_mesh(Scene::make_box({-1.65f, 0.0f, -3.9f}, {-0.35f, 2.35f, -2.6f}, m_stone));
    s.add_sphere({{1.05f, 0.85f, -2.35f}, 0.85f, id_glass});
    s.add_sphere({{-0.75f, 0.55f, -1.45f}, 0.55f, m_white});

    // Select light mode with matched total radiant power (~180 W)
    if (p.light_mode == "point") {
        s.add_point_light({0.0f, 4.75f, -2.5f}, Vec3(14.5f, 13.6f, 12.0f));
    } else if (p.light_mode == "area_small") {
        // 0.45 x 0.45 small area light -> tight penumbra
        s.add_area_light_quad({-0.225f, 4.98f, -2.725f}, {0.45f, 0, 0}, {0, 0, 0.45f},
                              Vec3(155.0f, 145.0f, 128.0f), true);
    } else {
        // 1.8 x 1.8 large area light -> broad soft penumbra
        s.add_area_light_quad({-0.9f, 4.98f, -3.4f}, {1.8f, 0, 0}, {0, 0, 1.8f},
                              Vec3(9.7f, 9.1f, 8.0f), true);
    }

    s.camera.setup_lookat({0.0f, 2.5f, 3.8f}, {0.0f, 2.3f, -2.5f}, {0, 1, 0}, 42.0f, 720, 720);
}

// 3) Procedural Travertine & Mapped Color Texture Showcase (Basic Task B05)
void build_procedural_texture(Scene& s) {
    int tex_trav_col = s.add_texture(Texture::make_travertine(1.8f));
    int tex_trav_h   = s.add_texture(Texture::make_travertine_height(1.8f));
    int tex_marble   = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/Mies-BCN_M11.png");
    if (tex_marble < 0) tex_marble = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/Mies-BCN_M11.pfm");
    int tex_wood     = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/wood.pfm");

    Material m_trav;
    m_trav.type = MaterialType::Principled;
    m_trav.albedo_tex = tex_trav_col;
    m_trav.bump_tex = tex_trav_h;
    m_trav.bump_scale = 0.024f;
    m_trav.roughness = 0.36f;
    int id_trav = s.add_material(m_trav);

    Material m_trav_wall = m_trav;
    m_trav_wall.albedo_tex = s.add_texture(Texture::make_travertine(1.2f));
    m_trav_wall.bump_tex = s.add_texture(Texture::make_travertine_height(1.2f));
    int id_trav_wall = s.add_material(m_trav_wall);

    Material m_marble;
    m_marble.type = MaterialType::Layered;
    m_marble.albedo_tex = tex_marble;
    m_marble.coat_roughness = 0.05f;
    int id_marble = s.add_material(m_marble);

    Material m_wood;
    m_wood.type = MaterialType::Principled;
    m_wood.albedo_tex = tex_wood;
    m_wood.roughness = 0.30f;
    int id_wood = s.add_material(m_wood);

    // Courtyard travertine floor + travertine feature wall + plinth
    s.add_mesh(Scene::make_quad({-8, 0, -8}, {16, 0, 0}, {0, 0, 16}, id_trav, 2.0f, 2.0f));
    s.add_mesh(Scene::make_quad({-6, 0, -3.5f}, {12, 0, 0}, {0, 5.0f, 0}, id_trav_wall, 1.5f, 1.0f));
    s.add_mesh(Scene::make_box({-2.2f, 0.0f, -1.2f}, {-0.6f, 1.0f, 0.4f}, id_trav));
    s.add_sphere({{-1.4f, 1.75f, -0.4f}, 0.75f, id_marble});
    s.add_sphere({{1.35f, 0.90f, -0.3f}, 0.90f, id_wood});

    s.envmap.load("assets/cache/barcelona-pavilion/textures/sky.pfm",
                  EnvMapProjection::Octahedral,
                  Transform::rotate(-10, {0,0,1}) * Transform::rotate(-145, {0,1,0}) * Transform::rotate(-90, {1,0,0}));
    s.has_envmap = true;
    s.camera.setup_lookat({0.2f, 2.15f, 5.2f}, {0.0f, 0.95f, -0.8f}, {0, 1, 0}, 42.0f, 960, 540);
}

// 4) Anti-Aliasing Stress Test Scene (Basic Task B07)
void build_anti_aliasing(Scene& s) {
    int chk = s.add_texture(Texture::make_checker(Vec3(0.92f, 0.91f, 0.88f), Vec3(0.05f, 0.06f, 0.08f), 26.0f));
    Material m_floor; m_floor.type = MaterialType::Diffuse; m_floor.albedo_tex = chk;
    int id_floor = s.add_material(m_floor);

    Material m_dark; m_dark.type = MaterialType::Principled; m_dark.base_color = Vec3(0.08f, 0.09f, 0.11f); m_dark.roughness = 0.25f;
    int id_dark = s.add_material(m_dark);

    Material m_bright; m_bright.type = MaterialType::Diffuse; m_bright.base_color = Vec3(0.95f, 0.94f, 0.92f);
    int id_bright = s.add_material(m_bright);

    Material m_gold; m_gold.type = MaterialType::Principled; m_gold.base_color = Vec3(0.95f, 0.76f, 0.35f); m_gold.metallic = 1.0f; m_gold.roughness = 0.12f;
    int id_gold = s.add_material(m_gold);

    // High-frequency receding floor + thin vertical/diagonal architectural fins (classic aliasing torture test!)
    s.add_mesh(Scene::make_quad({-20, 0, -40}, {40, 0, 0}, {0, 0, 45}, id_floor));
    s.add_mesh(Scene::make_quad({-20, 0, -18}, {40, 0, 0}, {0, 14, 0}, id_bright));

    // Array of thin high-contrast architectural vertical & angled bars
    for (int i = -7; i <= 7; ++i) {
        float x = i * 0.42f;
        s.add_mesh(Scene::make_box({x - 0.035f, 0.0f, -4.5f}, {x + 0.035f, 3.6f, -4.43f}, id_dark));
    }
    // Thin tilted wireframe-like diagonal strips
    for (int i = 0; i < 6; ++i) {
        float y = 0.4f + i * 0.45f;
        s.add_mesh(Scene::make_quad({-3.2f, y, -3.2f}, {6.4f, 0.55f, 0.0f}, {0.0f, 0.035f, 0.0f}, id_dark));
    }
    s.add_sphere({{0.0f, 0.85f, -1.8f}, 0.85f, id_gold});

    setup_studio_envmap(s, 1.15f);
    s.camera.setup_lookat({0.6f, 1.65f, 4.2f}, {0.0f, 1.0f, -4.0f}, {0, 1, 0}, 42.0f, 800, 500);
}

// 5) Thin-Lens Depth of Field Test Scene (Basic Task B08)
void build_depth_of_field(Scene& s) {
    int trav = s.add_texture(Texture::make_travertine(4.0f));
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.albedo_tex = trav; m_floor.roughness = 0.35f;
    int id_floor = s.add_material(m_floor);
    s.add_mesh(Scene::make_quad({-20, 0, -25}, {40, 0, 0}, {0, 0, 35}, id_floor));

    Vec3 colors[5] = {
        {0.82f, 0.20f, 0.16f}, // near (out of focus)
        {0.86f, 0.62f, 0.14f}, // mid-near
        {0.15f, 0.55f, 0.48f}, // hero in sharp focus!
        {0.20f, 0.36f, 0.78f}, // mid-far
        {0.62f, 0.24f, 0.66f}  // far (strong bokeh)
    };

    for (int i = 0; i < 5; ++i) {
        Material m;
        m.type = MaterialType::Principled;
        m.base_color = colors[i];
        m.roughness = 0.16f;
        m.metallic = (i == 2) ? 0.15f : 0.0f;
        int mid = s.add_material(m);

        float x = -2.4f + i * 1.2f;
        float z = 1.5f - i * 2.5f; // z = +1.5, -1.0, -3.5, -6.0, -8.5
        s.add_sphere({{x, 0.75f, z}, 0.75f, mid});
    }

    // Bright small bokeh highlights in background!
    s.add_area_light_sphere({-2.5f, 2.8f, -13.0f}, 0.22f, Vec3(45.0f, 36.0f, 22.0f));
    s.add_area_light_sphere({ 0.4f, 3.4f, -14.5f}, 0.26f, Vec3(26.0f, 38.0f, 52.0f));
    s.add_area_light_sphere({ 3.2f, 2.5f, -12.5f}, 0.20f, Vec3(48.0f, 26.0f, 22.0f));

    setup_studio_envmap(s, 0.85f);
    // Distance from eye (0, 1.35, 5.2) to hero sphere (0, 0.75, -3.5) is ~8.72m
    s.camera.setup_lookat({0.0f, 1.35f, 5.2f}, {0.0f, 0.75f, -3.5f}, {0, 1, 0},
                          38.0f, 960, 540, 0.16f, 8.72f);
}

// 6) Motion Blur Test Scene (Basic Task B09)
void build_motion_blur(Scene& s) {
    int trav = s.add_texture(Texture::make_travertine(2.2f));
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.albedo_tex = trav; m_floor.roughness = 0.35f;
    int id_floor = s.add_material(m_floor);

    Material m_static; m_static.type = MaterialType::Principled; m_static.base_color = Vec3(0.22f, 0.42f, 0.65f); m_static.roughness = 0.18f;
    int id_static = s.add_material(m_static);

    Material m_moving; m_moving.type = MaterialType::Principled; m_moving.base_color = Vec3(0.88f, 0.26f, 0.14f); m_moving.roughness = 0.16f;
    int id_moving = s.add_material(m_moving);

    Material m_gold; m_gold.type = MaterialType::Principled; m_gold.base_color = Vec3(0.95f, 0.74f, 0.32f); m_gold.metallic = 1.0f; m_gold.roughness = 0.14f;
    int id_gold = s.add_material(m_gold);

    s.add_mesh(Scene::make_quad({-12, 0, -12}, {24, 0, 0}, {0, 0, 24}, id_floor));

    // Static reference sphere on left (stays razor-sharp!)
    s.add_sphere({{-2.1f, 0.72f, -0.8f}, 0.72f, id_static});

    // Animated ObjectTemplate 0: fast rolling red sphere moving +X during shutter [0, 1]
    {
        ObjectTemplate obj;
        obj.spheres.push_back({{0, 0, 0}, 0.72f, id_moving});
        int oid = static_cast<int>(s.objects.size());
        s.objects.push_back(std::move(obj));

        Instance inst;
        inst.object_id = oid;
        inst.xform_t0 = Transform::translate({-0.35f, 0.72f, 0.0f});
        inst.xform_t1 = Transform::translate({ 1.65f, 0.72f, 0.0f});
        inst.is_animated = true;
        s.instances.push_back(inst);
    }

    // Animated ObjectTemplate 1: bouncing golden sphere moving vertically
    {
        ObjectTemplate obj;
        obj.spheres.push_back({{0, 0, 0}, 0.48f, id_gold});
        int oid = static_cast<int>(s.objects.size());
        s.objects.push_back(std::move(obj));

        Instance inst;
        inst.object_id = oid;
        inst.xform_t0 = Transform::translate({2.3f, 0.55f, -1.6f});
        inst.xform_t1 = Transform::translate({2.3f, 2.05f, -1.6f});
        inst.is_animated = true;
        s.instances.push_back(inst);
    }

    // Bright directional-like small area sun casting crisp shadows (including motion-blurred shadow!)
    s.add_area_light_quad({-1.5f, 7.5f, 3.5f}, {1.2f, 0, 0}, {0, 0, 1.2f}, Vec3(52.0f, 48.0f, 42.0f), true);
    setup_studio_envmap(s, 0.35f);
    s.camera.setup_lookat({0.2f, 2.3f, 6.2f}, {0.3f, 0.85f, -0.5f}, {0, 1, 0}, 40.0f, 960, 540, 0.0f, 6.0f, 0.0f, 1.0f);
}

// 7) Alpha-Masked Geometry & Alpha Shadow Test Scene (Basic Task B10)
void build_alpha_shadow(Scene& s) {
    int trav = s.add_texture(Texture::make_travertine(1.6f));
    Material m_stone; m_stone.type = MaterialType::Principled; m_stone.albedo_tex = trav; m_stone.roughness = 0.45f;
    int id_stone = s.add_material(m_stone);

    // Card 1: procedural botanical Monstera-style fenestrated leaf alpha cutout
    int tex_proc_alpha = s.add_texture(Texture::make_procedural_leaf_alpha());
    Material m_leaf1;
    m_leaf1.type = MaterialType::DiffuseTransmission;
    m_leaf1.base_color = Vec3(0.14f, 0.42f, 0.12f);
    m_leaf1.transmittance_color = Vec3(0.18f, 0.46f, 0.10f);
    int id_leaf1 = s.add_material(m_leaf1);

    // Card 2: real PBRT birch leaf RGBA texture + alpha mask from barcelona-pavilion trees!
    int tex_real_col   = load_cached_color_tex(s, "assets/cache/landscape/textures/Betula_pendula_lf_02_su_co.pfm");
    int tex_real_alpha = load_cached_gray_tex(s, "assets/cache/landscape/textures/Betula_pendula_lf_02_su_co.alpha.pfm");
    Material m_leaf2;
    m_leaf2.type = MaterialType::DiffuseTransmission;
    m_leaf2.albedo_tex = tex_real_col;
    m_leaf2.transmittance_tex = tex_real_col;
    m_leaf2.base_color = Vec3(0.20f, 0.45f, 0.15f);
    int id_leaf2 = s.add_material(m_leaf2);

    // Travertine courtyard floor + sunlit stone wall behind plant cards
    s.add_mesh(Scene::make_quad({-8, 0, -6}, {16, 0, 0}, {0, 0, 14}, id_stone, 2.0f, 2.0f));
    s.add_mesh(Scene::make_quad({-8, 0, -2.6f}, {16, 0, 0}, {0, 6.5f, 0}, id_stone, 2.0f, 1.2f));

    // Two alpha-masked foliage cards hovering in front of the wall & above the floor
    s.add_mesh(Scene::make_quad({-2.3f, 0.35f, -0.5f}, {1.85f, 0.0f, 0.25f}, {0.0f, 2.25f, -0.15f},
                                id_leaf1, 1.0f, 1.0f, tex_proc_alpha));
    s.add_mesh(Scene::make_quad({0.35f, 0.45f, -0.35f}, {1.95f, 0.0f, -0.25f}, {0.0f, 2.15f, -0.10f},
                                id_leaf2, 1.0f, 1.0f, tex_real_alpha >= 0 ? tex_real_alpha : tex_proc_alpha));

    // Crisp low-angle sunlight casting clear leaf-shaped alpha shadows onto the travertine wall & floor!
    s.add_area_light_quad({-0.6f, 4.2f, 5.2f}, {0.55f, 0, 0}, {0, 0.55f, 0}, Vec3(260.0f, 240.0f, 210.0f), true);
    setup_studio_envmap(s, 0.22f);
    s.camera.setup_lookat({0.0f, 1.9f, 5.6f}, {0.0f, 1.25f, -1.4f}, {0, 1, 0}, 40.0f, 960, 540);
}

// 8) HDR Environment Lighting Test Scene (Optional Task A2)
void build_hdr_envmap(Scene& s, const SceneBuildParams& p) {
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.base_color = Vec3(0.45f, 0.44f, 0.42f); m_floor.roughness = 0.55f;
    int id_floor = s.add_material(m_floor);

    Material m_matte; m_matte.type = MaterialType::Diffuse; m_matte.base_color = Vec3(0.75f, 0.74f, 0.72f);
    int id_matte = s.add_material(m_matte);

    Material m_chrome; m_chrome.type = MaterialType::Principled; m_chrome.base_color = Vec3(0.92f, 0.93f, 0.95f); m_chrome.metallic = 1.0f; m_chrome.roughness = 0.06f;
    int id_chrome = s.add_material(m_chrome);

    Material m_glossy; m_glossy.type = MaterialType::Principled; m_glossy.base_color = Vec3(0.18f, 0.34f, 0.58f); m_glossy.metallic = 0.0f; m_glossy.roughness = 0.22f;
    int id_glossy = s.add_material(m_glossy);

    s.add_mesh(Scene::make_quad({-45, 0, -45}, {90, 0, 0}, {0, 0, 90}, id_floor));
    s.add_sphere({{-2.0f, 0.85f, 0.0f}, 0.85f, id_matte});
    s.add_sphere({{ 0.0f, 0.85f, 0.0f}, 0.85f, id_chrome});
    s.add_sphere({{ 2.0f, 0.85f, 0.0f}, 0.85f, id_glossy});

    Transform l2w = Transform::rotate(-160, {0,1,0}) * Transform::rotate(-90, {1,0,0});
    if (p.env_proj == "latlong") {
        s.envmap.load("assets/cache/barcelona-pavilion/textures/sky_latlong.pfm", EnvMapProjection::LatLong, l2w, Vec3(4.5f));
    } else {
        s.envmap.load("assets/cache/barcelona-pavilion/textures/sky.pfm", EnvMapProjection::Octahedral, l2w, Vec3(4.5f));
    }
    s.has_envmap = true;
    s.camera.setup_lookat({0.0f, 1.9f, 5.8f}, {0.0f, 0.85f, 0.0f}, {0, 1, 0}, 38.0f, 800, 450);
}

// 9) Classic Veach (1997) Multiple Importance Sampling Benchmark Scene (Optional Task A3)
void build_veach_mis(Scene& s) {
    Material m_floor; m_floor.type = MaterialType::Diffuse; m_floor.base_color = Vec3(0.28f, 0.28f, 0.30f);
    int id_floor = s.add_material(m_floor);
    s.add_mesh(Scene::make_quad({-12, 0, -12}, {24, 0, 0}, {0, 0, 24}, id_floor));
    s.add_mesh(Scene::make_quad({-12, 0, -6.5f}, {24, 0, 0}, {0, 12, 0}, id_floor));

    // 4 Spherical area lights of increasing radius with EQUAL total emitted flux!
    // Radiance L = P / (4*pi*r^2) so small light is intensely bright and large light is soft/dim.
    float radii[4] = {0.045f, 0.135f, 0.32f, 0.72f};
    Vec3 tints[4] = {
        {1.0f, 0.90f, 0.78f},
        {0.85f, 0.95f, 1.0f},
        {1.0f, 0.82f, 0.88f},
        {0.88f, 1.0f, 0.86f}
    };
    const float total_power = 48.0f;
    for (int i = 0; i < 4; ++i) {
        float x = -3.3f + i * 2.2f;
        float area = 4.0f * PI * radii[i] * radii[i];
        Vec3 L = tints[i] * (total_power / area);
        s.add_area_light_sphere({x, 4.2f, -3.5f}, radii[i], L);
    }

    // 4 Tilted glossy plates of increasing roughness (top = near-mirror, bottom = rough)
    float roughs[4] = {0.025f, 0.085f, 0.22f, 0.48f};
    float z_pos[4]  = {-3.0f, -1.6f, -0.2f, 1.2f};
    float y_pos[4]  = { 1.45f, 0.98f, 0.56f, 0.20f};
    float tilts[4]  = { 0.42f, 0.30f, 0.19f, 0.09f};

    for (int i = 0; i < 4; ++i) {
        Material plate;
        plate.type = MaterialType::Principled;
        plate.base_color = Vec3(0.85f, 0.86f, 0.88f);
        plate.metallic = 0.85f;
        plate.roughness = roughs[i];
        int mid = s.add_material(plate);

        float dz = 0.92f;
        float dy = -dz * tilts[i];
        s.add_mesh(Scene::make_quad({-4.6f, y_pos[i], z_pos[i]}, {9.2f, 0, 0}, {0, dy, dz}, mid));
    }

    s.camera.setup_lookat({0.0f, 2.35f, 6.2f}, {0.0f, 1.55f, -2.2f}, {0, 1, 0}, 44.0f, 800, 600);
}

// 10) Grazing-Angle High-Frequency Plane for Adaptive Mipmapping (Optional Task A4)
void build_mipmap_plane(Scene& s) {
    int tex_chk = make_raster_checker_mipmap(s, 512, 16, Vec2(28.0f, 28.0f));
    Material m_plane;
    m_plane.type = MaterialType::Diffuse;
    m_plane.albedo_tex = tex_chk;
    int id_plane = s.add_material(m_plane);

    // Long receding architectural courtyard strip stretching to horizon!
    s.add_mesh(Scene::make_quad({-30.0f, 0.0f, -120.0f}, {60.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 128.0f}, id_plane));

    // Secondary textured vertical architectural wall on the right at steep grazing angle
    int tex_trav = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/Mies-BCN_M081.pfm",
                                         Vec3(1.0f), Vec2(16.0f, 3.0f));
    Material m_wall;
    m_wall.type = MaterialType::Diffuse;
    m_wall.albedo_tex = (tex_trav >= 0) ? tex_trav : tex_chk;
    int id_wall = s.add_material(m_wall);
    s.add_mesh(Scene::make_quad({4.0f, 0.0f, 6.0f}, {0.0f, 0.0f, -80.0f}, {0.0f, 4.5f, 0.0f}, id_wall));

    setup_studio_envmap(s, 1.35f);
    s.camera.setup_lookat({-0.4f, 1.15f, 5.0f}, {0.4f, 0.45f, -25.0f}, {0, 1, 0}, 45.0f, 960, 540);
}

// 11) Optical Prism Chromatic Dispersion Showcase (Optional Task A5)
void build_dispersion_prism(Scene& s) {
    // Dark matte optical bench + high-contrast white studio light bars behind a crystal prism & dispersive lenses!
    // Camera views both direct spectral refraction (razor-sharp continuous rainbow splitting) AND rainbow rim caustics.
    int chk_tex = s.add_texture(Texture::make_checker(Vec3(0.32f, 0.32f, 0.34f), Vec3(0.10f, 0.10f, 0.11f), 16.0f));
    Material m_table; m_table.type = MaterialType::Principled; m_table.albedo_tex = chk_tex; m_table.roughness = 0.42f;
    int id_table = s.add_material(m_table);

    Material m_wall; m_wall.type = MaterialType::Diffuse; m_wall.base_color = Vec3(0.03f, 0.032f, 0.038f);
    int id_wall = s.add_material(m_wall);

    // Center: strong Cauchy dispersive equilateral glass prism (vivid continuous visible spectrum 380-750 nm)
    Material m_prism;
    m_prism.type = MaterialType::Dielectric;
    m_prism.base_color = Vec3(0.998f);
    m_prism.ior = 1.66f; // mid-spectrum reference when dispersion is OFF
    m_prism.dispersion = DispersionParams::strong_prism_cauchy();
    int id_prism = s.add_material(m_prism);

    // Left: Schott SF11 dense flint Sellmeier dispersive glass sphere
    Material m_sf11;
    m_sf11.type = MaterialType::Dielectric;
    m_sf11.base_color = Vec3(0.998f);
    m_sf11.ior = 1.785f;
    m_sf11.dispersion = DispersionParams::sf11_flint();
    int id_sf11 = s.add_material(m_sf11);

    // Right: Natural Diamond (Sellmeier 2-term, Abbe V_d = 55, high IOR 2.42) dispersive crystal sphere!
    Material m_diamond;
    m_diamond.type = MaterialType::Dielectric;
    m_diamond.base_color = Vec3(0.998f);
    m_diamond.ior = 2.417f;
    m_diamond.dispersion = DispersionParams::diamond();
    int id_diamond = s.add_material(m_diamond);

    // Optical bench floor & dark studio backdrop
    s.add_mesh(Scene::make_quad({-12, 0, -8}, {24, 0, 0}, {0, 0, 18}, id_table));
    s.add_mesh(Scene::make_quad({-12, 0, -5.5f}, {24, 0, 0}, {0, 10, 0}, id_wall));

    // Crisp vertical white optical slit bars on the backdrop — refract through the prism & spheres into vivid rainbows!
    float bar_xs[5] = {-4.2f, -2.1f, 0.0f, 2.1f, 4.2f};
    for (float bx : bar_xs) {
        s.add_area_light_quad({bx - 0.14f, 0.2f, -5.35f}, {0.28f, 0.0f, 0.0f}, {0.0f, 4.4f, 0.0f},
                              Vec3(18.0f, 18.0f, 18.0f), true);
    }
    // Bright horizontal optical reference bar behind the upper prism
    s.add_area_light_quad({-5.5f, 1.55f, -5.30f}, {11.0f, 0.0f, 0.0f}, {0.0f, 0.24f, 0.0f},
                          Vec3(16.0f, 16.0f, 16.0f), true);

    // Overhead soft key so the glass silhouettes, floor reflections, and caustics are rich and legible
    s.add_area_light_quad({-2.2f, 5.2f, 1.0f}, {4.4f, 0, 0}, {0, 0, 1.8f}, Vec3(4.5f, 4.5f, 4.6f), true);

    // Centerpiece: 48-deg triangular crystal prism (wide enough base & gentle apex so full R->V spectrum transmits!)
    s.add_mesh(Scene::make_prism({0.0f, 1.10f, 0.0f}, 2.10f, 2.20f, 1.35f, id_prism));
    // Flanking spheres: Left = SF11 dense flint, Right = Sellmeier Diamond
    s.add_sphere({{-2.15f, 0.78f, 0.55f}, 0.78f, id_sf11});
    s.add_sphere({{ 2.15f, 0.78f, 0.55f}, 0.78f, id_diamond});

    s.camera.setup_lookat({0.0f, 1.65f, 5.35f}, {0.0f, 1.00f, -0.2f}, {0, 1, 0}, 39.0f, 960, 540);
}

// 12) Principled BSDF 5x5 Roughness x Metallic Grid (Optional Task B1)
void build_principled_grid(Scene& s) {
    Material m_back; m_back.type = MaterialType::Diffuse; m_back.base_color = Vec3(0.22f, 0.23f, 0.25f);
    int id_back = s.add_material(m_back);
    s.add_mesh(Scene::make_quad({-12, -5, -2.2f}, {24, 0, 0}, {0, 14, 0}, id_back));
    s.add_mesh(Scene::make_quad({-12, -3.4f, -6.0f}, {24, 0, 0}, {0, 0, 14}, id_back));

    float roughs[5] = {0.06f, 0.25f, 0.48f, 0.72f, 0.95f};
    float metals[5] = {0.00f, 0.25f, 0.50f, 0.75f, 1.00f};

    for (int r = 0; r < 5; ++r) {
        for (int c = 0; c < 5; ++c) {
            Material m;
            m.type = MaterialType::Principled;
            m.base_color = Vec3(0.84f, 0.58f, 0.24f); // Warm bronze/terracotta hue shows dielectric->metal shift vividly!
            m.roughness = roughs[c];
            m.metallic = metals[r];
            m.ior = 1.5f;
            int mid = s.add_material(m);

            float x = (c - 2) * 1.25f;
            float y = (r - 2) * 1.25f;
            s.add_sphere({{x, y, 0.0f}, 0.50f, mid});
        }
    }

    setup_studio_envmap(s, 1.25f);
    s.camera.setup_lookat({0.0f, 0.0f, 9.2f}, {0.0f, 0.0f, 0.0f}, {0, 1, 0}, 39.0f, 800, 800);
}

// 13) Multi-Layer Material Comparison (Optional Task B2: Uncoated vs Clear-Coated vs Tinted Glaze)
void build_layered_compare(Scene& s) {
    int trav = s.add_texture(Texture::make_travertine(2.4f));
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.albedo_tex = trav; m_floor.roughness = 0.42f;
    int id_floor = s.add_material(m_floor);
    s.add_mesh(Scene::make_quad({-12, 0, -12}, {24, 0, 0}, {0, 0, 24}, id_floor));

    Vec3 stone_col(0.68f, 0.22f, 0.14f); // Deep terracotta clay / marble tone

    // Left: Uncoated Diffuse substrate
    Material m_uncoated;
    m_uncoated.type = MaterialType::Diffuse;
    m_uncoated.base_color = stone_col;
    int id_uncoated = s.add_material(m_uncoated);

    // Center: Clear-Coated Multi-Layer BSDF (smooth clear dielectric IOR 1.55 over terracotta)
    Material m_clear_coat;
    m_clear_coat.type = MaterialType::Layered;
    m_clear_coat.base_color = stone_col;
    m_clear_coat.coat_ior = 1.55f;
    m_clear_coat.coat_roughness = 0.045f;
    m_clear_coat.coat_thickness = 0.2f;
    m_clear_coat.coat_absorption = Vec3(0.0f);
    m_clear_coat.substrate_type = LayeredSubstrateType::Diffuse;
    int id_clear_coat = s.add_material(m_clear_coat);

    // Right: Tinted Amber/Emerald Absorbing Glaze Multi-Layer BSDF (Beer-Lambert absorption inside coat!)
    Material m_tinted_coat;
    m_tinted_coat.type = MaterialType::Layered;
    m_tinted_coat.base_color = Vec3(0.85f, 0.82f, 0.76f); // Light ivory ceramic under emerald glaze!
    m_tinted_coat.coat_ior = 1.62f;
    m_tinted_coat.coat_roughness = 0.06f;
    m_tinted_coat.coat_thickness = 1.2f;
    m_tinted_coat.coat_absorption = Vec3(1.45f, 0.22f, 0.85f); // Absorbs red & blue -> rich translucent celadon green glaze!
    m_tinted_coat.substrate_type = LayeredSubstrateType::Diffuse;
    int id_tinted_coat = s.add_material(m_tinted_coat);

    // Back-left & Back-right: Uncoated Rough Copper vs Lacquered Coated Copper (Conductor substrate!)
    Material m_copper;
    m_copper.type = MaterialType::Conductor;
    m_copper.eta_c = Vec3(0.27f, 0.68f, 1.22f);
    m_copper.k_c   = Vec3(3.60f, 2.63f, 2.29f);
    m_copper.roughness = 0.34f;
    int id_copper = s.add_material(m_copper);

    Material m_coated_copper;
    m_coated_copper.type = MaterialType::Layered;
    m_coated_copper.substrate_type = LayeredSubstrateType::Conductor;
    m_coated_copper.eta_c = m_copper.eta_c;
    m_coated_copper.k_c   = m_copper.k_c;
    m_coated_copper.substrate_roughness = 0.34f;
    m_coated_copper.coat_ior = 1.55f;
    m_coated_copper.coat_roughness = 0.035f;
    m_coated_copper.coat_thickness = 0.35f;
    m_coated_copper.coat_absorption = Vec3(0.08f, 0.35f, 0.90f); // Warm amber varnish over brushed copper
    int id_coated_copper = s.add_material(m_coated_copper);

    s.add_sphere({{-2.1f, 0.88f,  0.3f}, 0.88f, id_uncoated});
    s.add_sphere({{ 0.0f, 0.88f,  0.3f}, 0.88f, id_clear_coat});
    s.add_sphere({{ 2.1f, 0.88f,  0.3f}, 0.88f, id_tinted_coat});
    s.add_sphere({{-1.15f, 0.72f, -1.75f}, 0.72f, id_copper});
    s.add_sphere({{ 1.15f, 0.72f, -1.75f}, 0.72f, id_coated_copper});

    setup_studio_envmap(s, 1.3f);
    s.camera.setup_lookat({0.0f, 2.25f, 5.8f}, {0.0f, 0.80f, -0.3f}, {0, 1, 0}, 39.0f, 960, 540);
}

// 14) Normal Mapping Test Scene (Optional Task B3)
void build_normal_map_test(Scene& s, const SceneBuildParams& p) {
    int n_water = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/water_normal.pfm",
                                        Vec3(1.0f), Vec2(3.0f, 3.0f));
    int n_proc  = s.add_texture(Texture::make_ripple_normal(5.0f, 0.42f));

    // Glossy water-like pool slab using tangent-space normal map (shows dramatic raking specular ripples!)
    Material m_pool;
    m_pool.type = MaterialType::Principled;
    m_pool.base_color = Vec3(0.08f, 0.22f, 0.28f);
    m_pool.roughness = 0.08f;
    m_pool.metallic = 0.05f;
    m_pool.ior = 1.38f;
    m_pool.normal_tex = (n_water >= 0) ? n_water : n_proc;
    m_pool.normal_strength = p.normal_strength;
    int id_pool = s.add_material(m_pool);

    // Metallic sphere with procedural tangent-space normal map (tests TBN on curved UV sphere!)
    Material m_sphere;
    m_sphere.type = MaterialType::Principled;
    m_sphere.base_color = Vec3(0.84f, 0.72f, 0.50f);
    m_sphere.metallic = 0.85f;
    m_sphere.roughness = 0.18f;
    m_sphere.normal_tex = n_proc;
    m_sphere.normal_strength = p.normal_strength;
    int id_sphere = s.add_material(m_sphere);

    s.add_mesh(Scene::make_quad({-45, 0, -45}, {90, 0, 0}, {0, 0, 90}, id_pool));
    s.add_sphere({{0.0f, 1.05f, -0.4f}, 1.05f, id_sphere});

    // Low-angle golden sun + level horizon to accentuate surface normal perturbations dramatically!
    s.envmap.load("assets/cache/barcelona-pavilion/textures/sky_warm.pfm",
                  EnvMapProjection::Octahedral,
                  Transform::rotate(-160, {0,1,0}) * Transform::rotate(-90, {1,0,0}),
                  Vec3(5.0f));
    s.has_envmap = true;
    s.camera.setup_lookat({0.0f, 2.2f, 4.8f}, {0.0f, 0.75f, -0.6f}, {0, 1, 0}, 40.0f, 960, 540);
}

// 15) Height / Bump Mapping Test Scene (Optional Task B4 — independent of Normal Mapping!)
void build_bump_map_test(Scene& s, const SceneBuildParams& p) {
    int col_pavet  = load_cached_color_tex(s, "assets/cache/barcelona-pavilion/textures/Mies-BCN_M081.pfm",
                                           Vec3(0.85f), Vec2(2.0f, 2.0f));
    int bump_pavet = load_cached_gray_tex(s, "assets/cache/barcelona-pavilion/textures/Mies-BCN_M081bump.raw.pfm",
                                          1.0f, Vec2(2.0f, 2.0f));

    // Left panel: real Barcelona Pavilion travertine paver color + Mies-BCN_M081bump.png height map
    Material m_pavet;
    m_pavet.type = MaterialType::Principled;
    m_pavet.albedo_tex = col_pavet;
    m_pavet.bump_tex = bump_pavet;
    m_pavet.bump_scale = p.bump_scale;
    m_pavet.roughness = 0.28f;
    int id_pavet = s.add_material(m_pavet);

    // Right panel & sphere: custom procedural travertine stone + procedural height relief
    Material m_proc;
    m_proc.type = MaterialType::Principled;
    m_proc.albedo_tex = s.add_texture(Texture::make_travertine(2.0f));
    m_proc.bump_tex = s.add_texture(Texture::make_travertine_height(2.0f));
    m_proc.bump_scale = p.bump_scale * 1.4f;
    m_proc.roughness = 0.26f;
    int id_proc = s.add_material(m_proc);

    s.add_mesh(Scene::make_quad({-4.4f, 0.0f, -3.5f}, {4.2f, 0.0f, 0.0f}, {0.0f, 0.0f, 7.0f}, id_pavet));
    s.add_mesh(Scene::make_quad({ 0.2f, 0.0f, -3.5f}, {4.2f, 0.0f, 0.0f}, {0.0f, 0.0f, 7.0f}, id_proc));
    s.add_sphere({{ 0.0f, 0.95f, -0.4f}, 0.95f, id_proc});

    // Raking grazing directional-like area light from the side to reveal every bump shadow/highlight!
    s.add_area_light_quad({-6.5f, 1.8f, -0.5f}, {0.0f, 0.0f, 1.4f}, {0.0f, 1.2f, 0.0f},
                          Vec3(45.0f, 40.0f, 33.0f), true);
    setup_studio_envmap(s, 0.20f);
    s.camera.setup_lookat({0.0f, 2.35f, 4.6f}, {0.0f, 0.55f, -0.5f}, {0, 1, 0}, 42.0f, 960, 540);
}

// 16) Homogeneous Volume Rendering Scene (Optional Task B5 — Fog & God Rays)
void build_volume_homo(Scene& s, const SceneBuildParams& p) {
    Material m_stone; m_stone.type = MaterialType::Diffuse; m_stone.base_color = Vec3(0.16f, 0.17f, 0.19f);
    int id_stone = s.add_material(m_stone);
    Material m_pillar; m_pillar.type = MaterialType::Principled; m_pillar.base_color = Vec3(0.42f, 0.39f, 0.35f); m_pillar.roughness = 0.38f;
    int id_pillar = s.add_material(m_pillar);
    Material m_accent; m_accent.type = MaterialType::Principled; m_accent.base_color = Vec3(0.84f, 0.24f, 0.14f); m_accent.roughness = 0.20f;
    int id_accent = s.add_material(m_accent);

    // Architectural hall with slatted ceiling windows casting distinct dramatic volumetric sun shafts!
    s.add_mesh(Scene::make_quad({-5, 0, -14}, {10, 0, 0}, {0, 0, 18}, id_stone));   // Floor
    s.add_mesh(Scene::make_quad({-5, 0, -14}, {10, 0, 0}, {0, 6.5f, 0}, id_stone)); // Back wall
    s.add_mesh(Scene::make_quad({-5, 0, 4}, {0, 0, -18}, {0, 6.5f, 0}, id_stone));  // Left wall
    s.add_mesh(Scene::make_quad({ 5, 0, -14}, {0, 0, 18}, {0, 6.5f, 0}, id_stone)); // Right wall

    // Roof slabs with 3 narrow parallel skylights so dramatic light shafts slice through dark shadow!
    s.add_mesh(Scene::make_box({-5, 5.2f, -14.0f}, {5, 5.6f, -11.5f}, id_stone));
    s.add_mesh(Scene::make_box({-5, 5.2f, -10.7f}, {5, 5.6f,  -8.0f}, id_stone));
    s.add_mesh(Scene::make_box({-5, 5.2f,  -7.2f}, {5, 5.6f,  -4.5f}, id_stone));
    s.add_mesh(Scene::make_box({-5, 5.2f,  -3.7f}, {5, 5.6f,   4.0f}, id_stone));

    // Distance marker pillars & spheres at z = -3.5, -7.2, -11.0 to demonstrate Beer-Lambert depth attenuation!
    float zs[3] = {-3.5f, -7.2f, -11.0f};
    for (int i = 0; i < 3; ++i) {
        s.add_mesh(Scene::make_box({-2.9f, 0.0f, zs[i] - 0.3f}, {-2.3f, 5.2f, zs[i] + 0.3f}, id_pillar));
        s.add_mesh(Scene::make_box({ 2.3f, 0.0f, zs[i] - 0.3f}, { 2.9f, 5.2f, zs[i] + 0.3f}, id_pillar));
        s.add_sphere({{-1.0f + i * 1.0f, 0.65f, zs[i]}, 0.65f, id_accent});
    }

    // Offset warm sunlamps high above the roof slits so diagonal volumetric shafts stream across the dark hall!
    s.add_area_light_quad({-4.0f, 8.8f, -11.6f}, {2.6f, 0, 0}, {0, 0, 0.9f}, Vec3(140.0f, 118.0f, 84.0f), true);
    s.add_area_light_quad({-4.0f, 8.8f,  -8.1f}, {2.6f, 0, 0}, {0, 0, 0.9f}, Vec3(140.0f, 118.0f, 84.0f), true);
    s.add_area_light_quad({-4.0f, 8.8f,  -4.6f}, {2.6f, 0, 0}, {0, 0, 0.9f}, Vec3(140.0f, 118.0f, 84.0f), true);

    Medium fog;
    fog.type = MediumType::Homogeneous;
    fog.bounded = true;
    fog.bounds = AABB({-5.0f, 0.0f, -14.0f}, {5.0f, 5.2f, 3.0f});
    float dens = p.vol_density * 0.45f; // calibrated optical depth for crisp shafts + visible Beer-Lambert fade
    fog.sigma_s = Vec3(dens * 0.85f);
    fog.sigma_a = Vec3(dens * 0.15f);
    fog.g = p.vol_g;
    s.add_medium(fog);

    s.camera.setup_lookat({0.0f, 2.2f, 3.3f}, {0.0f, 1.8f, -10.0f}, {0, 1, 0}, 48.0f, 960, 540);
}

// 17) Inhomogeneous Volume Rendering Scene (Optional Task B6 — Delta & Ratio Tracking)
void build_volume_inhomo(Scene& s, const SceneBuildParams& p) {
    int trav = s.add_texture(Texture::make_travertine(2.0f));
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.albedo_tex = trav; m_floor.roughness = 0.45f;
    int id_floor = s.add_material(m_floor);
    Material m_back; m_back.type = MaterialType::Diffuse; m_back.base_color = Vec3(0.09f, 0.11f, 0.14f);
    int id_back = s.add_material(m_back);

    s.add_mesh(Scene::make_quad({-10, 0, -10}, {20, 0, 0}, {0, 0, 20}, id_floor));
    s.add_mesh(Scene::make_quad({-10, 0, -5.5f}, {20, 0, 0}, {0, 10, 0}, id_back));

    // Dramatic warm key + cool rim area lights to reveal internal 3D volumetric self-shadowing!
    s.add_area_light_quad({3.5f, 4.8f, 1.0f}, {0.0f, 0.0f, 2.4f}, {0.0f, 1.8f, -0.5f}, Vec3(44.0f, 34.0f, 22.0f), true);
    s.add_area_light_quad({-4.5f, 3.2f, -2.5f}, {0.0f, 0.0f, 2.2f}, {0.0f, 1.8f, 0.0f}, Vec3(10.0f, 16.0f, 26.0f), true);

    Medium vol;
    vol.bounds = AABB({-2.2f, 0.15f, -2.2f}, {2.2f, 4.15f, 2.2f});
    vol.bounded = true;
    vol.g = 0.35f;

    if (p.vol_field == "homo") {
        vol.type = MediumType::Homogeneous;
        vol.field = DensityFieldType::Constant;
        vol.sigma_s = Vec3(p.vol_density * 0.88f);
        vol.sigma_a = Vec3(p.vol_density * 0.12f);
    } else if (p.vol_field == "exp") {
        vol.type = MediumType::Inhomogeneous;
        vol.field = DensityFieldType::ExpHeightFog;
        vol.height_falloff = 0.85f;
        vol.majorant_density = 1.0f;
        vol.sigma_s = Vec3(p.vol_density * 2.2f);
        vol.sigma_a = Vec3(p.vol_density * 0.25f);
    } else if (p.vol_field == "mist") {
        vol.type = MediumType::Inhomogeneous;
        vol.field = DensityFieldType::HeightFogFBM;
        vol.height_falloff = 0.70f;
        vol.noise_freq = 1.15f;
        vol.noise_threshold = 0.34f;
        vol.majorant_density = 1.8f;
        vol.sigma_s = Vec3(p.vol_density * 2.0f);
        vol.sigma_a = Vec3(p.vol_density * 0.22f);
    } else {
        // Default: billowing 3D fBM cloud plume!
        vol.type = MediumType::Inhomogeneous;
        vol.field = DensityFieldType::TurbulentCloud;
        vol.noise_freq = 1.05f;
        vol.noise_threshold = 0.32f;
        vol.majorant_density = 2.0f;
        vol.sigma_s = Vec3(p.vol_density * 3.8f);
        vol.sigma_a = Vec3(p.vol_density * 0.35f);
    }
    s.add_medium(vol);

    // Subtle stone plinth under cloud
    s.add_mesh(Scene::make_box({-1.6f, 0.0f, -1.6f}, {1.6f, 0.14f, 1.6f}, id_floor));
    s.camera.setup_lookat({0.0f, 2.3f, 6.2f}, {0.0f, 1.85f, 0.0f}, {0, 1, 0}, 42.0f, 800, 560);
}

// 18) Volumetric Emission Test Scene (Optional Task B7)
void build_volume_emission(Scene& s, const SceneBuildParams& p) {
    Material m_floor; m_floor.type = MaterialType::Principled; m_floor.base_color = Vec3(0.46f, 0.43f, 0.40f); m_floor.roughness = 0.22f;
    int id_floor = s.add_material(m_floor);
    Material m_wall; m_wall.type = MaterialType::Diffuse; m_wall.base_color = Vec3(0.32f, 0.31f, 0.30f);
    int id_wall = s.add_material(m_wall);
    Material m_metal; m_metal.type = MaterialType::Principled; m_metal.base_color = Vec3(0.85f, 0.82f, 0.78f); m_metal.metallic = 0.92f; m_metal.roughness = 0.15f;
    int id_metal = s.add_material(m_metal);
    Material m_matte; m_matte.type = MaterialType::Diffuse; m_matte.base_color = Vec3(0.70f, 0.68f, 0.64f);
    int id_matte = s.add_material(m_matte);

    // Dark stone chamber — ZERO external lights! Only the volumetric (or reference surface) source illuminates the room!
    s.add_mesh(Scene::make_quad({-5, 0, -5}, {10, 0, 0}, {0, 0, 10}, id_floor));
    s.add_mesh(Scene::make_quad({-5, 0, -4.0f}, {10, 0, 0}, {0, 7, 0}, id_wall));
    s.add_mesh(Scene::make_quad({-4.5f, 0, 4}, {0, 0, -9}, {0, 7, 0}, id_wall));
    s.add_mesh(Scene::make_quad({ 4.5f, 0, -4}, {0, 0, 9}, {0, 7, 0}, id_wall));

    // Surrounding objects lit solely by the glowing volume!
    s.add_sphere({{-2.1f, 0.75f, -0.6f}, 0.75f, id_matte});
    s.add_sphere({{ 2.1f, 0.75f, -0.6f}, 0.75f, id_metal});
    s.add_mesh(Scene::make_box({-0.6f, 0.0f, -0.6f}, {0.6f, 0.28f, 0.6f}, id_wall)); // Brazier pedestal

    if (p.vol_field == "surface_ref") {
        // Comparison baseline: hard-edged surface emissive sphere of comparable luminance
        s.add_area_light_sphere({0.0f, 1.55f, 0.0f}, 0.75f, blackbody_rgb(3200.0f) * 9.5f);
    } else {
        // Glowing blackbody volumetric fire/plasma plume (Task B7)!
        Medium plume;
        plume.type = MediumType::Inhomogeneous;
        plume.field = DensityFieldType::EmissivePlume;
        plume.bounded = true;
        plume.bounds = AABB({-1.35f, 0.30f, -1.35f}, {1.35f, 2.85f, 1.35f});
        plume.sigma_a = Vec3(0.45f, 0.55f, 0.70f);
        plume.sigma_s = Vec3(0.65f, 0.55f, 0.45f);
        plume.g = 0.25f;
        plume.majorant_density = 1.6f;
        plume.noise_freq = 1.55f;
        plume.has_emission = true;
        plume.emission_scale = 18.0f;
        plume.min_temp_k = 1350.0f;
        plume.max_temp_k = 4600.0f;
        s.add_medium(plume);
    }

    s.camera.setup_lookat({0.0f, 2.0f, 5.4f}, {0.0f, 1.25f, -0.2f}, {0, 1, 0}, 42.0f, 800, 540);
}

// 19) Barcelona Pavilion Scenes (Daylight, Warm Golden-Hour, Night, Close-ups, Misty Morning)
bool build_pavilion_variant(const std::string& name, Scene& s, const SceneBuildParams& p) {
    PbrtLoadOptions opts;
    opts.load_trees = p.load_trees;
    opts.use_procedural_travertine = p.procedural_travertine;
    if (name == "pavilion_basic") {
        opts.basic_only = true;
    }

    std::string pbrt_path = "assets/barcelona-pavilion/pavilion-day.pbrt";
    if (name == "pavilion_night") {
        pbrt_path = "assets/barcelona-pavilion/pavilion-night.pbrt";
    } else if (name == "pavilion_warm") {
        opts.envmap_override = "assets/cache/barcelona-pavilion/textures/sky_warm.pfm";
    }

    if (!load_pbrt_scene(pbrt_path, s, opts)) return false;

    if (name == "pavilion_basic") {
        // Basic-Tasks-Only lighting (Task B06 ONLY: 1 point sun light + 2 sky area lights; NO HDR envmap A2!)
        s.has_envmap = false;
        Vec3 sky_col = Vec3(0.48f, 0.74f, 0.98f) * 0.72f;
        s.background_color = sky_col;
        // 1) Warm sun point light matching Barcelona daylight sun direction (Task B06: Point Light)
        // Placed at dist=75m (y=44.1m, z=54.0m), cleanly below the overhead sky quad (y=68m) and above horizon fill (y<=16m)
        Vec3 sun_dir = normalize(Vec3(0.369f, 0.588f, 0.720f));
        float sun_dist = 75.0f;
        s.add_point_light(sun_dir * sun_dist, Vec3(1.0f, 0.95f, 0.86f) * (sun_dist * sun_dist * 2.75f));
        // 2) Wide overhead sky area light at y=68m (above sun so it never occludes direct sun rays!) (Task B06: Area Light)
        s.add_area_light_quad({-80.0f, 68.0f, -80.0f}, {180.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 160.0f},
                              sky_col * 1.35f, false);
        // 3) Soft horizon sky-fill area light behind camera (+Z facing -Z into open portico, below sun ray) (Task B06: Area Light)
        s.add_area_light_quad({-32.0f, 0.5f, 36.0f}, {0.0f, 15.0f, 0.0f}, {72.0f, 0.0f, 0.0f},
                              Vec3(0.70f, 0.84f, 0.98f) * 1.15f, false);
        s.default_exposure = 1.0f;
    } else if (name == "pavilion_warm") {
        // Custom warm golden-hour composition looking diagonally across the reflecting pool & travertine portico!
        s.camera.setup_lookat({-11.4f, 1.95f, 8.2f}, {6.0f, 1.75f, -2.0f}, {0, 1, 0}, 43.0f, 1600, 850, 0.010f, 15.0f);
        s.default_exposure = 4.6f;
    } else if (name == "pavilion_closeup_pool") {
        // Close-up of sunlit water pool ripples (Normal Map B3) + reflections of chrome columns & travertine
        s.camera.setup_lookat({-6.0f, 1.65f, 6.4f}, {3.2f, 1.15f, -1.0f}, {0, 1, 0}, 36.0f, 960, 600, 0.0f, 10.0f);
    } else if (name == "pavilion_closeup_marble") {
        // Close-up of polished coated marble/onyx wall (Layered B2) + chrome cruciform column + Barcelona chairs (Principled B1)
        s.camera.setup_lookat({-1.8f, 1.75f, 4.2f}, {7.2f, 1.70f, -1.6f}, {0, 1, 0}, 36.0f, 960, 600, 0.0f, 10.0f);
    } else if (name == "pavilion_closeup_travertine") {
        // Sunlit close-up of Barcelona Pavilion travertine courtyard pavers, bench & travertine wall (Bump Map B4 + procedural B05)
        s.camera.setup_lookat({-7.2f, 1.85f, 8.2f}, {1.0f, 1.05f, 5.2f}, {0, 1, 0}, 42.0f, 960, 600, 0.0f, 8.0f);
    } else if (name == "pavilion_mist") {
        // Morning ground mist hovering over the Barcelona Pavilion reflecting pool (Inhomogeneous Volume B6!)
        Medium mist;
        mist.type = MediumType::Inhomogeneous;
        mist.field = DensityFieldType::HeightFogFBM;
        mist.bounded = true;
        mist.bounds = AABB({-14.0f, -0.1f, -10.0f}, {16.0f, 2.8f, 12.0f});
        mist.height_falloff = 0.72f;
        mist.noise_freq = 0.32f;
        mist.noise_threshold = 0.24f;
        mist.majorant_density = 1.8f;
        mist.sigma_s = Vec3(0.115f, 0.120f, 0.128f);
        mist.sigma_a = Vec3(0.005f, 0.005f, 0.006f);
        mist.g = 0.68f;
        s.add_medium(mist);
    }
    return true;
}

} // namespace

bool build_named_scene(const std::string& name, Scene& scene, const SceneBuildParams& params) {
    if (name == "basic_materials")   { build_basic_materials(scene); return true; }
    if (name == "cornell_lights")    { build_cornell_lights(scene, params); return true; }
    if (name == "procedural_texture"){ build_procedural_texture(scene); return true; }
    if (name == "anti_aliasing")     { build_anti_aliasing(scene); return true; }
    if (name == "depth_of_field")    { build_depth_of_field(scene); return true; }
    if (name == "motion_blur")       { build_motion_blur(scene); return true; }
    if (name == "alpha_shadow")      { build_alpha_shadow(scene); return true; }
    if (name == "hdr_envmap")        { build_hdr_envmap(scene, params); return true; }
    if (name == "veach_mis")         { build_veach_mis(scene); return true; }
    if (name == "mipmap_plane")      { build_mipmap_plane(scene); return true; }
    if (name == "dispersion_prism")  { build_dispersion_prism(scene); return true; }
    if (name == "principled_grid")   { build_principled_grid(scene); return true; }
    if (name == "layered_compare")   { build_layered_compare(scene); return true; }
    if (name == "normal_map_test")   { build_normal_map_test(scene, params); return true; }
    if (name == "bump_map_test")     { build_bump_map_test(scene, params); return true; }
    if (name == "volume_homo")       { build_volume_homo(scene, params); return true; }
    if (name == "volume_inhomo")     { build_volume_inhomo(scene, params); return true; }
    if (name == "volume_emission")   { build_volume_emission(scene, params); return true; }

    if (name == "pavilion_basic" || name == "pavilion_day" || name == "pavilion_warm" || name == "pavilion_night" ||
        name == "pavilion_closeup_pool" || name == "pavilion_closeup_marble" ||
        name == "pavilion_closeup_travertine" || name == "pavilion_mist") {
        return build_pavilion_variant(name, scene, params);
    }

    std::cerr << "Unknown scene: " << name << "\n";
    return false;
}

void print_available_scenes() {
    std::cout << "Available scenes:\n"
              << "  Basic validation:\n"
              << "    basic_materials           (B01/B02: Diffuse, Mirror, Dielectric Glass)\n"
              << "    cornell_lights            (B01/B06: Point vs Small/Large Area Light & RR)\n"
              << "    procedural_texture        (B05: Custom Procedural Travertine & Mapped Textures)\n"
              << "    anti_aliasing             (B07: High-frequency aliasing & pixel filter test)\n"
              << "    depth_of_field            (B08: Thin-lens bokeh & focal plane test)\n"
              << "    motion_blur               (B09: Shutter-sampled animated spheres & shadows)\n"
              << "    alpha_shadow              (B10: Alpha-masked foliage cutouts & shadows)\n"
              << "  Optional A (Guancheng Du):\n"
              << "    hdr_envmap                (A2: HDR envmap Uniform vs Importance sampling)\n"
              << "    veach_mis                 (A3: Classic Veach 4-plate / 4-light MIS benchmark)\n"
              << "    mipmap_plane              (A4: Grazing-angle Bilinear vs Trilinear vs EWA)\n"
              << "    dispersion_prism          (A5: Cauchy/Sellmeier prism & orb rainbow dispersion)\n"
              << "  Optional B (Shuaize Liu):\n"
              << "    principled_grid           (B1: 5x5 Roughness x Metallic Principled BSDF grid)\n"
              << "    layered_compare           (B2: Uncoated vs Clear-Coated vs Tinted Multi-Layer BSDF)\n"
              << "    normal_map_test           (B3: Tangent-space normal map ON/OFF test)\n"
              << "    bump_map_test             (B4: Displaced-tangent height/bump map ON/OFF test)\n"
              << "    volume_homo               (B5: Homogeneous fog light-shaft gallery)\n"
              << "    volume_inhomo             (B6: Inhomogeneous 3D cloud & fog Delta/Ratio tracking)\n"
              << "    volume_emission           (B7: Glowing blackbody volumetric plume vs surface ref)\n"
              << "  Barcelona Pavilion (B03, A1, B8):\n"
              << "    pavilion_basic            (Basic-tasks-only B01-B10 render, excluding all optional tasks)\n"
              << "    pavilion_day              (Main daylight deliverable)\n"
              << "    pavilion_warm             (Custom low-angle golden-hour view)\n"
              << "    pavilion_night            (Night interior blackbody & lantern view)\n"
              << "    pavilion_closeup_pool     (Pool water normal map close-up)\n"
              << "    pavilion_closeup_marble   (Coated marble, chrome & leather chairs close-up)\n"
              << "    pavilion_closeup_travertine (Travertine pavers bump / procedural close-up)\n"
              << "    pavilion_mist             (Morning inhomogeneous courtyard mist)\n";
}

} // namespace pt
