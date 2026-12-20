#pragma once
// [U-778] The terrain and light maps are RGBA8. Bound the changes in each
// horizontal band and merge consecutive bands with identical spans. At most
// 16 transfers per map, one for a full update, none if the pixels are unchanged.
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <span>

#include "core/grid.hpp"

namespace em::r3d {

class GridUpload {
    static constexpr int kWidth = 64, kHeight = 32;  // 256-byte pitch, 8 KiB per tile
    static_assert(kGridSize == 8 * kWidth && kGridSize % kHeight == 0);
    std::array<std::uint8_t, kGridSize / kHeight> rows_{};

public:
    void clear() { rows_.fill(0); }
    void full() { rows_.fill(255); }
    void mark(int x, int y) { rows_[y / kHeight] |= std::uint8_t(1u << (x / kWidth)); }

    // The light map already has a list of the pixels that might change
    // during this fade. At low speed consecutive alpha values can round to
    // the same byte. Keep pending uploads until the GPU accepts the frame.
    void update(std::span<std::uint32_t> current, std::span<const std::uint32_t> next, std::span<const std::uint32_t> changed) {
        for (const std::uint32_t i : changed)
            if (i < current.size() && current[i] != next[i]) {
                current[i] = next[i];
                mark(int(i % kGridSize), int(i / kGridSize));
            }
    }

    void regions(auto emit) const {
        for (int i = 0; i < int(rows_.size()); ++i) {
            const auto mask = rows_[i];
            if (!mask) continue;
            const int x = std::countr_zero(mask) * kWidth;
            const int width = kGridSize - std::countl_zero(mask) * kWidth - x;
            const int first = i;
            while (i + 1 < int(rows_.size()) && rows_[i + 1] == mask) ++i;
            emit(x, first * kHeight, width, (i + 1 - first) * kHeight);
        }
    }

    [[nodiscard]] std::uint32_t bytes() const {
        std::uint32_t size = 0;
        regions([&](int, int, int w, int h) { size += std::uint32_t(w * h * 4); });
        return size;
    }
    void pack(std::uint8_t* dst, const void* pixels) const {
        const auto* src = static_cast<const std::uint8_t*>(pixels);
        regions([&](int x, int y, int w, int h) {
            if (w == kGridSize) {
                std::memcpy(dst, src + y * kGridSize * 4, w * h * 4);
                dst += w * h * 4;
            } else {
                for (int j = y; j < y + h; ++j) {
                    std::memcpy(dst, src + (j * kGridSize + x) * 4, w * 4);
                    dst += w * 4;
                }
            }
        });
    }
};

}  // namespace em::r3d
