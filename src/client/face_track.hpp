#pragma once
// [U-551] The game's side of control by the face: the tracking program (em_face) runs on its own, on another part of the processor, and only while the
// setting is on. It sends numbers, never a picture. This turns them into held arrows. The base position: both eyes closed for 3 s, or 3 s after coming back into the frame.
#include <SDL3/SDL.h>

#include <string>

#include "client/settings.hpp"

namespace em {

class FaceTrack {
public:
    struct Pads { bool up = false, down = false, left = false, right = false, stop = false; int turn = 0; };
    ~FaceTrack() { stop(); }
    Pads step(const Settings& s, double now_s);
    void stop();
    [[nodiscard]] bool ok() const { return ok_; }
    [[nodiscard]] bool running() const { return proc_ != nullptr; }
    [[nodiscard]] bool mouth_moving() const { return talking_; }
    [[nodiscard]] const std::string& problem() const { return problem_; }
    void reset_base() { want_reset_ = true; }
    float gaze_x = 0, gaze_y = 0;  // −1 … 1, relative to the base
    float yaw = 0, pitch = 0, roll = 0, tx = 0, ty = 0, eye_l = 1, eye_r = 1, mouth = 0;  // now (degrees; share of the face's width)
    float rel_yaw = 0, rel_pitch = 0, rel_tx = 0;

private:
    SDL_Process* proc_ = nullptr;
    std::string buf_, problem_;
    bool ok_ = false, had_face_ = false, have_base_ = false, want_reset_ = false, talking_ = false;
    bool up_ = false, down_ = false, left_ = false, right_ = false;
    float base_yaw_ = 0, base_pitch_ = 0, base_tx_ = 0, base_gx_ = 0, base_gy_ = 0, raw_gx_ = 0, raw_gy_ = 0, mouth_last_ = 0;
    double eyes_closed_at_ = -1, back_at_ = -1, last_line_ = 0, mouth_change_ = -10, retry_at_ = 0;
    int camera_ = -1;
    void start(int camera);
};

}  // namespace em
