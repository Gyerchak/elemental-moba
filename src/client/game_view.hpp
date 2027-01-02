#pragma once
#include <cstdio>
// [U-03][X-17][X-25] In-match view: map, fog + night darkness + light, units with body hitboxes,
// fluid skills with exact edges, skill indicators, sense waves, HUD, shop, scoreboard, minimap.
#include <SDL3/SDL.h>

#include <array>
#include <map>
#include <tuple>
#include <cstdint>
#include <optional>
#include <future>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

#include "render3d/motion_library.hpp"
#include "render3d/gait.hpp"
#include "client/cursor.hpp"
#include "client/map_frame.hpp"
#include "client/unit_scale.hpp"
#include "client/draw.hpp"
#include "client/modifiers.hpp"
#include "client/postfx.hpp"
#include "client/item_browser.hpp"
#include "client/face_track.hpp"
#include "client/voice_link.hpp"
#include "client/net_client.hpp"
#include "client/own_emotes.hpp"
#include "client/anim.hpp"
#include "client/motion_events.hpp"
#include "game/attack_pose.hpp"
#include "client/audio.hpp"
#include "client/resources.hpp"
#include "client/settings.hpp"
#include "core/world_clock.hpp"
#include "client/fog_vision.hpp"
#include "map/places.hpp"
#include "render3d/renderer.hpp"

namespace em {

// [U-755] a team's colour and name without a match view (the post-game screen of a history record has none); GameView::team_colour is the first
[[nodiscard]] gfx::Rgba team_colour_for(int team, bool colourblind);
[[nodiscard]] std::string team_display_name(int team);  // "Fire Nation", "Earth Nation", "Team 3" … (the Team value, as FinalRow / the roster hold it)

class GameView {
public:
    GameView(SDL_Renderer* r, Settings& s, Resources& res, Audio& audio);
    ~GameView();
    void reset();
    void release_controls(NetClient* net);  // [U-771] menu, lost focus or new match (nullptr): discard held touch and pad input
    void handle_event(const SDL_Event& e, NetClient& net);
    // [U-333] a key went down / up (every screen: a key let go in a menu never stays held); UNKNOWN = all let go (focus lost)
    void note_key(SDL_Scancode k, bool down) {
        if (k == SDL_SCANCODE_UNKNOWN) keys_down_.fill(false);
        else if (k > SDL_SCANCODE_UNKNOWN && k < SDL_SCANCODE_COUNT) keys_down_[std::size_t(k)] = down;
    }
    void frame(NetClient& net, double now_s, gfx::Ui& ui);
    // [U-721] everything the match shows, read behind the one loading screen (App::loading) a slice a frame: the 3D models (worker
    // threads, then the GPU), the ground, the sounds, the map's first paint. 0 … 1 (never back); preloaded() = all of it is here
    float preload(NetClient& net, double now_s);
    [[nodiscard]] bool preloaded() const { return first_paint_; }
    void record_frame(double now_s);      // [U-549]
    int auto_shot();                      // [final-look] (a test: EM_SHOT_ON_AUTO=n: 0 … 3 = save a picture now: the n-th autoattack of my champion just left, then 1 … 3 frames later; else -1)
    void test_turn(float deg);            // [U-663] (a test: EM_CAM_YAW_STEP with --shots N: the turning camera turns after each picture)
    [[nodiscard]] const r3d::Renderer* renderer3d() const { return r3d_.get(); }  // [fin-world] [U-683] (a test: EM_FRAME_STATS shows its triangles)
    FaceTrack& face() { return face_; }   // [U-551]
    SoundKeys& voice_keys() { return voice_keys_; }  // [U-705]
    bool replay_restart = false;          // [U-549] a replay goes backwards: it starts again and runs to the moment
    std::int64_t replay_total_ms = 0;
    void read_report_markers(const std::string& replay);
    std::vector<std::pair<double, std::string>> report_markers;
    std::size_t report_index = 0;
    bool leave = false;
    bool wants_menu = false;  // Esc pressed: the app opens the in-game menu [U-207]
    bool menu_open = false;   // [U-771] the in-game menu is open (the app says so each frame): the sticks do nothing in the match
    [[nodiscard]] bool touch_on() const;  // [U-771] the touch layer plays (Options → Controls → Touch; client/touch_input.cpp)
    // [U-745] I type now (the chat, or a text field of the match: the shop's search): keys type, they do not cast or move
    [[nodiscard]] bool wants_text() const { return chat_open_ || (ui_ && ui_->focus >= 0); }
    [[nodiscard]] CursorLook cursor_look(const NetClient& net) const;  // [U-727] what a click on the world would do now
    // [U-636] the setup made in champion select for this match (build / levelling / auto-buy) and the champion it is for (−1: none)
    SavedSetup match_setup;
    int match_setup_champ = -1;
    // [U-548][U-647] a champion on the lobby's stage (its 3D model, big, animated, loaded in the background); returns its box on the screen.
    // [U-743] turn: the model turned about its up axis (radians, 0 = facing the camera); tilt: how far the camera looks down (radians)
    SDL_FRect draw_lobby_model(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, double now_s, std::uint8_t shade,
                               std::string_view anim = {}, double anim_at = 0, float turn = 0, float tilt = 0.2f);
    void draw_icon(int champ, float x, float y, float size, bool dim);  // champion icon (lobby, HUD, portraits)
    const std::vector<std::string>& lobby_takes(int champ, const std::string& skin);
    void preload_lobby_model(int champ, const std::string& skin, double now_s);  // [U-669] the stage model read in the background (a hovered champion)
    // [U-586] a player's loadout as a card (icons, what it gives, what the keystone does); compact = the short one. Returns the height.
    float draw_loadout_card(const RosterEntry& e, float x, float y, float w, bool compact, bool ally, bool embedded = false);
    void draw_special_icons(const RosterEntry& e, float x, float y, float size);  // [U-586] the Q / G / H skills in a row

