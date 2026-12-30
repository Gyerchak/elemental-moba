// [U-549] The director: camera, what is shown, time, sequences of camera keys and video recording. In the replay tool all of it; in the
// practice tool the camera and what is shown, for a while, with one button back to normal. F9 opens it, F10 records.
// The same controls in both, because the camera is the same code. Only this computer's picture changes: nothing here touches the game.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <vector>

#include "client/game_view.hpp"
#include "client/classic_camera.hpp"
#include "client/item_browser.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;
using loc::tr;
using loc::trf;
namespace fs = std::filesystem;

namespace {
constexpr const char* kSeqFile = "replays/director_sequence.txt";
// a smooth way through the keys (Catmull-Rom)
[[nodiscard]] float through(float p0, float p1, float p2, float p3, float t) {
    const float t2 = t * t, t3 = t2 * t;
    return 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (3 * p1 - p0 - 3 * p2 + p3) * t3);
}
[[nodiscard]] std::string mmss(double ms) {
    const int s = int(ms / 1000);
    return std::format("{:02}:{:02}", s / 60, s % 60);
}
}  // namespace

bool GameView::Director::shows(UnitKind k) const {
    switch (k) {
        case UnitKind::Champion: return champions;
        case UnitKind::Minion: return minions;
        case UnitKind::Turret: case UnitKind::Inhibitor: case UnitKind::Nexus: return structures;
        default: return monsters;
    }
}

// The camera for this frame: a sequence, a followed unit, and the angle.
void GameView::director_camera(NetClient& net, std::int64_t now_ms) {
    Director& d = dir_;
    if (d.seq_play && d.keys.size() >= 2) {
        std::ranges::sort(d.keys, {}, &Director::Key::t);
        const double t = double(now_ms);
        if (t >= d.keys.back().t) {
            if (d.seq_loop) d.target_ms = d.keys.front().t;
            else d.seq_play = false;
        }
        std::size_t i = 0;
        while (i + 2 < d.keys.size() && d.keys[i + 1].t <= t) ++i;
        const auto& k1 = d.keys[i];
        const auto& k2 = d.keys[i + 1];
        const auto& k0 = d.keys[i > 0 ? i - 1 : i];
        const auto& k3 = d.keys[std::min(i + 2, d.keys.size() - 1)];
        const float q = float(std::clamp((t - k1.t) / std::max(1.0, k2.t - k1.t), 0.0, 1.0));
        view_.cx = through(k0.cx, k1.cx, k2.cx, k3.cx, q), view_.cy = through(k0.cy, k1.cy, k2.cy, k3.cy, q);
        view_.zoom = std::clamp(through(k0.zoom, k1.zoom, k2.zoom, k3.zoom, q), 0.05f, 4.f);
        d.on = true;
        d.gy = std::clamp(through(k0.gy, k1.gy, k2.gy, k3.gy, q), 0.3f, 1.f), d.hz = std::clamp(through(k0.hz, k1.hz, k2.hz, k3.hz, q), 0.f, 1.5f);
        // [U-706] the keys' 3D cameras too: the angles glide (the direction the short way round)
        d.cam = k1.cam;
        if (k1.cam >= 1) {
            const float y1 = k1.yaw, y2 = y1 + std::remainder(k2.yaw - y1, 360.f), y0 = y1 + std::remainder(k0.yaw - y1, 360.f), y3 = y2 + std::remainder(k3.yaw - y2, 360.f);
            d.shown = {through(y0, y1, y2, y3, q), through(k0.pitch, k1.pitch, k2.pitch, k3.pitch, q), std::max(10.f, through(k0.dist, k1.dist, k2.dist, k3.dist, q)),
                       std::clamp(through(k0.fov, k1.fov, k2.fov, k3.fov, q), 10.f, 120.f)};
        }
        if (net.spectator && k1.speed != net.replay_speed && d.target_ms < 0) net.replay_speed = k1.speed, net.send_spectate();
    } else {
        // [U-706] the angles as set; [U-743] they glide there (Follow smoothness), the direction the short way round
        const Director::Angles want{float(d.tune.yaw), float(d.tune.pitch), float(d.tune.dist), float(d.tune.fov)};
        const float k = d.shown_set && d.cam >= 1 ? glide_k(std::max(d.tune.smooth, 10)) : 1.f;
        d.shown.yaw += std::remainder(want.yaw - d.shown.yaw, 360.f) * k, d.shown.pitch += (want.pitch - d.shown.pitch) * k;
        d.shown.dist += (want.dist - d.shown.dist) * k, d.shown.fov += (want.fov - d.shown.fov) * k;
        d.shown_set = true;
        if (d.follow)
            for (const DrawUnit& u : draw_)
                if (u.u.id == d.follow) {  // ([U-706] gliding as smoothly as the director's Follow smoothness says)
                    const float k = std::hypot(u.x - view_.cx, u.y - view_.cy) > 2500.f ? 1.f : glide_k(d.tune.smooth);
                    view_.cx += (u.x - view_.cx) * k, view_.cy += (u.y - view_.cy) * k;
                }
    }
    if (d.on) {
        view_.gy = d.gy, view_.hz = d.hz;
        if (d.turn >= 0) view_.flip = d.turn == 1;
    }
    // ---- going to another moment of a replay: it runs fast until it is there; backwards it starts again from the beginning
    if (net.spectator && d.target_ms >= 0) {
        if (double(now_ms) > d.target_ms + 1500) {
            replay_restart = true;
        } else if (double(now_ms) < d.target_ms - 200) {
            if (!d.seeking) d.speed_before = net.replay_speed, d.seeking = true;
            if (net.replay_speed != 3200) net.replay_speed = 3200, net.send_spectate();
        } else {
            d.target_ms = -1;
            if (d.seeking) net.replay_speed = std::max(25, d.speed_before), net.send_spectate();
            d.seeking = false;
        }
    }
}

