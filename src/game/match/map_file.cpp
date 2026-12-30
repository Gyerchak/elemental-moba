// [U-518] See map_file.hpp.
#include "game/match/map_file.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>

#include "game/mobs/monsters.hpp"

namespace em {

namespace fs = std::filesystem;

namespace {
std::deque<std::string> g_map_strings;  // MapDef holds string_views
std::vector<std::string> g_blobs;
// [U-718] Match a loaded map to its source, even if a later file replaced the same id.
// Keep the original text in g_blobs only, not a second copy of unknown lines on every server.
std::vector<std::weak_ptr<const std::vector<std::uint32_t>>> g_blob_cells;

std::string_view keep(std::string s) {
    auto it = std::ranges::find(g_map_strings, s);
    if (it == g_map_strings.end()) g_map_strings.push_back(std::move(s)), it = std::prev(g_map_strings.end());
    return *it;
}
void line_pt(std::string& t, const char* key, CellPt p) { t += std::format("{} {} {}\n", key, p.first, p.second); }
bool known_monster(std::string_view name) {
    return std::ranges::any_of(kMonsters, [&](const MonsterDef& m) { return m.name == name; });
}
CellPt clamp_pt(int x, int y) {
    if (x < 0 || y < 0) return kNoCell;
    return {std::min(x, kGridSize - 1), std::min(y, kGridSize - 1)};
}

// [U-718] Unsupported entries stay opaque, including future models and camp ids.
bool read_placement(MapDoc& d, std::string_view key, std::istringstream& in) {
    constexpr std::size_t limit = MapDoc::kPlacementLimit;
    CellPt p;
    if (!(in >> p.first >> p.second) || !Grid::in_bounds(p.first, p.second)) return false;
    int kind;
    std::string name;
    if (key == "place.decor") {
        if (d.decor.size() >= limit || !(in >> name) || name != MapDoc::kTempleModel || !(in >> std::ws).eof()) return false;
        d.decor.emplace_back(p, name);
    } else if (key == "place.smite_spot") {
        if (d.smite_spots.size() >= limit || !(in >> kind) || (kind != 0 && kind != 1) || !std::getline(in >> std::ws, name)) return false;
        const bool camp = std::ranges::any_of(smite::kCamps, [&](const auto& c) { return c.id == name; });
        if (!camp && !std::ranges::any_of(kMonsters, [&](const auto& m) { return m.role != smite::Role::None && m.name == name; })) return false;
        d.smite_spots.push_back({p, name, kind != 0});
    } else if (key == "place.prop") {
        if (d.props.size() >= limit || !(in >> kind) || kind < 0 || kind >= smite::kPropKinds || !(in >> std::ws).eof()) return false;
        d.props.emplace_back(p, std::uint8_t(kind));
    } else if (key == "place.smite_site" || key == "place.teleporter") {
        auto& places = key == "place.smite_site" ? d.smite_sites : d.teleporters;
        if (places.size() >= limit || !(in >> std::ws).eof()) return false;
        places.push_back(p);
    } else return false;
    return true;
}

MapDef def_of(const MapDoc& d) {
    MapDef m;
    m.id = keep(d.id), m.name = keep(d.name), m.desc = keep(d.desc);
    m.team_size = d.team_size;
    m.pack = keep(d.pack.empty() ? "map_" + d.id : d.pack);
    m.base = d.base, m.fountain = d.fountain, m.nexus = d.nexus, m.pole = d.pole, m.portal = d.portal, m.spirit_island = d.spirit_island;
    m.lanes = d.lanes, m.lane_structs = d.lane_structs;
    m.away = d.away;
    m.nexus_turrets = d.nexus_turrets, m.camps = d.camps, m.aggro_camps = d.aggro_camps, m.buff_camps = d.buff_camps, m.dark_spirits = d.dark_spirits;
    for (const auto& [c, name] : d.epics) m.epics.push_back({c, keep(name)});
    for (const MapDoc::Spot& s : d.spots) m.spots.push_back({s.cell, keep(s.monster), s.mirrored});
    for (const auto& [p, model] : d.decor) m.decor.emplace_back(p, keep(model));
    for (const MapDoc::Spot& s : d.smite_spots) m.smite_spots.push_back({s.cell, keep(s.monster), s.mirrored});
    m.props = d.props, m.smite_sites = d.smite_sites, m.teleporters = d.teleporters;
    m.epic_islands = d.epic_islands, m.exact_terrain = d.exact_terrain, m.turn_for_team = d.turn_for_team;
    m.storms = d.storms, m.storm_radius = d.storm_radius, m.storm_every_ms = d.storm_every_ms;  // [U-562]
    m.swamps = d.swamps, m.volcanoes = d.volcanoes;  // [U-638]
    m.secret_shops = d.secret_shops, m.rune_power = d.rune_power, m.rune_bounty = d.rune_bounty, m.rune_wisdom = d.rune_wisdom;  // [U-657]
    m.shrines = d.shrines;  // [fin-sections]
    m.objective_slots = d.objective_slots;  // [U-689] [sec-epic]
    m.dota = d.dota;        // [sec-dota]
    m.minions = d.minions;
    m.rules = d.rules;  // [U-574][U-578]
    m.features = d.features;
    m.ground_picture = d.ground_picture;  // [U-326]
    m.cells = std::make_shared<const std::vector<std::uint32_t>>(d.cells);
    return m;
}
}  // namespace

std::string map_id_of(std::string_view name) {
    std::string id;
    for (char ch : name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) id += char(std::tolower(c));
        else if ((c == ' ' || c == '_' || c == '-') && !id.empty() && id.back() != '_') id += '_';
    }
    while (!id.empty() && id.back() == '_') id.pop_back();
    return id.empty() ? std::string("map") : id.substr(0, 40);
}

