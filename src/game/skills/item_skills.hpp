#pragma once
// [U-657] Item skills: what an item's active casts (ItemDef skill = a name here, ItemActive::Skill; mechanics/dota.cpp casts it on a
// borrowed key with rank 1). Mostly the Dota-like items' actives, our own versions (Claude idea numbers). Field order: common.hpp.
#include "game/champions/common.hpp"

namespace em::data {

using SC = SkillDef::StatChange;
inline constexpr SkillDef kItemSkills[] = {
    // [U-754] One row per file. Keep the existing order when adding skills.
    // clang-format off
    // ---- moving
#include "item_skills/blink_step.inc"
#include "item_skills/crushing_step.inc"
#include "item_skills/swift_step.inc"
#include "item_skills/arcane_step.inc"
#include "item_skills/push_staff.inc"
#include "item_skills/grappling_spear.inc"
#include "item_skills/phase_rush.inc"
#include "item_skills/gale_shelter.inc"
    // ---- on an enemy
#include "item_skills/tempest_lift.inc"
#include "item_skills/gale_pike.inc"
#include "item_skills/hexing_bolt.inc"
#include "item_skills/binding_gaze.inc"
#include "item_skills/silent_thorn.inc"
#include "item_skills/blood_thorn.inc"
#include "item_skills/abyss_strike.inc"
#include "item_skills/chain_root.inc"
#include "item_skills/gleaming_net.inc"
#include "item_skills/disarming_halberd.inc"
#include "item_skills/null_seal.inc"
#include "item_skills/ether_blast.inc"
#include "item_skills/searing_beam_i.inc"
#include "item_skills/searing_beam_ii.inc"
#include "item_skills/searing_beam_iii.inc"
#include "item_skills/searing_beam_iv.inc"
#include "item_skills/searing_beam_v.inc"
#include "item_skills/inhibit_bolt.inc"
#include "item_skills/valour_sign.inc"
#include "item_skills/discord_veil.inc"
#include "item_skills/urn_gaze.inc"
#include "item_skills/vessel_gaze.inc"
#include "item_skills/essence_mist.inc"
    // ---- around me / at a point
#include "item_skills/frost_nova_ring.inc"
#include "item_skills/meteor_fall.inc"
#include "item_skills/blood_bomb.inc"
#include "item_skills/pact_totem.inc"
#include "item_skills/crozier_veil.inc"
    // ---- on me / allies
#include "item_skills/ghost_form.inc"
#include "item_skills/blood_feast.inc"
#include "item_skills/madness.inc"
#include "item_skills/blood_pact.inc"
#include "item_skills/revenant_touch.inc"
#include "item_skills/disperse.inc"
#include "item_skills/mirror_images.inc"
#include "item_skills/mirror_rune.inc"
#include "item_skills/dominate.inc"
#include "item_skills/dominate_ii.inc"
#include "item_skills/static_shell.inc"
#include "item_skills/lotus_reflection.inc"
#include "item_skills/glimmer_veil.inc"
#include "item_skills/bulwark_shell.inc"
#include "item_skills/insight_barrier.inc"
#include "item_skills/crimson_ward.inc"
#include "item_skills/war_drums.inc"
#include "item_skills/mending_wave.inc"
#include "item_skills/wardens_mend.inc"
    // clang-format on
};

}  // namespace em::data
