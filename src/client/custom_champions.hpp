#pragma once
// [U-210] Own champions from text files `custom_champions/<file>.champ`. Example file:
//
//     name = Ash Sage           # must be new
//     base = Zuko               # (optional) copy everything from this champion first; [U-769] no base = the neutral values
//     hp = 560                  # health (points)          attack, ep_per_level, defence, elemental_defence
//     move_speed = 340          # units / s                attack_range (edge to edge), attack_speed (× 100)
//     colour = ff9933           # hex
//     w = Blaze Ring            # any existing skill by name (champion skills, Q options, specials)
//     y = Volcano              # Y = the ultimate slot [U-291]
//     y_unlock_level = 6       # rank rules per skill: <p|w|e|r|t|y>_ultimate / _unlock_level / _rank_step / _rank_cap
//
// [U-510] Easier: em_champion_maker writes these files. Added for it:
//     body = Humanoid | Slim | Broad | Beast   or   body.part1 = forward side radius swing   (up to 6: the base hitbox)
//     model_size = +10                         # + % model and hitbox
//     w.geo = Square | Triangle | Ellipse | Diamond | Hexagon | Star | Custom    w.poly = 100,0 40,60 -80,60 (Custom: forward,side in % of radius)
//     w.sweet_zone = Band  w.sweet_from = 40  w.sweet_size = 20                  # custom sweet spot: from 40 % of the shape, 20 % wide
//     w.key1 = 0 40        w.key2 = 100 200 200 90 0   (at % of its life, size %, length %, turned, moved)   w.key_loop_ms = 800
//     w.key_count = 1      [U-707] only the first keys stay (fewer than the copied skill had)
//     w.needs = Mud Earth  w.needs_range = 240   (Earth Water Mud Rock Ice Lava Tree Night Day Metal Fire: all must be near)
//     w.vis.sheet = my_skill.png  w.vis.frames = 8  w.vis.fps = 12  w.vis.mode = 0 | 1 | 2   (resourcepacks/.../skills/: stretched to the hitbox)
//     w.stage2.sheet = my_cut.png   [U-639] a multicast stage's own picture; every picture fills the EXACT hitbox (its box along the skill's
//     direction: a frame's left edge = the back, its right edge = the front), clipped to the hitbox; the cast's wind-up shows it faintly
//     Sounds: resourcepacks/<pack>/sounds/champions/<id>/cast_w.wav
// [U-579] skill combinations (up to 6, with the combined abilities): keys pressed together cast another skill, on the last key pressed
//     combo1.keys = R W   combo1.window_ms = 1500   combo1.any_order = 1   combo1 = <a skill to start from>   combo1.kind = Burst …
//     (e.g. a falling blow: combo1.kind = Burst  combo1.delay_ms = 1200  combo1.control = 1 = movable with the mouse until it lands)
// [U-640][U-641] combined abilities (skills that MEET in the world; the same slots combo1 … combo6):
//     combo2.meet = key W + skill Gust Push        (2 or 3 parts: key Q … G / element Fire / sub Lightning / kind Tornado / skill <name>)
//     combo2.who = ally | own | both   combo2.level = minimal | weak | medium | strong   combo2.label = <its name>
//     combo2.effect = firestorm (what spreads; default: the pair's)   and a unique skill: combo2 = <skill>  combo2.kind = …  combo2.outcome = appears | replaces
//     avatar = 1 / dark = 1: an Avatar / a Dark Avatar (own skills combine; one per team)
// [U-618] dashes: w.dash_units = Minion SiegeMinion (the kinds it goes through)   w.dash_terrain = Walls Trees Cliffs (what it goes over)
//
// With ANY problem (unknown key, unknown skill, bad number, duplicate name, invalid kit) the file is ignored.
#include <string>
#include <utility>
#include <vector>

namespace em {

struct CustomChampionFile {
    std::string file;   // file name
    std::string name;   // champion name (when ok)
    bool ok = false;
    bool local_only = false;
    std::string error;  // why it is ignored
    std::string refused;  // [roster16] valid and enabled, but the roster refused it at the last load: why (the name is taken, the roster is full …)
};

[[nodiscard]] std::vector<CustomChampionFile> scan_custom_champions();
// Registers the enabled, valid files into the roster, then ([U-769] no champion is built in) the champions of the packs a new lobby
// starts with (default_lobby_packs). Call once before any match. Returns how many joined.
int load_custom_champions(const std::vector<std::string>& enabled_files);
// Only successfully registered files, in champion ID order, before pack entries.
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& loaded_champion_files();

}  // namespace em