    [[nodiscard]] gfx::Rgba team_colour(int team) const;  // ([U-695] also the champion select's other teams)
private:
    struct DrawUnit {
        net::NetUnit u;
        float x, y;
    };
    void rebuild_textures(NetClient& net, std::int64_t now_ms, bool force);
    // world_draw.cpp
    void draw_world(NetClient& net, double now_s);       // [U-667] the ground layer (what lies on the ground)
    void draw_world_over(NetClient& net, double now_s);  // rewards, the click mark
    void draw_wheels();                                    // [U-246][U-414] the ping / emote wheel while dragging
    void terrain_begin(NetClient& net);                 // [U-438][U-443] this frame's damaged wall cells, the segments' cells
    std::unordered_map<std::uint32_t, std::uint8_t> wall_pct_;
    std::unordered_set<std::uint32_t> seg_cells_;                       // [U-443] cells drawn as part of a segment
    // [U-637] the height and colours of a wall: a cell raised by a skill, or a wall segment of `level` (one look for every camera)
    struct WallLook { float h; gfx::Rgba side, top; };
    [[nodiscard]] static WallLook wall_look(Wall w, int level, bool segment);
    void draw_pickups(NetClient& net);  // [U-657] items / runes on the ground, couriers: their ground parts
    void draw_pickup(NetClient& net, std::size_t i, double now_s, Rgba light);  // [U-663][U-667] pickup i standing: its 3D model, icon, name
    std::unordered_map<std::uint32_t, std::pair<std::pair<float, float>, std::pair<float, float>>> courier_face_;  // [U-663] a courier's last place, the way it flew
    [[nodiscard]] const net::NetPickup* pickup_at(const NetClient& net, float wx, float wy) const;  // [U-657] an item / rune near the point
    [[nodiscard]] bool shop_clicked(float wx, float wy, float mx, float my) const;  // my team's shop building ([U-657] or a secret shop) under the cursor?
    [[nodiscard]] bool swamp_tree_at(const NetClient& net, int x, int y) const;  // [U-638] the top-left cell of a swamp's tree (2 × 2 cells)
    void draw_clouds(NetClient& net);
    void draw_wall_damage(NetClient& net);  // [U-288][U-341] a wall breaking: its pieces (the 3D effects')
    void draw_ghosts(NetClient& net);
    void draw_units(NetClient& net, double now_s);
    // ---- [U-713] deaths of minions and monsters (death_look.cpp). The server drops them the moment they die; their bodies stay here
    // for their death: the clip, a knock-back, a fade / sink / dissolve and a small burst in the colour of what killed them (lane
    // minions quick, jungle monsters a little slower, big ones slower still; every epic monster its own long death)
    struct Corpse {
        DrawUnit du;                // as it was last drawn (alive = 0 now)
        double died = 0;
        float life = 1;             // seconds until it is gone
        float kx = 0, ky = 0;       // knocked back this far (units) along the killing blow
        float tall = 0, wide = 0;   // its body as last drawn alive (units): height, half width
        std::uint8_t look = 0;      // its death (kDeathLooks)
        SubElement sub = SubElement::Physical;  // what killed it
        std::uint32_t fired = 0;    // its moments that went off already (bits)
    };
    std::vector<Corpse> corpses_;
    struct MobSeen { DrawUnit du; double at = 0; };  // a minion / monster as last drawn, in the snapshot that arrived at `at`
    std::unordered_map<std::uint32_t, MobSeen> mob_seen_;
    double corpse_snap_ = -1;  // the snapshot the corpses were looked for in
    void track_corpses(NetClient& net, double now_s);  // after draw_ is made: who of the last snapshot was killed (a killing hit came)
    void draw_corpses(double now_s);                   // in the 3D pass, after the units
    void draw_paths(NetClient& net);
    // [fin-net] [U-333] the planned way (Shift + right click): my clicks at once, the server's list once it can have answered
    void draw_plan(NetClient& net, double now_s);
    void plan_click(NetClient& net, float wx, float wy, bool append, double now_s);
    std::vector<std::pair<float, float>> plan_;
    double plan_t_ = -10;
    void draw_minion_targets();                // [U-232] the developer view: a line from each minion to what it attacks
    [[nodiscard]] bool key_held(Action a) const;   // [U-333] the key of that action is held now (a modifier: either side)
    std::array<bool, SDL_SCANCODE_COUNT> keys_down_{};  // [U-333] keys down as their events said (App::run: every key event)
    void draw_pings(NetClient& net);
    void draw_waves(NetClient& net, double now_s);
    void draw_hits(NetClient& net, double now_s);
    [[nodiscard]] AnimSlot anim_of(const net::NetUnit& u) const;
    void play_sounds(NetClient& net);  // [U-201]
    // [U-753] Keep credit for things done early, even across a respawn.
    struct Lesson {
        int step = 0;
        std::optional<Bag> starting_items;
        bool bought = false, learned = false, moved = false, attacked = false, cast = false, returned = false;
    } lesson_;
    void draw_lesson(NetClient& net, gfx::Ui& ui);
    void draw_hud(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_scoreboard(NetClient& net, gfx::Ui& ui);  // [U-583]
    // [U-689] [sec-epic] the League-like objectives: an icon (icons/objectives/<id>.png, else a coloured disc with its letter) and the
    // Tab screen's objective bar (each team's drakes, soul, buffs, bounties; every objective's timer)
    void draw_obj_icon(std::string_view id, float x, float y, float size, bool dim = false);
    int draw_objective_bar(NetClient& net, const gfx::Ui& ui, float x, float y, float w);  // → the drake kind under the mouse (−1: none) [U-749]
    void draw_drake_tip(const net::NetObjectives& o, int kind, float x, float y);              // [U-749] a drake's effects (its stack, its soul)
    void draw_indicator(NetClient& net);
    void cast_key(NetClient& net, int slot, bool from_click = false);  // [U-408] a click on the icon never quick-casts
    [[nodiscard]] bool portal_action_available() const;
    void on_action(Action a, bool ctrl, NetClient& net);
    void self_cast(NetClient& net, int slot);  // [U-243]
    [[nodiscard]] bool champs_only() const;
    // [U-580][U-581] my casting switches, sent with every Cast (Cmd::item); [U-654] out of range as set for this key (−1 = items: UseItem)
    [[nodiscard]] std::int16_t cast_flags(int slot) const {
        return std::int16_t((set_.cast_queue ? 0 : kCastNoQueue) | (set_.walk_in(slot) ? kCastWalkIn : 0));
    }
    // [U-765] my move switches (Cmd::item of a Move): its own bits + "finish the swing" (−1 = none, as before)
    [[nodiscard]] std::int16_t move_flags(std::int16_t bits) const {
        bits = std::int16_t(bits | (set_.swing_move == 1 ? kMoveAfterSwing : 0));
        return bits ? bits : std::int16_t(-1);
    }
    // [U-765] the AttackMove slot bits of my attack-move style: League-like = the enemy nearest the cursor first; classic [U-148][U-303]
    [[nodiscard]] std::uint8_t amove_bits(bool champs) const {
        return std::uint8_t((champs ? 1 : 0) | (set_.attack_move_style == 0 ? kAmoveCursorFirst : set_.attack_move_style == 1 && set_.attack_move_cursor ? 2 : 0));
    }
    void draw_health_bar(float x, float y, float w, float h, std::int32_t hp, std::int32_t hp_max, std::int32_t shield,
                         std::uint8_t shield_sub, gfx::Rgba colour, bool ticks);
    void draw_portraits(NetClient& net, gfx::Ui& ui);
    void draw_tooltip(NetClient& net, gfx::Ui& ui);
    void draw_rewards(NetClient& net, double now_s);
    void center_on(float x, float y);
    void draw_bottom_panel(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_skill_tooltip(NetClient& net, int slot, float x, float y, bool alt, bool plus);
    void draw_buffs(NetClient& net, float x, float y, double since);
    // announce.cpp [U-262][U-263]
    void draw_announcements(NetClient& net, double now_s);
    void draw_pause(const NetClient& net, double now_s);  // [U-722] the pause banner
    void draw_death_recap(NetClient& net, double now_s);
    void test_recap(NetClient& net);  // [U-626] EM_DEATH_RECAP: hits from the first enemy champion (to look at the window)
    void announce_text(NetClient& net, const net::NetAnnounce& a, std::string& title, std::string& line, std::string& voice,
                       bool play_cue = false) const;
    [[nodiscard]] std::string unit_label(NetClient& net, std::uint32_t id) const;
    // [U-655] mine = one of my own hits (the skill is mine; src is the unit I hit)
    [[nodiscard]] std::string recap_source(NetClient& net, const net::NetRecapHit& h, bool mine = false) const;
    [[nodiscard]] std::string recap_who(NetClient& net, const net::NetRecapHit& h) const;  // [U-302]
    [[nodiscard]] const SkillDef* recap_skill(NetClient& net, const net::NetRecapHit& h, bool mine = false) const;
    SDL_Texture* recap_icon(NetClient& net, const net::NetRecapHit& h, bool mine = false);  // [U-335]
    void play_voice(const std::string& id);
    bool icon_button(gfx::Ui& ui, float x, float y, float size, std::string_view label, std::string_view key, bool active, float h = 0);
    void cast_at_cursor(NetClient& net, int slot);
    [[nodiscard]] const SkillDef* skill_of(const NetClient& net, int slot) const;
    [[nodiscard]] const DrawUnit* unit_at(float wx, float wy, bool enemies_only, bool champions_only = false) const;
    [[nodiscard]] static bool dota_object(const net::NetUnit& u);  // [sec-dota] a map object a right click uses

    SDL_Renderer* r_;
    Settings& set_;
    Resources& res_;
    Audio& audio_;
    SDL_Texture* map_tex_ = nullptr;  // [U-669] the minimap's ground (a pixel per cell)
    SDL_Texture* fog_tex_ = nullptr;  // the fog of war and the night per cell (the minimap; [U-667] the 3D world's light map: fog_shown_px_)
    // [U-290] the fog fades from what was shown to the newest rebuild over 0.1 s, pixel by pixel → no stepping edges
    std::vector<std::uint32_t> fog_from_px_, fog_shown_px_;
    double fog_fade_from_ = -1;
    void update_fog_fade(double now_s);
    int fog_fade_t_ = -1;
    // [U-592] only the pixels that differ between the two fogs fade, and only their rectangle is uploaded (the whole 512 × 512
    // picture every frame cost ~1 ms at 240 FPS; a rebuild comes every 0.1 s, so the fade never stopped)
    std::vector<std::uint32_t> fog_changed_;
    SDL_Rect fog_rect_{0, 0, 0, 0};
    std::vector<std::uint32_t> map_px_, fog_px_;  // ([U-669] map_px_: the minimap's ground, a pixel per cell)
    [[nodiscard]] bool stats_open() const { return expand_stats_ || (SDL_GetModState() & SDL_KMOD_ALT); }  // [U-520] Alt expands it too
    int tether_lines_ = 0;                            // [U-525]
    std::unordered_set<std::uint64_t> mud_seen_;
    // [U-549] the director (client/director.cpp)
    struct Director {
        struct Key {
            double t = 0; float cx = 0, cy = 0, zoom = 1, gy = 1, hz = 0; int speed = 100;
            int cam = -1; float yaw = 0, pitch = 50, dist = 130, fov = 51;  // [U-706] the 3D camera of the key (cam −1: the flat one)
        };
        bool open = false, on = false;
        int tab = 0, turn = -1;            // turn: -1 as usual, 0 not turned, 1 turned
        float gy = 0.78f, hz = 0.62f;
        // [U-706] the director's own camera: −1 = the player's (Options), 0 flat (the classic, gy / hz above), 1 an orbit around what it
        // watches, 2 behind the followed champion, 3 its eyes — every angle set here (cam_bit: which ones each shows); spin = degrees a second
        int cam = -1, spin = 0;
        CamTune tune{.pitch = 50, .dist = 130, .smooth = 30};
        float spun = 0, yaw_seen = 0;      // the orbit's turn so far; the followed champion's look, smoothed (radians)
        struct Angles { float yaw = 0, pitch = 50, dist = 130, fov = 51; } shown;  // what is drawn: tune's, or a sequence gliding between keys
        // [U-743] shown glides to tune (a preset, a slider, a drag); a drag's turn left over under a degree
        bool shown_set = false;
        float drag_x = 0, drag_y = 0;
        std::uint32_t follow = 0;
        bool hud = true, bars = true, names = true, fog = true, champions = true, minions = true, monsters = true, structures = true,
             effects = true, clouds = true, particles = true, post = true;
        std::vector<Key> keys;
        bool seq_play = false, seq_loop = false, seeking = false;
        double target_ms = -1;
        int speed_before = 100;
        std::FILE* rec = nullptr;
        int rec_w = 0, rec_h = 0;
        double rec_next = 0;
        std::string rec_file;
        [[nodiscard]] bool shows(UnitKind k) const;
    } dir_;
    void director_camera(NetClient& net, std::int64_t now_ms);
    void director_reset();
    void director_preset(int p);  // [U-706]
    void watch_follow_next();
    void draw_watch_panel(NetClient& net, std::int64_t now_ms, gfx::Ui& ui);  // [U-584] instead of my own panel while watching
    void watch_panels(bool on);  // [U-584] the camera follows the next champion (after the last one: a free camera again)
    float zoom_goal_ = -1, zoom_seen_ = 0;  // [U-584] where the smooth zoom goes (−1 = nowhere); the zoom it left last frame
    float giant_k_ = 1, giant_used_ = 1;    // [avl-b2] [U-719] E7 my bigger body pulls the camera back: the factor now, the one in the zoom
    void draw_director(NetClient& net, std::int64_t now_ms, gfx::Ui& ui);
    void director_record(NetClient& net);
    int replay_before_pause_ = 100;                   // [X-19]
    std::vector<std::uint32_t> map_raw_;  // the cell each minimap pixel was painted from
    void paint_cell(int x, int y, Cell c);
    FogVision vis_;
    std::vector<net::NetLight> fog_lights_;
    LightMap light_;
    double last_fog_ = -1;
    gfx::View view_;
    bool cam_lock_ = false;
    bool wasd_camera_ = false, walking_keys_ = false;
    int walk_x_ = 0, walk_y_ = 0;
    double walk_next_ms_ = 0, attack_next_s_ = 0;
    float look_x_ = 0, look_y_ = 0;
    std::pair<float, float> stick_dir_{};
    void keyboard_walk(NetClient& net, double now_s, bool enabled);
    bool cam_started_ = false;
    int notice_seen_ = 0;
    std::uint32_t selected_ = 0;   // left-clicked unit → info panel [U-161]
    bool selecting_units_ = false;
    float box_x_ = 0, box_y_ = 0;
    std::array<std::vector<std::uint32_t>, 6> groups_{};
    net::NetUnit selected_last_{};  // [U-586] the selected champion as last seen: its panel stays out of sight, until another click
    std::uint32_t loadout_shown_ = 0;  // [U-586] whose loadout is open at the side (stays until clicked off)
    void draw_loadout_side(NetClient& net, gfx::Ui& ui);
    bool champs_toggle_on_ = false;
    bool auto_sent_ = false;       // autoattack setting sent to the server once per match
    bool both_down_ = false;
    std::array<std::int32_t, 256> status_max_{};
    std::vector<ModView> sky_mods_;  // [U-253] active sky effects for my champion (sky box)
    // [U-263] announcement banner + events window, [U-253] sky banners, [U-262] death recap window
    std::size_t announce_next_ = 0;
    double announce_t_ = -100;
    std::string banner_title_, banner_line_;
    bool banner_ours_ = true, show_events_ = false, show_recap_ = false, sky_seen_once_ = false;
    std::string recap_pick_;          // [U-655] the player / unit picked in the death recap ("" = everybody) …
    double recap_pick_born_ = -2;     // … for the recap that came then (a new death picks everybody again)
    std::vector<std::string> sky_prev_;
    struct SkyBanner {
        std::string name, detail;
        gfx::Rgba colour;
        double born = 0;
    };
    std::vector<SkyBanner> sky_banners_;  // longest remaining time seen per status → duration animation
    int pending_ = -1;          // skill waiting for a click (normal cast)
    std::int32_t src_x_ = -1, src_y_ = -1;  // [U-340] the source picked by the first click (−1 = none yet)
    [[nodiscard]] bool source_at(const NetClient& net, float wx, float wy, const SkillDef* d = nullptr) const;
    int attack_move_ = 0;       // 0 off, 1 anything (D), 2 closest champion only (A) [X-98] ([U-765] League-like: A / D arm it, 1)
    double feel_hit_ = -10;     // [U-765] my last autoattack hit (the hit feel: hit-stop, flash, lean) …
    std::uint32_t feel_target_ = 0;  // … on whom
    bool scan_arm_ = false;     // [sec-dota] [U-692] the SCAN button was pressed: the next click (world or minimap) is where it looks
    std::string hint_;
    double hint_t_ = -10;
    // [U-517] practice tool: temporary sizes, saved on request
    std::array<std::int16_t, 12> size_pct_{};
    int model_pct_ = 0, size_slot_ = 1;
    void save_practice_sizes();
    [[nodiscard]] std::string key_of_slot(int slot) const;
    void hint(std::string h);
    MapFrame map_frame_;
    std::vector<r3d::FxColor> map_art_;
    struct MiniRect { float x, y, w, h; };  // [U-646]
    [[nodiscard]] MiniRect mini_rect() const;
    bool shop_opened_ = false;  // [U-619] (the shop opens on "Recommended" the first time)
    bool shop_was_open_ = false;  // [U-745] (opening it again empties the search)
    bool show_shop_ = false, show_score_ = false, chat_open_ = false;
    std::string chat_text_;
    float click_x_ = 0, click_y_ = 0;
    double click_t_ = -10;
    std::vector<DrawUnit> draw_;
    double tick_f_ = 0;  // [U-597] the server tick of this frame's moment, [U-665] with its fraction (the client's animations run on it)
    // [U-665] a skill's exact shape (fx_shape) at this frame's moment: the shapes of the ticks before and after it mixed by the fraction,
    // so its wobble moves every frame (it moved in tick steps, 128 a second)
    [[nodiscard]] Shape fx_shape_now(FxKind kind, std::int32_t ux, std::int32_t uy, std::int32_t radius, std::int32_t width, std::int32_t length, Dir dir,
                                     Flow flow, std::uint32_t seed, std::uint8_t geo = 0, std::int32_t inner = 0) const;
    double frame_ms_ = 0, last_frame_ = 0;
    gfx::Ui* ui_ = nullptr;
    bool mouse_on_hud_ = false;
    bool ping_wheel_ = false;  // [U-246]
    bool emote_wheel_ = false;                         // [U-414]
    std::vector<OwnEmote> my_emotes_;                  // [U-414] my own emotes (custom_emotes/), loaded per match
    [[nodiscard]] int wheel_count() const { return 6 + int(my_emotes_.size()); }
    std::unordered_map<std::uint32_t, std::uint8_t> emote_seen_;  // [U-414] last emote per unit (its sound once)
    std::unordered_map<std::uint32_t, SDL_FRect> pic_box_;  // [U-627] the screen box of each unit's model as drawn last (any camera): unit_at picks by it
    float ping_x_ = 0, ping_y_ = 0;
    std::vector<std::pair<std::uint32_t, std::int64_t>> pings_seen_;
    std::unordered_map<std::uint32_t, std::uint16_t> cc_max_;
    std::unordered_map<std::uint32_t, std::pair<std::uint8_t, std::uint16_t>> cc_last_;  // [U-389] the CC kind / time seen last frame
    std::unordered_map<std::uint32_t, bool> fx_seen_, alive_seen_; // for sounds [U-201]
    // [U-258] animation state per unit (walking = its walk phase changed lately; attack = it just hit)
    struct AnimMem {
        std::uint64_t seen_status = 0;  // [U-525] ([U-612] 48 kinds)
        std::uint16_t walk = 0;
        MotionEvents motion;
        double moved = -10, died = -10;
        bool was_alive = true, was_form = false;  // ([U-639] was_form: transformed last frame)
        double air_from = -10, air_dur = 0.5;  // [U-508] thrown up: since when, for how long
        bool in_air = false;
        AttackPose attack;
        // Only used with servers predating AttackFrame.
        double legacy_release = -10, legacy_hit = -10;
        bool legacy_crit = false, legacy_alt = false;
        double hit = -10;           // [U-633] when it was last hit (its picture flashes)
        gfx::Rgba hit_col{};        // … in the colour of what hit it
        float death_speed = 1;      // [U-713] its death clip plays this fast (a minion's quick, an epic monster's slow)
    };
    MotionClock motion_clock_;
    std::unordered_map<std::uint32_t, AnimMem> anim_mem_;
    struct AnimKey { std::string name; double t; bool hold, walking; };
    [[nodiscard]] AnimKey anim_key(const net::NetUnit& u, AnimSlot anim, const AnimMem& am, double now_s) const;  // [U-486][U-667] world_draw.cpp
    [[nodiscard]] gfx::Rgba unit_tint(const NetClient& net, const DrawUnit& du, AnimSlot anim, const AnimMem& am, gfx::Rgba tc, double now_s) const;
    // ---- [sec-vision] [U-688] hiding, wards, sweepers (stealth_look.cpp)
    void draw_veiled(NetClient& net, double now_s);  // shimmers and silhouettes of units my team does not see
    void stealth_cues(NetClient& net, const DrawUnit& du, float lift, float H, double now_s);
    void stealth_tint(const net::NetUnit& u, gfx::Rgba& tint, double now_s) const;
    void stealth_sounds(const DrawUnit& du);
    std::unordered_map<std::uint32_t, std::pair<bool, bool>> stealth_seen_;  // per unit: its sweeper was on, it was hidden (last frame)
    std::unordered_map<std::uint32_t, double> shimmer_heard_;                // per unit: its shimmer sound played then
    std::unordered_map<std::uint32_t, std::array<float, 3>> my_wards_;       // my team's wards last frame: x, y, seconds left
    bool preload_started_ = false;  // [U-505] the models of this match are loaded before it is shown
    int preload_total_ = 0;
    double load_from_ = 0;  // [U-639] when the models started loading
    // [U-778] Keep the first visible frame off the terrain construction path.
    struct PreparedTerrain {
        r3d::Terrain mesh;
        std::vector<r3d::TerrainVertex> vertices;
    };
    std::future<PreparedTerrain> terrain_job_;
    bool terrain_started_ = false, initial_fog_ready_ = false;
    int scenery_next_ = 0;
    std::size_t shop_next_ = 0, shop_warmed_ = 0;
    bool first_paint_ = false;
    float preload_shown_ = 0;  // [U-721] the progress shown last (it never goes back)
    int sounds_total_ = 0;     // [U-721] the match's sounds to read
    PostFx post_;              // [U-501] post-processing of the world
    bool post_tried_ = false;
    // [U-639] a transformation's entrance: a ring as wide as its reach, flashing out on the ground (draw_fx_marks)
    struct FxMark {
        float x, y, r;
        double t0, dur;
        std::uint32_t col;
    };
    std::vector<FxMark> fx_marks_;
    void draw_fx_marks(double now_s);
    void draw_tethers(NetClient& net, double now_s);
    // [U-614] coreA looks (skill_objects.cpp): the walked path, trails, catchable things, barriers, balls, summons …
    void draw_skill_objects(NetClient& net, double now_s);       // on the ground (under the units)
    void draw_skill_objects_over(double now_s);                   // over the units ([U-667] the 3D effects')
    [[nodiscard]] const SkillDef* fx_def(const net::NetFx& f) const;  // a champion skill's effect → its SkillDef
    // [U-763] the look of an effect of skill d: its cast stage's own (the stage comes with the effect), else the skill's vis
    [[nodiscard]] static SkillDef::Visual fx_look(const SkillDef& d, const net::NetFx& f) { return f.vstage ? stage_look(d, f.vstage - 1u) : d.vis; }
    [[nodiscard]] bool mix_label(const net::NetMix& m, std::string& s, std::uint32_t& col) const;  // [U-640] the label of skills that met (false: none)
    void mix_tag(float x, float y, const std::string& s, gfx::Rgba c, float scale, std::uint8_t alpha);  // [U-716][U-723] what skills did together
    struct MixShown { std::string text; std::uint32_t col; r3d::Vec3 spot; float alpha, scale, t; };  // [U-723] this frame's labels of skills that met
    std::vector<MixShown> mix_shown_;
    void draw_popups(float W, float H, float rs, float rs_y);  // [U-723] every word of skills over the world, off the fight (world3d.cpp)
    [[nodiscard]] const SkillDef* cast_skill(const net::NetUnit& u) const;  // [U-639] what the unit is casting now
    struct Windup { Shape s, sweet{}; gfx::Rgba col; float q; std::string picture; float dx, dy; int frames; Poly poly{}, sweet_poly{}; const net::NetUnit* caster = nullptr; };
    void windups(NetClient& net, double now_s, const std::function<void(const Windup&)>& out);  // [U-639][U-667] each swing being cast (effects3d)
    [[nodiscard]] std::string skill_picture(int champion, std::string_view sheet) const;
    [[nodiscard]] SkillDef::Visual effect_picture_look(const net::NetFx& f) const;
    [[nodiscard]] net::NetFx look_script_of(const net::NetFx& f, const net::NetFxPoly* poly) const;  // [U-538] [U-726] an effect as its look is drawn
    struct WalkedPt { double t; float x, y; };
    std::vector<WalkedPt> walked_;
    int sent_companion_ = -1;  // [U-407]
    int spell_swap_slot_ = -1;
    bool force_quick_ = false; // [U-452] Ctrl + skill with nothing to level
    // [U-639] (a test without a person) EM_CAST="2@3,2@4.2,5@6:0;-400": my champion casts slot 2 at 3 s of the match … towards its
    // spot + (dx, dy) (default 400 to the right); at 1 s it levels up, learns every skill and turns cooldowns off (practice)
    struct TestCast { int slot; double at; float dx, dy; bool sent; };
    std::vector<TestCast> test_casts_;
    int auto_shot_n_ = -1, auto_seen_ = 0, auto_frame_ = -1;  // [final-look] EM_SHOT_ON_AUTO
    struct AutoImpact {
        double born;
        r3d::Vec3 at, dir;
        float size;
        std::uint8_t look;
        bool melee;
    };
    std::map<std::tuple<std::uint32_t, std::uint32_t, std::int64_t>, AutoImpact> auto_impacts_;
    std::unordered_set<std::uint32_t> auto_ids_;
    double auto_last_cmd_ = -10;
    std::unordered_set<std::uint32_t> auto_fx_seen_;  // [final-look] autoattack projectiles already seen (their release times the swing)
    double test_t0_ = -1;
    double hit_showcase_at_ = -10;  // [U-716] EM_HIT_SHOWCASE: its last round of hits
    bool test_ready_ = false;
    // [U-722] (a test without a person) EM_SAY="3:/pause;9:/unpause": chat lines sent that many seconds after the match is shown
    std::vector<std::pair<double, std::string>> test_says_;
    double say_t0_ = -1;
    void run_test_casts(NetClient& net, double now_s);
    std::array<bool, kSkillSlots> cd_was_{};          // [U-444] on cooldown last frame …
    std::array<double, kSkillSlots> cd_ready_t_{};     // … ready since (the flash)
    float info_bottom_ = 0;    // [U-430] bottom of the selected unit's info panel (last frame)
    std::vector<net::NetFx> fx_draw_;                 // [U-389] this frame's effects at their delayed positions
    std::vector<net::NetCompanion> comp_draw_;
    std::vector<std::uint32_t> comp_prev_;  // [U-407] companions seen last frame (a new one plays its call)
    // [U-556][U-667] a place in the world on the screen (the 2D cues: world3d.cpp)
    struct WorldPt { float x = 0, y = 0, s = 1, flat = 1; bool ok = false; };
    [[nodiscard]] WorldPt world_pt(float x, float y, float h) const;
    // [U-638] the volcano: its model and, as the 3D effects, its lava streams, glow and smoke (light: [U-637] the night / fog over its rock)
    void draw_volcano(const MapPlace& p, Rgba light = {255, 255, 255, 255});
    void draw_comet_tint(std::uint8_t own_comet);  // [U-558] the red wash over the scene while the comet is near ([avl-b4] or my own comet)
    float comet_q_ = 0;      // [U-558] how near the comet is (0 none … 1 its power is on), set by comet_update each frame
    float comet_update(std::int64_t real_ms);  // [U-667] sets comet_q_; returns how strongly the comet is drawn (0: not there)
    std::unordered_map<std::uint32_t, bool> thunder_heard_;  // [U-562] the natural strikes whose thunder played
    [[nodiscard]] bool drawn_fx();  // [U-558] the best look of skills is the drawn one: Options, else the pack's fx/style.txt
    std::string fx_style_pack_;
    bool fx_style_drawn_ = true;
    bool fx_surfaces_ = false;
    bool ground_altars_ = false;
    bool anchored_nest_ = false;
    int nest_boss_ = -1;
    bool painted_minions_ = false;
    MinionScale minion_scale_{};
    [[nodiscard]] bool dye_minion(const net::NetUnit& u) const {
        return UnitKind(u.kind) == UnitKind::Minion && !(painted_minions_ && !u.name_id);
    }
    int web_caster_ = -1;
    float web_phase_ = 0;
    // [U-503][U-667] bending particles of the game itself (the 3D effects'; only with the Options' particles on)
    void burst3d(Element el, SubElement sub, float x, float y, float r, gfx::Rgba c, float power = 1);
    void trail3d(Element el, SubElement sub, float x, float y, float r, gfx::Rgba c, float boost = 1);
    // [U-552] the camera that can turn (camera3d.cpp)
    struct Cam3D {
        bool on = false;
        float ex = 0, ey = 0, eh = 0;      // the eye
        float yaw = 0, pitch = 0;          // radians; yaw 0 looks along +x
        float f = 800, cx = 0, cy = 0;     // focal length, screen centre
        float cyw = 1, syw = 0, cp = 1, sp = 0;  // [U-637] cos / sin of yaw and pitch (set once per frame: project runs for every corner)
        [[nodiscard]] WorldPt project(float x, float y, float h) const;
    } cam3d_;
    bool ground_pass_ = false;
    // ---- [U-667] the world in 3D (world3d.cpp; docs/RENDER3D.md): the one 3D renderer draws the ground, everything that stands and the
    // effects; what the 2D code lays on the ground goes into a layer the terrain shows (layer_rt_), its cues over the units (bars, names,
    // status signs, damage numbers) into a layer over the picture (top_rt_)
    std::unique_ptr<r3d::Renderer> r3d_;
    bool r3d_ground_ = false, terrain_dirty_ = true;
    double r3d_retry_at_ = 0, ground_retry_at_ = 0;  // [U-670] when to try the renderer / its ground textures again (they could not be made)
    int r3d_quality_ = -1;           // the quality the renderer was set to
    r3d::CamInput cam_in_;          // the turning cameras' input (camera_begin)
    r3d::Camera cam3_;              // this frame's camera (window pixels): picking, bars over the heads, the aim
    SDL_Texture* layer_rt_ = nullptr, *top_rt_ = nullptr;
    int layer_w_ = 0, layer_h_ = 0, top_w_ = 0, top_h_ = 0;
    std::pair<double, int> light_sent_{-2, -2};  // the fog fade last given to the renderer
    [[nodiscard]] bool world3d_ready();             // the renderer is up (made the first time it is asked)
    void draw_world3d(NetClient& net, double now_s, gfx::Ui& ui);
    SDL_Texture* layer_target(SDL_Texture*& t, int& tw, int& th, int w, int h);  // a clear target texture of this size
    // [U-747] hover info (tooltips) over everything: while a TipLayer lives, drawing goes into tip_rt_, shown at the very end of the frame
    // (flush_tips). The kill feed, the kill banners, the announcements and the panels drawn after a tooltip used to hide it.
    SDL_Texture* tip_rt_ = nullptr;
    int tip_w_ = 0, tip_h_ = 0;
    bool tip_used_ = false;  // something went into it this frame (the first tooltip clears it)
    class TipLayer {
    public:
        explicit TipLayer(GameView& g);
        ~TipLayer() { SDL_SetRenderTarget(g_.r_, old_); }
        TipLayer(const TipLayer&) = delete;
        TipLayer& operator=(const TipLayer&) = delete;

    private:
        GameView& g_;
        SDL_Texture* old_;
    };
    void flush_tips();
    // the models: an id → the renderer's model, read from the packs' models3d/<id>.glb the first time (-1: none there); what has no
    // model yet stands as a placeholder made in code (never a picture)
    enum class Ph : int { Body, Tower, Box, Crystal, Lump, Grass, Count };
    std::unordered_map<std::string, int> m3d_;
    std::array<int, int(Ph::Count)> ph3d_{-1, -1, -1, -1, -1, -1};
    [[nodiscard]] int model3d(const std::string& id);
    [[nodiscard]] int placeholder3d(Ph p);
    // [U-667] a model's far version (<id>_lod.glb; a skin's: its champion's): the same skeleton, its clips by name (lod < 0: none)
    struct Lod3D { int lod = -1; std::vector<int> clips; };
    std::unordered_map<int, Lod3D> lod3d_;
    std::unordered_map<int, std::string> m3d_id_;  // a loaded model → its id
    [[nodiscard]] const Lod3D& lod3d(int model);
    // [U-667] whether a model `px` window pixels tall is drawn by its far version (by the quality; `was`: last frame's, a little margin)
    [[nodiscard]] bool far3d(float px, bool was) const;
    // [U-667] the skin a champion is drawn in (its folder name, "" = the base look): mine as chosen; another player's as the server sent
    // it (Options: other players' skins), found among my own skins by its picture; "force own skins": the one I chose for that champion
    [[nodiscard]] std::string skin3d(const NetClient& net, const net::NetUnit& u);
    struct SkinMatch {
        int champ = -1;
        std::vector<std::uint8_t> splash;
        std::string skin;
    };
    std::unordered_map<std::uint32_t, SkinMatch> skin3d_;
    // a unit's 3D state: what it plays (render-time animation), the way it faces (turned smoothly), the pose held while frozen
    struct Unit3D {
        r3d::AnimState st;
        bool attacking = false;
        unsigned idle_cycle = 0, swing = 0;
        MotionExit exit;
        float yaw = 0;
        int mdl = -1;                   // [final-look] the model drawn (for the strike-timing log)
        bool turned = false;
        double frozen = -1;
        r3d::Vec3 foot, top;            // [U-627] its body as drawn (picking: a capsule from the feet to the head)
        float radius = 0;
        std::uint64_t drawn = 0;        // the frame it was drawn in
        bool far = false;               // drawn by its far model (lod3d) last frame
        float last_x = 0, last_z = 0;   // [U-396] where it was the frame before (a jump = a blink)
        std::uint64_t last_seen = 0;
        r3d::Gait gait;
        double blink_at = -10;
        std::int64_t last_sim_ms = -1;
        float blink_x = 0, blink_z = 0, arrival_x = 0, arrival_z = 0;
        CastSurface surface;
        // Visual windows are separate from the network's short event delivery window.
        struct VisualWindow {
            double from = -100, duration = 0;
            int slot = 0;
            bool live(double now) const { return slot && from <= now && now < from+duration; }
        };
        bool windows_loaded = false;
        int window_champ = -1;
        std::int64_t last_event = -1;
        VisualWindow powered, circuit, strike, flight, volley;
        int marked_by = -1;
        std::uint32_t marker_id = 0;
        char marked_slot = 0;
        std::uint8_t marked_stage = 0;
        bool damage_mark = false;
        double marked_from = -100, marked_until = -100;
        std::string thrown_joint;
        r3d::Vec3 hand{};
    };
    std::map<std::pair<int, int>, float> stride3d_;  // [U-675] (model, clip) → metres one cycle of that clip covers (0 = unknown)
    std::uint64_t frame3d_ = 0;
    // [U-647][U-667] D7: champion select's stage: the real animated model (models3d/<champion>.glb) through a renderer of its own (a stage:
    // no sky, a clear background). Returns the model's box on the screen ({}: none yet)
    MotionLibrary lobby_takes_;
    std::unique_ptr<r3d::Renderer> lobby3d_;
    double lobby3d_retry_at_ = 0, lobby_pumped_ = -1;  // [U-670] when to try it again; [U-669] the frame it made models in
    std::map<std::pair<long, long>, int> lobby_last3d_;  // [U-669] the model each place of the stage showed last
    bool lobby3d_ready(double now_s);
    int lobby_load3d(int champ, const std::string& skin);
    std::unordered_map<std::string, int> lobby_m3d_;
    std::map<std::pair<long, long>, r3d::AnimState> lobby_anim_;
    SDL_FRect lobby_model3d(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, double now_s, std::uint8_t shade,
                            std::string_view anim, double anim_at, float turn, float tilt);
    float pick_sx_ = 0, pick_sy_ = 0;   // [U-667] the screen point the player points at (the cursor, or the cross)
    [[nodiscard]] bool ground_hit(const r3d::Ray& ray, float reach, r3d::Vec3& at) const;  // where a ray meets the terrain (within reach units)
    std::unordered_map<std::uint32_t, Unit3D> u3d_;
    std::vector<r3d::JointRows> rows3d_;
    // [U-667] unit du as its 3D model (given to the renderer): k = what it does, lift / tilt (thrown up), tint (its statuses), mounted
    // (on its companion), size (× metres → units with kUnitsPerMetre), fall (a destroyed building sinking), skin (skin3d). Returns its box on the screen.
    SDL_FRect unit3d(const DrawUnit& du, const AnimKey& k, AnimMem& am, float lift, float tilt, gfx::Rgba tint, bool mounted, float size,
                     float fall, const std::string& skin, double now_s);
    void skill_cues3d(Unit3D& b, const net::NetUnit& u, const DrawUnit& du, double now_s, std::int64_t sim_ms);
    void unit_ground3d(NetClient& net);  // the units' soft shadows and hitboxes on the ground layer
    void dev_cells(NetClient& net);      // [U-685]
    // [U-667] phase C in the game: the skills' effects as 3D geometry (render3d effects.*), between the renderer's begin and end
    void effects3d(NetClient& net, double now_s);
    std::vector<r3d::FxHand> hands3d_;                  // [U-632] this frame's hands (unit3d)
    std::unordered_map<int, std::array<r3d::FxHandBone, 2>> hand_bone_;  // right and left fists
    std::unordered_map<std::string, int> fx_pics3d_;    // [U-639] own pictures given to the effects (file → id, -1: none)
    // [U-667] D3: what stands on the map's cells (trees, swamp trees, bushes, rocks, icebergs) as instances, kept per 32 × 32 chunk and
    // made again only where cells changed; the cells walled by skills (drawn every frame: segments take some of them)
    struct Static3D { int model; r3d::Instance in; float fade = 0; bool fire = false; };  // fade: [U-667] where it starts to fade out behind the champion / in first person (0: never); fire: [fin-world] [U-679] a burning tree (flames: effects3d)
    std::vector<std::vector<Static3D>> cells3d_;
    struct Landmark {
        int x, y, model;
        float yaw, scale;
    };
    std::vector<Landmark> landmarks_;
    void load_landmarks();
    std::vector<std::vector<std::pair<int, int>>> walls3d_;
    bool cells3d_trees_ = true;
    void cells3d_chunk(NetClient& net, int chunk);
    bool preload_scenery(NetClient& net);
    void cells3d_update(NetClient& net);
    void cell3d(NetClient& net, int x, int y, std::vector<Static3D>& out, std::vector<std::pair<int, int>>& walls);
    void statics3d(NetClient& net, double now_s);  // everything that stands besides the units
    // a building's or a minion's model: its nation's look (<kind>_fire / _earth), the common one, any nation's (-1: none)
    [[nodiscard]] int nation3d(const std::string& kind, int team);
    // a model standing at (x, y) `lift` over the ground, facing (fx, fy) ((0, 0): towards the camera), k × metres → units; none in
    // models3d/: the placeholder ph, ph_m metres big; anim (a moving model) at the moment t. Returns its box on the screen.
    SDL_FRect stand3d(int model, Ph ph, r3d::Vec3 ph_m, float x, float y, float lift, float fx, float fy, float k, gfx::Rgba tint = {255, 255, 255, 255},
                      std::string_view anim = {}, double t = 0);
    [[nodiscard]] static float unit_height(const net::NetUnit& u);  // a unit's height (units, at 100 %) when it has no model (its placeholder, its cues)
    [[nodiscard]] static std::pair<float, float> cell_turn(int x, int y);  // [U-663] the facing of a cell's tree / rock
    // [U-659][U-660][U-667] anything built that stands on the map (the air temple, the shops, the secret shop …): the 3D model `kind` of `team`
    // (nation3d; Team::Neutral = one look) at the foot point (x, y), k its size, turned as the classic view shows it (3/4). Returns its
    // screen box (for building_hit).
    SDL_FRect draw_building(const std::string& kind, int team, float x, float y, float k, gfx::Rgba tint = {255, 255, 255, 255});
    // [U-660] a click on a building: within `reach` world units of its foot point (x, y) on the ground, or on its drawn box (screen mx, my)
    [[nodiscard]] static bool building_hit(const SDL_FRect& box, float x, float y, float reach, float wx, float wy, float mx, float my);
    // [U-617][U-659] shop i, a building like the others, its name over it: i 0 / 1 = that team's shop, [U-657] i ≥ 2 = a secret shop
    // (Dota-like: the map's secret_shops and their mirrors); shop_at = its foot point, shop_count = how many this match has
    void draw_shop(int i, gfx::Rgba tint = {255, 255, 255, 255});
    [[nodiscard]] std::pair<float, float> shop_at(int i) const;
    [[nodiscard]] int shop_count() const;
    [[nodiscard]] int side_shop_from() const;  // [U-695] the first side shop's index in shop_at (= shop_count without them)
    std::vector<SDL_FRect> shop_box_;  // [U-659] each shop's screen box as drawn this frame (any camera): a click on mine or a secret one opens the shop
    struct RockSize { std::uint32_t hash; float radius, height; };
    [[nodiscard]] static RockSize rock_size(int x, int y, bool berg);  // [U-611] a map rock's / iceberg's size from its cell
    [[nodiscard]] float building_turn() const { return classic_view_.flip ? -1.f : 1.f; }  // [U-637] the side the classic view shows (3/4)
    FaceTrack face_;                 // [U-551]
    SoundKeys voice_keys_;           // [U-705] control by the voice
    float cam_yaw_ = 0, cam_pitch_ = 0.32f, base_bearing_ = 0, cam_zoom_ = 1.f;
    // [U-706] the camera drawn now: the director's own, else the player's (Options); the tuning it uses; the look's start and the
    // turning start direction as last applied (a change in Options moves the camera at once); the followed point, gliding
    [[nodiscard]] int cam_mode() const { return dir_.cam >= 0 ? dir_.cam : set_.camera_mode; }
    [[nodiscard]] const CamTune& cam_tune() const { return dir_.cam >= 1 ? dir_.tune : set_.cam_tune[std::size_t(std::clamp(cam_mode(), 0, 3))]; }
    int cam_pitch_seen_ = -1000, cam_yaw_seen_ = 0;
    bool cam_glide_set_ = false;
    float cam_glide_x_ = 0, cam_glide_y_ = 0;
    [[nodiscard]] float glide_k(int smooth) const;  // this frame's part of the way (smooth 0 = all of it)
    gfx::View classic_view_;
    bool cam3d_was_ = false;
    bool cam_yaw_set_ = false, cam_captured_ = false;
    // [U-677] the turning map camera (mode 1) obeys the camera lock: free, it stays where it is and the screen edges move it
    // (in its own turned directions); locked (or Space / both buttons held) it follows me. Behind / first person always follow me.
    bool cam_follow_ = true, cam_free_set_ = false;
    float cam_free_x_ = 0, cam_free_y_ = 0;
    int cam_edge_x_ = 0, cam_edge_y_ = 0;  // the screen edge the mouse touches now (-1 / 0 / 1)
    float cam_edge_pan_ = 0;               // … how far it moves the camera this frame (world units)
    float aim_x_ = 0, aim_y_ = 0;
    int stopped_arrows_ = 1;
    bool mouth_was_ = false;
    double next_arrow_ms_ = 0;
    void camera_begin(NetClient& net, const DrawUnit* mine);
    void camera_input(NetClient& net, double now_s, gfx::Ui& ui);
    void arrow_control(NetClient& net, double now_s, bool up, bool down, bool left, bool right, bool stop_held);
    [[nodiscard]] std::pair<float, float> screen_to_ground(float sx, float sy, bool with_base) const;  // [U-704]
    [[nodiscard]] std::pair<float, float> ground_to_screen(float gx, float gy) const;
    void control_do(NetClient& net, std::uint8_t d, bool ctrl, float sx, float sy);  // [U-704][U-705] a gesture's / a sound's action
    std::pair<float, float> arrow_dir_{};  // [U-704] the way the arrows send me now, on the ground (0 0 = standing)
    [[nodiscard]] bool camera_hides(const NetClient& net, const DrawUnit& d) const;
    VoiceLink voice_;                // [U-553][U-554]
    float pred_x_ = 0, pred_y_ = 0;  // [X-02]
    bool pred_on_ = false;
    double play_s_ = 0, play_rate_ = 0, ping_smooth_ = 0;
    float cam_exact_x_ = 0, cam_exact_y_ = 0, cam_snap_x_ = -1, cam_snap_y_ = -1;  // [U-608] the camera before / after standing on whole pixels  // [U-608] the steady picture clock (server seconds), its pace, the calm ping
    std::unordered_map<std::uint32_t, std::pair<float, float>> companion_smooth_;  // [U-543]
    std::unordered_map<std::uint32_t, double> companion_moved_;
    std::unordered_map<std::uint32_t, float> companion_last_x_, companion_last_y_;  // facing of the companion models
    std::unordered_map<std::uint32_t, std::pair<float, float>> companion_face_;  // [U-663] (the way it last walked)
    // [U-402] mouse control while a cast key is held
    int drawing_slot_ = -1;                       // a wall being drawn (control 2)
    std::vector<std::pair<float, float>> draw_path_;
    double steer_sent_ = 0;
    void update_controls(NetClient& net, double now_s);
    void draw_companions(double now_s);  // [U-407] where they glide to, their calls, their shadows (the ground layer)
    void draw_companion(std::size_t i, double now_s, Rgba light);  // [U-663][U-667] comp_draw_[i] standing: its 3D model, its name
    void draw_portal(int i, Rgba light = {255, 255, 255, 255});    // [U-350][U-663] spirit portal i (0 / 1): its stone ring (a model) and its light column
    [[nodiscard]] std::pair<float, float> portal_at(int i) const;
    void light_column(float x, float y, float half, Rgba outer, Rgba core);  // [U-663][U-667] a standing column of light (portals): the 3D effects'
    // [U-259] my events → sounds
    int snd_level_ = 0, snd_items_ = -1, snd_gold_ = 0, snd_notice_ = -1;
    double last_contact_audio_ = -1;
    std::unordered_map<int, double> next_attack_audio_;  // throttle pellets and short attack grunts
    std::int64_t last_landscape_ms_ = -1000, last_step_ms_ = -1000;
    int last_stride_ = -1, step_take_ = 0;
    std::string soundscape_;
    void landscape_audio(NetClient& net, const DrawUnit* me, float x, float y);
    bool snd_recall_ = false, snd_welcome_ = false, snd_end_ = false;
    [[nodiscard]] const DrawUnit* me_unit() const;
    std::uint32_t me_id_ = 0;
    float shop_x_ = -1, shop_y_ = -1, shop_dx_ = 0, shop_dy_ = 0;  // [U-342] where the shop window is (dragged)
    bool shop_drag_ = false;
    std::uint8_t my_team_ = 0;
    [[nodiscard]] std::string model_id(const net::NetUnit& u) const;
    // ---- [U-710] the fountain spirits (client/fountain_look.cpp)
    bool watching_ = false;                                          // a spectator: every spirit in its team's colour
    [[nodiscard]] static bool spirit_unit(const net::NetUnit& u);   // a fountain spirit's body
    [[nodiscard]] bool spirit_light(int team) const;                 // drawn with the Raava look (my team's; watching: all)
    [[nodiscard]] std::string spirit_model(int team) const { return spirit_light(team) ? "raava_spirit" : "vaatu_spirit"; }
    [[nodiscard]] gfx::Rgba spirit_tint(int team) const;
    void sleeping_spirits3d(NetClient& net, double now_s);           // the spirits asleep with no unit yet
    void fountain_fx3d(NetClient& net, double now_s);                // auras, the spirits' strikes, the sections' fountain shots
    std::vector<std::uint8_t> cloud_cells_;                         // [U-241]
    bool expand_stats_ = false;                                     // C [U-238]
    ItemBrowser shop_;                                              // [U-220]
    int panel_page_ = 0;                                            // 0 stats, 1 runes / loadout [U-238]
    // ---- [U-732] the talent tree (hud.cpp draw_talents): open (the icon or its key), my champion's talents in words (kept per champion)
    bool talents_open_ = false;
    int talent_text_champ_ = -1;
    unsigned talent_text_gen_ = 0;
    std::array<std::vector<std::string>, 2 * kTalentTiers> talent_text_{};
    [[nodiscard]] static bool talents_on(const NetClient& net);     // the match has talents (the lobby's Feature, allowed here)
    void draw_talents(NetClient& net, gfx::Ui& ui, float x, float y, int champ);
    // ---- [U-690] (sec-smite) the Smite section's control and panel (client/smite_input.cpp)
    bool smite_mouse(NetClient& net, gfx::Ui& ui);                  // the option: left click autoattacks where I aim (true: it took the click)
    [[nodiscard]] bool smite_cross_hot(const NetClient& net) const;  // an enemy the aim assist would take is under the cross
    void draw_smite_hud(NetClient& net);                            // tickets, capture points, moon shards, the moon phase, the era
    void draw_mode_hud(NetClient& net, gfx::Ui& ui);                   // [U-695] the League mode blocks: scores, bouts, omens, points, my offer (modes_view.cpp)
    [[nodiscard]] float altar_feed_bottom(const NetClient& net) const;
    [[nodiscard]] static bool twin_altar_ribbon(const NetClient& net);
    [[nodiscard]] SDL_FRect altar_ribbon_bounds(const NetClient& net) const;
    void draw_altar_ribbon(const NetClient& net, const gfx::Ui& ui, const SDL_FRect& bounds);
    double smite_next_s_ = 0;                                       // the next held autoattack then
    // ---- [U-771] gamepad play (client/pad_input.cpp; docs/MOBILE.md) — the touch controls aim and pick targets the same way
    void release_pad(NetClient* net);  // [U-771] also when the active controller disconnects
    void pad_event(const SDL_Event& e, NetClient& net);    // a button / trigger of the pad in use (handle_event passes them)
    void pad_frame(NetClient& net, double now_s);  // the sticks: walk, aim, the camera; the cursor follows the aim
    bool walk_way(NetClient& net, double now_s, float gx, float gy, double& next_ms);  // [U-704] a way held on the ground: a point ahead, straight
    // the enemy nearest (x, y) within reach, champions first; a way (dx, dy) on the ground given: only inside its aim cone
    [[nodiscard]] const DrawUnit* nearest_enemy(const NetClient& net, float x, float y, float reach, float dx, float dy, bool champs = false) const;
    [[nodiscard]] const DrawUnit* locked_target() const;   // the target lock's champion while it is seen and alive
    // where a skill goes: its target (locked / nearest in the aim cone), else that way as far as `push` (0 … 1) of its range; no aim (0 0):
    // the facing (any_way: the nearest enemy champion in range wherever it is, as a phone's tap)
    [[nodiscard]] std::pair<float, float> aim_point(const NetClient& net, int slot, float dx, float dy, float push, bool any_way) const;
    void aim_cursor(float wx, float wy, bool system = true);  // the cursor (and the system's pointer: a pad, not a finger) on that ground point
    void attack_nearest(NetClient& net, float dx, float dy);  // the attack button
    void toggle_lock(NetClient& net, float dx, float dy);     // the target lock on / off
    SDL_JoystickID pad_id_ = 0;    // the pad pressed last
    bool pad_active_ = false;      // the pad was used last (not the mouse / keys): its aim moves the cursor
    int pad_score_btn_ = -1;  // [U-771] only a scoreboard held by this button closes on release
    bool pad_lb_ = false;          // LB held: the layer
    std::array<bool, 2> pad_trig_{};  // LT / RT pressed (as buttons)
    int pad_held_ = -1, pad_held_btn_ = -1;  // the skill whose button is held (aimed; released = cast) and that button
    bool pad_walking_ = false, pad_cam_set_ = false;  // (pad_cam_set_: the camera lock was set for the pad already)
    double pad_next_ms_ = 0;
    float pad_dx_ = 0, pad_dy_ = 0, pad_push_ = 0;  // the right stick's way on the ground (0 0 = at rest) and how far it is pushed
    float pad_cx_ = -1, pad_cy_ = -1;  // where the pad put the cursor last
    std::uint32_t lock_ = 0;           // the target lock (an enemy champion)
    // ---- [U-771] touch play (client/touch_input.cpp; docs/MOBILE.md): each finger down has a role (the joystick, a skill aimed, a tap …)
    struct Finger {
        SDL_FingerID id = 0;
        int role = 0, slot = -1, spot = 0;    // (a skill: its slot and its button)
        float x0 = 0, y0 = 0, x = 0, y = 0;   // where it landed, where it is
        bool out = false;                     // a skill's finger left its button: it aims
    };
    struct TouchLayout {  // (render pixels; u = the size unit, by the screen's height)
        float u = 0, ax = 0, ay = 0, ar = 0, sr = 0;  // the attack button (middle, radius), a skill button's radius
        std::array<SDL_FPoint, 8> skill{};
        SDL_FRect menu{};
    };
    [[nodiscard]] TouchLayout touch_layout() const;
    Finger* finger(SDL_FingerID id);
    [[nodiscard]] std::pair<float, float> touch_aim(const NetClient& net, const Finger& f) const;
    void touch_event(const SDL_Event& e, NetClient& net);
    void touch_update(NetClient& net, double now_s);               // the joystick walks, a held skill aims (before the world is drawn)
    void touch_frame(NetClient& net, double now_s, gfx::Ui& ui);  // the layer drawn (over the panels); a tap on the ground = tap to move
    void touch_item(NetClient& net, int slot);                     // an item tapped in the panel
    std::array<Finger, 10> fingers_{};
    bool touch_seen_ = false, touch_tap_ = false, touch_walking_ = false, touch_cam_set_ = false;
    int touch_held_ = -1;  // the skill a finger holds (aimed; lifted = cast)
    double touch_next_ms_ = 0;
    float pinch_d_ = 0;                                  // two fingers watching: their distance
    float panel_x_ = 0, panel_w_ = 0, panel_top_ = 0;   // where the bottom panel was drawn (the joystick stays off it)
};

}  // namespace em
