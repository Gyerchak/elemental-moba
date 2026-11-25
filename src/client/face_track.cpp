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
    up_ = down_ = left_ = right_ = false, slide_ = 0, pads_ = {};
    fps_ = -1, cam_name_.clear();
    buf_.clear(), frame_hands_.clear(), moves_.clear();
    for (Hand& h : hand) h.seen = false;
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
    camera_ = s.face_camera, camera_name_set_ = s.face_camera_name, hands_want_ = s.hands_on;
    const char* base = SDL_GetBasePath();
    const std::filesystem::path dir = base ? base : "";
    std::error_code ec;
    std::vector<std::string> cam = {"--camera", std::to_string(s.face_camera)};  // [U-635] the name first; the number when the name is not found
    if (!s.face_camera_name.empty()) cam.insert(cam.end(), {"--camera-name", s.face_camera_name});
    problem_.clear();
    const char* replay = SDL_getenv("EM_FACE_REPLAY");  // [U-704] (a test: recorded landmarks, never the camera)
    if ((s.hands_on && hands_problem_.empty()) || replay) {  // [U-567] the hands program (Python + MediaPipe) sends the face as well: one program owns the camera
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
            std::vector<std::string> argv = {py, script.string(), "--face", "1", "--models", models.string()};
            if (replay) argv = {py, script.string(), "--replay", replay};
            else argv.insert(argv.end(), cam.begin(), cam.end());
            hands_mode_ = true;
            if (spawn(argv)) return;
            hands_problem_ = std::format("Python cannot be started ({})", py);
        }
    }
    if (replay) return;  // (a replay that cannot run never falls back to the camera)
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

