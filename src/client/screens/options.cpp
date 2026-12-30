#include "game/match/pipeline.hpp"
#include "client/votes.hpp"
// [U-99][U-163][U-165][U-201][U-207][U-208][U-239] Options — also live inside a match (Esc menu).
#include <format>

#include "client/app.hpp"
#include "client/presentation.hpp"
#include "client/locale.hpp"
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
#include "client/rvc_catalog.hpp"
#include "client/rvc_setup.hpp"
#endif

namespace em {

using namespace gfx;

// [U-571] back to the defaults: one page, or everything (generated from the fields each page shows)
void reset_options_page(Settings& s, int page) {
    const Settings d;
    switch (page) {
        case 0: s.attack_move_hint = d.attack_move_hint; s.attack_move_style = d.attack_move_style; s.swing_move = d.swing_move; s.attack_timer_bar = d.attack_timer_bar; s.last_hit_marker = d.last_hit_marker;  // [U-765]
            s.load_min_s = d.load_min_s;
            s.load_max_s = d.load_max_s;
            s.load_pauses = d.load_pauses;
            s.load_pause_mode = d.load_pause_mode;
            s.pause_mode = d.pause_mode;
            s.surrender_pct = d.surrender_pct;
            s.surrender_enemy_yes = d.surrender_enemy_yes;
            s.hit_stop = d.hit_stop; s.hit_stop_ms = d.hit_stop_ms; s.hit_flash = d.hit_flash; s.hit_flash_pct = d.hit_flash_pct; s.hit_flash_ms = d.hit_flash_ms;
            s.hit_sound = d.hit_sound; s.hit_sound_vol = d.hit_sound_vol; s.hit_lean = d.hit_lean; s.hit_lean_deg = d.hit_lean_deg; s.hit_lean_ms = d.hit_lean_ms;
            s.attack_move_cursor = d.attack_move_cursor; s.system_cursor = d.system_cursor; s.auto_attack = d.auto_attack; s.auto_level = d.auto_level; s.both_buttons_center = d.both_buttons_center; s.champs_only_toggle = d.champs_only_toggle; s.pick_by_picture = d.pick_by_picture; s.companion = d.companion; s.force_own_skins = d.force_own_skins; s.map_side = d.map_side; s.minimap = d.minimap; s.predict_move = d.predict_move; s.ruleset = d.ruleset; s.server_skins_only = d.server_skins_only; s.show_chat = d.show_chat; s.chat_system = d.chat_system; s.show_names = d.show_names; s.show_other_emotes = d.show_other_emotes; s.show_other_skins = d.show_other_skins; s.skin_see_groups = d.skin_see_groups; s.skin_force_groups = d.skin_force_groups; s.show_rewards = d.show_rewards; s.voice_on = d.voice_on; break;
        case 1: s.confine_mouse = d.confine_mouse; s.fps_limit = d.fps_limit; s.show_perf = d.show_perf; s.vsync = d.vsync; s.stable_frames = d.stable_frames; s.window = d.window; s.ui_scale = d.ui_scale; s.phone_layout = d.phone_layout; break;
        case 2: s.cc_timers = d.cc_timers; s.colourblind = d.colourblind; s.damage_numbers = d.damage_numbers; s.mix_labels = d.mix_labels; s.dev_mode = d.dev_mode; s.hitbox_opacity = d.hitbox_opacity; s.render_quality = d.render_quality; s.resource_pack = d.resource_pack; s.show_paths = d.show_paths; s.smooth_fog = d.smooth_fog; s.tree_models = d.tree_models; break;
        case 3: s.vol_ambient = d.vol_ambient; s.vol_effects = d.vol_effects; s.vol_master = d.vol_master; s.vol_music = d.vol_music; s.vol_ui = d.vol_ui; s.vol_voice = d.vol_voice; s.vol_champion = d.vol_champion; break;
        case 4: s.default_keys(), s.default_pad(), s.pad_on = d.pad_on, s.touch_controls = d.touch_controls, s.touch_move = d.touch_move, s.smite_click_attack = d.smite_click_attack, s.smite_aim_assist = d.smite_aim_assist, s.smite_hold_attack = d.smite_hold_attack, s.smite_flat_aim = d.smite_flat_aim; break;  // ([U-690] the Smite-like control)
        case 5: s.quick_cast = d.quick_cast; s.quick_cast_all = d.quick_cast_all; s.cast_queue = d.cast_queue; s.cast_walk_in = d.cast_walk_in; s.cast_range = d.cast_range; s.cast_range_items = d.cast_range_items; break;
        case 6: s.language = d.language; s.voice_follows_text = d.voice_follows_text; s.voice_language = d.voice_language; break;
        case 7: s.fx_bloom = d.fx_bloom; s.fx_glow = d.fx_glow; s.fx_grade = d.fx_grade; s.fx_own_pictures = d.fx_own_pictures; s.fx_particles = d.fx_particles; s.fx_preset = d.fx_preset; s.fx_shadows = d.fx_shadows; s.fx_sharpen = d.fx_sharpen; s.fx_skills = d.fx_skills; s.fx_style = d.fx_style; s.fx_vignette = d.fx_vignette; break;
        case 8: s.arrow_move = d.arrow_move; s.camera_mode = d.camera_mode; s.eyes_first = d.eyes_first; s.eyes_third = d.eyes_third; s.face_camera = d.face_camera; s.face_camera_name = d.face_camera_name; s.face_indicator = d.face_indicator; s.face_down = d.face_down; s.face_eyes_reset = d.face_eyes_reset; s.face_left = d.face_left; s.face_mirror = d.face_mirror; s.face_mouth = d.face_mouth; s.face_mouth_stop = d.face_mouth_stop; s.face_move = d.face_move; s.face_on = d.face_on; s.face_right = d.face_right; s.face_slide = d.face_slide; s.face_slide_turn = d.face_slide_turn; s.face_up = d.face_up; s.hands_on = d.hands_on; s.hands_mode = d.hands_mode; s.hands_indicator = d.hands_indicator; s.gesture_do = d.gesture_do; s.hands_swap = d.hands_swap; s.mouse_look = d.mouse_look; s.turn_map = d.turn_map; s.turn_speed = d.turn_speed; s.zoom_smooth = d.zoom_smooth; s.watch_zoom_smooth = d.watch_zoom_smooth; s.zoom_out_max = d.zoom_out_max; s.cam_tune = d.cam_tune; break;
        case 9:
            s.voice_rvc = d.voice_rvc;
            s.voice_preset = d.voice_preset;
            s.voice_rvc_slot = d.voice_rvc_slot;
            s.voice_rvc_pitch = d.voice_rvc_pitch;
            s.voice_rvc_pins.clear();
            s.face_on = d.face_on; s.voice_beeps = d.voice_beeps; s.voice_mic = d.voice_mic; s.voice_on = d.voice_on; s.voice_volume = d.voice_volume; s.voice_keys_on = d.voice_keys_on; s.voice_keys_device = d.voice_keys_device; s.voice_keys_gate = d.voice_keys_gate; s.voice_keys_do = d.voice_keys_do; s.voice_keys_cal = d.voice_keys_cal; break;
        default: break;
    }
}

// [U-788] Both hosting forms and practice share the same bounds. Type longer times in the number box.
bool App::loading_limits(float x, float& y, float width) {
    bool changed = slider(ren_, ui_, 9107, x, y, width, set_.load_min_s, 0, std::min(net::kLoadMaxS, set_.load_max_s),
                          tr("Minimum loading time (s)"), 0, set_.load_max_s);
    y += 30;
    if (slider(ren_, ui_, 9108, x, y, width, set_.load_max_s, 1, 600, tr("Loading timeout (s)"), 1, net::kLoadLimitS)) {
        set_.load_min_s = std::min(set_.load_min_s, set_.load_max_s);
        changed = true;
    }
    y += 30;
    changed |= vote_options(ren_, ui_, x, y, width, set_.load_pause_mode, set_.pause_mode, set_.surrender_pct, set_.surrender_enemy_yes);
    return changed;
}

void App::options(bool in_game) {
    int w = 0, h = 0;
    gfx::screen_size(ren_, &w, &h);
    // Keep an identical content width for the binding grids on every page.
    // The section index moves above the controls on small displays.
    constexpr const char* pages[] = {"Game", "Window", "Graphics", "Sound", "Controls", "Quick cast", "Language", "Effects", "Camera", "Voice"};
    const float W = float(w), H = float(h);
    const bool side = w >= 936 && h >= 532;
    const float x = (W - 640) / 2 + (side ? 96 : 0);
    const float left = side ? x - 192 : x;
    const float head = in_game ? 12 : std::clamp(H * .045f, 10.f, 52.f);
    const float nav = head + 48;
    const float top = nav + (side ? 0 : 68);
    const float by = H - std::clamp(head + 36, 48.f, 72.f), bot = by - 12;
    if (!in_game) {
        chrome::sheet(ren_, left - 20, head - 9, x + 680 - left, by + 54 - head, with_alpha(chrome::ink, 242));
        const float title = display_text(ren_, left, head, tr("Options"), 240, chrome::paper, 30);
        chrome::rule(ren_, left + title + 22, head + 15, x + 618 - left - title);
    }
    const float pitch = std::min(48.f, (bot - nav) / 10);
    for (int p = 0; p < 10; ++p) {
        const float tx = side ? left : left + 128 * float(p % 5);
        const float ty = side ? nav + pitch * float(p) : nav + 30 * float(p / 5);
        const float tw = side ? 168 : 125, th = side ? pitch-2 : 27;
        const bool current = p == options_page_;
        if (current || hover(ui_,tx,ty,tw,th)) fill_rect(ren_,tx,ty,tw,th,current ? chrome::selected : chrome::raised);
        if (current) fill_rect(ren_,tx,ty,3,th,chrome::jade);
        const float scale = side ? 1.44f : 1.22f;
        text_fit(ren_, tx + 12, ty+th/2 - scale*4, tr(pages[p]), tw-20, hex(current ? 0xc3f6e5 : 0xb5c9cf), scale);
        if (control(ren_,ui_,tx,ty,tw,th)) {
            options_page_ = p;
            bind_wait_ = pad_bind_wait_ = -1;
            options_scroll_ = 0;
            reset_all_armed_ = 0;
            ui_.focus = -1;
        }
    }
    const bool over = hover(ui_, x, top, 640, bot - top);
    if (over) options_scroll_ -= ui_.wheel * 46;
    options_scroll_ = std::clamp(options_scroll_, 0.f, options_max_);
    const bool saved_click = ui_.clicked, saved_right = ui_.rclicked;
    if (!over) ui_.clicked = ui_.rclicked = false;
    const SDL_Rect clip{int(x), int(top), 640, int(bot - top)};
    SDL_SetRenderClipRect(ren_, &clip);
    float y = top + 5 - options_scroll_;
    const bool old_vsync = set_.vsync;
    bool changed = false, window_changed = false;
    auto toggle = [&](std::string_view label, bool& v) {
        const float cy = y+16;
        const bool on_row = over && hover(ui_,x,y,640,32);
        if (on_row) fill_rect(ren_,x,y,640,32,hex(0x193641));
        if (control(ren_,ui_,x,y,640,32)) v = !v, changed = true;
        text_fit(ren_, x+7, cy-5.3f, label, 570, hex(on_row ? 0xffefcf : 0xd8e3e5), 1.33f);
        const Rgba rail = hex(v ? 0x298171 : 0x364b59);
        fill_rect(ren_, x+597,cy-9,22,18,rail);
        for (float end : {597.f,619.f}) fill_circle(ren_,x+end,cy,9,rail);
        fill_circle(ren_,x+(v?619:597),cy,6,hex(v ? 0xbaffe7 : 0x9ab1bd));
        fill_rect(ren_,x,y+32,640,1,hex(0x1c313d));
        y += 34;
    };
    auto section = [&](std::string_view title) {
        text_fit(ren_, x + 6, y + 13, title, 626, chrome::brass, 1.4f);
        const float label = text_w(title, 1.4f);
        if (label < 556) line(ren_, x + label + 24, y + 19, x + 632, y + 19, chrome::line);
        y += 36;
    };
    auto slide = [&](int id, std::string_view label, int& v, int lo, int hi) {
        if (slider(ren_, ui_, id, x, y, 640, v, lo, hi, label)) changed = true;
        y += 30;
    };
    switch (options_page_) {
        case 0: {  // game
            if (!in_game && text_field(ren_, ui_, 1, x, y + 12, 300, set_.name, tr("Nickname"))) changed = true;
            if (!in_game) y += 54;
            toggle(tr("Attack automatically when idle"), set_.auto_attack);
            toggle(tr("Centre camera with both mouse buttons"), set_.both_buttons_center);
            toggle(tr("Toggle champions only instead of holding the key"), set_.champs_only_toggle);
            toggle(tr("Select units by clicking their model"), set_.pick_by_picture);  // [U-616]
            {  // [U-765] autoattacks: the swing, the attack-move, the last-hit marker, the hit feel
                section(tr("Autoattacks"));
                if (button(ren_, ui_, x, y, 640, 26, set_.swing_move == 0 ? tr("Moving cancels the attack windup")
                                                                          : tr("Finish the attack before moving"), false))
                    set_.swing_move = 1 - set_.swing_move, changed = true;
                y += 30;
                toggle(tr("Show attack timer under my health bar"), set_.attack_timer_bar);
                const auto attack_key = set_.key_name(Action::AttackMoveChamp);
                const auto attack_label = set_.attack_move_style == 3 ? trf("{} to attack the closest enemy in range", attack_key)
                    : set_.attack_move_style == 2 ? trf("{} + click to attack the enemy closest to me", attack_key)
                    : set_.attack_move_style == 0 ? trf("Attack-move with {} + click near the target", attack_key)
                    : trf("Instant attack-move ({} for champions, {} for all)", attack_key, set_.key_name(Action::AttackMoveAny));
                if (button(ren_, ui_, x, y, 640, 26, fit_text(attack_label, 630), false))
                    set_.attack_move_style = (set_.attack_move_style + 1) % 4, changed = true;
                y += 30;
                if (set_.attack_move_style == 0 || set_.attack_move_style == 2)
                    toggle(tr("Show the attack-move prompt by the cursor"), set_.attack_move_hint);
                const bool free_keys = set_.kite_keys_free();
                const bool kite = set_.kite_layout();
                const auto kite_label = free_keys ? tr("Tab attacks the nearest enemy in range · Hold Caps Lock for scores")
                                                  : tr("Rebind Tab or Caps Lock in Controls first");
                if (button(ren_, ui_, x, y, 640, 26, fit_text(kite_label, 630), kite, free_keys)) {
                    set_.set_kite_layout(!kite);
                    changed = true;
                }
                y += 30;
                if (set_.attack_move_style == 1) toggle(tr("Attack-move: the enemy nearest the cursor (off = nearest to me)"), set_.attack_move_cursor);  // [U-303]
                const bool server_off = in_game && !net_.last_hit_ok;
                toggle(server_off ? tr("Last-hit marker (disabled on this server)") : tr("Mark minions I can finish in one hit"),
                       set_.last_hit_marker);
                section(tr("Attack feedback"));
                toggle(tr("Brief pause on impact"), set_.hit_stop);
                if (set_.hit_stop) slide(9101, tr("Hit-stop (ms)"), set_.hit_stop_ms, 10, 300);
                toggle(tr("Flash on the target"), set_.hit_flash);
                if (set_.hit_flash) slide(9102, tr("Flash strength %"), set_.hit_flash_pct, 5, 100), slide(9103, tr("Flash (ms)"), set_.hit_flash_ms, 20, 600);
                toggle(tr("Stronger hit sound"), set_.hit_sound);
                if (set_.hit_sound) slide(9104, tr("Hit sound volume %"), set_.hit_sound_vol, 5, 200);
                toggle(tr("Target recoil"), set_.hit_lean);
                if (set_.hit_lean) slide(9105, tr("Lean (degrees)"), set_.hit_lean_deg, 1, 45), slide(9106, tr("Lean (ms)"), set_.hit_lean_ms, 30, 600);
            }
            section(tr("New practice and hosted games"));
            if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Systems (practice / hosting)"), tr(kRuleSetNames[std::clamp(set_.ruleset, 0, int(RuleSet::Count) - 1)])), false))
                set_.ruleset = (set_.ruleset + 1) % int(RuleSet::Count), changed = true;  // [U-416]
            y += 30;
            if (loading_limits(x, y, 640)) changed = true;
            toggle(tr("Allow players to pause the start"), set_.load_pauses);
            section(tr("Match preferences"));
            toggle(tr("Use the system cursor"), set_.system_cursor);  // [U-727]
            {  // [U-407] the travel companion that comes when you recall (B)
                if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Travel companion (recall)"), tr(kCompanionNames[std::size_t(set_.companion)])), false))
                    set_.companion = (set_.companion + 1) % int(CompanionKind::Count), changed = true;
                y += 30;
            }
            if (const char* const kSide[] = {"As the map says", "Always", "Never"};  // [U-532]
                button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("My base at the bottom of the screen"), tr(kSide[std::clamp(set_.map_side, 0, 2)])))) {
                set_.map_side = (set_.map_side + 1) % 3, changed = true;
            }
            y += 30;
            toggle(tr("Predict movement locally"), set_.predict_move);  // [X-02]
            toggle(tr("Voice chat with my team (hold K to talk)"), set_.voice_on);  // [X-23]
            toggle(tr("Show other players' own emotes"), set_.show_other_emotes);  // [U-414]
            toggle(tr("Auto-level using my loadout"), set_.auto_level);  // [U-324]
            toggle(tr("Show gold / XP gains on kills"), set_.show_rewards);
            toggle(tr("Show nicknames"), set_.show_names);
            toggle(tr("Chat"), set_.show_chat);
            toggle(tr("Lobby chat: show the system messages"), set_.chat_system);  // [U-737] (the switch in the chat box too)
            toggle(tr("Minimap"), set_.minimap);
            // [fin-ui][U-98] skins: by group (allies / enemies / listed nicknames), per champion (champion select), per server
            section(tr("Skins"));
            toggle(tr("Show other players' own skins"), set_.show_other_skins);
            toggle(tr("Force my selected skins"), set_.force_own_skins);
            toggle(tr("Only server-native skins"), set_.server_skins_only);
            {
                const char* kGroup[] = {"allies", "enemies", "listed nicknames"};
                auto group_row = [&](std::string_view label, std::uint8_t& mask) {
                    text(ren_, x, y + 6, fit_text(tr(label), 200), {200, 200, 210});
                    for (int g = 0; g < 3; ++g)
                        if (button(ren_, ui_, x + 210 + float(g) * 144, y, 138, 26, tr(kGroup[g]), (mask >> g) & 1)) mask ^= std::uint8_t(1 << g), changed = true;
                    y += 30;
                };
                group_row("Skins I see of:", set_.skin_see_groups);
                group_row("My skins forced on:", set_.skin_force_groups);
                y += 16;  // (the field's label is drawn above it)
                text_field(ren_, ui_, 61, x, y, 420, skin_nick_edit_, tr("Listed nickname (Enter adds / removes it)"));
                const bool add = button(ren_, ui_, x + 430, y, 120, 26, tr("Add / remove"));
                if (!skin_nick_edit_.empty() && (ui_.enter || add)) {
                    if (auto it = std::ranges::find(set_.skin_nicks, skin_nick_edit_); it != set_.skin_nicks.end()) set_.skin_nicks.erase(it);
                    else set_.skin_nicks.push_back(skin_nick_edit_);
                    skin_nick_edit_.clear(), changed = true;
                }
                y += 36;
                std::string listed;
                for (const std::string& n : set_.skin_nicks) listed += (listed.empty() ? "" : ", ") + n;
                text(ren_, x, y + 4, fit_text(tr("Listed:") + " " + (listed.empty() ? "-" : listed), 640), {160, 160, 180});
                y += 24;
                text(ren_, x, y + 4, tr("Skins per server (click = next mode):"), {200, 200, 210});
                y += 24;
                const char* kMode[] = {"my settings above", "players' skins as sent", "my skins on everybody", "server-native only"};
                for (std::size_t i = 0; i < set_.servers.size(); ++i) {
                    ServerEntry& sv = set_.servers[i];
                    if (button(ren_, ui_, x, y, 640, 26, fit_text(std::format("{} {} - {}", i + 1, tr(sv.name), tr(kMode[sv.skin_mode])), 630))) sv.skin_mode = std::uint8_t((sv.skin_mode + 1) % 4), changed = true;
                    y += 30;
                }
                if (set_.servers.empty()) text(ren_, x, y + 4, tr("(no saved servers)"), {160, 160, 180}), y += 24;
            }
            break;
        }
        case 1: {  // window [U-207][U-233]
            const char* modes[] = {"Fullscreen (exclusive)", "Fullscreen (borderless)", "Window"};
            for (int m = 0; m < 3; ++m)
                if (button(ren_, ui_, x + float(m) * 214, y, 208, 28, tr(modes[m]), int(set_.window) == m))
                    set_.window = WindowMode(m), changed = window_changed = true;
            y += 36;
            const bool before = set_.confine_mouse;
            toggle(tr("Keep the mouse inside the game window"), set_.confine_mouse);
            if (before != set_.confine_mouse) window_changed = true;
            toggle(tr("V-sync"), set_.vsync);
            toggle(tr("Stable FPS (when no manual limit is set)"), set_.stable_frames);
            toggle(tr("Show ping and FPS"), set_.show_perf);  // [U-488]
            {  // [U-488] FPS limit: a click = the next step
                constexpr int kLimits[] = {0, 30, 60, 90, 120, 144, 165, 240, 360};
                if (button(ren_, ui_, x, y, 320, 26, std::format("{}: {}", tr("FPS limit"), set_.fps_limit ? std::to_string(set_.fps_limit) : tr(set_.stable_frames ? "by the screen" : "none")), false)) {
                    int i = 0;
                    while (i < int(std::size(kLimits)) && kLimits[i] != set_.fps_limit) ++i;
                    set_.fps_limit = kLimits[(i + 1) % int(std::size(kLimits))];
                    changed = true;
                }
                y += 32;
            }
            {  // [U-771] the size of everything drawn: by the screen, or bigger for a TV across the room
                constexpr int kSizes[] = {0, 100, 125, 150, 175, 200};
                const std::string now = set_.ui_scale ? std::format("{} %", set_.ui_scale) : std::format("{} ({:.0f} %)", tr("by the screen"), ui_scale() * 100);
                if (button(ren_, ui_, x, y, 320, 26, std::format("{}: {}", tr("UI size"), now), false)) {
                    int i = 0;
                    while (i < int(std::size(kSizes)) && kSizes[i] != set_.ui_scale) ++i;
                    set_.ui_scale = kSizes[(i + 1) % int(std::size(kSizes))];
                    changed = true;
                }
                text(ren_, x + 330, y + 6, tr("150 % = TV / large"), {160, 160, 180});
                y += 32;
            }
            toggle(tr("Phone layout of the menus (big buttons)"), set_.phone_layout);  // [U-771]
            text(ren_, x, y + 6, std::format("{}: {}", tr("Renderer"), renderer_name_), {170, 170, 190});
            y += 26;
            break;
        }
        case 2: {  // graphics [U-176][U-198][U-202][U-203][U-204]
            toggle(tr("Developer view (top-down, full hitboxes, no textures)"), set_.dev_mode);
            slide(10, tr("Hitbox shadow opacity %"), set_.hitbox_opacity, 0, 100);
            toggle(tr("Smooth fog of war"), set_.smooth_fog);
            toggle(tr("Damage numbers"), set_.damage_numbers);
            {  // [U-723] the labels of skills that met: small (default), the whole line, none
                constexpr const char* kMix[] = {"OFF", "SMALL", "ON"};
                if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Group-bending labels"), tr(kMix[std::clamp(set_.mix_labels, 0, 2)])), false))
                    set_.mix_labels = (set_.mix_labels + 1) % 3, changed = true;
                y += 32;
            }
            toggle(tr("Crowd-control timers above units"), set_.cc_timers);
            toggle(tr("Path lines (mine and allies')"), set_.show_paths);
            toggle(tr("Tree and bush models"), set_.tree_models);
            {  // [U-502] quality = resolution: the original at the top, the others are scaled-down versions of it
                constexpr const char* kQ[] = {"Low (33 %)", "Medium (50 %)", "High (75 %)", "Highest (100 %, the original)"};
                if (button(ren_, ui_, x, y, 520, 26, std::format("{}: {}", tr("Graphics quality"), tr(kQ[std::clamp(set_.render_quality, 0, 3)])), false))
                    set_.render_quality = (set_.render_quality + 1) % 4, changed = true;
                y += 32;
            }
            toggle(tr("Colourblind team colours"), set_.colourblind);
            // resource packs [U-97][U-197][U-478]: switch packs on, put them in order — like Minecraft, a file in a pack
            // higher in the list wins; "default" (and the game version's / map's packs) are always under them
            text(ren_, x, y + 6, tr("Resource packs (first = wins):"), {200, 200, 210});
            y += 28;
            {
                std::vector<std::string> order = Resources::split_packs(set_.resource_pack);
                bool edit = false;
                for (std::size_t i = 0; i < order.size(); ++i) {  // the active packs, in order
                    text(ren_, x + 10, y + 6, std::format("{}. {}", i + 1, order[i]), {230, 230, 160});
                    if (i > 0 && button(ren_, ui_, x + 300, y, 30, 24, "^")) std::swap(order[i], order[i - 1]), edit = true;
                    if (i + 1 < order.size() && button(ren_, ui_, x + 334, y, 30, 24, "v")) std::swap(order[i], order[i + 1]), edit = true;
                    if (button(ren_, ui_, x + 368, y, 70, 24, tr("off"))) order.erase(order.begin() + std::ptrdiff_t(i)), edit = true;
                    y += 28;
                    if (edit) break;
                }
                float px = x + 10;
                for (const std::string& p : res_.packs())  // the others: click to add (at the top)
                    if (p != "default" && std::ranges::find(order, p) == order.end()) {
                        if (!edit && button(ren_, ui_, px, y, 150, 24, "+ " + p)) order.insert(order.begin(), p), edit = true;
                        px += 156;
                    }
                text(ren_, px + 4, y + 5, tr("then: version pack, map pack, default"), {140, 140, 160});
                y += 30;
                if (edit) {
                    std::string s;
                    for (const std::string& p : order) s += (s.empty() ? "" : ",") + p;
                    set_.resource_pack = s.empty() ? "default" : s;
                    res_.init(ren_, set_.resource_pack);
                    changed = true;
                }
            }
            break;
        }
        case 7: {  // [U-502] effects: separate from the quality; a preset, or each one by hand
            text(ren_, x, y + 6, set_.fx_preset == 5 ? tr("Custom") : tr("Preset:"), {200, 200, 210});
            constexpr const char* kP[] = {"None", "Low", "Medium", "High", "Best"};  // [U-556]
            for (int p = 0; p < 5; ++p)
                if (button(ren_, ui_, x + 90 + float(p) * 110, y, 104, 26, tr(kP[p]), set_.fx_preset == p)) set_.apply_fx_preset(p), changed = true;

            y += 36;
            auto fx = [&](std::string_view label, bool& v) {
                const bool before = v;
                toggle(label, v);
                if (v != before) set_.fx_preset = 5;
            };
            fx(tr("Soft shadows under units"), set_.fx_shadows);
            fx(tr("Glow around skills"), set_.fx_glow);
            fx(tr("Bloom (bright things glow)"), set_.fx_bloom);
            fx(tr(sky_enabled() ? "Colours (contrast, saturation, day / night tint)" : "Colours (contrast, saturation)"), set_.fx_grade);
            fx(tr("Vignette (darker screen edges)"), set_.fx_vignette);
            fx(tr("Sharpening"), set_.fx_sharpen);
            constexpr const char* kD[] = {"off", "low", "medium", "high", "best"};
            if (button(ren_, ui_, x, y, 640, 24, std::format("{}: {}", tr("Look of skills"), tr(kD[std::clamp(set_.fx_skills, 0, 4)])))) set_.fx_skills = (set_.fx_skills + 1) % 5, set_.fx_preset = 5, changed = true;  // [U-523]
            y += 27;
            {  // [U-558] what the best look is: hand-drawn or soft
                constexpr const char* kS[] = {"as the resource pack says", "drawn", "soft", "Animated surfaces"};
                if (button(ren_, ui_, x, y, 640, 24, std::format("{}: {}", tr("Spell style"), tr(kS[std::clamp(set_.fx_style, 0, 3)])))) set_.fx_style = (set_.fx_style + 1) % 4, changed = true;
                y += 27;
            }
            fx(tr("Own pictures and sounds of skills"), set_.fx_own_pictures);
            if (button(ren_, ui_, x, y, 640, 24, std::format("{}: {}", tr("Skill particles"), tr(kD[std::clamp(set_.fx_particles, 0, 4)])), set_.fx_particles > 0))
                set_.fx_particles = (set_.fx_particles + 1) % 5, set_.fx_preset = 5, changed = true;
            y += 27;
            break;
        }
        case 3: {  // sound [U-201]
            slide(20, tr("Master volume"), set_.vol_master, 0, 100);
            slide(21, tr("Music"), set_.vol_music, 0, 100);
            slide(22, tr("Effects (skills, hits)"), set_.vol_effects, 0, 100);
            slide(23, tr("Voices"), set_.vol_voice, 0, 100);
            slide(26, tr("Champion voices"), set_.vol_champion, 0, 100);
            slide(24, tr("Ambient"), set_.vol_ambient, 0, 100);
            slide(25, tr("Interface"), set_.vol_ui, 0, 100);
            text(ren_, x, y + 6, tr("Skill sounds are heard only within hearing range, like the sound waves."), {160, 160, 180});
            y += 26;
            if (changed) audio_.set_volumes(set_);
            break;
        }
        case 4: {  // controls [U-165]
            // [U-771] the keys, the gamepad's buttons (one chord per action; LB = the layer: LB + a skill's button levels it up) or touch
            if (button(ren_, ui_, x, y, 200, 26, tr("Keyboard"), controls_tab_ == 0)) controls_tab_ = 0, pad_bind_wait_ = -1;
            if (button(ren_, ui_, x + 206, y, 200, 26, tr("Gamepad"), controls_tab_ == 1)) controls_tab_ = 1, bind_wait_ = -1;
            if (button(ren_, ui_, x + 412, y, 200, 26, tr("Touch"), controls_tab_ == 2)) controls_tab_ = 2, bind_wait_ = pad_bind_wait_ = -1;
            y += 34;
            auto& m = set_.movement;
            const auto show_action = [](Action action) {
                if (!league_combat()) return true;
                return action != Action::TalentTree && action != Action::CourierDeliver &&
                       action != Action::CourierHome && action != Action::CourierBurst;
            };
            int shown_actions = 0;
            if (controls_tab_ != 0) {
                constexpr const char* priorities[] = {"Closest champion", "Lowest health", "Lowest health %"};
                if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Target priority"), tr(priorities[m.priority])), false))
                    m.priority = (m.priority + 1) % 3, changed = true;
                y += 30;
                slide(9280, tr("Aim sensitivity %"), m.aim_speed, 40, 200);
                toggle(tr("Dash along the movement stick when not aiming"), m.dash_move);
            }
            if (controls_tab_ == 2) {
                constexpr const char* kTouch[] = {"auto (phones; a PC once a finger touches the match)", "on", "off"};
                if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Touch controls in a match"), tr(kTouch[std::clamp(set_.touch_controls, 0, 2)])), set_.touch_controls == 1))
                    set_.touch_controls = (set_.touch_controls + 1) % 3, changed = true;
                y += 30;
                constexpr const char* move[] = {"a joystick under the left thumb", "tapping the ground", "a fixed joystick"};
                if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Move by"), tr(move[set_.touch_move])), false))
                    set_.touch_move = (set_.touch_move + 1) % 3, changed = true;
                y += 34;
                if (set_.touch_move != 1) slide(9281, tr("Movement dead zone %"), m.touch_dead, 0, 60);
                for (const char* line : {"Skills: tap = at once (the nearest enemy champion in range, else ahead); drag from the button = aim, lift = cast,",
                                         "back onto the button = cancel. The big button: attack the nearest enemy (champions first).",
                                         "Items: tap one in the panel. HOME = recall, SHOP, SCORE: the panel's buttons. Menu: top left.",
                                         "Watching: one finger drags the camera, two fingers pinch to zoom."}) {
                    text_fit(ren_, x, y, tr(line), 630, {160, 160, 180});
                    y += 14;
                }
                break;
            }
            if (controls_tab_ == 1) {
                slide(9282, tr("Stick dead zone %"), m.pad_dead, 0, 60);
                toggle(tr("Eight-way stick movement (WASD)"), m.eight_way);
                if (m.eight_way) toggle(tr("Rotate movement 45 degrees clockwise"), m.rotate);
                if (button(ren_, ui_, x, y, 220, 26, std::format("{}: {}", tr("Gamepad"), set_.pad_on ? tr("ON") : tr("OFF")), set_.pad_on))
                    set_.pad_on = !set_.pad_on, changed = true;
                y += 32;
                text(ren_, x, y, pad_bind_wait_ >= 0 ? tr("Press the new button (hold LB for the LB layer; Start = keep the old one)") : tr("Click an action, then press a button on the gamepad."),
                     {255, 220, 140}, 1.5f);
                y += 22;
                for (int i = 0; i < kActions; ++i) {
                    if (!show_action(Action(i))) continue;
                    const int row = shown_actions++;
                    const float cx2 = x + float(row % 2) * 324, cy2 = y + float(row / 2) * 22;
                    const std::string label = std::format("{:<26} {}", tr(action_name(Action(i))), pad_bind_wait_ == i ? "..." : pad_chord_label(set_.pad[std::size_t(i)]));
                    if (button(ren_, ui_, cx2, cy2, 318, 21, label, pad_bind_wait_ == i)) pad_bind_wait_ = i;
                    if (ui_.rclicked && hover(ui_, cx2, cy2, 318, 21)) set_.pad[std::size_t(i)] = kPadNone, pad_bind_wait_ = -1, changed = true;
                }
                y += float((shown_actions + 1) / 2) * 22 + 6;
                if (button(ren_, ui_, x, y, 260, 26, tr("Reset all buttons to default"))) set_.default_pad(), changed = true;
                y += 32;
                for (const char* line : {"Left stick: walk. Right stick: aim (held skill: its shape shows; released = cast; LB meanwhile = cancel).",
                                         "LB + a skill's button = level it up. Start = the game menu. Right click on an action = no button.",
                                         "Menus: D-pad / left stick = move between buttons, A = click, B = back, right stick = scroll.",
                                         "Watching: left stick = camera, right stick = zoom, A follow, X vision, Y panels, B camera back, LT / RT speed, RB pause."}) {
                    text(ren_, x, y, tr(line), {160, 160, 180});
                    y += 14;
                }
                break;
            }
            section(tr("Movement"));
            for (int i = 0; i < 2; ++i)
                if (button(ren_, ui_, x + float(i) * 324, y, 316, 29, i ? tr("WASD") : tr("Click to move"), set_.wasd == bool(i)))
                    set_.use_wasd(i != 0), bind_wait_ = -1, changed = true;
            y += 35;
            if (set_.wasd) {
                constexpr const char* directions[] = {"Up", "Left", "Down", "Right"};
                for (int i = 0; i < 4; ++i) {
                    const auto name = bind_wait_ == kActions + i ? "..." : SDL_GetScancodeName(m.key[std::size_t(i)]);
                    if (button(ren_, ui_, x + float(i) * 162, y, 154, 26, std::format("{}   {}", tr(directions[i]), name), bind_wait_ == kActions + i))
                        bind_wait_ = kActions + i;
                }
                y += 32;
                toggle(tr("Left click to attack · hold to repeat"), m.left_attack);
                toggle(tr("Right click casts the first skill"), m.right_skill);
                toggle(tr("Finish attacks before moving"), m.finish_swing);
                toggle(tr("Rotate movement 45 degrees clockwise"), m.rotate);
                slide(9283, tr("Locked camera look-ahead %"), m.look_ahead, 0, 35);
            }
            text(ren_, x, y, bind_wait_ >= 0 ? tr("Press the new key (Esc = keep the old one)") : tr("Click an action, then press a key."),
                 {255, 220, 140}, 1.5f);
            y += 22;
            for (int i = 0; i < kActions; ++i) {
                if (!show_action(Action(i))) continue;
                const int row = shown_actions++;
                const float cx2 = x + float(row % 2) * 324, cy2 = y + float(row / 2) * 22;
                const std::string label = std::format("{:<26} {}", tr(action_name(Action(i))),
                                                      bind_wait_ == i ? "..." : SDL_GetScancodeName(set_.keys[std::size_t(i)]));
                if (button(ren_, ui_, cx2, cy2, 318, 21, label, bind_wait_ == i)) bind_wait_ = i;
            }
            y += float((shown_actions + 1) / 2) * 22 + 6;
            if (button(ren_, ui_, x, y, 260, 26, tr("Reset all keys to default"))) set_.default_keys(), changed = true;
            y += 32;
            {  // [U-690] (sec-smite) the Smite-like mouse control (works where the match allows it: Mech::MouseAttack)
                text(ren_, x, y, tr("Smite-like mouse control"), {255, 220, 150}, 1.5f);
                y += 24;
                toggle(tr("Left click autoattacks where I aim (like Smite)"), set_.smite_click_attack);
                if (set_.smite_click_attack) {
                    constexpr const char* kAssist[] = {"off", "soft", "strong"};
                    if (button(ren_, ui_, x, y, 640, 26, std::format("{}: {}", tr("Autoattack aim assist"), tr(kAssist[std::clamp(set_.smite_aim_assist, 0, 2)])), false))
                        set_.smite_aim_assist = (set_.smite_aim_assist + 1) % 3, changed = true;
                    y += 30;
                    toggle(tr("Hold the button to keep attacking"), set_.smite_hold_attack);
                    toggle(tr("Also with the cursor in the classic and turning cameras"), set_.smite_flat_aim);
                }
                for (const std::string& l : wrap_lines(tr("The cameras behind the champion and first person aim with the cross; without a target near it the shot flies straight and can miss."), 640))
                    text(ren_, x, y + 4, l, {160, 160, 180}), y += 13;
                y += 12;
            }
            for (const char* line : {"Ctrl + skill key = learn / rank up.  Alt + skill / item key = cast on yourself.",
                                     "Ctrl + Space = switch stance.  F1…F12 = camera on teammates.  Ctrl+1…6 = emotes.",
                                     "Ctrl + left click and drag = ping wheel (danger, missing, on my way, assist, bait).",
                                     "Practice: Ctrl+Shift+N no cooldowns, Ctrl+Shift+G gold, Ctrl+Shift+L level up."}) {
                text(ren_, x, y, tr(line), {160, 160, 180});
                y += 14;
            }
            break;
        }
        case 5: {  // quick cast [U-163]
            toggle(tr("Quick cast ALL abilities"), set_.quick_cast_all);
            static const char* names[] = {"P", "Q", "W", "E", "R", "T", "Y (ultimate)", "G (special)", "H (special)"};  // [U-289][U-291]
            // [U-654] beside each key's quick cast: what it does aimed out of range (a click = the next of the three)
            constexpr const char* kRange[] = {"as the switch", "farthest point", "walk into range"};
            const auto range_button = [&](float bx, float bw, const std::string& label, int& m) {
                if (button(ren_, ui_, bx, y, bw, 26, fit_text(std::format("{}: {}", label, tr(kRange[std::clamp(m, 0, 2)])), bw - 10), m != 0))
                    m = (m + 1) % 3, changed = true;
            };
            for (int i = 1; i < kSkillSlots; ++i) {
                bool& q = set_.quick_cast[std::size_t(i)];
                const auto label = i >= int(Slot::F) ? set_.key_name(Action(i - 1)) : names[i];
                if (button(ren_, ui_, x, y, 300, 26, std::format("{} {}: {}", tr("Quick cast"), label, q ? tr("ON") : tr("OFF")), q)) q = !q, changed = true;
                range_button(x + 306, 334, std::format("{} {}", tr("Out of range"), label), set_.cast_range[std::size_t(i)]);
                y += 30;
            }
            text(ren_, x, y + 4, tr("Quick cast = the skill fires at the cursor when the key is pressed (no click)."), {170, 170, 190});
            y += 24;
            toggle(tr("Skill queueing: a skill pressed during a cast goes right after it"), set_.cast_queue);  // [U-580]
            toggle(tr("Out of range: walk into range first (off = cast at the farthest point)"), set_.cast_walk_in);  // [U-581]
            range_button(x, 640, tr("Out of range, item keys (wards)"), set_.cast_range_items);  // [U-654]
            y += 30;
            for (const std::string& l : wrap_lines(tr("Out of range per key: as the switch (bottom bar, key .), always at the farthest point, or always walk into range first."), 640)) {
                text(ren_, x, y + 4, l, {170, 170, 190});
                y += 16;
            }
            break;
        }
        case 6: {  // language [U-239]
            // [U-778] Share one directory scan between text and voice selectors.
            static std::vector<std::string> codes;
            static Uint64 refresh = 0;
            if (const auto now = SDL_GetTicks(); now >= refresh) {
                codes = loc::languages();
                refresh = now + 1'000;
            }
            text(ren_, x, y + 6, tr("Text language:"), {200, 200, 210});
            float lx = x + 200;
            for (const std::string& code : codes) {
                if (button(ren_, ui_, lx, y, 90, 26, code, set_.language == code)) {
                    set_.language = code;
                    loc::load(code);
                    changed = true;
                }
                lx += 96;
            }
            y += 34;
            toggle(tr("Voices in the same language as the text"), set_.voice_follows_text);
            if (!set_.voice_follows_text) {
                text(ren_, x, y + 6, tr("Voice language:"), {200, 200, 210});
                float vx = x + 200;
                for (const std::string& code : codes) {
                    if (button(ren_, ui_, vx, y, 90, 26, code, set_.voice_language == code)) set_.voice_language = code, changed = true;
                    vx += 96;
                }
                y += 34;
            }
            text(ren_, x, y + 6, tr("Add a language: copy lang/pl.txt to lang/<code>.txt and translate the right side."), {160, 160, 180});
            y += 26;
            break;
        }
        case 8: {  // [U-550][U-551][U-552][U-555] the camera, the arrows, control by the face
            constexpr const char* kCam[] = {"Classic", "The map turns", "Behind (like Smite)", "First person"};
            text(ren_, x, y + 6, tr("Camera:"), {200, 200, 210});
            for (int m = 0; m < 4; ++m)  // [fin-ui] two by two: a Polish name was cut in a quarter of the row
                if (button(ren_, ui_, x + 90 + float(m % 2) * 280, y + float(m / 2) * 30, 276, 26, fit_text(tr(kCam[m]), 268), set_.camera_mode == m)) set_.camera_mode = m, changed = true;
            y += 62;
            toggle(tr("Arrows move my champion (up + down = stop, two arrows = diagonal)"), set_.arrow_move);
            toggle(tr("Turning turns the map, not only my base directions"), set_.turn_map);
            slide(80, tr("Mouse look speed %"), set_.mouse_look, 10, 400);
            slide(81, tr("Turning speed (degrees a second)"), set_.turn_speed, 20, 400);
            slide(88, tr("Zoom smoothness, playing"), set_.zoom_smooth, 0, 100);  // [U-584]
            slide(89, tr("Zoom smoothness, watching"), set_.watch_zoom_smooth, 0, 100);
            slide(91, tr("Farthest zoom-out, playing (×)"), set_.zoom_out_max, 2, 20);
            {  // [U-706] every angle of each camera: a tab per camera (first the one in use), its rows, its own defaults
                y += 8;
                text(ren_, x, y, tr("Angles of each camera"), {255, 220, 150}, 1.5f);
                y += 26;
                if (const char* tp = SDL_getenv("EM_CAM_TUNE_PAGE")) cam_tune_page_ = std::clamp(std::atoi(tp), 0, 3);  // (a picture of one camera's rows)
                const int page = cam_tune_page_ < 0 ? std::clamp(set_.camera_mode, 0, 3) : cam_tune_page_;
                for (int m = 0; m < 4; ++m)
                    if (button(ren_, ui_, x + float(m) * 161, y, 157, 24, fit_text(tr(kCam[m]), 150), page == m)) cam_tune_page_ = m;
                y += 30;
                CamTune& t = set_.cam_tune[std::size_t(page)];
                int id = 9100;
                for (const CamField& f : kCamFields) {
                    ++id;
                    if (f.cams & cam_bit(page, false)) slide(id, tr(f.label), t.*f.m, f.lo, f.hi);
                }
                if (changed) clamp_cam_tune(t, cam_bit(page, false));
                if (button(ren_, ui_, x, y, 320, 26, tr("This camera: defaults"), false, t != cam_tune_default(page))) t = cam_tune_default(page), changed = true;
                y += 34;
            }
            for (const std::string& l : wrap_lines(tr("Turn the look: up + down + left / right, or S + left / right. Alt shows the cursor in the cameras that aim with a cross."), 640))
                text(ren_, x, y + 4, l, {160, 160, 180}), y += 13;  // [fin-ui] (wrapped: it was cut off)
            y += 14;
            text(ren_, x, y, tr("Control by the face (a camera)"), {255, 220, 150}, 1.5f);
            y += 26;
            toggle(tr("Control by small movements of the face (off: the tracking program does not run)"), set_.face_on);
            FaceTrack& ft = in_game && view_ ? view_->face() : face_preview_;
            if (!in_game) {
                if (set_.face_on) face_preview_.step(set_, now_s_);
                else face_preview_.stop();
            }
            if (set_.face_on) {
                // [U-635] the live drawing (from the numbers, never the picture) on the right; the hands under it
                const float dx = x + 245, dy = y;
                ft.draw(ren_, dx, dy, 150, now_s_);
                if (set_.hands_on && ft.hands_running()) ft.draw_hands(ren_, dx, dy + 158, 72, 92, now_s_);
                y += set_.hands_on && ft.hands_running() ? 260 : 158;
                // what runs: the camera, the face, how fast
                std::string state;
                if (!ft.running()) state = ft.problem().empty() ? tr("starting...") : tr(ft.problem());
                else if (!ft.camera_open()) state = ft.problem().empty() ? tr("opening the camera...") : tr(ft.problem());
                else state = std::format("{}: {}  -  {}  -  {:.0f} {}", tr("camera open"), ft.camera_name(), ft.ok() ? tr("face seen") : tr("no face seen"), ft.fps(), tr("frames a second"));
                const bool no_em_face = !ft.running() && ft.problem() == "This build has no face tracking (the program em_face is missing)";
                if (!no_em_face) text(ren_, x, y + 4, fit_text(state, 640), ft.ok() ? Rgba{170, 240, 180} : Rgba{255, 200, 140}), y += 20;
                if (set_.hands_on && !ft.hands_problem().empty()) {  // the hands program could not run: the face goes on with em_face
                    text(ren_, x, y + 4, fit_text(no_em_face ? tr("Hand control is off: Python with mediapipe was not found") : tr("Hand control is off: Python with mediapipe was not found - face control works"), 560), {255, 200, 140});
                    if (button(ren_, ui_, x + 560, y, 80, 22, tr("Try again"))) ft.retry();
                    y += 20;
                    text(ren_, x + 12, y + 2, fit_text(tr(ft.hands_problem()), 628), {160, 160, 180});
                    y += 18;
                }
                if (no_em_face) {
                    text(ren_, x, y + 4, fit_text(tr("This build has no face tracking: get a build made with ONNX Runtime (package onnxruntime),"), 640), {255, 170, 130});
                    y += 18;
                    text(ren_, x, y + 4, fit_text(tr("or install Python with mediapipe and opencv and turn on hand control (it tracks the face too)."), 640), {255, 170, 130});
                    y += 20;
                }
                const std::string hint = ft.hint(now_s_);
                text(ren_, x, y + 4, fit_text(!hint.empty() ? hint : tr("Look at the screen, keep still 1 s (the base). Turn or tilt the head to walk that way; back to the middle = stop."), 640),
                     !hint.empty() ? Rgba{255, 230, 120} : Rgba{160, 160, 180});
                y += 24;
                // the camera, by its name
                if (!cameras_listed_) cameras_ = FaceTrack::cameras(), cameras_listed_ = true;
                text(ren_, x, y + 6, tr("Camera:"), {200, 200, 210});
                if (button(ren_, ui_, x + 540, y, 100, 26, tr("Refresh"))) cameras_ = FaceTrack::cameras();
                if (cameras_.empty()) text(ren_, x + 80, y + 6, tr("no camera found"), {255, 170, 130}), y += 30;
                for (std::size_t i = 0; i < cameras_.size(); ++i) {
                    const bool on = set_.face_camera_name.empty() ? int(i) == set_.face_camera : set_.face_camera_name == cameras_[i];
                    if (button(ren_, ui_, x + 80, y, 450, 26, fit_text(cameras_[i], 440), on)) set_.face_camera = int(i), set_.face_camera_name = cameras_[i], changed = true;
                    y += 30;
                }
                if (button(ren_, ui_, x, y, 640, 26, tr("This is my base position now"))) ft.reset_base();
                y += 30;
                // [U-704] the face (with its arrows) and the hands in the match: each can be hidden
                if (button(ren_, ui_, x, y, 316, 26, fit_text(std::format("{}: {}", tr("Face in the match"), set_.face_indicator ? tr("ON") : tr("OFF")), 306), set_.face_indicator))
                    set_.face_indicator = !set_.face_indicator, changed = true;
                if (button(ren_, ui_, x + 324, y, 316, 26, fit_text(std::format("{}: {}", tr("Hands in the match"), set_.hands_indicator ? tr("ON") : tr("OFF")), 306), set_.hands_indicator))
                    set_.hands_indicator = !set_.hands_indicator, changed = true;
                y += 32;
                toggle(tr("Head up / down / sideways = the arrows"), set_.face_move);
                // [U-635] two to a row (the page grew past the screen): a short label, the bar, the number
                const auto half_slide = [&](int col, int id, std::string_view label, int& v, int lo, int hi) {
                    const float hx = x + float(col) * 324;
                    text(ren_, hx, y + 7, fit_text(std::string(label), 120), {210, 210, 220});
                    if (slider_bar(ren_, ui_, id, hx + 124, y, 132, 54, v, lo, hi)) changed = true;
                };
                const auto half_toggle = [&](int col, std::string_view label, bool& v) {
                    if (button(ren_, ui_, x + float(col) * 324, y, 316, 26, fit_text(std::format("{}: {}", label, v ? tr("ON") : tr("OFF")), 306), v)) v = !v, changed = true;
                };
                half_slide(0, 82, tr("Up (degrees)"), set_.face_up, 1, 45), half_slide(1, 83, tr("Down (degrees)"), set_.face_down, 1, 45);
                y += 30;
                half_slide(0, 84, tr("Left (degrees)"), set_.face_left, 1, 45), half_slide(1, 85, tr("Right (degrees)"), set_.face_right, 1, 45);
                y += 30;
                half_toggle(0, tr("Open mouth = S (stop)"), set_.face_mouth_stop), half_slide(1, 86, tr("How open %"), set_.face_mouth, 5, 100);
                y += 30;
                toggle(tr("Moving the head sideways turns (not turning it)"), set_.face_slide_turn);
                slide(87, tr("Sideways counts after (% of the face)"), set_.face_slide, 5, 100);
                toggle(tr("Both eyes closed 3 s = new base position (also 3 s after coming back)"), set_.face_eyes_reset);
                toggle(tr("Mirror (the camera shows me like a mirror)"), set_.face_mirror);
                half_toggle(0, tr("First person: my eyes aim"), set_.eyes_first), half_toggle(1, tr("Third person: my eyes aim"), set_.eyes_third);
                y += 30;
                // [U-567][U-568] the hands
                toggle(tr("Hands (needs Python with mediapipe and opencv; runs together with the face)"), set_.hands_on);
                if (set_.hands_on) {
                    // [U-704] what the hands do: fingers (U-567), gestures, bending moves (U-568)
                    constexpr const char* kModes[] = {"Fold a finger = a key", "Gestures", "Bending moves (experimental)"};
                    for (int m = 0; m < 3; ++m)
                        if (button(ren_, ui_, x + float(m) * 216, y, 208, 26, fit_text(tr(kModes[m]), 200), set_.hands_mode == m)) set_.hands_mode = m, changed = true;
                    y += 32;
                    const char* about = set_.hands_mode == 0 ? "Up + fold a finger: left Q W E R T, right A D F G B. Flat: left levels up, right items 1-5"
                                      : set_.hands_mode == 2 ? "Push Q, sweep W, up E, down R, both hands push Y; levels go up by themselves"
                                                             : "Each gesture does what is set below (click = next, right click = back). A gesture counts once, after a short hold.";
                    for (const std::string& l : wrap_lines(tr(about), 640)) text(ren_, x, y + 2, l, {160, 160, 180}), y += 14;
                    y += 8;
                    if (set_.hands_mode == 1)
                        for (int g = 0; g < kGestures; ++g) {  // two to a row: the gesture, what it does
                            const float gx = x + float(g % 2) * 324;
                            text(ren_, gx, y + 7, fit_text(tr(kGestureNames[g]), 140), {210, 210, 220});
                            std::uint8_t& d = set_.gesture_do[std::size_t(g)];
                            if (button(ren_, ui_, gx + 144, y, 172, 26, fit_text(tr(do_name(d)), 164), d != kDoNothing)) d = do_next(d, 1), changed = true;
                            if (ui_.rclicked && hover(ui_, gx + 144, y, 172, 26)) d = do_next(d, -1), ui_.rclicked = false, changed = true;
                            if (g % 2 == 1 || g == kGestures - 1) y += 30;
                        }
                    toggle(tr("Swap left and right hands"), set_.hands_swap);
                }
            }
            break;
        }
        case 9: {  // [U-553] voice
            toggle(tr("Hear the others"), set_.voice_on);
            constexpr const char* kMic[] = {"Off", "Push to talk", "Always on", "When the camera sees me speak"};
            text(ren_, x, y + 6, tr("Microphone:"), {200, 200, 210});
            for (int m = 0; m < 4; ++m)  // [fin-ui] two by two: "Naciśnij, aby mówić" and "Gdy kamera widzi, że mówię" were cut
                if (button(ren_, ui_, x + 120 + float(m % 2) * 260, y + float(m / 2) * 30, 256, 26, fit_text(tr(kMic[m]), 248), set_.voice_mic == m)) set_.voice_mic = m, changed = true;
            y += 62;
            if (set_.voice_mic == 3 && !set_.face_on) text(ren_, x, y + 2, tr("This needs control by the face on (Camera page)."), {255, 200, 140}), y += 22;
            slide(90, tr("Volume of voices %"), set_.voice_volume, 0, 200);
            toggle(tr("Radio sound at the start and the end"), set_.voice_beeps);
            for (const std::string& l : wrap_lines(trf("{} for nearby voice, {} for team radio. Hold {} to adjust player volume or mute.", set_.key_name(Action::PushToTalk), set_.key_name(Action::TeamRadio), set_.key_name(Action::Score)), 640))
                text(ren_, x, y + 4, l, {160, 160, 180}), y += 13;  // [fin-ui] (wrapped: it was cut off)
            y += 14;
#if !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_IOS)
section(tr("My outgoing voice"));
            constexpr const char* modes[] = {"Original (off)", "By champion", "RVC model", "Built-in"};
            constexpr const char* presets[] = {"Stone", "Ember", "Gale", "Tide"};
            for (int i=0;i<4;++i)
                if (button(ren_,ui_,x+float(i)*161,y,157,30,fit_text(tr(modes[i]),148),set_.voice_rvc==i))
                    set_.voice_rvc=i, changed=true;
            y+=36;
            rvc::poll_setup();
            if (set_.voice_rvc != 0) {
                const bool automatic=set_.voice_rvc==1;
                const auto key = in_game ? rvc::champion_key(net_) : std::string{};
                if (set_.voice_rvc==3) {
                    text_fit(ren_,x,y+4,tr("Built-in effects work locally without a GPU model."),640,chrome::soft,1.2f);
                    y+=25;
                    for (int i=0;i<4;++i)
                        if (button(ren_,ui_,x+float(i)*161,y,157,28,tr(presets[i]),set_.voice_preset==i))
                            set_.voice_preset=i, changed=true;
                    y+=34;
                } else if (automatic) {
                    text_fit(ren_,x,y+4,tr("Uses your assignment, then installed starter voices or a built-in effect."),640,chrome::soft,1.2f);
                    y+=26;
                }
                slide(93,tr("Pitch (semitones)"),set_.voice_rvc_pitch,-24,24);
                if (automatic || set_.voice_rvc==2) {
                    if (button(ren_,ui_,x+510,y,130,28,tr("Refresh"))) rvc::refresh_slots();
                    const auto& models=rvc::slots();
                    const int pin=set_.voice_rvc_pin(key);
                    const int slot=automatic ? (pin>=0 ? pin : rvc::assigned_slot(key)) : set_.voice_rvc_slot;
                    const auto selected=std::ranges::find(models,slot,&rvc::Slot::id);
                    const char* issue=nullptr;
                    const char* hint="Choose a model on this computer";
                    if (automatic && slot==rvc::Selection::effect) hint="No model assigned. Built-in effect selected.";
                    else if (automatic && key.empty()) hint="Select a champion in a match to see its voice.";
                    else if (!rvc::installed()) issue="Local RVC worker unavailable";
                    else if (models.empty()) issue="No local models found";
                    else if (selected==models.end()) issue="Selected model missing. Choose a model below.";
                    else if (automatic) hint="Using your local champion assignment.";
                    text_fit(ren_,x,y+8,tr(issue ? issue : hint),502,issue ? chrome::brass : chrome::jade,1.2f);
                    y+=36;
                    text_fit(ren_,x,y+4,tr("If conversion fails, your microphone audio is not sent."),640,chrome::paper,1.2f);
                    y+=24;
                    if (key.empty()) {
                        text_fit(ren_,x,y+4,tr("Choose RVC model in a match to assign a voice to your champion."),640,chrome::soft,1.2f);
                        y+=24;
                    } else {
                        std::string label=key;
                        if (automatic && slot==rvc::Selection::effect)
                            label+="  /  "+std::string(tr(presets[rvc::character_seed(key)%4u]));
                        else if (selected!=models.end()) label+=std::format("  /  #{}  {}",slot,selected->name);
                        text_fit(ren_,x,y+4,label,640,chrome::paper,1.2f);
                        y+=24;
                        if (!automatic && button(ren_,ui_,x,y,316,28,tr("Use for this champion"),false,selected!=models.end())) {
                            set_.set_voice_rvc_pin(key,slot);
                            set_.voice_rvc=1;
                            changed=true;
                        }
                        if (pin>=0 && button(ren_,ui_,x+324,y,316,28,tr("Remove my assignment"))) {
                            set_.set_voice_rvc_pin(key,-1);
                            changed=true;
                        }
                        if (!automatic || pin>=0) y+=34;
                    }
                    if (!automatic) {
                        for (std::size_t i=0;i<models.size();++i) {
                            const auto& model=models[i];
                            if (y+28>top && y<bot && button(ren_,ui_,x+324*float(i%2),y,316,28,
                                    fit_text(std::format("#{}  {}",model.id,model.name),306),model.id==set_.voice_rvc_slot))
                                set_.voice_rvc_slot=model.id, changed=true;
                            if (i%2==1 || i+1==models.size()) y+=32;
                        }
#if defined(__linux__) || defined(_WIN32)
                        if (!in_game) {
                            y+=4;
                            if (!rvc::installed()) {
                                text_fit(ren_,x,y+4,tr("Optional CUDA setup needs Python 3.11 or 3.12 and downloads several GB."),640,chrome::soft,1.2f);
                                y+=24;
                                if (button(ren_,ui_,x,y,316,28,tr("Install GPU support"),false,!rvc::setup_busy()))
                                    rvc::confirm_install(win_);
                                y+=34;
                            } else {
                                if (!rvc::starters_ready()) {
                                    if (button(ren_,ui_,x,y,316,28,tr("Get five starter voices"),false,!rvc::setup_busy()))
                                        rvc::confirm_starters(win_);
                                    y+=34;
                                }
                                text_fit(ren_,x,y+4,tr("Import an authorized RVC v2 voice. Select its sample rate."),640,chrome::soft,1.2f);
                                y+=24;
                                for (int i=0;i<3;++i) {
                                    const int rate=32000+i*8000;
                                    if (button(ren_,ui_,x+215*float(i),y,210,28,std::format("{} {} kHz",tr("Import"),rate/1000),
                                               false,!rvc::setup_busy())) rvc::confirm_import(win_,rate);
                                }
                                y+=34;
                            }
                        } else {
                            text_fit(ren_,x,y+4,tr("Install GPU support and import voices from the main menu."),640,chrome::soft,1.2f);
                            y+=24;
                        }
                        if (const char* msg=rvc::setup_status()) {
                            text_fit(ren_,x,y+4,tr(msg),640,chrome::brass,1.2f);
                            y+=24;
                        }
#endif
                    }
                } else if (set_.voice_rvc!=3) {
                    text_fit(ren_,x,y+4,tr("Invalid voice setting. Select a mode."),640,chrome::brass,1.2f);
                    y+=24;
                }
            }

#endif
            // [U-705] control by the voice: short sounds = keys
            y += 10;
            text(ren_, x, y, tr("Control by the voice (sounds = keys)"), {255, 220, 150}, 1.5f);
            y += 26;
            toggle(tr("Voice control (off: the microphone stays closed)"), set_.voice_keys_on);
            SoundKeys& vk = in_game && view_ ? view_->voice_keys() : voice_preview_;
            if (!in_game) {
                voice_preview_.step(set_.voice_keys_on, set_.voice_keys_device, set_.voice_keys_gate, set_.voice_keys_cal);
                for (const VoiceSound snd : voice_preview_.rec.take()) voice_preview_.said = int(snd), voice_preview_.said_at = now_s_;
            }
            if (!set_.voice_keys_on) {
                voice_cal_step_ = -1;
                break;
            }
            vk.draw(ren_, x, y, 640, now_s_, vk.said >= 0 ? tr(do_name(set_.voice_keys_do[std::size_t(vk.said)])) : std::string());
            y += 100;
            for (const std::string& l : wrap_lines(tr("Say a short sound: a e o u i y = Q W E R T Y, z = A, s = D, zh (Polish ż, English j) = F, m = G. A pause between two sounds. Higher sensitivity: quieter sounds count too."), 640))
                text(ren_, x, y + 4, l, {160, 160, 180}), y += 14;
            y += 10;
            if (!mics_listed_) mics_ = SoundKeys::devices(), mics_listed_ = true;
            text(ren_, x, y + 6, tr("Microphone:"), {200, 200, 210});
            if (button(ren_, ui_, x + 540, y, 100, 26, tr("Refresh"))) mics_ = SoundKeys::devices();
            if (button(ren_, ui_, x + 120, y, 410, 26, tr("The system's default"), set_.voice_keys_device.empty())) set_.voice_keys_device.clear(), changed = true;
            y += 30;
            for (const std::string& m : mics_) {
                if (button(ren_, ui_, x + 120, y, 410, 26, fit_text(m, 400), set_.voice_keys_device == m)) set_.voice_keys_device = m, changed = true;
                y += 30;
            }
            slide(92, tr("Sensitivity %"), set_.voice_keys_gate, 0, 100);
            // calibration: the player says each sound once; the recogniser keeps his own
            if (voice_cal_step_ >= 0 && !vk.rec.calibrating()) {  // the sound asked for is taken: the next one
                if (++voice_cal_step_ < kSounds) vk.rec.calibrate(VoiceSound(voice_cal_step_));
                else voice_cal_step_ = -1, set_.voice_keys_cal = vk.rec.save_cal(), changed = true;
            }
            if (voice_cal_step_ >= 0) {
                text(ren_, x, y + 4, std::format("{} {}   ({} / {})", tr("Say once, clearly:"), tr(kSoundNames[voice_cal_step_]), voice_cal_step_ + 1, kSounds), {255, 220, 90}, 1.5f);
                if (button(ren_, ui_, x + 540, y, 100, 26, tr("Stop"))) voice_cal_step_ = -1, vk.rec.load_cal(set_.voice_keys_cal);
                y += 32;
            } else {
                if (button(ren_, ui_, x, y, 316, 26, tr("Calibrate: say each sound once"))) voice_cal_step_ = 0, vk.rec.calibrate(VoiceSound::A);
                if (button(ren_, ui_, x + 324, y, 316, 26, tr("Forget my calibration"))) set_.voice_keys_cal.clear(), vk.rec.clear_cal(), changed = true;
                y += 30;
            }
            std::string own;
            for (int i = 0; i < kSounds; ++i)
                if (vk.rec.calibrated(VoiceSound(i))) own += std::string(own.empty() ? "" : " ") + kSoundIds[i];
            text(ren_, x, y + 4, fit_text(std::format("{} {}", tr("My own sounds:"), own.empty() ? tr("none yet (built-in averages)") : own), 640), {160, 160, 180});
            y += 24;
            for (int i = 0; i < kSounds; ++i) {  // what each sound does: two to a row (click = next, right click = back)
                const float sx = x + float(i % 2) * 324;
                text(ren_, sx, y + 7, fit_text(tr(kSoundNames[i]), 140), {210, 210, 220});
                std::uint8_t& d = set_.voice_keys_do[std::size_t(i)];
                if (button(ren_, ui_, sx + 144, y, 172, 26, fit_text(tr(do_name(d)), 164), d != kDoNothing)) d = do_next(d, 1), changed = true;
                if (ui_.rclicked && hover(ui_, sx + 144, y, 172, 26)) d = do_next(d, -1), ui_.rclicked = false, changed = true;
                if (i % 2 == 1) y += 30;
            }
            break;
        }
        default: break;
    }
    {  // [U-592] how far the page can scroll; a bar when it does
        const float content = y + options_scroll_ - top;
        options_max_ = std::max(0.f, content - (bot - top));
        options_scroll_ = std::min(options_scroll_, options_max_);
        SDL_SetRenderClipRect(ren_, nullptr);
        chrome::scroll_mark(ren_, x + 647, top, bot - top, options_scroll_, options_max_);
        if (!over) ui_.clicked = saved_click, ui_.rclicked = saved_right;
    }
    {  // [U-571] the defaults again: this page, or everything (a second click confirms everything)
        if (button(ren_, ui_, x + 220, by, 200, 36, tr("Reset this page"))) reset_options_page(set_, options_page_), changed = true, window_changed = options_page_ == 1;
        if (reset_all_armed_ > 0) --reset_all_armed_;
        if (button(ren_, ui_, x + 430, by, 210, 36, reset_all_armed_ > 0 ? tr("Confirm reset") : tr("Reset all settings"), reset_all_armed_ > 0)) {
            if (reset_all_armed_ > 0) {
                const std::string keep_name = set_.name;
                const std::uint64_t keep_secret = set_.player_secret;  // [U-103] (who I am on servers: a reset made me somebody else)
                auto keep_lists = std::tuple{set_.servers, set_.setups, set_.friends, set_.champs, set_.builds, set_.logins, set_.version, set_.custom_champions, set_.game_loadouts,
                                          set_.own_emotes, set_.skin_nicks, set_.text_muted, set_.voice_muted, set_.voice_gain, set_.hold_saves};
                set_ = Settings{};
                set_.name = keep_name, set_.player_secret = keep_secret;
                std::tie(set_.servers, set_.setups, set_.friends, set_.champs, set_.builds, set_.logins, set_.version, set_.custom_champions, set_.game_loadouts,
                                          set_.own_emotes, set_.skin_nicks, set_.text_muted, set_.voice_muted, set_.voice_gain, set_.hold_saves) = keep_lists;
                set_.default_keys();
                set_.default_pad();
                changed = window_changed = true;
                reset_all_armed_ = 0;
            } else {
                reset_all_armed_ = 240;
            }
        }
    }
    if (changed) set_.save();
    if (window_changed) apply_window();
    if (old_vsync != set_.vsync) SDL_SetRenderVSync(ren_, set_.vsync && !SDL_getenv("EM_NO_VSYNC") ? 1 : 0);
    if (!in_game && button(ren_, ui_, left, by, 200, 36, tr("Back"))) {
        set_.save();
        go(back_);
    }
}

}  // namespace em
