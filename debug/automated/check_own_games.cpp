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

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace em;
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
    std::ofstream(games::library()/id/"game.cfg",std::ios::app)<<"summoner_keys=DF\n";
    check(games::add_version(g,g.versions.front(),"V2",revision).empty(),"copy version");
    g=games::list().at(0);
    auto v=g.versions.back();
    v.systems=2; v.map="elemental_world"; v.preset="normal"; v.parts="turret auto";
    check(games::configure(g,v).empty() && games::select_default(g,v.id).empty(),"set default version");
    check(games::activate(id).empty() && games::active().version.id=="v2","active default");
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
    check(version_files("own_games").empty(),"private root protected");
    season_patches(g,v);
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
            if (!q_choices_enabled()) for (int i=0;i<int(champions().size());++i) {
                const auto q=default_q(i);
                if (q>=0) check(q_allowed(i,q),"default Q refused");
            }
        }
        std::cout<<id<<" / "<<version.id<<" ("<<version_id(version.id)<<") "<<cur_map().name<<" roster "<<count<<" old "<<games::active().old.size()<<" mode "<<version.preset<<" teams "<<world->modes.teams<<'\n';
    }
}
}
int main(int argc,char** argv) try {
    if (argc==3 && std::string_view(argv[1])=="--installed") installed(argv[2]);
    else fixture();
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
