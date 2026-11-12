// [U-551] See face_track.hpp.
#include "client/face_track.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <utility>
#include <vector>

#include "client/draw.hpp"
#include "client/locale.hpp"

namespace em {

void FaceTrack::stop() {
    if (proc_) {
        SDL_KillProcess(proc_, true);           // (forced: a program that catches SIGTERM must not hang the game here)
        SDL_WaitProcess(proc_, true, nullptr);  // (reaped: no zombie)
        SDL_DestroyProcess(proc_);
        proc_ = nullptr;
    }
    ok_ = false, had_face_ = false, have_base_ = false, got_line_ = false;
    up_ = down_ = left_ = right_ = false, pads_ = {};
    fps_ = -1, cam_name_.clear();
    buf_.clear();
}

bool FaceTrack::spawn(const std::vector<std::string>& argv) {
    std::vector<const char*> args;
    for (const auto& a : argv) args.push_back(a.c_str());
    args.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args.data()));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    proc_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    last_error_.clear(), got_line_ = false, fps_ = -1;
    return proc_ != nullptr;
}

void FaceTrack::start(const Settings& s) {
    camera_ = s.face_camera, camera_name_set_ = s.face_camera_name, hands_want_ = s.hands_on, gestures_mode_ = s.hands_gestures;
    const char* base = SDL_GetBasePath();
    const std::filesystem::path dir = base ? base : "";
    std::error_code ec;
    std::vector<std::string> cam = {"--camera", std::to_string(s.face_camera)};  // [U-635] the name first; the number when the name is not found
    if (!s.face_camera_name.empty()) cam.insert(cam.end(), {"--camera-name", s.face_camera_name});
    problem_.clear();
    if (s.hands_on && hands_problem_.empty()) {  // [U-567] the hands program (Python + MediaPipe) sends the face as well: one program owns the camera
        std::filesystem::path script = "hands/em_hands.py", models = "hand_models";
        if (!std::filesystem::exists(script, ec)) script = dir / "hands" / "em_hands.py", models = dir / "hand_models";
        if (!std::filesystem::exists(script, ec)) {
            hands_problem_ = "hands/em_hands.py is not here";
        } else {
            std::string py = s.hands_python;
            if (py.empty())
                if (const char* e = SDL_getenv("EM_HANDS_PYTHON")) py = e;
            if (py.empty())
                if (const char* home = SDL_getenv("HOME"))
                    if (const auto p = std::filesystem::path(home) / "ai-tools" / "mediapipe" / "bin" / "python"; std::filesystem::exists(p, ec)) py = p.string();
#if defined(_WIN32)
            if (py.empty()) py = "python";
#else
            if (py.empty()) py = "python3";
#endif
            std::vector<std::string> argv = {py, script.string(), "--face", "1", "--gestures", s.hands_gestures ? "1" : "0", "--models", models.string()};
            argv.insert(argv.end(), cam.begin(), cam.end());
            hands_mode_ = true;
            if (spawn(argv)) return;
            hands_problem_ = std::format("Python cannot be started ({})", py);
        }
    }
    // [U-635] face only: em_face (also when the hands program cannot run)
    hands_mode_ = false;
    std::filesystem::path p = dir / "em_face";
#if defined(_WIN32)
    p += ".exe";
#endif
    if (!std::filesystem::exists(p, ec)) {
        problem_ = "This build has no face tracking (the program em_face is missing)";
        return;
    }
    std::vector<std::string> argv = {p.string()};
    argv.insert(argv.end(), cam.begin(), cam.end());
    if (!spawn(argv)) problem_ = SDL_GetError();
}

std::vector<std::string> FaceTrack::cameras() {
    std::vector<std::string> out;
    if (!SDL_WasInit(SDL_INIT_CAMERA) && !SDL_InitSubSystem(SDL_INIT_CAMERA)) return out;
    int n = 0;
    if (SDL_CameraID* ids = SDL_GetCameras(&n)) {
        for (int i = 0; i < n; ++i) {
            const char* name = SDL_GetCameraName(ids[i]);
            out.emplace_back(name ? name : std::format("camera {}", i + 1));
        }
        SDL_free(ids);
    }
    return out;
}

