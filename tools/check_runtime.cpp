// [U-778] Headless cache regressions. Run in a separate process, no player files.
#include "core/items.hpp"
#include "client/fog_filter.hpp"
#include "client/fog_vision.hpp"
#include <random>
#include "game/match/map_file.hpp"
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

void structure_vision() {
    Grid grid;
    LightMap light;
    VisionMap direct;
    FogVision cached;
    std::vector<std::uint8_t> clouds(kGridSize * kGridSize);
    std::vector<Viewer> viewers{{3200, 3200, 1700}, {0, 0, 1700}, {16370, 16370, 1700},
                                {.x = 8000, .y = 8200, .sight = 1200, .fov_cos = kEyeFovCos, .near = kBodySense}};
    for (auto e : {ElevSystem::Elemental, ElevSystem::Dota, ElevSystem::League, ElevSystem::Smite}) {
        direct.set_elevation(e);
        const auto check = [&](int ambient, bool dirty = false) {
            direct.compute(grid, viewers, light, ambient, &clouds);
            require(cached.compute(grid, viewers, light, ambient, clouds, e, dirty) == direct.raw(), "Cached structure sight mismatch");
        };
        check(100);
        check(5);
        light.add({3500, 3200, 500, 100}, grid);
        check(5);
        clouds[100 * kGridSize + 101] = 1;
        check(95);
        clouds[100 * kGridSize + 101] = 0;
        check(100);
        grid.at(102, 100).set_wall(Wall::Stone);
        grid.at(101, 100).set_elevation(2);
        grid.at(99, 99).set_vision_fog(SenseBlock::Brush);
        check(100, true);
        viewers[0].sight = 1300;
        check(89);
        viewers[0].x += 7;
        check(100);
        viewers[0].sight = 1700;
        check(100);
        light.clear();
        grid.at(102, 100) = grid.at(101, 100) = grid.at(99, 99) = Cell{};
        check(100, true);
    }
    viewers.resize(36, Viewer{1000, 1000, 64});
    viewers[1].sight = 2200;
    direct.compute(grid, viewers, light, 65, &clouds);
    require(cached.compute(grid, viewers, light, 65, clouds, ElevSystem::Smite, false) == direct.raw(), "Structure fallback mismatch");
    std::puts("Structure vision matched direct rays across light, terrain, cloud and viewer changes");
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

// [U-718][U-775] Exercise the maker's registry path, not just the file parser.
void map_copies() {
    const std::vector<MapDef> originals(maps().begin(), maps().end());
    const std::vector<std::string> extra{"future.foo a", "balance.A 1,2,3", "future.foo b", "place.decor 0 0 missing",
                                         "place.smite_spot 4 5 1 Missing", "place.prop 0 0 111", "place.teleporter 999 3"};
    std::vector<std::string> blobs;
    for (const auto &map : originals) {
        auto d = doc_of(map);
        if (blobs.empty()) {
            d.extra = {"future.foo replaced"};
            blobs.push_back(doc_to_blob(d)); // The final file with this id must win.
        }
        d.extra = extra;
        blobs.push_back(doc_to_blob(d));
    }
    set_custom_maps(blobs);
    for (const auto &map : originals) {
        const auto &copy = map_at(map_index(map.id));
        require(copy.cells && copy.id == map.id, "Map copy failed to load");
        require(map.decor == copy.decor && map.props == copy.props && map.smite_sites == copy.smite_sites && map.teleporters == copy.teleporters,
                "Map copy changed a placement");
        require(std::ranges::equal(map.smite_spots, copy.smite_spots, [](const auto &a, const auto &b) {
            return a.cell == b.cell && a.monster == b.monster && a.mirrored == b.mirrored;
        }), "Map copy changed a camp or its mirror");
        auto edit = doc_of(copy);
        edit.name = "Edited copy";
        MapDoc saved;
        require(doc_from_blob(doc_to_blob(edit), saved).empty() && saved.name == edit.name && saved.extra == extra, "Map edit lost opaque lines");
    }
    set_custom_maps({});
    std::printf("%zu map copies preserved placements and opaque lines after editing\n", originals.size());
}

// [U-718] A selected default overrides a different lower value. An absent key inherits it.
void mode_overrides() {
    auto d = doc_of(maps().front());
    d.rules = {};
    const auto untouched = doc_to_blob(d);
    for (std::size_t k = 0; k < std::size(kModeKeys); ++k) {
        require(!d.rules.has_number(k), "An untouched map acquired a mode override");
        d.rules.set_number(k, kModeKeys[k].def);
    }
    MapDoc loaded;
    require(doc_from_blob(doc_to_blob(d), loaded).empty(), "Failed to read mode defaults");
    for (std::size_t k = 0; k < std::size(kModeKeys); ++k) {
        require(loaded.rules.has_number(k) && loaded.rules.mode.v[k] == kModeKeys[k].def, "Lost explicit mode default");
        loaded.rules.set_number(k, std::nullopt);
    }
    require(doc_to_blob(loaded) == untouched, "Unsetting map defaults left overrides behind");

    constexpr auto gold = std::size_t(MK::StartGold);
    const auto &info = kModeKeys[gold];
    loaded.rules.set_number(gold, 900);
    set_custom_maps({doc_to_blob(loaded)});
    set_map(map_index(loaded.id));
    MapRuleDoc all, one;
    auto check = [&](int expected) {
        std::vector<MapOverride> overrides;
        auto append = [&](const std::string &id, const MapRuleDoc &level) {
            for (const auto &[key, value] : level.lines())
                if (key == info.key) overrides.push_back({id, key, value});
        };
        append("*", all);
        append(loaded.id, one);
        set_map_overrides(std::move(overrides));
        require(cur_rules().mode[MK::StartGold] == expected, "Wrong mode value after changing version overrides");
    };
    check(900);
    require(all.read_rule(info.key, std::to_string(info.def)), "Failed to read version default");
    check(info.def);
    all.set_number(gold, 700);
    one.set_number(gold, info.def);
    check(info.def);
    one.set_number(gold, std::nullopt);
    check(700);
    all.set_number(gold, std::nullopt);
    check(900);
    set_custom_maps({});
    std::printf("%zu mode defaults and both version override levels passed\n", std::size(kModeKeys));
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
        structure_vision();
        terrain();
        map_copies();
        mode_overrides();
        catalogue();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "Runtime check failed: %s\n", e.what());
        return EXIT_FAILURE;
    }
}
