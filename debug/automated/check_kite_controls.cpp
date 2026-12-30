// Run from a fresh fixture directory. No window, network or live configuration.
#include "client/kite_target.hpp"
#include "client/settings.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace em;
namespace {
void require(bool b, const char* message) {
    if (!b) throw std::runtime_error(message);
}
net::NetUnit unit(std::uint32_t id, int x, UnitKind kind, Team team) {
    net::NetUnit u{};
    u.id = id;
    u.x = x;
    u.y = 300;
    u.body = 5; // a circular 75-unit body for exact boundary checks
    u.fx = kOne;
    u.size_pct = 100;
    u.hp = u.hp_max = 500;
    u.kind = std::uint8_t(kind);
    u.team = std::uint8_t(team);
    u.alive = 1;
    return u;
}
void targets() {
    auto me = unit(1, 200, UnitKind::Champion, Team::FireNation);
    std::vector<net::NetUnit> scene{me, unit(2, 220, UnitKind::Minion, Team::FireNation),
        unit(3, 505, UnitKind::Champion, Team::EarthNation), unit(4, 385, UnitKind::Minion, Team::EarthNation),
        unit(5, 401, UnitKind::Monster, Team::Neutral)};
    auto pick = [&](int reach) {
        const auto* u = kite_target(me, scene, reach);
        return u ? u->id : 0u;
    };
    require(pick(550) == 4, "near minion must beat far champion");
    int marker_count = 0;
    for (unsigned i = 1; i < std::size(net::kMobNames); ++i) {
        const std::string_view name = net::kMobNames[i];
        if (name != "Spirit Altar" && name != "Life Bloom" && name != "Wisp Bloom") continue;
        auto mark = unit(19, 201, UnitKind::Minion, Team::Neutral);
        mark.name_id = std::uint8_t(i);
        scene.push_back(mark);
        require(pick(550) == 4, "skip map objects standing next to the attacker");
        scene.pop_back();
        ++marker_count;
    }
    require(marker_count == 3, "missing objective fixtures");
    scene[3].hp = 0;
    require(pick(550) == 5, "eligible neutral camp");
    scene[4].alive = 0;
    require(pick(154) == 0 && pick(155) == 3, "edge of reach");
    scene[2].pad_model = std::uint16_t(net::InnateMarker::Spirit);
    require(!pick(900), "unselectable marker");
    scene[2].pad_model = 0;
    scene.push_back(unit(8, 505, UnitKind::Turret, Team::EarthNation));
    std::reverse(scene.begin(), scene.end());
    require(pick(300) == 3, "stable tie");
    for (auto& u : scene) if (u.id == 3) {
        constexpr auto mask = 1ULL << int(StatusKind::Stasis);
        u.status = std::uint32_t(mask);
        u.status_hi = std::uint16_t(mask >> 32);
        u.status_top = std::uint16_t(mask >> 48);
    }
    require(pick(300) == 8, "skip stasis");
    me.alive = 0;
    require(!pick(300), "dead actor");
}
void settings() {
    Settings s;
    constexpr auto score = std::size_t(Action::Score), kite = std::size_t(Action::KiteNearest);
    require(!s.kite_layout() && s.keys[score] == SDL_SCANCODE_TAB && s.keys[kite] == SDL_SCANCODE_UNKNOWN, "unchanged defaults");
    require(s.attack_move_style == 0 && s.attack_move_hint, "default attack move");
    const auto pad = s.pad;
    s.set_kite_layout(true);
    require(s.kite_layout(), "mouse kite preset");
    s.use_wasd(true);
    require(!s.kite_layout(), "independent WASD layout");
    s.set_kite_layout(true);
    s.attack_move_hint = false;
    s.cam_tune[0].pitch_tenths = 7;
    for (int style : {0, 1, 2, 3}) {
        s.attack_move_style = style;
        s.save("kite-test.cfg");
        Settings restored;
        require(restored.load("kite-test.cfg"), "settings reload");
        require(restored.wasd && restored.kite_layout() && !restored.attack_move_hint &&
                restored.attack_move_style == style && restored.pad == pad, "state round trip");
        restored.use_wasd(false);
        require(restored.kite_layout() && restored.cam_tune[0].pitch_tenths == 7, "mouse and fine camera round trip");
    }
    std::ofstream("legacy.cfg") << "settings_version=5\nkey_score=F11\ncam_tune_0=53,-11,63,0,100,160,35,100,0,51,0,-46\n";
    Settings legacy;
    legacy.cam_tune[0].pitch_tenths = 5;
    require(legacy.load("legacy.cfg") && legacy.cam_tune[0].pitch == 53 && legacy.cam_tune[0].pitch_tenths == 0 &&
            legacy.keys[score] == SDL_SCANCODE_F11, "legacy camera or scoreboard");
    legacy.keys[std::size_t(Action::Shop)] = SDL_SCANCODE_TAB;
    legacy.set_kite_layout(true);
    require(!legacy.kite_layout() && legacy.keys[score] == SDL_SCANCODE_F11, "preserve existing custom shortcut");
    s.set_kite_layout(false);
    require(s.keys[kite] == SDL_SCANCODE_UNKNOWN && s.keys[score] == SDL_SCANCODE_TAB, "restore default pair");
    CamTune t;
    t.pitch = 89;
    t.pitch_tenths = 8;
    clamp_cam_tune(t, cam_bit(0, false));
    require(t.pitch_tenths == 0, "upper pitch clamp");
}
}
int main() try {
    require(std::filesystem::is_empty(std::filesystem::current_path()), "Choose an empty test directory");
    targets();
    settings();
    std::cout << "PASS nearest attack, independent bindings, legacy import, pitch and persistence\n";
} catch (const std::exception& e) {
    std::cerr << "FAIL " << e.what() << '\n';
    return 1;
}