// [U-567] one hand: a finger that folds (and stays folded for 2 lines) presses its key once — only while at least two
// other fingers are open (a fist presses nothing). [U-568] with gestures on, only the gestures count.
void FaceTrack::hand_line(const Settings& s, const std::string& line, double now_s) {
    char side = 0, pose = 0;
    int f[5]{};
    float x = 0, y = 0;
    if (std::sscanf(line.c_str(), "H %c %c %d %d %d %d %d %f %f", &side, &pose, &f[0], &f[1], &f[2], &f[3], &f[4], &x, &y) != 9) return;
    int h = side == 'L' ? 0 : 1;
    if (s.hands_swap) h = 1 - h;
    Hand& hd = hand[std::size_t(h)];
    hd.pose = pose, hd.seen = true, hd.at = now_s;
    int open = 0;
    for (int i = 0; i < 5; ++i) open += f[i] == 0;
    static constexpr Action kUp[2][5] = {{Action::Q, Action::W, Action::E, Action::R, Action::T},
                                         {Action::AttackMoveChamp, Action::AttackMoveAny, Action::F, Action::G, Action::Recall}};
    static constexpr Action kFlat[2][5] = {{Action::Q, Action::W, Action::E, Action::R, Action::T}, {Action::Item1, Action::Item2, Action::Item3, Action::Item4, Action::Item5}};
    for (int i = 0; i < 5; ++i) {
        hd.folded[std::size_t(i)] = f[i] != 0;
        int& n = fold_frames_[std::size_t(h)][std::size_t(i)];
        n = f[i] ? n + 1 : 0;
        if (n == 2 && open >= 2 && !s.hands_gestures && (pose == 'U' || pose == 'F'))
            presses_.push_back({pose == 'U' ? kUp[h][i] : kFlat[h][i], pose == 'F' && h == 0});
    }
}

// [U-635] one face line. The turn of the head is smoothed a little (a tracker jitters by a degree or two each frame),
// so the arrows do not flicker at their edge; the first line after a loss is taken as it is.
void FaceTrack::face_line(const Settings& s, const float* v, double now_s) {
    const float m = s.face_mirror ? -1.f : 1.f;
    const float k = now_s - face_at_ > 0.7 ? 1.f : 0.4f;
    yaw += (v[0] * m - yaw) * k, pitch += (v[1] - pitch) * k, roll += (v[2] * m - roll) * k, tx += (v[3] * m - tx) * k;
    ty = v[4], eye_l = v[5], eye_r = v[6], mouth = v[7], raw_gx_ = v[8] * m, raw_gy_ = v[9];
    face_at_ = now_s;
}

