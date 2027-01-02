// [U-667] See anim.hpp.
#include "render3d/anim.hpp"
#include "render3d/motion_slots.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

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
    evaluate(m, st, now, out, {});
}

void evaluate(const ModelData& m, const AnimState& st, double now, std::span<JointRows> out, PoseLayer layer) {
    thread_local std::vector<Local> a, b;
    thread_local std::vector<Mat4> global;
    const auto time_of = [&](int clip, double start, double at, float speed, bool loop) {
        return clip >= 0 && std::size_t(clip) < m.clips.size() ? clip_time(m.clips[std::size_t(clip)], start, at, speed, loop) : 0.f;
    };
    const auto hidden = [&](int id, float time) {
        if (id < 0 || std::size_t(id) >= m.clips.size()) return -1;
        const auto& c = m.clips[std::size_t(id)];
        return prop_hidden(time, c.hide_at, c.return_at) ? c.prop_joint : -1;
    };
    const float time = time_of(st.clip, st.start, now, st.speed, st.loop);
    pose_of(m, st.clip, time, a);
    const int hidden_joint = hidden(st.clip, time);
    if (st.from >= 0 && st.fade > 0 && now < st.fade_start + st.fade) {  // the cross-fade from the animation before
        // A cancelled one-shot must not keep advancing into its strike during fade-out.
        const double source = st.from_loop ? now : std::min(now, st.fade_start);
        const float was = time_of(st.from, st.from_start, source, st.from_speed, st.from_loop);
        pose_of(m, st.from, was, b);
        // Never blend an off-stage location into a visible hand.
        if (const int prop = hidden(st.from, was); prop >= 0 && std::size_t(prop) < a.size())
            b[std::size_t(prop)] = a[std::size_t(prop)];
        // Hit-stop can sample just before the transition. A negative smoothstep
        // weight extrapolates the previous pose, including joint translations.
        float w = std::clamp(float((now - st.fade_start) / st.fade), 0.f, 1.f);
        w = w * w * (3 - 2 * w);
        for (std::size_t j = 0; j < a.size(); ++j)
            a[j] = {lerp(b[j].t, a[j].t, w), slerp(b[j].r, a[j].r, w), lerp(b[j].s, a[j].s, w)};
    }
    if (layer.additive >= 0 && std::size_t(layer.additive) < m.clips.size() && layer.weight > 0) {
        const float weight = std::min(layer.weight, 1.f);
        for (const Channel& c : m.clips[std::size_t(layer.additive)].channels) {
            Local delta{};
            sample(c, layer.time, delta);
            Local& pose = a[std::size_t(c.joint)];
            if (c.path == Channel::Path::T) pose.t = pose.t + delta.t * weight;
            if (c.path == Channel::Path::R) pose.r = normalize(mul(pose.r, slerp({}, delta.r, weight)));
        }
    }
    const int detached = layer.detached;
    // The entire isolated attachment, including children, collapses to one point.
    if (hidden_joint >= 0 && std::size_t(hidden_joint) < a.size()) a[std::size_t(hidden_joint)].s = {0, 0, 0};
    if (detached >= 0 && std::size_t(detached) < a.size() && m.joints[std::size_t(detached)].parent >= 0)
        a[std::size_t(detached)].s = {0, 0, 0};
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

// [U-675] the ground a walk / run clip covers in one cycle: the feet's low vertices (a cluster per foot: left / right, and front / back
// for an animal) are followed through the cycle in the model's space; while a cluster is on the ground (at its lowest) it slides back
// at the body's speed. Sum the returning strokes, since a clip can contain many steps.
float clip_stride(const ModelData& m, int clip) {
    if (!m.skinned() || clip < 0 || std::size_t(clip) >= m.clips.size() || m.clips[std::size_t(clip)].duration <= 0.05f) return 0;
    const float body = m.hi.y - m.lo.y, cut = m.lo.y + 0.07f * body;
    // the feet: the vertices whose strongest joint is a foot (an animal: a lower leg), else the lowest ones; left / right, and front / back
    // for an animal
    const auto has = [&](std::string_view part) {
        return std::ranges::any_of(m.joints, [&](const Joint& j) {
            std::string n = j.name;
            std::ranges::transform(n, n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            return n.find(part) != std::string::npos;
        });
    };
    const bool quad = has("hind_");
    std::vector<bool> foot_joint(m.joints.size());
    for (std::size_t j = 0; j < m.joints.size(); ++j) {
        std::string n = m.joints[j].name;
        std::ranges::transform(n, n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        foot_joint[j] = !n.contains("loc") && !n.contains("buff") && (quad ? n.contains("_lower") : n.contains("foot") || n.contains("toe") || n.contains("ankle"));
    }
    std::vector<std::uint32_t> low;
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (int pass = 0; pass < 2 && low.size() < 8; ++pass) {  // (pass 1: no foot joints: the lowest vertices)
        low.clear(), x0 = z0 = 1e9f, x1 = z1 = -1e9f;
        for (std::uint32_t i = 0; i < m.vertices.size(); ++i) {
            const Vertex& v = m.vertices[i];
            int top = 0;
            for (int k = 1; k < 4; ++k) top = v.weights[k] > v.weights[top] ? k : top;
            if (pass == 0 ? !(v.weights[top] > 0 && foot_joint[std::min<std::size_t>(v.joints[top], foot_joint.size() - 1)]) : v.pos[1] > cut) continue;
            low.push_back(i), x0 = std::min(x0, v.pos[0]), x1 = std::max(x1, v.pos[0]), z0 = std::min(z0, v.pos[2]), z1 = std::max(z1, v.pos[2]);
        }
    }
    if (low.size() < 8) return 0;
    std::array<std::vector<std::uint32_t>, 4> feet;
    for (const std::uint32_t i : low) {
        const Vertex& v = m.vertices[i];
        feet[std::size_t((v.pos[0] > (x0 + x1) / 2 ? 1 : 0) + (quad && v.pos[2] > (z0 + z1) / 2 ? 2 : 0))].push_back(i);
    }
    constexpr int kN = 48;
    const float dur = m.clips[std::size_t(clip)].duration;
    std::vector<JointRows> rows(m.joints.size());
    std::array<std::array<float, kN>, 4> zs{};
    AnimState st;
    st.clip = clip;
    for (int n = 0; n < kN; ++n) {
        evaluate(m, st, double(dur) * n / kN, rows);
        for (std::size_t f = 0; f < 4; ++f) {
            float sz = 0;
            for (const std::uint32_t i : feet[f]) {
                const Vertex& v = m.vertices[i];
                float pz = 0;
                for (int k = 0; k < 4; ++k) {
                    const float w = float(v.weights[k]) / 255.f;
                    if (w <= 0) continue;
                    const JointRows& r = rows[std::min<std::size_t>(v.joints[k], rows.size() - 1)];
                    pz += w * (r.r[2][0] * v.pos[0] + r.r[2][1] * v.pos[1] + r.r[2][2] * v.pos[2] + r.r[2][3]);
                }
                sz += pz;
            }
            zs[f][std::size_t(n)] = feet[f].empty() ? 0.f : sz / float(feet[f].size());
        }
    }
    // Exclude the loop seam. An unmatched first/last pose is not a stride.
    float sum = 0;
    int count = 0;
    for (std::size_t f = 0; f < 4; ++f) {
        if (feet[f].empty()) continue;
        const auto [lo_z, hi_z] = std::minmax_element(zs[f].begin(), zs[f].end());
        if (*hi_z - *lo_z < 0.03f * body) continue;  // (a foot that does not swing tells nothing)
        int back = 0;
        float distance = 0;
        for (std::size_t n = 1; n < kN; ++n) {
            const float returned = zs[f][n-1] - zs[f][n];
            if (returned > .0001f * body) distance += returned, ++back;
        }
        if (back < 6) continue;
        sum += distance / std::clamp(float(back) / kN, 0.35f, 0.8f), ++count;
    }
    if (!count) return 0;
    // Ambiguous contacts (cloth hems, gliding forms) keep the authored pace.
    const float metres = sum / float(count);
    return metres >= .55f * dur && metres <= 8.f * dur ? metres : 0.f;
}

}  // namespace em::r3d