bool MapRuleDoc::read_rule(std::string_view key, std::string_view value) {
    if (!set_map_rule(*this, key, value)) return false;
    for (std::size_t k = 0; k < std::size(kModeKeys); ++k)
        if (key == kModeKeys[k].key) {
            explicit_defaults[k] = mode.v[k] == kModeKeys[k].def;
            break;
        }
    return true;
}

std::vector<std::pair<std::string, std::string>> MapRuleDoc::lines() const {
    auto out = map_rule_lines(*this);
    if (explicit_defaults.any())
        for (std::size_t k = 0; k < std::size(kModeKeys); ++k)
            if (explicit_defaults[k] && mode.v[k] == kModeKeys[k].def) out.emplace_back(kModeKeys[k].key, std::to_string(mode.v[k]));
    return out;
}

MapDoc doc_of(const MapDef& m) {
    MapDoc d;
    // [U-775] The runtime map omits unrecognised lines. Reopen its exact document when available.
    if (m.cells)
        for (std::size_t i = 0; i < g_blob_cells.size(); ++i)
            if (g_blob_cells[i].lock() == m.cells && doc_from_blob(g_blobs[i], d).empty()) {
                if (d.pack.empty()) d.pack = m.pack;
                return d;
            }
    d.id = m.id, d.name = m.name, d.desc = m.desc, d.pack = m.pack;
    d.team_size = m.team_size;
    d.base = m.base, d.fountain = m.fountain, d.nexus = m.nexus, d.pole = m.pole, d.portal = m.portal, d.spirit_island = m.spirit_island;
    d.lanes = m.lanes, d.lane_structs = m.lane_structs;
    d.away = m.away;
    d.nexus_turrets = m.nexus_turrets, d.camps = m.camps, d.aggro_camps = m.aggro_camps, d.buff_camps = m.buff_camps, d.dark_spirits = m.dark_spirits;
    for (const EpicSpot& e : m.epics) d.epics.push_back({e.cell, std::string(e.monster)});
    for (const MonsterSpot& s : m.spots) d.spots.push_back({s.cell, std::string(s.monster), s.mirrored});
    for (const auto& [p, model] : m.decor) d.decor.emplace_back(p, model);
    for (const MonsterSpot& s : m.smite_spots) d.smite_spots.push_back({s.cell, std::string(s.monster), s.mirrored});
    d.props = m.props, d.smite_sites = m.smite_sites, d.teleporters = m.teleporters;
    d.epic_islands = m.epic_islands, d.exact_terrain = m.exact_terrain, d.turn_for_team = m.turn_for_team;
    d.storms = m.storms, d.storm_radius = m.storm_radius, d.storm_every_ms = m.storm_every_ms;  // [U-562]
    d.swamps = m.swamps, d.volcanoes = m.volcanoes;  // [U-638]
    d.secret_shops = m.secret_shops, d.rune_power = m.rune_power, d.rune_bounty = m.rune_bounty, d.rune_wisdom = m.rune_wisdom;  // [U-657]
    d.shrines = m.shrines;  // [fin-sections]
    d.objective_slots = m.objective_slots;  // [U-689] [sec-epic]
    d.dota = m.dota;        // [sec-dota]
    d.minions = m.minions;
    d.rules = MapRuleDoc{m.rules};  // [U-574][U-578]
    d.features = m.features;
    d.ground_picture = m.ground_picture;  // [U-326]
    const Grid g = map_grid(m);
    d.cells.resize(std::size_t(kGridSize) * kGridSize);
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) d.cells[std::size_t(y) * kGridSize + std::size_t(x)] = g.at(x, y).raw();
    return d;
}

