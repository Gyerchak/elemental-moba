#pragma once
#include <cstdio>
// [U-03][X-17][X-25] In-match view: map, fog + night darkness + light, units with body hitboxes,
// fluid skills with exact edges, skill indicators, sense waves, HUD, shop, scoreboard, minimap.
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <vector>

#include "client/draw.hpp"
#include "client/modifiers.hpp"
#include "client/sprites.hpp"
#include "client/postfx.hpp"
#include "client/particles.hpp"
#include "client/item_browser.hpp"
#include "client/mesh3d.hpp"
#include "client/face_track.hpp"
#include "client/voice_link.hpp"
#include "client/net_client.hpp"
#include "client/own_emotes.hpp"
#include "client/anim.hpp"
#include "client/audio.hpp"
#include "client/resources.hpp"
#include "client/settings.hpp"
#include "core/world_clock.hpp"
#include "game/mechanics/vision.hpp"
#include "map/places.hpp"
#include "render3d/renderer.hpp"

namespace em {


class GameView {
public:
    GameView(SDL_Renderer* r, Settings& s, Resources& res, Audio& audio);
    ~GameView();
    void reset();
    void handle_event(const SDL_Event& e, NetClient& net);
    void frame(NetClient& net, double now_s, gfx::Ui& ui);
    void record_frame(double now_s);      // [U-549]
    void test_turn(float deg);            // [U-663] (a test: EM_CAM_YAW_STEP with --shots N: the turning camera turns after each picture)
    FaceTrack& face() { return face_; }   // [U-551]
    bool replay_restart = false;          // [U-549] a replay goes backwards: it starts again and runs to the moment
    std::int64_t replay_total_ms = 0;
    bool leave = false;
    bool wants_menu = false;  // Esc pressed: the app opens the in-game menu [U-207]
    bool screenshot_ready = false;
    [[nodiscard]] bool wants_text() const { return chat_open_; }
    // [U-636] the setup made in champion select for this match (build / levelling / auto-buy) and the champion it is for (−1: none)
    SavedSetup match_setup;
    int match_setup_champ = -1;
    // [U-548][U-647] a champion on the lobby's stage (big, animated, loaded in the background); returns its box on the screen
    SDL_FRect draw_lobby_model(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, int tex_px_per_m, double now_s,
                               std::uint8_t shade, std::string_view anim = {}, double anim_at = 0);
    std::map<std::pair<long, long>, std::string> lobby_shown_;  // [U-665] the model each place of the stage showed last (its folder)
    void draw_icon(int champ, float x, float y, float size, bool dim);  // champion icon (lobby, HUD, portraits)
    void preload_lobby_model(int champ, const std::string& skin, double now_s);  // [U-669] the stage model read in the background (a hovered champion)
    // [U-586] a player's loadout as a card (icons, what it gives, what the keystone does); compact = the short one. Returns the height.
    float draw_loadout_card(const RosterEntry& e, float x, float y, float w, bool compact, bool ally);
    void draw_special_icons(const RosterEntry& e, float x, float y, float size);  // [U-586] the Q / G / H skills in a row

private:
    struct DrawUnit {
        net::NetUnit u;
        float x, y;
    };
    void rebuild_textures(NetClient& net, std::int64_t now_ms, bool force);
    // world_draw.cpp
    void draw_world(NetClient& net, double now_s);
    void draw_world_over(NetClient& net, double now_s);  // rewards, skills that met, falcons, the click mark (after the fog)
    void draw_wheels();                                    // [U-246][U-414] the ping / emote wheel while dragging
    void terrain_begin(NetClient& net);                 // [U-389]
    void draw_wall_cracks(int x, int y, float top);     // [U-438]
    std::unordered_map<std::uint32_t, std::uint8_t> wall_pct_;
    std::unordered_set<std::uint32_t> seg_cells_;                       // [U-443] cells drawn as part of a segment
    std::unordered_map<int, std::vector<std::size_t>> seg_rows_;         // row → segments centred there
    void draw_segment(const net::NetWallSeg& s);
    void terrain_until(NetClient& net, float screen_y);
    // [U-637] the height and colours of a wall: a cell raised by a skill, or a wall segment of `level` (one look for every camera)
    struct WallLook { float h; gfx::Rgba side, top; };
    [[nodiscard]] static WallLook wall_look(Wall w, int level, bool segment);
    void draw_pickups(NetClient& net, double now_s);  // [U-657] items / runes on the ground, couriers: their ground parts ([U-663] and, in the classic view, draw_pickup)
    void draw_pickup(NetClient& net, std::size_t i, double now_s, Rgba light);  // [U-663] pickup i standing: its model (draw_model), icon, name
    std::unordered_map<std::uint32_t, std::pair<std::pair<float, float>, std::pair<float, float>>> courier_face_;  // [U-663] a courier's last place, the way it flew
    [[nodiscard]] const net::NetPickup* pickup_at(const NetClient& net, float wx, float wy) const;  // [U-657] an item / rune near the point
    [[nodiscard]] bool shop_clicked(float wx, float wy, float mx, float my) const;  // my team's shop building ([U-657] or a secret shop) under the cursor?
    void draw_terrain_row(NetClient& net, int y);
    // [U-634] a bush = a tuft of long grass over its cell; at(dx, dy, h) = the screen point of the cell centre + (dx, dy) at height h,
    // px = pixels per world unit there. The blades go into grass_v_ / grass_i_; flush_grass() draws them in one call.
    void grass_tuft(int x, int y, float px, const std::function<SDL_FPoint(float, float, float)>& at);
    void flush_grass();
    // [U-638][U-663] a gnarled swamp tree over its 2 × 2 cells (x, y = the top-left one): a model (swamp_tree_0 … 2) through draw_model
    void draw_swamp_tree(int x, int y, Rgba tint = {255, 255, 255, 255});
    [[nodiscard]] bool swamp_tree_at(const NetClient& net, int x, int y) const;  // the top-left cell of a swamp's tree
    std::vector<SDL_Vertex> grass_v_;
    std::vector<int> grass_i_;
    bool terr_on_ = false;
    int terr_x0_ = 0, terr_x1_ = 0, terr_y0_ = 0, terr_y1_ = 0, terr_k_ = 0;
    void draw_clouds(NetClient& net);
    void draw_wall_damage(NetClient& net);  // [U-288]
    void draw_ghosts(NetClient& net);
    void draw_units(NetClient& net, double now_s);
    void draw_paths(NetClient& net);
    void draw_pings(NetClient& net);
    void draw_waves(NetClient& net, double now_s);
    void draw_hits(NetClient& net, double now_s);
    [[nodiscard]] AnimSlot anim_of(const net::NetUnit& u) const;
    void play_sounds(NetClient& net);  // [U-201]
    void draw_hud(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_scoreboard(NetClient& net, gfx::Ui& ui);  // [U-583]
    void draw_indicator(NetClient& net);
    void cast_key(NetClient& net, int slot, bool from_click = false);  // [U-408] a click on the icon never quick-casts
    void on_action(Action a, bool ctrl, NetClient& net);
    void self_cast(NetClient& net, int slot);  // [U-243]
    [[nodiscard]] bool champs_only() const;
    // [U-580][U-581] my casting switches, sent with every Cast (Cmd::item); [U-654] out of range as set for this key (−1 = items: UseItem)
    [[nodiscard]] std::int16_t cast_flags(int slot) const {
        return std::int16_t((set_.cast_queue ? 0 : kCastNoQueue) | (set_.walk_in(slot) ? kCastWalkIn : 0));
    }
    void draw_health_bar(float x, float y, float w, float h, std::int32_t hp, std::int32_t hp_max, std::int32_t shield,
                         std::uint8_t shield_sub, gfx::Rgba colour, bool ticks);
    void draw_portraits(NetClient& net, gfx::Ui& ui);
    void draw_tooltip(NetClient& net, gfx::Ui& ui);
    void draw_rewards(NetClient& net, double now_s);
    void draw_mix_labels(NetClient& net, double now_s);  // [U-640] skills that met: "Firestorm — strong +40%" at the spot
    void center_on(float x, float y);
    void draw_bottom_panel(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_skill_tooltip(NetClient& net, int slot, float x, float y, bool alt, bool plus);
    void draw_buffs(NetClient& net, float x, float y, double since);
    // announce.cpp [U-262][U-263]
    void draw_announcements(NetClient& net, double now_s);
    void draw_death_recap(NetClient& net, double now_s);
    void test_recap(NetClient& net);  // [U-626] EM_DEATH_RECAP: hits from the first enemy champion (to look at the window)
    void announce_text(NetClient& net, const net::NetAnnounce& a, std::string& title, std::string& line, std::string& voice) const;
    [[nodiscard]] std::string unit_label(NetClient& net, std::uint32_t id) const;
    // [U-655] mine = one of my own hits (the skill is mine; src is the unit I hit)
    [[nodiscard]] std::string recap_source(NetClient& net, const net::NetRecapHit& h, bool mine = false) const;
    [[nodiscard]] std::string recap_who(NetClient& net, const net::NetRecapHit& h) const;  // [U-302]
    [[nodiscard]] const SkillDef* recap_skill(NetClient& net, const net::NetRecapHit& h, bool mine = false) const;
    SDL_Texture* recap_icon(NetClient& net, const net::NetRecapHit& h, bool mine = false);  // [U-335]
    void play_voice(const std::string& id);
    bool icon_button(gfx::Ui& ui, float x, float y, float size, std::string_view label, std::string_view key, bool active);
    void cast_at_cursor(NetClient& net, int slot);
    [[nodiscard]] const SkillDef* skill_of(const NetClient& net, int slot) const;
    [[nodiscard]] const DrawUnit* unit_at(float wx, float wy, bool enemies_only, bool champions_only = false) const;
    [[nodiscard]] gfx::Rgba team_colour(int team) const;

    SDL_Renderer* r_;
    Settings& set_;
    Resources& res_;
    Audio& audio_;
    SDL_Texture* map_tex_ = nullptr;
    SDL_Texture* fog_tex_ = nullptr;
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
        struct Key { double t = 0; float cx = 0, cy = 0, zoom = 1, gy = 1, hz = 0; int speed = 100; };
        bool open = false, on = false;
        int tab = 0, turn = -1;            // turn: -1 as usual, 0 not turned, 1 turned
        float gy = 0.78f, hz = 0.62f;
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
    void watch_follow_next();
    void draw_watch_panel(NetClient& net, std::int64_t now_ms, gfx::Ui& ui);  // [U-584] instead of my own panel while watching
    void watch_panels(bool on);  // [U-584] the camera follows the next champion (after the last one: a free camera again)
    float zoom_goal_ = -1, zoom_seen_ = 0;  // [U-584] where the smooth zoom goes (−1 = nowhere); the zoom it left last frame
    void draw_director(NetClient& net, std::int64_t now_ms, gfx::Ui& ui);
    void director_record(NetClient& net);
    int replay_before_pause_ = 100;                   // [X-19]
    std::vector<std::uint32_t> map_raw_;  // the cell each minimap pixel was painted from
    void paint_cell(int x, int y, Cell c);
    VisionMap vis_;
    LightMap light_;
    double last_fog_ = -1;
    gfx::View view_;
    bool cam_lock_ = false;
    bool cam_started_ = false;
    int notice_seen_ = 0;
    std::uint32_t selected_ = 0;   // left-clicked unit → info panel [U-161]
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
    void draw_camp_timers(NetClient& net);  // [U-365]
    int attack_move_ = 0;       // 0 off, 1 anything (D), 2 closest champion only (A) [X-98]
    std::string hint_;
    double hint_t_ = -10;
    // [U-517] practice tool: temporary sizes, saved on request
    std::array<std::int16_t, 12> size_pct_{};
    int model_pct_ = 0, size_slot_ = 1;
    void save_practice_sizes(NetClient& net);
    [[nodiscard]] std::string key_of_slot(int slot) const;
    void hint(std::string h);
    bool shop_opened_ = false;  // [U-619] (the shop opens on "Recommended" the first time)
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
    bool ping_wheel_ = false, swallow_click_ = false;  // [U-246]
    bool emote_wheel_ = false;                         // [U-414]
    std::vector<OwnEmote> my_emotes_;                  // [U-414] my own emotes (custom_emotes/), loaded per match
    bool my_emotes_loaded_ = false;
    [[nodiscard]] int wheel_count() const { return 6 + int(my_emotes_.size()); }
    std::unordered_map<std::uint32_t, std::uint8_t> emote_seen_;  // [U-414] last emote per unit (its sound once)
    // [U-632] where a unit's attacks and skills leave its picture (world units: up from the ground, forward along its facing), and
    // where each flying thing started; fx_raise_ lifts the next drawing (world_pt) while one is drawn
    struct Hand { float up = 40, fwd = 0; };
    std::unordered_map<std::uint32_t, Hand> hand_;
    struct FxStart { float x, y, up, fwd, fx, fy; };
    std::unordered_map<std::uint32_t, FxStart> fx_start_;
    float fx_raise_ = 0;
    net::NetFx from_hand(const net::NetFx& f, float flight_h);  // the copy to draw (moved forward) + fx_raise_ set; flight_h: its usual height
    std::unordered_map<std::uint32_t, SDL_FRect> pic_box_;  // [U-627] the screen box of each unit's picture as drawn last (any camera): unit_at picks by it
    float ping_x_ = 0, ping_y_ = 0;
    std::vector<std::pair<std::uint32_t, std::int64_t>> pings_seen_;
    std::unordered_map<std::uint32_t, std::uint16_t> cc_max_;
    std::unordered_map<std::uint32_t, std::pair<std::uint8_t, std::uint16_t>> cc_last_;  // [U-389] the CC kind / time seen last frame
    std::unordered_map<std::uint32_t, bool> fx_seen_, alive_seen_; // for sounds [U-201]
    // [U-258] model sprites: animation state per unit (walking = its walk phase changed lately; attack = it just hit)
    Sprites sprites_;
    struct AnimMem {
        std::uint64_t seen_status = 0;  // [U-525] ([U-612] 48 kinds)
        std::uint16_t walk = 0;
        double moved = -10, attacked = -10, died = -10, cast_from = -10;
        bool was_alive = true, was_casting = false, was_form = false;  // ([U-639] was_form: transformed last frame)
        double air_from = -10, air_dur = 0.5;  // [U-508] thrown up: since when, for how long
        bool in_air = false;
        bool crit = false;          // [U-486] the last autoattack was a crit
        std::uint32_t attack_n = 0; // [U-486] swings so far (alternating attack / attack2)
        double hit = -10;           // [U-633] when it was last hit (its picture flashes)
        double period = 0;          // [U-667] seconds between its last two swings (its next swing winds up ahead of the hit)
        gfx::Rgba hit_col{};        // … in the colour of what hit it
    };
    std::unordered_map<std::uint32_t, AnimMem> anim_mem_;
    struct AnimKey { std::string name; double t; bool hold, walking; };
    [[nodiscard]] AnimKey anim_key(const net::NetUnit& u, AnimSlot anim, const AnimMem& am, double now_s) const;  // [U-486][U-667] world_draw.cpp
    [[nodiscard]] gfx::Rgba unit_tint(const NetClient& net, const DrawUnit& du, AnimSlot anim, const AnimMem& am, gfx::Rgba tc, double now_s) const;
    std::unordered_map<std::uint32_t, double> fx_born_;
    bool preload_started_ = false;  // [U-505] the models of this match are loaded before it is shown
    int preload_total_ = 0;
    double load_from_ = 0;  // [U-639] when the models started loading
    bool first_paint_ = false;
    PostFx post_;              // [U-501] post-processing of the world
    bool post_tried_ = false;
    SDL_Texture* mask_tex_ = nullptr;      // [U-502] per map cell: r water, g lava (the animated ground shader)
    std::vector<std::uint32_t> mask_px_;
    bool mask_dirty_ = true;
    Particles particles_;                  // [U-503]
    double particles_t_ = 0;
    // [U-459] the programmable skill look: per effect its recent path (trail) + what it leaves when it ends
    struct FxTrack {
        float x = 0, y = 0, r = 0;
        std::uint32_t col = 0;
        std::uint8_t flash = 0, nh = 0;
        std::uint16_t mark_ms = 0;
        std::uint8_t sub = 0;
        double seen = 0;
        std::array<std::pair<float, float>, 12> hist{};
        Shape shape{};               // [U-639] a swing from the caster (line / cone): its flash and mark lie on this shape, not on the caster
        SDL_Texture* pic = nullptr;  // … its own picture (the mark fades it out), drawn along (dx, dy), frame pf of pn
        float dx = 1, dy = 0;
        std::uint8_t pf = 0, pn = 1;
    };
    std::unordered_map<std::uint32_t, FxTrack> fx_track_;
    struct FxMark {
        float x, y, r;
        double t0, dur;
        std::uint32_t col;
        bool flash;  // an expanding ring (start / impact) — otherwise a fading ground mark
        Shape shape{};               // [U-639] not empty: the flash / mark of this exact shape (a swing), with its picture if it has one
        SDL_Texture* pic = nullptr;
        float dx = 1, dy = 0;
        std::uint8_t pf = 0, pn = 1;
    };
    std::vector<FxMark> fx_marks_;
    void draw_fx_look(const net::NetFx& f, const Shape& s, std::uint32_t col, double now_s);
    void draw_fx_marks(double now_s);
    void draw_tethers(NetClient& net, double now_s);
    // [U-614] coreA looks (skill_objects.cpp): the walked path, trails, catchable things, barriers, balls, summons …
    void draw_skill_objects(NetClient& net, double now_s);       // on the ground (under the units)
    void draw_skill_objects_over(NetClient& net, double now_s);  // over the units
    [[nodiscard]] const SkillDef* fx_def(const net::NetFx& f) const;  // a champion skill's effect → its SkillDef
    SDL_Texture* skill_picture(const net::NetFx& f);                    // [U-639] its own picture (or its cast stage's), nullptr = none
    [[nodiscard]] bool mix_label(const net::NetMix& m, std::string& s, std::uint32_t& col) const;  // [U-640] the label of skills that met (false: none)
    void draw_label_band(float x, float bottom, const std::string& s, std::uint32_t col, float alpha, float scale);  // [U-640] a label: a band of its colour
    std::unordered_map<std::string, SDL_Texture*> skill_pics_;          // [U-639] pack | champion | file → picture (nullptr: none)
    [[nodiscard]] const SkillDef* cast_skill(const net::NetUnit& u) const;  // [U-639] what the unit is casting now
    void draw_windups(NetClient& net, double now_s);                    // [U-639] swings being cast: where they will land
    struct Windup { Shape s, sweet; gfx::Rgba col; float q; net::NetFx f; float dx, dy; int frames; };  // (f: the effect it will be — its picture)
    void windups(NetClient& net, double now_s, const std::function<void(const Windup&)>& out);  // [U-639][U-667] each swing being cast, for 2D or 3D
    [[nodiscard]] std::string skill_sheet(const net::NetFx& f) const;  // [U-639] the own picture's file (pack-relative; "" = none)
    [[nodiscard]] net::NetFx look_sized(net::NetFx f) const;           // [U-538] an effect at the size its look is drawn
    struct WalkedPt { double t; float x, y; };
    std::vector<WalkedPt> walked_;
    int sent_companion_ = -1;  // [U-407]
    bool force_quick_ = false; // [U-452] Ctrl + skill with nothing to level
    // [U-639] (a test without a person) EM_CAST="2@3,2@4.2,5@6:0;-400": my champion casts slot 2 at 3 s of the match … towards its
    // spot + (dx, dy) (default 400 to the right); at 1 s it levels up, learns every skill and turns cooldowns off (practice)
    struct TestCast { int slot; double at; float dx, dy; bool sent; };
    std::vector<TestCast> test_casts_;
    double test_t0_ = -1;
    bool test_ready_ = false;
    void run_test_casts(NetClient& net, double now_s);
    std::array<bool, kSkillSlots> cd_was_{};          // [U-444] on cooldown last frame …
    std::array<double, kSkillSlots> cd_ready_t_{};     // … ready since (the flash)
    float info_bottom_ = 0;    // [U-430] bottom of the selected unit's info panel (last frame)
    std::vector<net::NetFx> fx_draw_;                 // [U-389] this frame's effects at their delayed positions
    std::vector<net::NetCompanion> comp_draw_;
    std::vector<std::uint32_t> comp_prev_;  // [U-407] companions seen last frame (a new one plays its call)
    // [U-556] the Realistic look of the elements (realistic_fx.cpp)
    struct WorldPt { float x = 0, y = 0, s = 1, flat = 1; bool ok = false; };
    [[nodiscard]] WorldPt world_pt(float x, float y, float h) const;
    void real_puff(float x, float y, float h, float rad, gfx::Rgba c, bool add);
    void real_ground(float x, float y, float rad, gfx::Rgba c, bool add);
    void real_ripple(float x, float y, float rad, gfx::Rgba c);
    void real_shard(float x, float y, float height, float width, float lean_x, float lean_y, gfx::Rgba lit, gfx::Rgba dark, gfx::Rgba edge);
    void draw_real(const net::NetFx& f, gfx::Rgba col, double now_s);
    void draw_drawn(const net::NetFx& f, gfx::Rgba col, double now_s);
    void draw_hit_impact(float sx, float sy, float size, gfx::Rgba col, float age, std::uint32_t seed);  // [U-633] screen point, size in px
    void draw_twist(const net::NetFx& f, double now_s);
    void draw_storms(double now_s);
    void draw_comet(std::int64_t real_ms, float horizon, double now_s);  // [U-565] the comet in the sky (horizon < 0: the classic view, no sky)                         // [U-562] dark rainy patches over the map's stormy places
    void draw_sky_bolt(const net::NetFx& f, double now_s);  // [U-562] a natural strike: from high in the sky, from its side
    void draw_volcano(const MapPlace& p, Rgba light = {255, 255, 255, 255});  // [U-638] the mountain, its lava and smoke (classic view and turning camera; light: [U-637] the night / fog over its rock there)
    void draw_lava_rock(const net::NetFx& f);                // [U-638] an eruption's burning rock in the air
    void draw_comet_tint();  // [U-558] the red wash over the scene while the comet is near
    float comet_q_ = 0;      // [U-558] how near the comet is (0 none … 1 its power is on), set by draw_comet each frame
    float comet_update(std::int64_t real_ms);  // [U-667] sets comet_q_; returns how strongly the comet is drawn (0: not there)
    std::unordered_map<std::uint32_t, bool> thunder_heard_;
    std::vector<net::NetFx> sky_bolts_;  // this frame's strikes  // [U-561] the turning ground: spiral cracks going round (every look level)  // [U-558] the drawn look (drawn_fx.cpp)
    [[nodiscard]] bool drawn_fx();                                        // Options, else the pack's fx/style.txt
    std::string fx_style_pack_;
    bool fx_style_drawn_ = true;
    std::unordered_map<std::uint32_t, bool> shard_burst_;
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
    // ---- [U-667] the world in 3D (world3d.cpp; docs/RENDER3D.md phase D): the one 3D renderer draws the ground and everything that
    // stands; what the 2D code lays on the ground goes into a layer the terrain shows (layer_rt_), what it draws standing or in the air
    // (bars, names, effects) into a layer over the picture (top_rt_). Options → Graphics "3D world" (off: the 2D world).
    std::unique_ptr<r3d::Renderer> r3d_;
    bool r3d_ground_ = false, w3d_ = false, terrain_dirty_ = true;
    double r3d_retry_at_ = 0, ground_retry_at_ = 0;  // [U-670] when to try the renderer / its ground textures again (they could not be made)
    int r3d_quality_ = -1;           // the quality the renderer was set to
    r3d::CamInput cam_in_;          // the turning cameras' input (camera_begin)
    r3d::Camera cam3_;              // this frame's camera (window pixels): picking, bars over the heads, the aim
    SDL_Texture* layer_rt_ = nullptr, *top_rt_ = nullptr;
    int layer_w_ = 0, layer_h_ = 0, top_w_ = 0, top_h_ = 0;
    std::pair<double, int> light_sent_{-2, -2};  // the fog fade last given to the renderer
    [[nodiscard]] bool world3d_ready();             // the renderer is up (made the first time it is asked)
    void draw_world3d(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_flying(double now_s);  // what flies (skills in the air, thrown things): over the picture, in every camera
    SDL_Texture* layer_target(SDL_Texture*& t, int& tw, int& th, int w, int h);  // a clear target texture of this size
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
    std::unordered_map<std::uint32_t, std::pair<std::size_t, std::string>> skin3d_;  // unit → the size of the picture it was found by, its skin
    // a unit's 3D state: what it plays (render-time animation), the way it faces (turned smoothly), the pose held while frozen
    struct Unit3D {
        r3d::AnimState st;
        float yaw = 0;
        bool turned = false;
        double frozen = -1;
        r3d::Vec3 foot, top;            // [U-627] its body as drawn (picking: a capsule from the feet to the head)
        float radius = 0;
        std::uint64_t drawn = 0;        // the frame it was drawn in
        bool far = false;               // drawn by its far model (lod3d) last frame
    };
    std::uint64_t frame3d_ = 0;
    [[nodiscard]] bool want3d() const;  // the 3D world is wanted (Options; EM_WORLD3D=0 / 1 in a test)
    // [U-647][U-667] D7: champion select's stage: the real animated model (models3d/<champion>.glb) through a renderer of its own (a stage:
    // no sky, a clear background); none yet: the sprite path. Returns the model's box on the screen ({}: no 3D model)
    std::unique_ptr<r3d::Renderer> lobby3d_;
    double lobby3d_retry_at_ = 0, lobby_pumped_ = -1;  // [U-670] when to try it again; [U-669] the frame it made models in
    std::map<std::pair<long, long>, int> lobby_last3d_;  // [U-669] the model each place of the stage showed last
    bool lobby3d_ready(double now_s);
    int lobby_load3d(int champ, const std::string& skin);
    std::unordered_map<std::string, int> lobby_m3d_;
    std::map<std::pair<long, long>, r3d::AnimState> lobby_anim_;
    SDL_FRect lobby_model3d(int champ, const std::string& skin, float x, float feet_y, float px_per_m, float max_w, double now_s, std::uint8_t shade,
                            std::string_view anim, double anim_at);
    float pick_sx_ = 0, pick_sy_ = 0;   // [U-667] the screen point the player points at (the cursor, or the cross)
    [[nodiscard]] bool ground_hit(const r3d::Ray& ray, float reach, r3d::Vec3& at) const;  // where a ray meets the terrain (within reach units)
    std::unordered_map<std::uint32_t, Unit3D> u3d_;
    std::vector<r3d::JointRows> rows3d_;
    // [U-667] unit du as its 3D model (given to the renderer): k = what it does, lift / tilt (thrown up), tint (its statuses), mounted
    // (on its companion), size (× metres → units with kUnitsPerMetre), fall (a destroyed building sinking), skin (skin3d). Returns its box on the screen.
    SDL_FRect unit3d(const DrawUnit& du, const AnimKey& k, const AnimMem& am, float lift, float tilt, gfx::Rgba tint, bool mounted, float size,
                     float fall, const std::string& skin, double now_s);
    void unit_ground3d(NetClient& net);  // the units' soft shadows and hitboxes on the ground layer
    // [U-667] phase C in the game: the skills' effects as 3D geometry (render3d effects.*), between the renderer's begin and end
    void effects3d(NetClient& net, double now_s);
    std::vector<r3d::FxHand> hands3d_;                  // [U-632] this frame's hands (unit3d)
    std::unordered_map<int, r3d::FxHandBone> hand_bone_;  // per model: its right arm's fist
    std::unordered_map<std::string, int> fx_pics3d_;    // [U-639] own pictures given to the effects (file → id, -1: none)
    // [U-667] D3: what stands on the map's cells (trees, swamp trees, bushes, rocks, icebergs) as instances, kept per 32 × 32 chunk and
    // made again only where cells changed; the cells walled by skills (drawn every frame: segments take some of them)
    struct Static3D { int model; r3d::Instance in; float fade = 0; };  // fade: [U-667] where it starts to fade out behind the champion / in first person (0: never)
    std::vector<std::vector<Static3D>> cells3d_;
    std::vector<std::vector<std::pair<int, int>>> walls3d_;
    std::vector<std::uint32_t> cells3d_raw_;
    bool cells3d_trees_ = true;
    void cells3d_update(NetClient& net);
    void cell3d(NetClient& net, int x, int y, std::vector<Static3D>& out, std::vector<std::pair<int, int>>& walls);
    void statics3d(NetClient& net, double now_s);  // everything that stands besides the units
    // a building's or a minion's model: its nation's look (<kind>_fire / _earth), the common one, any nation's (-1: none)
    [[nodiscard]] int nation3d(const std::string& kind, int team);
    // a model standing at (x, y) `lift` over the ground, facing (fx, fy) ((0, 0): towards the camera), k × metres → units; none in
    // models3d/: the placeholder ph, ph_m metres big; anim (a moving model) at the moment t. Returns its box on the screen.
    SDL_FRect stand3d(int model, Ph ph, r3d::Vec3 ph_m, float x, float y, float lift, float fx, float fy, float k, gfx::Rgba tint = {255, 255, 255, 255},
                      std::string_view anim = {}, double t = 0);
    [[nodiscard]] static float unit_height(const net::NetUnit& u);  // a unit's height (units, at 100 %) when it has no model
    // [U-663] THE way to draw any model that stands on the map — units, minions, monsters, companions, buildings, shops, decor, trees,
    // rocks, icebergs — in every camera (ENGINE-EXTRAS.md [X-296]): sheet s, animation anim at t s (hold = stay on the last frame), the
    // foot point (x, y) lift units up, facing (fx, fy) ((0, 0) = towards the camera), k its size; picks the side and the camera height
    // it is seen from. Returns the screen box of its picture (picking).
    SDL_FRect draw_model(const SpriteSheet& s, const std::string& anim, double t, bool hold, float x, float y, float lift, float fx, float fy, float k,
                         gfx::Rgba tint = {255, 255, 255, 255});
    [[nodiscard]] static std::pair<float, float> cell_turn(int x, int y);  // [U-663] the facing of a cell's tree / rock
    // [U-637][U-663] a convex wall block in the turning camera (client/mesh3d.hpp): (x, y) its middle, its +y turned to (fx, fy)
    void draw_mesh(const Mesh3D& m, float x, float y, float fx, float fy, gfx::Rgba tint = {255, 255, 255, 255});
    struct MeshPt { float x, y, wx, wy, wh; bool ok; };
    std::vector<MeshPt> mesh_pts_;
    // the turning camera gathers the wall blocks and grass blades (no picture) and draws them in one call: hundreds of grass tufts as
    // single calls cost more than the drawing itself. Anything drawn another way flushes it first.
    std::vector<SDL_Vertex> mesh_batch_;
    void flush_meshes();
    Mesh3D lump_;                          // a wall block, built for each one drawn
    // [U-659][U-660] anything built that stands on the map (turrets, inhibitors, nexus, the air temple, the shops, the secret shop …):
    // the model `kind` of `team` (nation_sheet; Team::Neutral = one look) at the foot point (x, y), k its size, through draw_model, turned
    // as the classic view shows it (3/4); a soft shadow under it; fall 0…1 = how far a destroyed one has sunk. Returns its screen box
    // (for building_hit).
    SDL_FRect draw_building(const std::string& kind, int team, float x, float y, float k, gfx::Rgba tint = {255, 255, 255, 255}, float fall = 0);
    // [U-541][U-659] a building's look for its nation (<kind>_fire / <kind>_earth), else the one for every team (<kind>); id = the one found
    const SpriteSheet* nation_sheet(const std::string& kind, int team, std::string& id);
    // [U-660] a click on a building: within `reach` world units of its foot point (x, y) on the ground, or on its drawn box (screen mx, my)
    [[nodiscard]] static bool building_hit(const SDL_FRect& box, float x, float y, float reach, float wx, float wy, float mx, float my);
    // [U-617][U-659] shop i, a building like the others, its name over it: i 0 / 1 = that team's shop, [U-657] i ≥ 2 = a secret shop
    // (Dota-like: the map's secret_shops and their mirrors); shop_at = its foot point, shop_count = how many this match has
    void draw_shop(int i, gfx::Rgba tint = {255, 255, 255, 255});
    [[nodiscard]] std::pair<float, float> shop_at(int i) const;
    [[nodiscard]] int shop_count() const;
    std::vector<SDL_FRect> shop_box_;  // [U-659] each shop's screen box as drawn this frame (any camera): a click on mine or a secret one opens the shop
    struct RockSize { std::uint32_t hash; float radius, height; };
    [[nodiscard]] static RockSize rock_size(int x, int y, bool berg);
    void draw_rock(int x, int y, bool berg, gfx::Rgba tint = {255, 255, 255, 255});  // [U-611][U-663] a map rock / iceberg (its model)
    [[nodiscard]] float building_turn() const { return classic_view_.flip ? -1.f : 1.f; }  // [U-637] the side the classic view shows (sheet direction 1)
    [[nodiscard]] gfx::Rgba cell_light(float wx, float wy) const;  // [U-637] the night / fog over a place, as a tint (the turning camera's standing things)
    FaceTrack face_;                 // [U-551]
    float cam_yaw_ = 0, cam_pitch_ = 0.32f, base_bearing_ = 0, cam_unit_scale_ = 1.f, cam_zoom_ = 1.f;
    gfx::View classic_view_;
    bool cam3d_was_ = false;
    bool cam_yaw_set_ = false, cam_captured_ = false;
    float aim_x_ = 0, aim_y_ = 0;
    int stopped_arrows_ = 1;
    bool mouth_was_ = false;
    double next_arrow_ms_ = 0;
    SDL_Texture* ground_rt_ = nullptr;
    // what stands on the map in the turning camera, far ones first; i = the decor index / the shop (draw_shop) / the wall segment / the cell / the volcano's index in map_places
    enum class UpKind : std::uint8_t { Tree, Bush, Decor, Shop, Rock, Berg, WallCell, Segment, SwampTree, Volcano, Pickup, Companion, Portal };  // ([U-637] rocks, icebergs, walls; [U-638] swamp trees, volcanoes; [U-663] runes / items / couriers, companions, the spirit portals)
    struct Upright { float s; UpKind kind; float x, y; float size; int i; };
    std::vector<Upright> uprights_;
    std::size_t upright_next_ = 0;
    void camera_begin(NetClient& net, const DrawUnit* mine);
    void draw_3d(NetClient& net, double now_s, gfx::Ui& ui);
    void draw_sky(const SkyState& sky, float horizon, double now_s);  // [U-645]
    void camera_input(NetClient& net, double now_s, gfx::Ui& ui);
    void arrow_control(NetClient& net, double now_s, bool up, bool down, bool left, bool right, bool stop_held);
    void uprights_until(NetClient& net, float scale);
    void collect_uprights(NetClient& net, float gcx, float gcy);  // [U-637] what stands around (gcx, gcy), far first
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
    void draw_companions(double now_s);  // [U-399] when an effect was first seen (rise animations)
    void draw_companion(std::size_t i, double now_s, Rgba light);  // [U-663] comp_draw_[i] standing: its model (draw_model), its name
    void draw_portal(int i, Rgba light = {255, 255, 255, 255});    // [U-350][U-663] spirit portal i (0 / 1): its stone ring (a model) and its light column
    [[nodiscard]] std::pair<float, float> portal_at(int i) const;
    void light_column(float x, float y, float half, Rgba outer, Rgba core);  // [U-663] a standing column of light (portals), in every camera
    // [U-259] my events → sounds
    int snd_level_ = 0, snd_items_ = -1, snd_gold_ = 0, snd_notice_ = -1;
    bool snd_recall_ = false, snd_welcome_ = false, snd_end_ = false;
    [[nodiscard]] const DrawUnit* me_unit() const;
    std::uint32_t me_id_ = 0;
    bool source_ice_ = false;  // [U-293]
    float shop_x_ = -1, shop_y_ = -1, shop_dx_ = 0, shop_dy_ = 0;  // [U-342] where the shop window is (dragged)
    bool shop_drag_ = false;
    std::uint8_t my_team_ = 0;
    [[nodiscard]] std::string model_id(const net::NetUnit& u) const;
    std::vector<std::uint8_t> cloud_cells_;                         // [U-241]
    bool expand_stats_ = false;                                     // C [U-238]
    ItemBrowser shop_;                                              // [U-220]
    int panel_page_ = 0;                                            // 0 stats, 1 runes / loadout [U-238]
};

}  // namespace em
