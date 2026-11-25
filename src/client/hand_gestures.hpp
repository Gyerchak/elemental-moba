#pragma once
// [U-704] The hands, read from their 21 points (MediaPipe's order: 0 the wrist, 1-4 the thumb, 5-8 the index finger, 9-12 the middle,
// 13-16 the ring, 17-20 the little finger) that hands/em_hands.py sends. Pure numbers (no window, no camera): a check program feeds it
// recorded hands. What a hand shows (fingers folded, up / flat, its shape) and what the hands do over time: [U-567] a finger folds,
// [U-704] a shape held a moment, a swipe, both hands together, [U-568] the bending moves.
#include <array>
#include <cstdint>
#include <vector>

namespace em {

struct HandPts {  // one hand in one frame, as the player sees himself (mirrored like the face when the face is)
    std::array<std::array<float, 2>, 21> img{};    // in the picture, 0 … 1, y down
    std::array<std::array<float, 3>, 21> world{};  // metres around the hand (x and y as in the picture)
};

enum class HandShape : std::uint8_t { None, Open, Fist, Pinch, Point, ThumbUp, ThumbDown, Other };
inline constexpr const char* kHandShapeNames[] = {"not seen", "open palm", "fist", "pinch", "pointing", "thumb up", "thumb down", "other"};

struct HandRead {               // what one hand shows now
    char pose = 'N';            // [U-567] U up (fingers to the sky), F flat (the palm to the ground), N other
    std::array<bool, 5> folded{};  // thumb … little finger
    HandShape shape = HandShape::None;
    float dir_x = 0, dir_y = 0;  // pointing / the thumb: the way in the picture (a unit vector, y down)
};
[[nodiscard]] HandRead read_hand(const HandPts& h);

// [U-704] the gestures the player can set (Options): each does one action (settings.hpp: gesture_do)
enum class Gesture : std::uint8_t {
    PinchLeft, PinchRight, FistLeft, FistRight, PalmOpen, Point, ThumbUp, ThumbDown,
    SwipeLeft, SwipeRight, SwipeUp, SwipeDown, BothFists, HandsTogether, Count
};
inline constexpr int kGestures = int(Gesture::Count);
inline constexpr const char* kGestureNames[kGestures] = {
    "Pinch, left hand", "Pinch, right hand", "Fist, left hand", "Fist, right hand", "Open palm (held)", "Point (that way)",
    "Thumb up", "Thumb down", "Swipe left", "Swipe right", "Swipe up", "Swipe down", "Both fists", "Hands together"};
inline constexpr const char* kGestureIds[kGestures] = {"pinch_l", "pinch_r", "fist_l", "fist_r", "palm", "point", "thumb_up", "thumb_down",
                                                       "swipe_l", "swipe_r", "swipe_u", "swipe_d", "both_fists", "together"};

struct GestureEvent {
    Gesture g;
    float dx = 0, dy = 0;  // the way it points / swipes, on the screen (a unit vector, y down); 0 0 = none
};

// the moves over time. feed() once a frame with the hands seen now (nullptr = not seen); 0 left, 1 right (the player's own).
class HandMoves {
public:
    enum Mode { Fingers = 0, Gestures = 1, Bending = 2 };
    struct Fold { int hand, finger; char pose; };  // [U-567] a finger folded just now, and the hand's pose then
    struct Out {
        std::vector<GestureEvent> gestures;  // [U-704]
        std::vector<Fold> folds;
        std::vector<int> bends;              // [U-568] 0 push, 1 sweep, 2 rise, 3 slam, 4 both hands push
    };
    void feed(double t, const HandPts* left, const HandPts* right, int mode, Out& out);
    [[nodiscard]] const HandRead& read(int h) const { return read_[std::size_t(h)]; }
    void clear() { *this = {}; }

private:
    struct Track {
        HandShape shape = HandShape::None, fired = HandShape::None;
        double since = 0, seen_since = -1, swipe_ok = 0;
        std::array<int, 5> fold_frames{};
        std::vector<std::array<float, 4>> hist;  // (t, wrist x, wrist y, size) over the last 0.35 s
        GestureEvent pending{Gesture::Count};    // a one-hand fist waits a moment: the other may make it "both fists"
        double pending_at = 0;
    };
    std::array<Track, 2> tr_{};
    std::array<HandRead, 2> read_{};
    bool together_ = false, both_fists_ = false;
    double bend_at_ = -10;
};

}  // namespace em
