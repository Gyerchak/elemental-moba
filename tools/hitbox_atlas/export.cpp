// [U-774] Export the roster and its rank-one collision geometry, without starting a match.
#include "core/wall_rules.hpp"
#include "game/champions/champ_names.hpp"
#include "game/champions/custom.hpp"
#include "game/champions/talents.hpp"
#include "game/fx_script.hpp"
#include "game/loadout/aspects.hpp"
#include "game/packs.hpp"
#include "game/skills/summoners.hpp"

#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <nlohmann/json.hpp>
#include <set>

using namespace em;
using Json = nlohmann::json;

namespace {
using K = SkillKind;
constexpr std::string_view keys = "pqwertyfg";

Json circles(const Shape &shape) {
    Json result = Json::array();
    for (int i = 0; i < shape.n; ++i) {
        const auto [x, y, r] = shape.c[i];
        result.push_back({x, y, r});
    }
    return result;
}

// One fixed fluid sample. Copies use the directions and offsets of World::finish_cast.
Json sample(FxScript s, int copies) {
    Json out;
    Json blobs = Json::array(), polygon = Json::array();
    const auto main = script_poly(s);
    for (int i = 0; i < main.n; ++i) polygon.push_back({main.x[i], main.y[i]});
    if (main.n)
        out["poly"] = polygon;
    else
        blobs = circles(script_shape(s, 0));
    if (s.inner > 0) out["hole"] = {s.x, s.y, s.inner};
    if (s.sweet_pct > 0) {
        auto zone = sweet_zone_for(s.kind, s.geo, s.zone);
        out["sweet"] = {champ_names::kZones[int(zone)], sweet_size_for(zone, s.sweet_size), s.sweet_pct, s.sweet_from};
        if (zone != SweetZone::Tip) out["gold"] = circles(script_sweet(s, 0));
    }
    for (int i = 1; i <= copies; ++i) {
        FxScript c = s;
        if (s.kind == FxKind::Burst) {
            Dir dir = kDirs[(i * 64 / copies + 8) & 63];
            c.x += dir.x * s.radius / kOne;
            c.y += dir.y * s.radius / kOne;
        } else {
            c.dir = kDirs[((i + 1) / 2 * (i % 2 ? 2 : -2) + 64) & 63];
            c.x = c.dir.x * s.x / kOne;
            c.y = c.dir.y * s.x / kOne;
        }
        out["copies"].push_back({c.x, c.y, circles(script_shape(c, 0))});
    }
    out["discs"] = blobs;
    return out;
}

Json wall(const SkillDef &d) {
    const bool metal = wall_kind_of(d.sub) == Wall::Metal;
    int thick = (d.wall_thick ? std::clamp<int>(d.wall_thick, 1, 3) : metal || d.control == 2 ? 1 : 2) * kWallThickStep;
    int length = d.wall_segs ? d.wall_segs * kWallSegLen : metal ? kWallSegLen : d.width;
    Json path = Json::array();
    if (d.geo == Geo::Custom && d.npoly >= 4) {
        int rad = std::max(60, d.radius > 0 ? d.radius : d.width / 2);
        for (int k = 0; k + 1 < d.npoly; k += 2) path.push_back({d.poly[k] * rad / 100, d.poly[k + 1] * rad / 100});
    } else if (d.radius > 0) {
        return {{"ring", d.radius}, {"thick", thick}};
    } else {
        path = {{0, -length / 2}, {0, length / 2}};
    }
    return {{"path", path}, {"thick", thick}};
}

// Shapes with no effect in the simulation have their own rules (target selection, ally radii, terrain).
Json footprint(const SkillDef &d, int index, int phase) {
    std::int64_t range = d.range, width = d.width, radius = d.radius;
    K kind = d.kind;
    FxScript s;
    s.geo = d.geo;
    s.flow = flow_of(d.sub);
    s.inner = d.inner;
    s.poly = d.poly.data();
    s.npoly = d.npoly;
    s.zone = d.sweet_zone;
    s.sweet_size = d.sweet_size;
    s.sweet_pct = d.sweet_pct;
    s.sweet_from = d.sweet_from;
    if (auto *st = cast_stage_of(d, index)) {
        stage_sized(d, *st, range, width, radius);
        kind = st->kind;
        if (st->geo != Geo::Auto) s.geo = st->geo;
        if (st->inner >= 0) s.inner = st->inner;
        if (st->sweet_zone != SweetZone::Auto) s.zone = st->sweet_zone;
        if (st->sweet_size > 0) s.sweet_size = st->sweet_size;
        if (st->sweet_pct >= 0) s.sweet_pct = st->sweet_pct;
    }
    if (kind == K::MoveWater) radius = std::max<std::int64_t>(48, radius);
    auto cs = cast_shape(kind, range, width, radius);
    s.kind = cs.kind;
    s.radius = cs.radius;
    s.width = s.geo == Geo::Auto ? cs.width : int(width);
    s.length = s.geo == Geo::Auto ? cs.length : int(range);
    auto sum = Summoner(d.summoner);
    Json row = {{"kind", champ_names::kKinds[int(kind)]},
                {"geo", champ_names::kGeos[int(s.geo)]},
                {"range", range},
                {"width", width},
                {"radius", radius}};
    auto target = [&](std::string_view type) {
        row["type"] = type;
        return row;
    };
    auto area = [&](std::string_view type, int r) {
        row["discs"] = {{0, 0, r}};
        row["radius"] = r;
        return target(type);
    };
    if (sum == Summoner::Heal) return target("select");
    if (sum == Summoner::Clairvoyance || sum == Summoner::Clarity) return area("utility", int(radius));
    if (d.targeted && sum != Summoner::None) return target("target");
    if (sum == Summoner::IceSeeker && index) return target("dashTo");
    if (d.pop_recast && index) return target("trigger");
    if (d.puppet && index) return target("puppet");
    if (d.barrier) {
        s.kind = FxKind::Barrier;
        s.width = std::max(100, int(width));
        s.radius = s.geo == Geo::Rect ? std::max(20, int(radius)) : 20;
        row.update(sample(s, 0));
        return target("barrier");
    }
    if (d.portal) {
        int r = std::max(60, d.radius);
        row["radius"] = r;
        row["discs"] = {{0, 0, r}, {range, 0, r}};
        return target("portal");
    }
    if (kind == K::Flight) {
        if (d.passengers) return area("boarding", d.passenger_range ? d.passenger_range : kPassengerReach);
        if (d.trail_ms) {
            s.kind = FxKind::Field;
            s.radius = std::max(24, int(radius ? radius : width / 2));
            row.update(sample(s, 0));
            return target("trail");
        }
        row["radius"] = 0;
        row["range"] = d.reach_height > 0 ? range : 0;
        return target("self");
    }
    if (kind == K::Transform && radius && d.cc != StatusKind::Count) return area("entry", int(radius));
    if (kind == K::Haste && radius && !range && !d.summon) return area("utility", int(radius));
    if (d.summon_ai == 3 && d.summon) {
        s.kind = FxKind::Burst;
        s.geo = Geo::Rect;
        s.radius = s.x = (d.summon_reach ? d.summon_reach : 600) / 2;
        s.width = std::max(60, int(width));
        row["length"] = 2 * s.radius;
        row["width"] = s.width;
        row.update(sample(s, 0));
        return target("slam");
    }
    switch (kind) {
    case K::Wall:
        row.update(wall(d));
        return target("wall");
    case K::Passive:
        if (d.aura > 0) return area("aura", d.aura);
        if (d.guard_pct > 0) return area("guard", d.guard_range ? d.guard_range : 600);
        if (radius) return area("aura", int(radius));
        if (d.drop_ms) return area("drop", d.drop_radius);
        if (d.proc_heal_ally || d.proc_shield_ally) {
            row["range"] = d.proc == 8 ? (range ? range : 600) : 700;
            return target("select");
        }
        return target("passive");
    case K::Shield:
        if (d.ally && radius) return area("allies", int(radius));
        return target(d.ally ? "select" : "self");
    case K::Bloodbend:
        return target("target");
    case K::Blink:
        if (d.team_radius) return area("team", d.team_radius);
        return target("move");
    case K::IcePath:
        return area("utility", int(radius));
    case K::StonePush:
        return target("rock");
    case K::Bolt:
    case K::Dash:
    case K::Wave:
    case K::Tornado:
    case K::Lantern:
    case K::Boulder:
    case K::Burst:
    case K::Heal:
    case K::MoveWater:
    case K::Pillar:
    case K::Field:
    case K::Cone:
        break;
    default:
        if (d.summon) return target("summon");
        if (sum == Summoner::Teleport || range) return target("target");
        return target("self");
    }
    bool flying =
        kind == K::Bolt || kind == K::Dash || kind == K::Wave || kind == K::Tornado || kind == K::Lantern || (kind == K::Boulder && index);
    int copies = 0;
    for (const auto &c : d.conds)
        if (CondDo(c.then) == CondDo::Copies && CondIf(c.what) == CondIf::Level && c.value <= 1 && !c.negate) copies += c.amount;
    if (kind != K::Bolt && kind != K::Wave && kind != K::Burst) copies = 0;
    if (flying || (kind == K::Burst && (copies || d.bounce))) s.x = int(range);
    if (d.nkeys) s = posed(s, hit_pose(d, phase * 10));
    row.update(sample(s, std::clamp(copies, 0, 8)));
    row["centre"] = {s.x, s.y};
    if (kind == K::Burst && d.bounce) {
        int step = std::max(160, int(range));
        for (int i = 0; i < d.bounce; ++i) {
            step = std::max(40, step / 2);
            s.x += step;
            row["rebounds"].push_back(circles(script_shape(s, 0)));
        }
    }
    if (kind == K::Boulder && !index) return target("lift");
    if (kind == K::Heal) return target("allies");
    return target(flying ? "flight" : from_caster(s.kind, s.geo) ? "forward" : "area");
}

Json skill(const SkillDef &d, std::string_view slot) {
    Json entry = {{"slot", slot}, {"name", d.name}, {"desc", d.desc}, {"sub", champ_names::kSubs[int(d.sub)]}};
    static const auto defaults = [] {
        std::map<std::string, std::string> values;
        for (auto &[k, v] : skill_fields(SkillDef{})) values[k] = v;
        return values;
    }();
    for (const auto &[key, val] : skill_fields(d)) {
        auto it = defaults.find(key);
        if (it == defaults.end() || it->second != val) entry["fields"][key] = val;
    }
    std::set<int> phases{0};
    for (int i = 0; i < d.nkeys; ++i) phases.insert(d.keys[i].at);
    for (int i = 0; i < std::max(1, d.casts); ++i) {
        for (int phase : phases) {
            Json row = footprint(d, i, phase);
            if (d.casts > 1) row["cast"] = i + 1;
            if (d.nkeys) row["phase"] = phase;
            entry["stages"].push_back(row);
            auto add = [&](std::string_view key, int r, bool field = false) {
                Json extra = {{"type", key}, {"kind", row["kind"]}, {"geo", "Auto"}, {"range", 0}, {"radius", r}, {"extra", key}};
                if (field) {
                    FxScript s;
                    s.kind = FxKind::Field;
                    s.radius = r;
                    s.flow = flow_of(d.sub);
                    extra.update(sample(s, 0));
                } else
                    extra["discs"] = {{0, 0, r}};
                if (row.contains("cast")) extra["cast"] = row["cast"];
                entry["stages"].push_back(extra);
            };
            if (d.charge_up_ms && d.charge_range_pct != 100) {
                SkillDef charged = d;
                charged.range = int(std::int64_t(d.range) * d.charge_range_pct / 100);
                auto full = footprint(charged, i, phase);
                full["extra"] = "max";
                if (d.casts > 1) full["cast"] = i + 1;
                entry["stages"].push_back(full);
            }
            if (d.split && row["kind"] == "Bolt" && row["type"] == "flight") {
                int reach = d.split_range > 0 ? d.split_range : std::max(200, d.range);
                int deg = d.split_deg > 0 ? d.split_deg : 90;
                Json split = {{"type", "split"}, {"kind", "Bolt"}, {"geo", "Auto"}, {"range", reach}, {"width", d.width}, {"extra", "split"}};
                for (int sign : {-1, 1}) {
                    FxScript s;
                    s.kind = FxKind::Bolt;
                    s.radius = cast_shape(K::Bolt, reach, d.width, 0).radius;
                    s.flow = flow_of(d.sub);
                    s.dir = turned({}, sign * deg);
                    s.x = reach * s.dir.x / kOne;
                    s.y = reach * s.dir.y / kOne;
                    split["copies"].push_back({s.x, s.y, circles(script_shape(s, 0))});
                }
                split["discs"] = Json::array();
                if (d.casts > 1) split["cast"] = i + 1;
                entry["stages"].push_back(split);
            }
            if (d.tether_ms && d.tether_radius) add("tether", d.tether_radius);
            if (d.drop_ms && d.kind != K::Passive) add("drop", d.drop_radius);
            if (d.passengers && d.kind != K::Flight) add("boarding", d.passenger_range ? d.passenger_range : kPassengerReach);
            if (d.trail_ms && d.kind != K::Flight && d.kind != K::Field) add("trail", std::max(24, d.radius ? d.radius : d.width / 2), true);
        }
    }
    return entry;
}

Json attack(const ChampionDef &c, int mode) {
    const auto &a = mode == 0 ? c.autos : c.auto_modes[mode - 1];
    const auto &shapes = champ_names::kShapes;
    int reach = std::max(0, c.attack_range + a.range_add) * (100 + a.range_pct) / 100;
    Json row = {{"range", reach}, {"kind", c.range == Range::Melee ? "Melee" : "Ranged"}, {"geo", shapes[int(a.shape)]}, {"type", "target"}};
    if (a.shape == AutoShape::Splash) {
        row["type"] = "area";
        row["radius"] = a.splash_radius;
        row["discs"] = {{0, 0, a.splash_radius}};
    } else if (a.shape == AutoShape::Line) {
        row["type"] = "behind";
        row["length"] = a.line_length;
        row["width"] = a.line_width;
        row["discs"] = circles(fluid_line(0, 0, {}, a.line_length, a.line_width, Flow::Plain, 0, 0));
    } else if (a.shape == AutoShape::Chain) {
        row["type"] = "chain";
        row["jumps"] = a.chain_count;
        row["jump"] = a.chain_range;
    }
    if (c.p.proc_ready_range) row["ready"] = c.p.proc_ready_range;
    return {{"slot", std::format("aa{}", mode + 1)}, {"name", shapes[int(a.shape)]}, {"sub", champ_names::kSubs[int(c.sub)]}, {"stages", {row}}};
}

Json champion(int idx) {
    const auto &c = champions()[idx];
    Json out = {{"name", c.name},
                {"element", element_name(c.element)},
                {"role", champ_names::kRoles[int(c.role)]},
                {"avatar", c.avatar},
                {"defaultQ", default_q(idx)}};
    for (int mode = 0; mode < c.modes; ++mode) out["skills"].push_back(attack(c, mode));
    for (auto [slot, d] : champion_skill_slots(c)) {
        if (d->kind == K::None) continue;
        Json entry = skill(*d, slot);
        if (slot.starts_with("combo")) {
            for (const auto &[key, val] : champion_fields(c))
                if (key == slot + ".meet") entry["meet"] = val;
            for (auto k : c.combos[std::stoi(slot.substr(5)) - 1].keys)
                if (k) entry["combo"].push_back(keys.substr(k, 1));
        }
        if (d->part_key) entry["parent"] = keys.substr(d->part_key - 1, 1);
        out["skills"].push_back(entry);
    }
    // Apply each option independently, keeping even non-geometric changes in the detail view.
    auto variant = [&](int slot, int mask, std::string id, std::string_view name, std::string_view change) {
        if (slot < 0) return;
        std::string err;
        std::span<const std::string_view> extra;
        if (!mask) extra = {&change, 1};
        auto d = aspect_applied(c, slot, mask, &err, nullptr, extra);
        if (!err.empty()) throw std::runtime_error(err);
        Json entry = skill(d, keys.substr(slot, 1));
        entry["option"] = {id, name, change};
        out["skills"].push_back(entry);
    };
    for (int i = 0; i < kAspectOptions; ++i) {
        const auto &a = c.aspects[i];
        variant(aspect_slot(a), 1 << i, std::format("A{}", i + 1), a.name, a.change);
    }
    for (int i = 0; i < 2 * kTalentTiers; ++i) {
        const auto &t = talent_tree(idx)[i / 2][i % 2];
        variant(talent_slot(t), 0, std::format("T{}{}", i / 2 + 1, i % 2 ? 'R' : 'L'), t.name, t.change);
    }
    return out;
}
} // namespace

