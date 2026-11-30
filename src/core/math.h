#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace pt {

constexpr float PI      = 3.14159265358979323846f;
constexpr float TWO_PI  = 6.28318530717958647692f;
constexpr float INV_PI  = 0.31830988618379067154f;
constexpr float INV_2PI = 0.15915494309189533577f;
constexpr float INV_4PI = 0.07957747154594766788f;
constexpr float INF     = std::numeric_limits<float>::infinity();
constexpr float EPS     = 1e-6f;

inline float clampf(float x, float lo, float hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float deg_to_rad(float deg) {
    return deg * (PI / 180.0f);
}

inline float sqr(float x) { return x * x; }

inline float safe_sqrt(float x) {
    return std::sqrt(std::max(0.0f, x));
}

struct Vec2 {
    float x = 0.0f, y = 0.0f;
    Vec2() = default;
    Vec2(float v) : x(v), y(v) {}
    Vec2(float x_, float y_) : x(x_), y(y_) {}

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { float inv = 1.0f / s; return {x * inv, y * inv}; }
    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    float length_sq() const { return x * x + y * y; }
    float length() const { return std::sqrt(length_sq()); }
};

inline Vec2 operator*(float s, const Vec2& v) { return v * s; }

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3() = default;
    explicit Vec3(float v) : x(v), y(v), z(v) {}
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    float& operator[](int i) { return (&x)[i]; }
    float operator[](int i) const { return (&x)[i]; }

    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator/(const Vec3& o) const { return {x / o.x, y / o.y, z / o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { float inv = 1.0f / s; return {x * inv, y * inv, z * inv}; }

    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(const Vec3& o) { x *= o.x; y *= o.y; z *= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    Vec3& operator/=(float s) { float inv = 1.0f / s; x *= inv; y *= inv; z *= inv; return *this; }

    float length_sq() const { return x * x + y * y + z * z; }
    float length() const { return std::sqrt(length_sq()); }
    float max_component() const { return std::max(x, std::max(y, z)); }
    float min_component() const { return std::min(x, std::min(y, z)); }
    float avg() const { return (x + y + z) * (1.0f / 3.0f); }
    float luminance() const { return 0.212671f * x + 0.715160f * y + 0.072169f * z; }
    bool is_zero() const { return x == 0.0f && y == 0.0f && z == 0.0f; }
    bool is_finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

inline Vec3 normalize(const Vec3& v) {
    float l = v.length();
    return l > 0.0f ? v / l : Vec3(0.0f);
}

inline Vec3 vmin(const Vec3& a, const Vec3& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}

inline Vec3 vmax(const Vec3& a, const Vec3& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}

inline Vec3 vclamp(const Vec3& v, float lo, float hi) {
    return {clampf(v.x, lo, hi), clampf(v.y, lo, hi), clampf(v.z, lo, hi)};
}

inline Vec3 vlerp(const Vec3& a, const Vec3& b, float t) {
    return a * (1.0f - t) + b * t;
}

inline Vec3 vexp(const Vec3& v) {
    return {std::exp(v.x), std::exp(v.y), std::exp(v.z)};
}

inline Vec3 vsqrt(const Vec3& v) {
    return {safe_sqrt(v.x), safe_sqrt(v.y), safe_sqrt(v.z)};
}

inline Vec3 vpow(const Vec3& v, float e) {
    return {std::pow(std::max(0.0f, v.x), e),
            std::pow(std::max(0.0f, v.y), e),
            std::pow(std::max(0.0f, v.z), e)};
}

inline Vec3 reflect(const Vec3& wo, const Vec3& n) {
    return -wo + 2.0f * dot(wo, n) * n;
}

// Refract outgoing vector wo across normal n with eta = eta_i / eta_t.
// Returns false on total internal reflection.
inline bool refract(const Vec3& wi, const Vec3& n, float eta, Vec3& wt) {
    float cos_theta_i = dot(n, wi);
    float sin2_theta_i = std::max(0.0f, 1.0f - cos_theta_i * cos_theta_i);
    float sin2_theta_t = eta * eta * sin2_theta_i;
    if (sin2_theta_t >= 1.0f) return false;
    float cos_theta_t = std::sqrt(1.0f - sin2_theta_t);
    wt = -wi * eta + n * (eta * cos_theta_i - cos_theta_t);
    return true;
}

// Orthonormal basis (local Z = normal) using Duff et al. (2017) branchless construction
struct ONB {
    Vec3 t, b, n;

    ONB() : t(1, 0, 0), b(0, 1, 0), n(0, 0, 1) {}

    explicit ONB(const Vec3& normal) : n(normalize(normal)) {
        float sign = std::copysign(1.0f, n.z);
        float a = -1.0f / (sign + n.z);
        float bb = n.x * n.y * a;
        t = Vec3(1.0f + sign * n.x * n.x * a, sign * bb, -sign * n.x);
        b = Vec3(bb, sign + n.y * n.y * a, -n.y);
    }

    static ONB from_normal_tangent(const Vec3& normal, const Vec3& tangent) {
        ONB o;
        o.n = normalize(normal);
        Vec3 tp = tangent - o.n * dot(tangent, o.n);
        if (tp.length_sq() < 1e-10f) return ONB(o.n);
        o.t = normalize(tp);
        o.b = cross(o.n, o.t);
        return o;
    }

    Vec3 to_world(const Vec3& v) const {
        return t * v.x + b * v.y + n * v.z;
    }

    Vec3 to_local(const Vec3& v) const {
        return {dot(v, t), dot(v, b), dot(v, n)};
    }
};

// Local-frame trigonometric helpers (z-up)
inline float cos_theta(const Vec3& w) { return w.z; }
inline float cos2_theta(const Vec3& w) { return w.z * w.z; }
inline float abs_cos_theta(const Vec3& w) { return std::abs(w.z); }
inline float sin2_theta(const Vec3& w) { return std::max(0.0f, 1.0f - cos2_theta(w)); }
inline float sin_theta(const Vec3& w) { return std::sqrt(sin2_theta(w)); }
inline float tan_theta(const Vec3& w) { return sin_theta(w) / cos_theta(w); }
inline float tan2_theta(const Vec3& w) { return sin2_theta(w) / std::max(1e-12f, cos2_theta(w)); }
inline bool same_hemisphere(const Vec3& w, const Vec3& wp) { return w.z * wp.z > 0.0f; }

inline Vec3 spherical_direction(float sin_t, float cos_t, float phi) {
    return {sin_t * std::cos(phi), sin_t * std::sin(phi), cos_t};
}

// Concentric disk sampling (Shirley & Chiu)
inline Vec2 concentric_sample_disk(const Vec2& u) {
    Vec2 uo = u * 2.0f - Vec2(1.0f, 1.0f);
    if (uo.x == 0.0f && uo.y == 0.0f) return {0.0f, 0.0f};
    float theta, r;
    if (std::abs(uo.x) > std::abs(uo.y)) {
        r = uo.x;
        theta = (PI * 0.25f) * (uo.y / uo.x);
    } else {
        r = uo.y;
        theta = (PI * 0.5f) - (PI * 0.25f) * (uo.x / uo.y);
    }
    return {r * std::cos(theta), r * std::sin(theta)};
}

inline Vec3 cosine_sample_hemisphere(const Vec2& u) {
    Vec2 d = concentric_sample_disk(u);
    float z = safe_sqrt(1.0f - d.x * d.x - d.y * d.y);
    return {d.x, d.y, z};
}

inline Vec3 uniform_sample_sphere(const Vec2& u) {
    float z = 1.0f - 2.0f * u.x;
    float r = safe_sqrt(1.0f - z * z);
    float phi = TWO_PI * u.y;
    return {r * std::cos(phi), r * std::sin(phi), z};
}

inline float power_heuristic(int nf, float f_pdf, int ng, float g_pdf) {
    float f = nf * f_pdf;
    float g = ng * g_pdf;
    float f2 = f * f;
    float denom = f2 + g * g;
    return denom > 0.0f ? f2 / denom : 0.0f;
}

inline float balance_heuristic(int nf, float f_pdf, int ng, float g_pdf) {
    float f = nf * f_pdf;
    float g = ng * g_pdf;
    float denom = f + g;
    return denom > 0.0f ? f / denom : 0.0f;
}

// 4x4 row-major matrix and Transform
struct Mat4 {
    float m[4][4];

    Mat4() {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                m[i][j] = (i == j) ? 1.0f : 0.0f;
    }

    static Mat4 identity() { return Mat4(); }

    Mat4 operator*(const Mat4& o) const {
        Mat4 r;
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) s += m[i][k] * o.m[k][j];
                r.m[i][j] = s;
            }
        }
        return r;
    }

    Mat4 transpose() const {
        Mat4 r;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                r.m[i][j] = m[j][i];
        return r;
    }

    // Gauss-Jordan inversion (in double precision for numerical stability)
    Mat4 inverse() const {
        double a[4][8];
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                a[i][j] = m[i][j];
                a[i][j + 4] = (i == j) ? 1.0 : 0.0;
            }
        }
        for (int i = 0; i < 4; ++i) {
            int piv = i;
            double maxv = std::abs(a[i][i]);
            for (int r = i + 1; r < 4; ++r) {
                if (std::abs(a[r][i]) > maxv) { maxv = std::abs(a[r][i]); piv = r; }
            }
            if (maxv < 1e-18) return Mat4::identity();
            if (piv != i) {
                for (int c = 0; c < 8; ++c) std::swap(a[i][c], a[piv][c]);
            }
            double diag = a[i][i];
            for (int c = 0; c < 8; ++c) a[i][c] /= diag;
            for (int r = 0; r < 4; ++r) {
                if (r == i) continue;
                double f = a[r][i];
                for (int c = 0; c < 8; ++c) a[r][c] -= f * a[i][c];
            }
        }
        Mat4 inv;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                inv.m[i][j] = static_cast<float>(a[i][j + 4]);
        return inv;
    }
};

