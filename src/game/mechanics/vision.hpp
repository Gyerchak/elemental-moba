#pragma once
// [U-75][X-10] Fog of war per team on the 512 × 512 grid. Shared by server (who may see what)
// and client (what to draw dark). Rays from every viewer to the edge of its sight square.
//  - Night: a cell is seen if dist ≤ sight × max(ambient %, light % of that cell) [U-108][U-115][U-117].
//  - Trees, stone walls, steam fog (vision fog Full) and higher ground block the ray (the blocker itself is seen).
//    [U-696] what the heights do is the map's elevation system (core/elevation_rules.hpp; set_elevation): the line above is the
//    default (Elemental).
//  - Brush cells are seen only from inside the same brush [X-31]; units hide only if fully inside [U-140].
#include <cstdint>
#include <span>
#include <vector>

#include "core/elevation_rules.hpp"
#include "core/grid.hpp"
#include "core/light.hpp"

namespace em {

struct Viewer {
    std::int32_t x = 0, y = 0;  // game units
    std::int32_t sight = 0;     // game units, full (day) sight
    // [U-150][X-101] eyes: full sight only inside the field of view around the facing; behind
    // the eyes only a short "body sense" radius. fov_cos = cos(half angle) in Q14; ≤ −16384 = all around.
    std::int32_t fx = 16'384, fy = 0;
    std::int32_t fov_cos = -16'384;
    std::int32_t near = 0;
    bool open = false;  // [sec-vision] [U-688][U-693] sees into every bush and over walls / heights (Far Glimpse, a sweeper)
    bool flying = false;  // [U-696] a flying unit's eyes: Dota-like flying vision; Smite-like eyes higher up (other systems: unused)
};
inline constexpr std::int32_t kEyeFovCos = -4'240;  // [X-101] 210° field of view (half angle 105°)
// [U-578] the field of view of a map's vision shape (0 = eyes, 1 = all around, 2 = a narrow cone, half angle 60°)
[[nodiscard]] constexpr std::int32_t fov_cos_of_shape(int shape) { return shape == 1 ? -16'384 : shape == 2 ? 8'192 : kEyeFovCos; }
inline constexpr std::int32_t kBodySense = 160;     // [X-101] units seen / felt behind you
// [U-152][X-104] Vision starts at the EYES (the head, in front of the body centre), so seeing into a
// bush needs the eyes inside it. Beasts carry their head further forward.
[[nodiscard]] constexpr std::int32_t eye_offset(bool beast, std::int32_t size_pct) { return (beast ? 40 : 20) * size_pct / 100; }

// [U-241] A cloud (steam, smoke, sand, snow): blocks vision for every team like a wall, but you can walk in.
// Puddle [U-292]: water lying on the ground (cooled steam). It is NOT a cloud for the eyes — it never blocks vision.
// IcePatch [U-293]: frozen water on the ground (slippery), also never blocks vision.
// Arrival [U-350]: the light at the far portal while someone channels towards it (never blocks vision).
// Marked [U-603]: only on the wire / the client: a marked ground (World::ground_marks), NetCloud.pad = its SubElement.
// [U-513] Mud: a puddle drying into the ground. [U-741] Embers: a tree catching fire (a look only: it blocks no sight, gives no element)
enum class CloudKind : std::uint8_t { Steam, Smoke, Sand, Snow, Puddle, IcePatch, Arrival, Mud, Marked, Embers };
struct Cloud {
    std::int32_t x = 0, y = 0, radius = 0;  // game units
    std::int64_t until_ms = 0;
    CloudKind kind = CloudKind::Steam;
    std::uint32_t owner = 0;  // who made it (portal arrivals end with the channel)
    bool used = false;        // [U-513] taken as a source: it is gone (a puddle only turns to mud when it dries by itself)
};
// cells covered by any cloud (512 × 512, 1 = blocked)
void cloud_mask(std::span<const Cloud> clouds, std::vector<std::uint8_t>& out);

// [U-592] what a viewer that never moves (a structure) can see past the walls: the cells its rays reach (before a blocker,
// not into a brush it is outside of). Valid while the ground and the clouds around it stay the same; the light is applied
// every time (a cell is seen when it is lit, on any ray). Same result as the rays, a fraction of the work.
struct VisionCache {
    std::uint32_t unit = 0;
    Viewer v{};
    std::uint64_t clouds_sig = 0;
    bool valid = false;
    std::vector<std::uint32_t> cells;
    std::uint64_t built = 0;  // [final-sim] when it was last built (World tick): the longest-stale is built first
};

class VisionMap {
public:
    VisionMap() : vis_(std::size_t(kGridSize) * kGridSize, 0) {}
    // `clouds` (optional): cloud_mask() cells, blocking like walls
    // [U-592] cached: viewers that never move (their caches are filled when not valid)
    // [final-sim] rebuilds: at most this many stale caches are built again (the longest-stale first; −1 = all); the others see with
    // their last cells until their turn. stamp: now (VisionCache built)
    void compute(const Grid& g, std::span<const Viewer> viewers, const LightMap& light, int ambient_pct,
                 const std::vector<std::uint8_t>* clouds = nullptr, std::span<VisionCache* const> cached = {}, int rebuilds = -1,
                 std::uint64_t stamp = 0);
    [[nodiscard]] bool cell(int cx, int cy) const {
        return Grid::in_bounds(cx, cy) && vis_[std::size_t(cy) * kGridSize + std::size_t(cx)] != 0;
    }
    [[nodiscard]] bool at_units(std::int32_t x, std::int32_t y) const {
        return x >= 0 && y >= 0 && cell(x / kCellUnits, y / kCellUnits);
    }
    [[nodiscard]] const std::vector<std::uint8_t>& raw() const { return vis_; }
    void set_elevation(ElevSystem e) { elev_ = e; }  // [U-696] the map's elevation system (before compute)

private:
    // record = nullptr: mark what is seen now; else collect the cells the rays reach (the light is not looked at)
    void cast(const Grid& g, const Viewer& v, const LightMap& light, int ambient_pct, const std::vector<std::uint8_t>* clouds,
              std::vector<std::uint32_t>* record = nullptr);
    // [U-696] the rays of one elevation system (cast picks it: no extra work per cell in the others)
    template <ElevSystem E>
    void cast_as(const Grid& g, const Viewer& v, const LightMap& light, int ambient_pct, const std::vector<std::uint8_t>* clouds,
                 std::vector<std::uint32_t>* record);
    std::vector<std::uint8_t> vis_;
    ElevSystem elev_ = ElevSystem::Elemental;
};

}  // namespace em
