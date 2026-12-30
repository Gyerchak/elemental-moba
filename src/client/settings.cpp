// Settings file + default key bindings. See settings.hpp.
#include "client/settings.hpp"
#include "client/rvc_catalog.hpp"
#include "game/world.hpp"
#include "game/own_games.hpp"
#include "game/loadout/rune_page.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/items.hpp"

namespace em {

namespace {
struct ActionInfo {
    const char* id;
    const char* name;
    SDL_Scancode key;
};
// [U-148][U-158][U-162] defaults: A champion attack-move, D attack-move, X champions only, H autoattack on/off
constexpr ActionInfo kInfo[kActions] = {
    {"skill_q", "Skill Q", SDL_SCANCODE_Q},       {"skill_w", "Skill W", SDL_SCANCODE_W},
    {"skill_e", "Skill E", SDL_SCANCODE_E},       {"skill_r", "Skill R", SDL_SCANCODE_R},
    {"skill_t", "Skill T", SDL_SCANCODE_T},       {"skill_y", "Ultimate Y", SDL_SCANCODE_Y},  // [U-289][U-291]
    {"skill_f", "Special 1 (G)", SDL_SCANCODE_G}, {"skill_g", "Special 2 (H)", SDL_SCANCODE_H},
    {"stop", "Stop", SDL_SCANCODE_S},
    {"stance", "Switch stance (with Ctrl)", SDL_SCANCODE_SPACE}, {"recall", "Recall", SDL_SCANCODE_B},
    {"portal", "Spirit portal", SDL_SCANCODE_V},  {"shop", "Shop", SDL_SCANCODE_I},  // [U-291] I like "item"
    {"score", "Scoreboard (hold)", SDL_SCANCODE_TAB}, {"cam_lock", "Camera lock", SDL_SCANCODE_U},
    {"center_self", "Centre camera on me", SDL_SCANCODE_SPACE},
    {"attack_move_champ", "Attack-move (+ click; classic: champions only at once)", SDL_SCANCODE_A},  // [U-765]
    {"attack_move_any", "Attack-move: anything (classic: at once)", SDL_SCANCODE_D},
    {"champs_only", "Target champions only", SDL_SCANCODE_X},
    {"toggle_autoattack", "Autoattack on / off", SDL_SCANCODE_J},
    {"chat", "Chat", SDL_SCANCODE_RETURN},
    {"expand_stats", "Show all statistics", SDL_SCANCODE_C},
    {"cancel_cast", "Cancel cast / channel", SDL_SCANCODE_Z},
    {"attack_range", "Attack range circle (hold; Ctrl = on / off)", SDL_SCANCODE_GRAVE},
    {"quick_cast_all", "Quick cast all on / off", SDL_SCANCODE_N},  // [U-447]
    {"item1", "Item 1", SDL_SCANCODE_1}, {"item2", "Item 2", SDL_SCANCODE_2}, {"item3", "Item 3", SDL_SCANCODE_3},
    {"item4", "Item 4", SDL_SCANCODE_4}, {"item5", "Item 5", SDL_SCANCODE_5}, {"item6", "Item 6", SDL_SCANCODE_6},
    {"item7", "Item 7", SDL_SCANCODE_7}, {"item8", "Item 8", SDL_SCANCODE_8}, {"item9", "Item 9", SDL_SCANCODE_9},
    {"push_to_talk", "Voice chat: hold to talk", SDL_SCANCODE_K},
    {"team_radio", "Voice chat: the team radio (hold)", SDL_SCANCODE_L},
    {"practice_no_cooldowns", "Practice: no cooldowns (Ctrl+Shift)", SDL_SCANCODE_N},
    {"practice_gold", "Practice: gold (Ctrl+Shift)", SDL_SCANCODE_G},
    {"practice_level", "Practice: level up (Ctrl+Shift)", SDL_SCANCODE_L},
    {"practice_dev_view", "Practice: developer view (Ctrl+Shift)", SDL_SCANCODE_D},
    {"practice_save_sizes", "Practice: save the sizes (Ctrl+Shift)", SDL_SCANCODE_S},
    {"practice_reset_sizes", "Practice: sizes back (Ctrl+Shift)", SDL_SCANCODE_R},
    {"practice_smaller", "Practice: smaller (Ctrl = hitbox)", SDL_SCANCODE_MINUS},
    {"practice_bigger", "Practice: bigger (Ctrl = hitbox)", SDL_SCANCODE_EQUALS},
    {"watch_vision", "Watching: the other team's vision", SDL_SCANCODE_O},
    {"watch_slower", "Replay: slower", SDL_SCANCODE_LEFTBRACKET},
    {"watch_faster", "Replay: faster", SDL_SCANCODE_RIGHTBRACKET},
    {"watch_pause", "Replay: pause", SDL_SCANCODE_P},
    {"director", "Camera and replay director", SDL_SCANCODE_F9},
    {"record_video", "Record a video", SDL_SCANCODE_F10},
    {"watch_reset", "Watching: camera back to normal", SDL_SCANCODE_HOME},  // [U-584]
    {"watch_back", "Replay: 10 s back", SDL_SCANCODE_COMMA},
    {"watch_forward", "Replay: 10 s forward", SDL_SCANCODE_PERIOD},
    {"watch_follow", "Watching: follow the next champion", SDL_SCANCODE_F},
    {"watch_panels", "Watching: panels on / off", SDL_SCANCODE_H},
    {"cast_queue", "Skill queueing on / off", SDL_SCANCODE_COMMA},                                  // [U-580]
    {"cast_range_mode", "Out of range: cast at the farthest point / walk into range", SDL_SCANCODE_PERIOD},  // [U-581]
    {"courier_deliver", "Courier: bring my items", SDL_SCANCODE_M},  // [U-657]
    {"courier_home", "Courier: go home", SDL_SCANCODE_SEMICOLON},
    {"courier_burst", "Courier: burst of speed", SDL_SCANCODE_APOSTROPHE},
    {"emote_wheel", "Emote wheel (hold + right click)", SDL_SCANCODE_LCTRL},             // [U-414][U-333]
    {"waypoint_queue", "Waypoint (hold + right click)", SDL_SCANCODE_LSHIFT},           // [U-333]
    {"talent_tree", "Talent tree: pick a talent", SDL_SCANCODE_F},                       // [U-732] (F: watching only follows with it)
    {"attack_move_champs_hold", "Attack-move: champions only (hold)", SDL_SCANCODE_GRAVE},  // [U-765] League's ` (shared with the range circle)
    {"attack_nearest", "Attack the nearest enemy (champions first)", SDL_SCANCODE_UNKNOWN},  // [U-771] (the pad's A, the phone's attack button)
    {"target_lock", "Target lock: the nearest enemy champion", SDL_SCANCODE_UNKNOWN},
    {"kite_nearest", "Nearest enemy in range", SDL_SCANCODE_UNKNOWN},
};
// [U-771] the gamepad's defaults (docs/MOBILE.md): A attack, X Y B = Q W E, RB RT LT = R T Y, the D-pad items / specials / recall
constexpr std::pair<Action, std::uint8_t> kPadDefaults[] = {
    {Action::AttackNearest, SDL_GAMEPAD_BUTTON_SOUTH}, {Action::Q, SDL_GAMEPAD_BUTTON_WEST}, {Action::W, SDL_GAMEPAD_BUTTON_NORTH},
    {Action::E, SDL_GAMEPAD_BUTTON_EAST}, {Action::R, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}, {Action::T, kPadRT}, {Action::Y, kPadLT},
    {Action::F, SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {Action::G, SDL_GAMEPAD_BUTTON_DPAD_RIGHT}, {Action::Item1, SDL_GAMEPAD_BUTTON_DPAD_UP},
    {Action::Recall, SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {Action::Item2, kPadWithLB | SDL_GAMEPAD_BUTTON_DPAD_UP},
    {Action::Item3, kPadWithLB | SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {Action::Item4, kPadWithLB | SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
    {Action::Item5, kPadWithLB | SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {Action::CamLock, SDL_GAMEPAD_BUTTON_LEFT_STICK},
    {Action::TargetLock, SDL_GAMEPAD_BUTTON_RIGHT_STICK}, {Action::Shop, SDL_GAMEPAD_BUTTON_BACK}, {Action::Score, kPadWithLB | SDL_GAMEPAD_BUTTON_BACK},
};

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}
int rvc_number(std::string_view s, int fallback) {
    int value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    return error == std::errc{} && end == s.data() + s.size() ? value : fallback;
}
int to_int(const std::string& s, int fallback = -1) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    return end && *end == 0 && !s.empty() ? int(v) : fallback;
}
}  // namespace

// [U-706] each camera's own numbers: the ones the game used before they could be set
CamTune cam_tune_default(int mode) {
    CamTune t;
    if (mode == 0) t.zoom_near = 160;                            // classic: 1.6 pixels per unit
    if (mode == 1) t.pitch = 53;                                 // turning: 0.92 rad
    if (mode >= 2) t.pitch = 18;                                 // behind / first person: the look starts 0.32 rad down
    if (mode == 3) t.pitch_lo = -29, t.pitch_hi = 69;            // first person: −0.5 … 1.2 rad
    return t;
}

void clamp_cam_tune(CamTune& t, std::uint8_t bit) {
    for (const CamField& f : kCamFields)
        if (f.cams & bit) t.*f.m = std::clamp(t.*f.m, f.lo, f.hi);
    t.pitch_hi = std::max(t.pitch_hi, t.pitch_lo + 5);
    if (bit != cam_bit(0, false) || t.pitch >= 89) t.pitch_tenths = 0;
}

const char* action_name(Action a) {
    if (games::active().game.summoner_df) {
        if (a == Action::F) return "Summoner spell 1";
        if (a == Action::G) return "Summoner spell 2";
    }
    return kInfo[int(a)].name;
}

// [U-704][U-705] what a gesture or a sound does
namespace {
struct DoInfo { std::uint8_t d; const char* id; const char* name; };
constexpr DoInfo kDoSpecial[] = {{kDoAttackThere, "attack_there", "Attack-move that way"}, {kDoMoveThere, "move_there", "Move that way"},
                                 {kDoPingWay, "ping_way", "Ping: on my way"}, {kDoPingDanger, "ping_danger", "Ping: danger"},
                                 {kDoPingAssist, "ping_assist", "Ping: assist me"}, {kDoNothing, "none", "nothing"}};
// the choices in Options, in order (the actions a hand or the voice can sensibly do)
constexpr std::uint8_t kDoChoices[] = {
    std::uint8_t(Action::Q), std::uint8_t(Action::W), std::uint8_t(Action::E), std::uint8_t(Action::R), std::uint8_t(Action::T), std::uint8_t(Action::Y),
    std::uint8_t(Action::F), std::uint8_t(Action::G), std::uint8_t(Action::AttackMoveChamp), std::uint8_t(Action::AttackMoveAny), kDoAttackThere, kDoMoveThere,
    std::uint8_t(Action::Stop), std::uint8_t(Action::CancelCast), std::uint8_t(Action::Recall), std::uint8_t(Action::Item1), std::uint8_t(Action::Item2),
    std::uint8_t(Action::Item3), std::uint8_t(Action::Item4), std::uint8_t(Action::Item5), std::uint8_t(Action::Item6), std::uint8_t(Action::Portal),
    std::uint8_t(Action::Shop), std::uint8_t(Action::ToggleAutoAttack), kDoPingWay, kDoPingDanger, kDoPingAssist, kDoNothing};
}  // namespace
const char* do_name(std::uint8_t d) {
    if (d < kActions) return action_name(Action(d));
    for (const DoInfo& i : kDoSpecial)
        if (i.d == d) return i.name;
    return "nothing";
}
const char* do_id(std::uint8_t d) {
    if (d < kActions) return kInfo[d].id;
    for (const DoInfo& i : kDoSpecial)
        if (i.d == d) return i.id;
    return "none";
}
std::uint8_t do_from_id(const std::string& id, std::uint8_t fallback) {
    for (int i = 0; i < kActions; ++i)
        if (id == kInfo[i].id) return std::uint8_t(i);
    for (const DoInfo& i : kDoSpecial)
        if (id == i.id) return i.d;
    return fallback;
}
std::uint8_t do_next(std::uint8_t d, int step) {
    constexpr int n = int(std::size(kDoChoices));
    int at = -1;
    for (int i = 0; i < n; ++i)
        if (kDoChoices[i] == d) at = i;
    return kDoChoices[std::size_t(((at < 0 ? (step > 0 ? -1 : 0) : at) + step + n) % n)];
}

Settings::Settings() {
    default_keys();
    default_pad();  // [U-771]
    // a starter setup so "pick a full setup" has something to show [U-178]
    setups.push_back({"Mage (default)", {.keystone = 0, .tree = 2, .nodes = {0, 1, 0}, .runes = {0, 0, 1}}});
    setups.push_back({"Fighter (default)", {.keystone = 4, .tree = 0, .nodes = {1, 0, 0}, .runes = {1, 1, 0}}});
    setups.push_back({"Tank (default)", {.keystone = 1, .tree = 1, .nodes = {0, 0, 0}, .runes = {1, 2, 0}}});
    servers.push_back({"My computer", "127.0.0.1:7777"});
}

namespace {
// A legacy layout may already have the spells on D/F but still have the original attack-move and
// talent bindings. Move those conflicting defaults without taking a key from a customized action.
void summoner_keys(std::array<SDL_Scancode, kActions>& bindings, const std::array<SDL_Scancode, 4>* walk = nullptr) {
    if (!games::active().game.summoner_df) return;
    const auto migrate = [&](Action spell, Action displaced) {
        auto& first = bindings[std::size_t(spell)];
        auto& second = bindings[std::size_t(displaced)];
        const auto old = kInfo[int(spell)].key, target = kInfo[int(displaced)].key;
        if (first != old && first != target) return;
        if (walk && std::ranges::contains(*walk, target)) return;
        for (int i = 0; i < kActions; ++i) {
            if (Action(i) == spell || Action(i) == displaced || (i >= int(Action::PracticeNoCooldowns) && i <= int(Action::WatchPanels))) continue;
            if (bindings[std::size_t(i)] == target) return;
        }
        if (second == target) second = old;
        first = target;
    };
    if (!walk) migrate(Action::F, Action::AttackMoveAny);
    migrate(Action::G, Action::TalentTree);
}
}  // namespace

void Settings::default_keys() {
    wasd = false;
    movement = {};
    for (int i = 0; i < kActions; ++i) keys[std::size_t(i)] = kInfo[i].key;
    other_keys = keys;
    other_keys[std::size_t(Action::W)] = SDL_SCANCODE_LSHIFT;
    other_keys[std::size_t(Action::Stop)] = SDL_SCANCODE_P;
    other_keys[std::size_t(Action::AttackMoveChamp)] = SDL_SCANCODE_O;
    other_keys[std::size_t(Action::AttackMoveAny)] = SDL_SCANCODE_BACKSLASH;
    other_keys[std::size_t(Action::WaypointQueue)] = SDL_SCANCODE_RALT;
    summoner_keys(keys);
    summoner_keys(other_keys, &movement.key);
}

bool Settings::kite_layout() const {
    return keys[std::size_t(Action::KiteNearest)] == SDL_SCANCODE_TAB &&
           keys[std::size_t(Action::Score)] == SDL_SCANCODE_CAPSLOCK;
}

bool Settings::kite_keys_free() const {
    const auto reserved = [](SDL_Scancode key) { return key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_CAPSLOCK; };
    if (wasd && std::ranges::any_of(movement.key, reserved)) return false;
    for (int i = 0; i < kActions; ++i)
        if (Action(i) != Action::Score && Action(i) != Action::KiteNearest && reserved(keys[std::size_t(i)])) return false;
    return true;
}

void Settings::set_kite_layout(bool enabled) {
    if (!kite_keys_free()) return;
    keys[std::size_t(Action::KiteNearest)] = enabled ? SDL_SCANCODE_TAB : SDL_SCANCODE_UNKNOWN;
    keys[std::size_t(Action::Score)] = enabled ? SDL_SCANCODE_CAPSLOCK : SDL_SCANCODE_TAB;
}

void Settings::use_wasd(bool enable) {
    if (wasd != enable) keys.swap(other_keys);
    wasd = enable;
}

void Settings::bind_key(int index, SDL_Scancode sc) {
    if (index < 0 || index >= kActions + 4 || sc <= SDL_SCANCODE_UNKNOWN || sc >= SDL_SCANCODE_COUNT || sc == SDL_SCANCODE_ESCAPE) return;
    if (index >= kActions && !wasd) return;
    auto& binding = index < kActions ? keys[std::size_t(index)] : movement.key[std::size_t(index - kActions)];
    if (binding == sc) return;
    if (wasd) {
        // Keep all four directions reachable, including after a swap with a skill.
        for (auto& dir : movement.key)
            if (dir == sc) {
                if (binding != SDL_SCANCODE_UNKNOWN) std::swap(dir, binding);
                return;
            }
        if (index >= kActions)
            for (int i = 0; i < kActions; ++i)
                if (keys[std::size_t(i)] == sc && !(i >= int(Action::PracticeNoCooldowns) && i <= int(Action::WatchPanels)))
                    keys[std::size_t(i)] = binding;
    }
    // Keep both spells reachable if the player exchanges them or reclaims G/H.
    const auto context_key = [](int i) { return i >= int(Action::PracticeNoCooldowns) && i <= int(Action::WatchPanels); };
    const auto spell = [](int i) { return i == int(Action::F) || i == int(Action::G); };
    if (games::active().game.summoner_df && index < kActions && !context_key(index)) {
        for (int i = 0; i < kActions; ++i) {
            if (context_key(i) || (!spell(index) && !spell(i)) || keys[std::size_t(i)] != sc) continue;
            if (binding == SDL_SCANCODE_UNKNOWN) return;
            keys[std::size_t(i)] = binding;
        }
    }
    binding = sc;
}

void Settings::default_pad() {  // [U-771]
    pad.fill(kPadNone);
    for (const auto& [a, chord] : kPadDefaults) pad[std::size_t(a)] = chord;
}

// [U-771] gamepad chords: shown with the Xbox names, saved with SDL's own names
std::string pad_chord_label(std::uint8_t chord) {
    if (chord == kPadNone) return "-";
    static constexpr const char* kNames[] = {"A", "B", "X", "Y", "View", "Guide", "Menu", "L3", "R3", "LB", "RB", "D-pad up", "D-pad down", "D-pad left",
                                            "D-pad right", "Misc", "Paddle R1", "Paddle L1", "Paddle R2", "Paddle L2", "Touchpad", "Misc 2", "Misc 3",
                                            "Misc 4", "Misc 5", "Misc 6"};
    const int b = chord & 0x3f;
    const std::string name = b == kPadLT ? "LT" : b == kPadRT ? "RT" : b < int(std::size(kNames)) ? kNames[b] : "?";
    return (chord & kPadWithLB ? "LB + " : "") + name;
}
std::string pad_chord_id(std::uint8_t chord) {
    if (chord == kPadNone) return "none";
    const int b = chord & 0x3f;
    const char* name = b == kPadLT ? SDL_GetGamepadStringForAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) : b == kPadRT ? SDL_GetGamepadStringForAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
                                                                            : SDL_GetGamepadStringForButton(SDL_GamepadButton(b));
    return std::string(chord & kPadWithLB ? "leftshoulder+" : "") + (name ? name : "none");
}
std::uint8_t pad_chord_from_id(const std::string& id, std::uint8_t fallback) {
    if (id == "none") return kPadNone;
    const bool lb = id.starts_with("leftshoulder+");
    const std::string b = lb ? id.substr(13) : id;
    std::uint8_t chord = kPadNone;
    if (const SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(b.c_str()); ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ax == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
        chord = ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? kPadLT : kPadRT;
    else if (const SDL_GamepadButton bt = SDL_GetGamepadButtonFromString(b.c_str()); bt != SDL_GAMEPAD_BUTTON_INVALID && bt != SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
        chord = std::uint8_t(bt);
    return chord == kPadNone ? fallback : std::uint8_t(chord | (lb ? kPadWithLB : 0));
}

ChampPrefs& Settings::prefs(std::string_view champ) {
    for (ChampPrefs& p : champs)
        if (p.champ == champ) return p;
    champs.push_back({.champ = std::string(champ)});
    return champs.back();
}

// ---- [fin-ui][U-98] skin display: groups, per champion, per server
std::uint8_t Settings::server_skin_mode() const {
    for (const ServerEntry& s : servers)
        if (!connected_to.empty() && s.address == connected_to) return s.skin_mode;
    return 0;
}
bool Settings::skins_wanted() const {
    const std::uint8_t m = server_skin_mode();
    return m == 1 || (m == 0 && show_other_skins && !server_skins_only && skin_see_groups != 0);
}
int Settings::skin_policy(SkinWho who, std::string_view nick, std::string_view champ) const {
    if (who == SkinWho::Own) return 2;
    const std::uint8_t m = server_skin_mode();
    if (m == 1) return 1;
    if (m == 2) return 2;
    if (m == 3 || server_skins_only) return 0;
    const bool listed = std::ranges::find(skin_nicks, nick) != skin_nicks.end();
    const int bit = listed ? 4 : who == SkinWho::Ally ? 1 : 2;
    bool force = force_own_skins && (skin_force_groups & bit);
    for (const ChampPrefs& p : champs)  // (a champion without an entry: the groups decide)
        if (p.champ == champ && p.skin_force) force = p.skin_force == 1;
    if (force) return 2;
    return show_other_skins && (skin_see_groups & bit) ? 1 : 0;
}

int Settings::voice_rvc_pin(std::string_view key) const {
    for (const auto& [id, slot] : voice_rvc_pins)
        if (id == key) return slot;
    return -1;
}

void Settings::set_voice_rvc_pin(std::string_view key, int slot) {
    if (!rvc::valid_key(key) || slot < -1 || slot > rvc::Selection::last) return;
    auto it = std::ranges::find_if(voice_rvc_pins, [key](const auto& pin) { return pin.first == key; });
    if (it == voice_rvc_pins.end()) {
        if (slot >= 0) voice_rvc_pins.emplace_back(key, slot);
    } else if (slot == -1) voice_rvc_pins.erase(it);
    else it->second = slot;
}

bool Settings::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    voice_rvc_pins.clear();
    bool directional = wasd;
    use_wasd(false);
    // Reconstruct the old pairs before reading a partial file. The layout marker
    // distinguishes deliberately rebound keys from defaults on subsequent loads.
    if (games::active().game.summoner_df) {
        for (const auto action : {Action::F, Action::G, Action::AttackMoveAny, Action::TalentTree}) {
            const auto i = std::size_t(action);
            keys[i] = kInfo[i].key;
            if (action != Action::AttackMoveAny) other_keys[i] = kInfo[i].key;
        }
    }
    bool has_summoner_layout = false;
    bool lists_cleared = false;
    int file_version = 1;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back()=='\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || line.starts_with('#')) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        const bool b = v == "1";
        auto clear_lists = [&] {  // the file has lists → drop the built-in starters
            if (lists_cleared) return;
            lists_cleared = true;
            setups.clear();
            servers.clear();
        };
        if (k == "settings_version") file_version = to_int(v, 1);
        else if (k == "summoner_layout") has_summoner_layout = v == "DF";
        else if (k == "name") name = v;
        else if (k == "game_version" && !v.empty() && v != "." && v != ".." && v.find_first_of("/\\:\r\n") == std::string::npos)
            version = v;  // [U-775] the version selected in the menu or a maker
        else if (k == "player_secret") player_secret = std::strtoull(v.c_str(), nullptr, 10);  // [U-592]
        else if (k == "language") language = v;
        else if (k == "voice_follows_text") voice_follows_text = b;
        else if (k == "voice_language") voice_language = v;
        else if (k == "quick_cast_all") quick_cast_all = b;
        else if (k == "cast_queue") cast_queue = b;      // [U-580]
        else if (k == "cast_walk_in") cast_walk_in = b;  // [U-581]
        else if (k == "cast_range_items") cast_range_items = std::clamp(to_int(v, 0), 0, 2);  // [U-654]
        else if (k.starts_with("cast_range_") && k.size() == 12) {
            const int s = k[11] - '0';
            if (s >= 0 && s < kSkillSlots) cast_range[std::size_t(s)] = std::clamp(to_int(v, 0), 0, 2);
        } else if (k.starts_with("quick_cast_") && k.size() == 12) {
            const int s = k[11] - '0';
            if (s >= 0 && s < kSkillSlots) quick_cast[std::size_t(s)] = b;
        } else if (k == "auto_attack") auto_attack = b;
        else if (k == "champs_only_toggle") champs_only_toggle = b;
        else if (k == "pick_by_picture") pick_by_picture = b;  // [U-616]
        else if (k == "show_attack_range") show_attack_range = b;
        else if (k == "attack_move_cursor") attack_move_cursor = b;
        else if (k == "attack_move_hint") attack_move_hint = b;
        else if (k == "attack_move_style") attack_move_style = std::clamp(to_int(v, 0), 0, 3);  // [U-765]
        else if (k == "swing_move") swing_move = std::clamp(to_int(v, 0), 0, 1);
        else if (k == "attack_timer_bar") attack_timer_bar = b;
        else if (k == "last_hit_marker") last_hit_marker = b;
        else if (k == "load_min_s") load_min_s = net::loading_seconds(v, net::kLoadMinS);
        else if (k == "load_max_s") load_max_s = std::max(1, net::loading_seconds(v, net::kLoadMaxS));
        else if (k == "load_pauses") load_pauses = b;
        else if (k == "load_pause_mode") load_pause_mode = std::clamp(to_int(v, 0), 0, 3);
        else if (k == "pause_mode") pause_mode = std::clamp(to_int(v, 1), 0, 3);
        else if (k == "surrender_pct") surrender_pct = std::clamp(to_int(v, 100), 1, 100);
        else if (k == "surrender_enemy_yes") surrender_enemy_yes = std::clamp(to_int(v, 1), 0, 32);
        else if (k == "host_moderation") host_moderation = b;
        else if (k == "replay_max_count") replay_max_count = std::clamp(to_int(v, 0), 0, 1000000);
        else if (k == "replay_max_hours") replay_max_hours = std::clamp(to_int(v, 0), 0, 876000);
        else if (k == "bot_level") bot_level = std::clamp(to_int(v, int(kDefaultBotLevel)), 0, int(BotLevel::Count) - 1);  // [U-752]
        else if (k == "hit_stop") hit_stop = b;
        else if (k == "hit_stop_ms") hit_stop_ms = std::clamp(to_int(v, 60), 10, 300);
        else if (k == "hit_flash") hit_flash = b;
        else if (k == "hit_flash_pct") hit_flash_pct = std::clamp(to_int(v, 60), 5, 100);
        else if (k == "hit_flash_ms") hit_flash_ms = std::clamp(to_int(v, 120), 20, 600);
        else if (k == "hit_sound") hit_sound = b;
        else if (k == "hit_sound_vol") hit_sound_vol = std::clamp(to_int(v, 80), 5, 200);
        else if (k == "hit_lean") hit_lean = b;
        else if (k == "hit_lean_deg") hit_lean_deg = std::clamp(to_int(v, 12), 1, 45);
        else if (k == "hit_lean_ms") hit_lean_ms = std::clamp(to_int(v, 160), 30, 600);
        else if (k == "system_cursor") system_cursor = b;  // [U-727]
        else if (k == "companion") companion = std::clamp(to_int(v, 0), 0, int(CompanionKind::Count) - 1);  // [U-560] (was 0..5)
        else if (k == "ruleset") ruleset = std::clamp(to_int(v, 0), 0, int(RuleSet::Count) - 1);
        else if (k == "map") map = std::max(0, to_int(v, 0));
        else if (k == "show_other_emotes") show_other_emotes = b;
        else if (k == "auto_level") auto_level = b;  // [U-324]
        else if (k == "own_emote" && own_emotes.size() < 4) own_emotes.push_back(v);
        else if (k == "both_buttons_center") both_buttons_center = b;
        else if (k == "window") window = WindowMode(std::clamp(to_int(v, 0), 0, 2));
        else if (k == "confine_mouse") confine_mouse = b;
        else if (k == "vsync") vsync = b;
        else if (k == "stable_frames") stable_frames = b;
        else if (k == "show_perf") show_perf = b;  // [U-488]
        else if (k == "fps_limit") fps_limit = std::clamp(to_int(v, 0), 0, 1'000);
        else if (k == "ui_scale") ui_scale = to_int(v, 0) == 0 ? 0 : std::clamp(to_int(v, 0), 75, 300);  // [U-771]
        else if (k == "pad_on") pad_on = b;
        else if (k == "touch_controls") touch_controls = std::clamp(to_int(v, 0), 0, 2);  // [U-771]
        else if (k == "touch_move") touch_move = std::clamp(to_int(v, 0), 0, 2);
        else if (k == "wasd") directional = b;
        else if (k == "move_rotate") movement.rotate = b;
        else if (k == "move_right_skill") movement.right_skill = b;
        else if (k == "move_left_attack") movement.left_attack = b;
        else if (k == "move_finish_swing") movement.finish_swing = b;
        else if (k == "move_look_ahead") movement.look_ahead = std::clamp(to_int(v, 20), 0, 35);
        else if (k == "move_pad_dead") movement.pad_dead = std::clamp(to_int(v, 22), 0, 60);
        else if (k == "move_touch_dead") movement.touch_dead = std::clamp(to_int(v, 16), 0, 60);
        else if (k == "move_aim_speed") movement.aim_speed = std::clamp(to_int(v, 100), 40, 200);
        else if (k == "move_priority") movement.priority = std::clamp(to_int(v, 0), 0, 2);
        else if (k == "move_eight_way") movement.eight_way = b;
        else if (k == "move_dash") movement.dash_move = b;
        else if (k.size() == 6 && k.starts_with("walk_") && k.back() >= '0' && k.back() <= '3') {
            const auto sc = SDL_GetScancodeFromName(v.c_str());
            if (sc != SDL_SCANCODE_UNKNOWN && sc != SDL_SCANCODE_ESCAPE) movement.key[std::size_t(k.back() - '0')] = sc;
        }
        else if (k == "phone_layout") phone_layout = b;
        else if (k == "dev_mode") dev_mode = b;
        else if (k == "hitbox_opacity") hitbox_opacity = std::clamp(to_int(v, 10), 0, 100);
        else if (k == "smooth_fog") smooth_fog = b;
        else if (k == "damage_numbers") damage_numbers = b;
        else if (k == "mix_labels") mix_labels = std::clamp(to_int(v, 1), 0, 2);  // [U-723]
        else if (k == "cc_timers") cc_timers = b;
        else if (k == "show_paths") show_paths = b;
        else if (k == "show_rewards") show_rewards = b;
        else if (k == "show_names") show_names = b;
        else if (k == "colourblind") colourblind = b;
        else if (k == "minimap") minimap = b;
        else if (k == "show_chat") show_chat = b;
        else if (k == "chat_system") chat_system = b;  // [U-737]
        else if (k == "tree_models") tree_models = b;
        else if (k == "render_quality") render_quality = std::clamp(to_int(v, 3), 0, 3);  // [U-502]
        else if (k == "fx_preset") fx_preset = std::clamp(to_int(v, 3), 0, 4);
        else if (k == "fx_shadows") fx_shadows = b;
        else if (k == "fx_glow") fx_glow = b;
        else if (k == "fx_bloom") fx_bloom = b;
        else if (k == "fx_grade") fx_grade = b;
        else if (k == "fx_vignette") fx_vignette = b;
        else if (k == "fx_sharpen") fx_sharpen = b;
        else if (k == "fx_particles") fx_particles = std::clamp(to_int(v, 0), 0, 4);
        else if (k == "fx_skills") fx_skills = std::clamp(to_int(v, 3), 0, 4);  // (was 0..3: the top level was lost on every start)
        else if (k == "fx_style") fx_style = std::clamp(to_int(v, 0), 0, 3);
        else if (k == "fx_own_pictures") fx_own_pictures = v == "1";
        else if (k == "camera_mode") camera_mode = std::clamp(to_int(v, 0), 0, 3);
        else if (k == "arrow_move") arrow_move = v == "1";
        else if (k == "turn_map") turn_map = v == "1";
        else if (k == "mouse_look") mouse_look = std::clamp(to_int(v, 100), 10, 400);
        else if (k == "turn_speed") turn_speed = std::clamp(to_int(v, 120), 20, 400);
        else if (k == "smite_click_attack") smite_click_attack = v == "1";  // [U-690] (sec-smite)
        else if (k == "smite_aim_assist") smite_aim_assist = std::clamp(to_int(v, 1), 0, 2);
        else if (k == "smite_hold_attack") smite_hold_attack = v == "1";
        else if (k == "smite_flat_aim") smite_flat_aim = v == "1";
        else if (k == "zoom_smooth") zoom_smooth = std::clamp(to_int(v, 40), 0, 100);  // [U-584]
        else if (k == "watch_zoom_smooth") watch_zoom_smooth = std::clamp(to_int(v, 70), 0, 100);
        else if (k == "zoom_out_max") zoom_out_max = std::clamp(to_int(v, 8), 2, 20);
        else if (k.size() == 10 && k.starts_with("cam_tune_") && k[9] >= '0' && k[9] <= '3') {  // [U-706] the numbers in CamTune's order
            CamTune& t = cam_tune[std::size_t(k[9] - '0')];
            int* const order[] = {&t.pitch, &t.pitch_lo, &t.pitch_hi, &t.yaw, &t.dist, &t.zoom_near, &t.zoom_far, &t.height, &t.look_h, &t.fov, &t.smooth, &t.shoulder, &t.pitch_tenths};
            t.pitch_tenths = 0;
            std::size_t i = 0;
            for (const std::string& n : split(v, ','))
                if (i < std::size(order)) *order[i] = to_int(n, *order[i]), ++i;
            clamp_cam_tune(t, cam_bit(k[9] - '0', false));
        }
        else if (k == "face_on") face_on = v == "1";
        else if (k == "face_move") face_move = v == "1";
        else if (k == "face_mouth_stop") face_mouth_stop = v == "1";
        else if (k == "face_eyes_reset") face_eyes_reset = v == "1";
        else if (k == "face_slide_turn") face_slide_turn = v == "1";
        else if (k == "face_mirror") face_mirror = v == "1";
        else if (k == "face_up") face_up = std::clamp(to_int(v, 8), 1, 45);
        else if (k == "face_down") face_down = std::clamp(to_int(v, 8), 1, 45);
        else if (k == "face_left") face_left = std::clamp(to_int(v, 10), 1, 45);
        else if (k == "face_right") face_right = std::clamp(to_int(v, 10), 1, 45);
        else if (k == "face_slide") face_slide = std::clamp(to_int(v, 25), 5, 100);
        else if (k == "face_mouth") face_mouth = std::clamp(to_int(v, 40), 5, 100);
        else if (k == "face_camera") face_camera = std::clamp(to_int(v, 0), 0, 9);
        else if (k == "face_camera_name") face_camera_name = v;  // [U-635]
        else if (k == "face_indicator") face_indicator = v == "1";
        else if (k == "hands_on") hands_on = v == "1";  // [U-567]
        else if (k == "hands_gestures") hands_mode = v == "1" ? 2 : hands_mode;  // (before [U-704]: the bending moves were a switch)
        else if (k == "hands_mode") hands_mode = std::clamp(to_int(v, 1), 0, 2);  // [U-704]
        else if (k == "hands_indicator") hands_indicator = v == "1";
        else if (k == "voice_keys_on") voice_keys_on = v == "1";  // [U-705]
        else if (k == "voice_keys_device") voice_keys_device = v;
        else if (k == "voice_keys_gate") voice_keys_gate = std::clamp(to_int(v, 70), 0, 100);
        else if (k == "voice_keys_cal") voice_keys_cal = v;
        else if (k == "hands_swap") hands_swap = v == "1";
        else if (k == "hands_python") hands_python = v;
        else if (k == "eyes_first") eyes_first = v == "1";
        else if (k == "eyes_third") eyes_third = v == "1";
        else if (k == "predict_move") predict_move = v == "1";
        else if (k == "voice_on") voice_on = v == "1";
        else if (k == "voice_mic") voice_mic = std::clamp(to_int(v, 1), 0, 3);
        else if (k == "voice_volume") voice_volume = std::clamp(to_int(v, 100), 0, 200);
        else if (k == "voice_rvc") voice_rvc = v == "0" ? 0 : v == "1" ? 1 : v == "2" ? 2 : v == "3" ? 3 : 4;
        else if (k == "voice_preset") voice_preset = std::clamp(rvc_number(v,0),0,3);
        else if (k == "voice_rvc_slot") {
            const int parsed = rvc_number(v,-1);
            voice_rvc_slot = parsed>=0 && parsed<=rvc::Selection::last ? parsed : -1;
        }
        else if (k == "voice_rvc_pitch") voice_rvc_pitch = std::clamp(rvc_number(v, 0), -24, 24);
        else if (k == "voice_rvc_pin") {
            if (const auto sp = v.find(' '); sp != std::string::npos) {
                const std::string_view pin(v);
                const int slot = rvc_number(pin.substr(sp + 1), -1);
                if (slot >= 0) set_voice_rvc_pin(pin.substr(0, sp), slot);
            }
        }
        else if (k == "voice_beeps") voice_beeps = v == "1";
        else if (k == "mute_voice") voice_muted.push_back(v);
        else if (k == "mute_text") text_muted.push_back(v);
        else if (k == "voice_gain") {
            if (const auto sp = v.rfind(' '); sp != std::string::npos) voice_gain.push_back({v.substr(0, sp), std::clamp(to_int(v.substr(sp + 1), 100), 0, 200)});
        }
        else if (k == "map_side") map_side = std::clamp(std::atoi(v.c_str()), 0, 2);
        else if (k == "host_bind") host_bind = v;
        else if (k == "host_public") host_public = v;
        else if (k == "resource_pack") resource_pack = v;
        else if (k == "show_other_skins") show_other_skins = b;
        else if (k == "force_own_skins") force_own_skins = b;
        else if (k == "server_skins_only") server_skins_only = b;
        else if (k == "skin_see_groups") skin_see_groups = std::uint8_t(std::clamp(to_int(v, 7), 0, 7));  // [fin-ui][U-98]
        else if (k == "skin_force_groups") skin_force_groups = std::uint8_t(std::clamp(to_int(v, 3), 0, 7));
        else if (k == "skin_nick") skin_nicks.push_back(v);
        else if (k == "vol_master") vol_master = std::clamp(to_int(v, 80), 0, 100);
        else if (k == "vol_music") vol_music = std::clamp(to_int(v, 40), 0, 100);
        else if (k == "vol_effects") vol_effects = std::clamp(to_int(v, 80), 0, 100);
        else if (k == "vol_ui") vol_ui = std::clamp(to_int(v, 60), 0, 100);
        else if (k == "vol_ambient") vol_ambient = std::clamp(to_int(v, 50), 0, 100);
        else if (k == "vol_champion") vol_champion = std::clamp(to_int(v, 100), 0, 100);
        else if (k == "vol_voice") vol_voice = std::clamp(to_int(v, 80), 0, 100);
        else if (k == "friend") {  // [U-182] server|name (an old line without a server: a friend on every server)
            const auto p = split(v, '|');
            if (p.size() == 2 && !p[1].empty()) friends.push_back({p[0], p[1]});
            else if (p.size() == 1 && !v.empty()) friends.push_back({"*", v});
        } else if (k == "login") {  // [U-103] server|name|key
            const auto p = split(v, '|');
            if (p.size() == 3 && p[2].size() == 64) logins.push_back({p[0], p[1], p[2]});
        }
        else if (k == "custom_champion") custom_champions.push_back(v);
        else if (k == "game_loadout") game_loadouts.push_back(v);  // [U-700]
        else if (k == "server") {
            clear_lists();
            const auto p = split(v, '|');
            if (p.size() >= 2) servers.push_back({p[0], p[1], p.size() > 2 ? p[2] : "", std::uint8_t(p.size() > 3 ? std::clamp(to_int(p[3]), 0, 3) : 0)});
        } else if (k == "setup") {
            clear_lists();
            const auto p = split(v, '|');
            if (p.size() == 9) {
                SavedSetup s{p[0], {}};
                s.loadout.keystone = std::int8_t(to_int(p[1]));
                s.loadout.tree = std::int8_t(to_int(p[2]));
                for (int i = 0; i < 3; ++i) s.loadout.nodes[std::size_t(i)] = std::int8_t(to_int(p[3 + std::size_t(i)]));
                for (int i = 0; i < 3; ++i) s.loadout.runes[std::size_t(i)] = std::int8_t(to_int(p[6 + std::size_t(i)]));
                s.loadout = validated(s.loadout);
                setups.push_back(s);
            }
        } else if (k == "setup_page") {
            const auto v2 = split(v, '|');
            if (v2.size() < 2) continue;
            const int i = to_int(v2[0]), era = to_int(v2[1]);
            if (i < 0 || i >= int(setups.size()) || era < 1 || era > 3 || v2.size() != (era == 1 ? 104 : 14)) continue;
            LeaguePage page;
            page.era = std::uint8_t(era);
            std::size_t next = 2;
            auto read = [&]() { return std::uint8_t(std::clamp(to_int(v2[next++], 0), 0, 255)); };
            if (era == 1) {
                for (auto& value : page.stones) value = read();
                for (auto& value : page.ranks) value = read();
            } else {
                page.primary = read();
                page.secondary = read();
                for (auto& value : page.major) value = read();
                for (auto& value : page.minor) value = read();
                for (auto& value : page.shards) value = read();
            }
            setups[std::size_t(i)].pages[era - 1] = rune_page::canonical(page, page.era);
        } else if (k == "setup_runes") {  // [U-318] idx | 15 counts | 3 quintessences
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (p.size() == 19 && i >= 0 && i < int(setups.size())) {
                Loadout& l = setups[std::size_t(i)].loadout;
                for (int n = 0; n < kClassicSections * kClassicKinds; ++n)
                    l.classic[std::size_t(n / kClassicKinds)][std::size_t(n % kClassicKinds)] = std::uint8_t(std::clamp(to_int(p[1 + std::size_t(n)], 0), 0, 9));
                for (int n = 0; n < kQuintSlots; ++n) l.quints[std::size_t(n)] = std::int8_t(to_int(p[16 + std::size_t(n)]));
                l = validated(l);
            }
        } else if (k == "setup_mast") {  // [U-319] idx | one rank per mastery
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (p.size() == 1 + std::size_t(kMasteryTrees * kMasteryTreeSize) && i >= 0 && i < int(setups.size())) {
                Loadout& l = setups[std::size_t(i)].loadout;
                for (std::size_t n = 0; n < l.masteries.size(); ++n) l.masteries[n] = std::uint8_t(std::clamp(to_int(p[1 + n], 0), 0, 9));
                l = validated(l);
            }
        } else if (k == "setup_champs") {  // [U-432] idx | champion | champion …
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (i >= 0 && i < int(setups.size()))
                for (std::size_t n = 1; n < p.size() && setups[std::size_t(i)].champs.size() < 40; ++n)
                    if (!p[n].empty()) setups[std::size_t(i)].champs.push_back(p[n]);
        } else if (k == "setup_build") {  // [U-323] idx | item | text
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (p.size() >= 2 && i >= 0 && i < int(setups.size()) && int(setups[std::size_t(i)].build.size()) < kMaxBuildSteps) {
                const int it = to_int(p[1]);
                if (it >= 0 && it < int(kItems.size())) setups[std::size_t(i)].build.push_back({std::int16_t(it), p.size() > 2 ? p[2] : std::string()});
            }
        } else if (k == "setup_autobuy") {  // [U-620] idx | 0 / 1
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (p.size() == 2 && i >= 0 && i < int(setups.size())) setups[std::size_t(i)].auto_buy = to_int(p[1]) != 0;
        } else if (k == "setup_level") {  // [U-324] idx | mode | 6 priorities | 18 exact steps
            const auto p = split(v, '|');
            const int i = p.empty() ? -1 : to_int(p[0]);
            if (p.size() == 26 && i >= 0 && i < int(setups.size())) {
                SavedSetup& s = setups[std::size_t(i)];
                s.level_mode = std::clamp(to_int(p[1], 0), 0, 1);
                for (std::size_t n = 0; n < 6; ++n) s.level_prio[n] = std::int8_t(std::clamp(to_int(p[2 + n], 1), 1, 6));
                for (std::size_t n = 0; n < 18; ++n) {
                    const int sl = to_int(p[8 + n]);
                    s.level_exact[n] = std::int8_t(sl >= 1 && sl <= 6 ? sl : -1);
                }
            }
        } else if (k == "champ") {
            const auto p = split(v, '|');
            if (p.size() == 7 || p.size() == 8) {
                ChampPrefs& c = prefs(p[0]);
                if (p.size() == 8) c.skin_force = std::int8_t(std::clamp(to_int(p[7]), 0, 2));  // [fin-ui][U-98]
                c.setup = to_int(p[1]);
                c.q = to_int(p[2]);
                c.f = to_int(p[3]);
                c.g = to_int(p[4]);
                c.favourite = p[5] == "1";
                c.skin = p[6];
            }
        } else if (k == "champ_aspects") {  // [U-680] [fin-aspects] champion | picked aspects (bits) — its own line: older files simply lack it
            const auto p = split(v, '|');
            if (p.size() == 2 && !p[0].empty()) prefs(p[0]).aspects = std::int16_t(std::clamp(to_int(p[1], -1), -1, 63));
        } else if (k == "build") {
            const auto p = split(v, '|');
            if (p.size() == 10) {
                Build bd{p[0], p[1], {}};
                for (int i = 0; i < 8; ++i) bd.items[std::size_t(i)] = std::int16_t(to_int(p[2 + std::size_t(i)]));
                builds.push_back(bd);
            }
        } else if (k.starts_with("gesture_")) {  // [U-704] what each hand gesture does
            for (int i = 0; i < kGestures; ++i)
                if (k.substr(8) == kGestureIds[i]) gesture_do[std::size_t(i)] = do_from_id(v, gesture_do[std::size_t(i)]);
        } else if (k.starts_with("voice_key_")) {  // [U-705] what each sound does
            for (int i = 0; i < kSounds; ++i)
                if (k.substr(10) == kSoundIds[i]) voice_keys_do[std::size_t(i)] = do_from_id(v, voice_keys_do[std::size_t(i)]);
        } else if (k.starts_with("pad_") && k != "pad_on") {  // [U-771] a gamepad chord per action
            for (int i = 0; i < kActions; ++i)
                if (k.substr(4) == kInfo[i].id) pad[std::size_t(i)] = pad_chord_from_id(v, pad[std::size_t(i)]);
        } else if (k.starts_with("key_") || k.starts_with("dir_")) {
            for (int i = 0; i < kActions; ++i)
                if (k.substr(4) == kInfo[i].id) {
                    const SDL_Scancode sc = SDL_GetScancodeFromName(v.c_str());
                    if (sc != SDL_SCANCODE_UNKNOWN) (k.starts_with("dir_") ? other_keys : keys)[std::size_t(i)] = sc;
                }
        }
    }
    load_min_s = std::min(load_min_s, load_max_s);
    // [U-251] files from before version 2 had "centre on me" on F1; F1…F12 are the teammates now → Space
    if (file_version < 2 && keys[std::size_t(Action::CenterSelf)] == SDL_SCANCODE_F1) keys[std::size_t(Action::CenterSelf)] = SDL_SCANCODE_SPACE;
    // [U-289] version 3: six skills (Q W E R T Y), specials on G / H, camera lock U, autoattack J, shop O, X switches.
    // Keys still on an OLD default move to the new one; keys the player chose stay. Quick-cast flags move with
    // their skills (slot 6 was special F → now 7, slot 7 was G → now 8).
    if (file_version < 3) {
        auto move = [&](Action a, SDL_Scancode old_key) {  // (Shop: P → I; the < 4 rule below also covers O → I)
            if (keys[std::size_t(a)] == old_key) keys[std::size_t(a)] = kInfo[int(a)].key;
        };
        move(Action::F, SDL_SCANCODE_F);
        move(Action::G, SDL_SCANCODE_G);
        move(Action::CamLock, SDL_SCANCODE_Y);
        move(Action::ToggleAutoAttack, SDL_SCANCODE_H);
        move(Action::Shop, SDL_SCANCODE_P);
        quick_cast[8] = quick_cast[7];
        quick_cast[7] = quick_cast[6];
        quick_cast[6] = false;
        champs_only_toggle = true;
    }
    if (file_version < 5) fx_particles = 0;  // [U-557] the shiny particles are gone from everybody's game (Effects can bring them back)
    if (file_version < 4 && keys[std::size_t(Action::Shop)] == SDL_SCANCODE_O) keys[std::size_t(Action::Shop)] = SDL_SCANCODE_I;  // [U-291]
    for (std::size_t i = 0; i < movement.key.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            if (movement.key[i] == movement.key[j]) movement.key = Movement{}.key;
    if (!has_summoner_layout) {
        summoner_keys(keys);
        summoner_keys(other_keys, &movement.key);
    }
    use_wasd(directional);
    return true;
}

void Settings::save(const std::string& path) const {
    if (hold_saves) return;
    // [U-383] written to a temporary file, then renamed: a crash while saving never leaves a half file
    struct Commit {
        std::string path;
        ~Commit() {
            std::error_code ec;
            std::filesystem::rename(path + ".tmp", path, ec);
        }
    } commit{path};
    std::ofstream out(path + ".tmp");
    if (!out) return;
    out << "# elemental-moba settings (key=value). Delete this file to get the defaults back.\n";
    if (games::active().game.summoner_df) out << "summoner_layout=DF\n";
    out << "settings_version=5\n# ---- player\nname=" << name << '\n';
    out << "game_version=" << version << '\n';
    if (player_secret) out << "player_secret=" << player_secret << '\n';  // [U-592] (made once, see settings.hpp)
    out << "# ---- language\nlanguage=" << language << "\nvoice_follows_text=" << voice_follows_text
        << "\nvoice_language=" << voice_language << '\n';
    out << "# ---- controls\nquick_cast_all=" << quick_cast_all << "\ncast_queue=" << cast_queue << "\ncast_walk_in=" << cast_walk_in << '\n';  // [U-580][U-581]
    for (int s = 0; s < kSkillSlots; ++s) out << "quick_cast_" << s << '=' << quick_cast[std::size_t(s)] << '\n';
    for (int s = 0; s < kSkillSlots; ++s) out << "cast_range_" << s << '=' << cast_range[std::size_t(s)] << '\n';  // [U-654]
    out << "cast_range_items=" << cast_range_items << '\n';
    out << "auto_attack=" << auto_attack << "\npick_by_picture=" << pick_by_picture << "\nchamps_only_toggle=" << champs_only_toggle
        << "\nboth_buttons_center=" << both_buttons_center << "\nshow_attack_range=" << show_attack_range << "\nattack_move_cursor=" << attack_move_cursor << "\nsystem_cursor=" << system_cursor << "\ncompanion=" << companion << "\nruleset=" << ruleset << "\nmap=" << map << "\nshow_other_emotes=" << show_other_emotes
        << "\ncamera_mode=" << camera_mode << "\narrow_move=" << arrow_move << "\nturn_map=" << turn_map << "\nmouse_look=" << mouse_look << "\nturn_speed=" << turn_speed
        << "\nsmite_click_attack=" << smite_click_attack << "\nsmite_aim_assist=" << smite_aim_assist << "\nsmite_hold_attack=" << smite_hold_attack  // [U-690]
        << "\nsmite_flat_aim=" << smite_flat_aim
        << "\nzoom_smooth=" << zoom_smooth << "\nwatch_zoom_smooth=" << watch_zoom_smooth << "\nzoom_out_max=" << zoom_out_max
        << "\nface_on=" << face_on << "\nface_move=" << face_move << "\nface_mouth_stop=" << face_mouth_stop << "\nface_eyes_reset=" << face_eyes_reset << "\nface_slide_turn=" << face_slide_turn
        << "\nface_mirror=" << face_mirror << "\nface_up=" << face_up << "\nface_down=" << face_down << "\nface_left=" << face_left << "\nface_right=" << face_right << "\nface_slide=" << face_slide
        << "\nface_mouth=" << face_mouth << "\nface_camera=" << face_camera << "\nface_camera_name=" << face_camera_name << "\nface_indicator=" << face_indicator << "\nhands_on=" << (hands_on ? 1 : 0) << "\nhands_mode=" << hands_mode << "\nhands_indicator=" << hands_indicator << "\nhands_swap=" << (hands_swap ? 1 : 0) << "\nhands_python=" << hands_python << "\neyes_first=" << eyes_first << "\neyes_third=" << eyes_third
        << "\npredict_move=" << predict_move << "\nvoice_on=" << voice_on << "\nvoice_mic=" << voice_mic << "\nvoice_volume=" << voice_volume << "\nvoice_beeps=" << voice_beeps
        << "\nvoice_rvc=" << voice_rvc << "\nvoice_preset=" << voice_preset << "\nvoice_rvc_slot=" << voice_rvc_slot << "\nvoice_rvc_pitch=" << voice_rvc_pitch
        << "\nmap_side=" << map_side << "\nhost_bind=" << host_bind << "\nhost_public=" << host_public
        << "\nauto_level=" << auto_level << '\n';
    // [U-765] autoattacks (new keys: a file without them keeps the defaults, no settings_version step needed)
    out << "attack_move_hint=" << attack_move_hint << "\nattack_move_style=" << attack_move_style << "\nswing_move=" << swing_move << "\nattack_timer_bar=" << attack_timer_bar << "\nlast_hit_marker=" << last_hit_marker
        << "\nhit_stop=" << hit_stop << "\nhit_stop_ms=" << hit_stop_ms << "\nhit_flash=" << hit_flash << "\nhit_flash_pct=" << hit_flash_pct << "\nhit_flash_ms=" << hit_flash_ms
        << "\nhit_sound=" << hit_sound << "\nhit_sound_vol=" << hit_sound_vol << "\nhit_lean=" << hit_lean << "\nhit_lean_deg=" << hit_lean_deg << "\nhit_lean_ms=" << hit_lean_ms << '\n';
    out << "load_pauses=" << load_pauses << '\n';
    out << "load_pause_mode=" << load_pause_mode << '\n' << "pause_mode=" << pause_mode << '\n';
    out << "surrender_pct=" << surrender_pct << '\n' << "surrender_enemy_yes=" << surrender_enemy_yes << '\n';
    out << "host_moderation=" << host_moderation << '\n';
    out << "replay_max_count=" << replay_max_count << '\n' << "replay_max_hours=" << replay_max_hours << '\n';
    out << "load_max_s=" << load_max_s << '\n';
    out << "load_min_s=" << load_min_s << '\n';
    out << "bot_level=" << bot_level << '\n';  // [U-752]
    for (std::size_t m = 0; m < cam_tune.size(); ++m) {  // [U-706]
        const CamTune& t = cam_tune[m];
        out << "cam_tune_" << m << '=' << t.pitch << ',' << t.pitch_lo << ',' << t.pitch_hi << ',' << t.yaw << ',' << t.dist << ',' << t.zoom_near << ','
            << t.zoom_far << ',' << t.height << ',' << t.look_h << ',' << t.fov << ',' << t.smooth << ',' << t.shoulder;
        if (m == 0) out << ',' << t.pitch_tenths;
        out << '\n';
    }
    for (const auto& e : own_emotes) out << "own_emote=" << e << '\n';
    for (const auto& [key, slot] : voice_rvc_pins)
        if (rvc::valid_key(key) && slot >= 0 && slot <= rvc::Selection::last) out << "voice_rvc_pin=" << key << ' ' << slot << '\n';
    for (const auto& n : voice_muted) out << "mute_voice=" << n << '\n';  // [U-553]
    for (const auto& n : text_muted) out << "mute_text=" << n << '\n';
    for (const auto& [n, g] : voice_gain) out << "voice_gain=" << n << ' ' << g << '\n';
    out << "wasd=" << wasd << "\nmove_rotate=" << movement.rotate << "\nmove_right_skill=" << movement.right_skill
        << "\nmove_left_attack=" << movement.left_attack << "\nmove_finish_swing=" << movement.finish_swing
        << "\nmove_look_ahead=" << movement.look_ahead << "\nmove_pad_dead=" << movement.pad_dead
        << "\nmove_touch_dead=" << movement.touch_dead << "\nmove_aim_speed=" << movement.aim_speed
        << "\nmove_priority=" << movement.priority << "\nmove_eight_way=" << movement.eight_way << "\nmove_dash=" << movement.dash_move << '\n';
    for (std::size_t i = 0; i < movement.key.size(); ++i) out << "walk_" << i << '=' << SDL_GetScancodeName(movement.key[i]) << '\n';
    for (std::size_t i = 0; i < kActions; ++i) {
        out << "key_" << kInfo[i].id << '=' << SDL_GetScancodeName((wasd ? other_keys : keys)[i]) << '\n';
        out << "dir_" << kInfo[i].id << '=' << SDL_GetScancodeName((wasd ? keys : other_keys)[i]) << '\n';
    }
    out << "pad_on=" << pad_on << "\ntouch_controls=" << touch_controls << "\ntouch_move=" << touch_move << "\nphone_layout=" << phone_layout << '\n';  // [U-771]
    for (int i = 0; i < kActions; ++i) out << "pad_" << kInfo[i].id << '=' << pad_chord_id(pad[std::size_t(i)]) << '\n';
    for (int i = 0; i < kGestures; ++i) out << "gesture_" << kGestureIds[i] << '=' << do_id(gesture_do[std::size_t(i)]) << '\n';  // [U-704]
    out << "voice_keys_on=" << voice_keys_on << "\nvoice_keys_device=" << voice_keys_device << "\nvoice_keys_gate=" << voice_keys_gate << "\nvoice_keys_cal=" << voice_keys_cal << '\n';  // [U-705]
    for (int i = 0; i < kSounds; ++i) out << "voice_key_" << kSoundIds[i] << '=' << do_id(voice_keys_do[std::size_t(i)]) << '\n';
    out << "# ---- window\nwindow=" << int(window) << "\nconfine_mouse=" << confine_mouse << "\nvsync=" << vsync << "\nstable_frames=" << stable_frames << "\nshow_perf=" << show_perf << "\nfps_limit=" << fps_limit << "\nui_scale=" << ui_scale << '\n';
    out << "# ---- graphics\ndev_mode=" << dev_mode << "\nhitbox_opacity=" << hitbox_opacity << "\nsmooth_fog=" << smooth_fog
        << "\ndamage_numbers=" << damage_numbers << "\nmix_labels=" << mix_labels << "\ncc_timers=" << cc_timers << "\nshow_paths=" << show_paths
        << "\nshow_rewards=" << show_rewards << "\nshow_names=" << show_names << "\ncolourblind=" << colourblind
        << "\nminimap=" << minimap << "\nshow_chat=" << show_chat << "\nchat_system=" << chat_system << "\ntree_models=" << tree_models << "\nrender_quality=" << render_quality << "\nfx_preset=" << fx_preset << "\nfx_shadows=" << fx_shadows
        << "\nfx_glow=" << fx_glow << "\nfx_bloom=" << fx_bloom << "\nfx_grade=" << fx_grade << "\nfx_vignette=" << fx_vignette
        << "\nfx_sharpen=" << fx_sharpen << "\nfx_particles=" << fx_particles << "\nfx_skills=" << fx_skills << "\nfx_style=" << fx_style << "\nfx_own_pictures=" << (fx_own_pictures ? 1 : 0) << '\n';
    out << "# ---- skins / resource packs\nresource_pack=" << resource_pack << "\nshow_other_skins=" << show_other_skins
        << "\nforce_own_skins=" << force_own_skins << "\nserver_skins_only=" << server_skins_only
        << "\nskin_see_groups=" << int(skin_see_groups) << "\nskin_force_groups=" << int(skin_force_groups) << '\n';
    for (const auto& n : skin_nicks) out << "skin_nick=" << n << '\n';
    out << "# ---- sound (0-100)\nvol_master=" << vol_master << "\nvol_music=" << vol_music << "\nvol_effects=" << vol_effects
        << "\nvol_ui=" << vol_ui << "\nvol_ambient=" << vol_ambient << "\nvol_voice=" << vol_voice << "\nvol_champion=" << vol_champion << '\n';
    out << "# ---- friends, servers, setups, champions, builds, custom champions\n";
    for (const auto& f : friends) out << "friend=" << f.server << '|' << f.name << '\n';     // [U-182]
    for (const auto& l : logins) out << "login=" << l.server << '|' << l.name << '|' << l.key << '\n';  // [U-103] (a key, never a password)
    for (const auto& s : servers) out << "server=" << s.name << '|' << s.address << '|' << s.password << '|' << int(s.skin_mode) << '\n';
    for (const auto& s : setups) {
        out << "setup=" << s.name << '|' << int(s.loadout.keystone) << '|' << int(s.loadout.tree);
        for (auto n : s.loadout.nodes) out << '|' << int(n);
        for (auto r : s.loadout.runes) out << '|' << int(r);
        out << '\n';
    }
    for (std::size_t i = 0; i < setups.size(); ++i) {  // [U-318][U-319][U-323][U-324]
        const SavedSetup& s = setups[i];
        for (const auto& page : s.pages) {
            if (!page.era) continue;
            out << "setup_page=" << i << '|' << int(page.era);
            auto emit = [&](const auto& values) { for (auto value : values) out << '|' << int(value); };
            if (page.era == 1) {
                emit(page.stones);
                emit(page.ranks);
            } else {
                out << '|' << int(page.primary) << '|' << int(page.secondary);
                emit(page.major);
                emit(page.minor);
                emit(page.shards);
            }
            out << '\n';
        }
        out << "setup_runes=" << i;
        for (const auto& sec : s.loadout.classic)
            for (auto n : sec) out << '|' << int(n);
        for (auto q : s.loadout.quints) out << '|' << int(q);
        out << "\nsetup_mast=" << i;
        for (auto r : s.loadout.masteries) out << '|' << int(r);
        out << '\n';
        for (const BuildStep& st : s.build) {
            std::string t = st.text;
            for (char& c : t)
                if (c == '|' || c == '\n' || c == '\r') c = '/';
            out << "setup_build=" << i << '|' << st.item << '|' << t << '\n';
        }
        if (!s.champs.empty()) {  // [U-432]
            out << "setup_champs=" << i;
            for (const auto& c : s.champs) out << '|' << c;
            out << '\n';
        }
        if (s.auto_buy) out << "setup_autobuy=" << i << "|1\n";  // [U-620]
        out << "setup_level=" << i << '|' << s.level_mode;
        for (auto n : s.level_prio) out << '|' << int(n);
        for (auto n : s.level_exact) out << '|' << int(n);
        out << '\n';
    }
    for (const auto& c : champs)
        out << "champ=" << c.champ << '|' << c.setup << '|' << c.q << '|' << c.f << '|' << c.g << '|' << c.favourite << '|' << c.skin << '|' << int(c.skin_force) << '\n';
    for (const auto& c : champs)  // [U-680] [fin-aspects]
        if (c.aspects >= 0) out << "champ_aspects=" << c.champ << '|' << c.aspects << '\n';
    for (const auto& bd : builds) {
        out << "build=" << bd.name << '|' << bd.champ;
        for (auto i : bd.items) out << '|' << i;
        out << '\n';
    }
    for (const auto& c : custom_champions) out << "custom_champion=" << c << '\n';
    for (const auto& g : game_loadouts) out << "game_loadout=" << g << '\n';  // [U-700]
}

}  // namespace em
