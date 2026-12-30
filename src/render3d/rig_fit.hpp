#pragma once

namespace em::r3d {

// Stable, local-space measurements of the posed body, independent of weapons
// and other attachments. All positions are in metres before ground correction.
struct RigFit {
    float scale = 1, radius = 0, top = 0, head_y = 0;

    [[nodiscard]] constexpr bool valid() const {
        return scale >= .25f && scale <= 4.f && radius > 0 && radius <= 5.f &&
               top > 0 && top <= 8.f && head_y >= 0 && head_y <= 8.f;
    }
    [[nodiscard]] constexpr bool active() const { return radius > 0; }
};

static_assert(!RigFit{}.active() && RigFit{}.scale == 1.f);
static_assert(RigFit{2.f, .4f, .9f, .8f}.valid());
static_assert(!RigFit{0, .4f, .9f, .8f}.valid() && !RigFit{1, 0, .9f, .8f}.valid());

}  // namespace em::r3d
