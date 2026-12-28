#pragma once
#include <array>
#include <vector>
#include <cstdint>

namespace em::inspiration {
struct State {
    struct Chill {
        std::uint32_t target;
        std::int64_t start, end, ready;
        int peak;
    };
    struct Frost {
        int x, y, slow;
        std::int64_t end;
    };
    std::vector<Chill> chills;
    std::vector<Frost> frost;
    std::int64_t frost_tick=0, glacial_ready=0, chilled_until=0;
    std::uint32_t chilled_by=0;
    std::int64_t strike_ready=0, strike_until=0, combat_start=-100'000, loot_until=0;
    int loot_hits=0, strike_fraction=0;
    std::int64_t next_swap=360'000, saved_cd=0, flash_ready=0, flash_end=0, combat_at=-100'000;
    std::int64_t avarice_until=0, drink_ready=0, absorb_ready=180'000;
    std::int64_t predator_ready=150'000, predator_channel=0, predator_until=0;
    std::int32_t flash_x=0, flash_y=0, start_x=0, start_y=0;
    std::uint32_t swaps_seen=0;
    std::int64_t sense_ready=0;
    std::uint8_t vision_stacks=0, mementos=0, tracked_by=0;
    std::array<std::uint8_t,3> history{};
    std::array<std::uint8_t,4> absorbed{};
    int swaps=0, original=-1, swapped_slot=-1, flash_slot=-1;
    std::int64_t saved_charge=0;
    std::uint8_t charges_used=0;
    std::uint8_t biscuits=0, eaten=0, tonics=0;
    bool footwear=false, watch=false, dematerializer=false, loan=false;
};
}  // namespace em::inspiration