int main(int argc, char **argv) try {
    int refused = 0;
    const int count = join_pack_champions(pack_folders(), &refused);
    if (refused || count == 0) throw std::runtime_error("Check pack roster");
    for (int i = 1; i < argc; ++i) {
        std::ifstream in(argv[i]);
        if (!in) throw std::runtime_error(argv[i]);
        ChampionDef def;
        std::string err = parse_champion_text({std::istreambuf_iterator<char>(in), {}}, def);
        if (!err.empty() || register_champion(def, &err) < 0) throw std::runtime_error(err);
    }
    Json root;
    for (int i = 0; i < int(champions().size()); ++i) {
        Json row = champion(i);
        row["local"] = i >= count;
        root["roster"].push_back(row);
    }
    for (int q = 0; q <= 1; ++q) {
        auto choices = q ? q_options() : specials();
        for (int i = 0; i < int(choices.size()); ++i) {
            const auto &d = choices[i];
            bool summ = !q && is_summoner_special(i);
            Json entry = skill(d, std::format("{}{:02}", q ? "Q" : summ ? "S" : "F", i));
            entry["owners"] = Json::array();
            for (int j = 0; j < int(champions().size()); ++j) {
                const auto &c = champions()[j];
                if (q ? q_allowed(j, i) : summ || special_allowed(i, c) || (d.kind == K::MagicStance && c.element == Element::None))
                    entry["owners"].push_back(c.name);
                else if (q && std::ranges::find(c.q_pool, d.name) != c.q_pool.end())
                    entry["blocked"].push_back(c.name);
            }
            root["shared"].push_back(entry);
        }
    }
    std::map<std::string, Json> awaken;
    for (const auto &c : champions()) {
        if (c.element != Element::None) continue;
        std::set<Element> elements;
        for (int i = 0; i < 4; ++i) elements.insert(awaken_element_for(c, i));
        for (auto e : elements) {
            for (int i = 1; i <= 4; ++i) {
                if (auto *d = awakened_skill(c, e, i)) {
                    auto slot = std::format("{} {}", element_name(e), " QWER"[i]);
                    auto &entry = awaken[slot + std::string(d->name)];
                    if (entry.is_null()) entry = skill(*d, slot);
                    entry["owners"].push_back(c.name);
                }
            }
        }
    }
    for (auto &[id, entry] : awaken) root["shared"].push_back(entry);
    std::cout << root.dump() << '\n';
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
