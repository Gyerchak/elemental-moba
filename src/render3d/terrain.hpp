#pragma once
// [U-667] The ground as a real mesh from the map's grid (512 × 512 cells): every cell corner has a height (the mean elevation of the
// cells around it × kLevelUnits), so hills slope and two levels make a cliff. Cut into 16 × 16 chunks of 32 × 32 cells (each one
// culled alone, and only a changed chunk is rebuilt: a skill raising the ground). The look per cell (surface → texture layer, water,
// lava, under trees, dents) goes to the GPU as a 512 × 512 picture the terrain shader reads.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/grid.hpp"
#include "render3d/math3d.hpp"
#include "render3d/grid_upload.hpp"

namespace em::r3d {

inline constexpr int kChunkCells = 32;
inline constexpr int kChunks = kGridSize / kChunkCells;  // per side
inline constexpr int kChunkVerts = (kChunkCells + 1) * (kChunkCells + 1);
inline constexpr float kLevelUnits = 24;                 // one elevation level, in units (0.62 m)
inline constexpr std::uint8_t kPlaceSwamp = 1, kPlaceVolcano = 2;  // [U-667][U-638] what Terrain::set_places marks a cell as

struct TerrainVertex {
    float pos[3];
    std::int8_t nrm[4];
};

// the ground textures' layers, in order (resourcepacks/<pack>/textures/<name>.png)
[[nodiscard]] std::span<const char* const> ground_layers();
// [U-669] the layer a cell's ground is drawn with (place: kPlaceSwamp / kPlaceVolcano / 0; the minimap takes its colour)
[[nodiscard]] std::uint8_t ground_layer(Cell c, std::uint8_t place);

class Terrain {
public:
    // [U-778] A loading worker gets the map's static place mask, never
    // mutable renderer buffers or the previous match's cell data.
    [[nodiscard]] Terrain for_new_grid() const {
        Terrain next;
        next.place_ = place_;
        return next;
    }
    void build(const Grid& g);           // everything new
    bool update(const Grid& g);          // only what changed; true = something did
    // [U-667][U-638] the map's places per cell (kGridSize², 0 / kPlaceSwamp / kPlaceVolcano; empty = none): their own ground looks
    void set_places(std::vector<std::uint8_t> places);
    [[nodiscard]] float height(float x, float z) const;  // the ground's height (units) at a place (units)
    void chunk_vertices(int chunk, std::vector<TerrainVertex>& out) const;
    [[nodiscard]] Vec3 chunk_lo(int chunk) const;
    [[nodiscard]] Vec3 chunk_hi(int chunk) const;
    [[nodiscard]] const std::vector<std::uint8_t>& cell_pixels() const { return cell_px_; }  // RGBA per cell
    std::array<bool, kChunks * kChunks> dirty{};  // chunks to upload again
    std::array<bool, kChunks * kChunks> scenery_changed{};  // [U-778] affected by the latest grid update
    GridUpload cells_dirty;  // [U-778] pending bands of the cell texture

private:
    [[nodiscard]] float corner(int i, int j) const { return h_[std::size_t(j) * (kGridSize + 1) + std::size_t(i)]; }
    void border_pixels(const Grid& g, int x, int y);
    void corner_heights(const Grid& g, int x0, int y0, int x1, int y1);
    void chunk_range(int chunk, float& lo, float& hi) const;
    std::vector<float> h_;                // (kGridSize + 1)² corner heights
    std::vector<std::uint32_t> raw_;      // the cells as built (to find changes)
    std::vector<std::uint8_t> place_;     // [U-667] the map's places per cell (empty: none)
    [[nodiscard]] std::uint8_t place_of(std::size_t i) const { return i < place_.size() ? place_[i] : 0; }
    std::vector<std::uint8_t> cell_px_;
    std::array<float, kChunks * kChunks> lo_{}, hi_{};
};

}  // namespace em::r3d
