// Use a new, empty test folder for the synthetic library. Real games are read only in --installed mode.
#include "game/own_games.hpp"
#include "game/creator_sets.hpp"
#include "game/match/maps.hpp"
#include "game/match/map_file.hpp"
#include "game/match/modes.hpp"
#include "game/match/pipeline.hpp"
#include "game/packs.hpp"
#include "game/versions.hpp"
#include "game/world.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/match/setup_parts.hpp"
#include "net/server.hpp"
#include "client/loadout_view.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace em;
constexpr bool check_stack_rules() {
    const CastStackRule rule{.window_ms = 15000, .damage = 35, .damage_rank = 10, .limit = 4,
                             .double_cost = 1, .ap_pct = 7, .mana_pct = 2, .mana_per_stack_pct = 1};
    const CastStackRule different = rule;
    Stats stats{};
    stats.ability_power = 10000;
    for (unsigned rank = 1; rank <= 3; ++rank) {
        CastStacks stacks{};
        for (int cast = 0; cast < 7; ++cast) {
            const int n = std::min(cast, 4);
            const int now = cast * 5000;
            AbilityDef a{.slot = Slot::R, .damage = {.base=80, .per_rank=15, .ap_pct=50}, .cost = {.base=40}};
            stacks.apply(a, rule, now, rank, 100000);
            auto result = resolve(a, {.stats=stats, .rank=rank});
            if (result.cost != (40 << n) || result.damage != 150 + 15 * (rank-1) + n * (52 + 10 * (rank-1))) return false;
            if (stacks.active(rule, now) != n || stacks.active(different, now)) return false;
            stacks.released(rule, now);
            if (stacks.active(rule, now+14999) != std::min(n+1, 4) || stacks.active(rule, now+15000)) return false;
        }
        stacks.released(rule, 45000);
        if (stacks.active(rule, 45000) != 1) return false;
        stacks = {};
        if (stacks.active(rule, 45001)) return false;
    }
    const CastStackRule off{};
    CastStacks control{};
    control.released(off, 0);
    AbilityDef original{.cost = {.base=25, .per_rank=10}};
    control.apply(original, off, 1, 3, 100000);
    return !control.count && resolve(original, {.stats=stats, .rank=3}).cost == 45;
}
static_assert(check_stack_rules());

constexpr bool check_hit_stacks() {
    const CastStackRule rule{.window_ms = 8000, .limit = 3, .cooldown_reduction_ms = 750, .on_damage = 1,
                             .power_pct = 3, .power_pct_per_100_bonus_ad = 3, .minion_pct = 60};
    CastStacks stacks{};
    for (int cast = 0; cast < 5; ++cast) {
        const int n = std::min(cast, 3);
        const int now = cast * 4000;
        AbilityDef a{.slot = Slot::Q, .cooldown_ms = {.base=4000}};
        stacks.apply(a, rule, now, 5, 0);
        if (a.cooldown_ms.base != 4000 - n * 750) return false;
        Stats stats{};
        stats.non_elemental_haste = 10000;
        if (resolve(a, {.stats=stats}).cooldown_ms != (4000 - n * 750)/2) return false;
        if (stacks.amplify(rule, now, 100, 0) != 100 + 3*n ||
            stacks.amplify(rule, now, 100, 10000) != 100 + 6*n) return false;
        stacks.released(rule, now);
        if (stacks.active(rule, now) != n) return false;
        bool credited = false;
        stacks.hit(rule, now, credited);
        stacks.hit(rule, now, credited);
        if (!credited || stacks.active(rule, now) != std::min(n+1, 3)) return false;
    }
    stacks.released(rule, 22000);
    return stacks.active(rule, 23999) == 3 && !stacks.active(rule, 24000);
}
static_assert(check_hit_stacks());

