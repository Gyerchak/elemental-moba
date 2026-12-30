// [U-667] See terrain.hpp.
#include "render3d/terrain.hpp"
#include "render3d/cliffs.hpp"

#include <algorithm>
#include <bit>
#include <cmath>

namespace em::r3d {

namespace {

constexpr const char* kLayers[] = {"grass", "dirt", "glacier", "shallow_water", "sand", "structure_stone", "wood", "deep_water", "lava",
                                   "stone_road", "forest_path", "mud", "burned", "bush", "ash", "ice", "swamp_water", "basalt"};
enum Layer : std::uint8_t { Grass, Dirt, GlacierL, Shallow, SandL, StoneL, WoodL, Deep, Lava, Road, Path, MudL, Burned, BushL, Ash, Ice, SwampW, Basalt };
enum Flag : std::uint8_t { FWater = 1, FLava = 2, FShade = 4, FDent = 8, FMurky = 16, FSnow = 32, FOutcrop = 64, FBank = 128 };

// a cell's look: its texture layer and flags (the same order of checks as the classic view's cell colour); [U-667][U-638] in a swamp the
// water is murky (its own texture, barely a glint), on a volcano the rock is cooled black basalt and the dry land ash
void cell_look(Cell c, std::uint8_t place, std::uint8_t* px) {
    std::uint8_t layer = Grass, flags = 0;
    switch (c.surface()) {
        case Surface::Land: layer = Grass; break;
        case Surface::Dryland: layer = place == kPlaceVolcano ? Ash : Dirt; break;
        case Surface::Glacier: case Surface::Platinum: layer = GlacierL; break;
        case Surface::Water: layer = place == kPlaceSwamp ? SwampW : Shallow, flags = place == kPlaceSwamp ? FWater | FMurky : FWater; break;
        case Surface::Sand: layer = SandL; break;
        case Surface::Stone: case Surface::Metal: layer = place == kPlaceVolcano ? Basalt : StoneL; break;
        case Surface::Wood: layer = WoodL; break;
        case Surface::DeepWater: layer = Deep, flags = FWater; break;
        case Surface::Magma: layer = Lava, flags = FLava; break;
        case Surface::StoneRoad: layer = Road; break;
        case Surface::ForestPath: layer = Path; break;
        case Surface::Mud: layer = MudL; break;
        case Surface::Count: break;
    }
    if (c.elevation() > c.effective_elevation()) flags |= FDent;
    if (c.tree() == Tree::Alive) layer = Path, flags |= FShade;  // (the tree itself is a model standing there)
    else if (c.tree() == Tree::Burned) layer = Burned;
    if (c.bush() == Bush::Alive) layer = BushL;
    else if (c.bush() == Bush::Burned) layer = Ash;
    if (c.wall() == Wall::Ice) layer = Ice, flags &= std::uint8_t(~FWater);  // frozen
    else if (c.wall() != Wall::None) layer = StoneL, flags &= std::uint8_t(~(FWater | FLava));
    if (layer == GlacierL || layer == Ice) flags |= FSnow;
    px[0] = layer, px[1] = flags;
}

int chunk_of(int cx, int cy) { return cy * kChunks + cx; }

}  // namespace

std::span<const char* const> ground_layers() { return kLayers; }

std::uint8_t ground_layer(Cell c, std::uint8_t place) {
    std::uint8_t px[4];
    cell_look(c, place, px);
    return px[0];
}

void Terrain::corner_heights(const Grid& g, int x0, int y0, int x1, int y1) {
    for (int j = std::max(0, y0); j <= std::min(kGridSize, y1); ++j)
        for (int i = std::max(0, x0); i <= std::min(kGridSize, x1); ++i) {
            float sum = 0;
            int n = 0;
            for (int dy = -1; dy <= 0; ++dy)
                for (int dx = -1; dx <= 0; ++dx)
                    if (Grid::in_bounds(i + dx, j + dy)) sum += float(g.at(i + dx, j + dy).effective_elevation()), ++n;
            h_[std::size_t(j) * (kGridSize + 1) + std::size_t(i)] = n ? sum / float(n) * kLevelUnits : 0.f;
        }
}

void Terrain::chunk_range(int chunk, float& lo, float& hi) const {
    const int cx = chunk % kChunks, cy = chunk / kChunks;
    lo = 1e9f, hi = -1e9f;
    for (int j = cy * kChunkCells; j <= (cy + 1) * kChunkCells; ++j)
        for (int i = cx * kChunkCells; i <= (cx + 1) * kChunkCells; ++i) lo = std::min(lo, corner(i, j)), hi = std::max(hi, corner(i, j));
}

// [U-776] A 7×7 tent filter estimates how far a cell lies inside its material.
// On the diagonal, the first two samples are 44 and 124, compared with 64 and
// 160 on a straight bank. Interpolating these distances rounds the cell steps.
// The minimum keeps narrow paths, single-cell pools and islands visible.
void Terrain::border_pixels(const Grid& g, int x, int y) {
    auto* out = cell_px_.data() + (std::size_t(y) * kGridSize + std::size_t(x)) * 4;
    const bool wet = (out[1] & FWater) != 0;
    const int h = g.at(x, y).effective_elevation();
    int support = 256, shade = 0;
    bool border = false, rock = false, bank = false;
    for (int j = std::max(y - 3, 0); j <= std::min(y + 3, kGridSize - 1); ++j) {
        const int dy = std::abs(j - y);
        for (int i = std::max(x - 3, 0); i <= std::min(x + 3, kGridSize - 1); ++i) {
            const int dx = std::abs(i - x), d2 = dx * dx + dy * dy;
            const auto* other = cell_px_.data() + (std::size_t(j) * kGridSize + std::size_t(i)) * 4;
            if (wet ? !(other[1] & FWater) : other[0] != out[0]) {
                support -= 2 * (4 - dx) * (4 - dy);
                border |= d2 == 1;
            }
            if (d2 > 10) continue;
            bank |= (other[1] & FWater) != 0;
            const Cell c = g.at(i, j);
            if (c.wall() == Wall::Stone && c.surface() == Surface::Stone && c.elevation() > 0) rock = true;
            if (d2 && (c.tree_stands() || c.wall() != Wall::None || c.effective_elevation() > h))
                shade += (11 - d2) * (d2 < 3 ? 3 : 1);
        }
    }
    // Both the impassable core and its raised, walkable stone apron. A separate
    // flag preserves the pack texture and minimap colour shared with courtyards.
    out[1] &= std::uint8_t(~(FOutcrop | FBank));
    if (bank && !wet) out[1] |= FBank;
    if (rock && out[0] == StoneL && g.at(x, y).elevation() > 0) out[1] |= FOutcrop;
    out[2] = std::uint8_t(std::clamp(support, 42, border ? 88 : 255));
    out[3] = std::uint8_t(std::min(shade, 255));
}

void Terrain::build(const Grid& g) {
    h_.assign(std::size_t(kGridSize + 1) * (kGridSize + 1), 0.f);
    raw_.resize(std::size_t(kGridSize) * kGridSize);
    cell_px_.resize(raw_.size() * 4);
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) {
            const std::size_t i = std::size_t(y) * kGridSize + std::size_t(x);
            raw_[i] = g.at(x, y).raw();
            cell_look(g.at(x, y), place_of(i), &cell_px_[i * 4]);
        }
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) border_pixels(g, x, y);
    corner_heights(g, 0, 0, kGridSize, kGridSize);
    for (int c = 0; c < kChunks * kChunks; ++c) chunk_range(c, lo_[std::size_t(c)], hi_[std::size_t(c)]);
    dirty.fill(true);
    scenery_changed.fill(true);
    cells_dirty.full();
}

