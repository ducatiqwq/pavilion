#pragma once

#include "core/math.h"
#include <cstdint>

namespace pt {

// Low-discrepancy Halton sequence with Cranley-Patterson random shift
inline float radical_inverse(int base, uint64_t a) {
    float inv_base = 1.0f / static_cast<float>(base);
    uint64_t reversed = 0;
    float inv_base_n = 1.0f;
    while (a > 0) {
        uint64_t next = a / base;
        uint64_t digit = a - next * base;
        reversed = reversed * base + digit;
        inv_base_n *= inv_base;
        a = next;
    }
    return std::min(0.99999994f, static_cast<float>(reversed) * inv_base_n);
}

inline float halton_cranley_patterson(int dim, uint64_t index, float shift) {
    static constexpr int PRIMES[16] = {
        2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53
    };
    float v = radical_inverse(PRIMES[dim & 15], index) + shift;
    return v >= 1.0f ? v - 1.0f : v;
}

// Deterministic PCG32 PRNG (O'Neill 2014) with optional Cranley-Patterson Halton QMC prefix
class RNG {
public:
    RNG(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t seq = 0xda3e39cb94b95bdbULL) {
        reseed(seed, seq);
    }

    void reseed(uint64_t seed, uint64_t seq = 1) {
        state_ = 0U;
        inc_ = (seq << 1u) | 1u;
        next_u32();
        state_ += seed;
        next_u32();
        qmc_enabled_ = false;
    }

    // Activate 100% unbiased Cranley-Patterson shifted Halton QMC for dimensions [start_dim..15]
    void enable_qmc(uint64_t sample_index, const float* pixel_shifts, int start_dim = 2) {
        qmc_enabled_ = (pixel_shifts != nullptr && start_dim < 16);
        qmc_index_ = sample_index;
        qmc_shifts_ = pixel_shifts;
        qmc_dim_ = start_dim;
    }

    uint32_t next_u32() {
        uint64_t oldstate = state_;
        state_ = oldstate * 6364136223846793005ULL + inc_;
        uint32_t xorshifted = static_cast<uint32_t>(((oldstate >> 18u) ^ oldstate) >> 27u);
        uint32_t rot = static_cast<uint32_t>(oldstate >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((-rot) & 31));
    }

    // Uniform float in [0, 1)
    float next_float() {
        if (qmc_enabled_ && qmc_dim_ < 16) {
            int d = qmc_dim_++;
            return halton_cranley_patterson(d, qmc_index_, qmc_shifts_[d]);
        }
        return std::min(0.99999994f, next_u32() * 2.3283064365386963e-10f);
    }

    Vec2 next_2d() {
        return {next_float(), next_float()};
    }

private:
    uint64_t state_ = 0;
    uint64_t inc_ = 1;
    bool qmc_enabled_ = false;
    uint64_t qmc_index_ = 0;
    const float* qmc_shifts_ = nullptr;
    int qmc_dim_ = 16;
};

// Hash helper for deterministic per-pixel seeding
inline uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

} // namespace pt