constexpr bool check_ability_curves() {
    SkillDef s{};
    s.cost = 100;
    s.exact_cost[2] = 0;
    s.dmg = 75;
    s.dmg_rank = 40;
    s.exact_dmg[2] = 165;
    s.exact_cd[2] = 3750;
    if (at_rank(s,Slot::Q,2).damage.per_rank != 40 || at_rank(s,Slot::Q,2).cost.base != 100) return false;
    const auto third = at_rank(s,Slot::Q,3);
    if (third.cost.base || third.damage.base != 165 || third.damage.per_rank || third.cooldown_ms.base != 3750) return false;
    if (rank_amount(s.exact_dmg,75,40,2) != 115 || rank_amount(s.exact_dmg,75,40,7) != 315) return false;
    s.casts = 2;
    s.cost_first = true;
    AbilityRt a{};
    a.mc.casts_used = 1;
    a.mc.window_end_ms = 3000;
    if (!later_cast_free(s,a,3000) || next_cast_index(s,a,3001)) return false;
    s.stages[1].cost = 25;
    if (later_cast_free(s,a,3000) || at_rank(s,Slot::Q,1,next_cast_index(s,a,3000)).cost.base != 25) return false;
    if (at_rank(s,Slot::Q,1,next_cast_index(s,a,3001)).cost.base != 100) return false;
    s.charges = 3;
    s.charges_rank = 1;
    s.charge_ms = 35000;
    s.charge_ms_rank = -5000;
    if (skill_charges(s,3) != 5 || skill_recharge(s,3) != 25000 || skill_recharge(s,0) != 35000) return false;
    s.hp_min_pct = 5;
    s.hp_cost_max_pct = 10;
    if (health_available(s,4999,100000) || !health_available(s,5000,100000)) return false;
    if (health_payment(s,1,60000,100000,5000) != 10000 || health_payment(s,1,5000,100000,5000) != 4900) return false;
    s.hp_cost_max_pct = 0;
    s.hp_cost = 28;
    s.hp_cost_rank = 18;
    s.hp_cost_ad = 20;
    return health_payment(s,5,50000,100000,15000) == 13000 && health_payment(s,1,90,100000,5000) == 0;
}
static_assert(check_ability_curves());
static_assert([] {
    SkillDef s{};
    s.empower_ms = 6000;
    auto end = empower_deadline(s, 0);
    if (empower_after_use(s, 5000, end, 2) != 6000) return false;
    s.empower_refresh_on_use = true;
    if (empower_after_use(s, 6000, end, 2) != 6000 || empower_after_use(s, 5000, end, 0) != end) return false;
    end = empower_after_use(s, 5000, end, 2);
    if (end != 11000 || empower_after_use(s, 7000, end, 1) != 13000) return false;
    Stats stats{};
    s.sub = SubElement::Physical;
    s.charge_ms = 16000;
    s.charge_ms_rank = -1000;
    stats.non_elemental_haste = 2000;
    stats.basic_haste = 500;
    if (timed_recharge(s, 1, Slot::Q, stats) != 16000) return false;
    s.charge_haste = true;
    if (timed_recharge(s, 1, Slot::Q, stats) != 12800 || timed_recharge(s, 5, Slot::Q, stats) != 9600) return false;
    stats.non_elemental_haste = -1500;
    if (timed_recharge(s, 1, Slot::Q, stats) != 17600) return false;
    s.charge_ms = 0;
    return timed_recharge(s, 1, Slot::Q, stats) == 0;
}());
static_assert([] {
    SkillDef s{};
    s.casts = 2;
    const MulticastDef def{.max_casts = 2, .recast_window_ms = 2000};
    MulticastState mc;
    if (!mc.try_cast(def, 1000) || multicast_deadline(s, mc, 1000, 0, 10000) != 13000) return false;
    s.cooldown_from_first = true;
    const auto launched = multicast_deadline(s, mc, 1000, 0, 10000);
    if (launched != 11000) return false;
    for (const int time : {1500, 3000}) {
        auto second = mc;
        if (!second.try_cast(def, time)) return false;
        if (multicast_deadline(s, second, time, launched, 9000) != launched ||
            multicast_deadline(s, second, time, 7000, 9000) != 7000 ||
            multicast_deadline(s, second, time, 0, 9000) != 0) return false;
    }
    return mc.try_cast(def, 12000) && multicast_deadline(s, mc, 12000, launched, 9000) == 21000;
}());
static_assert([] {
    SkillDef s{};
    s.proc_heal_base = 35; s.proc_heal_growth = 60; s.proc_heal_ap = 20;
    s.mana_pct_per_100_ap = 10;
    return s.proc_healing(1,0) == 3500 && s.proc_healing(18,10000) == 11500 &&
        s.proc_healing(100,0) == 9500 && s.mana_with_power(100000,5000) == 105000 &&
        s.mana_with_power(INT32_MAX,INT32_MAX) == INT32_MAX;
}());