FaceTrack::Pads FaceTrack::step(const Settings& s, double now_s) {
    Pads out;
    if (!s.face_on) {  // off: nothing runs
        if (proc_) stop();
        return out;
    }
    if (camera_ != s.face_camera || camera_name_set_ != s.face_camera_name || hands_want_ != s.hands_on || gestures_mode_ != s.hands_gestures) {
        if (hands_want_ != s.hands_on) hands_problem_.clear();  // [U-635] switched on again: try Python again
        stop();
        retry_at_ = 0;
        camera_ = s.face_camera, camera_name_set_ = s.face_camera_name, hands_want_ = s.hands_on, gestures_mode_ = s.hands_gestures;
    }
    if (!proc_ && now_s >= retry_at_) {
        retry_at_ = now_s + 3;
        start(s);
    }
    if (!proc_) return out;
    if (SDL_IOStream* io = SDL_GetProcessOutput(proc_)) {
        char tmp[1024];
        for (std::size_t n; (n = SDL_ReadIO(io, tmp, sizeof tmp)) > 0;) buf_.append(tmp, n);
    }
    for (std::size_t nl; (nl = buf_.find('\n')) != std::string::npos; buf_.erase(0, nl + 1)) {
        std::string line = buf_.substr(0, nl);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.starts_with("E ")) {
            problem_ = last_error_ = line.substr(2);
            continue;
        }
        if (line.starts_with("S ")) {  // [U-635] once a second: frames per second, the camera's name
            char name[256]{};
            float f = 0;
            if (std::sscanf(line.c_str(), "S %f %255[^\n]", &f, name) >= 1) fps_ = f, cam_name_ = name, problem_.clear();
            continue;
        }
        if (line.starts_with("H ")) {  // [U-567]
            hand_line(s, line, now_s);
            continue;
        }
        if (line.starts_with("G ") && s.hands_gestures) {  // [U-568] bending moves: push Q, sweep W, rise E, slam R, both hands push Y
            const std::string g = line.substr(2);
            const Action a = g == "push" ? Action::Q : g == "sweep" ? Action::W : g == "rise" ? Action::E : g == "slam" ? Action::R : g == "push2" ? Action::Y : Action::Count;
            if (a != Action::Count) presses_.push_back({a, false});
            continue;
        }
        int face = 0;
        float v[10]{};
        if (std::sscanf(line.c_str(), "F %d %f %f %f %f %f %f %f %f %f %f", &face, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) == 11) {
            last_line_ = now_s, got_line_ = true;
            if (face) face_line(s, v, now_s);
        }
    }
    int exit_code = 0;
    if (SDL_WaitProcess(proc_, false, &exit_code)) {  // it stopped by itself (no camera, no Python, no models …)
        SDL_DestroyProcess(proc_);
        proc_ = nullptr, ok_ = false, fps_ = -1;
        if (hands_mode_ && exit_code != 4 && exit_code != 6) {  // [U-635] not the camera: Python / mediapipe / the models are missing → em_face at once
            hands_problem_ = !last_error_.empty() ? last_error_ : std::format("Python stopped (exit code {})", exit_code);
            retry_at_ = now_s;
        } else {
            retry_at_ = now_s + 5;
            problem_ = !last_error_.empty() ? last_error_ : "The tracking program stopped: is the camera free?";
        }
        pads_ = {};
        return out;
    }
    for (Hand& hd : hand)
        if (now_s - hd.at > 0.5) hd.seen = false;
    // [U-635] a face missing for a moment (one frame the tracker lost) keeps the arrows; lost = 0.7 s without it
    ok_ = now_s - face_at_ < 0.7 && now_s - last_line_ < 1;
    if (!ok_) {
        had_face_ = false;
        eyes_closed_at_ = -1;
        up_ = down_ = left_ = right_ = false, pads_ = {};
        return out;
    }
    if (!had_face_) back_at_ = now_s, still_since_ = now_s, still_yaw_ = yaw, still_pitch_ = pitch;  // back in the frame
    had_face_ = true;
    if (std::abs(yaw - still_yaw_) > 2.5f || std::abs(pitch - still_pitch_) > 2.5f) still_yaw_ = yaw, still_pitch_ = pitch, still_since_ = now_s;
    const bool still = now_s - still_since_ >= 1;
    const bool closed = eye_l < 0.17f && eye_r < 0.17f;
    if (!closed) eyes_closed_at_ = -1;
    else if (eyes_closed_at_ < 0) eyes_closed_at_ = now_s;
    const bool by_eyes = s.face_eyes_reset && closed && now_s - eyes_closed_at_ >= 3;
    const bool by_return = s.face_eyes_reset && have_base_ && back_at_ >= 0 && now_s - back_at_ >= 3 && still;  // 3 s after coming back, once the head is still
    const bool first = !have_base_ && still;  // [U-635] the first time: by itself after 1 s of a still head
    if (want_reset_ || by_eyes || by_return || first) {
        base_yaw_ = yaw, base_pitch_ = pitch, base_tx_ = tx, base_gx_ = raw_gx_, base_gy_ = raw_gy_;
        have_base_ = true, base_at_ = now_s;
        back_at_ = -1, want_reset_ = false;
        up_ = down_ = left_ = right_ = false;
        if (by_eyes) eyes_closed_at_ = now_s;
    }
    if (!have_base_) {
        pads_ = {};
        return out;
    }
    rel_yaw = yaw - base_yaw_, rel_pitch = pitch - base_pitch_, rel_tx = tx - base_tx_;
    gaze_x = std::clamp((raw_gx_ - base_gx_) * 2.2f, -1.f, 1.f), gaze_y = std::clamp((raw_gy_ - base_gy_) * 2.2f, -1.f, 1.f);
    // the mouth moving = speaking (for the microphone mode that listens to the camera)
    if (std::abs(mouth - mouth_last_) > 0.05f) mouth_change_ = now_s, mouth_last_ = mouth;
    talking_ = now_s - mouth_change_ < 0.6;
    if (closed) return pads_;  // [U-635] a blink keeps what was held (it used to stop the champion for a frame)
    // held with a little give, so the arrows do not flicker at the edge
    const auto hold = [](bool& on, float v, float deg) { on = on ? v > deg * 0.75f : v > deg; };
    hold(up_, rel_pitch, float(s.face_up)), hold(down_, -rel_pitch, float(s.face_down)), hold(right_, rel_yaw, float(s.face_right)), hold(left_, -rel_yaw, float(s.face_left));
    if (s.face_move) out.up = up_, out.down = down_, out.left = left_, out.right = right_;
    out.stop = s.face_mouth_stop && mouth > float(s.face_mouth) / 100.f;
    if (s.face_slide_turn) {
        const float lim = float(s.face_slide) / 100.f;
        out.turn = rel_tx > lim ? 1 : rel_tx < -lim ? -1 : 0;
    }
    pads_ = out;
    return out;
}

