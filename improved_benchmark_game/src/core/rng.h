#pragma once
// Sabit tohumlu uretec: iki kartta da ayni dusman/parcacik dizisi olussun diye std::rand kullanilmaz.
#include <cstdint>

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint32_t next() {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return uint32_t(s >> 32);
    }
    int range(int lo, int hi) { return lo + int(next() % uint32_t(hi - lo + 1)); }   // [lo, hi]
    float unit() { return float(next() >> 8) / 16777216.0f; }                         // [0, 1)
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};
