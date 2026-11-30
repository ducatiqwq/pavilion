#pragma once

#include "core/math.h"
#include "core/ray.h"
#include <algorithm>

namespace pt {

struct AABB {
    Vec3 bmin;
    Vec3 bmax;

    AABB() : bmin(INF, INF, INF), bmax(-INF, -INF, -INF) {}
    AABB(const Vec3& p) : bmin(p), bmax(p) {}
    AABB(const Vec3& mn, const Vec3& mx) : bmin(mn), bmax(mx) {}

    void expand(const Vec3& p) {
        bmin = vmin(bmin, p);
        bmax = vmax(bmax, p);
    }

    void expand(const AABB& o) {
        bmin = vmin(bmin, o.bmin);
        bmax = vmax(bmax, o.bmax);
    }

    Vec3 diagonal() const { return bmax - bmin; }
    Vec3 centroid() const { return (bmin + bmax) * 0.5f; }

    float surface_area() const {
        Vec3 d = bmax - bmin;
        if (d.x < 0.0f || d.y < 0.0f || d.z < 0.0f) return 0.0f;
        return 2.0f * (d.x * d.y + d.y * d.z + d.z * d.x);
    }

    int max_extent() const {
        Vec3 d = bmax - bmin;
        if (d.x > d.y && d.x > d.z) return 0;
        if (d.y > d.z) return 1;
        return 2;
    }

    Vec3 offset(const Vec3& p) const {
        Vec3 o = p - bmin;
        if (bmax.x > bmin.x) o.x /= (bmax.x - bmin.x);
        if (bmax.y > bmin.y) o.y /= (bmax.y - bmin.y);
        if (bmax.z > bmin.z) o.z /= (bmax.z - bmin.z);
        return o;
    }

    bool valid() const {
        return bmin.x <= bmax.x && bmin.y <= bmax.y && bmin.z <= bmax.z;
    }

    // Fast slab ray-box intersection using precomputed inv_dir
    inline bool intersect(const Ray& r, const Vec3& inv_d, float t_max, float& t_hit_near) const {
        float tx0 = (bmin.x - r.o.x) * inv_d.x;
        float tx1 = (bmax.x - r.o.x) * inv_d.x;
        float tmin = std::min(tx0, tx1);
        float tmax = std::max(tx0, tx1);

        float ty0 = (bmin.y - r.o.y) * inv_d.y;
        float ty1 = (bmax.y - r.o.y) * inv_d.y;
        tmin = std::max(tmin, std::min(ty0, ty1));
        tmax = std::min(tmax, std::max(ty0, ty1));

        float tz0 = (bmin.z - r.o.z) * inv_d.z;
        float tz1 = (bmax.z - r.o.z) * inv_d.z;
        tmin = std::max(tmin, std::min(tz0, tz1));
        tmax = std::min(tmax, std::max(tz0, tz1));

        tmin = std::max(tmin, r.t_min);
        tmax = std::min(tmax, t_max);
        t_hit_near = tmin;
        return tmax >= tmin;
    }

    // Full intersection interval for volumetric bounding boxes
    inline bool intersect_interval(const Ray& r, float& t0, float& t1) const {
        float tmin = r.t_min;
        float tmax = r.t_max;
        for (int a = 0; a < 3; ++a) {
            float inv_d = 1.0f / r.d[a];
            float d0 = (bmin[a] - r.o[a]) * inv_d;
            float d1 = (bmax[a] - r.o[a]) * inv_d;
            if (d0 > d1) std::swap(d0, d1);
            tmin = std::max(tmin, d0);
            tmax = std::min(tmax, d1);
            if (tmax < tmin) return false;
        }
        t0 = tmin;
        t1 = tmax;
        return true;
    }

    static AABB transform(const AABB& b, const Transform& xf) {
        AABB out;
        for (int i = 0; i < 8; ++i) {
            Vec3 c(
                (i & 1) ? b.bmax.x : b.bmin.x,
                (i & 2) ? b.bmax.y : b.bmin.y,
                (i & 4) ? b.bmax.z : b.bmin.z
            );
            out.expand(xf.apply_point(c));
        }
        return out;
    }
};

} // namespace pt
