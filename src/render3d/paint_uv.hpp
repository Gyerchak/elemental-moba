#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace em::r3d::paint {
// EMUV1 keeps alternate material coordinates external to the rig. The tag is
// an inexpensive check for stale exports and vertex reordering.
constexpr std::uint32_t position_tag(std::span<const float> xyz) noexcept {
    std::uint32_t h = 2166136261u;
    for (float f : xyz) h = (h ^ std::bit_cast<std::uint32_t>(f)) * 16777619u;
    return h;
}

struct Chart {
    std::vector<float> uv;
    int width{}, height{};

    // Both resolutions sample the same normalized, position-checked coordinates.
    // A partially updated or mismatched layer must leave the next fallback usable.
    constexpr bool accepts(int w, int h, bool high_resolution) const noexcept {
        const int scale = high_resolution ? 2 : 1;
        return !uv.empty() && width > 0 && height > 0 &&
               width <= 4096 / scale && height <= 4096 / scale &&
               w == scale * width && h == scale * height;
    }
};

constexpr Chart parse(std::string_view text, std::span<const float> xyz) {
    if (!text.starts_with("EMUV1 ") || xyz.empty() || xyz.size() % 3 || xyz.size() / 3 > 1'000'000) return {};
    text.remove_prefix(6);
    auto skip = [&] {
        while (!text.empty() && (text.front() == ' ' || text.front() == '\n' || text.front() == '\r' || text.front() == '\t'))
            text.remove_prefix(1);
    };
    auto number = [&](std::uint32_t& result) {
        skip();
        result = 0;
        if (text.empty() || text.front() < '0' || text.front() > '9') return false;
        while (!text.empty() && text.front() >= '0' && text.front() <= '9') {
            const auto v = unsigned(text.front() - '0');
            if (result > (UINT32_MAX - v) / 10u) return false;
            result = 10u * result + v;
            text.remove_prefix(1);
        }
        return true;
    };
    std::uint32_t vertices{}, tag{}, width{}, height{};
    if (!number(vertices) || vertices != xyz.size()/3 || !number(tag) || tag != position_tag(xyz) ||
        !number(width) || !width || width > 4096 || !number(height) || !height || height > 4096) return {};
    Chart chart{{},int(width),int(height)};
    chart.uv.resize(vertices*2);
    for (auto& f : chart.uv) {
        std::uint32_t q{};
        if (!number(q) || q > 65535) return {};
        f = float(q) / 65535.f;
    }
    skip();
    if (!text.empty()) return {};
    return chart;
}
}  // namespace em::r3d::paint
