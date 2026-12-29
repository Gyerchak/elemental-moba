#include "game/mechanics/possession.hpp"
#include "net/protocol.hpp"

#include <cstddef>

namespace {
using namespace em;

constexpr bool exit_keys() {
    constexpr auto r = std::uint8_t(Slot::R);
    for (auto original : {AbilityRt{}, AbilityRt{.rank = 2, .mc = {}}, AbilityRt{.rank = 3, .cd_end_ms = 80'000, .mc = {}}}) {
        Unit u{};
        u.saved_keys.back() = original;
        u.ab[r].rank = 1;
        u.ab[r].cd_end_ms = 1'000;
        u.casting = u.has_queued = true;
        u.cast = u.order = {.kind = OrderKind::Cast, .slot = r};
        u.cast_end_ms = 9'800 + 500;
        u.queued = {.kind = CmdKind::Cast, .slot = r};
        possession::restore_keys(u);
        if (u.casting || u.cast_end_ms || u.has_queued || u.order.kind != OrderKind::None ||
            u.ab[r].rank != original.rank || u.ab[r].cd_end_ms != original.cd_end_ms) return false;
    }
    return true;
}
static_assert(exit_keys());

// finish_cast has already committed the temporary cooldown and cleared casting.
// The release record still identifies R, while a second press must not escape.
constexpr bool completed_exit() {
    Unit u{};
    constexpr auto r = std::uint8_t(Slot::R);
    u.cast = {.kind = OrderKind::Cast, .slot = r};
    u.saved_keys.back() = {.rank = 2, .cd_end_ms = 63'000, .mc = {}, .last_cast_ms = 3'000};
    u.ab[r] = {.rank = 2, .cd_end_ms = 75'000, .mc = {}, .last_cast_ms = 9'900};
    u.has_queued = true;
    u.queued = {.kind = CmdKind::Cast, .slot = r};
    possession::restore_keys(u);
    return !u.casting && !u.has_queued && u.cast.slot == r && u.ab[r].rank == 2 &&
           u.ab[r].cd_end_ms == 63'000 && u.ab[r].last_cast_ms == 3'000;
}
static_assert(completed_exit());

constexpr bool retained_keys() {
    for (int i = 0; i < kSkillSlots; ++i) {
        Unit u{};
        const bool retained = Slot(i) < Slot::Q || Slot(i) > Slot::R;
        u.casting = u.has_queued = true;
        u.cast = u.order = {.kind = OrderKind::Cast, .slot = std::uint8_t(i)};
        u.queued = {.kind = CmdKind::Cast, .slot = std::uint8_t(i)};
        u.charge_from_ms = 9'000;
        u.cast_end_ms = 11'000;
        possession::restore_keys(u);
        if (u.casting != retained || u.has_queued != retained || (u.order.kind == OrderKind::Cast) != retained ||
            u.charge_from_ms != (retained ? 9'000 : 0) || u.cast_end_ms != (retained ? 11'000 : 0)) return false;
    }
    Unit u{};
    u.has_queued = true;
    u.queued = {.kind = CmdKind::Move, .slot = 1};
    u.order = {.kind = OrderKind::Attack, .slot = 1};
    possession::restore_keys(u);
    return u.has_queued && u.order.kind == OrderKind::Attack;
}
static_assert(retained_keys());

static_assert([] {
    Unit caster{}, ally{};
    caster.id = 1;
    ally.id = 2;
    ally.kind = UnitKind::Champion;
    ally.x = 600 * kSub;
    if (!caster.can_attach_to(ally, 500) || caster.can_attach_to(caster, 500)) return false;
    ally.x += kSub;
    if (caster.can_attach_to(ally, 500)) return false;
    ally.x = 0;
    ally.attached_to = 3;
    if (caster.can_attach_to(ally, 500)) return false;
    ally.attached_to = 0;
    ally.alive = false;
    return !caster.can_attach_to(ally, 500);
}());

static_assert(Arsenal::paid_ranks(Slot::Q, 0) == 0);
static_assert(Arsenal::paid_ranks(Slot::W, 1) == 0);
static_assert(Arsenal::paid_ranks(Slot::Q, 6) == 5 && Arsenal::paid_ranks(Slot::Q, 7) == 6);
static_assert(Arsenal::paid_ranks(Slot::W, 6) == 5 && Arsenal::paid_ranks(Slot::W, 7) == 6);
static_assert(Arsenal::paid_ranks(Slot::E, 6) == 6 && Arsenal::paid_ranks(Slot::R, 3) == 3);

static_assert(offsetof(net::NetMe, first_path) == offsetof(net::NetMe, neutral) + 1);
static_assert(offsetof(net::NetMe, heal_amp) == offsetof(net::NetMe, first_path) + 1);
constexpr bool tie_feedback(bool melee_last) {
    DualPaths paths{};
    paths.gain(!melee_last, 50, 1'000);
    paths.gain(melee_last, 50, 2'000);
    net::NetMe me{};
    me.innate_kind = std::uint8_t(Innate::DualPath);
    net::set_innate_value(me.innate_value, paths.melee | (paths.ranged << 8));
    net::set_innate_value(me.innate_extra, 240);
    if (net::sole_ready_path(me)) return false;  // legacy server
    me.first_path = std::uint8_t(paths.first);
    if (net::sole_ready_path(me) != (melee_last ? 1 : 2)) return false;
    auto other = me;
    other.innate_kind = std::uint8_t(Innate::Arsenal);
    if (net::sole_ready_path(other)) return false;
    net::set_innate_value(me.innate_info, paths.first);
    if (net::sole_ready_path(me)) return false;
    net::set_innate_value(me.innate_info, 0);
    net::set_innate_value(me.innate_extra, 0);
    return !net::sole_ready_path(me);
}
static_assert(tie_feedback(true) && tie_feedback(false));
}  // namespace