std::string doc_to_blob(const MapDoc& d) {
    std::string t = "EMAP1\n";
    auto clean = [](std::string s) {
        std::ranges::replace(s, '\n', ' ');
        return s;
    };
    t += std::format("id {}\nname {}\ndesc {}\npack {}\nteam_size {}\n", d.id, clean(d.name), clean(d.desc), clean(d.pack), d.team_size);
    line_pt(t, "base", d.base), line_pt(t, "fountain", d.fountain), line_pt(t, "nexus", d.nexus);
    line_pt(t, "pole", d.pole), line_pt(t, "portal", d.portal), line_pt(t, "spirit_island", d.spirit_island);
    for (std::size_t i = 0; i < d.lanes.size(); ++i) {
        t += "lane";
        for (const CellPt& p : d.lanes[i]) t += std::format(" {} {}", p.first, p.second);
        t += '\n';
        const LaneStructs s = i < d.lane_structs.size() ? d.lane_structs[i] : LaneStructs{kNoCell, kNoCell, kNoCell, kNoCell};
        t += std::format("structs {} {} {} {} {} {} {} {}\n", s.t1.first, s.t1.second, s.t2.first, s.t2.second, s.t3.first, s.t3.second, s.inhib.first, s.inhib.second);
    }
    for (const CellPt& p : d.nexus_turrets) line_pt(t, "nexus_turret", p);
    if (d.away.nexus != kNoCell) line_pt(t, "away_nexus", d.away.nexus);
    for (CellPt p : d.away.nexus_turrets) line_pt(t, "away_nexus_turret", p);
    for (const LaneStructs& s : d.away.lane_structs)
        t += std::format("away_structs {} {} {} {} {} {} {} {}\n", s.t1.first, s.t1.second, s.t2.first, s.t2.second,
                         s.t3.first, s.t3.second, s.inhib.first, s.inhib.second);
    for (const CellPt& p : d.camps) line_pt(t, "camp", p);
    for (const CellPt& p : d.aggro_camps) line_pt(t, "aggro_camp", p);
    for (const CellPt& p : d.buff_camps) line_pt(t, "buff_camp", p);
    for (const CellPt& p : d.dark_spirits) line_pt(t, "dark_spirit", p);
    for (const CellPt& p : d.storms) line_pt(t, "storm", p);  // [U-562]
    if (!d.storms.empty()) t += std::format("storm_radius {}\nstorm_every_ms {}\n", d.storm_radius, d.storm_every_ms);
    for (const CellPt& p : d.swamps) line_pt(t, "swamp", p);  // [U-638]
    for (const CellPt& p : d.volcanoes) line_pt(t, "volcano", p);
    for (const CellPt& p : d.secret_shops) line_pt(t, "secret_shop", p);  // [U-657]
    for (const CellPt& p : d.shrines) line_pt(t, "shrine", p);  // [fin-sections]
    for (int i = 0; i < int(std::size(kDotaSpotKeys)); ++i)  // [sec-dota]
        for (const CellPt& p : dota_spot_list(d.dota, i)) line_pt(t, kDotaSpotKeys[i], p);
    for (const CellPt& p : d.rune_power) line_pt(t, "rune_power", p);
    for (const CellPt& p : d.rune_bounty) line_pt(t, "rune_bounty", p);
    for (const CellPt& p : d.rune_wisdom) line_pt(t, "rune_wisdom", p);
    for (const auto& [c, n] : d.epics) t += std::format("epic {} {} {}\n", c.first, c.second, n);
    for (const ObjSlotAt& o : d.objective_slots) t += std::format("objective {} {} {}\n", kObjSlotIds[std::size_t(o.slot)], o.cell.first, o.cell.second);  // [U-689] [sec-epic]
    for (const MapDoc::Spot& s : d.spots) t += std::format("spot {} {} {} {}\n", s.cell.first, s.cell.second, s.mirrored ? 1 : 0, s.monster);
    for (const auto& [p, model] : d.decor) t += std::format("place.decor {} {} {}\n", p.first, p.second, clean(model));
    for (const auto& s : d.smite_spots) t += std::format("place.smite_spot {} {} {} {}\n", s.cell.first, s.cell.second, int(s.mirrored), clean(s.monster));
    for (const auto& [p, kind] : d.props) t += std::format("place.prop {} {} {}\n", p.first, p.second, kind);
    for (const auto& p : d.smite_sites) line_pt(t, "place.smite_site", p);
    for (const auto& p : d.teleporters) line_pt(t, "place.teleporter", p);
    t += std::format("epic_islands {}\nexact_terrain {}\nturn_for_team {}\n", d.epic_islands ? 1 : 0, d.exact_terrain ? 1 : 0, d.turn_for_team ? 1 : 0);
    for (const auto& [k, v] : d.rules.lines()) t += std::format("{} {}\n", k, v);  // [U-574][U-578]
    t += std::format("melee {}\nranged {}\nsiege_every {}\nfirst_ms {}\nperiod_ms {}\nfeatures {}\n", d.minions.melee, d.minions.ranged, d.minions.siege_every, d.minions.first_ms,
                     d.minions.period_ms, d.features);
    if (d.ground_picture > 0) t += std::format("ground_picture {}\n", d.ground_picture);  // [U-326]
    for (const std::string& e : d.extra) t += e + '\n';  // [U-718]
    // the cells: pairs of (how many, value), little endian
    std::string bin;
    auto put32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) bin += char((v >> (8 * i)) & 255); };
    for (std::size_t i = 0; i < d.cells.size();) {
        std::size_t j = i;
        while (j < d.cells.size() && d.cells[j] == d.cells[i]) ++j;
        put32(std::uint32_t(j - i)), put32(d.cells[i]);
        i = j;
    }
    t += std::format("cells {}\n", bin.size());
    return t + bin;
}