void check(bool good,const std::string& msg) { if (!good) throw std::runtime_error(msg); }
void season_patches(const games::Game& game, const games::Version& parent) {
    namespace fs = std::filesystem;
    const auto root=games::library()/game.id/"versions";
    std::ofstream(root/parent.id/"version.txt",std::ios::app)
        <<"rule.crit_damage=180\n[patch Always]\nrule.skill_crit_damage=165\n";
    std::string id;
    check(games::add_patch(game,parent,"October",id).empty(),"create patch");
    check(games::activate(game.id,id).empty(),"select patch");
    auto child=games::active().version;
    check(child.base==parent.id && child.patch=="October" && child.season=="1" && child.parts==parent.parts &&
          child.map==parent.map && child.systems==parent.systems,"inherit selected version");
    child.season="2";
    child.patch=child.name="October 1";
    child.systems=3;
    check(games::configure(game,child).empty(),"move patch to new season");
    const auto layer=root/id;
    std::ofstream(layer/"version.txt",std::ios::app)<<"rule.crit_damage=195\n";
    check(!fs::exists(layer/"inherited") && !fs::exists(layer/"pack"),"no copy for live patch");
    check(apply_version(id).empty() && rule_value(RuleKey::CritDamage)==19500 &&
          rule_value(RuleKey::SkillCritDamage)==16500,"inherited conditional and child override");
    const auto replay=version_snapshot();
    check(replay.contains("rule.crit_damage=180") && replay.contains("rule.crit_damage=195"),"freeze both layers");
    const auto hash=version_id(id);
    std::ofstream(root/parent.id/"version.txt",std::ios::app)<<"[version]\nrule.crit_damage=185\n";
    check(!hash.empty() && version_id(id)!=hash && version_snapshot()==replay,"parent edit changes ID but not replay");
    auto edited=parent;
    edited.features=29;
    check(games::configure(game,edited).empty() && games::activate(game.id,id).empty(),"reload sparse patch");
    child=games::active().version;
    check(child.season=="2" && child.patch=="October 1" && child.systems==3 && child.features==29,"only unchanged settings follow parent");
    check(games::add_version(game,child,"Frozen",id).empty() && fs::exists(root/id/"inherited/version.txt"),"independent fork");
    const auto frozen=version_id(id);
    std::ofstream(layer/"version.txt",std::ios::app)<<"rule.crit_damage=205\n";
    check(!frozen.empty() && version_id(id)==frozen && apply_version(id).empty() && rule_value(RuleKey::CritDamage)==19500,"fork isolation");
    const auto catalog=games::catalog(root,false);
    const auto other=games::step_version(catalog,0,1,true);
    check(catalog.at(other).season=="2" && games::step_version(catalog,other,-1,true)==0 &&
          games::step_version(catalog,other,1,false)!=other,"season groups");
    check(creator::save(creator::Kind::Unit,"Wave",{{"Ranged Minion","unit.Ranged Minion.hp = 150\n",true}}).empty(),"save mix");
    auto sets=creator::list();
    sets.at(0).selected=true;
    games::Launch launch;
    check(creator::compose(sets,"November",&game,&child,launch,true).empty(),"compose patch on edited patch");
    check(games::activate(game.id,launch.version).empty() && games::active().version.layers.size()==3 &&
          apply_version(launch.version).empty() && version_snapshot().contains("unit.Ranged Minion.hp = 150") &&
          rule_value(RuleKey::CritDamage)==20500,"select mixed patch");
    check(version_files(launch.version).empty(),"private chain stays local");
    check(games::activate({}).empty(),"return to main game");

    fs::create_directories("versions/base/lang");
    fs::create_directories("versions/base/pack");
    std::ofstream("versions/base/version.txt")<<"season=3\nrule.crit_damage=160\n";
    std::ofstream("versions/base/lang/pl.txt")<<"Key=Value\n";
    std::ofstream("versions/base/pack/icon.txt")<<"art";
    games::Version base;
    check(games::resolve("versions","base",base).empty() && games::add_patch({},base,"Update",id).empty(),"public patch");
    fs::create_directories("versions/update/pack");
    std::ofstream("versions/update/pack/badge.txt")<<"badge";
    check(apply_version(id).empty() && version_pack_dirs().size()==2,"asset fallback");
    const auto files=version_files(id);
    check(std::ranges::any_of(files,[](const auto& f){return f.first=="inherited/lang/pl.txt";}),"language fallback");
    check(store_version_files("download",files) && version_id("download")==version_id(id),"portable public snapshot");
    std::ofstream("versions/base/version.txt")<<"rule.crit_damage=195\n";
    check(version_id("download")!=version_id(id) && apply_version("download").empty() &&
          rule_value(RuleKey::CritDamage)==16000,"download is independent");
    check(!store_version_files("broken",{{"version.txt","base=base\n"}}),"no local parent in downloads");
    for (const auto& bad : {"missing","../base","own_games","base"}) {
        std::ofstream("versions/base/version.txt")<<"base="<<bad<<'\n';
        check(!apply_version(id).empty() && current_version()==kOfficialVersion && version_snapshot().empty(),"bad base rejected");
    }
}
void rune_pages() {
    Loadout draft;
    draft.keystone=1;
    draft.runes[0]=2;
    draft.aspects=3;
    const auto standard=draft;
    std::array<LeaguePage,3> pages{};
    for (std::uint8_t era : {1,2,3}) {
        select_match_page(draft,pages,era,Role::Mage);
        check(draft.league==rune_page::preset(era,Role::Mage),"new draft page uses champion role");
        if (era==1) draft.league.stones[0]=0;
        else draft.league.shards[0]=era-1;
        pages[era-1]=draft.league;
    }
    const auto edited=pages;
    for (std::uint8_t era : {0,3,2,1,0,1,2,3,0}) {
        select_match_page(draft,pages,era,Role::Tank);
        Loadout expected;
        if (era) expected.league=edited[era-1];
        else expected=standard;
        check(pages==edited && pick_for_server(draft)==expected,"draft pages survive host switch and stay isolated");
    }
    check(games::valid_parts("q.choices off; runes.era modern",false),"mixed lobby options");
    check(!games::valid_parts("q.choices on",true) && !games::valid_parts("runes.era invalid",false),"locked and invalid page rules");
    const auto parts = lobby_parts_with("q.choices off; attack_distance unlimited",Part::RuneEra,"reforged");
    check(lobby_part_pick(parts,Part::QChoices)=="off" && lobby_part_pick(parts,Part::RuneEra)=="reforged","independent setup choices");
    for (int era : {2,3}) {
        int count=0;
        for (const auto& path : rune_page::catalogue(era))
            for (const auto& row : path) for (const auto& pick : row) if (pick.id) {
                ++count;
                check(!rune_page::effect(era,pick.id).empty(),"missing rune description");
            }
        check(count==(era==2?63:62),"rune count");
        for (auto role : {Role::Mage,Role::Marksman,Role::Fighter,Role::Tank,Role::Assassin,Role::Support}) {
            const auto page=rune_page::preset(era,role);
            check(page==rune_page::canonical(page,era),"starter page changed by server");
            for (const auto& pick : rune_page::picks(page)) check(pick.id && rune_page::has(page,pick.id),"invalid starter choice");
        }
        LeaguePage bad;
        bad.era=era; bad.primary=bad.secondary=250;
        bad.shards.fill(250); bad.major.fill(250); bad.minor.fill(250); bad.ranks.fill(255);
        const auto fixed=rune_page::canonical(bad,era);
        check(fixed.primary!=fixed.secondary && fixed.ranks==LeaguePage{}.ranks && fixed==rune_page::canonical(fixed,era),"server page repair");
        for (const auto& pick : rune_page::picks(fixed)) check(pick.id!=0,"empty repaired choice");
    }
}
void shared_packs() {
    namespace fs = std::filesystem;
    static_assert(safe_pack_path("icons/trail.png") && !safe_pack_path("icons/../private.txt") &&
                  !safe_pack_path("../outside") && !safe_pack_path("C:/absolute") && !safe_pack_path("path\\escape"));
    games::Version spec;
    spec.packs="demo";
    std::string source, child, sibling;
    check(games::create("Source",spec,source).empty() && games::create("Child",spec,child).empty() &&
          games::create("Sibling",spec,sibling).empty(),"create independent games");
    const auto root=games::library()/source, leaf=games::library()/child;
    const auto pack=root/"resourcepacks/demo";
    fs::create_directories(pack/"data/nested");
    fs::create_directories(pack/"champions_data");
    fs::create_directories(pack/"skills_data");
    fs::create_directories(root/"resourcepacks/hidden");
    std::ofstream(root/"old.txt")<<"probe\n";
    std::ofstream(root/"editions.tsv")<<"probe\tprobe\tbase\n";
    std::ofstream(pack/"skills_data/check.skill")<<"name = Shared fixture\ndmg = 37\n";
    std::ofstream(pack/"champions_data/test.champ")<<"name = Probe\nw = Shared fixture\n";
    std::ofstream(pack/"data/nested/rules.txt")<<"rule.crit_damage=168\n";
    std::ofstream(leaf/"game.cfg",std::ios::app)<<"editions=1\npack_source=source\n";
    check(!games::activate(child).empty(),"source has not opted in");
    std::ofstream(root/"game.cfg",std::ios::app)<<"share_packs=demo\n";
    check(games::activate(child).empty() && fs::current_path()==leaf && games::pack_dir("demo")==pack &&
          !fs::exists(leaf/"resourcepacks/demo"),"bind shared pack in place");
    check(games::active().old.contains("probe") && games::active().edition("probe"),"source editions");
    const auto dirs=pack_folders();
    check(std::ranges::count(dirs,"demo")==1 && std::ranges::count(dirs,"hidden")==0 &&
          !fs::exists(games::pack_dir("hidden")),"share declared packs only");
    const auto roster=pack_champion_files(split_pack_list(default_lobby_packs()));
    check(roster.size()==1 && roster[0].second.contains("w.dmg = 37") &&
          pack_data_text({"demo"}).contains("rule.crit_damage=168"),"server sees shared rules, skills and roster");
    const auto hash=version_id("v1");
    std::ofstream(pack/"data/nested/rules.txt")<<"rule.crit_damage=169\n";
    check(!hash.empty() && games::activate(child).empty() && hash!=version_id("v1"),"shared rules change version ID");
    const auto second=version_id("v1");
    std::ofstream(pack/"champions_data/test.champ")<<"name = Probe Two\n";
    check(games::activate(child).empty() && second!=version_id("v1"),"shared roster changes version ID");
    check(games::activate(sibling).empty() && games::active().pack_source.empty() &&
          games::active().editions.empty() && pack_champion_files({"demo"}).empty(),"same pack ID stays private");
    std::ofstream(games::library()/sibling/"game.cfg",std::ios::app)<<"pack_source=../source\n";
    check(!games::activate(sibling).empty() && games::active().game.id==sibling,"no source traversal");
    std::error_code ec;
    fs::create_symlink(root/"old.txt",pack/"data/link.txt",ec);
    if (!ec) check(!games::activate(child).empty() && games::active().game.id==sibling,"reject linked files");
    fs::create_directories(leaf/"resourcepacks/demo/champions_data");
    std::ofstream(leaf/"resourcepacks/demo/champions_data/local.champ")<<"name = Local\nw = Shared fixture\n";
    check(games::activate(child).empty() && games::pack_dir("demo")==leaf/"resourcepacks/demo","local pack wins");
    const auto local=pack_champion_files({"demo"});
    check(local.size()==1 && local[0].second.contains("w = Shared fixture"),"shared skill did not survive switch");
    check(games::activate({}).empty() && games::active().inherited_packs.empty() &&
          default_lobby_packs().empty() && pack_champion_files({"demo"}).empty(),"no public auto-load");
}
void fixture() {
    rune_pages();
    check(std::filesystem::is_empty(std::filesystem::current_path()), "Choose an empty working directory");
    const auto home = games::home();
    std::filesystem::create_directories("resourcepacks/default");
    games::Version spec;
    spec.packs="demo";
    spec.preset="hollow_altars";
    spec.map="crescent_hollow";
    spec.systems=1;
    spec.features=19;
    std::string id, revision;
    check(games::create("Test build",spec,id).empty() && id=="test-build","create local game");
    check(!games::create("Test build",spec,revision).empty(),"duplicate game");
    auto g=games::list().at(0);
    check(g.versions.size()==1 && g.default_version=="v1" && g.versions.front().features==19,"first version");
    check(!g.summoner_df,"new games keep their original keys");
    std::ofstream(games::library()/id/"game.cfg",std::ios::app)<<"summoner_keys=DF\neditions=1\n";
    std::ofstream(games::library()/id/"editions.tsv")
        <<"test_1\ttest\tearlier-supplied\n"
        <<"test_2\ttest\tearlier-missing\n"
        <<"test\ttest\tbase\n"
        <<"../fake\ttest\tbase\n";
    check(games::add_version(g,g.versions.front(),"V2",revision).empty(),"copy version");
    g=games::list().at(0);
    auto v=g.versions.back();
    v.systems=2; v.map="elemental_world"; v.preset="normal"; v.parts="turret auto";
    check(games::configure(g,v).empty() && games::select_default(g,v.id).empty(),"set default version");
    check(games::activate(id).empty() && games::active().version.id=="v2","active default");
    const auto& active=games::active();
    check(active.editions.size()==3 && active.edition("test_1") && active.edition("test_2") &&
          active.edition("test_1")->family=="test" &&
          active.edition("test_1")->body==games::BodySource::Earlier &&
          active.edition("test_2")->body==games::BodySource::Fallback &&
          active.edition("test")->body==games::BodySource::Base && !active.edition("../fake"),"edition identity");
    {
        net::Writer bytes;
        net::write_skin_token(bytes,{"Test_1","festival"});
        net::Reader input(bytes.buf);
        const auto token=net::read_skin_token(input);
        check(token && token->kit=="Test_1" && token->key=="festival","model-only appearance");
        bytes.buf.pop_back();
        net::Reader truncated(bytes.buf);
        check(!net::read_skin_token(truncated),"truncated skin key");
        net::Writer invalid;
        net::write_skin_token(invalid,{"Test_1","../wrong"});
        check(invalid.buf.empty(),"reject invalid skin key");
    }
    check(games::active().game.summoner_df,"game-level summoner bindings");
    const auto off=[](MB b) { return std::uint64_t(1) << (2*int(b)); };
    check(games::valid_blocks(0,off(MB::Capture),true) && games::valid_blocks(off(MB::Capture),0,true),"toggle a preset block");
    check(!games::valid_blocks(0,2*off(MB::Capture),true) && !games::valid_blocks(0,3*off(MB::Capture),false),"block validation");
    for (auto locked : {MB::Pick, MB::Match, MB::Economy, MB::Book, MB::Snowball})
        check(!games::valid_blocks(0,off(locked),false),"build restrictions");
    check(games::valid_parts("turret league_s9; attack_distance unlimited",true) &&
          !games::valid_parts("fountain dota_7.42",true) && games::valid_parts("fountain dota_7.42",false) &&
          !games::valid_parts("allow.smite 1",false),"setup parts respect combat profile");
    GameLoadout preset{.name="Blind",.version=v.id,.map=v.map,.packs=v.packs,.mode=v.preset,.parts=v.parts,.own=true,
                       .pick=int(GameMode::BlindPick),.blocks=off(MB::Capture)};
    GameLoadout saved;
    check(parse_game_loadout(game_loadout_line(preset),saved) && saved==preset,"match settings round trip");
    check(parse_game_loadout("old | v1 | map | pack | normal | 1 | 0",saved) && saved.pick==-1 && !saved.blocks,"old preset compatibility");
    check(games::active().version.map=="elemental_world" && games::active().version.parts==v.parts,"overrides persist");
    check(games::active().game.versions.front().preset=="hollow_altars","sibling untouched");
    check(games::pack_dir("default")==home/"resourcepacks/default","inherited pack");
    check(default_lobby_packs()=="demo","profile packs");
    check(!games::activate("../escape").empty() && !games::activate(id,"../escape").empty(),"path rejection");
    check(games::active().version.id=="v2","failed activation changed the running game");
    check(version_files("v2").empty(),"private downloads");
    const auto before=version_id("v2");
    std::ofstream("custom_champions/test.champ")<<"name = Probe\n";
    check(games::activate(id).empty() && before!=version_id("v2"),"changed roster detection");
    check(games::activate({}).empty() && std::filesystem::current_path()==home && !games::active().enabled(),"restore home");
    check(games::active().editions.empty(),"edition data must not leak into home");
    check(version_files("own_games").empty(),"private root protected");
    season_patches(g,v);
    shared_packs();
    std::cout<<"PASS create, copy, configure, defaults, inherit, isolation, compatibility, seasons, patches and return\n";
}
void installed(std::string id) {
    auto games_list=games::list();
    const auto it=std::ranges::find(games_list,id,&games::Game::id);
    check(it!=games_list.end(),"Missing game");
    for (auto& version : it->versions) {
        const auto error=games::activate(id,version.id);
        check(error.empty(),error);
        reset_custom_champions();
        load_custom_maps();
        check(apply_version(version.id).empty(),"version parser");
        const auto pack_list=split_pack_list(default_lobby_packs());
        set_pack_data(pack_data_text(pack_list));
        check(pack_data_error().empty(),pack_data_error());
        int refused=0;
        const int count=join_pack_champions(pack_list,&refused);
        check(count && !refused,"roster registration");
        const int map=map_index(version.map),mode=mode_preset_index(version.preset);
        check(map>=0 && mode>=0,"map and mode");
        MatchConfig cfg;
        cfg.map=std::uint8_t(map);cfg.preset=std::uint8_t(mode);cfg.ruleset=std::uint8_t(version.systems);
        auto world=std::make_unique<World>(cfg);
        world->mode_setup();
        check(cur_map().id==version.map,"selected map");
        if (const auto era=rune_era()) {
            Loadout lo;
            lo.keystone=lo.tree=0; lo.aspects=3;
            const auto active=mode_loadout(lo,0,false);
            check(active.league.era==era && active.keystone==-1 && active.tree==-1 && !active.aspects,"version page isolation");
            check(active==match_loadout(active),"page stable on second validation");
        }
        if (!q_choices_enabled()) for (int i=0;i<int(champions().size());++i) {
            const auto q=default_q(i);
            const auto& champ=champions()[i];
            if (champ.league_kit && champ.q_own.kind==SkillKind::None) check(q==-1,"missing fixed Q inherited a shared spell");
            if (q>=0) check(q_allowed(i,q),"default Q refused");
            if (q >= 0 && champ.q_own.kind != SkillKind::None) {
                const auto& selected = q_options()[std::size_t(q)];
                const auto& active = champ.q_own;
                check(selected.name == active.name && selected.cost == active.cost &&
                      selected.cost_rank == active.cost_rank && selected.cd_ms == active.cd_ms &&
                      selected.cd_rank == active.cd_rank && selected.cast_stack.limit == active.cast_stack.limit &&
                      selected.cast_stack.window_ms == active.cast_stack.window_ms,
                      "selected personal Q does not reflect the active edition");
            }
            for (int j=0;j<int(q_options().size());++j)
                check(q_allowed(i,j)==(q==j),"locked kit accepts a different Q");
        }
        std::cout<<id<<" / "<<version.id<<" ("<<version_id(version.id)<<") "<<cur_map().name<<" roster "<<count<<" old "<<games::active().old.size()<<" mode "<<version.preset<<" teams "<<world->modes.teams<<'\n';
    }
}
}
int main(int argc,char** argv) try {
    if (argc==3 && std::string_view(argv[1])=="--installed") installed(argv[2]);
    else fixture();
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
