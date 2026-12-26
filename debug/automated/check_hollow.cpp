// [U-784] Headless checks of the actual presets. Keep the checks in release builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include "game/match/map_file.hpp"
#include "game/match/maps.hpp"
#include "game/match/pipeline.hpp"
#include "game/packs.hpp"
#include "game/world.hpp"

using namespace em;

namespace {
// [U-785] Use the shipped document for the gameplay checks below. Exercise
// maker edits and the server's map transfer in memory, leaving local files alone.
void check_custom_hollow() {
    constexpr int slot = 5;
    constexpr auto id = "crescent_hollow";
    assert(map_index(id) == slot && !is_builtin_map_id(id));
    const auto count = maps().size();
    const auto original = doc_of(map_at(slot));
    std::ifstream file("custom_maps/crescent_hollow.emap", std::ios::binary);
    assert(file);
    const std::string blob(std::istreambuf_iterator<char>{file}, {});
    set_custom_maps({blob});
    assert(map_at(slot).cells && !map_at(slot).make && map_at(slot).pack == "map_crescent_hollow");
    auto edit = doc_of(map_at(slot));
    assert(edit.cells == original.cells && edit.lanes == original.lanes);
    assert(edit.spots.size() == 6 && edit.camps == original.camps && edit.exact_terrain == original.exact_terrain);
    edit.name = "Edited Hollow";
    edit.cells.front() ^= 1u;
    const auto changed = doc_to_blob(edit);
    set_custom_maps({changed});
    assert(custom_map_blobs().size() == 1 && custom_map_blobs().front() == changed);
    assert(map_index(id) == slot && maps().size() == count && map_at(slot).name == edit.name);
    assert(map_grid(map_at(slot)).at(0, 0).raw() == edit.cells.front());
    set_custom_maps({});
    assert(map_index(id) == slot && map_at(slot).make && !map_at(slot).cells);
    load_custom_maps();
    assert(map_index(id) == slot && map_index("foggy_swamp") == 1);
    assert(map_at(slot).cells && *map_at(slot).cells == original.cells);
}

MatchConfig config(std::string_view map, std::string_view preset, bool league) {
    assert(map_index(map) >= 0);
    assert(preset.empty() || mode_preset_index(preset) > 0);
    MatchConfig cfg;
    cfg.map = std::uint8_t(map_index(map));
    cfg.preset = preset.empty() ? 0 : std::uint8_t(mode_preset_index(preset));
    cfg.ruleset = league;
    return cfg;
}

Unit* boss(World& world, std::string_view name) {
    const auto it = std::ranges::find(world.units, name, &Unit::name);
    return it == world.units.end() ? nullptr : &*it;
}

void check_swamp(std::string_view preset) {
    World world(config("foggy_swamp", preset, !preset.empty()));
    world.mode_setup();
    Unit* swamp = boss(world, "Swamp Monster");
    assert(swamp && !swamp->alive && swamp->respawn_ms == (preset.empty() ? 360'000 : 600'000));
    assert(!boss(world, "Web Mother"));
    if (preset.empty()) return;

    Unit wave;
    wave.kind = UnitKind::Minion;
    wave.team = Team::FireNation;
    wave.attack_range = 40;
    const auto wave_id = world.spawn_unit(wave).id;
    world.modes.crest_until[std::size_t(Team::FireNation)] = 180'000;
    world.step_crest();
    assert(world.find(wave_id)->attack_range == 115);
    world.now_ms = 180'000;
    world.step_crest();
    assert(world.find(wave_id)->attack_range == 40);
}

void check_preset(std::string_view id, bool early, bool old_spells) {
    World world(config("crescent_hollow", id, true));
    world.mode_setup();
    assert(cur_map().team_size == 3 && classic_loadout_only());
    assert(world.positions_on() && !world.trials_on());
    assert(!allows(Mech::ObjectiveScore) && !allows(Mech::ModeQuests) && !allows(Mech::Snowball));
    assert(mode_summoners_only());
    for (int i = 0; i < int(specials().size()); ++i)
        if (!is_summoner_special(i)) assert(!special_allowed(i, Element::Fire));
    for (std::uint8_t s = 1; s <= 12; ++s) {
        const int i = summoner_special(s);
        assert(i >= 0 && special_allowed(i, Element::Fire) == (s <= 9 || (old_spells && (s == 10 || s == 12))));
    }

    const auto& m = mode_rules();
    assert(m[MK::StartGold] == 850 && m[MK::StartLevel] == 1);
    assert(m[MK::CapMs] == 9'000 && m[MK::CapSealMs] == 90'000);
    assert(m[MK::CapBuffStyle] == (early ? 2 : 1));
    if (early) assert(m[MK::CapBuffGold] == 3 && m[MK::CapBuffDamagePct] == 10);
    else assert(m[MK::CapBuffSpeedPct] == 10 && m[MK::CapBuffHealPct] == 1);
    int altars = 0, wisps = 0;
    for (const auto& obj : world.modes.objs) {
        if (obj.kind == ModeObjKind::Altar) {
            ++altars;
            assert(obj.sealed_until == 150'000);
        }
        if (obj.kind == ModeObjKind::Wisp) {
            ++wisps;
            assert(obj.ready_at == 150'000);
        }
    }
    assert(altars == 2 && wisps == 1);
    assert(m.shop_start == "Crescent Lamp");
    for (auto item : {"Wisp-Witch Hood", "Moonpetal Spellblade", "Hollow Reaver", "Crescent Lamp"}) {
        const int i = item_index(item);
        assert(i >= 0 && mode_item_allowed(kItems[std::size_t(i)]) == (m.shop_start != item));
    }
    ItemDef ward{};
    ward.ward = true;
    assert(!mode_item_allowed(ward));
}

void check_capture() {
    World world(config("crescent_hollow", "hollow_altars", true));
    const auto home = world.add_champion(Team::FireNation, 0, 0, 0, 1, false, 0, "Home");
    const auto away = world.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "Away");
    world.step();  // place the objectives and grant each player's starting trinket
    const auto altar = std::ranges::find(world.modes.objs, ModeObjKind::Altar, &ModeObj::kind);
    assert(altar != world.modes.objs.end());
    Unit& ally = *world.find(home);
    Unit& foe = *world.find(away);
    for (const auto* c : {&ally, &foe}) {
        assert(c->gold == 850 && c->level == 1 && c->f_pick != c->g_pick);
        assert(is_summoner_special(c->f_pick) && is_summoner_special(c->g_pick));
    }
    const int lamp = item_index("Crescent Lamp");
    const auto slot = std::ranges::find(ally.items, lamp);
    assert(slot != ally.items.end());
    world.sell(ally, int(slot - ally.items.begin()));
    assert(*slot == lamp);

    ally.x = altar->x * kSub;
    ally.y = altar->y * kSub;
    world.now_ms = 149'999;
    world.step_capture();
    assert(!altar->progress);
    world.now_ms = 150'000;
    world.step_capture();
    const auto initial = altar->progress;
    assert(initial > 0);
    foe.x = ally.x;
    foe.y = ally.y;
    world.step_capture();
    assert(altar->progress == initial);
    foe.x += 1'000 * kSub;
    for (std::uint32_t i = 1; i < 10 * world.cfg.tick_hz && world.find(altar->unit)->team == Team::Neutral; ++i) {
        world.now_ms = 150'000 + i * 1'000 / world.cfg.tick_hz;
        world.step_capture();
    }
    assert(world.find(altar->unit)->team == ally.team && world.find(altar->unit)->sight > 0);
    assert(world.now_ms >= 158'990 && world.now_ms < 159'020 && altar->sealed_until == world.now_ms + 90'000);
    assert(ally.gold == 930 && foe.gold == 850);
    ally.x += 1'000 * kSub;
    foe.x = altar->x * kSub;
    world.now_ms = altar->sealed_until - 1;
    world.step_capture();
    assert(!altar->progress);
    ++world.now_ms;
    world.step_capture();
    assert(altar->progress == initial && altar->toward == foe.team);
}

void check_hollow() {
    set_version_epic({{"epic.vilemaw.aura", "1"}});
    World world(config("crescent_hollow", "hollow_altars", true));
    assert(world.epic()[EpicKey::VilemawAura] == 0);
    set_server_rules("epic.vilemaw.aura 1");
    assert(world.epic()[EpicKey::VilemawAura] == 1);
    set_server_rules("");
    set_version_epic({});

    Unit* web = boss(world, "Web Mother");
    assert(web && web->obj && !web->alive && web->respawn_ms == 600'000);
    world.now_ms = 600'000;
    world.obj_step();
    assert(web->alive);
    const auto web_id = web->id;

    Unit last_hit;
    last_hit.kind = UnitKind::Minion;
    last_hit.team = Team::FireNation;
    last_hit.x = web->x;
    last_hit.y = web->y;
    Unit& attacker = world.spawn_unit(last_hit);
    world.on_kill(&attacker, *world.find(web_id));
    assert(!world.find(web_id)->alive && world.find(web_id)->respawn_ms == 960'000);
    assert(world.modes.crest_until[std::size_t(Team::FireNation)] == 0);
    world.now_ms = 959'999;
    world.obj_step();
    assert(!world.find(web_id)->alive);
    world.now_ms = 960'000;
    world.obj_step();
    assert(world.find(web_id)->alive);

    const auto id = world.add_champion(Team::FireNation, 0, 0, -1, -1, true, -1, "Hunter");
    Unit wave;
    wave.kind = UnitKind::Minion;
    wave.mtype = MinionType::Siege;
    wave.team = Team::FireNation;
    wave.x = world.find(id)->x;
    wave.y = world.find(id)->y;
    wave.attack_range = 450;
    const auto siege = world.spawn_unit(wave).id;
    world.on_kill(world.find(id), *world.find(web_id));
    world.step_crest();
    assert(world.find(siege)->attack_range == 1200);
    world.find(id)->alive = false;
    world.step_crest();
    assert(world.find(siege)->attack_range == 450);
    world.find(id)->alive = true;
    world.step_crest();
    assert(world.find(siege)->attack_range == 1200);
    world.now_ms += 180'000;
    world.step_crest();
    assert(world.find(siege)->attack_range == 450);
}
}  // namespace

int main() {
    check_custom_hollow();
    const auto packs = split_pack_list(default_lobby_packs());
    set_pack_data(pack_data_text(packs));
    int refused = 0;
    assert(join_pack_champions(packs, &refused) && !refused && champions().size() >= 2);
    const auto list = builtin_game_loadouts();
    assert(list.size() >= 3 && list[0].mode == "normal");
    assert(first_existing(list[1].mode, false) == "hollow_altars" && list[1].systems == 1);
    assert(list[2].mode == "hollow_altars_2015" && list[2].systems == 1);
    check_preset("hollow_altars", false, false);
    check_preset("hollow_altars_2015", true, true);
    check_preset("hollow_altars_classic", true, false);
    check_swamp("");
    check_swamp("twin_altars");
    check_swamp("old_altars");
    check_capture();
    check_hollow();
    std::puts("PASS Hollow Altars loadouts, summoners, shop, objectives and Swamp variants");
}