// [U-706] ready angles of the director: flat 0 … 2 (the game's own angle from Options, from above, low), an orbit 3 … 6 (broadcast,
// close, straight down, a slow spin), the followed champion's 7 … 9 (over the shoulder, from the side, its eyes)
void GameView::director_preset(int p) {
    Director& d = dir_;
    const auto orbit = [&](int pitch, int dist, int fov, int look_h, int spin) {
        d.cam = 1, d.tune.pitch = pitch, d.tune.dist = dist, d.tune.fov = fov, d.tune.look_h = look_h, d.tune.yaw = 0, d.spin = spin, d.spun = 0;
    };
    const auto own = [&](int cam, int pitch, int yaw, int dist, int height, int shoulder, int fov) {
        d.cam = cam, d.tune.pitch = pitch, d.tune.yaw = yaw, d.tune.dist = dist, d.tune.height = height, d.tune.shoulder = shoulder, d.tune.fov = fov, d.spin = 0, d.spun = 0;
    };
    const float tilt = classic_tilt(set_.cam_tune[0].pitch, set_.cam_tune[0].pitch_tenths);
    switch (p) {
        case 0: d.cam = 0, d.on = true, d.gy = std::sin(tilt), d.hz = std::cos(tilt); break;
        case 1: d.cam = 0, d.on = true, d.gy = 1.f, d.hz = 0.f; break;
        case 2: d.cam = 0, d.on = true, d.gy = 0.45f, d.hz = 0.9f; break;
        case 3: orbit(42, 170, 45, 0, 0); break;
        case 4: orbit(28, 60, 55, 60, 0); break;
        case 5: orbit(89, 220, 40, 0, 0); break;
        case 6: orbit(45, 140, 50, 0, 8); break;
        case 7: own(2, 12, 0, 100, 100, -46, 51); break;
        case 8: own(2, 8, 90, 160, 80, 0, 45); break;
        case 9: own(3, 10, 0, 100, 100, 0, 65); break;
        default: break;
    }
    if (d.cam >= 1) clamp_cam_tune(d.tune, cam_bit(d.cam, true));
}

void GameView::director_reset() {
    const auto keys = dir_.keys;
    const bool open = dir_.open;
    dir_ = Director{};
    dir_.keys = keys, dir_.open = open;
    view_.zoom = 0.85f;
    cam_started_ = false;
}

void GameView::watch_follow_next() {
    std::vector<std::uint32_t> ids;
    for (const DrawUnit& u : draw_)
        if (UnitKind(u.u.kind) == UnitKind::Champion && u.u.champ >= 0) ids.push_back(u.u.id);
    std::ranges::sort(ids);
    const auto it = std::ranges::upper_bound(ids, dir_.follow);
    dir_.follow = it == ids.end() ? 0 : *it;
}

