#pragma once
// Optional motion library beside a .glb. Read its index once and decode only
// the clips selected in the lobby or bound by the pack's locomotion settings.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <sstream>
#include <vector>

#include "render3d/anim.hpp"
#include "render3d/sample_order.hpp"
#include "render3d/motion_slots.hpp"

namespace em {

class MotionLibrary {
public:
    bool load_take(const r3d::ModelData& model, std::string_view name, r3d::Clip& out) {
        names(model);
        const auto it = std::ranges::find(entries_, name, &Entry::name);
        if (it == entries_.end()) return false;
        std::ifstream file(sidecar(), std::ios::binary);
        return file.seekg(it->offset) && decode(file, *it, model, out);
    }

    const std::vector<std::string>& names(const r3d::ModelData& model) {
        if (path_ == model.name) return names_;
        path_ = model.name;
        names_.clear();
        selected_.clear();
        preview_.clips.clear();
        for (const auto& clip : model.clips) names_.push_back(clip.name);
        entries_.clear();
        if (!model.skinned() || std::endian::native != std::endian::little) return names_;
        std::ifstream file(sidecar(), std::ios::binary);
        if (!file) return names_;
        if (!read_index(file, model)) {
            entries_.clear();
            SDL_Log("Lobby: invalid motion library for %s", path_.c_str());
        }
        for (const auto& e : entries_) names_.push_back(e.name);
        return names_;
    }

    bool evaluate(const r3d::ModelData& model, std::string_view name, double elapsed, std::span<r3d::JointRows> rows) {
        r3d::AnimState state;
        state.clip = model.clip(name);
        if (state.clip >= 0) {
            r3d::evaluate(model, state, elapsed, rows);
            return true;
        }
        names(model);
        if (selected_ != name) {
            selected_ = name;
            preview_.clips.clear();
            r3d::Clip clip;
            if (!load_take(model, name, clip)) {
                SDL_Log("Lobby: invalid take %s in %s", selected_.c_str(), path_.c_str());
                return false;
            }
            preview_.joints = model.joints;
            preview_.skeleton_root = model.skeleton_root;
            preview_.clips.push_back(std::move(clip));
        }
        if (preview_.clips.empty()) return false;
        state.clip = 0;
        r3d::evaluate(preview_, state, elapsed, rows);
        return true;
    }

private:
    struct Entry {
        std::string name;
        std::uint32_t offset{}, size{};
        float local_delta = 0.f, root_delta = 0.f;
    };
    std::string path_, selected_;
    std::vector<std::string> names_;
    std::vector<Entry> entries_;
    r3d::ModelData preview_;

    std::filesystem::path sidecar() const { return std::filesystem::path(path_).replace_extension(".takes"); }