bool Terrain::update(const Grid& g) {
    if (raw_.empty()) return build(g), true;
    bool any = false;
    scenery_changed.fill(false);
    // [U-776] Finish writing all layer IDs before filtering. A bit per cell
    // merges overlapping changes without scanning between distant edits.
    static_assert(kGridSize % 64 == 0);
    std::array<std::uint64_t, kGridSize * kGridSize / 64> borders{};
    std::array<bool, kChunks * kChunks> changed{};
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) {
            const std::size_t i = std::size_t(y) * kGridSize + std::size_t(x);
            const Cell now = g.at(x, y), was{raw_[i]};
            if (now == was) continue;
            any = true;
            raw_[i] = now.raw();
            // [U-778] Trees and rocks depend on their neighbours, including
            // those on the other side of a shared corner.
            const int halo = cliff_cell(now) != cliff_cell(was) ? 3 : 1;
            for (int cy = std::max(y - halo, 0) / kChunkCells; cy <= std::min(y + halo, kGridSize - 1) / kChunkCells; ++cy)
                for (int cx = std::max(x - halo, 0) / kChunkCells; cx <= std::min(x + halo, kGridSize - 1) / kChunkCells; ++cx)
                    scenery_changed[std::size_t(chunk_of(cx, cy))] = true;
            auto* px = &cell_px_[i * 4];
            const unsigned old_flags = px[1], old_layer = px[0];
            cell_look(now, place_of(i), px);
            if (old_layer != px[0] || ((old_flags ^ px[1]) & FWater) || now.tree_stands() != was.tree_stands() ||
                now.wall() != was.wall() || now.surface() != was.surface() || now.elevation() != was.elevation() ||
                now.effective_elevation() != was.effective_elevation()) {
                for (int j = std::max(0, y - 3); j <= std::min(kGridSize - 1, y + 3); ++j)
                    for (int k = std::max(0, x - 3); k <= std::min(kGridSize - 1, x + 3); ++k)
                        borders[(j * kGridSize + k) / 64] |= std::uint64_t(1) << (k % 64);
            }
            // [U-778] A change of walkability or vision alone need not touch the renderer.
            if (old_layer != px[0] || (old_flags & ~(FOutcrop | FBank)) != px[1]) cells_dirty.mark(x, y);
            px[1] |= old_flags & (FOutcrop | FBank);
            if (now.effective_elevation() == was.effective_elevation()) continue;
            corner_heights(g, x, y, x + 1, y + 1);
            // The normals reach one corner past the cell, including the shared
            // last row and column of the preceding chunk.
            for (int cy = std::max(0, (y - 2) / kChunkCells); cy <= std::min(kChunks - 1, (y + 2) / kChunkCells); ++cy)
                for (int cx = std::max(0, (x - 2) / kChunkCells); cx <= std::min(kChunks - 1, (x + 2) / kChunkCells); ++cx)
                    changed[std::size_t(chunk_of(cx, cy))] = true;
        }
    for (std::size_t i = 0; i < borders.size(); ++i)
        for (auto bits = borders[i]; bits; bits &= bits - 1) {
            const int cell = int(i * 64) + std::countr_zero(bits);
            const auto* px = &cell_px_[std::size_t(cell) * 4];
            const auto flags = px[1], support = px[2], shade = px[3];
            border_pixels(g, cell % kGridSize, cell / kGridSize);
            if (flags != px[1] || support != px[2] || shade != px[3])
                cells_dirty.mark(cell % kGridSize, cell / kGridSize);
        }
    for (std::size_t i = 0; i < changed.size(); ++i)
        if (changed[i]) {
            dirty[i] = true;
            chunk_range(int(i), lo_[i], hi_[i]);
        }
    return any;
}