// Read the operator's copy only. Reports are never broadcast in match downloads.
void GameView::read_report_markers(const std::string& replay) {
    report_markers.clear();
    report_index = 0;
    fs::path file(replay);
    std::uint16_t port = 0;
    if (!(std::ifstream(file.replace_extension(".owner")) >> port)) return;
    std::ifstream in(file.parent_path().parent_path() / "server_data/moderation" / std::to_string(port) / (file.stem().string() + ".tsv"));
    for (std::string line; report_markers.size() < 4096 && std::getline(in, line);) {
        std::istringstream row(line);
        std::string field[8];
        for (auto& f : field) std::getline(row, f, '\t');
        if (field[2] != "REPORT" && field[2] != "DESCRIPTION") continue;
        std::int64_t ms = 0;
        if (!(std::istringstream(field[1]) >> ms) || ms < 0 || ms > replay_total_ms + 1000) continue;
        report_markers.emplace_back(double(ms), field[4] + " → " + field[6] + "  " + field[7]);
    }
}

void GameView::draw_director(NetClient& net, std::int64_t now_ms, Ui& ui) {
    Director& d = dir_;
    if (!d.open || d.rec) return;
    const float pw = 500, px = view_.sw - pw - 8, py = 40, ph = view_.sh - 110;
    fill_rect(r_, px, py, pw, ph, {16, 18, 28, 235});
    rect(r_, px, py, pw, ph, {255, 190, 110, 255});
    const bool replay = net.spectator && replay_total_ms > 0;  // [U-584] a live match cannot go back or faster: camera + what is shown
    text(r_, px + 10, py + 8, replay ? tr("Replay director") : net.spectator ? tr("Camera director") : tr("Practice camera"), {255, 220, 150}, 2);
    if (button(r_, ui, px + pw - 34, py + 6, 26, 24, "x")) d.open = false;
    const char* const tabs[] = {"Camera", "Show", "Time", "Sequence"};
    const int ntabs = replay ? 4 : 2;
    const float tw = (pw - 16) / float(ntabs);
    for (int i = 0; i < ntabs; ++i)
        if (button(r_, ui, px + 8 + tw * float(i), py + 36, tw - 3, 26, tr(tabs[i]), d.tab == i)) d.tab = i;
    d.tab = std::min(d.tab, ntabs - 1);
    const float x = px + 10, w = pw - 20;
    float y = py + 70;
    auto toggle = [&](const char* label, bool& v) {
        if (button(r_, ui, x, y, w, 24, std::format("{}: {}", tr(label), v ? tr("ON") : tr("OFF")), v)) v = !v;
        y += 27;
    };
    if (d.tab == 0) {
        // [U-706] which camera: my own (Options), flat (the classic one), an orbit around what it watches, behind or the eyes of the
        // followed champion — each with every angle it has (kCamFields) and a few ready ones
        const char* const kKinds[] = {"Mine", "Flat", "Orbit", "Behind", "Eyes"};
        const float kw = w / 5;
        for (int k = -1; k <= 3; ++k)
            if (button(r_, ui, x + kw * float(k + 1), y, kw - 3, 24, fit_text(tr(kKinds[k + 1]), kw - 10), d.cam == k, k < 2 || d.follow) && (k < 2 || d.follow) && d.cam != k) {
                constexpr int kFirst[] = {0, 3, 7, 9};  // (each camera starts from its first ready angle)
                if (k < 0) d.cam = -1;
                else director_preset(kFirst[k]);
            }
        y += 30;
        // [U-706] (a view of the angles' rows on its own: EM_DIRECTOR_CAM=<camera −1 … 3>[,<preset>])
        if (static bool once = false; !once && SDL_getenv("EM_DIRECTOR_CAM")) {
            once = true;
            int k = -1, p = -1;
            std::sscanf(SDL_getenv("EM_DIRECTOR_CAM"), "%d,%d", &k, &p);
            d.cam = std::clamp(k, -1, 3);
            if (d.cam >= 2 && !d.follow) d.follow = net.my_unit;  // (behind / the eyes: of my champion)
            if (p >= 0) director_preset(p);
        }
        if (d.cam <= 0) {
            int zoom = int(std::lround(view_.zoom * 100)), gy = int(std::lround(d.gy * 100)), hz = int(std::lround(d.hz * 100));
            if (slider(r_, ui, 7001, x, y, w, zoom, 5, 300, tr("Zoom %"))) classic_view_.zoom = view_.zoom = float(zoom) / 100, d.on = true;
            y += 26;
            if (slider(r_, ui, 7002, x, y, w, gy, 30, 100, tr("Angle of the camera"))) d.gy = float(gy) / 100, d.on = true;
            y += 26;
            if (slider(r_, ui, 7003, x, y, w, hz, 0, 150, tr("Height of things"))) d.hz = float(hz) / 100, d.on = true;
            y += 26;
        } else {
            int id = 7100;
            for (const CamField& f : kCamFields) {
                ++id;
                if (!(f.cams & cam_bit(d.cam, true))) continue;
                int v = d.tune.*f.m;
                if (slider(r_, ui, id, x, y, w, v, f.lo, f.hi, tr(f.label))) d.tune.*f.m = v;
                y += 26;
            }
            slider(r_, ui, 7099, x, y, w, d.spin, -90, 90, tr("Turns by itself (degrees a second)"));
            y += 26;
            if (d.cam >= 2 && !d.follow) text(r_, x, y + 4, fit_text(tr("Pick a champion to follow below"), w), {255, 200, 140}), y += 22;
        }
        if (d.cam <= 0 || (d.cam == 1 && !d.follow)) {
            int cx = int(view_.cx), cy = int(view_.cy);
            if (slider(r_, ui, 7004, x, y, w, cx, 0, kMapUnits, tr("Camera, left - right"))) classic_view_.cx = view_.cx = float(cx), d.follow = 0;
            y += 26;
            if (slider(r_, ui, 7005, x, y, w, cy, 0, kMapUnits, tr("Camera, up - down"))) classic_view_.cy = view_.cy = float(cy), d.follow = 0;
            y += 26;
        }
        y += 4;
        // ready ones: flat (3), orbit (4), the followed champion's (3)
        const char* const kPresets[] = {"Game view", "From above", "Low view", "Broadcast", "Close-up", "Straight down", "Slow spin", "Shoulder", "Side", "Eyes"};
        const int first = d.cam <= 0 ? 0 : d.cam == 1 ? 3 : 7, count = d.cam <= 0 ? 3 : d.cam == 1 ? 4 : 3;
        const float pw3 = w / float(count);
        for (int i = 0; i < count; ++i)
            if (button(r_, ui, x + pw3 * float(i), y, pw3 - 4, 26, fit_text(tr(kPresets[first + i]), pw3 - 12))) director_preset(first + i);
        y += 30;
        if (d.cam <= 0) {
            if (button(r_, ui, x, y, w, 26, std::format("{}: {}", tr("Turn the map"), d.turn < 0 ? tr("as usual") : d.turn == 1 ? tr("turned") : tr("not turned")), d.turn >= 0)) d.turn = d.turn == 1 ? -1 : d.turn + 1, d.on = true;
            y += 30;
        }
        y += 34;
        text(r_, x, y, tr("Follow"), {255, 220, 150});
        y += 18;
        if (button(r_, ui, x, y, w, 24, tr("Nobody: a free camera"), d.follow == 0)) d.follow = 0;
        y += 27;
        const float fw = w / 2;
        int n = 0;
        for (const DrawUnit& u : draw_) {
            if (UnitKind(u.u.kind) != UnitKind::Champion || u.u.champ < 0 || y > py + ph - 66) continue;
            const float bx = x + fw * float(n % 2);
            if (button(r_, ui, bx, y, fw - 4, 24, fit_text(tr(champions()[std::size_t(u.u.champ)].name), fw - 12), d.follow == u.u.id)) d.follow = u.u.id;
            if (++n % 2 == 0) y += 27;
        }
    } else if (d.tab == 1) {
        toggle("Panels on the screen", d.hud);
        toggle("Health bars", d.bars);
        toggle("Names", d.names);
        toggle("Fog of war", d.fog);
        toggle("Champions", d.champions);
        toggle("Minions", d.minions);
        toggle("Monsters", d.monsters);
        toggle("Structures", d.structures);
        toggle("Skills and hits", d.effects);
        toggle("Clouds, puddles, mud", d.clouds);
        toggle("Particles", d.particles);
        toggle("Screen effects", d.post);
    } else if (d.tab == 2) {
        const float bw = (w - 8) / 6;
        const int speeds[] = {25, 50, 100, 200, 400, 800};
        if (button(r_, ui, x, y, w, 30, net.replay_speed == 0 ? tr("Play") : tr("Pause"), net.replay_speed == 0)) {
            if (net.replay_speed) d.speed_before = net.replay_speed, net.replay_speed = 0;
            else net.replay_speed = std::max(25, d.speed_before);
            net.send_spectate();
        }
        y += 36;
        for (int i = 0; i < 6; ++i)
            if (button(r_, ui, x + bw * float(i), y, bw - 3, 26, std::format("{:g}x", speeds[i] / 100.0), net.replay_speed == speeds[i])) net.replay_speed = speeds[i], net.send_spectate();
        y += 34;
        const double total = std::max(double(replay_total_ms), double(now_ms) + 1);
        text(r_, x, y, std::format("{} / {}", mmss(double(now_ms)), mmss(total)), {230, 230, 240}, 1.5f);
        y += 24;
        fill_rect(r_, x, y + 8, w, 6, {70, 70, 90, 255});
        fill_rect(r_, x, y + 8, w * float(double(now_ms) / total), 6, {255, 190, 90, 255});
        for (const auto& k : d.keys) fill_rect(r_, x + w * float(k.t / total) - 1, y + 2, 3, 18, {255, 240, 170, 255});
        for (std::size_t i = 0; i < report_markers.size(); ++i) {
            const float px0 = x + w * float(std::min(1.0, report_markers[i].first / total));
            fill_rect(r_, px0 - 2, y, 4, 21, {255, 97, 90, 255});
            if (ui.clicked && hover(ui, px0 - 5, y, 10, 22)) {
                report_index = i;
                d.target_ms = std::max(0., report_markers[i].first - 5000.);
                ui.clicked = false;
            }
        }
        if (ui.clicked && hover(ui, x, y, w, 22)) d.target_ms = total * double(std::clamp((ui.mx - x) / w, 0.f, 1.f)), ui.clicked = false;
        y += 30;
        const int jumps[] = {-60, -10, 10, 60};
        if (!report_markers.empty()) {
            const auto& [ms, report] = report_markers[report_index];
            const auto title = trf("Report {} / {}", report_index + 1, report_markers.size());
            if (button(r_, ui, x, y, w - 76, 26, fit_text(title + " · " + mmss(ms) + "  " + report, w - 90)))
                d.target_ms = std::max(0., ms - 5000.);
            if (button(r_, ui, x + w - 72, y, 72, 26, tr("Next")))
                report_index = (report_index + 1) % report_markers.size();
            y += 30;
        }
        const float jw = w / 4;
        for (int i = 0; i < 4; ++i)
            if (button(r_, ui, x + jw * float(i), y, jw - 3, 26, std::format("{:+} s", jumps[i]))) d.target_ms = std::max(0.0, double(now_ms) + jumps[i] * 1000.0);
        y += 34;
        if (button(r_, ui, x, y, w, 26, trf("Vision of: {} (O)", net.my_team == 0 ? tr("Fire") : net.my_team == 1 ? tr("Earth") : trf("Team {}", team_index(Team(net.my_team)) + 1)))) net.cycle_vision();
        y += 30;
    } else {
        text(r_, x, y, fit_text(tr("Move the camera, press Add a key, go on. Playing goes smoothly through the keys."), w), {170, 170, 190});
        y += 22;
        const float b2 = w / 2;
        if (button(r_, ui, x, y, b2 - 3, 26, tr("Add a key here"))) {
            d.keys.push_back({double(now_ms), view_.cx, view_.cy, view_.zoom, d.on ? d.gy : view_.gy, d.on ? d.hz : view_.hz, std::max(25, net.replay_speed),
                              std::max(0, d.cam), d.shown.yaw, d.shown.pitch, d.shown.dist, d.shown.fov});  // [U-706] (its 3D camera too)
            std::ranges::sort(d.keys, {}, &Director::Key::t);
        }
        if (button(r_, ui, x + b2, y, b2 - 3, 26, d.seq_play ? tr("Stop") : tr("Play the sequence"), d.seq_play, d.keys.size() >= 2) && d.keys.size() >= 2) {
            d.seq_play = !d.seq_play;
            if (d.seq_play) d.target_ms = d.keys.front().t;
        }
        y += 30;
        if (button(r_, ui, x, y, b2 - 3, 24, std::format("{}: {}", tr("Loop"), d.seq_loop ? tr("ON") : tr("OFF")), d.seq_loop)) d.seq_loop = !d.seq_loop;
        if (button(r_, ui, x + b2, y, b2 - 3, 24, tr("Clear"), false, !d.keys.empty())) d.keys.clear(), d.seq_play = false;
        y += 28;
        if (button(r_, ui, x, y, b2 - 3, 24, tr("Save the sequence"), false, !d.keys.empty())) {
            std::error_code ec;
            fs::create_directories("replays", ec);
            std::ofstream out(kSeqFile);
            for (const auto& k : d.keys)  // ([U-706] the 3D camera at the end of the line: older files load with the flat one)
                out << k.t << ' ' << k.cx << ' ' << k.cy << ' ' << k.zoom << ' ' << k.gy << ' ' << k.hz << ' ' << k.speed << ' ' << k.cam << ' ' << k.yaw << ' ' << k.pitch << ' '
                    << k.dist << ' ' << k.fov << '\n';
            hint(out ? trf("saved: {}", kSeqFile) : tr("could not save it"));
        }
        if (button(r_, ui, x + b2, y, b2 - 3, 24, tr("Load the sequence"))) {
            std::ifstream in(kSeqFile);
            d.keys.clear();
            for (std::string line; std::getline(in, line);) {
                std::istringstream ls(line);
                Director::Key k;
                if (!(ls >> k.t >> k.cx >> k.cy >> k.zoom >> k.gy >> k.hz >> k.speed)) continue;
                if (!(ls >> k.cam >> k.yaw >> k.pitch >> k.dist >> k.fov)) k.cam = 0;  // [U-706] (a file of before: the flat camera)
                d.keys.push_back(k);
            }
        }
        y += 30;
        std::size_t remove = d.keys.size();
        for (std::size_t i = 0; i < d.keys.size() && y < py + ph - 66; ++i) {
            const auto& k = d.keys[i];
            if (button(r_, ui, x, y, w - 30, 24, fit_text(std::format("{}   {} %   {:g}x", mmss(k.t), int(k.zoom * 100), k.speed / 100.0), w - 40))) d.target_ms = k.t, view_.cx = k.cx, view_.cy = k.cy, view_.zoom = k.zoom;
            if (button(r_, ui, x + w - 26, y, 24, 24, "x")) remove = i;
            y += 27;
        }
        if (remove < d.keys.size()) d.keys.erase(d.keys.begin() + std::ptrdiff_t(remove));
    }
    // ---- always there
    const float by = py + ph - 62;
    if (button(r_, ui, x, by, w, 26, tr("Reset to normal"))) director_reset();
    if (button(r_, ui, x, by + 30, w, 26, tr("Record a video (F10 stops)"))) director_record(net);
    if (hover(ui, px, py, pw, ph)) {
        mouse_on_hud_ = true;
        ui.clicked = ui.rclicked = false;
    }
}