std::string FaceTrack::hint(double now_s) const {
    if (!proc_ || !ok_) return {};
    if (!have_base_) return tr("Look at the screen and hold your head still: taking the base position...");
    if (now_s - base_at_ < 4) return tr("Base position taken: turn or tilt the head to walk, back to the middle = stop");
    return {};
}

// [U-635] the head drawn from the numbers: it turns with yaw / pitch / roll; the eyes open and close, the mouth opens,
// the dots are the gaze; the four arrows around it light up while the face holds them
void FaceTrack::draw(SDL_Renderer* r, float x, float y, float size, double now_s) const {
    using namespace gfx;
    (void)now_s;
    fill_rect(r, x, y, size, size, {10, 12, 18, 200});
    rect(r, x, y, size, size, {90, 90, 110});
    const float cx = x + size / 2, cy = y + size / 2, R = size * 0.27f;
    const Rgba col = ok_ ? Rgba{170, 240, 180} : Rgba{130, 130, 140};
    constexpr float kRad = 3.14159265f / 180.f;
    const float ya = std::clamp(have_base_ ? rel_yaw : 0.f, -60.f, 60.f) * kRad, pa = std::clamp(have_base_ ? rel_pitch : 0.f, -60.f, 60.f) * kRad, ro = roll * kRad;
    const float cr = std::cos(ro), sr = std::sin(ro);
    // a point on the face (−1 … 1 across the face): squeezed by the turn, moved by the turn and the tilt, turned by the roll
    const auto at = [&](float lx, float ly) {
        const float px = lx * R * std::cos(ya) + std::sin(ya) * R * 0.6f, py = ly * R * std::cos(pa) - std::sin(pa) * R * 0.6f;
        return SDL_FPoint{cx + px * cr - py * sr, cy + px * sr + py * cr};
    };
    const auto rim = [&](float t) {  // the outline: narrower while turned sideways, turned by the roll
        const float ox = std::cos(t) * R * (0.8f + 0.2f * std::cos(ya)), oy = std::sin(t) * R * 1.15f;
        return SDL_FPoint{cx + ox * cr - oy * sr, cy + ox * sr + oy * cr};
    };
    for (int i = 0; i < 32; ++i) {
        const SDL_FPoint p = rim(float(i) / 32.f * 6.2831853f), q = rim(float(i + 1) / 32.f * 6.2831853f);
        line(r, p.x, p.y, q.x, q.y, col);
    }
    if (ok_) {
        for (const auto [side, open] : {std::pair{-1.f, eye_l}, std::pair{1.f, eye_r}}) {  // the eyes (their opening ≈ 0.3 when open) and the gaze
            const SDL_FPoint e = at(side * 0.38f, -0.22f);
            const float h = std::clamp(open / 0.3f, 0.06f, 1.3f) * R * 0.13f;
            fill_ellipse(r, e.x, e.y, R * 0.17f, h, {230, 235, 240});
            if (open >= 0.17f) fill_circle(r, e.x + gaze_x * R * 0.09f, e.y + gaze_y * R * 0.06f, std::max(1.5f, R * 0.06f), {30, 60, 90});
        }
        const SDL_FPoint n = at(0, 0.12f), mo = at(0, 0.5f);
        fill_circle(r, n.x, n.y, std::max(1.5f, R * 0.06f), col);
        fill_ellipse(r, mo.x, mo.y, R * 0.26f, std::max(1.5f, std::clamp(mouth, 0.f, 1.f) * R * 0.35f), pads_.stop ? Rgba{255, 150, 120} : Rgba{200, 110, 110});
    } else {
        const std::string& t = tr("face lost");
        text(r, cx - text_w(t) / 2, cy - 4, t, {255, 200, 140});
    }
    // the arrows: lit = held now
    const float a = size * 0.07f, d = size * 0.4f;
    const auto arrow = [&](float dx, float dy, bool on) {
        const SDL_FPoint tip{cx + dx * (d + a * 0.6f), cy + dy * (d + a * 0.6f)}, b1{cx + dx * d - dy * a, cy + dy * d - dx * a}, b2{cx + dx * d + dy * a, cy + dy * d + dx * a};
        if (on) fill_tri(r, tip, b1, b2, {255, 220, 90});
        else line(r, tip.x, tip.y, b1.x, b1.y, {90, 90, 100}), line(r, b1.x, b1.y, b2.x, b2.y, {90, 90, 100}), line(r, b2.x, b2.y, tip.x, tip.y, {90, 90, 100});
    };
    arrow(0, -1, pads_.up), arrow(0, 1, pads_.down), arrow(-1, 0, pads_.left), arrow(1, 0, pads_.right);
    if (pads_.stop) text(r, x + 4, y + size - 14, "S", {255, 150, 120});
}

