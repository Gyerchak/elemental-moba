#pragma once
// [U-667] A model as read from its .glb file (CPU side): one vertex list for all its parts, parts grouped by texture, the skeleton
// and the named animations. The asset rules (docs/RENDER3D.md "Assets"): Y up, metres, the origin at the middle of the base, the
// front looking along +Z; one base-colour texture (atlas); vertex attributes _TEAM (0 … 1: takes the team colour) and _GLOW (0 … 1:
// shines by itself) are optional.
#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "render3d/math3d.hpp"
#include "render3d/rig_fit.hpp"

namespace em::r3d {

// one vertex as the GPU reads it (44 bytes, the same for still and skinned models)
struct Vertex {
    float pos[3];
    std::int8_t nrm[4];       // normal, snorm (w unused)
    float uv[2];
    std::uint8_t col[4];      // vertex colour × the material's base colour (sRGB)
    std::uint8_t extra[4];    // x = team mask, y = glow, z = local occlusion, w = wind weight
    std::uint16_t joints[4];  // The GPU receives full 16-bit indices.
    std::uint8_t weights[4];  // skinned: weights (sum 255)
};
static_assert(sizeof(Vertex) == 44);

// a run of indices drawn with one texture
struct Part {
    std::uint32_t first = 0, count = 0;
    int texture = -1;         // index in ModelData::images (-1 = white)
    bool double_sided = false;
    float alpha_cut = 0;      // > 0: pixels with less alpha are cut away (leaves, hair cards)
};

struct Joint {
    std::string name;
    int parent = -1;          // always before this joint in the list
    Vec3 t;                   // rest pose (local)
    Quat r;
    Vec3 s{1, 1, 1};
    Mat4 inverse_bind;
};

// one animated value of one joint: keys at `times` (seconds) with values (3 floats, or 4 for a rotation)
struct Channel {
    int joint = 0;
    enum class Path : std::uint8_t { T, R, S } path = Path::R;
    bool step = false;        // false = linear (cubic spline keys are read as linear through their values)
    std::vector<float> times, values;
};

struct Clip {
    std::string name;
    float duration = 0;       // seconds
    std::vector<Channel> channels;
    Vec3 preview_lo{}, preview_hi{};  // optional bounds for a looping lobby take only
    int prop_joint = -1;          // optional detached projectile, hidden until it returns to the hand
    float hide_at = 0, return_at = 0;
    float windup_from = 0, windup_to = 0;  // Section before the authored release.
    float travel_m = -1;     // metres covered by the complete clip, 0 for hovering, negative to measure
};

struct ModelData {
    std::string name;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Part> parts;
    std::vector<std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>> images;  // RGBA32
    int form_image = -1;          // optional alternate atlas for the same rig and UVs
    std::vector<Joint> joints;     // empty = a still model
    Mat4 skeleton_root;            // what stands above the first joints in the file (the armature object)
    std::vector<Clip> clips;
    Vec3 lo, hi;                   // the rest pose's box (metres)
    RigFit rig_fit;                // optional champion visual calibration
    float floor_offset = 0;        // rig origin correction, metres along the up axis
    float channel_blend = .15f;    // only the channel entry-to-loop handoff
    std::uint8_t keep_motion = 0;  // bit 1..4 keeps locomotion on an instantaneous self buff
    bool stance_clips = false;     // locomotion or strikes keyed to the last completed basic skill
    [[nodiscard]] bool skinned() const { return !joints.empty(); }
    [[nodiscard]] int clip(std::string_view name) const {
        for (std::size_t i = 0; i < clips.size(); ++i)
            if (clips[i].name == name) return int(i);
        return -1;
    }
};

// The maker and the live renderer must agree which meshes can change at the same animation time.
[[nodiscard]] bool matching_lod(const ModelData& detailed, const ModelData& reduced);

// reads a binary glTF (.glb); nullptr + `err` when it cannot. Only what the game's models use: triangles, base colour (+ texture,
// PNG inside the file), one skin, translation / rotation / scale animations (linear / step).
// [U-772] refine: round curved edges of near skinned meshes. Set asset.extras.surfaceDetail = false
// in the GLB to leave that model's geometry and lighting masks exactly as authored at every quality.
[[nodiscard]] std::unique_ptr<ModelData> load_glb(const std::string& path, std::string* err = nullptr, bool refine = true);

}  // namespace em::r3d
