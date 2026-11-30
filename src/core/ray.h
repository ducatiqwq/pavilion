#pragma once

#include "core/math.h"

namespace pt {

struct Ray {
    Vec3 o;
    Vec3 d;
    float t_min = 1e-4f;
    float t_max = INF;
    float time = 0.0f;        // Shutter time in [0, 1] for motion blur (B09)
    float wavelength = 0.0f;  // nm in [380, 780] for spectral dispersion (A5); 0 = RGB mode

    Ray() = default;
    Ray(const Vec3& o_, const Vec3& d_, float tmin_ = 1e-4f, float tmax_ = INF,
        float time_ = 0.0f, float wl_ = 0.0f)
        : o(o_), d(d_), t_min(tmin_), t_max(tmax_), time(time_), wavelength(wl_) {}

    Vec3 at(float t) const { return o + d * t; }
};

struct RayDifferential : public Ray {
    bool has_differentials = false;
    Vec3 rx_o, rx_d;
    Vec3 ry_o, ry_d;

    RayDifferential() = default;
    explicit RayDifferential(const Ray& r) : Ray(r), has_differentials(false) {}

    void scale_differentials(float s) {
        rx_o = o + (rx_o - o) * s;
        ry_o = o + (ry_o - o) * s;
        rx_d = d + (rx_d - d) * s;
        ry_d = d + (ry_d - d) * s;
    }
};

struct SurfaceInteraction {
    float t = INF;
    Vec3 p;
    Vec3 ng;          // Geometric normal (always oriented to face incoming ray)
    Vec3 ns;          // Shading normal (interpolated + normal/bump mapped, oriented in same hemisphere as ng)
    Vec3 dpdu;        // Surface partial derivative wrt u (world space)
    Vec3 dpdv;        // Surface partial derivative wrt v (world space)
    Vec2 uv;
    Vec3 wo;          // Outgoing direction (-ray.d, normalized)
    bool front_face = true;

    // Texture differentials for adaptive mipmapping (A4)
    float dudx = 0.0f, dvdx = 0.0f;
    float dudy = 0.0f, dvdy = 0.0f;

    int mat_id = -1;
    int area_light_id = -1;
    int alpha_tex_id = -1;
    int medium_interior = -1;
    int medium_exterior = -1;

    // Offset ray origin slightly along geometric normal to avoid self-intersection
    Vec3 offset_origin(const Vec3& dir) const {
        float sign = dot(dir, ng) >= 0.0f ? 1.0f : -1.0f;
        // Scale offset gently with coordinate magnitude
        float scale = std::max(1.0f, std::max(std::abs(p.x), std::max(std::abs(p.y), std::abs(p.z))));
        return p + ng * (sign * 1e-4f * scale);
    }

    // Compute screen-space UV partials (dudx, dvdx, dudy, dvdy) from ray differentials (Igehy 1999 / PBRT)
    void compute_differentials(const RayDifferential& rd) {
        dudx = dvdx = dudy = dvdy = 0.0f;
        if (!rd.has_differentials) return;

        float d_plane = dot(ng, p);
        float tx_denom = dot(ng, rd.rx_d);
        float ty_denom = dot(ng, rd.ry_d);
        if (std::abs(tx_denom) < 1e-8f || std::abs(ty_denom) < 1e-8f) return;

        float tx = (d_plane - dot(ng, rd.rx_o)) / tx_denom;
        float ty = (d_plane - dot(ng, rd.ry_o)) / ty_denom;
        if (!std::isfinite(tx) || !std::isfinite(ty)) return;

        Vec3 px = rd.rx_o + rd.rx_d * tx;
        Vec3 py = rd.ry_o + rd.ry_d * ty;
        Vec3 dpdx = px - p;
        Vec3 dpdy = py - p;

        // Project onto two axes with largest normal component excluded, or solve normal equations:
        // [dpdu.dpdu  dpdu.dpdv] [du] = [dpdu.dp]
        // [dpdu.dpdv  dpdv.dpdv] [dv]   [dpdv.dp]
        float a00 = dot(dpdu, dpdu);
        float a01 = dot(dpdu, dpdv);
        float a11 = dot(dpdv, dpdv);
        float det = a00 * a11 - a01 * a01;
        if (std::abs(det) < 1e-12f) return;
        float inv_det = 1.0f / det;

        float bx0 = dot(dpdu, dpdx), bx1 = dot(dpdv, dpdx);
        dudx = (a11 * bx0 - a01 * bx1) * inv_det;
        dvdx = (a00 * bx1 - a01 * bx0) * inv_det;

        float by0 = dot(dpdu, dpdy), by1 = dot(dpdv, dpdy);
        dudy = (a11 * by0 - a01 * by1) * inv_det;
        dvdy = (a00 * by1 - a01 * by0) * inv_det;

        if (!std::isfinite(dudx) || !std::isfinite(dvdx)) { dudx = dvdx = 0.0f; }
        if (!std::isfinite(dudy) || !std::isfinite(dvdy)) { dudy = dvdy = 0.0f; }
    }
};

} // namespace pt