// [U-635] the two hands: a palm and five fingers, a folded finger short and dark; the pose under it
void FaceTrack::draw_hands(SDL_Renderer* r, float x, float y, float size) const {
    using namespace gfx;
    for (int h = 0; h < 2; ++h) {
        const Hand& hd = hand[std::size_t(h)];
        const float x0 = x + float(h) * (size + 8);
        fill_rect(r, x0, y, size, size, {10, 12, 18, 200});
        rect(r, x0, y, size, size, {90, 90, 110});
        const Rgba col = hd.seen ? Rgba{170, 240, 180} : Rgba{110, 110, 120};
        const float pw = size * 0.42f, ph = size * 0.3f, px = x0 + (size - pw) / 2, py = y + size * 0.48f;
        rect(r, px, py, pw, ph, col);
        for (int f = 1; f < 5; ++f) {  // the four fingers from the top of the palm (the left hand's thumb is on the right, as seen from the front)
            const float fx = px + pw * (float(f) - 0.5f) / 4.f;
            const float len = size * (f == 2 ? 0.34f : f == 4 ? 0.22f : 0.3f) * (hd.folded[std::size_t(f)] ? 0.35f : 1.f);
            const Rgba fc = hd.folded[std::size_t(f)] && hd.seen ? Rgba{255, 200, 90} : col;
            for (float o : {-1.f, 0.f, 1.f}) line(r, fx + o, py, fx + o, py - len, fc);
        }
        const float thx = h == 0 ? px + pw : px, dir = h == 0 ? 1.f : -1.f, tl = size * 0.2f * (hd.folded[0] ? 0.35f : 1.f);
        const Rgba tc = hd.folded[0] && hd.seen ? Rgba{255, 200, 90} : col;
        for (float o : {-1.f, 0.f, 1.f}) line(r, thx, py + ph * 0.6f + o, thx + dir * tl, py + ph * 0.6f - tl * 0.7f + o, tc);
        const std::string& lab = h == 0 ? tr("Left hand") : tr("Right hand");
        const std::string& pose = !hd.seen ? tr("not seen") : hd.pose == 'U' ? tr("up") : hd.pose == 'F' ? tr("flat") : tr("other");
        text(r, x0 + 4, y + 4, fit_text(lab, size - 8), {200, 200, 210});
        text(r, x0 + 4, y + size - 14, fit_text(pose, size - 8), col);
    }
}

}  // namespace em