    template<class T>
    static bool read(std::ifstream& f, T& value) {
        return bool(f.read(reinterpret_cast<char*>(&value), sizeof(value)));
    }
    static bool string(std::ifstream& f, std::string& value) {
        std::uint8_t size{};
        if (!read(f, size) || !size) return false;
        value.resize(size);
        return bool(f.read(value.data(), size));
    }
    bool read_index(std::ifstream& f, const r3d::ModelData& model) {
        char magic[8];
        std::uint16_t joints{}, count{};
        if (!read(f, magic) || std::string_view(magic, 8) != "EMTAKES1" ||
            !read(f, joints) || joints != model.joints.size() || !read(f, count) || count > 2048) return false;
        for (const auto& joint : model.joints) {
            std::string bone;
            if (!string(f, bone) || bone != joint.name) return false;
        }
        entries_.resize(count);
        for (auto& e : entries_)
            if (!string(f, e.name) || !read(f, e.offset) || !read(f, e.size) || e.size > 16u * 1024 * 1024) return false;
        // Per-take guard for imported, exaggerated limb translations.
        // Each override affects only the named take, either its roots or its children.
        auto file = sidecar();
        std::ifstream limits(file.replace_extension(".gait.txt"));
        std::string line;
        for (int i = 0; i < 16 && std::getline(limits, line); ++i) {
            if (line.size() > 320 || !(line.starts_with("local_delta ") || line.starts_with("root_delta "))) continue;
            std::istringstream row(line);
            std::string key, source;
            float ratio = 0;
            if (!(row >> key >> ratio) || !std::isfinite(ratio) || ratio <= 0.f || ratio > 2.f) continue;
            std::getline(row >> std::ws, source);
            if (source.ends_with('\r')) source.pop_back();
            for (auto& take : entries_) if (take.name == source) {
                if (key == "root_delta") take.root_delta = ratio;
                else take.local_delta = ratio;
            }
        }
        std::streamoff end = f.tellg();
        for (const auto& e : entries_) {
            if (e.offset != end) return false;
            end += e.size;
        }
        return f.seekg(0, std::ios::end) && f.tellg() == end;
    }
    static bool decode(std::ifstream& f, const Entry& entry, const r3d::ModelData& model, r3d::Clip& clip) {
        std::uint16_t clocks{}, tracks{};
        clip.name = entry.name;
        if (!read(f, clip.duration) || !(clip.duration >= 0 && clip.duration <= 600) ||
            !read(f, clocks) || !clocks || clocks > 2048 || !read(f, tracks) || !tracks || tracks > 2048) return false;
        // Bound both the input and the expanded copies of shared key times.
        std::size_t left = entry.size;
        auto floats = [&](std::vector<float>& values, std::size_t n) {
            if (n * sizeof(float) > left) return false;
            left -= n * sizeof(float);
            values.resize(n);
            return f.read(reinterpret_cast<char*>(values.data()), std::streamsize(n * sizeof(float))) &&
                   std::ranges::all_of(values, [](float x) { return std::isfinite(x) && std::abs(x) <= 1e6f; });
        };
        std::vector<std::vector<float>> times(clocks);
        for (auto& t : times) {
            std::uint16_t keys{};
            if (!read(f, keys) || !keys || !floats(t, keys) || t.front() < 0 || t.back() > clip.duration ||
                !std::ranges::is_sorted(t)) return false;
        }
        // The source player parks props off stage. Use the same height-relative limits as
        // the in-game conversion to keep these offsets and long dashes inside the preview.
        const float metre = r3d::length(r3d::transform_dir(model.skeleton_root, {0, 1, 0}));
        const float height = (model.hi.y - model.lo.y) / std::max(metre, 1e-6f);
        if (!std::isfinite(height) || height <= 0) return false;
        clip.channels.resize(tracks);
        for (auto& c : clip.channels) {
            std::uint16_t joint{}, clock{};
            std::uint8_t path{}, step{};
            if (!read(f, joint) || joint >= model.joints.size() || !read(f, clock) || clock >= clocks ||
                !read(f, path) || path > 2 || !read(f, step) || step > 1) return false;
            c.joint = joint;
            c.path = r3d::Channel::Path(path);
            c.step = step != 0;
            if (!floats(c.values, times[clock].size() * (path == 1 ? 4u : 3u))) return false;
            const auto& bind = model.joints[joint];
            for (std::size_t k = 0; k < c.values.size(); k += path == 1 ? 4u : 3u) {
                float* v = c.values.data() + k;
                if (c.path == r3d::Channel::Path::T) {
                    const auto delta = r3d::Vec3{v[0], v[1], v[2]} - bind.t;
                    const float distance = r3d::length(delta);
                    const float limit = r3d::take_translation_limit(bind.parent < 0, height, r3d::length(bind.t),
                                                                     entry.local_delta, entry.root_delta);
                    if (distance > limit) {
                        const auto t = distance > height * 6 ? bind.t : bind.t + delta * (limit / distance);
                        v[0] = t.x, v[1] = t.y, v[2] = t.z;
                    }
                } else if (c.path == r3d::Channel::Path::S) {
                    const auto bound = [](float x, float rest) {
                        const float limit = 1.7f * std::abs(rest);
                        return std::clamp(x, -limit, limit);
                    };
                    v[0] = bound(v[0], bind.s.x), v[1] = bound(v[1], bind.s.y), v[2] = bound(v[2], bind.s.z);
                } else {
                    const float norm2 = v[0]*v[0] + v[1]*v[1] + v[2]*v[2] + v[3]*v[3];
                    if (std::abs(norm2 - 1.f) > .001f) return false;
                }
            }
            c.times = times[clock];
            if (!r3d::order_samples(c, path == 1 ? 4u : 3u)) return false;
        }
        return f.tellg() == std::streamoff(entry.offset) + entry.size;
    }
};

}  // namespace em
