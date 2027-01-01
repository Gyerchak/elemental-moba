#pragma once
#include "render3d/model.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace em::r3d {

// Sampling uses upper_bound. Some imported channels repeat an earlier
// segment, including equal timestamps. Keep each complete value with its
// time and use the last authored sample at a tie. Canonical tracks stay put.
[[nodiscard]] inline bool order_samples(Channel& ch, std::size_t stride) {
    const auto& t = ch.times;
    if (t.empty() || (stride != 3 && stride != 4) || ch.values.size() / stride != t.size() ||
        ch.values.size() % stride != 0) return false;
    // A non-finite scale would propagate through every child of a
    // joint. Omit only that track, leaving its bind transform in place.
    if (!std::ranges::all_of(ch.values, [](float v) { return std::isfinite(v); })) return false;
    bool ordered = true;
    for (std::size_t i = 0; i < t.size(); ++i) {
        if (!std::isfinite(t[i]) || t[i] < 0.f) return false;
        if (i && t[i] <= t[i - 1]) ordered = false;
    }
    if (ordered) return true;
    std::vector<std::size_t> order(t.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return t[a] < t[b]; });
    std::vector<float> times, vals;
    times.reserve(t.size());
    vals.reserve(t.size() * stride);
    for (const auto i : order) {
        if (times.empty() || t[i] != times.back()) times.push_back(t[i]);
        else vals.resize(vals.size() - stride);
        const auto start = ch.values.begin() + std::ptrdiff_t(i * stride);
        vals.insert(vals.end(), start, start + std::ptrdiff_t(stride));
    }
    ch.times.swap(times);
    ch.values.swap(vals);
    return true;
}

}  // namespace em::r3d
