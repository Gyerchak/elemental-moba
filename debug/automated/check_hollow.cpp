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
#include "game/versions.hpp"
#include "game/skills/summoners.hpp"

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
    assert(m[MK::CampRadius] == 320 && m[MK::CampRespawnMs] == 75'000 && m[MK::MinionFocus]);
    assert(m[MK::StartGold] == 850 && m[MK::StartLevel] == 1);
    assert(m[MK::CapMs] == 9'000 && m[MK::CapSealMs] == 90'000);
    assert(m[MK::CapDamageInterrupt] && m[MK::CapInterruptMs] == 2'000 && m[MK::CapNoStealth]);
    assert(m[MK::CapFixedRevert] && m[MK::CapRevertMs] == m[MK::CapMs]);
    assert(m[MK::CapBuffStats] == early);
    assert(world.mode_unit_gold(20) == (early ? 20 : 23) && !world.mode_unit_gold(0));
    assert(m[MK::CapBuffStyle] == (early ? 2 : 1));
    if (early) assert(m[MK::CapBuffGold] == 3 && m[MK::CapBuffDamagePct] == 10);
    else assert(m[MK::CapBuffSpeedPct] == 10 && m[MK::CapBuffHealPct] == 1);
    int altars = 0, wisps = 0;
    for (const auto& obj : world.modes.objs) {
        if (obj.kind == ModeObjKind::Altar) {
            ++altars;
            assert(obj.sealed_until == (early ? 180'000 : 150'000));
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

void check_relic() {
    // Restrict fury to one actual roster entry. Other Rage meters must stay unchanged.
    const auto rules = std::string("pad.wisp_energy 25\npad.wisp_fury 10\npad.wisp_fury_users ") + std::string(champions()[0].name) + "\n";
    set_server_rules(rules);
    World world(config("crescent_hollow", "hollow_altars", true));
    const auto first = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "First");
    const auto second = world.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "Second");
    world.mode_setup();
    const auto relic = std::ranges::find(world.modes.objs, ModeObjKind::Wisp, &ModeObj::kind);
    assert(relic != world.modes.objs.end() && relic->ready_at == 150'000);
    auto& pad = *world.find(relic->unit);
    auto& a = *world.find(first);
    auto& b = *world.find(second);
    const auto at = [&](std::int64_t ms) {
        world.now_ms = ms;
        a.st.expire(ms);
        b.st.expire(ms);
        world.step_pads();
    };
    for (auto* u : {&a, &b}) {
        u->stats = {};
        u->stats.health.base = u->res_max = 100'000;
        u->stats.resource = ResourceKind::Mana;
        u->hp = 10'000;
        u->res = 0;
        u->st.clear();
        u->x = relic->x * kSub;
        u->y = relic->y * kSub;
    }
    a.level = 1;
    b.level = 18;
    at(149'999);
    assert(!pad.alive && !relic->by && a.hp == 10'000 && !a.res && !b.res);
    at(150'000);
    assert(!pad.alive && relic->by == first && relic->ready_at == 240'000);
    assert(a.hp == 19'400 && a.res == 9'000 && b.hp == 10'000 && !b.res);
    assert(a.st.size() == 1 && a.st.has_from(StatusKind::Haste, pad.id, 20) && a.st.move_speed_pct() == 120);
    at(150'000);  // repeated processing must neither stack nor award the other contestant
    assert(a.hp == 19'400 && !b.res && a.st.size() == 1);
    at(152'500);
    assert(a.st.move_speed_pct() == 110);
    at(154'999);
    assert(a.st.move_speed_pct() == 101);
    at(155'000);
    assert(!a.st.has(StatusKind::Haste));

    a.x += 1'000 * kSub;
    at(239'999);
    assert(!pad.alive && !b.res);
    a.x = (relic->x + 1) * kSub;  // lower ID is farther from the pickup
    at(240'000);
    a.x += 1'000 * kSub;
    assert(relic->by == second && !pad.alive && b.hp == 41'500 && b.res == 32'800);
    b.st.remove(StatusKind::Haste);
    at(241'000);
    assert(!b.st.has(StatusKind::Haste));  // a dispelled speed bonus never reappears
    b.x = (relic->x + kPickupReach + 61) * kSub;
    at(330'000);
    assert(pad.alive && !relic->by);
    b.x -= kSub;  // exactly on the pickup boundary
    b.level = 25;  // custom level cap, restoration still stops scaling at 18
    b.stats.resource = ResourceKind::Energy;
    b.res = 0;
    at(330'400);
    assert(!pad.alive && relic->ready_at == 420'400 && b.hp == 73'000 && b.res == 2'500);
    b.stats.resource = ResourceKind::Rage;
    at(420'400);
    assert(relic->by == second && b.hp == b.stats.health.total() && b.res == 2'500);
    a.x = relic->x * kSub;
    b.x += 1'000 * kSub;
    a.stats.resource = ResourceKind::Rage;
    a.res = 0;
    at(510'400);
    assert(a.res == 1'000);
    a.res = a.res_max - 1;
    at(600'400);
    assert(a.res == a.res_max);

    // With a short respawn two fading bonuses from the same pad can coexist on different players.
    set_server_rules(rules + "pad.wisp_respawn_ms 1000\n");
    a.st.add(StatusKind::Haste, 694'900, 12, a.id);
    at(690'400);
    assert(a.st.has_from(StatusKind::Haste, a.id, 12) && a.st.has_from(StatusKind::Haste, pad.id, 20));
    a.x += 1'000 * kSub;
    b.x = relic->x * kSub;
    at(691'400);
    assert(relic->by == second);
    b.x += 1'000 * kSub;
    at(692'900);
    assert(a.st.has_from(StatusKind::Haste, pad.id, 10) && a.st.move_speed_pct() == 112);
    assert(b.st.has_from(StatusKind::Haste, pad.id, 14));
    at(695'400);
    assert(!a.st.has(StatusKind::Haste) && b.st.move_speed_pct() == 104);
    b.x = relic->x * kSub;
    at(695'500);
    assert(b.st.size() == 1 && b.st.move_speed_pct() == 120);
    at(696'500);
    assert(b.st.size() == 1 && b.st.move_speed_pct() == 120);  // refresh, not a second curve
    b.x += 1'000 * kSub;
    at(701'500);
    assert(!b.st.has(StatusKind::Haste));
    set_server_rules("");
}

void check_targeted_items() {
    set_server_rules("combat.profile league\nstats.system league\n");
    const std::string name = "Targeted item probe";
    const auto index = int(item_store().size());
    const auto field = [&](const char* key, const char* value) { assert(apply_item_line(name,key,value).empty()); };
    field("league_id","65000");
    field("active","Use");
    field("active_cd_ms","90000");
    field("use_enemy_range","550");
    field("use_magic","1");
    field("use_damage","100");
    field("use_ms","3000");
    field("use_slow","25");
    field("use_haste","25");
    assert(item_index(name)==index);
    {
        World world(config("crescent_hollow","hollow_altars",true));
        const auto a=world.add_champion(Team::FireNation,0,default_q(0),-1,-1,false,0,"Caster");
        const auto b=world.add_champion(Team::EarthNation,1,default_q(1),-1,-1,false,1,"Victim");
        const auto c=world.add_champion(Team::EarthNation,0,default_q(0),-1,-1,false,2,"Bystander");
        auto& user=*world.find(a);
        auto& foe=*world.find(b);
        auto& other=*world.find(c);
        world.now_ms=45'000;
        user.items[0]=std::int16_t(index);
        assert(world.item_range(user,0)==550);
        foe.stats.health={};
        foe.stats.health.base=foe.hp=200'000;
        foe.stats.defence={};
        foe.stats.elemental_defence={};
        foe.stats.elemental_defence.base=10'000;
        user.stats.magic_pen=user.stats.magic_pen_pct=0;
        const auto use=[&](auto id){world.use_item(user,0,user.ux(),user.uy(),id);};
        use(0);
        use(a);
        use(b); // a nearby cursor cannot bring a distant target into range
        assert(!user.item_cd_ms[0] && foe.hp==200'000);
        foe.y=other.y=user.y;
        foe.x=other.x=user.x+100*kSub;
        const auto other_hp=other.hp;
        world.step_vision();
        foe.vanish_until=world.now_ms+1;
        use(b);
        foe.vanish_until=0;
        foe.untargetable_until=world.now_ms+1;
        use(b);
        foe.untargetable_until=0;
        assert(!user.item_cd_ms[0] && foe.hp==200'000);
        use(b);
        assert(user.item_cd_ms[0]==world.now_ms+90'000 && foe.hp==195'000 && other.hp==other_hp);
        assert(user.st.has(StatusKind::Haste) && foe.st.has(StatusKind::Slow));
        use(b);
        assert(foe.hp==195'000);
        field("use_magic","0");
        field("use_drain_pct","10");
        user.hp=10'000;
        world.now_ms=user.item_cd_ms[0];
        use(b);
        assert(foe.hp==175'000 && user.hp==30'000 && other.hp==other_hp);
    }
    item_store().pop_back();
    ++item_revision;
    set_server_rules("");
}

void check_profile_modes() {
    // Switching games must only enable the preset's optional mechanics.
    set_server_rules("combat.profile league\nallow.league 1\n");
    {
        World w(config("crescent_hollow", "hollow_altars", true));
        assert(mode_on(MB::Capture) && mode_on(MB::Boss) && mode_on(MB::Pads));
        assert(!mode_on(MB::Star) && !mode_on(MB::Rounds) && !mode_on(MB::Score));
    }
    {
        World w(config("seal_ring", "dying_star", true));
        assert(mode_on(MB::Score) && mode_on(MB::Star) && !mode_on(MB::Rounds));
    }
    {
        World w(config("ember_pit", "ember_pit_8", true));
        assert(mode_on(MB::Rounds) && mode_on(MB::Augments) && !mode_on(MB::Star));
    }
    {
        World w(config("elemental_world", "", true));
        assert(!mode_on(MB::Star) && !mode_on(MB::Score) && !mode_on(MB::Ring));
    }
    set_server_rules("combat.profile league\nallow.star_well 0\nallow.round_phases 1\n");
    {
        World w(config("seal_ring", "dying_star", true));
        assert(!mode_on(MB::Star) && mode_on(MB::Rounds));
    }
    set_server_rules("");
}

void check_combat_profile() {
    set_server_rules("combat.profile league\nstats.system league\nallow.elemental_power 1\nallow.dota 1\n");
    {
        World world(config("crescent_hollow", "hollow_altars", true));
        assert(league_combat() && !sky_enabled());
        assert(!allows(StatKey::ElementalPower) && !allows(StatKey::ElementalHaste) && !allows(StatKey::Lethality));
        assert(allows(StatKey::AbilityPower) && allows(StatKey::Haste) && allows(StatKey::PhysicalLethality));
        assert(!allows(StatKey::Strength) && !allows(Mech::Talents) && !allows(Mech::Combos));
        assert(!match_key_visible("sky_events") && !match_key_visible("allow.resist_fire"));
        assert(combat_stat_name(StatKey::ElementalDefence, "unused") == "Magic resistance");
        const auto noon = map_sky(61 * 60 * 1000);
        assert(noon.is_day && !noon.planetary_alignment && !noon.full_moon && !noon.comet_landed);
        ItemDef foreign{.name="Foreign", .cost=100, .attack=1000};
        assert(!item_allowed(foreign));
        foreign.section=kItemSecLeague;
        assert(item_allowed(foreign));
        foreign.elemental_power=200;
        assert(!item_allowed(foreign));
        const auto a=world.add_champion(Team::FireNation,0,default_q(0),-1,-1,false,0,"Caster");
        const auto b=world.add_champion(Team::EarthNation,1,default_q(1),-1,-1,false,1,"Victim");
        auto& caster=*world.find(a);
        auto& target=*world.find(b);
        world.now_ms=45'000;
        target.stats.health.base=target.hp=100'000;
        target.stats.range=Range::Melee;
        target.stats.defence={};
        target.stats.defence.base=10'000;
        target.stats.elemental_defence={};
        target.stats.elemental_defence.base=30'000;
        target.stats.resist_fire=9000;
        target.st.add(StatusKind::Wet, world.now_ms+6000,0,target.id);
        caster.level=18;
        caster.stats.magic_pen=caster.stats.magic_pen_pct=0;
        world.deal_damage(&caster,target,100,SubElement::Physical,true,false);
        assert(target.hp==95'000);
        world.deal_damage(&caster,target,100,SubElement::Physical,false,false);
        assert(target.hp==92'500);
        const auto* ignite=data::summoner_row(std::uint8_t(Summoner::Ignite));
        assert(ignite && world.cast_summoner(caster,ignite->def,Slot::F,target.ux(),target.uy(),b));
        assert(target.st.has(StatusKind::Grievous) && !target.st.has(StatusKind::Burn));
        for (int i=0;i<5;++i) {
            world.now_ms+=1'000;
            world.tick_ignite(target);
            assert(target.ignite.left==4-i && target.taken.back().dtype==1);
        }
        assert(target.hp==51'500 && target.st.has(StatusKind::Wet));
    }
    set_server_rules("");
    assert(!league_combat());
}

void check_camp_mirror() {
    const auto original = custom_map_blobs();
    auto doc = doc_of(map_at(map_index("crescent_hollow")));
    doc.camps = {{176, 231}};
    doc.spots = {{{176, 231}, "Cairn Golem"}, {{173, 238}, "Cairn Shard"}, {{154, 216}, "Briar Pup", false}};
    doc.buff_camps = {{147, 215}};
    set_custom_maps({doc_to_blob(doc)});
    for (bool x_only : {false, true}) {
        set_server_rules(x_only ? "match.camp_mirror_x 1\n" : "");
        World world(config("crescent_hollow", "hollow_altars", true));
        const auto count = [&](std::string_view name, int x, int y) {
            return std::ranges::count_if(world.units, [&](const Unit& u) {
                return u.name == name && u.home_x / kSub / kCellUnits == x && u.home_y / kSub / kCellUnits == y;
            });
        };
        const auto pair = [&](std::string_view name, int x, int y) {
            assert(count(name, x, y) == 1);
            assert(count(name, 511 - x, x_only ? y : 511 - y) == 1);
            assert(!count(name, 511 - x, x_only ? 511 - y : y));
        };
        pair("Cairn Golem", 176, 231);
        pair("Cairn Shard", 173, 238);
        pair("Platypus Bear", 147, 215);
        assert(count("Briar Pup", 154, 216) == 1 && std::ranges::count(world.units, "Briar Pup", &Unit::name) == 1);
    }
    set_server_rules("");
    set_custom_maps(original);
}

// The last authored point can be outside acquisition range. Progress
// through the base still uses normal visibility and tier protection.
void check_end_of_lane(MinionType role) {
    for (const auto side : {Team::FireNation, Team::EarthNation}) {
        auto cfg = config("crescent_hollow", "hollow_altars", true);
        cfg.first_wave_ms = 0;
        World world(cfg);
        world.mode_setup();
        world.step_match();
        Unit *creep = nullptr, *core = nullptr;
        for (auto& u : world.units) {
            if (u.kind == UnitKind::Minion && u.team == side && u.mtype == role && !creep) {
                creep = &u;
            } else if (u.kind == UnitKind::Nexus && u.team != side) core = &u;
            else u.alive = false;
        }
        assert(creep && core && world.vulnerable(*core));
        const auto& route = lane_path(creep->lane);
        const auto start = side == Team::FireNation ? route.back() : route.front();
        creep->x = (start.first * kCellUnits + kCellUnits / 2) * kSub;
        creep->y = (start.second * kCellUnits + kCellUnits / 2) * kSub;
        creep->lane_wp = side == Team::FireNation ? int(route.size()) - 1 : 0;
        creep->order = {};
        creep->path.clear();
        creep->next_scan_ms = 0;
        const auto first_gap = world.edge_gap(*creep, *core);
        for (int i = 0; i < 10 * cfg.tick_hz && creep->order.target != core->id; ++i) {
            world.now_ms = 2'000 + i * 1'000 / cfg.tick_hz;
            ++world.tick;
            if (i % 8 == 0) world.step_vision();
            world.step_minion(*creep);
        }
        assert(creep->order.kind == OrderKind::Attack && creep->order.target == core->id);
        const auto final_gap = world.edge_gap(*creep, *core);
        if (first_gap > creep->attack_range) assert(final_gap < first_gap);
        else assert(final_gap <= first_gap && creep->windup_target == core->id);
    }
}

// A 550-range caster can hit the core from 902 units centre to centre,
// just beyond the 900-unit chase limit. A disabled or shorter scan still
// applies. A chase path should survive rescans only for the same target.
void check_base_targeting() {
    for (const int scan : {650, 500, 0}) {
        set_server_rules("hitbox.system league\nrule.nexus.guard 3\nrule.minion.acquire " + std::to_string(scan));
        auto cfg = config("crescent_hollow", scan == 500 ? "hollow_altars_2015" : "hollow_altars", true);
        cfg.first_wave_ms = 0;
        World world(cfg);
        world.mode_setup();
        world.step_match();
        Unit *creep = nullptr, *core = nullptr;
        for (auto& u : world.units) {
            if (!creep && u.kind == UnitKind::Minion && u.team == Team::FireNation && u.mtype == MinionType::Ranged) creep = &u;
            else if (u.team == Team::EarthNation && u.kind == UnitKind::Nexus) core = &u;
            else u.alive = false;
        }
        assert(creep && core && world.vulnerable(*core));
        const auto reach = world.reach_of(*creep) + world.reach_of(*core);
        assert(reach == 352 && creep->attack_range == 550);
        creep->lane_wp = int(lane_path(creep->lane).size());
        creep->y = core->y;
        const auto probe = [&](int gap) {
            creep->x = core->x - (reach + gap) * kSub;
            creep->next_scan_ms = 0;
            world.now_ms += 1'000;
            ++world.tick;
            assert(world.edge_gap(*creep, *core) == gap);
            world.step_minion(*creep);
        };
        if (!scan) {
            probe(100);
            assert(!creep->order.target);
            continue;
        }
        const auto limit = std::min(scan, creep->attack_range);
        probe(limit + 1);
        assert(!creep->order.target);
        probe(limit);
        assert(creep->order.target == core->id && creep->windup_target == core->id);
        // A rescan during windup must keep the same target's path.
        const auto strike = creep->windup_end_ms;
        creep->path = {{10, 10}, {11, 10}};
        creep->path_i = 1;
        creep->slot_ms = world.now_ms + 400;
        creep->next_scan_ms = ++world.now_ms;
        ++world.tick;
        world.step_minion(*creep);
        assert(creep->order.target == core->id && creep->windup_end_ms == strike);
        assert(creep->path.size() == 2 && creep->path_i == 1 && creep->slot_ms > world.now_ms);
        // All inhibitors return between scans. The core is immediately
        // protected and its cached path must not steer the next lane step.
        for (auto& u : world.units)
            if (u.team == core->team && u.kind == UnitKind::Inhibitor) u.alive = true;
        assert(!world.vulnerable(*core));
        ++world.now_ms;
        ++world.tick;
        assert(world.now_ms < creep->next_scan_ms);
        world.step_minion(*creep);
        assert(!creep->order.target && !creep->windup_end_ms);
        assert(creep->path.empty() && !creep->path_i && !creep->slot_ms);
    }
    set_server_rules("");
}

// A lane creep pressed into a one-cell ledge. The first proposed
// detour ends on open ground but its initial steps intersect the corner.
void check_corner_exit() {
    World w(config("crescent_hollow", "hollow_altars", true));
    constexpr int x = 245, y = 247;
    for (int j = -8; j <= 8; ++j)
        for (int i = -8; i <= 8; ++i) {
            Cell c;
            if (i <= -2 || (i == -1 && j == 0)) {
                c.set_walk(Walk::Blocked);
                c.set_wall(Wall::Stone);
                c.set_elevation(2);
            }
            w.grid.at(x + i, y + j) = c;
        }
    Unit creep;
    creep.kind = UnitKind::Minion;
    creep.mtype = MinionType::Ranged;
    creep.team = Team::EarthNation;
    creep.body = &kMinionBody;
    creep.stats.move_speed.base = 32'500;
    creep.stats.turn_rate.base = 600;
    creep.x = (x * kCellUnits + 27) * kSub + 212;
    creep.y = (y * kCellUnits + 29) * kSub + 187;
    creep.stuck_ms = 1'600;
    creep.slide_side = -1;
    w.apply_hitbox_system(creep);
    const auto start_x = creep.ux(), start_y = creep.uy();
    w.tick = 256;
    w.now_ms = 2'000;
    assert(w.move_reach(creep) == 36 && !w.body_violations(creep, creep.x, creep.y));
    for (int i = 0; i < 32; ++i) {
        ++w.tick;
        w.now_ms = std::int64_t(w.tick) * 1'000 / w.cfg.tick_hz;
        assert(w.sidestep(creep, (x - 80) * kCellUnits * kSub, (y - 46) * kCellUnits * kSub));
        assert(!w.body_violations(creep, creep.x, creep.y));
    }
    assert(dist2(start_x, start_y, creep.ux(), creep.uy()) > 32 * 32);
}

void check_individual_focus() {
    World world(config("crescent_hollow", "six_winds_hollow", true));
    assert(!mode_rules()[MK::MinionFocus] && !mode_rules()[MK::CampRadius] && !mode_rules()[MK::CampRespawnMs]);
    assert(world.camp_groups.empty());
    const auto first = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "First");
    const auto second = world.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "Second");
    world.now_ms = 65'000;
    world.step_match();
    Unit& m = *boss(world, "Wandering Spirit");
    for (auto id : {first, second}) {
        world.deal_damage(world.find(id), m, 10, SubElement::Physical, true, true);
        assert(m.aggro == id);
    }
}

void check_camps() {
    World world(config("crescent_hollow", "hollow_altars", true));
    const auto first = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "First");
    const auto second = world.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "Second");
    world.now_ms = 65'000;
    world.step_match();
    const auto& groups = world.camp_groups;
    assert(std::ranges::count_if(groups, [](const auto& g) { return g.members.size() == 3; }) == 6);
    const auto ids = std::ranges::find_if(groups, [](const auto& g) { return g.members.size() == 3; })->members;
    Unit& a = *world.find(first);
    Unit& b = *world.find(second);
    Unit& center = *world.find(ids[0]);
    a.y = b.y = center.home_y;
    a.x = center.home_x + 250 * kSub;
    b.x = center.home_x + 120 * kSub;
    const auto hit = [&](Unit& player, int i) {
        world.deal_damage(&player, *world.find(ids[std::size_t(i)]), 10, SubElement::Physical, true, true);
    };
    const auto focus = [&](auto target) {
        for (const auto& u : world.units)
            if (u.kind == UnitKind::Monster) assert(u.aggro == (u.camp_group == center.camp_group ? target : 0));
    };
    hit(a, 2);
    focus(first);
    hit(b, 0);
    hit(b, 1);
    focus(first);
    for (auto id : ids) {
        Unit& m = *world.find(id);
        world.step_monster(m);
        assert(m.order.kind == OrderKind::Attack && m.order.target == first);
    }
    a.untargetable_until = world.now_ms + 1'000;
    world.step_monster(center);
    focus(second);
    b.x = center.home_x + 1'200 * kSub;
    world.step_monster(center);
    focus(second);
    world.now_ms += 2'501;
    center.x = center.home_x + 300 * kSub;
    const auto hp = center.hp;
    world.step_monster(center);
    focus(0u);
    assert(center.returning_home && center.hp > hp);
    hit(a, 1);
    focus(0u);
    for (auto id : ids) {
        Unit& m = *world.find(id);
        m.x = m.home_x;
        m.y = m.home_y;
        world.step_monster(m);
        assert(!m.returning_home);
    }
    hit(a, 0);
    focus(first);
    for (auto id : ids) {
        world.now_ms += 1'000;
        world.on_kill(&a, *world.find(id));
        if (id != ids.back()) {
            assert(!world.find(id)->respawn_ms);
            assert(world.respawn_at(*world.find(id)) == -1);  // no phantom one-second countdown
        }
    }
    for (auto id : ids) assert(world.find(id)->respawn_ms == world.now_ms + 75'000);
    world.now_ms += 74'999;
    world.step_match();
    for (auto id : ids) assert(!world.find(id)->alive);
    ++world.now_ms;
    world.step_match();
    for (auto id : ids) assert(world.find(id)->alive && !world.find(id)->aggro);
}

void check_minion_focus() {
    World world(config("crescent_hollow", "hollow_altars_2015", true));
    const auto home = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "Ally");
    const auto first = world.add_champion(Team::EarthNation, 1, 0, -1, -1, false, 1, "First");
    const auto second = world.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 2, "Second");
    world.now_ms = 70'000;
    world.spawn_wave();
    auto lane = [&](Team team) -> Unit& {
        return *std::ranges::find_if(world.units, [&](const Unit& u) { return u.team == team && u.kind == UnitKind::Minion && !u.still; });
    };
    Unit& guard = lane(Team::FireNation);
    Unit& rival = lane(Team::EarthNation);
    Unit& ally = *world.find(home);
    Unit& a = *world.find(first);
    Unit& b = *world.find(second);
    const auto tower = std::ranges::find_if(world.units, [&](const Unit& u) { return u.team == guard.team && u.kind == UnitKind::Turret; });
    assert(tower != world.units.end());
    guard.x = tower->x;
    guard.y = tower->y;
    rival.last_victim_ms = a.last_victim_ms = world.now_ms;
    rival.last_victim = a.last_victim = tower->id;
    using Priority = rules::MinionPriority;
    assert(world.minion_priority(guard, rival) == Priority::ClosestMinion);
    assert(world.minion_priority(guard, a) == Priority::ClosestChampion);
    rival.last_victim = a.last_victim = guard.id;
    assert(world.minion_priority(guard, rival) == Priority::MinionHittingAllyMinion);
    assert(world.minion_priority(guard, a) == Priority::ChampionHittingAllyMinion);
    rival.last_victim = a.last_victim = 0;
    guard.x = ally.x;
    guard.y = rival.y = a.y = b.y = ally.y;
    rival.x = a.x = b.x = ally.x + 100 * kSub;
    world.step_vision();
    assert(world.visible_to(guard.team, a) && world.visible_to(guard.team, b));
    world.deal_damage(&a, ally, 10, SubElement::Physical, true, false);
    world.step_minion(guard);
    assert(!guard.aggro && guard.order.target == rival.id);
    world.deal_damage(&a, ally, 10, SubElement::Physical, true, true);
    world.deal_damage(&b, ally, 10, SubElement::Physical, true, true);
    world.step_minion(guard);
    assert(guard.aggro == first && guard.order.target == first);
    world.now_ms = guard.aggro_until;
    world.step_minion(guard);
    assert(!guard.aggro && guard.order.target == rival.id);
    SkillDef spell;
    spell.targeted = true;
    b.skill[1] = &spell;
    world.dmg_tag_ = {DmgFrom::Skill, 1};
    world.deal_damage(&b, ally, 10, SubElement::Physical, true, false);
    world.step_minion(guard);
    assert(guard.order.target == second);
    b.vanish_until = world.now_ms + 1'000;
    world.step_minion(guard);
    assert(!guard.aggro && guard.order.target == rival.id);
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
    assert(altar->toward == Team::Neutral && !altar->progress && !altar->fraction);
    assert(!world.find(altar->unit)->res && !world.find(altar->unit)->level);
    ally.x += 1'000 * kSub;
    foe.x = altar->x * kSub;
    world.now_ms = altar->sealed_until - 1;
    world.step_capture();
    assert(!altar->progress);
    ++world.now_ms;
    world.step_capture();
    assert(altar->progress == initial && altar->toward == foe.team);
    const auto seal = altar->sealed_until;
    foe.x += 1'000 * kSub;
    ally.x = altar->x * kSub;
    world.step_capture();
    assert(!altar->progress && altar->sealed_until == seal && ally.gold == 930);
    foe.x = ally.x;
    world.step_capture();
    assert(!altar->progress);  // the existing owner contests from the first tick
    ally.x += 1'000 * kSub;
    foe.st.add(StatusKind::Invisible, world.now_ms + 1'000, 0, foe.id);
    world.step_vision();
    assert(world.visible_to(ally.team, foe));
    world.step_capture();
    assert(!altar->progress);
    foe.st.remove(StatusKind::Invisible);
    for (std::uint32_t i = 0; i <= 9 * world.cfg.tick_hz; ++i) world.step_capture();
    assert(world.find(altar->unit)->team == foe.team && foe.gold == 930 && ally.gold == 930);
}

void check_capture_interruptions() {
    ModeRules custom, restored;
    assert(!custom[MK::CapDamageInterrupt] && !custom[MK::CapNoStealth] && !custom[MK::CapFixedRevert]);
    assert(set_mode_rule(custom, "capture.damage_interrupt", "1") && set_mode_rule(custom, "capture.interrupt_ms", "750"));
    assert(set_mode_rule(custom, "capture.vision_radius", "640") && set_mode_rule(custom, "capture.true_sight", "150"));
    for (const auto& [key, value] : mode_rule_lines(custom)) assert(set_mode_rule(restored, key, value));
    assert(custom == restored && restored[MK::CapInterruptMs] == 750 && restored[MK::CapVisionRadius] == 640);

    World world(config("crescent_hollow", "hollow_altars", true));
    const auto home = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "Home");
    const auto help = world.add_champion(Team::FireNation, 1, 0, -1, -1, false, 1, "Help");
    const auto away = world.add_champion(Team::EarthNation, 0, 0, -1, -1, false, 2, "Away");
    world.mode_setup();
    const auto altar = std::ranges::find(world.modes.objs, ModeObjKind::Altar, &ModeObj::kind);
    assert(altar != world.modes.objs.end() && !world.find(altar->unit)->sight);
    Unit& a = *world.find(home);
    Unit& b = *world.find(help);
    Unit& enemy = *world.find(away);
    world.now_ms = altar->sealed_until;
    auto place = [&](Unit& u, bool inside) {
        u.x = (altar->x + (inside ? 0 : 800)) * kSub;
        u.y = altar->y * kSub;
    };
    auto step = [&] {
        const auto before = altar->progress;
        world.step_capture();
        return altar->progress - before;
    };
    place(a, false);
    place(b, false);
    place(enemy, false);
    world.mode_damage_dealt(&enemy, a, 100);
    assert(!a.cap_block_until);
    place(a, true);
    a.channel_end_ms = world.now_ms + 5'000;
    const auto solo = step();
    assert(solo > 0);
    a.channel_end_ms = 0;
    place(b, true);
    const auto pair = step();
    assert(pair > solo);
    world.deal_damage(&enemy, a, 10, SubElement::Physical, true, true);
    assert(a.cap_block_until == world.now_ms + 2'000 && !b.cap_block_until);
    assert(step() == solo);
    place(b, false);
    world.now_ms += 1'999;
    assert(step() == -solo);
    ++world.now_ms;
    assert(step() == solo);
    place(a, false);
    assert(step() == -solo);
    while (altar->progress) assert(step() < 0);
    place(enemy, true);
    assert(step() == solo && step() == solo);
    place(a, true);
    place(b, true);
    assert(step() == 0);  // two against one still pauses
    place(enemy, false);
    assert(step() == -solo && step() == -solo && !altar->progress);
    assert(step() == pair && altar->toward == a.team);
}

void check_capture_buffs(bool classic) {
    World world(config("crescent_hollow", classic ? "hollow_altars_2015" : "hollow_altars", true));
    const auto hero = world.add_champion(Team::FireNation, 0, 0, -1, -1, false, 0, "Hero");
    const auto other = world.add_champion(Team::FireNation, 1, 0, -1, -1, false, 1, "Other");
    world.mode_setup();
    Unit& ally = *world.find(hero);
    Unit& remote = *world.find(other);
    const auto original = remote.gold;
    int held = 0;
    for (const ModeObj& obj : world.modes.objs) {
        if (obj.kind != ModeObjKind::Altar) continue;
        ++held;
        ally.x = obj.x * kSub;
        ally.y = obj.y * kSub;
        world.now_ms = obj.sealed_until;
        for (std::uint32_t i = 0; i <= 9 * world.cfg.tick_hz; ++i) world.step_capture();
        assert(world.find(obj.unit)->team == ally.team && remote.gold == original + 80 * held);
        Stats stats{};
        StatPcts pcts{};
        world.mode_stats(remote, stats, pcts);
        assert(pcts[std::size_t(StatKey::MoveSpeed)] == (classic ? 0 : 1'000));
        for (auto k : {StatKey::Attack, StatKey::ElementalPower})
            assert(pcts[std::size_t(k)] == (classic && held == 2 ? 1'000 : 0));
        Unit dead;
        dead.team = Team::EarthNation;
        dead.kind = UnitKind::Minion;
        assert(world.mode_damage(&remote, dead, 100) == 100);
        const auto gold = ally.gold;
        const auto hp = ally.hp = ally.stats.health.total() / 2;
        world.mode_on_kill(&ally, dead, ally.team);
        assert(ally.gold == gold + (classic ? 3 : 0));
        assert(ally.hp == hp + (!classic && held == 2 ? ally.stats.health.total() / 100 : 0));
        dead.kind = UnitKind::Turret;
        const auto after = ally.hp;
        world.mode_on_kill(&ally, dead, ally.team);
        assert(ally.hp == after && ally.gold == gold + (classic ? 3 : 0));
    }
    assert(held == 2);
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
    Unit& bearer = *world.find(id);
    bearer.ghost_until = world.now_ms;  // a shorter dash has finished
    assert(bearer.crest_ghost_until == world.now_ms + 180'000 && !(world.collide_mask(bearer) & kCollUnit));
    world.step_crest();
    assert(world.find(siege)->attack_range == 1200);
    world.find(id)->alive = false;
    world.step_crest();
    assert(world.find(siege)->attack_range == 450);
    world.find(id)->alive = true;
    world.step_crest();
    assert(world.find(siege)->attack_range == 1200);
    world.now_ms += 180'000;
    assert(world.collide_mask(bearer) & kCollUnit);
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
    check_relic();
    check_profile_modes();
    check_combat_profile();
    check_targeted_items();
    check_camp_mirror();
    check_corner_exit();
    check_end_of_lane(MinionType::Melee);
    check_end_of_lane(MinionType::Ranged);
    check_base_targeting();
    check_individual_focus();
    check_camps();
    check_minion_focus();
    check_capture();
    check_capture_interruptions();
    check_capture_buffs(false);
    check_capture_buffs(true);
    check_hollow();
    std::puts("PASS Hollow Altars loadouts, summoners, shop, relics, camp mirroring, minion corner exit, objectives and Swamp variants");
}
