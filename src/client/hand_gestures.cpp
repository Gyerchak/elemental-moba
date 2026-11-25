// [U-704] See hand_gestures.hpp.
#include "client/hand_gestures.hpp"

#include <algorithm>
#include <cmath>

namespace em {

namespace {
float d3(const HandPts& h, int a, int b) {
    const auto &p = h.world[std::size_t(a)], &q = h.world[std::size_t(b)];
    return std::hypot(q[0] - p[0], q[1] - p[1], q[2] - p[2]);
}
float d2(const std::array<float, 2>& p, const std::array<float, 2>& q) { return std::hypot(q[0] - p[0], q[1] - p[1]); }
}  // namespace

// [U-567] the fingers and the pose (as hands/em_hands.py did it before); [U-704] the shape. Distances in metres around the hand, so
// the hand's size and how far it is from the camera do not matter; ways (pointing, the thumb) from the same points seen from the front.
HandRead read_hand(const HandPts& h) {
    HandRead r;
    const auto v = [&](int a, int b) {
        const auto &p = h.world[std::size_t(a)], &q = h.world[std::size_t(b)];
        return std::array<float, 3>{q[0] - p[0], q[1] - p[1], q[2] - p[2]};
    };
    const auto norm = [](const std::array<float, 3>& x) { return std::max(1e-6f, std::hypot(x[0], x[1], x[2])); };
    const auto up = v(0, 9), a = v(0, 5), b = v(0, 17);
    const std::array<float, 3> n{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    if (-up[1] > 0.75f * norm(up)) r.pose = 'U';  // (y goes down in the picture)
    else if (std::abs(n[1]) > 0.7f * norm(n)) r.pose = 'F';
    r.folded[0] = d3(h, 4, 17) < d3(h, 3, 17) * 0.95f || d3(h, 4, 9) < d3(h, 2, 9) * 0.8f;
    constexpr int kTip[4][2] = {{8, 6}, {12, 10}, {16, 14}, {20, 18}};
    for (int f = 0; f < 4; ++f) r.folded[std::size_t(f + 1)] = d3(h, 0, kTip[f][0]) < d3(h, 0, kTip[f][1]) * 1.05f;
    const float palm = std::max(1e-4f, d3(h, 0, 9));
    const bool four = r.folded[1] && r.folded[2] && r.folded[3] && r.folded[4];
    const bool thumb_out = !r.folded[0] && d3(h, 4, 5) > 0.6f * palm;
    const auto way = [&](int from, int to) {  // a way seen from the front (x, y of the metres: no stretch of the picture)
        const float x = h.world[std::size_t(to)][0] - h.world[std::size_t(from)][0], y = h.world[std::size_t(to)][1] - h.world[std::size_t(from)][1];
        const float l = std::max(1e-6f, std::hypot(x, y));
        r.dir_x = x / l, r.dir_y = y / l;
    };
    if (d3(h, 4, 8) < 0.3f * palm && d3(h, 0, 8) > 1.05f * d3(h, 0, 5)) {
        r.shape = HandShape::Pinch;  // the thumb's tip on the index finger's tip (the index not folded into a fist)
    } else if (four && thumb_out) {
        way(2, 4);
        r.shape = r.dir_y < -0.6f ? HandShape::ThumbUp : r.dir_y > 0.6f ? HandShape::ThumbDown : HandShape::Fist;
    } else if (four) {
        r.shape = HandShape::Fist;
    } else if (!r.folded[1] && r.folded[2] && r.folded[3] && r.folded[4]) {
        r.shape = HandShape::Point;
        way(5, 8);
    } else if (std::ranges::none_of(r.folded, [](bool f) { return f; })) {
        r.shape = HandShape::Open;
    } else {
        r.shape = HandShape::Other;
    }
    return r;
}

void HandMoves::feed(double t, const HandPts* left, const HandPts* right, int mode, Out& out) {
    const HandPts* p[2] = {left, right};
    for (int h = 0; h < 2; ++h) {
        Track& k = tr_[std::size_t(h)];
        if (!p[h]) {
            k = Track{};
            read_[std::size_t(h)] = {};
            continue;
        }
        if (k.seen_since < 0) k.seen_since = t, k.since = t;
        const HandRead r = read_hand(*p[h]);
        read_[std::size_t(h)] = r;
        k.hist.push_back({float(t), p[h]->img[0][0], p[h]->img[0][1], d2(p[h]->img[0], p[h]->img[9])});
        std::erase_if(k.hist, [&](const auto& e) { return t - double(e[0]) > 0.35; });
        if (mode == Fingers) {  // [U-567] a finger that folds (2 frames in a row) presses once, while at least two others are open
            const int open = int(std::ranges::count(r.folded, false));
            for (int i = 0; i < 5; ++i) {
                int& n = k.fold_frames[std::size_t(i)];
                n = r.folded[std::size_t(i)] ? n + 1 : 0;
                if (n == 2 && open >= 2 && (r.pose == 'U' || r.pose == 'F')) out.folds.push_back({h, i, r.pose});
            }
        }
    }
    if (mode == Bending) {  // [U-568] whole moves of the arms, as benders move: a push forward, a sweep, raising, slamming down
        if (t - bend_at_ < 0.7) return;
        std::array<std::array<float, 3>, 2> mv{};
        std::array<bool, 2> has{};
        for (int h = 0; h < 2; ++h) {
            const auto& hs = tr_[std::size_t(h)].hist;
            if (hs.size() < 4) continue;
            const auto &a = hs.front(), &b = hs.back();
            const float dt = std::max(1e-3f, b[0] - a[0]);
            mv[std::size_t(h)] = {(b[1] - a[1]) / dt, (b[2] - a[2]) / dt, (b[3] / std::max(1e-3f, a[3]) - 1) / dt};
            has[std::size_t(h)] = true;
        }
        int bend = -1;
        const int pushes = int(has[0] && mv[0][2] > 1.4f) + int(has[1] && mv[1][2] > 1.4f);
        if (pushes == 2) bend = 4;
        else if (pushes == 1) bend = 0;
        for (int h = 0; h < 2 && bend < 0; ++h) {
            if (!has[std::size_t(h)]) continue;
            const float vx = mv[std::size_t(h)][0], vy = mv[std::size_t(h)][1];
            if (std::abs(vx) > 1.6f && std::abs(vx) > std::abs(vy) * 1.5f) bend = 1;
            else if (vy < -1.2f && -vy > std::abs(vx) * 1.5f) bend = 2;
            else if (vy > 1.2f && vy > std::abs(vx) * 1.5f) bend = 3;
        }
        if (bend >= 0) {
            out.bends.push_back(bend), bend_at_ = t;
            for (Track& k : tr_) k.hist.clear();
        }
        return;
    }
    if (mode != Gestures) return;
    // [U-704] both hands together (clapped, joined): once, when they meet
    if (left && right) {
        const float gap = d2(left->img[0], right->img[0]), size = (d2(left->img[0], left->img[9]) + d2(right->img[0], right->img[9])) / 2;
        if (!together_ && gap < 1.1f * size) together_ = true, out.gestures.push_back({Gesture::HandsTogether});
        else if (together_ && gap > 1.7f * size) together_ = false;
    } else {
        together_ = false;
    }
    const bool fists = left && right && read_[0].shape == HandShape::Fist && read_[1].shape == HandShape::Fist;
    if (!fists) both_fists_ = false;
    for (int h = 0; h < 2; ++h) {
        if (!p[h]) continue;
        Track& k = tr_[std::size_t(h)];
        const HandRead& r = read_[std::size_t(h)];
        if (r.shape != k.shape) k.shape = r.shape, k.since = t;
        // a hand that moves fast: its shape is not counted (a blur), a swipe maybe
        float speed = 0, sx = 0, sy = 0, span = 0;
        if (k.hist.size() >= 2) {
            const auto &a = k.hist.front(), &b = k.hist.back();
            span = b[0] - a[0], sx = b[1] - a[1], sy = b[2] - a[2];
            speed = std::hypot(sx, sy) / std::max(1e-3f, span);
        }
        if (speed > 0.7f || together_) k.since = t;
        if (r.shape != HandShape::Fist && r.shape != HandShape::Pinch && t >= k.swipe_ok && span >= 0.12f) {
            Gesture g = Gesture::Count;
            if (std::abs(sx) > 0.22f && std::abs(sx) > 1.6f * std::abs(sy)) g = sx < 0 ? Gesture::SwipeLeft : Gesture::SwipeRight;
            else if (std::abs(sy) > 0.17f && std::abs(sy) > 1.6f * std::abs(sx)) g = sy < 0 ? Gesture::SwipeUp : Gesture::SwipeDown;
            if (g != Gesture::Count) {
                const float l = std::max(1e-6f, std::hypot(sx, sy));
                out.gestures.push_back({g, sx / l, sy / l});
                k.swipe_ok = t + 0.6, k.hist.clear(), k.since = t, k.fired = HandShape::Other;
                continue;
            }
        }
        // a shape held a moment fires once; a flicker of one frame does not end it (only another shape held ≥ 0.1 s does)
        constexpr double kHold[] = {0.1, 0.45, 0.15, 0.12, 0.25, 0.3, 0.3, 0.1};  // by HandShape (an open palm longer: hands come up open)
        if (k.shape == k.fired || t - k.since < kHold[std::size_t(k.shape)]) continue;
        k.fired = k.shape;
        const bool L = h == 0;
        switch (k.shape) {
            case HandShape::Pinch: out.gestures.push_back({L ? Gesture::PinchLeft : Gesture::PinchRight}); break;
            case HandShape::Fist: k.pending = {L ? Gesture::FistLeft : Gesture::FistRight}, k.pending_at = t; break;
            case HandShape::Open: out.gestures.push_back({Gesture::PalmOpen}); break;
            case HandShape::Point: out.gestures.push_back({Gesture::Point, r.dir_x, r.dir_y}); break;
            case HandShape::ThumbUp: out.gestures.push_back({Gesture::ThumbUp}); break;
            case HandShape::ThumbDown: out.gestures.push_back({Gesture::ThumbDown}); break;
            default: break;
        }
    }
    // a fist waits 0.2 s: both fists then = one gesture of both hands, not two
    if (fists && !both_fists_ && (tr_[0].pending.g != Gesture::Count || tr_[1].pending.g != Gesture::Count)) {
        both_fists_ = true;
        out.gestures.push_back({Gesture::BothFists});
        for (Track& k : tr_) k.pending = {Gesture::Count}, k.fired = HandShape::Fist;
    }
    for (Track& k : tr_)
        if (k.pending.g != Gesture::Count && t - k.pending_at >= 0.2) out.gestures.push_back(k.pending), k.pending = {Gesture::Count};
}

}  // namespace em
