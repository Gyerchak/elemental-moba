// [U-551] See face_track.hpp.
#include "client/face_track.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>
#include <vector>

namespace em {

void FaceTrack::stop() {
    if (proc_) {
        SDL_KillProcess(proc_, false);
        SDL_DestroyProcess(proc_);
        proc_ = nullptr;
    }
    ok_ = false, had_face_ = false, have_base_ = false;
    buf_.clear();
}

void FaceTrack::start(const Settings& s) {
    const int camera = s.face_camera;
    camera_ = camera, hands_mode_ = s.hands_on, gestures_mode_ = s.hands_gestures;
    const char* base = SDL_GetBasePath();
    std::error_code ec;
    std::vector<std::string> argv;
    if (s.hands_on) {  // [U-567] the hands program (Python + MediaPipe) sends the face as well: one program owns the camera
        std::filesystem::path script = "hands/em_hands.py", models = "hand_models";
        if (!std::filesystem::exists(script, ec)) script = std::filesystem::path(base ? base : "") / "hands" / "em_hands.py", models = std::filesystem::path(base ? base : "") / "hand_models";
        if (!std::filesystem::exists(script, ec)) {
            problem_ = "hands/em_hands.py is not here";
            return;
        }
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
        argv = {py, script.string(), "--camera", std::to_string(camera), "--face", "1", "--gestures", s.hands_gestures ? "1" : "0", "--models", models.string()};
    } else {
        std::filesystem::path p = std::filesystem::path(base ? base : "") / "em_face";
#if defined(_WIN32)
        p += ".exe";
#endif
        if (!std::filesystem::exists(p, ec)) {
            problem_ = "The program em_face is not here: this build has no face tracking";
            return;
        }
        argv = {p.string(), "--camera", std::to_string(camera)};
    }
    std::vector<const char*> args;
    for (const auto& a : argv) args.push_back(a.c_str());
    args.push_back(nullptr);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(args.data()));
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    proc_ = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!proc_) problem_ = SDL_GetError();
    else problem_.clear();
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

FaceTrack::Pads FaceTrack::step(const Settings& s, double now_s) {
    Pads out;
    if (!s.face_on) {  // off: nothing runs
        if (proc_) stop();
        return out;
    }
    if (proc_ && (camera_ != s.face_camera || hands_mode_ != s.hands_on || gestures_mode_ != s.hands_gestures)) stop();
    if (!proc_ && now_s >= retry_at_) {
        retry_at_ = now_s + 3;
        start(s);
    }
    if (!proc_) return out;
    if (SDL_IOStream* io = SDL_GetProcessOutput(proc_)) {
        char tmp[1024];
        for (std::size_t n; (n = SDL_ReadIO(io, tmp, sizeof tmp)) > 0;) buf_.append(tmp, n);
    }
    int exit_code = 0;
    if (SDL_WaitProcess(proc_, false, &exit_code)) {  // it stopped by itself (no camera, no models …)
        SDL_DestroyProcess(proc_);
        proc_ = nullptr, ok_ = false;
        retry_at_ = now_s + 5;
        problem_ = "The tracking program stopped: is the camera free?";
        return out;
    }
    for (std::size_t nl; (nl = buf_.find('\n')) != std::string::npos; buf_.erase(0, nl + 1)) {
        const std::string line = buf_.substr(0, nl);
        if (line.starts_with("E ")) {
            problem_ = line.substr(2);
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
        float v[11]{};
        if (std::sscanf(line.c_str(), "F %d %f %f %f %f %f %f %f %f %f %f", &face, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9]) == 11) {
            ok_ = face != 0, last_line_ = now_s;
            if (ok_) {
                const float m = s.face_mirror ? -1.f : 1.f;
                yaw = v[0] * m, pitch = v[1], roll = v[2], tx = v[3] * m, ty = v[4], eye_l = v[5], eye_r = v[6], mouth = v[7], raw_gx_ = v[8] * m, raw_gy_ = v[9];
            }
        }
    }
    if (now_s - last_line_ > 1) ok_ = false;
    for (Hand& hd : hand)
        if (now_s - hd.at > 0.5) hd.seen = false;
    if (!ok_) {
        had_face_ = false;
        eyes_closed_at_ = -1;
        return out;
    }
    if (!had_face_) back_at_ = now_s;  // back in the frame: 3 s later this is the new base
    had_face_ = true;
    bool closed = eye_l < 0.17f && eye_r < 0.17f;
    if (!closed) eyes_closed_at_ = -1;
    else if (eyes_closed_at_ < 0) eyes_closed_at_ = now_s;
    const bool by_eyes = s.face_eyes_reset && closed && now_s - eyes_closed_at_ >= 3;
    const bool by_return = back_at_ >= 0 && now_s - back_at_ >= 3;
    if (want_reset_ || by_eyes || by_return || !have_base_) {
        if (by_return || want_reset_ || by_eyes) {
            base_yaw_ = yaw, base_pitch_ = pitch, base_tx_ = tx, base_gx_ = raw_gx_, base_gy_ = raw_gy_;
            have_base_ = true;
            back_at_ = -1, want_reset_ = false;
            if (by_eyes) eyes_closed_at_ = now_s;
        }
    }
    if (!have_base_) return out;
    rel_yaw = yaw - base_yaw_, rel_pitch = pitch - base_pitch_, rel_tx = tx - base_tx_;
    gaze_x = std::clamp((raw_gx_ - base_gx_) * 2.2f, -1.f, 1.f), gaze_y = std::clamp((raw_gy_ - base_gy_) * 2.2f, -1.f, 1.f);
    // the mouth moving = speaking (for the microphone mode that listens to the camera)
    if (std::abs(mouth - mouth_last_) > 0.05f) mouth_change_ = now_s, mouth_last_ = mouth;
    talking_ = now_s - mouth_change_ < 0.6;
    if (closed) return out;
    // held with a little give, so the arrows do not flicker at the edge
    const auto hold = [](bool& on, float v, float deg) { on = on ? v > deg * 0.75f : v > deg; };
    hold(up_, rel_pitch, float(s.face_up)), hold(down_, -rel_pitch, float(s.face_down)), hold(right_, rel_yaw, float(s.face_right)), hold(left_, -rel_yaw, float(s.face_left));
    if (s.face_move) out.up = up_, out.down = down_, out.left = left_, out.right = right_;
    out.stop = s.face_mouth_stop && mouth > float(s.face_mouth) / 100.f;
    if (s.face_slide_turn) {
        const float lim = float(s.face_slide) / 100.f;
        out.turn = rel_tx > lim ? 1 : rel_tx < -lim ? -1 : 0;
    }
    return out;
}

}  // namespace em
