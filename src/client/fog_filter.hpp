#pragma once
// [U-778] The client and the headless reference check share this integer filter.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>

#include "core/grid.hpp"

namespace em {

// The visibility solver returns bytes. Avoid testing the terrain and light map
// in entirely unseen runs. The callback still visits visible cells in row order.
template <class Visible> void paint_fog(std::span<std::uint32_t> pixels, std::span<const std::uint8_t> visibility, std::uint32_t hidden, Visible visible) {
    constexpr std::array<std::uint8_t, 32> empty{};
    static_assert(kGridSize % empty.size() == 0);
    std::ranges::fill(pixels, hidden);
    for (std::size_t base = 0; base < pixels.size(); base += empty.size()) {
        if (!std::memcmp(visibility.data() + base, empty.data(), empty.size()))
            continue;
        for (std::size_t i = base; i < base + empty.size(); ++i)
            if (visibility[i])
                pixels[i] = visible(int(i % kGridSize), int(i / kGridSize));
    }
}

// Horizontal sums for just three rows. There is only one division, after
// summing all nine samples, exactly as with the direct 3×3 convolution.
// The outermost pixels and the packed RGB channels remain untouched.
inline void smooth_fog_alpha(std::span<std::uint32_t> pixels) {
    using Row = std::array<std::uint16_t, kGridSize>;
    std::array<Row, 3> rows;
    auto horizontal = [&](Row &dst, int y) {
        const auto *in = pixels.data() + y * kGridSize;
        for (int x = 1; x < kGridSize - 1; ++x)
            dst[x] = std::uint16_t((in[x - 1] >> 24) + (in[x] >> 24) + (in[x + 1] >> 24));
    };
    horizontal(rows[0], 0);
    horizontal(rows[1], 1);
    for (int y = 1; y < kGridSize - 1; ++y) {
        horizontal(rows[(y + 1) % 3], y + 1);
        auto *out = pixels.data() + y * kGridSize;
        for (int x = 1; x < kGridSize - 1; ++x) {
            const unsigned sum = rows[0][x] + rows[1][x] + rows[2][x];
            out[x] = (out[x] & 0xffffffu) | ((sum / 9u) << 24);
        }
    }
}
} // namespace em