struct Transform {
    Mat4 m;
    Mat4 m_inv;

    Transform() = default;
    explicit Transform(const Mat4& mat) : m(mat), m_inv(mat.inverse()) {}
    Transform(const Mat4& mat, const Mat4& inv) : m(mat), m_inv(inv) {}

    Transform inverse() const { return Transform(m_inv, m); }

    Transform operator*(const Transform& o) const {
        return Transform(m * o.m, o.m_inv * m_inv);
    }

    bool is_identity() const {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                if (std::abs(m.m[i][j] - (i == j ? 1.0f : 0.0f)) > 1e-6f)
                    return false;
        return true;
    }

    bool swaps_handedness() const {
        float det =
            m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1]) -
            m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0]) +
            m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
        return det < 0.0f;
    }

    Vec3 apply_point(const Vec3& p) const {
        float x = m.m[0][0] * p.x + m.m[0][1] * p.y + m.m[0][2] * p.z + m.m[0][3];
        float y = m.m[1][0] * p.x + m.m[1][1] * p.y + m.m[1][2] * p.z + m.m[1][3];
        float z = m.m[2][0] * p.x + m.m[2][1] * p.y + m.m[2][2] * p.z + m.m[2][3];
        float w = m.m[3][0] * p.x + m.m[3][1] * p.y + m.m[3][2] * p.z + m.m[3][3];
        if (w == 1.0f || w == 0.0f) return {x, y, z};
        float iw = 1.0f / w;
        return {x * iw, y * iw, z * iw};
    }

    Vec3 apply_vector(const Vec3& v) const {
        return {
            m.m[0][0] * v.x + m.m[0][1] * v.y + m.m[0][2] * v.z,
            m.m[1][0] * v.x + m.m[1][1] * v.y + m.m[1][2] * v.z,
            m.m[2][0] * v.x + m.m[2][1] * v.y + m.m[2][2] * v.z
        };
    }

    Vec3 apply_normal(const Vec3& n) const {
        // Normals transform by inverse transpose
        return {
            m_inv.m[0][0] * n.x + m_inv.m[1][0] * n.y + m_inv.m[2][0] * n.z,
            m_inv.m[0][1] * n.x + m_inv.m[1][1] * n.y + m_inv.m[2][1] * n.z,
            m_inv.m[0][2] * n.x + m_inv.m[1][2] * n.y + m_inv.m[2][2] * n.z
        };
    }

    static Transform translate(const Vec3& d) {
        Mat4 mat, inv;
        mat.m[0][3] = d.x; mat.m[1][3] = d.y; mat.m[2][3] = d.z;
        inv.m[0][3] = -d.x; inv.m[1][3] = -d.y; inv.m[2][3] = -d.z;
        return Transform(mat, inv);
    }

    static Transform scale(float x, float y, float z) {
        Mat4 mat, inv;
        mat.m[0][0] = x; mat.m[1][1] = y; mat.m[2][2] = z;
        inv.m[0][0] = 1.0f / x; inv.m[1][1] = 1.0f / y; inv.m[2][2] = 1.0f / z;
        return Transform(mat, inv);
    }

    static Transform rotate(float deg, const Vec3& axis) {
        Vec3 a = normalize(axis);
        float rad = deg_to_rad(deg);
        float s = std::sin(rad), c = std::cos(rad);
        Mat4 mat;
        mat.m[0][0] = a.x * a.x + (1.0f - a.x * a.x) * c;
        mat.m[0][1] = a.x * a.y * (1.0f - c) - a.z * s;
        mat.m[0][2] = a.x * a.z * (1.0f - c) + a.y * s;

        mat.m[1][0] = a.x * a.y * (1.0f - c) + a.z * s;
        mat.m[1][1] = a.y * a.y + (1.0f - a.y * a.y) * c;
        mat.m[1][2] = a.y * a.z * (1.0f - c) - a.x * s;

        mat.m[2][0] = a.x * a.z * (1.0f - c) - a.y * s;
        mat.m[2][1] = a.y * a.z * (1.0f - c) + a.x * s;
        mat.m[2][2] = a.z * a.z + (1.0f - a.z * a.z) * c;
        return Transform(mat, mat.transpose());
    }

    // PBRT-compatible LookAt (world-to-camera matrix, +Z forward, +Y up, left-handed as in PBRT)
    static Transform pbrt_look_at(const Vec3& pos, const Vec3& look, const Vec3& up) {
        Mat4 cam_to_world;
        cam_to_world.m[0][3] = pos.x;
        cam_to_world.m[1][3] = pos.y;
        cam_to_world.m[2][3] = pos.z;
        cam_to_world.m[3][3] = 1.0f;

        Vec3 dir = normalize(look - pos);
        Vec3 right = normalize(cross(normalize(up), dir));
        Vec3 new_up = cross(dir, right);

        cam_to_world.m[0][0] = right.x;  cam_to_world.m[0][1] = new_up.x; cam_to_world.m[0][2] = dir.x;
        cam_to_world.m[1][0] = right.y;  cam_to_world.m[1][1] = new_up.y; cam_to_world.m[1][2] = dir.y;
        cam_to_world.m[2][0] = right.z;  cam_to_world.m[2][1] = new_up.z; cam_to_world.m[2][2] = dir.z;
        return Transform(cam_to_world.inverse(), cam_to_world);
    }

    static Transform lerp(const Transform& a, const Transform& b, float t) {
        Mat4 mat;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                mat.m[i][j] = lerpf(a.m.m[i][j], b.m.m[i][j], t);
        return Transform(mat);
    }
};

} // namespace pt
