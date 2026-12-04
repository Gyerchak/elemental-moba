// [U-689] [sec-epic] The League-like objectives on the screen: their icons (minimap, Tab) and the Tab screen's objective bar —
// each team's Drake Slayer stacks (the kinds taken), the soul (or how far to it), the Great Gloom's / the Elder's buff time,
// grubs, Heralds, petals, the Spoils (objective bounties) under each objective, and every objective's timer with the next drake's
// kind. What it shows comes from the snapshot (NetCamp, NetObjectives: server_match.cpp).
#include <algorithm>
#include <format>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "game/match/maps.hpp"
#include "game/mobs/objectives.hpp"

namespace em {

using namespace gfx;

namespace {
struct ObjLook { const char* id; char letter; Rgba col; };
// (the icon files: icons/objectives/<id>.png, rendered from the models by tools/art/epic_models.py)
constexpr ObjLook kObjLooks[] = {
    {"ember_drake", 'E', {255, 110, 40, 255}},   {"tide_drake", 'T', {60, 150, 255, 255}},   {"stone_drake", 'S', {165, 130, 90, 255}},
    {"gale_drake", 'G', {190, 235, 255, 255}},   {"storm_drake", 'S', {130, 140, 255, 255}}, {"mire_drake", 'M', {100, 200, 90, 255}},
    {"elder_sun_dragon", 'E', {255, 230, 150, 255}}, {"sun_dragons", 'D', {255, 160, 60, 255}}, {"great_gloom", 'G', {170, 90, 230, 255}},
    {"gloom_grub", 'g', {170, 110, 230, 255}},   {"spirit_herald", 'H', {110, 225, 205, 255}}, {"hungering_spirit", 'A', {210, 50, 70, 255}},
    {"ravaging_spirit", 'A', {240, 70, 40, 255}}, {"thorned_spirit", 'A', {120, 200, 90, 255}}, {"river_crab", 'c', {100, 200, 220, 255}},
    {"web_mother", 'W', {150, 150, 150, 255}},
};
const ObjLook& look_of(std::string_view id) {
    for (const ObjLook& l : kObjLooks)
        if (id == l.id) return l;
    static constexpr ObjLook none{"", '?', {200, 200, 200, 255}};
    return none;
}
std::string mmss(int s) { return std::format("{}:{:02}", s / 60, s % 60); }
}  // namespace

void GameView::draw_obj_icon(std::string_view id, float x, float y, float size, bool dim) {
    const std::string sid(id);
    if (SDL_Texture* t = res_.texture("icons/objectives/" + sid + ".png")) {
        SDL_SetTextureColorMod(t, dim ? 120 : 255, dim ? 120 : 255, dim ? 120 : 255);
        const SDL_FRect d{x, y, size, size};
        SDL_RenderTexture(r_, t, nullptr, &d);
        SDL_SetTextureColorMod(t, 255, 255, 255);
        return;
    }
    const ObjLook& l = look_of(id.starts_with("soul_") ? id.substr(5) : id);  // (a soul: its drake's look in a ring)
    const Rgba c = dim ? mixc(l.col, {40, 40, 40, 255}, 55) : l.col;
    fill_circle(r_, x + size / 2, y + size / 2, size / 2, {0, 0, 0, 200}, 16);
    fill_circle(r_, x + size / 2, y + size / 2, size / 2 - 1.5f, c, 16);
    if (id.starts_with("soul_")) circle(r_, x + size / 2, y + size / 2, size / 2 + 1, {255, 240, 190, 255}, 18);
    const std::string s(1, l.letter);
    const float sc = size >= 18 ? 1.f : 0.75f;
    text(r_, x + size / 2 - text_w(s, sc) / 2, y + size / 2 - 4 * sc, s, {0, 0, 0, 255}, sc);
}

int GameView::draw_objective_bar(NetClient& net, const Ui& ui, float x, float y, float w) {
    const Snapshot& cur = net.cur;
    const net::NetObjectives& o = cur.objectives;
    int tip = -1;  // [U-749] the drake kind under the mouse
    const auto drake_at = [&](int kind, float ix, float iy, float s) { if (kind >= 0 && kind < 6 && hover(ui, ix, iy, s, s)) tip = kind; };
    fill_rect(r_, x, y, w, 154, {0, 0, 0, 225});
    rect(r_, x, y, w, 154, {120, 100, 60, 255});
    // ---- every objective: its icon, up / its timer / when it leaves; the Spoils of each team under it
    float ix = x + 10;
    text(r_, ix, y + 6, tr("Objectives"), {255, 220, 150});
    ix += text_w(tr("Objectives")) + 12;
    std::vector<std::uint8_t> shown;
    for (const auto& c : cur.camps) {
        if (!(c.flags & net::kCampObjective) || ix > x + w - 60) continue;
        if (c.epic == 2 + int(ObjKind::Grubs) || c.epic == 2 + int(ObjKind::Scuttler)) {  // (one icon for the group)
            if (std::ranges::find(shown, c.epic) != shown.end()) continue;
            shown.push_back(c.epic);
        }
        const std::string id = Resources::slug(net::kMobNames[std::min<int>(c.name_id, int(std::size(net::kMobNames)) - 1)]);
        draw_obj_icon(id, ix, y + 4, 22, c.respawn_s > 0);
        if (c.epic == 2 + int(ObjKind::Drake)) drake_at(c.form < 6 ? c.form : o.next_drake, ix, y + 4, 22);
        const std::string t = c.respawn_s == 0 ? ((c.flags & net::kCampLeaves) ? std::format("{} {}", tr("up"), mmss(c.extra_s)) : tr("up")) : mmss(c.respawn_s);
        text(r_, ix + 26, y + 6, t, c.respawn_s == 0 ? Rgba{140, 255, 140} : Rgba{255, 210, 80}, 0.9f);
        for (int team = 0; team < 2; ++team)  // [Bounty] the Spoils gold under the icon (the team's colour)
            if (c.flags & (team == 0 ? net::kCampBountyFire : net::kCampBountyEarth)) {
                const int k = c.epic - 2;
                const int slot = k == int(ObjKind::Drake) ? 0 : k == int(ObjKind::Elder) ? 1 : k == int(ObjKind::Baron) ? 2 : k == int(ObjKind::Herald) ? 3 : 4;
                text(r_, ix + 26, y + 16 + 8 * team, std::format("+{} g", o.bounty_gold[team][slot]), team_colour(team), 0.75f);
            }
        ix += 30 + std::max(text_w(t, 0.9f), 34.f) + 10;
    }
    // the next drake (its kind) and the rift
    float ry = y + 34;
    std::string line;
    if (o.next_drake < 6 && o.pool != 2) line = trf("Next drake: {}", tr(kDrakeMonsters[o.next_drake]));
    else if (o.next_drake == 255 && o.soul_team != 255) line = tr("Next: the Elder Sun Dragon");
    if (o.rift < 6) line += (line.empty() ? "" : "    ") + trf("Elemental Convergence: {}", tr(kDrakeElements[o.rift]));
    if (o.baron_form) {
        static constexpr const char* kForm[] = {"", "Hunting", "Territorial", "All-Seeing"};
        line += (line.empty() ? "" : "    ") + trf("Great Gloom: {} form", tr(kForm[std::min<int>(o.baron_form, 3)]));
    }
    if (o.next_drake < 6 && o.pool != 2) draw_obj_icon(kObjLooks[o.next_drake].id, x + 10, ry - 2, 16), drake_at(o.next_drake, x + 10, ry - 2, 16);
    text(r_, x + 32, ry, fit_text(line, w - 44), {230, 230, 230}, 0.9f);
    ry += 22;
    // ---- each team: drakes taken (icons), the soul, the buffs
    for (int team = 0; team < 2; ++team, ry += 48) {
        const Rgba tc = team_colour(team);
        fill_rect(r_, x + 4, ry - 3, w - 8, 44, mixc(tc, {0, 0, 0, 255}, 82));
        text(r_, x + 10, ry, tr(team == 0 ? "Fire Nation" : "Earth Nation"), tc);
        float dx = x + 120;
        if (o.slayer == 0) {
            for (int k = 0; k < 6; ++k)
                for (int n = 0; n < o.drakes[team][k] && dx < x + 330; ++n, dx += 22) draw_obj_icon(kObjLooks[k].id, dx, ry - 2, 20), drake_at(k, dx, ry - 2, 20);
            const int need = std::max<int>(0, o.soul_at - o.drake_total[team]);
            for (int n = 0; n < need && o.soul_team == 255 && o.soul_at > 0; ++n, dx += 22) circle(r_, dx + 10, ry + 8, 9, {120, 120, 120, 200}, 14);
        } else if (o.slayer == 1) {  // [L2] the five stacks
            for (int n = 0; n < std::min<int>(5, o.drake_total[team]); ++n, dx += 22) draw_obj_icon("sun_dragons", dx, ry - 2, 20);
        } else if (o.drake_total[team]) {
            draw_obj_icon("sun_dragons", dx, ry - 2, 20), text(r_, dx + 24, ry + 2, std::format("× {}", o.drake_total[team]), {255, 255, 255}), dx += 60;
        }
        if (o.soul_team == team && o.soul < 6) {
            draw_obj_icon(std::string("soul_") + kObjLooks[o.soul].id, dx + 6, ry - 3, 22);
            drake_at(o.soul, dx + 6, ry - 3, 22);
            text(r_, dx + 32, ry + 2, tr(std::format("Soul of the {}", kDrakeElements[o.soul])), {255, 230, 170}, 0.9f);
        } else if (o.slayer == 0 && o.soul_at > 0 && o.soul_team == 255) {
            text(r_, dx + 6, ry + 2, trf("soul {} / {}", o.drake_total[team], o.soul_at), {200, 200, 200}, 0.9f);
        }
        // second line: the buffs and what was taken
        std::string b;
        if (o.baron_left_s[team]) b += trf("Hand of the Great Gloom {}", mmss(o.baron_left_s[team])) + "   ";
        if (o.elder_left_s[team]) b += trf("Dragonfire Aspect {}", mmss(o.elder_left_s[team])) + "   ";
        if (o.aspect_left_s[team]) b += trf("Aspect of the Dragon {}", mmss(o.aspect_left_s[team])) + "   ";
        if (o.grubs[team]) b += trf("Touch of the Gloom {}", o.grubs[team]) + (o.hunger[team] ? std::string(" (") + tr("Hunger") + ")" : std::string()) + "   ";
        if (o.heralds[team]) b += trf("Heralds {}", o.heralds[team]) + "   ";
        if (o.barons[team]) b += trf("Great Glooms {}", o.barons[team]) + "   ";
        if (o.elders[team]) b += trf("Elders {}", o.elders[team]) + "   ";
        if (o.petals[team]) b += trf("Crimson Petals {}", o.petals[team]) + "   ";
        static constexpr const char* kCrown[] = {"", "Crown of Ravaging", "Borrowed Life", "Spirit Petals"};
        if (o.crown[team]) b += std::string(tr(kCrown[std::min<int>(o.crown[team], 3)])) + "   ";
        if (o.bounty[team]) b += std::string(tr("Spoils on")) + "   ";
        text(r_, x + 10, ry + 22, fit_text(b.empty() ? tr("no objectives yet") : b, w - 20), b.empty() ? Rgba{150, 150, 150} : Rgba{235, 235, 235}, 0.9f);
    }
    return o.slayer == 2 ? -1 : tip;  // (no stacks, no souls: nothing to tell)
}

// [U-749] hovering a drake in Tab: what its Dragon Slayer stack gives (with the era's numbers) and what its soul does
void GameView::draw_drake_tip(const net::NetObjectives& o, int kind, float x, float y) {
    if (kind < 0 || kind >= 6) return;
    const TipLayer on_top(*this);  // [U-747]
    std::int64_t slayer_set = 0, soul_set = 0;
    if (const auto& eras = epic_eras(); o.era < eras.size())
        for (const EraSet& s : eras[o.era].set) {
            if (s.key == EpicKey::DrakeSlayerSet) slayer_set = s.value;
            if (s.key == EpicKey::DrakeSoulSet) soul_set = s.value;
        }
    const SlayerRow& sr = kSlayer[std::clamp<std::int64_t>(slayer_set, 0, 2)][std::size_t(kind)];
    const SoulRow& so = kSoul[std::clamp<std::int64_t>(soul_set, 0, 1)][std::size_t(kind)];
    const auto pct = [](std::int32_t v) { return v % 100 ? std::format("{:.1f}", v / 100.0) : std::format("{}", v / 100); };
    std::vector<std::pair<std::string, Rgba>> lines;
    lines.push_back({tr(kDrakeMonsters[kind]), look_of(kObjLooks[kind].id).col});
    if (o.slayer == 1) {  // [L2] the five stacks: one bonus per stack whatever the kind
        lines.push_back({tr("Dragon Slayer: each drake adds the next of five stacks"), {235, 235, 235}});
        lines.push_back({trf("1: +{} % attack and ability power   2: +{} % damage to turrets", pct(kFiveStack[0]), pct(kFiveStack[1])), {200, 200, 200}});
        lines.push_back({trf("3: +{} % move speed   4: +{} % damage to minions and monsters   5: all doubled, and a burn", pct(kFiveStack[2]), pct(kFiveStack[3])), {200, 200, 200}});
    } else {
        std::string st;
        switch (kind) {
            case 0: st = trf("+{} % attack and ability power", pct(sr.a)); break;
            case 1: st = slayer_set == 2 ? trf("restores {} % of missing health and mana every 5 s", pct(sr.a)) : trf("restores {} % of missing health every 5 s", pct(sr.a)); break;
            case 2: st = slayer_set == 2 ? trf("+{} % true damage to epic monsters and turrets", pct(sr.a)) : trf("+{} % armour and magic resistance", pct(sr.a)); break;
            case 3: st = slayer_set == 1 ? trf("+{} ultimate haste", sr.a / 100) : slayer_set == 2 ? trf("+{} move speed out of combat", sr.a / 100)
                                                                                    : trf("+{} % slow resistance and move speed out of combat", pct(sr.a)); break;
            case 4: st = trf("+{} ability haste and +{} % attack speed", sr.a / 100, pct(sr.b)); break;
            default: st = trf("+{} % tenacity and heal & shield power", pct(sr.a)); break;
        }
        lines.push_back({trf("Each stack: {}", st), {235, 235, 235}});
        if (slayer_set == 2) lines.push_back({tr("(at most 3 stacks of one kind)"), {170, 170, 170}});
    }
    if (o.soul_at > 0) {
        const std::string scale = trf("(+{} % bonus attack, +{} % ability power, +{} % bonus health)", pct(so.bad), pct(so.ap), pct(so.bhp));
        std::string sl;
        switch (kind) {
            case 0: sl = trf("Soul: every {} s the next hit explodes for {} damage {}", so.cd_ms / 1000, so.base, scale); break;
            case 1: sl = trf("Soul: damaging enemies restores {} health over 4 s {}", so.base, scale); break;
            case 2: sl = trf("Soul: after {} s without damage, a shield of {} {}", so.cd_ms / 1000, so.base, scale); break;
            case 3: sl = trf("Soul: +{} % move speed; after the ultimate +60 % for 6 s (every {} s)", so.base, so.cd_ms / 1000); break;
            case 4: sl = trf("Soul: every {} s a hit chains lightning ({} true damage at level 1) and slows", so.cd_ms / 1000, so.base); break;
            default: sl = trf("Soul: below half health, +{} % damage dealt and {} % less damage taken", so.base, so.base); break;
        }
        lines.push_back({trf("{} (a team's soul after {} drakes)", sl, o.soul_at), {255, 230, 170}});
    }
    std::vector<std::pair<std::string, Rgba>> wrapped;
    for (const auto& [s, c] : lines)
        for (const std::string& w : wrap_lines(s, 420)) wrapped.push_back({w, c});
    float tw = 0;
    for (const auto& l : wrapped) tw = std::max(tw, text_w(l.first, 0.9f));
    const float th = 10 + 16 * float(wrapped.size());
    x = std::min(x, view_.sw - tw - 24), y = std::min(y, view_.sh - th - 8);
    fill_rect(r_, x, y, tw + 20, th, {12, 10, 8, 240});
    rect(r_, x, y, tw + 20, th, {120, 100, 60, 255});
    for (std::size_t i = 0; i < wrapped.size(); ++i) text(r_, x + 10, y + 5 + 16 * float(i), wrapped[i].first, wrapped[i].second, 0.9f);
}

}  // namespace em
