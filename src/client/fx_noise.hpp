#pragma once
// [U-665] The random numbers the skill looks are drawn with (client/drawn_fx.cpp, client/realistic_fx.cpp): the same every frame for the
// same keys, and wig, a random value that moves with the real time.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace em {

// a fixed random value 0…1 for the keys (a, b)
[[nodiscard]] inline float rnd01(std::uint32_t a, std::uint32_t b) {
    std::uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u) * 2246822519u;
    h ^= h >> 15, h *= 3266489917u, h ^= h >> 13;
    return float(h & 0xFFFFFF) / 16777215.f;
}

// a random value 0…1 that moves with the real time t (s): new random keys `rate` times a second, eased from one to the next. The looks
// re-picked their jitter that many times a second (the drawn look "on twos", 12): on a 240 Hz screen a shape stood still for 20 frames,
// then jumped; now it moves a little every frame
[[nodiscard]] inline float wig(std::uint32_t seed, std::uint32_t k, float t, float rate = 12.f) {
    const float x = std::max(0.f, t) * rate, f = std::floor(x), q = x - f;
    const float a = rnd01(seed + std::uint32_t(f), k), b = rnd01(seed + std::uint32_t(f) + 1, k);
    return a + (b - a) * q * q * (3 - 2 * q);
}

}  // namespace em
