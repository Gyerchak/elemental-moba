#pragma once
#include <cstdint>
#include <vector>

namespace em::domination {
struct State {
    using Time = std::int64_t;
    struct Contact { std::uint32_t id; Time when, cast; int slot; };
    std::vector<Contact> charges, blades;
    Time key_ready = 0, taste_ready = 0, cheap_ready = 0, impact_ready = 0;
    Time mobile_until = 0, hail_until = 0;
    int souls = 0, remaining = 0;
    bool hidden = false;
};
}
