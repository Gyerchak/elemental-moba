#pragma once
#include "game/loadout/loadout.hpp"
#include "game/match/game_rules.hpp"
#include "game/match/pipeline.hpp"

namespace em {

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
