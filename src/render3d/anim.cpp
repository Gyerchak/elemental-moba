// [U-667] See anim.hpp.
#include "render3d/anim.hpp"

#include <algorithm>

namespace em::r3d {

namespace {

struct Local {
    Vec3 t;
    Quat r;
    Vec3 s{1, 1, 1};
};

// the value of one channel at time t: the two keys around it, mixed (rotations along the sphere)
void sample(const Channel& c, float t, Local& out) {
    const std::size_t n = c.times.size(), k = c.path == Channel::Path::R ? 4 : 3;
    std::size_t i = std::size_t(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin());
    std::size_t a = i == 0 ? 0 : i - 1, b = std::min(i, n - 1);
    float q = 0;
    if (a != b && !c.step) q = std::clamp((t - c.times[a]) / std::max(c.times[b] - c.times[a], 1e-6f), 0.f, 1.f);
    const float* va = &c.values[a * k];
    const float* vb = &c.values[b * k];
    switch (c.path) {
        case Channel::Path::T: out.t = lerp({va[0], va[1], va[2]}, {vb[0], vb[1], vb[2]}, q); break;
        case Channel::Path::S: out.s = lerp({va[0], va[1], va[2]}, {vb[0], vb[1], vb[2]}, q); break;
        case Channel::Path::R: out.r = slerp({va[0], va[1], va[2], va[3]}, {vb[0], vb[1], vb[2], vb[3]}, q); break;
    }
}

void pose_of(const ModelData& m, int clip, float t, std::vector<Local>& out) {
    out.resize(m.joints.size());
    for (std::size_t j = 0; j < m.joints.size(); ++j) out[j] = {m.joints[j].t, m.joints[j].r, m.joints[j].s};
    if (clip < 0 || std::size_t(clip) >= m.clips.size()) return;
    for (const Channel& c : m.clips[std::size_t(clip)].channels) sample(c, t, out[std::size_t(c.joint)]);
}

}  // namespace

void AnimState::play(int c, double now, bool looped, float spd, float fade_s, bool restart) {
    if (c == clip) {  // the same animation: no blend ever ([U-665]); a restart begins it again at once
        speed = spd, loop = looped;
        if (restart) start = now, from = -1;
        return;
    }
    if (clip >= 0 && fade_s > 0) from = clip, from_start = start, from_speed = speed, from_loop = loop, fade_start = now, fade = fade_s;
    else from = -1;
    clip = c, start = now, speed = spd, loop = looped;
}

float clip_time(const Clip& c, double start, double now, float speed, bool loop) {
    const double t = std::max(0.0, (now - start) * double(speed));
    if (c.duration <= 0) return 0;
    return loop ? float(std::fmod(t, double(c.duration))) : float(std::min(t, double(c.duration)));
}

void evaluate(const ModelData& m, const AnimState& st, double now, std::span<JointRows> out) {
    thread_local std::vector<Local> a, b;
    thread_local std::vector<Mat4> global;
    const auto time_of = [&](int clip, double start, float speed, bool loop) {
        return clip >= 0 && std::size_t(clip) < m.clips.size() ? clip_time(m.clips[std::size_t(clip)], start, now, speed, loop) : 0.f;
    };
    pose_of(m, st.clip, time_of(st.clip, st.start, st.speed, st.loop), a);
    if (st.from >= 0 && st.fade > 0 && now < st.fade_start + st.fade) {  // the cross-fade from the animation before
        pose_of(m, st.from, time_of(st.from, st.from_start, st.from_speed, st.from_loop), b);
        float w = float((now - st.fade_start) / st.fade);
        w = w * w * (3 - 2 * w);
        for (std::size_t j = 0; j < a.size(); ++j)
            a[j] = {lerp(b[j].t, a[j].t, w), slerp(b[j].r, a[j].r, w), lerp(b[j].s, a[j].s, w)};
    }
    global.resize(m.joints.size());
    for (std::size_t j = 0; j < m.joints.size() && j < out.size(); ++j) {
        const Mat4 local = trs(a[j].t, a[j].r, a[j].s);
        const int p = m.joints[j].parent;
        global[j] = (p >= 0 ? global[std::size_t(p)] : m.skeleton_root) * local;
        const Mat4 s = global[j] * m.joints[j].inverse_bind;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c) out[j].r[r][c] = s.at(r, c);
    }
}

}  // namespace em::r3d
