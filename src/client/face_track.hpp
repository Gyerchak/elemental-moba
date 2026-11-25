#pragma once
// [U-551] The game's side of control by the face: the tracking program (em_face) runs on its own, on another part of the processor, and only while the
// setting is on. It sends numbers, never a picture. This turns them into held arrows. The base position: both eyes closed for 3 s, or 3 s after coming back into the frame.
// [U-635] The hands program (Python) is tried first when hand control is on; when it cannot run, em_face takes over (face only). The angles are smoothed,
// a short loss of the face keeps the arrows, and the first base is taken by itself after 1 s of a still head.
// [U-704] The hands come as their 21 points: which hand it is = where it is next to the face, as the player sees himself (the same mirror as the
// face: the two can no longer disagree); what they do: client/hand_gestures.hpp. Test hook: EM_FACE_REPLAY=<file> plays recorded landmarks
// (hands/em_hands.py --replay) instead of the camera.
#include <SDL3/SDL.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "client/hand_gestures.hpp"
#include "client/settings.hpp"

namespace em {

class FaceTrack {
public:
    struct Pads { bool up = false, down = false, left = false, right = false, stop = false; int turn = 0; };
    struct Press { std::uint8_t todo; bool ctrl = false; float dx = 0, dy = 0; };  // [U-567][U-704] an action (or kDo…) once; Ctrl = level up; dx dy = a way on the screen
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
    // [U-704] one line of the tracking program, then what it means now (step() does both; a check program feeds recorded lines)
    void take_line(const Settings& s, std::string_view line, double now_s);
    Pads update(const Settings& s, double now_s);
    void quiet_mouth(double until_s) { mouth_quiet_until_ = until_s; }  // [U-705] voice control hears a sound: an open mouth is speech, not S
    // the live drawing made from the numbers (never the picture): the head, eyes, mouth, gaze, the arrows held and [U-704] the way the
    // champion is sent on the screen; the hands as their points, what they show, the last gesture
    void draw(SDL_Renderer* r, float x, float y, float size, double now_s) const;
    void draw_hands(SDL_Renderer* r, float x, float y, float w, float h, double now_s) const;
    struct Hand { bool seen = false; double at = 0; HandPts pts; };
    std::array<Hand, 2> hand{};  // 0 left, 1 right (the person's own)
    [[nodiscard]] const HandRead& hand_read(int h) const { return moves_.read(h); }
    float gaze_x = 0, gaze_y = 0;  // −1 … 1, relative to the base
    float yaw = 0, pitch = 0, roll = 0, tx = 0, ty = 0, eye_l = 1, eye_r = 1, mouth = 0;  // now (degrees; share of the face's width); yaw, pitch, roll, tx smoothed
    float rel_yaw = 0, rel_pitch = 0, rel_tx = 0;
    float shown_dx = 0, shown_dy = 0;  // [U-704] the way the arrows send the champion on the screen now (0 0 = standing); the game sets it

private:
    SDL_Process* proc_ = nullptr;
    std::string buf_, problem_, hands_problem_, cam_name_, last_error_;
    bool ok_ = false, had_face_ = false, have_base_ = false, want_reset_ = false, talking_ = false, got_line_ = false;
    bool up_ = false, down_ = false, left_ = false, right_ = false;
    int slide_ = 0;  // [U-704] the head held sideways (−1 / 1), with a little give
    float base_yaw_ = 0, base_pitch_ = 0, base_tx_ = 0, base_gx_ = 0, base_gy_ = 0, raw_gx_ = 0, raw_gy_ = 0, mouth_last_ = 0, nose_x_ = 0.5f;
    float fps_ = -1, still_yaw_ = 0, still_pitch_ = 0;
    double eyes_closed_at_ = -1, back_at_ = -1, last_line_ = 0, mouth_change_ = -10, retry_at_ = 0, face_at_ = -10, still_since_ = 0, base_at_ = -10;
    double mouth_open_since_ = -1, mouth_quiet_until_ = -1;
    int camera_ = -1;
    std::string camera_name_set_;
    bool hands_mode_ = false, hands_want_ = false;
    Pads pads_;
    std::vector<HandPts> frame_hands_;  // [U-704] this frame's hands (as the camera sees them) until its face line
    HandMoves moves_;
    std::string said_;  // [U-704] the last gesture and what it did (shown a moment)
    double said_at_ = -10;
    std::vector<Press> presses_;
    void start(const Settings& s);
    bool spawn(const std::vector<std::string>& argv);
    void face_line(const Settings& s, const float* v, double now_s);
    void hands_frame(const Settings& s, double now_s);
};

}  // namespace em