// [U-584] watching (a live match, the bots of a practice, a replay): no panel of my own. Instead, like the spectator view of other
// MOBAs: the two teams at the top (kills, gold and its difference, the average level [U-585], the time), both teams' boards at the
// bottom (level, K / D / A, CS, gold, items), and a line with the watching keys and buttons (director, camera reset, follow, panels).
void GameView::watch_panels(bool on) {
    dir_.hud = on;
    if (!on) hint(trf("Panels hidden: {} shows them again", SDL_GetScancodeName(set_.keys[std::size_t(Action::WatchPanels)])));
}

void GameView::draw_watch_panel(NetClient& net, std::int64_t now_ms, Ui& ui) {
    const Snapshot& cur = net.cur;
    const float W = view_.sw, H = view_.sh;
    const bool replay = replay_total_ms > 0;
    auto key_name = [&](Action a) { return std::string(SDL_GetScancodeName(set_.keys[std::size_t(a)])); };
    auto kilo = [](std::int64_t g) { return g >= 10'000 ? std::format("{:.1f}k", double(g) / 1000) : std::format("{}", g); };
    struct Side { int n = 0, kills = 0; std::int64_t gold = 0; double levels = 0; } side[2];
    for (const auto& s : cur.scores) {
        const auto r = net.roster.find(s.id);
        if (r == net.roster.end() || r->second.team > 1) continue;
        Side& t = side[r->second.team];
        ++t.n, t.gold += std::max(0, s.gold), t.levels += double(s.level) + double(s.xp_pct) / 100.0;
    }
    side[0].kills = cur.kills[0], side[1].kills = cur.kills[1];
    // [fin-ui] a small window (640 x 360): the full top box and both boards would cover the sky box, the minimap and the side portraits,
    // so only a small two-line score box and the bottom line stay (the numbers are in the Tab board)
    const bool compact = W < 900 || H < 480;
    // ---- the top: Fire | time | Earth
    const float bw = std::min(560.f, W - 494), by = 4;  // reserve the sky and match clock on the right
    const float bx = std::max(4.f, std::min((W - bw) / 2, W - 480 - bw - 10));  // (never under the time / sky box on the right, when there is room)
    const float cbw = 150, cbh = 34;
    if (compact) {
        fill_rect(r_, 4, by, cbw, cbh, {8, 10, 18, 215});
        rect(r_, 4, by, cbw, cbh, {120, 110, 90, 255});
        for (int t = 0; t < 2; ++t)
            text(r_, 8, by + 4 + float(t) * 14, fit_text(std::format("{} {}k {}", tr(t == 0 ? "Fire" : "Earth"), side[t].kills, kilo(side[t].gold)), cbw - 8), team_colour(t));
    } else {
    fill_rect(r_, bx, by, bw, 56, {8, 10, 18, 215});
    rect(r_, bx, by, bw, 56, {120, 110, 90, 255});
    const std::int64_t diff = side[0].gold - side[1].gold;
    const std::string tm = mmss(double(now_ms));
    const std::string tot = replay ? std::format("/ {}", mmss(double(std::max<std::int64_t>(replay_total_ms, now_ms)))) : std::string{};
    const float side_w = (bw - std::max(text_w(tm, 2), text_w(tot))) / 2 - 19;
    const auto side_text = [&](int t, float y, std::string text_value, Rgba color, float scale = 1.f) {
        const std::string label = fit_text(std::move(text_value), side_w, scale);
        const float x = t == 0 ? bx + 10 : bx + bw - 10 - text_w(label, scale);
        text(r_, x, y, label, color, scale);
    };
    for (int t = 0; t < 2; ++t) {
        const Side& s = side[t];
        side_text(t, by + 6, tr(t == 0 ? "FIRE NATION" : "EARTH NATION"), team_colour(t), 1.5f);
        side_text(t, by + 26, trf("{} kills   {} gold   level {:.2f}", s.kills, kilo(s.gold), s.n ? s.levels / s.n : 0.0), {230, 230, 235});
        if ((t == 0 ? diff : -diff) > 0) side_text(t, by + 40, trf("+{} gold", kilo(std::abs(diff))), {255, 210, 80});
    }
    text(r_, bx + bw / 2 - text_w(tm, 2) / 2, by + 8, tm, {255, 255, 255}, 2);
    if (replay) text(r_, bx + bw / 2 - text_w(tot) / 2, by + 34, tot, {190, 190, 205});
    }  // [fin-ui] (the full top box)
    // ---- the bottom: both teams' boards side by side
    constexpr float kRow = 18;
    const float kTab = std::min(486.f, (W - 12) / 2);  // [fin-ui] two boards side by side, also in a 640 px window
    const bool slim = kTab < 470;  // [fin-ui] no item icons, a shorter name
    const int rows = std::max(side[0].n, side[1].n);
    const float th = 18 + float(rows) * kRow + 4, tx0 = (W - 2 * kTab - 8) / 2, ty = std::max(64.f, H - 30 - th);
    for (int t = 0; t < 2 && !compact; ++t) {
        const float tx = tx0 + float(t) * (kTab + 8);
        fill_rect(r_, tx, ty, kTab, th, {8, 10, 18, 215});
        rect(r_, tx, ty, kTab, th, mixc(team_colour(t), {0, 0, 0, 255}, 60));
        text(r_, tx + 26, ty + 4, fit_text(tr("Champion          Lvl   K / D / A   CS   gold"), kTab - 30), {200, 200, 210});
        constexpr float item_step = 14.f, item_size = 13.f;
        const float items_x = tx + kTab - 6 - (slim ? 0.f : float(kItemSlots) * item_step);
        const float stats_x = tx + (slim ? 100.f : 134.f);
        float ry = ty + 18;
        for (const auto& s : cur.scores) {
            const auto r = net.roster.find(s.id);
            if (r == net.roster.end() || r->second.team != t) continue;
            draw_icon(r->second.champ, tx + 4, ry, 16, !s.alive);
            text_fit(r_, tx + 26, ry + 4, r->second.name, stats_x - tx - 30, team_colour(t));
            const auto stats = std::format("{:5.2f}  {:>2} / {:>2} / {:>2}  {:>4}  {:>5}", double(s.level) + double(s.xp_pct) / 100.0, s.kills,
                                           s.deaths, s.assists, s.cs, kilo(std::max(0, s.gold)));
            text_fit(r_, stats_x, ry + 4, stats, items_x - stats_x - 8, {230, 230, 235});
            for (int i = 0; i < kItemSlots && !slim; ++i)
                if (s.items[i] >= 0) draw_item_icon(r_, s.items[i], items_x + float(i) * item_step, ry + 2, item_size);
            if (!s.alive) text(r_, tx + 4, ry + 4, std::format("{}", std::max(0, s.respawn_ms / 1000)), {255, 90, 90});
            ry += kRow;
        }
    }
    // ---- the line under them: what is watched, the keys, the buttons
    if (!compact) fill_rect(r_, 0, H - 26, W, 26, {0, 0, 0, 170});
    const std::string line = replay ? trf("Watching: {} side ({})   speed {} % ({} {})   pause {}   10 s {} {}", tr(net.my_team == 0 ? "Fire" : "Earth"), key_name(Action::WatchVision),
                                          net.replay_speed, key_name(Action::WatchSlower), key_name(Action::WatchFaster), key_name(Action::WatchPause),
                                          key_name(Action::WatchBack), key_name(Action::WatchForward))
                                    : trf("Watching: {} side ({})", tr(net.my_team == 0 ? "Fire" : "Earth"), key_name(Action::WatchVision));
    const float bwid = compact ? 94.f : std::min(146.f, (W * 0.6f - 8) / 4), bstep = bwid + 4;  // [fin-ui] buttons shrink in a narrow window
    if (!compact) text(r_, 12, H - 20, fit_text(line, W - 4 * bstep - 30, 1.2f), {235, 235, 240}, 1.2f);  // (a small window: only the buttons, between the portrait columns)
    float bx2 = compact ? (W - 4 * bstep) / 2 : W - 4 * bstep - 8;
    auto btn = [&](const std::string& label, bool on) {
        const bool hit = button(r_, ui, bx2, H - 24, bwid, 22, fit_text(label, bwid - 6), on);
        bx2 += bstep;
        return hit;
    };
    if (btn(std::format("{} ({})", tr("Director"), key_name(Action::Director)), dir_.open)) dir_.open = !dir_.open;
    if (btn(std::format("{} ({})", tr("Camera reset"), key_name(Action::WatchReset)), false)) director_reset();
    if (btn(std::format("{} ({})", tr("Follow next"), key_name(Action::WatchFollow)), dir_.follow != 0)) watch_follow_next();
    if (btn(std::format("{} ({})", tr("Hide panels"), key_name(Action::WatchPanels)), false)) watch_panels(false);
    mouse_on_hud_ = (compact ? hover(ui, 4, by, cbw, cbh) || hover(ui, 0, H - 26, W, 26) : hover(ui, bx, by, bw, 56) || hover(ui, tx0, ty, 2 * kTab + 8, H - ty)) || (set_.minimap && hover(ui, mini_rect().x - 4, mini_rect().y - 8, mini_rect().w + 8, mini_rect().h + 8));
}

// A video through ffmpeg, if this computer has it (the picture goes in raw, 30 frames a second).
void GameView::director_record(NetClient&) {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_IOS)
    hint(tr("Use your phone’s screen recorder to record a video."));
#else
    Director& d = dir_;
    if (d.rec) {
#if defined(_WIN32)
        _pclose(d.rec);
#else
        pclose(d.rec);
#endif
        d.rec = nullptr;
        hint(trf("saved: {}", d.rec_file));
        return;
    }
    int w = 0, h = 0;
    SDL_GetRenderOutputSize(r_, &w, &h);
    w &= ~1, h &= ~1;
    std::error_code ec;
    fs::create_directories("recordings", ec);
    const auto t = std::chrono::system_clock::now().time_since_epoch();
    d.rec_file = std::format("recordings/replay_{}.mp4", std::chrono::duration_cast<std::chrono::seconds>(t).count());
    const std::string cmd = std::format("ffmpeg -y -loglevel error -f rawvideo -pix_fmt rgba -s {}x{} -r 30 -i - -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p \"{}\"", w, h, d.rec_file);
#if defined(_WIN32)
    d.rec = _popen(cmd.c_str(), "wb");
#else
    d.rec = popen(cmd.c_str(), "w");
#endif
    if (!d.rec) return hint(tr("A video needs the ffmpeg program on this computer")), void();
    d.rec_w = w, d.rec_h = h, d.rec_next = 0;
    hint(tr("Recording: F10 stops it"));
#endif
}

void GameView::record_frame(double now_s) {
    Director& d = dir_;
    if (!d.rec || now_s < d.rec_next) return;
    d.rec_next = d.rec_next == 0 ? now_s + 1.0 / 30 : d.rec_next + 1.0 / 30;
    SDL_Surface* s = SDL_RenderReadPixels(r_, nullptr);
    if (!s) return;
    if (SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32)) {
        for (int y = 0; y < d.rec_h; ++y) std::fwrite(static_cast<const char*>(c->pixels) + std::ptrdiff_t(y) * c->pitch, 1, std::size_t(d.rec_w) * 4, d.rec);
        SDL_DestroySurface(c);
    }
    SDL_DestroySurface(s);
}

}  // namespace em