void Terrain::set_places(std::vector<std::uint8_t> places) {
    if (places == place_) return;
    place_ = std::move(places);
    raw_.clear();  // (every cell's look again, at the next update)
}

float Terrain::height(float x, float z) const {
    if (h_.empty()) return 0;
    const float fx = std::clamp(x / float(kCellUnits), 0.f, float(kGridSize) - 0.001f), fz = std::clamp(z / float(kCellUnits), 0.f, float(kGridSize) - 0.001f);
    const int i = int(fx), j = int(fz);
    const float u = fx - float(i), v = fz - float(j);
    // The chunk index buffer splits each cell along b-c. Bilinear
    // interpolation would let the opposite corner lift feet off this face.
    const float b = corner(i + 1, j), c = corner(i, j + 1);
    if (u + v <= 1.f) return corner(i, j) * (1.f - u - v) + b * u + c * v;
    return b * (1.f - v) + c * (1.f - u) + corner(i + 1, j + 1) * (u + v - 1.f);
}

void Terrain::chunk_vertices(int chunk, std::vector<TerrainVertex>& out) const {
    const int cx = chunk % kChunks, cy = chunk / kChunks;
    out.resize(kChunkVerts);
    std::size_t k = 0;
    for (int j = cy * kChunkCells; j <= (cy + 1) * kChunkCells; ++j)
        for (int i = cx * kChunkCells; i <= (cx + 1) * kChunkCells; ++i) {
            const float dx = corner(std::min(i + 1, kGridSize), j) - corner(std::max(i - 1, 0), j);
            const float dz = corner(i, std::min(j + 1, kGridSize)) - corner(i, std::max(j - 1, 0));
            const Vec3 n = normalize(Vec3{-dx, 2.f * float(kCellUnits), -dz});
            out[k++] = {{float(i * kCellUnits), corner(i, j), float(j * kCellUnits)},
                        {std::int8_t(n.x * 127), std::int8_t(n.y * 127), std::int8_t(n.z * 127), 0}};
        }
}

Vec3 Terrain::chunk_lo(int chunk) const {
    return {float(chunk % kChunks * kChunkCells * kCellUnits), lo_[std::size_t(chunk)], float(chunk / kChunks * kChunkCells * kCellUnits)};
}
Vec3 Terrain::chunk_hi(int chunk) const {
    return {float((chunk % kChunks + 1) * kChunkCells * kCellUnits), hi_[std::size_t(chunk)], float((chunk / kChunks + 1) * kChunkCells * kCellUnits)};
}

}  // namespace em::r3d
