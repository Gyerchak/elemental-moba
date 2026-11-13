#pragma once
// Deterministic noise of the map generators: the same terrain on every machine (was a copy in each generator).
#include <cmath>
#include <cstdint>

namespace em::mapnoise {

// splitmix-style hash of a cell
constexpr std::uint32_t hash(int x, int y, std::uint32_t salt) {
    std::uint64_t z = (std::uint64_t(std::uint32_t(x)) << 32 | std::uint32_t(y)) + salt * 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return std::uint32_t(z ^ (z >> 31));
}

// [U-544] smooth value noise (0 … 1) on a `scale`-cell lattice: forests, coasts and rivers with natural edges
inline double smooth_noise(double x, double y, double scale, std::uint32_t salt) {
    const double fx = x / scale, fy = y / scale;
    const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
    auto r = [&](int a, int b) { return double(hash(a, b, salt) % 1000) / 999.0; };
    auto ease = [](double t) { return t * t * (3 - 2 * t); };
    const double tx = ease(fx - ix), ty = ease(fy - iy);
    return (r(ix, iy) * (1 - tx) + r(ix + 1, iy) * tx) * (1 - ty) + (r(ix, iy + 1) * (1 - tx) + r(ix + 1, iy + 1) * tx) * ty;
}

}  // namespace em::mapnoise
