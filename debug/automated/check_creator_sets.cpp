#include "game/creator_sets.hpp"
#include "game/match/maps.hpp"
#include "game/match/map_file.hpp"
#include "game/packs.hpp"
#include "game/versions.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace em;
using creator::Kind;
static void check(bool ok, const std::string& msg) {
    if (!ok) throw std::runtime_error(msg);
}
static void success(const std::string& error) { check(error.empty(),error); }
int main() try {
    check(fs::is_empty(fs::current_path()),"Run from a fresh empty directory");
    fs::create_directories("custom_makers/champions");
    fs::create_directories("custom_maps");
    fs::create_directories("versions/test");
    std::ofstream("custom_makers/champions/ember.champ") << "name = Test Ember\nelement = Fire\n";
    std::ofstream("custom_makers/champions/skip.champ") << "name = Hidden\n";
    std::ofstream("dev_share_private.txt") << "skip.champ\n";
    auto map = doc_of(map_at(0));
    map.id = "testisland";
    map.name = "Test Island";
    std::ofstream("custom_maps/testisland.emap",std::ios::binary) << doc_to_blob(map);
    std::ofstream("versions/test/version.txt") << "base = official-0.1\nitem.Test Sword.cost = 500\n"
        "setup.mastery.Sparks.value = +20%\nunit.Ranged Minion.hp = 150\n[patch x]\nitem.Skipped.cost = 200\n";
    for (auto k : {Kind::Champion,Kind::Map,Kind::Item,Kind::Loadout,Kind::Unit}) {
        auto parts = creator::sources(k,"test");
        check(parts.size()==1,"private and conditional entries excluded");
        parts[0].selected = true;
        success(creator::save(k,creator::labels[int(k)],parts));
        check(!creator::save(k,creator::labels[int(k)],parts).empty(),"refuse duplicate set name");
        check(!creator::save(k,"../forbidden",parts).empty(),"refuse traversal");
    }
    std::ofstream("versions/test/version.txt") << "item.Test Sword.cost = 800\n";
    auto parts = creator::sources(Kind::Item,"test");
    parts.at(0).selected = true;
    success(creator::save(Kind::Item,"Update",parts));
    auto sets = creator::list();
    check(sets.size()==6,"six saved snapshots");
    for (auto& s : sets) s.selected = true;
    games::Launch launch;
    check(!creator::compose(sets,"Mix",nullptr,nullptr,launch).empty() && games::list().empty(),"reject conflicts before write");
    for (auto& s : sets) s.selected = s.name != "Update";
    success(creator::compose(sets,"Mix",nullptr,nullptr,launch));
    success(games::activate(launch.game,launch.version));
    load_custom_maps();
    check(map_index(games::active().version.map)>=0 && games::active().version.map=="testisland","map selected");
    success(apply_version(launch.version));
    check(join_pack_champions(split_pack_list(default_lobby_packs()))==1,"champion pack loaded");
    check(creator::list().size()==6,"library survives game switch");
    const auto game = games::list().at(0);
    for (auto& s : sets) s.selected = s.name == "Update";
    success(creator::compose(sets,"V2",&game,&game.versions.at(0),launch));
    success(games::activate(launch.game,launch.version));
    success(apply_version(launch.version));
    std::ifstream in1("versions/v1/version.txt"),in2("versions/v2/version.txt");
    const std::string a(std::istreambuf_iterator<char>{in1},{}), b(std::istreambuf_iterator<char>{in2},{});
    check(a.contains("500") && !a.contains("800") && b.contains("800") && !b.contains("500") && !a.contains("Skipped"),"snapshot and fork isolation");
    check(a.contains("setup.mastery.Sparks.value") && a.contains("unit.Ranged Minion.hp"),"loadout and unit data");
    std::cout << "PASS five makers, snapshots, exclusion, conflicts, mix, load and fork\n";
} catch (const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
