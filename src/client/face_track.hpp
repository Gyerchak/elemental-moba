#pragma once
// [U-551] The game's side of control by the face: the tracking program (em_face) runs on its own, on another part of the processor, and only while the
// setting is on. It sends numbers, never a picture. This turns them into held arrows. The base position: both eyes closed for 3 s, or 3 s after coming back into the frame.
// [U-635] The hands program (Python) is tried first when hand control is on; when it cannot run, em_face takes over (face only). The angles are smoothed,
// a short loss of the face keeps the arrows, and the first base is taken by itself after 1 s of a still head.
#include <SDL3/SDL.h>

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "client/settings.hpp"

namespace em {

class FaceTrack {
public:
    struct Pads { bool up = false, down = false, left = false, right = false, stop = false; int turn = 0; };
    struct Press { Action a; bool ctrl; };  // [U-567] a finger folded = this key once (Ctrl = level up)
    ~FaceTrack() { stop(); }
    Pads step(const Settings& s, double now_s);
    void stop();
    [[nodiscard]] bool ok() const { return ok_; }
    [[nodiscard]] bool running() const { return proc_ != nullptr; }
    [[nodiscard]] bool mouth_moving() const { return talking_; }
    [[nodiscard]] const std::string& problem() const { return problem_; }
    void reset_base() { want_reset_ = true; }
    [[nodiscard]] std::vector<Press> take_presses() { return std::exchange(presses_, {}); }
    [[nodiscard]] bool hands_running() const { return proc_ && hands_mode_; }  // the Python program runs (not em_face)
    // [U-635] what the player sees in Options and in the match
    [[nodiscard]] const std::string& hands_problem() const { return hands_problem_; }  // why hand control is off ("" = it is not)
    [[nodiscard]] bool camera_open() const { return proc_ && fps_ >= 0; }
    [[nodiscard]] float fps() const { return fps_; }
    [[nodiscard]] const std::string& camera_name() const { return cam_name_; }
    [[nodiscard]] bool have_base() const { return have_base_; }
    [[nodiscard]] const Pads& pads() const { return pads_; }
    [[nodiscard]] std::string hint(double now_s) const;  // what to do now ("" = nothing to say)
    void retry() { hands_problem_.clear(), retry_at_ = 0, stop(); }  // try the hands program again (after installing Python …)
    static std::vector<std::string> cameras();           // the cameras' names, in SDL's order (does not open any)
    // the live drawing made from the numbers (never the picture): the head, eyes, mouth, gaze, the held arrows; the hands
    void draw(SDL_Renderer* r, float x, float y, float size, double now_s) const;
    void draw_hands(SDL_Renderer* r, float x, float y, float size) const;
    struct Hand { char pose = 'N'; std::array<bool, 5> folded{}; bool seen = false; double at = 0; };
    std::array<Hand, 2> hand{};  // 0 left, 1 right (the person's own)
    float gaze_x = 0, gaze_y = 0;  // −1 … 1, relative to the base
    float yaw = 0, pitch = 0, roll = 0, tx = 0, ty = 0, eye_l = 1, eye_r = 1, mouth = 0;  // now (degrees; share of the face's width); yaw, pitch, roll, tx smoothed
    float rel_yaw = 0, rel_pitch = 0, rel_tx = 0;

private:
    SDL_Process* proc_ = nullptr;
    std::string buf_, problem_, hands_problem_, cam_name_, last_error_;
    bool ok_ = false, had_face_ = false, have_base_ = false, want_reset_ = false, talking_ = false, got_line_ = false;
    bool up_ = false, down_ = false, left_ = false, right_ = false;
    float base_yaw_ = 0, base_pitch_ = 0, base_tx_ = 0, base_gx_ = 0, base_gy_ = 0, raw_gx_ = 0, raw_gy_ = 0, mouth_last_ = 0;
    float fps_ = -1, still_yaw_ = 0, still_pitch_ = 0;
    double eyes_closed_at_ = -1, back_at_ = -1, last_line_ = 0, mouth_change_ = -10, retry_at_ = 0, face_at_ = -10, still_since_ = 0, base_at_ = -10;
    int camera_ = -1;
    std::string camera_name_set_;
    bool hands_mode_ = false, hands_want_ = false, gestures_mode_ = false;
    Pads pads_;
    std::array<std::array<int, 5>, 2> fold_frames_{};  // how many lines in a row each finger has been folded
    std::vector<Press> presses_;
    void start(const Settings& s);
    bool spawn(const std::vector<std::string>& argv);
    void face_line(const Settings& s, const float* v, double now_s);
    void hand_line(const Settings& s, const std::string& line, double now_s);
};

}  // namespace em
