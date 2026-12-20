// [U-778] Headless cache regressions. Run in a separate process, no player files.
#include "core/items.hpp"
#include "client/fog_filter.hpp"
#include <random>
#include "game/match/maps.hpp"
#include "game/versions.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace em;

void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

void fog() {
    constexpr std::size_t n = kGridSize * kGridSize;
    std::vector<std::uint8_t> mask(n);
    std::vector<std::uint32_t> colour(n), actual(n), expected(n);
    std::mt19937 rng(778);
    for (const int pct : {0, 1, 7, 45, 99, 100}) {
        for (std::size_t i = 0; i < n; ++i) {
            mask[i] = rng() % 100 < unsigned(pct);
            colour[i] = rng();
            expected[i] = mask[i] ? colour[i] : 0xa5160a08u;
        }
        paint_fog(actual, mask, 0xa5160a08u, [&](int x, int y) { return colour[y * kGridSize + x]; });
        require(actual == expected, "Fog colour mismatch");
        const auto input = expected;
        for (int y = 1; y < kGridSize - 1; ++y)
            for (int x = 1; x < kGridSize - 1; ++x) {
                unsigned sum = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        sum += input[(y + dy) * kGridSize + x + dx] >> 24;
                auto &px = expected[y * kGridSize + x];
                px = (px & 0xffffffu) | ((sum / 9) << 24);
            }
        smooth_fog_alpha(actual);
        require(actual == expected, "Fog blur or edge mismatch");
    }
    std::puts("Six visibility densities, with and without smoothing, matched pixel for pixel");
}

void terrain() {
    int checked = 0;
    auto test = [&](const MapDef &map) {
        const auto start = std::chrono::steady_clock::now();
        Grid writable = map_grid(map);
        const auto middle = std::chrono::steady_clock::now();
        const Grid expected = writable;
        for (int y = 0; y < kGridSize; ++y)
            for (int x = 0; x < kGridSize; ++x)
                writable.at(x, y) = Cell(expected.at(x, y).raw() ^ 1u);
        const auto copy = std::chrono::steady_clock::now();
        const Grid fresh = map_grid(map);
        const auto end = std::chrono::steady_clock::now();
        for (int y = 0; y < kGridSize; ++y)
            for (int x = 0; x < kGridSize; ++x) {
                require(fresh.at(x, y) == expected.at(x, y), "Terrain writes leaked into another instance");
                if (map.id == "elemental_world" || map.id == "foggy_swamp")
                    require(fresh.at(x, y) == fresh.at(kGridSize - x - 1, kGridSize - y - 1), "Broken point symmetry");
            }
        const auto ms = [](auto d) { return std::chrono::duration<double, std::milli>(d).count(); };
        std::printf("%-26s first %8.3f ms   reload %8.3f ms\n", std::string(map.id).c_str(), ms(middle - start), ms(end - copy));
        ++checked;
    };
    for (const auto &map : maps())
        test(map);
    test(map_at(kTutorialMap));
    MapDef custom;
    custom.id = maps()[0].id;
    for (const std::uint32_t value : {0x13u, 0x21u}) {
        custom.cells = std::make_shared<const std::vector<std::uint32_t>>(kGridSize * kGridSize, value);
        require(map_grid(custom).at(42, 91).raw() == value, "A custom replacement returned old cells");
    }
    std::printf("%d maps and two file-backed replacements passed\n", checked);
}

// The old linear scan is a simple independent reference for the fast name lookup.
int first_index(std::string_view name) {
    for (std::size_t i = 0; i < kItems.size(); ++i)
        if (kItems[i].name == name)
            return int(i);
    return -1;
}

void catalogue() {
    require(kItems.size() > 1, "No item catalogue");
    const auto test_all = [] {
        for (const auto &d : kItems) {
            require(item_index(d.name) == first_index(d.name), "Different item order");
            std::int32_t cost = 0;
            for (const auto part : d.from)
                if (const auto i = part.empty() ? -1 : first_index(part); i >= 0)
                    cost += kItems[std::size_t(i)].cost;
            require(cost == parts_cost(d), "Ingredient total changed");
        }
    };
    test_all();
    const std::string first(kItems[0].name), second(kItems[1].name), renamed = "Benchmark Draft 778";
    require(item_index(renamed) < 0, "Fixture name already taken");
    require(apply_item_line(first, "name", renamed).empty(), "Unable to rename test item");
    require(item_index(renamed) == 0 && item_index(first) == first_index(first), "In-place rename left stale names");
    require(apply_item_line(renamed, "name", second).empty(), "Unable to duplicate a name");
    require(item_index(second) == 0, "First duplicate must win");
    restore_items();
    require(item_index(first) == 0 && item_index(renamed) < 0, "Restore left a stale reference");
    test_all();
    std::printf("%zu items, recipes, renaming, duplicate precedence and restore passed\n", kItems.size());
}
} // namespace

int main() {
    try {
        fog();
        terrain();
        catalogue();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Runtime check failed: %s\n", e.what());
        return EXIT_FAILURE;
    }
}
