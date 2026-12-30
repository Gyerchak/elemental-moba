#pragma once
#include <algorithm>
// [U-99][U-158][U-162][U-163][U-201][U-207][U-208] Everything the player can set, saved as plain text
// `settings.cfg` (key=value, one item per line) next to where the game is started.
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "client/hand_gestures.hpp"
#include "client/sound_keys.hpp"
#include "core/abilities.hpp"
#include "game/ai/bot_level.hpp"  // [U-752]
#include "game/loadout/loadout.hpp"
#include "net/loading.hpp"

namespace em {

// ---------------------------------------------------------------- [U-706] every angle of a camera
// One per camera mode (0 classic, 1 the map turns, 2 behind the champion, 3 first person) in Options; the director has its own.
struct CamTune {
    int pitch = 51;                    // degrees down from level: classic / turning = the camera's angle; behind / first person = where the look starts
    int pitch_lo = -11, pitch_hi = 63;  // behind / first person: how far the mouse may look up (below 0) and down
    int yaw = 0;                       // degrees: turning = where it looks first (0 = to the other base); director = around what it watches
    int dist = 100;                    // % of the usual distance (turning, behind, the director's orbit)
    int zoom_near = 280, zoom_far = 35;  // % : the wheel's closest / farthest (classic: pixels per unit × 100, its farthest is zoom_out_max)
    int height = 100;                  // % of the usual height: behind = the shoulder, first person = the eyes
    int look_h = 0;                    // turning / orbit: the point looked at, units above the ground
    int fov = 51;                      // degrees: the view's height (classic has no perspective)
    int smooth = 0;                    // following: 0 = at once … 100 = slowest
    int shoulder = -46;                // behind: the camera this far right of the champion (units; below 0 = left of it)
    int pitch_tenths = 0;            // fractional part for the classic camera only
    [[nodiscard]] bool operator==(const CamTune&) const = default;
};
[[nodiscard]] CamTune cam_tune_default(int mode);
// The limits (Options, the director, a hand-edited settings.cfg) and where each one shows: a bit per camera — bits 0 … 3 the
// player's modes, bits 4 … 6 the director's orbit, behind and eyes cameras (cam_bit)
struct CamField {
    const char* label;
    int CamTune::*m;
    int lo, hi;
    std::uint8_t cams;
};
inline constexpr CamField kCamFields[] = {
    {"Angle (degrees down)", &CamTune::pitch, 20, 89, 0b0010011},
    {"Fine angle (tenths of a degree)", &CamTune::pitch_tenths, 0, 9, 0b0000001},
    {"Look starts at (degrees down)", &CamTune::pitch, -40, 80, 0b0001100},
    {"Angle (degrees down)", &CamTune::pitch, -40, 80, 0b1100000},
    {"Mouse look: highest (degrees)", &CamTune::pitch_lo, -60, 30, 0b0001100},
    {"Mouse look: lowest (degrees)", &CamTune::pitch_hi, 10, 89, 0b0001100},
    {"Direction (degrees)", &CamTune::yaw, -180, 180, 0b1110010},
    {"Distance %", &CamTune::dist, 30, 300, 0b0110110},
    {"Closest zoom %", &CamTune::zoom_near, 100, 400, 0b0000111},
    {"Farthest zoom %", &CamTune::zoom_far, 10, 100, 0b0000110},
    {"Height %", &CamTune::height, 40, 250, 0b1101100},
    {"Looks at a point this high (units)", &CamTune::look_h, 0, 400, 0b0010010},
    {"Field of view (degrees)", &CamTune::fov, 25, 110, 0b1111110},
    {"Follow smoothness", &CamTune::smooth, 0, 100, 0b1111111},
    {"Camera to the side (units; below 0 = left)", &CamTune::shoulder, -200, 200, 0b0100100},
};
// the bit of the player's camera mode 0 … 3, or of the director's camera 1 … 3 (orbit, behind, eyes)
[[nodiscard]] constexpr std::uint8_t cam_bit(int mode, bool director) { return std::uint8_t(1 << (director ? mode + 3 : mode)); }
void clamp_cam_tune(CamTune& t, std::uint8_t bit);  // every field that shows there, inside its limits

// ---------------------------------------------------------------- key bindings [U-165]
enum class Action : std::uint8_t {
    Q, W, E, R, T, Y, F, G,        // skills (Ctrl + key = learn / rank up); F / G = the specials (keys G / H) [U-289]
    Stop, Stance, Recall, Portal, Shop, Score,
    CamLock, CenterSelf,
    AttackMoveChamp,   // [U-148] A: attack-move, closest champion only — fires at the cursor at once ([U-765] League-like style: A + click)
    AttackMoveAny,     // [U-148] D: attack-move, anything ([U-765] League-like style: as A)
    ChampsOnly,        // [U-162] X (hold): right click and targeted skills pick champions only
    ToggleAutoAttack,  // [U-158] H
    Chat,
    ExpandStats,       // [U-238] C: all statistics of me and the selected unit
    CancelCast,        // [U-265] Z: cancel the cast / channel
    AttackRange,       // [U-289] ` (hold): my autoattack range circle; Ctrl + ` = always on / off
    QuickCastAll,      // [U-447] N: "quick cast all" on / off
    Item1, Item2, Item3, Item4, Item5, Item6, Item7, Item8, Item9,  // [U-322] 1 = the special slot
    PushToTalk,        // [X-23] K: voice chat while held (near, or the shared channel)
    TeamRadio,         // [U-553] L: the team radio while held
    // [U-571] the practice tool (with Ctrl + Shift, except the sizes) and [U-584] watching: every key in Options
    PracticeNoCooldowns, PracticeGold, PracticeLevel, PracticeDevView, PracticeSaveSizes, PracticeResetSizes, PracticeSmaller, PracticeBigger,
    WatchVision, WatchSlower, WatchFaster, WatchPause, Director, RecordVideo,
    WatchReset, WatchBack, WatchForward, WatchFollow, WatchPanels,  // [U-584] camera back to normal, ±10 s, follow the next champion, panels
    CastQueue,         // [U-580] , : skill queueing on / off
    CastRangeMode,     // [U-581] . : out of range = cast at the farthest point / walk into range first
    CourierDeliver, CourierHome, CourierBurst,  // [U-657] Dota-like courier: M bring the stash, ; go home, ' burst of speed
    EmoteWheel,        // [U-414][U-333] held + right click (drag): the emote wheel (Left Ctrl)
    WaypointQueue,     // [U-333] held + right click: one more point of the planned way (Left Shift)
    TalentTree,        // [U-732] F: the talent tree opens (pick a talent), again = closes
    AttackMoveChampsHold,  // [U-765] ` (hold): the League-like attack-move (A + click) picks champions only (and the range circle shows)
    AttackNearest,     // [U-771] the phone's and the gamepad's attack button: the nearest enemy in range, champions first (no key by default)
    TargetLock,        // [U-771] lock on the nearest enemy champion: skills and the attack button take it while it is seen (no key by default)
    KiteNearest,       // closest visible enemy already in attack range, independent of lock and champion priority
    Count
};
inline constexpr int kActions = int(Action::Count);
[[nodiscard]] const char* action_name(Action a);
// [U-704][U-705] what a hand gesture or a sound does: an action (as its key does, < kActions), or one of these. "There" = the way the hand
// points / swipes (the champion's facing for the others); the pings are at my champion.
inline constexpr std::uint8_t kDoAttackThere = 200, kDoMoveThere = 201, kDoPingWay = 202, kDoPingDanger = 203, kDoPingAssist = 204, kDoNothing = 255;
[[nodiscard]] const char* do_name(std::uint8_t d);  // (to translate) "Skill Q", "Attack-move where I point", "nothing" …
[[nodiscard]] const char* do_id(std::uint8_t d);    // in settings.cfg: an action's id, "attack_there" …, "none"
[[nodiscard]] std::uint8_t do_from_id(const std::string& id, std::uint8_t fallback);
[[nodiscard]] std::uint8_t do_next(std::uint8_t d, int step);  // the next choice in Options (a click), step −1 = the one before

// ---------------------------------------------------------------- [U-771] gamepad buttons per action (Options → Controls → Gamepad)
// A chord: an SDL gamepad button (0 … SDL_GAMEPAD_BUTTON_COUNT − 1) or a trigger (kPadLT, kPadRT), + kPadWithLB = with LB held.
// LB is the layer: alone it does nothing; LB + the button of a skill (when no action has that chord) = level the skill up.
inline constexpr std::uint8_t kPadLT = 60, kPadRT = 61, kPadWithLB = 0x40, kPadNone = 0xFF;
[[nodiscard]] std::string pad_chord_label(std::uint8_t chord);  // "LB + D-pad up" (Xbox names; not translated: button names)
[[nodiscard]] std::string pad_chord_id(std::uint8_t chord);     // in settings.cfg: "leftshoulder+dpup", "righttrigger", "none"
[[nodiscard]] std::uint8_t pad_chord_from_id(const std::string& id, std::uint8_t fallback);

// ---------------------------------------------------------------- saved things
struct BuildStep {      // [U-323] one step of the build creator: an item + a short text ("why / when")
    std::int16_t item = -1;
    std::string text;
};
inline constexpr int kMaxBuildSteps = 12;
struct SavedSetup {     // [U-178] everything prepared before a game: runes, masteries, keystone, build, levelling
    std::string name;
    Loadout loadout;
    std::array<LeaguePage,3> pages{};  // classic, 9.22 and modern saved independently
    std::vector<BuildStep> build;  // [U-323] in buying order (≤ kMaxBuildSteps)
    // [U-324] auto-levelling: 0 = priority list (the ultimate whenever allowed, then these skills), 1 = exact order
    int level_mode = 0;
    std::array<std::int8_t, 6> level_prio{1, 2, 3, 4, 5, 6};  // Slot values Q W E R T Y, most wanted first
    std::array<std::int8_t, 18> level_exact{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};  // Slot per level-up
    bool auto_buy = false;            // [U-620] buy the next item of THIS build when I stand in the shop (was one switch for all)
    std::vector<std::string> champs;  // [U-432] the champions this setup is for: picked FIRST for them in champion select
};
struct ChampPrefs {     // [U-178][U-180] per champion (by name, so the roster order can change)
    std::string champ;
    int setup = -1;     // last full setup used (index into setups), −1 = none
    int q = -1, f = -1, g = -1;
    bool favourite = false;
    std::string skin;   // skin folder name in the resource pack ("" = base)
    std::int8_t skin_force = 0;  // [fin-ui][U-98] my skin of this champion on others: 0 by the groups, 1 always, 2 never
    std::int16_t aspects = -1;   // [U-680] [fin-aspects] its picked aspects (bit per place); −1 = never chosen: the suggested pair
};
struct ServerEntry {    // [U-212] Minecraft-like server list
    std::string name, address;  // address = host:port
    std::string password;       // [U-374] remembered
    std::uint8_t skin_mode = 0; // [fin-ui][U-98] skins on this server: 0 my settings, 1 players' skins as sent, 2 my skins on everybody, 3 server-native only
};
struct Friend {         // [U-182] a friend on one server (server = the address I joined, "host:port"; "*" = on every server)
    std::string server, name;
};
struct SavedLogin {     // [U-103] "remember me" on a registration server: the login key (accounts.hpp) — never the password
    std::string server, name, key;
};
struct Build {          // [U-220] own item builds
    std::string name;
    std::string champ;  // "" = any champion
    std::array<std::int16_t, 8> items{-1, -1, -1, -1, -1, -1, -1, -1};
};

enum class WindowMode : std::uint8_t { Fullscreen, Borderless, Windowed };

struct Settings {
    // ---- player
    std::string name = "Player";
    // [U-592] who I am on servers: a random number made once on this computer and kept here (never shown). Nickname + this
    // number = my rating and my champion when I reconnect; another computer with my nickname is a guest.
    std::uint64_t player_secret = 0;
    std::string version = "official-0.1";  // [U-95]
    // ---- language [U-239]
    std::string language = "en";           // text
    bool voice_follows_text = true;        // voices in the same language as the text …
    std::string voice_language = "en";     // … or this one
    // ---- controls
    bool quick_cast_all = false;           // [U-163] LoL "quick cast all"
    std::array<bool, kSkillSlots> quick_cast{};  // [U-163] per ability slot P…G
    bool cast_queue = true;                // [U-580] a skill pressed during a cast goes right after it (League)
    bool cast_walk_in = false;             // [U-581] a skill aimed out of range: false = cast at the farthest point that way, true = walk into range first
    // [U-654] the same per key (P…G) and for the item keys: 0 = as the switch above, 1 = always at the farthest point, 2 = always walk into range
    std::array<int, kSkillSlots> cast_range{};
    int cast_range_items = 0;
    bool auto_level = false;               // [U-324] spend skill points by my setup's levelling order
    bool auto_attack = true;               // [U-158] idle champion hits enemies in range
    bool pick_by_picture = true;           // [U-616] autoattacks / targeted skills: a click on the unit's picture picks it too (not only its hitbox)
    bool champs_only_toggle = true;        // X: true = press to switch on / off (default since U-289), false = hold
    bool show_attack_range = false;        // [U-289] Ctrl + ` : the autoattack range circle always on
    int companion = 0;
    int ruleset = 0;                       // [U-416] practice / hosting: 0 Elemental, 1 LoL-like, 2 Dota-like, 3 Smite-like [U-614]
    int map = 0;                           // [U-420] practice / hosting: index in maps()
    bool show_other_emotes = true;         // [U-414] show other players' own emotes (pictures + sounds)
    std::vector<std::string> own_emotes;   // [U-414] my own emotes in the wheel (folders in custom_emotes/), max 4                     // [U-407] CompanionKind of my travel animal (recall)
    bool attack_move_cursor = false;       // [U-303] attack-move picks the enemy nearest the CURSOR (false = nearest me) ([U-765] the classic style)
    // ---- [U-765] autoattacks: attack-move 0 League-like (A + click: the enemy nearest the cursor, none there: the nearest to me; the held
    // key: champions only), 1 classic [U-148] (A champions only, D anything, at once); a move clicked during the windup 0 cancels the swing
    // (League-like, no cost), 1 waits for the hit (finish the swing); the small attack-timer bar under my health bar; the last-hit marker
    // (only where the server allows it)
    int attack_move_style = 0;  // 2 = click, nearest to player. 3 = instant in-range attack.
    bool attack_move_hint = true;
    [[nodiscard]] bool kite_layout() const;
    [[nodiscard]] bool kite_keys_free() const;
    void set_kite_layout(bool enabled);
    int swing_move = 0;
    bool attack_timer_bar = true;
    bool last_hit_marker = false;
    bool load_pauses = true;
    int load_pause_mode = 0, pause_mode = 1;
    int surrender_pct = 100, surrender_enemy_yes = 1;
    bool host_moderation = false;
    int replay_max_count = 0, replay_max_hours = 0;
    int load_max_s = net::kLoadMaxS;
    int load_min_s = net::kLoadMinS;  // [U-786] when starting a local server
    int bot_level = int(kDefaultBotLevel);  // [U-752] the level the lobby's "All bots" set last (practice games start with it)
    // [U-765] the hit feel of my autoattacks (client only; all off = as before): hit-stop (the two bodies hold still), a flash on the
    // target (strength %), a stronger hit sound (volume %), the target leaning back (degrees)
    bool hit_stop = false, hit_flash = false, hit_sound = false, hit_lean = false;
    int hit_stop_ms = 60, hit_flash_pct = 60, hit_flash_ms = 120, hit_sound_vol = 80, hit_lean_deg = 12, hit_lean_ms = 160;
    bool system_cursor = false;            // [U-727] the system's mouse cursor instead of ours (the Equalist glove, client/cursor.hpp)
    bool both_buttons_center = true;       // [U-164] left + right click together = camera on me
    // The active bindings stay in keys so HUD prompts, held keys and casts agree.
    std::array<SDL_Scancode, kActions> keys{}, other_keys{};
    bool wasd = false;
    struct Movement {
        std::array<SDL_Scancode, 4> key{SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D};
        bool rotate = false, right_skill = true, left_attack = true, finish_swing = true;
        int look_ahead = 20;
        int pad_dead = 22, touch_dead = 16, aim_speed = 100, priority = 0;
        bool eight_way = false, dash_move = false;
    } movement;
    void use_wasd(bool enable);
    void bind_key(int index, SDL_Scancode key);
    // ---- [U-771] gamepads (SDL gamepads, any platform): on = a connected pad plays (the left stick moves, the right stick aims) and
    // moves through the menus; each action's chord (kPadNone = none)
    bool pad_on = true;
    std::array<std::uint8_t, kActions> pad{};
    // ---- [U-771] touch: the layer in a match (0 auto = on phones, on a PC once a finger touches the screen; 1 on; 2 off), how it
    // moves (0 a joystick under the left thumb, 1 tap to move) and the menus' phone layout (big buttons; on by default on phones)
    int touch_controls = 0, touch_move = 0;
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    bool phone_layout = true;
#else
    bool phone_layout = false;
#endif
    // ---- window [U-207]
    WindowMode window = WindowMode::Fullscreen;  // true fullscreen by default
    bool confine_mouse = true;             // the mouse can't leave the game window (off = two screens / windowed)
    bool vsync = true;
    bool stable_frames = true;  // [U-790] use the display rate when no manual limit is set
    bool show_perf = true;   // [U-488] ping + FPS on screen
    int fps_limit = 0;       // [U-488] 0 = no manual limit
    // [U-771] the size of everything drawn (menus, the HUD, the world's labels), %: 0 = by the screen (phones: its pixel density;
    // PC: 100), 150 = TV / large. The 3D world is drawn at the same logical size (bigger pixels: cheaper on phones and TVs)
    int ui_scale = 0;
    // ---- graphics [U-198][U-204][U-208]
    bool dev_mode = false;                 // developer view: top-down, full hitboxes, no textures
    int hitbox_opacity = 10;               // [U-176] game view: hitbox = grey shadow, this % opacity
    bool smooth_fog = true;                // [U-204] soft fog edges (off in dev mode)
    bool damage_numbers = true;            // [U-192]
    int mix_labels = 1;                    // [U-723] the labels of skills that met (group bending): 0 off, 1 small (a mark and the name), 2 on (the whole line)
    bool cc_timers = true;                 // [U-193]
    bool show_paths = true;                // [U-203] my path + allies' paths
    bool show_rewards = true;              // [U-159] "+21g +60xp" on kills
    bool show_names = true;
    bool colourblind = false;
    bool minimap = true;
    bool show_chat = true;
    bool chat_system = false;              // [U-737] the lobby chat shows the server's system messages (its switch; a server's own view shows them)
    bool tree_models = true;               // [U-202]
    // [U-502] QUALITY = resolution only: Highest = the originals, the others are scaled-down versions (world image + model textures)
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    int render_quality = 1;                // [U-771] phones: Medium (a small screen, a slower GPU, the battery)
#else
    int render_quality = 3;                // 0 Low 33 %, 1 Medium 50 %, 2 High 75 %, 3 Highest 100 %
#endif
    // [U-502] EFFECTS are separate: a preset, or each one by hand
    int fx_preset = 3;                     // 0 None, 1 Low, 2 Medium, 3 High, 4 Custom
    bool fx_shadows = true, fx_glow = true, fx_bloom = true, fx_grade = true, fx_vignette = true, fx_sharpen = true;
    int fx_particles = 0;                  // 0 off, 1 low, 2 medium, 3 high
    int fx_skills = 3;                     // [U-523] skill look: 0 flat, 1 core, 2 + glow, 3 full, [U-556] 4 best
    int fx_style = 0;                      // 0 pack default, 1 drawn, 2 soft, 3 animated surfaces
    bool show_hitboxes_real = false;       // [U-556] a thin line of the real hitbox under the Realistic look
    bool fx_own_pictures = true;           // [U-521] pictures and sounds of own champions' skills
    // [U-550][U-552] camera and arrows
    int camera_mode = 0;                   // 0 classic, 1 a map that turns, 2 behind the champion (like Smite), 3 first person
    bool arrow_move = false;               // arrows move the champion (with the turning cameras always)
    bool turn_map = true;                  // turning turns the map (the camera), not only my base directions
    int mouse_look = 100, turn_speed = 120;  // % ; degrees per second with the arrows
    // [U-690] (sec-smite) the Smite-like mouse control (the server's Mech::MouseAttack; client/smite_input.cpp): left click autoattacks
    // where I aim (with the cross of the cameras behind / first person, or the cursor with smite_flat_aim). Off: as before.
    bool smite_click_attack = false;
    int smite_aim_assist = 1;      // 0 off, 1 soft, 2 strong
    bool smite_hold_attack = true; // holding the button keeps attacking
    bool smite_flat_aim = false;   // also in the classic / turning cameras (the cursor aims)
    // [U-584] the wheel zoom glides (0 = at once … 100 = slowest), playing and watching apart; how far a player may zoom out
    int zoom_smooth = 40, watch_zoom_smooth = 70;
    int zoom_out_max = 8;                  // the farthest view in a normal game, × the closest normal one (8 = as before)
    std::array<CamTune, 4> cam_tune{cam_tune_default(0), cam_tune_default(1), cam_tune_default(2), cam_tune_default(3)};  // [U-706] per camera mode
    // [U-551] control by small movements of the face: off by default; while off the tracking program does not even start
    bool face_on = false, face_move = true, face_mouth_stop = true, face_eyes_reset = true, face_slide_turn = true, face_mirror = true;
    int face_up = 8, face_down = 8, face_left = 10, face_right = 10;  // how many degrees from the base position count
    int face_slide = 25, face_mouth = 40, face_camera = 0;
    std::string face_camera_name;  // [U-635] the camera picked by its name (indices differ between programs); empty = face_camera
    bool face_indicator = true;    // [U-635] a small sign in the match: the arrows the face holds, "face lost"
    // [U-567] the hands (with the face: on by default when the face is on): up = skill keys Q W E R T (left) and A D F G B (right),
    // flat = level up Q … T (left) and items 1 … 5 (right); fold one finger, thumb first. [U-568] gestures: only bending moves, levels by itself
    bool hands_on = true, hands_swap = false;
    // [U-704] what the hands do: 0 fold a finger = a key (U-567), 1 gestures (each one set below), 2 bending moves only (U-568);
    // the hands shown in the match next to the face (face_indicator shows the face)
    int hands_mode = 1;
    bool hands_indicator = true;
    std::array<std::uint8_t, kGestures> gesture_do = {
        std::uint8_t(Action::Q), std::uint8_t(Action::W), std::uint8_t(Action::E), std::uint8_t(Action::R),  // pinch / fist, left / right
        std::uint8_t(Action::Stop), kDoAttackThere, kDoPingWay, kDoPingDanger,                                // palm, point, thumbs
        std::uint8_t(Action::F), std::uint8_t(Action::G), std::uint8_t(Action::T), std::uint8_t(Action::Y),  // swipes left right up down
        std::uint8_t(Action::Item1), std::uint8_t(Action::Recall)};                                          // both fists, hands together
    // [U-705] control by the voice (off by default: the microphone opens only while it is on)
    bool voice_keys_on = false;
    std::string voice_keys_device;  // the microphone by its name; empty = the system's default
    int voice_keys_gate = 70;       // sensitivity %: higher = quieter sounds count (70: tested best in noise, no false presses)
    std::array<std::uint8_t, kSounds> voice_keys_do = {
        std::uint8_t(Action::Q), std::uint8_t(Action::W), std::uint8_t(Action::E), std::uint8_t(Action::R), std::uint8_t(Action::T), std::uint8_t(Action::Y),
        std::uint8_t(Action::AttackMoveChamp), std::uint8_t(Action::AttackMoveAny), std::uint8_t(Action::F), std::uint8_t(Action::G)};  // a e o u i y, z s ż m
    std::string voice_keys_cal;     // the player's own sounds (SoundRecognizer::save_cal)
    std::string hands_python;  // empty = found by itself             // sideways % of the face's width; how open the mouth is; which camera
    bool eyes_first = true, eyes_third = false;                        // [U-555] skills go where my eyes look
    [[nodiscard]] bool aim_eyes(int mode) const { return face_on && (mode == 3 ? eyes_first : mode == 2 ? eyes_third : false); }
    bool predict_move = true;              // [X-02] my champion moves at once, the server corrects it
    bool voice_on = true;                  // [X-23] voice chat: hear the others
    int voice_mic = 1;                     // [U-553] my microphone: 0 off, 1 push to talk, 2 always on (it listens for speech), 3 when the camera sees me speaking
    int voice_volume = 100;                // all voices, %
    int voice_rvc = 0;                     // 0 original, 1 by kit, 2 GPU RVC, 3 built-in
    int voice_preset = 0;                  // 0 stone, 1 ember, 2 gale, 3 tide
    int voice_rvc_slot = 0;                // local model ID, independent of catalog order
    int voice_rvc_pitch = 0;               // semitones
    std::vector<std::pair<std::string, int>> voice_rvc_pins;  // exact scope/id -> local slot
    [[nodiscard]] int voice_rvc_pin(std::string_view key) const;  // -1 when unassigned
    void set_voice_rvc_pin(std::string_view key, int slot);       // -1 removes the assignment
    bool voice_beeps = true;               // the radio's sound at the start and the end
    std::vector<std::string> voice_muted, text_muted;  // [U-553] players I do not hear / whose chat I do not see (by name)
    std::vector<std::pair<std::string, int>> voice_gain;  // each player's own volume, %
    [[nodiscard]] bool muted_voice(const std::string& n) const { return std::ranges::find(voice_muted, n) != voice_muted.end(); }
    [[nodiscard]] bool muted_text(const std::string& n) const { return std::ranges::find(text_muted, n) != text_muted.end(); }
    [[nodiscard]] int gain_of(const std::string& n) const {
        for (const auto& [k, v] : voice_gain)
            if (k == n) return v;
        return 100;
    }
    int map_side = 0;                      // [U-532] my base at the bottom: 0 as the map says, 1 always, 2 never
    std::string host_bind, host_public;    // [U-537] Host a match / server: the address to listen on, the address shown to others
    void apply_fx_preset(int preset) {
        fx_preset = preset;
        fx_shadows = preset >= 1;
        fx_glow = fx_grade = preset >= 2;
        fx_bloom = fx_vignette = fx_sharpen = preset >= 3;
        fx_particles = 0;  // [U-557] the shiny particles around magic: off in every preset; only by hand in Effects
        fx_skills = preset;  // [U-556] 4 = Realistic
    }
    // ---- skins / resource packs [U-97][U-98][U-197]
    std::string resource_pack = "default";
    bool show_other_skins = true;          // [U-98] default ON
    bool force_own_skins = false;          // [U-98] default OFF
    bool server_skins_only = false;        // [U-98] default OFF
    // [fin-ui][U-98] groups: bits 1 allies, 2 enemies, 4 the listed nicknames (they count before their team)
    std::uint8_t skin_see_groups = 7;      // whose skins (as they sent them) I see, with show_other_skins on
    std::uint8_t skin_force_groups = 3;    // on whom my selected skin of that champion is forced, with force_own_skins on
    std::vector<std::string> skin_nicks;   // the listed nicknames
    std::string connected_to;              // (not saved) the address of the server I am in: picks its ServerEntry::skin_mode
    enum class SkinWho { Own, Ally, Enemy };
    [[nodiscard]] std::uint8_t server_skin_mode() const;
    [[nodiscard]] bool skins_wanted() const;  // does the server send me the others' skins at all
    // 0 = the server-native look, 1 = the skin the player sent, 2 = my own selected skin of that champion
    [[nodiscard]] int skin_policy(SkinWho who, std::string_view nick, std::string_view champ) const;
    // ---- sound [U-201]
    int vol_master = 80, vol_music = 40, vol_effects = 80, vol_ui = 60, vol_ambient = 50, vol_voice = 80, vol_champion = 100;
    // ---- lists
    std::vector<Friend> friends;           // [U-182] per server
    std::vector<SavedLogin> logins;        // [U-103]
    [[nodiscard]] std::vector<std::string> friends_on(std::string_view server) const {  // [U-182] my friends on that server
        std::vector<std::string> v;
        for (const Friend& f : friends)
            if ((f.server == server || f.server == "*") && std::ranges::find(v, f.name) == v.end()) v.push_back(f.name);
        return v;
    }
    [[nodiscard]] const SavedLogin* login_for(std::string_view server, std::string_view nick) const {  // [U-103]
        for (const SavedLogin& l : logins)
            if (l.server == server && l.name == nick) return &l;
        return nullptr;
    }
    std::vector<ServerEntry> servers;      // [U-212]
    std::vector<SavedSetup> setups;        // [U-178]
    std::vector<ChampPrefs> champs;        // [U-178][U-180]
    std::vector<Build> builds;             // [U-220]
    std::vector<std::string> custom_champions;  // [U-210] enabled custom champion files
    std::vector<std::string> game_loadouts;     // [U-700] my own game loadouts (match/pipeline.hpp game_loadout_line)

    Settings();
    void default_keys();
    [[nodiscard]] const char* key_name(Action a) const { return SDL_GetScancodeName(keys[std::size_t(a)]); }
    void default_pad();  // [U-771]
    bool load(const std::string& path = "settings.cfg");
    void save(const std::string& path = "settings.cfg") const;
    bool hold_saves = false;  // [U-508] a test run (--autotest / --quality / --effects) never writes the player's settings
    [[nodiscard]] bool quick(int slot) const { return quick_cast_all || (slot >= 0 && slot < kSkillSlots && quick_cast[std::size_t(slot)]); }
    [[nodiscard]] bool walk_in(int slot) const {  // [U-654] does this key walk into range first? (slot −1 = the item keys)
        const int m = slot < 0 ? cast_range_items : slot < kSkillSlots ? cast_range[std::size_t(slot)] : 0;
        return m == 2 || (m == 0 && cast_walk_in);
    }
    ChampPrefs& prefs(std::string_view champ);  // creates the entry if missing
    [[nodiscard]] bool tilted() const { return !dev_mode; }
};

}  // namespace em
