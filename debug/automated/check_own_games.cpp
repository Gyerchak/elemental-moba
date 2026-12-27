// Use a new, empty test folder for the synthetic library. Real games are read only in --installed mode.
#include "game/own_games.hpp"
#include "game/match/maps.hpp"
#include "game/match/map_file.hpp"
#include "game/match/modes.hpp"
#include "game/packs.hpp"
#include "game/versions.hpp"
#include "game/world.hpp"
#include "net/server.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace em;
void check(bool good,const std::string& msg) { if (!good) throw std::runtime_error(msg); }
void fixture() {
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
    check(games::add_version(g,g.versions.front(),"V2",revision).empty(),"copy version");
    g=games::list().at(0);
    auto v=g.versions.back();
    v.systems=2; v.map="elemental_world"; v.preset="normal"; v.parts="turret auto";
    check(games::configure(g,v).empty() && games::select_default(g,v.id).empty(),"set default version");
    check(games::activate(id).empty() && games::active().version.id=="v2","active default");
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
    std::cout<<"PASS create, copy, configure, defaults, inherit, isolation, compatibility and return\n";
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
        std::cout<<id<<" / "<<version.id<<" ("<<version_id(version.id)<<") "<<cur_map().name<<" roster "<<count<<" old "<<games::active().old.size()<<" mode "<<version.preset<<" teams "<<world->modes.teams<<'\n';
    }
}
}
int main(int argc,char** argv) try {
    if (argc==3 && std::string_view(argv[1])=="--installed") installed(argv[2]);
    else fixture();
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
