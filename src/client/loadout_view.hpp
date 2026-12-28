#pragma once
#include "game/loadout/loadout.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/pipeline.hpp"

namespace em {

// Only the active page changes when the host changes eras. The editor keeps
// the standard picks in the same draft and writes each era to its own slot.
inline void select_match_page(Loadout& draft, std::array<LeaguePage, 3>& pages, std::uint8_t era, Role role) {
    if (!era || era > pages.size()) {
        draft.league = {};
        return;
    }
    auto& page = pages[era - 1];
    if (page.era != era) page = rune_page::preset(era, role);
    draft.league = rune_page::canonical(page, era);
}

inline Loadout pick_for_server(const Loadout& draft) {
    if (!draft.league.era) return draft;
    Loadout active;
    active.league = draft.league;
    return active;
}

// A view of a saved or received loadout. Keep the saved page intact when a
// different version hides a slot, removes a definition or disallows its stat.
inline bool visible_bonus(const StatMod& mod) { return allowed_bonus(mod); }
inline bool visible_keystone(const KeystoneDef& key) { return allowed_keystone(key); }

inline Loadout visible_loadout(Loadout page, bool apply_parts = true) {
    if (!apply_parts) return allowed_loadout(page);
    page = match_loadout(page);
    return league_combat() ? page : allowed_loadout(page);
}

}  // namespace em