// [U-704] the hands of one frame (their K lines came before its F line). Which hand: where it is next to the nose, as the player sees himself
// (the same mirror as the face; MediaPipe's own left / right label was the other way round on a plain camera picture). What they do:
// [U-567] a folded finger = a key, [U-704] a gesture = what Options say, [U-568] a bending move = a skill.
void FaceTrack::hands_frame(const Settings& s, double now_s) {
    const bool m = s.face_mirror;
    std::vector<HandPts> seen = std::move(frame_hands_);
    frame_hands_.clear();
    if (seen.size() > 2) seen.resize(2);
    for (HandPts& h : seen)
        if (m)
            for (int i = 0; i < 21; ++i) h.img[std::size_t(i)][0] = 1 - h.img[std::size_t(i)][0], h.world[std::size_t(i)][0] = -h.world[std::size_t(i)][0];
    const float nose = now_s - face_at_ < 0.3 ? (m ? 1 - nose_x_ : nose_x_) : 0.5f;
    std::array<const HandPts*, 2> side{};
    if (seen.size() == 2) {
        const bool first_right = seen[0].img[0][0] > seen[1].img[0][0];
        side[first_right ? 1 : 0] = &seen[0], side[first_right ? 0 : 1] = &seen[1];
    } else if (seen.size() == 1) {
        side[seen[0].img[0][0] > nose ? 1 : 0] = &seen[0];
    }
    if (s.hands_swap) std::swap(side[0], side[1]);
    for (int h = 0; h < 2; ++h)
        if (side[std::size_t(h)]) hand[std::size_t(h)] = {true, now_s, *side[std::size_t(h)]};
        else hand[std::size_t(h)].seen = false;
    HandMoves::Out out;
    moves_.feed(now_s, side[0], side[1], s.hands_mode, out);
    static constexpr Action kUp[2][5] = {{Action::Q, Action::W, Action::E, Action::R, Action::T},
                                         {Action::AttackMoveChamp, Action::AttackMoveAny, Action::F, Action::G, Action::Recall}};
    static constexpr Action kFlat[2][5] = {{Action::Q, Action::W, Action::E, Action::R, Action::T}, {Action::Item1, Action::Item2, Action::Item3, Action::Item4, Action::Item5}};
    for (const HandMoves::Fold& f : out.folds)
        presses_.push_back({std::uint8_t(f.pose == 'U' ? kUp[f.hand][f.finger] : kFlat[f.hand][f.finger]), f.pose == 'F' && f.hand == 0});
    static constexpr Action kBend[] = {Action::Q, Action::W, Action::E, Action::R, Action::Y};  // push, sweep, rise, slam, both hands push
    for (int b : out.bends) presses_.push_back({std::uint8_t(kBend[b])});
    for (const GestureEvent& g : out.gestures) {
        const std::uint8_t d = s.gesture_do[std::size_t(g.g)];
        said_ = std::format("{}: {}", tr(kGestureNames[int(g.g)]), tr(do_name(d))), said_at_ = now_s;
        if (d != kDoNothing) presses_.push_back({d, false, g.dx, g.dy});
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

void FaceTrack::take_line(const Settings& s, std::string_view sv, double now_s) {
    std::string line(sv);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.starts_with("E ")) {
        problem_ = last_error_ = line.substr(2);
        return;
    }
    if (line.starts_with("S ")) {  // [U-635] once a second: frames per second, the camera's name
        char name[256]{};
        float f = 0;
        if (std::sscanf(line.c_str(), "S %f %255[^\n]", &f, name) >= 1) fps_ = f, cam_name_ = name, problem_.clear();
        return;
    }
    if (line.starts_with("K ")) {  // [U-704] a hand: its score, 21 points in the picture, 21 in metres
        constexpr int kN = 1 + 21 * 2 + 21 * 3;
        std::array<float, kN> v{};
        const char* c = line.c_str() + 2;
        int n = 0;
        for (char* end = nullptr; n < kN; ++n, c = end)
            if (v[std::size_t(n)] = std::strtof(c, &end); end == c) break;
        if (n < kN) return;
        HandPts h;
        for (int i = 0; i < 21; ++i)
            h.img[std::size_t(i)] = {v[std::size_t(1 + i * 2)], v[std::size_t(2 + i * 2)]},
            h.world[std::size_t(i)] = {v[std::size_t(43 + i * 3)], v[std::size_t(44 + i * 3)], v[std::size_t(45 + i * 3)]};
        frame_hands_.push_back(h);
        return;
    }
    int face = 0;
    float v[11]{};
    v[10] = -1;  // (em_face before [U-704] sent no nose)
    if (std::sscanf(line.c_str(), "F %d %f %f %f %f %f %f %f %f %f %f %f", &face, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &v[10]) >= 11) {
        last_line_ = now_s, got_line_ = true;
        if (face) face_line(s, v, now_s);
        if (face && v[10] >= 0) nose_x_ = v[10];
        if (hands_mode_ || !frame_hands_.empty() || hand[0].seen || hand[1].seen) hands_frame(s, now_s);  // (em_face sends no hands)
    }
}

FaceTrack::Pads FaceTrack::step(const Settings& s, double now_s) {
    if (!s.face_on) {  // off: nothing runs
        if (proc_) stop();
        return {};
    }
    if (camera_ != s.face_camera || camera_name_set_ != s.face_camera_name || hands_want_ != s.hands_on) {
        if (hands_want_ != s.hands_on) hands_problem_.clear();  // [U-635] switched on again: try Python again
        stop();
        retry_at_ = 0;
        camera_ = s.face_camera, camera_name_set_ = s.face_camera_name, hands_want_ = s.hands_on;
    }
    if (!proc_ && now_s >= retry_at_) {
        retry_at_ = now_s + 3;
        start(s);
    }
    if (!proc_) return {};
    if (SDL_IOStream* io = SDL_GetProcessOutput(proc_)) {
        char tmp[4096];
        for (std::size_t n; (n = SDL_ReadIO(io, tmp, sizeof tmp)) > 0;) buf_.append(tmp, n);
    }
    for (std::size_t nl; (nl = buf_.find('\n')) != std::string::npos; buf_.erase(0, nl + 1)) take_line(s, std::string_view(buf_).substr(0, nl), now_s);
    int exit_code = 0;
    if (SDL_WaitProcess(proc_, false, &exit_code)) {  // it stopped by itself (no camera, no Python, no models …)
        SDL_DestroyProcess(proc_);
        proc_ = nullptr, ok_ = false, fps_ = -1;
        if (SDL_getenv("EM_FACE_REPLAY")) {  // [U-704] the recording is over: it stays over (a test never opens a camera)
            retry_at_ = 1e300, problem_ = "The recording is over";
        } else if (hands_mode_ && exit_code != 4 && exit_code != 6) {  // [U-635] not the camera: Python / mediapipe / the models are missing → em_face at once
            hands_problem_ = !last_error_.empty() ? last_error_ : std::format("Python stopped (exit code {})", exit_code);
            retry_at_ = now_s;
        } else {
            retry_at_ = now_s + 5;
            problem_ = !last_error_.empty() ? last_error_ : "The tracking program stopped: is the camera free?";
        }
        pads_ = {};
        return {};
    }
    return update(s, now_s);
}

FaceTrack::Pads FaceTrack::update(const Settings& s, double now_s) {
    Pads out;
    for (Hand& hd : hand)
        if (now_s - hd.at > 0.5) hd.seen = false;
    // [U-635] a face missing for a moment (one frame the tracker lost) keeps the arrows; lost = 0.7 s without it
    ok_ = now_s - face_at_ < 0.7 && now_s - last_line_ < 1;
    if (!ok_) {
        had_face_ = false;
        eyes_closed_at_ = -1;
        up_ = down_ = left_ = right_ = false, slide_ = 0, pads_ = {};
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
        up_ = down_ = left_ = right_ = false, slide_ = 0;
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
    // [U-704] an open mouth = S only when held a moment (speech opens it for a blink), and never while voice control hears a sound
    const bool open = s.face_mouth_stop && mouth > float(s.face_mouth) / 100.f && now_s >= mouth_quiet_until_;
    if (!open) mouth_open_since_ = -1;
    else if (mouth_open_since_ < 0) mouth_open_since_ = now_s;
    out.stop = open && now_s - mouth_open_since_ >= 0.25;
    // [U-704] moving the head sideways turns the base directions — only while the head looks ahead. A TURNED head moves the eyes sideways
    // too (they sit in front of the neck), so walking left / right turned the base on and on: the champion walked in circles.
    if (s.face_slide_turn && !left_ && !right_ && std::abs(rel_yaw) < 0.5f * float(std::min(s.face_left, s.face_right))) {
        const float lim = float(s.face_slide) / 100.f;
        slide_ = rel_tx > lim ? 1 : rel_tx < -lim ? -1 : std::abs(rel_tx) < lim * 0.75f ? 0 : slide_;
    } else {
        slide_ = 0;
    }
    out.turn = slide_;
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
// the dots are the gaze; [U-704] eight arrows around it (the one held lights up: two held = the diagonal) and a line = the way the
// champion is sent on the screen now (after the camera's turn)
void FaceTrack::draw(SDL_Renderer* r, float x, float y, float size, double now_s) const {
    using namespace gfx;
    (void)now_s;
    fill_rect(r, x, y, size, size, {10, 12, 18, 200});
    rect(r, x, y, size, size, {90, 90, 110});
    const float cx = x + size / 2, cy = y + size / 2, R = size * 0.25f;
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
    // the arrows: the one held now is lit (up + right = the up-right one)
    const int hx = int(pads_.right) - int(pads_.left), hy = int(pads_.down) - int(pads_.up);
    const float d = size * 0.4f;
    for (int ax = -1; ax <= 1; ++ax)
        for (int ay = -1; ay <= 1; ++ay) {
            if (ax == 0 && ay == 0) continue;
            const float l = std::hypot(float(ax), float(ay)), dx = float(ax) / l, dy = float(ay) / l, a = size * (l > 1 ? 0.065f : 0.07f);
            const SDL_FPoint tip{cx + dx * (d + a * 0.6f), cy + dy * (d + a * 0.6f)}, b1{cx + dx * d - dy * a, cy + dy * d + dx * a}, b2{cx + dx * d + dy * a, cy + dy * d - dx * a};
            if (ax == hx && ay == hy) fill_tri(r, tip, b1, b2, {255, 220, 90});
            else line(r, tip.x, tip.y, b1.x, b1.y, {90, 90, 100}), line(r, b1.x, b1.y, b2.x, b2.y, {90, 90, 100}), line(r, b2.x, b2.y, tip.x, tip.y, {90, 90, 100});
        }
    if (shown_dx != 0 || shown_dy != 0) {  // [U-704] where the champion goes on the screen
        const float ex = cx + shown_dx * size * 0.33f, ey = cy + shown_dy * size * 0.33f;
        for (float o : {-1.f, 0.f, 1.f}) line(r, cx + o * shown_dy, cy - o * shown_dx, ex + o * shown_dy, ey - o * shown_dx, {90, 220, 255});
        fill_circle(r, ex, ey, std::max(2.f, size * 0.03f), {90, 220, 255});
    }
    if (pads_.stop) text(r, x + 4, y + size - 14, "S", {255, 150, 120});
    if (pads_.turn) text(r, x + size - 14, y + size - 14, pads_.turn > 0 ? ">" : "<", {90, 220, 255});
}

// [U-704] the two hands as the camera sees them: their 21 points joined (the folded fingers' tips yellow), what each one shows under it,
// the last gesture and what it did; a hand not seen: a grey outline
void FaceTrack::draw_hands(SDL_Renderer* r, float x, float y, float w, float h, double now_s) const {
    using namespace gfx;
    static constexpr int kBones[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {0, 5}, {5, 6}, {6, 7}, {7, 8}, {5, 9}, {9, 10}, {10, 11}, {11, 12},
                                        {9, 13}, {13, 14}, {14, 15}, {15, 16}, {13, 17}, {0, 17}, {17, 18}, {18, 19}, {19, 20}};
    for (int hi = 0; hi < 2; ++hi) {
        const Hand& hd = hand[std::size_t(hi)];
        const HandRead& rd = moves_.read(hi);
        const float x0 = x + float(hi) * (w + 6);
        fill_rect(r, x0, y, w, h, {10, 12, 18, 200});
        rect(r, x0, y, w, h, {90, 90, 110});
        const float bx = x0 + 4, by = y + 16, bw = w - 8, bh = h - 32;  // the drawing's box (labels above and under it)
        if (hd.seen) {
            float lo_x = 1e9f, lo_y = 1e9f, hi_x = -1e9f, hi_y = -1e9f;
            for (const auto& p : hd.pts.img) lo_x = std::min(lo_x, p[0]), hi_x = std::max(hi_x, p[0]), lo_y = std::min(lo_y, p[1]), hi_y = std::max(hi_y, p[1]);
            const float k = std::min(bw / std::max(1e-3f, hi_x - lo_x), bh / std::max(1e-3f, hi_y - lo_y)) * 0.92f;
            const float ox = bx + (bw - (hi_x - lo_x) * k) / 2 - lo_x * k, oy = by + (bh - (hi_y - lo_y) * k) / 2 - lo_y * k;
            const auto P = [&](int i) { return SDL_FPoint{ox + hd.pts.img[std::size_t(i)][0] * k, oy + hd.pts.img[std::size_t(i)][1] * k}; };
            for (const auto& b : kBones) {
                const SDL_FPoint a = P(b[0]), c = P(b[1]);
                for (float o : {-0.5f, 0.5f}) line(r, a.x + o, a.y, c.x + o, c.y, {170, 240, 180});
            }
            for (int f = 0; f < 5; ++f) {
                const SDL_FPoint t = P(4 + f * 4);
                fill_circle(r, t.x, t.y, 2.5f, rd.folded[std::size_t(f)] ? Rgba{255, 200, 90} : Rgba{230, 240, 230});
            }
            const SDL_FPoint wr = P(0);
            fill_circle(r, wr.x, wr.y, 3, {120, 200, 255});
        } else {  // a palm and five fingers in grey (the left hand's thumb on the right, as seen in a mirror)
            const float pw = bw * 0.5f, ph = bh * 0.32f, px = bx + (bw - pw) / 2, py = by + bh * 0.5f;
            rect(r, px, py, pw, ph, {80, 80, 90});
            for (int f = 1; f < 5; ++f) {
                const float fx = px + pw * (float(f) - 0.5f) / 4.f;
                line(r, fx, py, fx, py - bh * (f == 2 ? 0.4f : f == 4 ? 0.26f : 0.35f), {80, 80, 90});
            }
            const float thx = hi == 0 ? px + pw : px, dir = hi == 0 ? 1.f : -1.f;
            line(r, thx, py + ph * 0.6f, thx + dir * bw * 0.2f, py + ph * 0.6f - bw * 0.15f, {80, 80, 90});
        }
        const std::string& lab = hi == 0 ? tr("Left hand") : tr("Right hand");
        const std::string& pose = tr(kHandShapeNames[int(hd.seen ? rd.shape : HandShape::None)]);
        text(r, x0 + 4, y + 3, fit_text(lab, w - 8), {200, 200, 210});
        text(r, x0 + 4, y + h - 13, fit_text(pose, w - 8), hd.seen ? Rgba{170, 240, 180} : Rgba{110, 110, 120});
    }
    if (now_s - said_at_ < 2) text(r, x, y + h + 4, fit_text(said_, 2 * w + 6), {255, 220, 90});
}

}  // namespace em