std::string doc_from_blob(std::string_view blob, MapDoc& out) {
    if (!blob.starts_with("EMAP1\n")) return "not a map file";
    if (blob.size() > 16'000'000) return "the map file is too big";
    MapDoc d;
    d.lanes.clear();
    std::size_t at = 6;
    bool got_cells = false;
    while (at < blob.size() && !got_cells) {
        const std::size_t end = blob.find('\n', at);
        if (end == std::string_view::npos) return "the file ends too early";
        const std::string line(blob.substr(at, end - at));
        at = end + 1;
        const std::size_t sp = line.find(' ');
        const std::string key = line.substr(0, sp), rest = sp == std::string::npos ? "" : line.substr(sp + 1);
        std::istringstream in(rest);
        const bool numeric = !rest.empty() && (std::isdigit(static_cast<unsigned char>(rest[0])) || rest[0] == '-');
        auto pt = [&](CellPt& p) {
            int x = -1, y = -1;
            in >> x >> y;
            p = clamp_pt(x, y);
        };
        auto pts = [&](std::vector<CellPt>& v) {
            CellPt p;
            pt(p);
            if (p != kNoCell && v.size() < 128) v.push_back(p);
        };
        if (key == "id") d.id = map_id_of(rest);
        else if (key == "name") d.name = rest.substr(0, 40);
        else if (key == "desc") d.desc = rest.substr(0, 300);
        else if (key == "pack") d.pack = rest.substr(0, 60);
        else if (key == "team_size") { in >> d.team_size; d.team_size = std::clamp(d.team_size, 1, 10); }
        else if (key == "base") pt(d.base);
        else if (key == "fountain" && numeric) pt(d.fountain);  // [U-718] (not numbers: the game key of that name, a setup part)
        else if (key == "nexus" && numeric) pt(d.nexus);
        else if (key == "pole") pt(d.pole);
        else if (key == "portal") pt(d.portal);
        else if (key == "spirit_island") pt(d.spirit_island);
        else if (key == "lane") {
            std::vector<CellPt> l;
            int x = 0, y = 0;
            while (in >> x >> y && l.size() < 64) l.push_back(clamp_pt(x, y));
            std::erase(l, kNoCell);
            if (d.lanes.size() < 8) d.lanes.push_back(std::move(l));
        } else if (key == "structs") {
            LaneStructs s{};
            pt(s.t1), pt(s.t2), pt(s.t3), pt(s.inhib);
            if (d.lane_structs.size() < 8) d.lane_structs.push_back(s);
        }
        else if (key == "nexus_turret") pts(d.nexus_turrets);
        else if (key == "away_nexus" || key == "away_nexus_turret" || key == "away_structs") {
            // Legacy points are clamped. An invalid override must never silently
            // move an objective onto a border or trigger a mirror fallback.
            auto coordinate = [&](int& v) {
                if (!(in >> v)) return false;
                return in.eof() || std::isspace(in.peek());
            };
            auto point = [&](CellPt& p, bool optional = false) {
                return coordinate(p.first) && coordinate(p.second) &&
                       (Grid::in_bounds(p.first, p.second) || (optional && p == kNoCell));
            };
            if (key == "away_structs") {
                LaneStructs s{};
                if (d.away.lane_structs.size() >= 8 || !point(s.t1) || !point(s.t2) || !point(s.t3, true) || !point(s.inhib))
                    return "invalid away_structs row";
                d.away.lane_structs.push_back(s);
            } else if (key == "away_nexus") {
                if (d.away.nexus != kNoCell || !point(d.away.nexus)) return "invalid or repeated away_nexus";
            } else {
                CellPt p;
                if (d.away.nexus_turrets.size() >= 128 || !point(p)) return "invalid away_nexus_turret";
                d.away.nexus_turrets.push_back(p);
            }
            if (!(in >> std::ws).eof()) return "unexpected data after " + key;
        }
        else if (key == "camp") pts(d.camps);
        else if (key == "aggro_camp") pts(d.aggro_camps);
        else if (key == "buff_camp") pts(d.buff_camps);
        else if (key == "dark_spirit") pts(d.dark_spirits);
        else if (key == "storm") pts(d.storms);  // [U-562]
        else if (key == "secret_shop") pts(d.secret_shops);  // [U-657]
        else if (key == "shrine") pts(d.shrines);  // [fin-sections]
        else if (const auto dk = std::ranges::find(kDotaSpotKeys, key); dk != std::end(kDotaSpotKeys)) pts(dota_spot_list(d.dota, int(dk - std::begin(kDotaSpotKeys))));  // [sec-dota]
        else if (key == "rune_power") pts(d.rune_power);
        else if (key == "rune_bounty") pts(d.rune_bounty);
        else if (key == "rune_wisdom") pts(d.rune_wisdom);
        else if (key == "storm_radius") { in >> d.storm_radius; d.storm_radius = std::clamp(d.storm_radius, 2, 120); }
        else if (key == "storm_every_ms") { in >> d.storm_every_ms; d.storm_every_ms = std::clamp(d.storm_every_ms, 1'000, 600'000); }
        else if (key == "swamp") { if (d.swamps.size() < std::size_t(kMaxPlaces)) pts(d.swamps); }  // [U-638]
        else if (key == "volcano") { if (d.volcanoes.size() < std::size_t(kMaxPlaces)) pts(d.volcanoes); }
        else if (key == "objective") {  // [U-689] [sec-epic] objective <slot> <x> <y> (a slot again: it moves)
            std::string id;
            in >> id;
            CellPt p;
            pt(p);
            for (std::size_t k = 0; k < std::size(kObjSlotIds); ++k)
                if (id == kObjSlotIds[k] && p != kNoCell) {
                    std::erase_if(d.objective_slots, [&](const ObjSlotAt& o) { return o.slot == ObjSlot(k); });
                    d.objective_slots.push_back({ObjSlot(k), p});
                }
        }
        else if (key == "epic") {
            CellPt p;
            pt(p);
            std::string n;
            std::getline(in >> std::ws, n);
            if (p != kNoCell && known_monster(n) && d.epics.size() < 32) d.epics.push_back({p, n});
        } else if (key == "spot") {
            CellPt p;
            pt(p);
            int mir = 1;
            in >> mir;
            std::string n;
            std::getline(in >> std::ws, n);
            if (p != kNoCell && known_monster(n) && d.spots.size() < 256) d.spots.push_back({p, n, mir != 0});
        }
        else if (key.starts_with("place.")) {
            if (!read_placement(d, key, in)) d.extra.push_back(line);
        }
        else if (key.starts_with("balance.")) d.extra.push_back(line);  // only presets use these rows
        else if (key == "epic_islands") d.epic_islands = rest == "1";
        else if (key == "exact_terrain") d.exact_terrain = rest == "1";
        else if (key == "turn_for_team") d.turn_for_team = rest == "1";
        else if (key == "melee") { in >> d.minions.melee; d.minions.melee = std::clamp(d.minions.melee, 0, 12); }
        else if (key == "ranged") { in >> d.minions.ranged; d.minions.ranged = std::clamp(d.minions.ranged, 0, 12); }
        else if (key == "siege_every") { in >> d.minions.siege_every; d.minions.siege_every = std::clamp(d.minions.siege_every, 0, 20); }
        else if (key == "first_ms") { in >> d.minions.first_ms; d.minions.first_ms = std::clamp<std::int64_t>(d.minions.first_ms, 1'000, 900'000); }
        else if (key == "period_ms") { in >> d.minions.period_ms; d.minions.period_ms = std::clamp<std::int64_t>(d.minions.period_ms, 5'000, 300'000); }
        else if (key == "ground_picture") { in >> d.ground_picture; d.ground_picture = std::clamp(d.ground_picture, 0, 100); }  // [U-326]
        else if (key == "features") { int f = 0; in >> f; d.features = std::uint16_t(f); }
        else if (d.rules.read_rule(key, rest)) {}  // [U-574][U-578] the map's rules ([U-638] any of them: the list missed skills_hit_structures)
        else if (key == "cells") {
            std::size_t n = 0;
            in >> n;
            if (n > blob.size() - at || n % 8) return "the cells of the map are damaged";
            const std::size_t want = std::size_t(kGridSize) * kGridSize;
            d.cells.reserve(want);
            const auto* p = reinterpret_cast<const unsigned char*>(blob.data() + at);
            auto get32 = [&](std::size_t o) { return std::uint32_t(p[o]) | std::uint32_t(p[o + 1]) << 8 | std::uint32_t(p[o + 2]) << 16 | std::uint32_t(p[o + 3]) << 24; };
            for (std::size_t o = 0; o < n; o += 8) {
                const std::uint32_t run = get32(o), raw = get32(o + 4);
                if (run > want - d.cells.size()) return "the cells of the map are damaged";
                d.cells.insert(d.cells.end(), run, raw);
            }
            if (d.cells.size() != want) return "the cells of the map are damaged";
            got_cells = true;
        } else if (!line.empty()) {
            d.extra.push_back(line);  // [U-718]
        }
    }
    if (!got_cells) return "the map has no cells";
    if (d.lanes.empty()) return "a map needs at least one lane";
    for (const auto& l : d.lanes)
        if (l.size() < 2) return "every lane needs at least two points";
    d.lane_structs.resize(d.lanes.size(), LaneStructs{kNoCell, kNoCell, kNoCell, kNoCell});
    const auto bare = [](const LaneStructs& s) { return s.t1 == kNoCell && s.t2 == kNoCell && s.t3 == kNoCell && s.inhib == kNoCell; };
    if (std::ranges::all_of(d.lane_structs, bare)) d.lane_structs.clear();  // [U-718] no structures on any lane (the Arena-like maps)
    else
        for (const LaneStructs& s : d.lane_structs)
            if (s.t1 == kNoCell || s.t2 == kNoCell || s.inhib == kNoCell) return "every lane needs two turrets and an inhibitor (or none of the lanes has any)";
    if (!d.away.lane_structs.empty() && d.away.lane_structs.size() != d.lane_structs.size())
        return "away_structs needs one row per lane with home structures";
    if (d.base == kNoCell || d.fountain == kNoCell || d.nexus == kNoCell) return "a map needs a base, a fountain and a nexus";
    out = std::move(d);
    return {};
}

void set_custom_maps(const std::vector<std::string>& blobs) {
    reset_maps();
    g_blobs.clear();
    g_blob_cells.clear();
    for (const std::string& b : blobs) {
        MapDoc d;
        if (!doc_from_blob(b, d).empty()) continue;
        auto m = def_of(d);
        const std::weak_ptr cells = m.cells;
        if (add_map(std::move(m))) {
            g_blobs.push_back(b);
            g_blob_cells.push_back(cells);
        }
    }
}

void load_custom_maps() {
    std::vector<std::pair<std::string, std::string>> files;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("custom_maps", ec)) {
        if (e.path().extension() != ".emap") continue;
        std::ifstream in(e.path(), std::ios::binary);
        files.push_back({e.path().filename().string(), std::string((std::istreambuf_iterator<char>(in)), {})});
    }
    std::ranges::sort(files);
    std::vector<std::string> blobs;
    for (auto& [f, b] : files) blobs.push_back(std::move(b));
    set_custom_maps(blobs);
}

const std::vector<std::string>& custom_map_blobs() { return g_blobs; }

bool is_builtin_map_id(std::string_view id) { return id == "elemental_world" || id == "foggy_swamp"; }

}  // namespace em
