// HUD pieces [U-155..U-170]: LoL-like health bars, champion icons, the bottom panel (icon + name + stats |
// skills with bars under them | items | icon buttons), skill tooltips (numbers / Alt = formulas / + = next
// rank), buffs with timers, ally + enemy portraits, unit tooltips, gold / XP pop-ups.
#include <algorithm>
#include <cmath>
#include <format>
#include <map>

#include "client/player_label.hpp"
#include "client/game_view.hpp"
#include "client/innate_controls.hpp"
#include "core/modifiers.hpp"
#include "client/item_browser.hpp"
#include "client/locale.hpp"
#include "client/modifiers.hpp"
#include "client/presentation.hpp"
#include "client/skill_text.hpp"
#include "client/loadout_view.hpp"
#include "game/loadout/inspiration.hpp"
#include "game/loadout/rune_page.hpp"
#include "game/match/pipeline.hpp"  // [U-698] hud.stats
#include "game/match/dota_rules.hpp"
#include "game/skills/scepter_skills.hpp"  // [fin-sections] [U-657]
#include "game/match/layout.hpp"
#include "game/match/maps.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]
#include "game/champions/talents.hpp"  // [U-732]

namespace em {

using namespace gfx;

namespace {
// [U-776] Keep numbers bright against terrain, with warm emphasis for progression.
constexpr Rgba hudInk{12, 22, 32, 242}, hudSurface{22, 37, 48, 241}, hudEdge{59, 87, 101};
constexpr Rgba hudMuted{162, 185, 197}, hudIvory{244, 239, 222}, hudAmber{240, 194, 122}, hudMint{101, 208, 182};

void hud_hint(SDL_Renderer* r, float width, float x, float y, const std::string& value, Rgba colour) {
    const std::string label = fit_text(value, width - 32);
    const float w = text_w(label) + 18;
    x = std::clamp(x, 4.f, std::max(4.f, width - w - 4));
    fill_rect(r, x, y, w, 22, hudInk);
    rect(r, x, y, w, 22, hudEdge);
    fill_rect(r, x, y, 2, 22, colour);
    text(r, x + 9, y + 6, label, colour);
}

std::string sec1(std::int64_t ms) { return std::format("{:.1f}", std::max<std::int64_t>(0, ms) / 1000.0); }
const char* res_name(ResourceKind k) {
    return k == ResourceKind::Fuel ? "fire fuel" : k == ResourceKind::Rage ? "fire rage" : k == ResourceKind::Water ? "water" : k == ResourceKind::Energy ? "energy" : k == ResourceKind::Mana ? "mana" : "";
}
const char* move_name(CastMove m) { return m == CastMove::Free ? "can move while casting" : m == CastMove::Slowed ? "slowed while casting" : "rooted while casting"; }
const char* cc_name(StatusKind k) { return k == StatusKind::Count ? "" : status_name(int(k)); }
// [U-734] the evolution a key's skill d evolves into next (evolved, evolved2, evolved3); d itself when it is the last one
const SkillDef* next_evolution(const ChampionDef& c, std::size_t k, const SkillDef* d) {
    const SkillDef* chain[] = {&c.evolved[k], &c.evolved_more[k * 2], &c.evolved_more[k * 2 + 1]};
    for (std::size_t s = 0; s < 3; ++s)
        if (d == chain[s]) return s + 1 < 3 && chain[s + 1]->kind != SkillKind::None ? chain[s + 1] : d;
    return chain[0];
}
}  // namespace

// ------------------------------------------------------------------ [U-747] the tooltip layer (game_view.hpp)
GameView::TipLayer::TipLayer(GameView& g) : g_(g), old_(SDL_GetRenderTarget(g.r_)) {
    if (!g.tip_used_) g.tip_used_ = g.layer_target(g.tip_rt_, g.tip_w_, g.tip_h_, int(g.view_.sw), int(g.view_.sh)) != nullptr;  // (cleared)
    else SDL_SetRenderTarget(g.r_, g.tip_rt_);
}

void GameView::flush_tips() {  // the frame's tooltips over all of it
    if (!tip_used_) return;
    tip_used_ = false;
    const SDL_FRect full{0, 0, float(tip_w_), float(tip_h_)};
    SDL_RenderTexture(r_, tip_rt_, nullptr, &full);
}

// ------------------------------------------------------------------ health bar [U-155][U-166]
void GameView::draw_health_bar(float x, float y, float w, float h, std::int32_t hp, std::int32_t hp_max, std::int32_t shield,
                               std::uint8_t shield_sub, Rgba colour, bool ticks) {
    hp = std::max(0, hp);
    hp_max = std::max(1, hp_max);
    const float total = float(std::max(hp_max, hp + shield));  // a shield bigger than the missing HP squeezes the bar (LoL)
    fill_rect(r_, x - 1, y - 1, w + 2, h + 2, {0, 0, 0, 230});
    fill_rect(r_, x, y, w, h, {40, 14, 14, 255});
    const float hw = w * float(hp) / total;
    fill_rect(r_, x, y, hw, h, colour);
    fill_rect(r_, x, y, hw, std::max(1.f, h / 3), mixc(colour, {255, 255, 255, 255}, 30));  // light top edge
    if (shield > 0) {  // shield segment, coloured by its kind [U-155]
        const Element el = base_element(SubElement(shield_sub));
        const Rgba sc = el == Element::None ? Rgba{235, 235, 235} : mixc(hex(element_colour(el)), {255, 255, 255, 255}, 45);
        fill_rect(r_, x + hw, y, w * float(shield) / total, h, sc);
    }
    if (!ticks) return;
    // marks every 100 HP (thin) and every 1 000 HP (thick), like LoL
    const float per100 = w * 100.f / total;
    if (per100 >= 2.5f)
        for (int k = 1; float(k) * 100.f < total; ++k) {
            const float tx = x + float(k) * per100;
            const bool big = k % 10 == 0;
            fill_rect(r_, tx, y, big ? 2.f : 1.f, big ? h : h * 0.55f, {0, 0, 0, std::uint8_t(big ? 230 : 150)});
        }
}

// ------------------------------------------------------------------ champion icon (placeholder art)
// Every champion: own colour, element badge shape, initials. Same look in lobby, HUD and portraits.
void GameView::draw_icon(int champ, float x, float y, float size, bool dim) {
    if (champ < 0 || champ >= int(champions().size())) return;
    if (SDL_Texture* t = res_.champion_icon(champ, "")) {  // [U-257] the pack picture
        const SDL_FRect d{x, y, size, size};
        const std::uint8_t m = dim ? 90 : 255;
        SDL_SetTextureColorMod(t, m, m, m);
        SDL_RenderTexture(r_, t, nullptr, &d);
        SDL_SetTextureColorMod(t, 255, 255, 255);
        return;
    }
    const ChampionDef& c = champions()[std::size_t(champ)];
    Rgba bg = hex(c.colour);
    if (dim) bg = mixc(bg, {40, 40, 40, 255}, 70);
    fill_rect(r_, x, y, size, size, mixc(bg, {0, 0, 0, 255}, 55));
    fill_circle(r_, x + size / 2, y + size / 2, size * 0.42f, bg, 20);
    const Rgba el = hex(element_colour(c.element));
    const float bx = x + size - size * 0.3f, by = y + size - size * 0.3f, bs = size * 0.26f;
    if (!league_combat()) switch (c.element) {  // badge: water drop / earth square / fire triangle / air ring / none diamond
        case Element::Water: fill_circle(r_, bx + bs / 2, by + bs / 2, bs / 2, el, 12); break;
        case Element::Earth: fill_rect(r_, bx, by, bs, bs, el); break;
        case Element::Fire:
            for (int k = 0; k < int(bs); ++k) fill_rect(r_, bx + bs / 2 - float(k) / 2, by + float(k), float(k), 1, el);
            break;
        case Element::Air: circle(r_, bx + bs / 2, by + bs / 2, bs / 2, el, 12); circle(r_, bx + bs / 2, by + bs / 2, bs / 3, el, 12); break;
        case Element::None:
            for (int k = 0; k < int(bs); ++k) {
                const float wdt = float(k < int(bs) / 2 ? k : int(bs) - k) * 2;
                fill_rect(r_, bx + bs / 2 - wdt / 2, by + float(k), wdt, 1, el);
            }
            break;
    }
    std::string ini;
    for (std::size_t i = 0; i < c.name.size(); ++i)
        if (i == 0 || c.name[i - 1] == ' ') ini += c.name[i];
    const float sc = size >= 56 ? 2.f : 1.f;
    text(r_, x + size / 2 - text_w(ini, sc) / 2, y + size / 2 - 4 * sc, ini, dim ? Rgba{150, 150, 150} : Rgba{255, 255, 255}, sc);
    rect(r_, x, y, size, size, dim ? Rgba{80, 80, 80} : Rgba{200, 190, 150});
}

bool GameView::icon_button(Ui& ui, float x, float y, float size, std::string_view label, std::string_view key, bool active, float h) {
    const float bh = h > 0 ? h : size;  // [fin-ui][U-646] h > 0: the compact panel's low button (no key on it: the key is in its tooltip)
    const bool hv = hover(ui, x, y, size, bh);
    fill_rect(r_, x, y, size, bh, active ? Rgba{26, 78, 76} : hv ? Rgba{43, 69, 82} : hudSurface);
    rect(r_, x, y, size, bh, hv ? hudAmber : active ? hudMint : hudEdge);
    if (active) fill_rect(r_, x + 2, y + bh - 3, size - 4, 2, hudMint);
    // Use the same mark for the compact and full toolbar. The bound key
    // stays visible on the full toolbar, with an expanded label on hover.
    const bool keyline = h <= 0 && !key.empty();
    const float cx = std::round(x + size/2), cy = std::round(y + (keyline ? 24 : bh/2));
    const auto stroke = active ? hudMint : hudIvory;
    const auto seg = [&](float ax, float ay, float bx, float by) {
        line(r_,cx+ax,cy+ay,cx+bx,cy+by,stroke);
    };
    const auto box = [&](float ax, float ay, float w, float height) {
        rect(r_,cx+ax,cy+ay,w,height,stroke);
    };
    std::string caption;
    if (label == "SHOP") {
        caption = tr("Shop");
        box(-7,-4,15,12);
        seg(-3,-2,-3,-7); seg(-3,-7,3,-7); seg(3,-7,3,-2);
        fill_circle(r_,cx,cy+2,1.8f,hudAmber);
    } else if (label == "HOME") {
        caption = tr("Recall");
        seg(-8,0,0,-7); seg(0,-7,8,0);
        seg(-6,-1,-6,6); seg(6,-1,6,6); seg(-6,6,6,6); box(-2,1,5,6);
    } else if (label == "STOP") {
        caption = tr("Stop");
        fill_rect(r_,cx-5,cy-5,10,10,stroke);
    } else if (label == "PORT") {
        caption = tr("Spirit portal");
        ellipse(r_,cx,cy,6,7,stroke,24); ellipse(r_,cx,cy,3,5,hudMint,20);
    } else if (label == "SCORE") {
        caption = tr("Scoreboard");
        for (int i = 0; i < 3; ++i) {
            const float bh0 = i == 1 ? 14 : i == 0 ? 8 : 10;
            fill_rect(r_,cx+float(i)*5-6,cy+7-bh0,3,bh0,stroke);
        }
    } else if (label.starts_with("AA")) {
        caption = tr("Autoattack");
        circle(r_,cx,cy,6,stroke); fill_circle(r_,cx,cy,1.8f,stroke);
        seg(-8,0,-4,0); seg(8,0,4,0); seg(0,8,0,4); seg(0,-8,0,-4);
    } else if (label.starts_with("QC")) {
        caption = tr("Quick cast");
        seg(2,-8,-6,1); seg(-6,1,0,1); seg(0,1,-2,7); seg(-2,7,6,-2); seg(6,-2,0,-2); seg(0,-2,2,-8);
    } else if (label.starts_with("CAM")) {
        caption = tr("Camera lock");
        box(-8,-5,17,12); circle(r_,cx,cy+1,3,stroke);
        seg(-4,-6,-2,-8); seg(-2,-8,2,-8); seg(2,-8,4,-6);
    } else if (label.starts_with("QUE")) {
        caption = tr("Queue skills");
        for (float dy : {-5.f,0.f,5.f}) {
            fill_circle(r_,cx-6,cy+dy,1.4f,stroke);
            seg(-2,dy,7,dy);
        }
    } else if (label.starts_with("DEV")) {
        caption = tr("Practice tools");
        for (float d : {-1.f,1.f}) { seg(d*4,-5,d*8,0); seg(d*8,0,d*4,5); }
        seg(2,-7,-2,7);
    } else if (label == "WALK" || label == "FAR") {
        caption = tr("Out of range");
        const float dx = label == "WALK" ? 1 : 6;
        seg(-8,0,dx,0); seg(dx-4,-4,dx,0); seg(dx-4,4,dx,0); seg(8,-7,8,7);
    } else {
        const bool glyph = label == "GLYPH";
        caption = glyph ? tr("Glyph") : tr("Scan");
        if (glyph) {
            seg(-6,-6,6,-6); seg(-6,-6,-6,2); seg(6,-6,6,2); seg(-6,2,0,7); seg(0,7,6,2);
        } else {
            circle(r_,cx,cy,7,stroke);
            seg(0,0,5,-5); fill_circle(r_,cx-3,cy+2,1.5f,hudAmber);
        }
    }
    if (keyline) {
        const auto keycap = fit_text(std::string(key),size-3,.9f);
        text(r_,x+(size-text_w(keycap,.9f))/2,y+4,keycap,hudAmber,.9f);
    }
    if (hv) {
        const TipLayer on_top(*this);
        if (!key.empty()) caption += std::format(" [{}]", key);
        hud_hint(r_, view_.sw, x, y-25, caption, hudIvory);
    }
    if (hv && ui.clicked) {
        ui.clicked = false;
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ buffs / debuffs [U-167]
void GameView::draw_buffs(NetClient& net, float x, float y, double since) {
    // [U-237][U-255] my modifiers in one row: sky first (gold frame), terrain, then statuses / buffs with timers
    const auto& me = net.cur.me;
    std::vector<ModView> mods;
    const auto it = net.roster.find(net.my_unit);
    const Element el = it != net.roster.end() ? champions()[std::size_t(it->second.champ)].element : Element::None;
    const SkyState sky = sky_enabled() ? map_sky(net.start_ms + net.cur.now_ms + std::int64_t(since * 1000)) : SkyState{};
    // [U-498] the sky changes every ELEMENT in my kit (the champion's, every skill's, a magic stance's): one chip per
    // effect, its text for each of my elements; a kit without any element only gets the plain information chips
    std::vector<Element> kit_el;
    auto add_el = [&](Element e) {
        if (e != Element::None && std::ranges::find(kit_el, e) == kit_el.end()) kit_el.push_back(e);
    };
    if (it != net.roster.end()) {
        const ChampionDef& cdk = champions()[std::size_t(it->second.champ)];
        add_el(cdk.element);
        for (const SkillDef* sk : {&cdk.p, &cdk.w, &cdk.e, &cdk.r, &cdk.t, &cdk.y}) add_el(base_element(sk->sub));
        if (const SkillDef* q = skill_of(net, int(Slot::Q))) add_el(base_element(q->sub));
    }
    for (int i = 0; i < me.nstatus && i < int(std::size(me.status)); ++i)  // a magic stance gained later counts too
        if (me.status[i].kind == kModWireBase + std::uint8_t(ModKind::MagicStance)) add_el(base_element(SubElement(me.status[i].value)));
    if (kit_el.empty()) kit_el.push_back(Element::None);
    for (Element ke : kit_el)
        for (ModView& m : env_modifiers(ke, sky)) {
            auto same = std::ranges::find_if(mods, [&](const ModView& o) { return o.tag == m.tag; });
            if (same == mods.end()) {
                if (kit_el.size() > 1) m.detail = tr(element_name(ke)) + ": " + m.detail;
                mods.push_back(std::move(m));
            } else if (!m.minor) {
                same->detail += "  |  " + tr(element_name(ke)) + ": " + m.detail;
                same->minor = false;
            }
        }
    for (const DrawUnit& d : draw_)
        if (d.u.id == net.my_unit) {
            const int cx = int(d.x) / kCellUnits, cy = int(d.y) / kCellUnits;
            if (Grid::in_bounds(cx, cy))
                for (ModView& m : terrain_modifiers(net.seen.at(cx, cy), el, cx, cy)) mods.push_back(std::move(m));
        }
    std::array<bool, 256> present{};
    for (int i = 0; i < me.nstatus && i < int(std::size(me.status)); ++i) {
        const auto& st = me.status[i];
        present[st.kind] = true;
        const std::int64_t left = std::max<std::int64_t>(0, st.left_ms - std::int64_t(since * 1000));
        auto& mx = status_max_[st.kind];
        mx = std::max(mx, st.left_ms);
        ModView v = wire_modifier(st.kind, st.value, left);
        if (v.tag.empty()) continue;
        v.value = int(mx);  // full duration, for the curtain
        mods.push_back(std::move(v));
    }
    for (std::size_t k = 0; k < status_max_.size(); ++k)
        if (!present[k]) status_max_[k] = 0;
    const float s = 30;
    float bx = x;
    const ModView* hovered = nullptr;
    float hx = 0, hy = y;
    for (const ModView& m : mods) {
        // [fin-ui][U-646] the row ends before the minimap (a long row ran under it): the rest goes one row up
        if (set_.minimap && bx + s > mini_rect().x - 4 && y + s > mini_rect().y - 4) bx = x, y -= s + 3;
        fill_rect(r_, bx, y, s, s, {20, 20, 28, 235});
        fill_rect(r_, bx + 2, y + 2, s - 4, s - 4, mixc(m.colour, {0, 0, 0, 255}, m.minor ? 75 : 55));
        if (m.left_ms >= 0) {  // duration: a dark curtain growing from the top + a shrinking bar
            const float f = m.value > 0 ? float(m.left_ms) / float(m.value) : 0;
            fill_rect(r_, bx + 2, y + 2, s - 4, (s - 4) * (1 - f), {0, 0, 0, 120});
            fill_rect(r_, bx, y + s - 3, s * f, 3, m.colour);
            text(r_, bx + 3, y + 16, sec1(m.left_ms), {230, 230, 230});
        }
        rect(r_, bx, y, s, s, m.environment ? Rgba{255, 210, 90} : m.debuff ? Rgba{230, 70, 70} : Rgba{80, 220, 110});
        text(r_, bx + 3, y + 4, tr(m.tag), m.minor ? Rgba{170, 170, 170} : Rgba{255, 255, 255});
        if (ui_ && hover(*ui_, bx, y, s, s)) hovered = &m, hx = bx, hy = y;
        bx += s + 3;
    }
    if (hovered) {  // tooltip: name, what it does, time left; [U-498] Alt = every sky number for each element of my kit
        const TipLayer on_top(*this);  // [U-747]
        std::vector<std::string> L{tr(hovered->name) + (hovered->left_ms >= 0 ? std::format("  {} s", sec1(hovered->left_ms)) : ""), tr(hovered->detail)};
        if (hovered->environment && sky_enabled()) {
            if (SDL_GetModState() & SDL_KMOD_ALT) {
                for (Element ke : kit_el) {
                    const SkyBoost b = sky_boost(ke, sky);
                    L.push_back(trf("{}: power {:.1f}%  size {}%  width {}%  radius {}%  speed {}%  duration {}%  burns {}%  cooldown x{}%  XP {}%{}",
                                            tr(ke == Element::None ? "no element" : element_name(ke)), b.power_pm() / 10.0, b.size_pct, b.width_pct,
                                            b.radius_pct, b.speed_pct, b.dur_pct, b.dot_pct, b.cd_pct, b.xp_pct, b.muted ? "  " + tr("MUTED") : std::string()));
                }
            } else {
                L.push_back(tr("hold Alt: every sky number for my elements"));
            }
        }
        float tw = 0;
        for (const std::string& l : L) tw = std::max(tw, text_w(l));
        tw += 10;
        const float th = float(L.size()) * 13 + 4, tx = std::min(hx, view_.sw - tw - 4), ty = hy;
        fill_rect(r_, tx, ty - th - 4, tw, th, {0, 0, 0, 235});
        rect(r_, tx, ty - th - 4, tw, th, hovered->colour);
        for (std::size_t k = 0; k < L.size(); ++k) text(r_, tx + 5, ty - th + float(k) * 13, L[k], k == 0 ? Rgba{255, 255, 255} : Rgba{210, 210, 220});
    }
}

// ------------------------------------------------------------------ skill tooltip [U-168]
namespace {
// Passive information is shown only to the owner, with the same snapshot as the skill row.
struct InnateLabel {
    std::string badge, detail, prompt;
};

InnateLabel innate_label(const net::NetMe& me, const SkillDef& d) {
    if (d.disguise_ms) return {"", tr("Disguise"), tr("Choose an ally or yourself.")};
    if (d.innate == Innate::None || std::uint8_t(d.innate) != me.innate_kind) return {};
    const int value = net::innate_value(me.innate_value);
    const int extra = net::innate_value(me.innate_extra);
    const int info = net::innate_value(me.innate_info);
    switch (d.innate) {
        case Innate::Arsenal: {
            const auto weapon = [](int i) {
                constexpr const char* names[]{"Rifle", "Siphon", "Gravity", "Flame", "Disc"};
                return i >= 0 && i < 5 ? tr(names[i]) : std::string("?");
            };
            return {std::to_string(value & 255),
                    std::format("{} {}  /  {} {}", weapon((value >> 8) & 7), value & 255, weapon((extra >> 8) & 7), extra & 255),
                    std::format("{}  {} > {} > {}", tr("Reserve"), weapon(info & 7), weapon((info >> 3) & 7), weapon((info >> 6) & 7))};
        }
        case Innate::Stardust: return {std::to_string(value), trf("Stardust stacks {}", value), tr("Hit enemies with abilities to grow.")};
        case Innate::SunDisc: return {"", tr("Raise a guard on a marked ruin."), tr("Aim at the ruin from within 700.")};
        case Innate::Effigy: return {value ? tr("Still") : "", value ? tr("Disguised as a decoy") : tr("Stand still for 2 s to disguise yourself."), tr("Aim within 600 to place a decoy.")};
        case Innate::Grove: return {"", tr("Attack a jungle camp to plant a grove."), tr("Return to the marked camp when ready.")};
        case Innate::MartialPoise: return {value ? tr("Hop") : "", tr("Move during an attack or Q to hop."), ""};
        case Innate::DualPath:
            if (info) return {info == 1 ? tr("Melee") : tr("Ranged"), info == 1 ? tr("Melee path selected") : tr("Ranged path selected"), ""};
            if (const int first = net::sole_ready_path(me))
                return {first == 1 ? tr("Melee") : tr("Ranged"),
                        first == 1 ? tr("Melee ready. Choose Melee at base.") : tr("Ranged ready. Choose Ranged at base."),
                        trf("Other form ready in {} s", extra)};
            return {std::format("{}/100", std::min(100, (value & 255) + (value >> 8))),
                    std::format("{} {}  /  {} {}", tr("Melee"), value & 255, tr("Ranged"), value >> 8),
                    extra > 0 ? trf("Other form ready in {} s", extra) : tr("At base, aim P and check the form preview.")};
        case Innate::IceThrall: return {"", tr("Nearby fallen enemies leave an ice spirit."), tr("It shatters after 4 s.")};
        case Innate::Scalemail: return {std::to_string(value), trf("Scalemail stacks {}",value), tr("Earn stacks from takedowns.")};
        case Innate::RockSurf: return {std::format("+{}%", value), trf("Terrain speed bonus {}%",value), tr("Stay beside terrain to build speed.")};
        case Innate::Possession:
            if (extra) return {std::format("{}s",extra),tr("Borrowing basic skills"),tr("Cast R to leave this body.")};
            return {value ? std::to_string(value) : "",trf("Spirits nearby {}", value),tr("Aim at the spirit within attack range.")};
        case Innate::TimeBank:
            return {std::to_string(value / 2),trf("Stored experience {}",value / 2),tr("Aim at an ally within 875 to grant a level.")};
        default: return {};
    }
}

}  // namespace

void GameView::draw_skill_tooltip(NetClient& net, int i, float x, float y, bool alt, bool plus) {
    const SkillDef* d = skill_of(net, i);
    if (!d) return;
    const TipLayer on_top(*this);  // [U-747] (a kill banner came over it in a fight)
    const auto& me = net.cur.me;
    const int rank = std::max<int>(1, me.rank[i]);
    const auto* passive = skill_of(net, int(Slot::P));
    const auto effect_name = i == int(Slot::W) && passive && passive->terrain_blade ?
                             tr("Bonus magic damage on hit") : skill_effect_name(*d);
    std::vector<std::string> L;
    L.push_back(trf("{}  [{}]  {} {}{}", tr(d->name), key_of_slot(i), tr("rank"), me.rank[i], d->ultimate ? "   " + tr("ULTIMATE") : ""));
    if (i == int(Slot::P) && (d->innate != Innate::None || d->disguise_ms)) {
        const auto info = innate_label(me, *d);
        if (!info.detail.empty()) L.push_back(info.detail);
        if ((innate_action(d->innate) || d->disguise_ms))
            L.push_back(trf("Click P or press Ctrl + {}", SDL_GetScancodeName(set_.keys[std::size_t(Action::Stance)])));
        if (!info.prompt.empty()) L.push_back(info.prompt);
    }
    if (auto desc = skill_description(*d); !desc.empty()) L.push_back(std::move(desc));
    if (i == int(Slot::Q) || i == int(Slot::W)) {
        switch (Unit::Edge(me.blade_edge)) {
            case Unit::Edge::Brush: L.push_back(tr("Brush · Q leaves a concealing trail")); break;
            case Unit::Edge::River: L.push_back(tr("River · Q roots and slows")); break;
            case Unit::Edge::Wall: L.push_back(tr("Wall · Q deals extra damage below half health")); break;
            default: break;
        }
    }
    // [U-291] its own passive, cast stages, rank rule
    if (auto desc = combat_description(d->passive_desc); !desc.empty()) L.push_back(trf("{}: {}", tr("Passive"), desc));
    if (d->casts > 1) L.push_back(trf("{} {} {:.1f} s", d->casts, tr("casts, the next within"), d->recast_ms / 1000.0));
    if (d->kind != SkillKind::Passive && i != int(Slot::P) && i < int(Slot::F)) {
        const int step = d->rank_step ? d->rank_step : 6;
        if (d->rank_limit)
            L.push_back(std::format("{} {} · {} {} · {} {}", tr("Max rank"), d->rank_limit, tr("Unlocks at level"),
                                    d->unlock_level ? d->unlock_level : d->ultimate ? 6 : 1, tr("a new rank every"), step));
        else if (d->ultimate)
            L.push_back(trf("{} {}, {} {}", tr("Unlocks at level"), d->unlock_level ? d->unlock_level : 6, tr("a new rank every"), step));
        else
            L.push_back(trf("{} {} {} {}, +1 {} {} {}", tr("Max rank"), d->rank_cap ? d->rank_cap : 2, tr("before level"), step, tr("every"), step,
                                    tr("levels")));
    }
    const auto it = net.roster.find(net.my_unit);
    const ChampionDef* cd = it != net.roster.end() ? &champions()[std::size_t(it->second.champ)] : nullptr;
    if (cd && loadout_part_on(LoadoutPart::Aspects))  // [U-680] [fin-aspects] my aspects that changed this skill (the numbers below are already the changed ones)
        for (int a = 0; a < kAspectOptions; ++a)
            if ((aspects_on_slot(*cd, i, it->second.loadout.aspects) >> a) & 1) {
                const auto& aspect = cd->aspects[std::size_t(a)];
                const auto desc = combat_description(aspect.desc);
                L.push_back(desc.empty() ? tr(aspect.name) : trf("Aspect {}: {}", tr(aspect.name), desc));
            }
    // [U-470] every number that grows with rank: its value now (rank-scaled)
    const int rk = rank - 1;
    const std::int32_t cc_ms = d->cc_ms + d->cc_ms_rank * rk, cc_val = d->cc_val + d->cc_val_rank * rk, dur_ms = d->dur_ms + d->dur_ms_rank * rk;
    const std::int32_t knock = d->knock + d->knock_rank * rk;
    auto zone_text = [&](SweetZone z, int size, FxKind k, Geo g) {  // [U-461]
        z = sweet_zone_for(k, g, z);
        const int sz = sweet_size_for(z, size);
        return z == SweetZone::Centre ? trf("the middle {}%", sz) : z == SweetZone::Edge ? trf("the outer {}%", sz)
                                                                          : trf("the last {}% of its flight", sz);
    };
    auto fx_of = [](SkillKind k) {
        return k == SkillKind::Cone ? FxKind::Cone : k == SkillKind::Bolt || k == SkillKind::Dash ? FxKind::Bolt : k == SkillKind::Wave ? FxKind::Wave : FxKind::Burst;
    };
    constexpr const char* kGeoNames[] = {"", "circle", "ring", "line", "rectangle", "cone", "arc"};
    if (plus) {  // what the next rank gives
        L.push_back(trf("Next rank ({} → {}):", me.rank[i], me.rank[i] + 1));
        const auto delta = [&](const SkillDef::Ranks& values,int base,int per) {
            if (!has_curve(values)) return per;
            return rank_amount(values,base,per,me.rank[i]+1) - rank_amount(values,base,per,me.rank[i]);
        };
        const int damage = delta(d->exact_dmg,d->dmg,d->dmg_rank);
        const int cooldown = delta(d->exact_cd,d->cd_ms,d->cd_rank);
        const int cost = delta(d->exact_cost,d->cost,d->cost_rank);
        if (damage) L.push_back(trf("  damage {:+}",damage));
        if (cooldown) L.push_back(trf("  cooldown {:+.1f} s", cooldown / 1000.0));
        bool any = damage || cooldown;
        for (auto [name, per, ms] : {std::tuple{"crowd control", d->cc_ms_rank, true}, {"crowd control strength", d->cc_val_rank, false},
                                     {"duration", d->dur_ms_rank, true}, {"range", d->range_rank, false}, {"width", d->width_rank, false},
                                     {"radius", d->radius_rank, false}, {"knock back", d->knock_rank, false}, {"cost", cost, false},
                                     {"HP", int(d->hp_cost_rank), false}, {"Charges", int(d->charges_rank), false},
                                     {"Recharge", int(d->charge_ms_rank), true}})
            if (per) {  // [U-470]
                L.push_back(ms ? trf("  {} {:+.2f} s", tr(name), per / 1000.0) : trf("  {} {:+}", tr(name), per));
                any = true;
            }
        for (const SkillDef::Learned& l : d->learned)
            if (l.key != StatKey::Count && allows(l.key) && l.per_rank) {
                L.push_back(trf("  {} {:+.1f}%", stat_icon(l.key) + tr(combat_stat_name(l.key, kStatKeyNames[int(l.key)])), l.per_rank / 100.0));  // [U-626] with its icon
                any = true;
            }
        if (!any) L.push_back(tr("  rank counts for scaling only"));
        if (d->ultimate) L.push_back(trf("  {} {}", tr("ultimate: a new rank every"), d->rank_step ? d->rank_step : 6));
    } else if (d->kind == SkillKind::Passive) {
        L.push_back(tr("Passive: always on."));
    } else if (!alt) {  // the important numbers, only the ones this skill has
        const auto& what = effect_name;
        if (me.s_dmg[i] > 0) {  // [U-626] + what it grows with, each ratio with its stat's icon
            const std::string sc = scaling_text(*d);
            L.push_back(trf("{} {}", what, me.s_dmg[i]) + (sc.empty() ? "" : "  (" + sc + ")"));
        }
        L.push_back(trf("Cooldown {} s   Cast time {}", sec1(me.cd_total_ms[i]), me.s_cast_ms[i] > 0 ? trf("{} ms", me.s_cast_ms[i]) : "instant"));
        if (me.s_cost[i] > 0 && cd) L.push_back(trf("Cost {} {}", me.s_cost[i], res_name(cd->resource)));
        skill_payment_lines(L,*d,rank);
        std::string geo;
        if (me.s_range[i]) geo += trf("range {}  ", me.s_range[i]);
        if (me.s_width[i]) geo += trf("width {}  ", me.s_width[i]);
        if (me.s_radius[i]) geo += trf("radius {}  ", me.s_radius[i]);
        if (me.s_speed[i] && (d->kind == SkillKind::Bolt || d->kind == SkillKind::Wave || d->kind == SkillKind::Tornado || d->kind == SkillKind::Dash))
            geo += trf("speed {}", me.s_speed[i]);
        if (!geo.empty()) L.push_back(geo);
        if (d->delay_ms) L.push_back(trf("Delay {} ms", d->delay_ms));
        if (dur_ms) L.push_back(trf("Lasts {} s{}", sec1(dur_ms), d->kind == SkillKind::Field ? trf(", hits every {} ms", d->tick_ms) : ""));
        if (d->cc == StatusKind::Bleed)  // [fin-bending] [U-614][U-59] what a damage over time does a second
            L.push_back(trf("Bleeding {} s: {} physical damage a second, more hits stack it up to {} times", sec1(cc_ms), cc_val / 100, kBleedStacks));
        else if (d->cc == StatusKind::FreezingDamage) L.push_back(trf("Frostbite {} s: {} cold damage a second", sec1(cc_ms), cc_val / 100));
        else if (d->cc != StatusKind::Count) L.push_back(trf("{} {} s{}", tr(cc_name(d->cc)), sec1(cc_ms), cc_val ? trf(" ({})", cc_val) : ""));
        if (knock) L.push_back(trf("Knock back {}", knock));
        if (std::string sl = stack_line(*d); !sl.empty()) L.push_back(std::move(sl));  // [U-739] how its effect stacks (one line)
        // [U-638] where its element comes from on the map: rain for water, mud for mud, lava for lava
        if (!league_combat() && base_element(d->sub) == Element::Water && !cur_map().storms.empty() && cur_rules().rain_water)
            L.push_back(trf("Rain: a water source in the stormy places ({}% of one)", elements::kRainWaterPct));
        if (!league_combat() && d->sub == SubElement::Mud) L.push_back(trf("By mud (a swamp): +{}% damage", elements::kGroundSourceBonusPct));
        if (!league_combat() && d->sub == SubElement::Lava) L.push_back(trf("By lava (a volcano): +{}% damage", elements::kGroundSourceBonusPct));
        if (std::string ln = lava_line(*d, it != net.roster.end() ? it->second.champ : -1); !ln.empty()) L.push_back(ln);  // [U-658]
        if (std::string ln = backfire_line(*d, it != net.roster.end() ? it->second.champ : -1); !ln.empty()) L.push_back(ln);  // [U-672]
        if (d->geo != Geo::Auto) L.push_back(trf("Shape: {}{}", kGeoNames[int(d->geo)], d->inner ? trf(" (hole {})", d->inner) : ""));
        if (d->sweet_pct > 0 && !(d->casts > 1 && d->stages[0].kind != SkillKind::None))
            L.push_back(trf("Sweet spot +{}% in {}", d->sweet_pct, zone_text(d->sweet_zone, d->sweet_size, fx_of(d->kind), d->geo)));
        if (d->casts > 1) L.push_back(trf("{} casts within {} s", d->casts, sec1(d->recast_ms)));
        for (std::size_t sI = 0; d->casts > 1 && sI < d->stages.size() && sI < std::size_t(d->casts); ++sI) {  // [U-456][U-461] each cast
            const SkillDef::CastStage& st = d->stages[sI];
            if (st.kind == SkillKind::None) continue;
            const Geo g = st.geo != Geo::Auto ? st.geo : d->geo;
            std::string ln = trf("  cast {}: {}{}{}  {}% dmg", sI + 1, g != Geo::Auto ? kGeoNames[int(g)] : st.kind == SkillKind::Cone ? "cone" : "circle",
                                         st.range ? trf(" {}", st.range) : "", st.width ? trf("×{}", st.width) : st.radius ? trf(" r{}", st.radius) : "", st.dmg_pct);
            const int sp = st.sweet_pct >= 0 ? st.sweet_pct : d->sweet_pct;
            if (sp > 0) ln += trf(", sweet +{}% in {}", sp, zone_text(st.sweet_zone != SweetZone::Auto ? st.sweet_zone : d->sweet_zone,
                                                                             st.sweet_size ? st.sweet_size : d->sweet_size, fx_of(st.kind), g));
            L.push_back(ln);
        }
        if (d->tether_ms) L.push_back(trf("Chain {} s: still within {} then = pulled {} + hit again", sec1(d->tether_ms), d->tether_radius, d->pull));
        if (d->shield_break && allows(Mech::ShieldBreaking)) L.push_back(trf("Breaks {}% of the target's shields", d->shield_break));  // [U-612] ([U-591])
        for (const SkillDef::Chance& c : d->chances)  // [U-588] ([U-591] only where chances are allowed)
            if (c.pct > 0 && c.on && allows(Mech::EffectChances)) {
                std::string what;
                for (int b = 0; b < int(std::size(kFxNames)); ++b)
                    if (c.on & (1 << b)) what += (what.empty() ? "" : ", ") + tr(kFxNames[b]);
                L.push_back(trf("{}% chance: {}", c.pct, what));
            }
        if (d->unavoidable >= 100) L.push_back(tr("Cannot be evaded"));
        else if (d->unavoidable > 0) L.push_back(trf("{}% of its damage cannot be evaded", d->unavoidable));
        if (d->unavoidable_cc) L.push_back(tr("Its crowd control cannot be evaded"));
        if (allows(StatKey::SkillCritChance)) {  // [U-590] ([U-591] skill crits allowed here)
            if (d->crit == 1) L.push_back(tr("Cannot crit"));
            else if (d->crit == 2) L.push_back(tr("Crits only with its sweet spot"));
            if (d->crit != 1 && d->crit_pct > 0) L.push_back(trf("Its crits deal {}%", d->crit_pct));
        }
        if (d->self_cc != StatusKind::Count && d->self_cc_ms) L.push_back(trf("You get {} for {} s", tr(status_name(int(d->self_cc))), sec1(d->self_cc_ms)));  // [U-614]
        for (const SkillDef::StatChange& c : d->stat_changes)  // [U-614]
            if (c.key != StatKey::Count && allows(c.key))  // ([U-591])
                L.push_back(trf("{} {:+g}{} {} for {} s{}{}", c.how == 1 ? tr("You:") : c.how == 2 ? tr("Steals:") : tr("Target:"), (c.how == 2 ? std::abs(c.value) : c.value) / 100.0,
                                c.pct ? "%" : "", stat_icon(c.key) + tr(combat_stat_name(c.key, kStatKeyNames[int(c.key)])), sec1(c.ms), c.stacks > 1 ? trf(", up to {} times", c.stacks) : std::string(), ""));
        if (d->zone) L.push_back(tr(d->zone == 1 ? "Your team inside cannot be hit from outside" : "Your team inside takes no damage"));
        if (d->bush_ms) L.push_back(trf("Grows brush for {} s", sec1(d->bush_ms)));
        if (d->trap_ms) L.push_back(trf(d->trap_hidden ? "A hidden trap: waits {} s for an enemy" : "A trap: waits {} s for an enemy", sec1(d->trap_ms)));
        if (d->mark) L.push_back(trf("Marks the target for {} s (mark {})", sec1(d->mark_ms), d->mark));  // [U-622]
        if (d->mark_use) L.push_back(trf("Uses up mark {}: +{}% damage", d->mark_use, d->mark_dmg_pct));
        for (const SkillDef::Cond& c : d->conds)  // [U-602]
            if (c.what)
                if (std::string ln = cond_line(c); !ln.empty()) L.push_back(ln);
        if (std::string ln = scale_line(*d); !ln.empty()) L.push_back(ln);  // [U-607]
        if (d->ground_mark && d->ground_ms)  // [U-603]
            L.push_back(trf("Marks the ground for {} s (mark {})", sec1(d->ground_ms + d->ground_ms_rank * rk), d->ground_mark));
        if (d->drop_ms)  // [U-599]
            L.push_back(d->drop_refund_ms ? trf("Stays on the ground {} s; picking it up gives {} s of the cooldown back", sec1(d->drop_ms), d->drop_refund_ms < 0 ? sec1(d->cd_ms) : sec1(d->drop_refund_ms))
                                          : trf("Stays on the ground {} s", sec1(d->drop_ms)));
        // [U-614] coreA: movement / terrain / objects
        if (d->path_use == 1 && d->path_ms) L.push_back(trf("The wall rises along the way you walked in the last {} s", sec1(d->path_ms)));
        if (d->path_use == 2 && d->path_ms) L.push_back(trf("Takes you back to where you were {} s ago", sec1(d->path_ms)));
        if (d->no_dash) {
            std::string what;
            for (int b = 0; b < 4; ++b)
                if ((d->no_dash >> b) & 1) what += (what.empty() ? "" : ", ") + tr(std::array{"dashes", "blinks", "flights", "grapples"}[std::size_t(b)]);
            L.push_back(trf(d->no_dash & kNoDashAllies ? "Nobody inside can use: {}" : "Enemies inside cannot use: {}", what));
        }
        if (d->drop_fly_ms) L.push_back(trf("It flies {} s before it lands; catch it after it lands", sec1(d->drop_fly_ms)));
        if (d->drop_buff != StatusKind::Count && d->drop_buff_ms) L.push_back(trf("Caught: you get {} for {} s", tr(status_name(int(d->drop_buff))), sec1(d->drop_buff_ms)));
        if (d->knock_from == 1 && d->knock) L.push_back(tr("Pushes everyone out from its middle"));
        if (d->knock_from == 2 && d->knock) L.push_back(tr("Pushes away from you"));
        if (d->carry_ms) L.push_back(trf("Carries the enemy along beside you for {} s", sec1(d->carry_ms)));
        if (d->kick)
            L.push_back(trf(d->kick_bodies ? "Kicks the target {} away (bodies too); those it passes take {}% and are knocked up {} s"
                                           : "Kicks the target {} away; those it passes take {}% and are knocked up {} s",
                            d->kick, d->kick_pct, sec1(d->kick_up_ms)));
        if (d->wall_cc != StatusKind::Count || d->wall_dmg_pct)
            L.push_back(trf("Into a wall: {} {} s, +{}% damage", tr(cc_name(d->wall_cc)), sec1(d->wall_cc_ms), d->wall_dmg_pct));
        if (d->base_dirs) L.push_back(trf("Goes toward the nearest of {} base directions", d->base_dirs));
        if (d->barrier) {
            std::string what;
            for (int b = 0; b < 3; ++b)
                if ((d->barrier_blocks >> b) & 1) what += (what.empty() ? "" : ", ") + tr(std::array{"projectiles", "autoattacks", "dashes"}[std::size_t(b)]);
            L.push_back(trf(d->barrier == 1 ? "A barrier held in front of you {} s: stops {}" : "A barrier {} s where you aim: stops {}", sec1(std::max(d->dur_ms, 500)), what));
        }
        if (d->pass_walls) L.push_back(tr("Goes through some walls (its range is not cut by them)"));
        if (d->phase_ms) L.push_back(trf("You walk through walls and trees for {} s", sec1(d->phase_ms)));
        if (d->wall_hit_pct) L.push_back(stat_icon(StatIcon::WallDamage) + trf("Damage to walls {}%", d->wall_hit_pct));  // ([U-626] icons)
        if (d->summon && d->summon_ms)
            L.push_back(trf(d->clone ? "Makes {} copies of you for {} s (a decoy)" : d->summon_ai ? "Summons {} helpers for {} s"  // ([fin-kits] how they act: below)
                                                                                    : "Summons {} helpers for {} s: they follow you and attack what you attack", d->summon, sec1(d->summon_ms)));
        if (d->ball & 1) L.push_back(tr("Moves your ball to the point"));
        if (d->ball & 2) L.push_back(tr("Cast from your ball"));
        if (d->ball & 4) L.push_back(tr("Sends your ball onto an ally: it follows them"));
        if (d->vanish_ms)
            L.push_back(trf(d->enter ? "Goes into a unit for {} s, out within {} (recast or move click: where)" : "Vanishes for {} s, out within {} (recast or move click: where)",
                            sec1(d->vanish_ms), d->vanish_range));
        if (d->revive) L.push_back(trf(d->revive == 2 ? "Dying: you come back where you fell after {} s with {}% HP" : "Dying: you come back at your base after {} s with {}% HP",
                                       sec1(d->revive_ms), stat_icon(StatKey::Health) + std::to_string(d->revive_hp_pct)));
        if (!league_combat() && d->ground_elem)
            L.push_back(d->ground_elem_ms ? trf("Takes the element of the ground where you aim (kept {} s)", sec1(d->ground_elem_ms)) : tr("Takes the element of the ground where you aim"));
        if (d->trail_ms) L.push_back(trf("Leaves a trail behind you for {} s; each piece stays {} s", sec1(std::max(d->dur_ms, 500)), sec1(d->trail_ms)));
        // [U-614] Dota-like / Smite-like sections (worker dota): only where each is allowed
        if (d->steal && allows(Mech::SkillStealing))
            L.push_back(trf(d->steal == 1 ? "Steals the last skill the champion hit cast: yours for {}" : d->steal == 2 ? "Then press a key: you steal that skill of the champion hit (not its ultimate) for {}"
                            : d->steal == 3 ? "Then press a key: you steal that skill of the champion hit (its ultimate too) for {}"
                                            : "A champion it hits lends you its ultimate for {}",  // [U-614] steal 4 (League's Sylas-like steal)
                            d->steal_ms ? std::format("{} s", sec1(d->steal_ms)) : tr("until your next steal")) +
                        (d->steal_once ? " " + tr("(one cast)") : std::string()));
        if ((d->roll_lo || d->roll_hi) && allows(Mech::RandomRolls))
            L.push_back(trf("Random damage: {}% … {}%", d->roll_lo, std::max(d->roll_lo, d->roll_hi)) +
                        (d->roll_cc == 1 ? " " + tr("(its crowd control rolls with it)") : d->roll_cc == 2 ? " " + tr("(a weak roll holds longer)") : std::string()));
        if (d->multicast_pct && allows(Mech::Multicast))
            L.push_back(trf(d->kind == SkillKind::Passive ? "Every skill: {}% chance to be cast again (up to {} more)" : "{}% chance to be cast again (up to {} more)",
                            d->multicast_pct, d->multicast_max ? d->multicast_max : 3));
        if (d->immune_ms && allows(Mech::SpellImmunity))
            L.push_back(trf("Spell immunity {} s (magic damage, enemy debuffs, targeted skills)", sec1(d->immune_ms)) +
                        (d->immune_less_ms ? " " + trf("— {} s shorter each cast, at least {} s", sec1(d->immune_less_ms), sec1(d->immune_min_ms)) : std::string()));
        if (d->attach && allows(Mech::Attaching))
            L.push_back((d->attach == 1 ? tr("You ride inside the ally nearest the point (nobody can hit you, you can cast); cast again: off")
                                        : trf("A tether to the ally nearest the point: you follow them (it breaks beyond {}); cast again: off", d->attach_range * 2)) +
                        (d->attach_share ? " " + trf("({}% of your healing goes to them too)", d->attach_share) : std::string()));
        if (d->aura && allows(Mech::Auras)) L.push_back(trf("Aura: its stats also go to allied champions within {}", d->aura));
        if (const auto [k, add] = data::scepter_of(*d); d->ultimate && !k.empty() && allows(Mech::Scepter))  // [fin-sections] [U-657]
            L.push_back(trf(add ? "With a scepter: {} is added on a free key" : "With a scepter: it becomes {}", tr(k)));
        if (d->item_stat != StatKey::Count && allows(d->item_stat) && allows(Mech::ItemCountStats))  // [fin-sections] [U-614]
            L.push_back(trf("{}{:+g} {} for every item you carry", stat_icon(d->item_stat), d->item_stat_value / 100.0, tr(combat_stat_name(d->item_stat, kStatKeyNames[int(d->item_stat)]))));
        if (d->mana_burn && allows(Mech::ManaBurn))
            L.push_back(trf("Burns {} mana", d->mana_burn) + (d->mana_burn_pct ? " " + trf("and deals {}% of it as damage", d->mana_burn_pct) : std::string()));
        if (d->ward && d->summon && allows(Mech::Wards))
            L.push_back(stat_icon(StatIcon::TrueSight) + trf("Its summons are hidden watchers: they stand still and see {} around", d->radius > 0 ? d->radius : 1'400));
        if (d->pull_to && d->pull && !d->tether_ms)  // [U-600]
            L.push_back(d->pull_to == 1 ? trf("Pulls the target {} toward you", d->pull) : d->pull_to == 3 ? trf("Throws the target over you: it lands {} behind you", d->pull)  // [U-614]
                                        : trf("Pulls the target {} toward its middle", d->pull));
        if (d->kind == SkillKind::Transform)
            L.push_back(trf("Form: +{}% attack, +{}% ALL healing received, +{}% speed", d->buff_attack_pct, d->buff_heal_pct, cc_val));
        for (const SkillDef::Learned& l : d->learned)  // [U-468]
            if (l.key != StatKey::Count && allows(l.key))  // ([U-591])
                L.push_back(trf("While learned: {} {:.1f}%", stat_icon(l.key) + tr(combat_stat_name(l.key, kStatKeyNames[int(l.key)])), (l.base + l.per_rank * rk) / 100.0));
        if (d->free_cast) L.push_back(tr("Can be used during another cast"));
        if (d->proc_every > 1) {
            const std::string window = d->proc_window_ms > 0 ? " " + trf("(the count resets after {} s)", sec1(d->proc_window_ms)) : std::string();
            if (d->proc == kProcOnMobKill) L.push_back(trf("Works after {} minion or monster kills{}", d->proc_every, window));
            else L.push_back(d->proc == kProcOnCast ? trf("Works on every {}. cast{}", d->proc_every, window) : trf("Works on every {}. hit{}", d->proc_every, window));
        }
        if (d->empower_hits)
            L.push_back(stat_icon(StatKey::Attack) + trf("Empowers the next {} autoattacks: +{}% +{} damage{}", d->empower_hits, d->empower_pct, d->empower_dmg,
                                                         d->empower_range ? " " + trf("(+{} range)", stat_icon(StatIcon::AttackRange) + std::to_string(d->empower_range)) : std::string()) +
                        (d->empower_max > 1 ? " " + trf("(up to {} at once)", d->empower_max) : std::string()));
        if (d->aa_reset) L.push_back(tr("An autoattack comes right after it"));
        if (d->charges && d->charge_on) {
            static constexpr const char* kOn[] = {"your autoattack hits", "it hits", "any of your skills hits", "a takedown", "a last hit"};
            std::string on;
            for (int b = 0; b < 5; ++b)
                if ((d->charge_on >> b) & 1) on += (on.empty() ? "" : ", ") + tr(kOn[b]);
            L.push_back(trf("A charge comes back when: {}", on));
        }
        if (d->charge_up_ms)
            L.push_back(trf("Hold to charge up to {} s: range up to {}%, damage up to {}%{}", sec1(d->charge_up_ms), d->charge_range_pct, d->charge_dmg_pct,
                            d->charge_cc_full ? " " + tr("(its effect only when full)") : std::string()));
        if (d->upgrade_max)  // [U-614]
            L.push_back(trf("Shop upgrades: {}/{} ({} coins each: +{}% damage, -{}% cooldown)", me.upgrades[i], d->upgrade_max, d->upgrade_cost,
                            stat_icon(StatKey::SkillAmp) + std::to_string(d->upgrade_pct), stat_icon(StatKey::Haste) + std::to_string(d->upgrade_cd_pct)));
        if (d->coins_on_kill) L.push_back(trf("A kill by it gives {} more coins", d->coins_on_kill));
        if (d->gold_give) L.push_back(trf(d->gold_own ? "Gives {} of your gold to every ally it reaches" : "Gives {} gold for every champion it reaches", stat_icon(StatIcon::Gold) + std::to_string(d->gold_give)));
        if (d->xp_on_hit) L.push_back(trf("+{} XP for every enemy champion it hits", stat_icon(StatIcon::Experience) + std::to_string(d->xp_on_hit)));
        if (d->echo_pct)
            L.push_back(trf("Marks for {} s: then {}% of your damage to it in that time hits again{}", sec1(d->echo_ms), d->echo_pct, d->echo_pop ? " " + tr("(or when cast again)") : std::string()));
        if (d->true_sight) L.push_back(trf("You see invisible enemies within {} for {} s", stat_icon(StatIcon::TrueSight) + std::to_string(d->true_sight), sec1(d->true_sight_ms)));
        if (d->reveal_ms) L.push_back(stat_icon(StatIcon::TrueSight) + trf("Reveals what it hits for {} s", sec1(d->reveal_ms)));
        // [sec-vision] [U-688] stealth, camouflage, an ambush leap, ally camouflage, what true sight shows, traps, who it may be cast on
        if (d->true_sight && d->true_sight_sees && d->true_sight_sees != kSeeAll) {
            std::string what;
            for (int b = 0; b < 4; ++b)
                if ((d->true_sight_sees >> b) & 1) what += (what.empty() ? "" : ", ") + tr(kSeeNames[b]);
            L.push_back(stat_icon(StatIcon::TrueSight) + trf("Its true sight shows only: {}", what));
        }
        if (d->stealth == 1) L.push_back(d->kind == SkillKind::Passive ? trf("Invisible after {} s without acting (only true sight shows you)", sec1(d->stealth_wait_ms))
                                                                         : trf("Invisible for {} s (only true sight shows you)", sec1(d->stealth_ms > 0 ? d->stealth_ms : d->dur_ms)));
        if (d->stealth == 2) L.push_back(d->kind == SkillKind::Passive ? trf("Camouflaged after {} s without acting: enemy champions within {} see you", sec1(d->stealth_wait_ms), d->camo_r > 0 ? d->camo_r : 400)
                                                                         : trf("Camouflaged for {} s: enemy champions within {} see you", sec1(d->stealth_ms > 0 ? d->stealth_ms : d->dur_ms), d->camo_r > 0 ? d->camo_r : 400));
        if (d->stealth && d->stealth_wait_ms > 0 && d->kind != SkillKind::Passive) L.push_back(trf("Broken, it hides you again after {} s", sec1(d->stealth_wait_ms)));
        if (d->stealth_rules & kStealthKeepCasts) L.push_back(tr("Your skills do not end this stealth"));
        if (d->stealth_rules & kStealthKeepAutos) L.push_back(tr("Your autoattacks do not end this stealth"));
        if (d->stealth_rules & kStealthStill) L.push_back(tr("Walking ends it, except inside a bush"));
        if (d->stealth_rules & kStealthHurt) L.push_back(tr("Damage from champions or turrets ends it"));
        if (d->stealth_leap) L.push_back(trf("From stealth your autoattack leaps at a target up to {} farther", d->stealth_leap));
        if (d->veil) L.push_back(trf("Allies who enter it are camouflaged (enemy champions within {} see them) and {}% faster", d->camo_r > 0 ? d->camo_r : 400, d->veil_haste));
        if (d->trap_arm_ms) L.push_back(trf("Its traps are seen for {} s, then hidden", sec1(d->trap_arm_ms)));
        if (d->trap_hits) L.push_back(trf("{} champion autoattacks break a trap", d->trap_hits));
        if (d->trap_limit) L.push_back(trf("At most {} traps (the oldest goes)", d->trap_limit));
        if (d->targeted && d->target_side >= 1) L.push_back(tr(d->target_side == 1 ? "Cast on an ally" : d->target_side == 2 ? "Cast on an enemy or an ally" : "Cast on yourself"));
        if (d->targeted && d->ally_cc != StatusKind::Count && d->ally_cc_ms > 0) L.push_back(trf("On an ally: {} for {} s instead", tr(status_name(int(d->ally_cc))), sec1(d->ally_cc_ms)));
        if (!d->targeted && !d->ally && d->ally_cc != StatusKind::Count && d->ally_cc_ms > 0)  // [avl-b5]
            L.push_back(d->kind == SkillKind::Field ? trf("Allied champions in it: {} (lasts {} s after they leave)", tr(status_name(int(d->ally_cc))), sec1(d->ally_cc_ms))
                                                    : trf("Allied champions it touches: {} for {} s", tr(status_name(int(d->ally_cc))), sec1(d->ally_cc_ms)));
        if (d->empower_skills)
            L.push_back(trf("Empowers your next {} skills: +{}% damage, +{}% size", d->empower_skills, stat_icon(StatKey::SkillAmp) + std::to_string(d->empower_skill_pct),
                            stat_icon(StatKey::ModelSize) + std::to_string(d->empower_skill_size)));
        if (d->auto_mode)
            L.push_back((d->auto_mode == 1 ? tr("Switches to the next autoattack mode") : trf("Switches the autoattacks to mode {}", d->auto_mode - 1)) +
                        (d->auto_mode_ms > 0 ? " " + trf("for {} s", sec1(d->auto_mode_ms)) : std::string()));
        if (d->cd_reset_if > 0 && d->cd_reset_if <= kCdResetOnCast && d->cd_reset_if != 5) {  // [U-621] ([U-602] 5 is a condition row now)
            static constexpr const char* kWhen[] = {"", "it hits an enemy", "it hits a champion", "it kills", "it kills a champion",
                                                    "", "a champion it hit dies within {:.1f} s", "the cast completes"};
            const std::string when = d->cd_reset_if == 6 ? trf(kWhen[6], d->cd_reset_window_ms / 1000.0) : tr(kWhen[d->cd_reset_if]);
            std::string what = d->cd_reset_pct >= 100 ? tr("Cooldown reset") : trf("Cooldown {}% shorter", d->cd_reset_pct);
            if (d->cd_reset_ms > 0) what += trf(" (+{:.1f} s)", d->cd_reset_ms / 1000.0);
            if (d->cd_reset_slots) {
                std::string keys;
                for (int s = 0; s < kSkillSlots; ++s)
                    if ((d->cd_reset_slots >> s) & 1) keys += (keys.empty() ? "" : " ") + key_of_slot(s);
                what += " [" + keys + "]";
            }
            L.push_back(std::format("{} {} {}", what, tr("when"), when));
        }
        // [U-589 … U-614] League section (shown only where it works)
        if ((d->proc == 5 || d->proc == 6) && allows(Mech::Takedowns)) L.push_back(tr(d->proc == 5 ? "Works on every champion takedown of yours" : "Works on every champion kill of yours"));
        // [U-694] on-attack (as an autoattack leaves, a miss too) vs on-hit (only when it lands)
        if (d->proc == 7) L.push_back(tr(allows(Mech::OnAttack) ? "On-attack: works the moment your autoattack leaves, even if it misses" : "Works on every autoattack hit of yours"));
        if (d->proc == 7 && d->attack_bolts && allows(StatKey::AbilityPower)) L.push_back(trf("A companion fires {} bolts at what you attack: {} + {}% ability power each", d->attack_bolts, d->proc_dmg, d->ap));
        if (d->proc == 1 && d->kind == SkillKind::Passive) L.push_back(tr("On-hit: works when your autoattack lands"));
        if (d->proc && d->proc_ready_range > 0)  // [U-763]
            L.push_back(stat_icon(StatIcon::AttackRange) + trf("+{} autoattack range while it is ready", d->proc_ready_range));
        if (d->applies_on_attack && allows(Mech::OnAttack))
            L.push_back(d->on_attack_pct >= 100 ? tr("Its hits set off your on-attack effects") : trf("Its hits set off your on-attack effects at {}%", d->on_attack_pct));
        if (d->execute_pct && allows(Mech::Execution))
            L.push_back(stat_icon(StatKey::Health) + trf(d->execute_sweet ? "Executes an enemy champion left under {}% health (only in the sweet spot)" : "Executes an enemy champion left under {}% health", d->execute_pct));
        if (d->devour && allows(Mech::Devour))
            L.push_back(trf(d->devour == 1 ? "Devours the enemy nearest the point for {} s (recast: spit it out)" : d->devour == 2 ? "Takes the ally nearest the point inside you for {} s (recast: spit it out)"
                                                                                                : "Takes the unit nearest the point inside you for {} s: an ally rides safe, an enemy is swallowed (recast: spit it out)",
                            sec1(d->devour_ms > 0 ? d->devour_ms : 3'000)));
        if (d->brittle_pct && allows(Mech::Brittle))
            L.push_back(trf("What its effect holds becomes brittle: your next hit deals {}% of its max health", stat_icon(StatKey::Health) + std::to_string(d->brittle_pct)));
        if (d->borrow >= 2 && allows(Mech::BorrowedSkills))
            L.push_back(d->borrow == 2 ? trf("Aimed at a fallen enemy champion: you take its form (its look, Q W E) for {} s", sec1(d->borrow_ms > 0 ? d->borrow_ms : 10'000))
                                      : tr("Casts the last skill you cast again (not an ultimate)"));
        if (d->disguise_ms && allows(Mech::Disguise)) L.push_back(trf("Enemies see you as the ally nearest the point for {} s (a champion's hit ends it)", sec1(d->disguise_ms)));
        if (d->grant_ms && allows(Mech::BorrowedSkills)) L.push_back(trf("Picking up its thing gives you a random special skill on a free key for {} s", sec1(d->grant_ms)));
        if (d->drop_heal_pct && allows(Mech::Drain)) L.push_back(trf("Picking up its thing heals {}% of your max health", stat_icon(StatIcon::Healing) + std::to_string(d->drop_heal_pct)));
        if (d->bailout_ms && allows(Mech::Bailout))
            L.push_back(d->kind == SkillKind::Passive ? trf("Dying: you rise again with full health that drains away over {} s (a takedown saves you)", sec1(d->bailout_ms))
                                                      : tr("The ally does not die while it lasts: full health that drains away over 3 s instead (a takedown saves it)"));
        if (d->team_radius && allows(Mech::Teleports)) L.push_back(trf("Allies within {} come along", d->team_radius));
        if (d->reveal_all_ms && allows(Mech::Teleports)) L.push_back(stat_icon(StatIcon::TrueSight) + trf("Reveals every enemy champion for {} s", sec1(d->reveal_all_ms)));
        if (d->cycle_ms && allows(Mech::Cards))
            L.push_back(trf("Cards turn every {} s; recast picks the one shown: the next autoattack plays it (1 +{}% and cost back, 2 +{}% all around, 3 +{}% and its effect)",
                            sec1(d->cycle_ms), d->stages[0].dmg_pct, d->stages[1].dmg_pct, d->stages[2].dmg_pct));
        if (d->style_max && allows(Mech::Style))
            L.push_back(trf("Style: each hit with another key than the last adds a grade (up to {}, lost after {} s): +{}% move speed each", d->style_max, sec1(d->style_ms),
                            stat_icon(StatKey::MoveSpeedPct) + std::to_string(d->style_pct)));
        if (d->style_need && allows(Mech::Style)) L.push_back(tr("Only at the full style grade"));
        if (d->forge && allows(Mech::Forging)) L.push_back(tr("Forges one item of yours and of each ally around into its masterwork"));
        if (d->forge_anywhere && allows(Mech::Forging)) L.push_back(tr("You can buy items anywhere after 3 s without taking damage"));
        if (d->portal && allows(Mech::Portals)) L.push_back(trf("A portal for {} s from where you stand to the point: champions walking into it come out at its end", sec1(std::max(d->dur_ms, 1'000))));
        if (d->shroud && allows(Mech::Shroud)) L.push_back(tr("Your team inside it is invisible"));
        if (d->untargetable_ms && allows(Mech::Shroud)) L.push_back(trf("Nobody can target or hit you for {} s", sec1(d->untargetable_ms)));
        if (d->stack_key != StatKey::Count && allows(d->stack_key) && allows(Mech::Stacks))
            L.push_back(trf("Each kill by it: +{} {} for good", stat_icon(d->stack_key) + std::format("{:g}", d->stack_value / 100.0), tr(combat_stat_name(d->stack_key, kStatKeyNames[int(d->stack_key)]))));
        if (d->drain_pct && allows(Mech::Drain)) L.push_back(trf("Heals you {}% of its damage", stat_icon(StatIcon::Healing) + std::to_string(d->drain_pct)));
        if (d->heal_taken_pct && allows(Mech::Drain))
            L.push_back(trf("Heals you {}% of the damage you took in the last {} s", stat_icon(StatIcon::Healing) + std::to_string(d->heal_taken_pct), sec1(d->path_ms > 0 ? d->path_ms : 4'000)));
        if (d->seek_pct && d->seek_who && allows(Mech::Seeking))
            L.push_back(trf(d->seek_who == 1 ? "Enemy champions under {}% health are sensed by you; +{}% speed toward them" : "Ally champions under {}% health: +{}% speed toward them",
                            d->seek_pct, stat_icon(StatKey::MoveSpeedPct) + std::to_string(d->seek_haste)));
        if (d->grit_pct && allows(Mech::Grit)) L.push_back(trf("Stores {}% of the damage you take as grit (up to 25% of your max health)", d->grit_pct));
        if (d->grit_use && allows(Mech::Grit)) L.push_back(trf("Turns your grit into a shield of {}% of it", stat_icon(StatIcon::Shield) + std::to_string(d->grit_use)));
        if (d->avenge && allows(Mech::Avenge)) L.push_back(tr("Killing the champion that killed an ally (in the last 60 s) brings that ally back"));
        // [fin-kits] [U-614] marks set off by others or from a side, recasts, projectiles that split / bounce / come back, summons, evolution, pickups
        if ((d->mark_trigger || d->mark_sides) && (d->mark_pop || d->mark_pop_lvl || d->mark_pop_hp) && allows(Mech::Marks)) {
            std::string who;
            const std::uint8_t trig = d->mark_trigger ? d->mark_trigger : 4 | 8;
            for (int b = 0; b < 4; ++b)
                if ((trig >> b) & 1) who += (who.empty() ? "" : ", ") + tr(std::array{"ally autoattacks", "ally skills", "your autoattacks", "your skills"}[std::size_t(b)]);
            std::string dmg = std::format("{}", d->mark_pop);
            if (d->mark_pop_lvl) dmg = trf("{} + {} per level", dmg, d->mark_pop_lvl);
            if (d->mark_pop_hp) dmg = trf("{} + {}% of max health", dmg, std::format("{:g}", d->mark_pop_hp / 100.0));
            L.push_back(d->mark_sides ? trf("Marks {} side(s) of the unit: a hit from that side ({}) sets one off: {} damage", d->mark_sides, who, dmg)
                                      : trf("Its mark is set off by {}: {} damage", who, dmg));
            if (d->mark_pop_heal) L.push_back(trf("Set off: you heal {}% of it", stat_icon(StatIcon::Healing) + std::to_string(d->mark_pop_heal)));
        }
        if (d->pop_recast) L.push_back(tr("Cast again: what it left out there goes off now"));
        if (d->split) L.push_back(trf("Splits in two where it ends ({}° from its way), each piece {}%", d->split_deg > 0 ? d->split_deg : 90, d->split_pct));
        if (d->bounce) L.push_back(trf(d->kind == SkillKind::Bolt ? "Bounces on to {} more enemies (champions first)" : "Bounces on {} more times along its way", d->bounce));
        if (d->returns) L.push_back(tr("Comes back to you, hitting again"));
        if (d->recall_drops) L.push_back(tr("Calls your things on the ground back to you: each hits on its way"));
        if (d->summon_ai == 1) L.push_back(trf("Its summons hold their spot and strike enemies within {}", d->summon_reach > 0 ? d->summon_reach : 40));
        if (d->summon_ai == 2) L.push_back(trf("Its summons hide and wait: the first enemy within {} makes them rush there and burst", d->summon_reach > 0 ? d->summon_reach : 300));
        if (d->summon_ai == 3) L.push_back(trf("Its summons slam a line {} long toward the nearest enemy every {} s", d->summon_reach > 0 ? d->summon_reach : 600, sec1(d->summon_every_ms > 0 ? d->summon_every_ms : 3'000)));
        if (d->summon_move) L.push_back(tr("Sends your guarding summons to the point: they hit on the way"));
        // ([U-734] an evolved skill with a later evolution: that one)
        if (const SkillDef* ev = cd && i >= int(Slot::Q) && i <= int(Slot::R) ? next_evolution(*cd, std::size_t(i - int(Slot::Q)), d) : nullptr;
            ev && ev->kind != SkillKind::None && ((ev->evolve_stat != StatKey::Count && allows(ev->evolve_stat)) || ev->evolve_level) && (ev->chakra || allows(Mech::Evolution))) {
            const std::string at = ev->evolve_level ? trf("level {}", ev->evolve_level)
                                 : std::format("{} {}", tr(combat_stat_name(ev->evolve_stat, kStatKeyNames[int(ev->evolve_stat)])),
                                               ev->evolve_stat == StatKey::AttackSpeed ? std::format("+{:g}%", (ev->evolve_at - 10'000) / 100.0) : std::format("{:g}", ev->evolve_at / 100.0));
            if (ev->chakra)  // [avl-b4] [U-719] E8 a chakra opens at a level, in every rule set
                L.push_back(d == ev ? trf("Chakra open (at {})", at) : trf("Becomes {} when its chakra opens at {}", tr(ev->name), at));
            else
                L.push_back(d == ev ? trf("Evolved (at {})", at) : trf("Evolves into {} at {}", tr(ev->name), at));
        }
        if (d->pickup_ms && allows(Mech::MapPickups))
            L.push_back(trf(d->pickup_at ? "Every {} s a pickup of yours appears by your fountain (at most {}); walk over it to take it"
                                         : "Every {} s a pickup of yours appears somewhere on the map (at most {}, seen by your team); walk over it to take it",
                            sec1(d->pickup_ms), std::max<int>(1, d->pickup_max)));
        for (const std::string& ln : mix_lines(*d, cd, i)) L.push_back(ln);  // [U-640] what it combines with when skills meet
        if (cd && allows(Mech::Combos))  // [U-579] combinations with this key
            for (const ChampionDef::Combo& k : cd->combos) {
                if (k.meets() || k.skill.kind == SkillKind::None || std::ranges::find(k.keys, std::uint8_t(i)) == k.keys.end()) continue;
                std::string keys;
                for (std::uint8_t s : k.keys)
                    if (s) keys += (keys.empty() ? "" : " + ") + key_of_slot(s);
                L.push_back(trf("Combination {} ({} {:.1f} s): {}", keys, k.any_order ? tr("any order, within") : tr("in this order, within"),
                                k.window_ms / 1000.0, tr(k.skill.name)));
                if (auto desc = skill_description(k.skill); !desc.empty()) L.push_back("   " + desc);
            }
        if (d->kind == SkillKind::Dash) {  // [U-618] what the dash goes through / over
            const std::uint16_t pu = dash_passes_units(*d);
            const std::uint8_t pt = dash_passes_terrain(*d);
            L.push_back(pu == kAllCategories ? tr("Goes through all units") : pu == kMinionCategories ? tr("Goes through minions; champions and monsters stop it")
                        : pu == 0 ? tr("Every unit stops it") : tr("Goes through some units"));
            if (pt) {
                std::string over;
                for (const auto [bit, name] : {std::pair{kCollWall, "walls"}, {kCollTree, "trees"}, {kCollTerrain, "cliffs"}})
                    if (pt & bit) over += (over.empty() ? "" : ", ") + tr(name);
                L.push_back(std::format("{} {}", tr("Goes over"), over));
            }
        } else if (d->through_walls) {
            L.push_back(tr("Goes over walls"));
        }
        if (d->aa_reset) L.push_back(tr("Resets your autoattack"));
        if (d->cast_ms > 0) L.push_back(tr(move_name(d->move)));
        L.push_back(tr("hold Alt: formulas"));
    } else {  // Alt: how every number is built
        const double ep = me.ep_raw / 100.0, atk = me.attack_raw / 100.0, bon = me.bonus_attack_raw / 100.0;
        const auto visible = [](StatKey stat, std::string_view key) { return allows(stat) && list_has(GK::TooltipStats, key); };
        if (d->dmg || d->dmg_rank || has_curve(d->exact_dmg) || !scaling_text(*d).empty()) {
            std::string f = std::format("{} = {}", effect_name, d->dmg);
            if (has_curve(d->exact_dmg)) f = std::format("{} = {}",effect_name,rank_amount(d->exact_dmg,d->dmg,d->dmg_rank,rank));
            else if (d->dmg_rank) f += trf(" + {}×(rank−1) [{}]", d->dmg_rank, d->dmg_rank * (rank - 1));
            // [U-626] each ratio with its stat's icon
            if (d->ep && visible(StatKey::ElementalPower, "elemental_power")) f += std::format(" + {}% {} [{:.0f}]", d->ep, stat_icon(StatKey::ElementalPower), ep * d->ep / 100);
            if (d->ad && visible(StatKey::Attack, "attack")) f += std::format(" + {}% {} [{:.0f}]", d->ad, stat_icon(StatKey::Attack), atk * d->ad / 100);
            if (d->bonus_ad && visible(StatKey::Attack, "bonus_attack")) f += trf(" + {}% bonus {} [{:.0f}]", d->bonus_ad, stat_icon(StatKey::Attack), bon * d->bonus_ad / 100);
            if (d->ap && visible(StatKey::AbilityPower, "ability_power"))
                f += std::format(" + {}% {} [{:.0f}]", d->ap, stat_icon(StatKey::AbilityPower), me.ap / 100.0 * d->ap / 100);
            if (!sky_enabled()) f += std::format(" = {}", me.s_dmg[i]);
            L.push_back(std::move(f));
            if (sky_enabled()) L.push_back(trf("   × sky power {:.1f}%{} = {}", me.power_pct / 10.0, d->sub == SubElement::Ice || d->sub == SubElement::Steam ? " × 80% (state change)" : "", me.s_dmg[i]));
        }
        if (!d->summoner && (allows(StatKey::Haste) || allows(StatKey::ElementalHaste) || allows(StatKey::NonElementalHaste)))
            L.push_back(trf("Cooldown = {} ms{} ÷ (1 + haste) = {} ms", rank_amount(d->exact_cd,d->cd_ms,d->cd_rank,rank), "", me.cd_total_ms[i]));
        else L.push_back(std::format("{} {} ms", tr("Cooldown"), me.cd_total_ms[i]));
        if (d->cast_ms && allows(StatKey::CastSpeed)) L.push_back(trf("Cast time = {} ms ÷ (1 + cast speed {}) = {} ms", d->cast_ms, me.cast_speed / 100, me.s_cast_ms[i]));
        else if (d->cast_ms) L.push_back(trf("{} {} ms", tr("Cast time"), me.s_cast_ms[i]));
        if (sky_enabled()) {
            if (d->range) L.push_back(trf("Range = {} + items × sky size {}% = {}", d->range, me.size_pct, me.s_range[i]));
            if (d->width) L.push_back(trf("Width = {} + items × sky size {}% = {}", d->width, me.size_pct, me.s_width[i]));
            if (d->radius) L.push_back(trf("Radius = {} + items × sky size {}% = {}", d->radius, me.size_pct, me.s_radius[i]));
        } else {
            if (d->range) L.push_back(trf("range {}  ", me.s_range[i]));
            if (d->width) L.push_back(trf("width {}  ", me.s_width[i]));
            if (d->radius) L.push_back(trf("radius {}  ", me.s_radius[i]));
        }
        if (d->cost) L.push_back(trf("Cost = {}", d->cost));
        // [U-470] every rank-scaled number: base + growth × (rank − 1) = now
        for (auto [name, base, per, ms] : {std::tuple{cc_name(d->cc), d->cc_ms, d->cc_ms_rank, true}, {"CC strength", d->cc_val, d->cc_val_rank, false},
                                           {"Duration", d->dur_ms, d->dur_ms_rank, true}, {"Knock back", d->knock, d->knock_rank, false}})
            if ((base || per) && !(std::string_view(name).empty()))
                L.push_back(ms ? trf("{} = {} s{} = {} s", tr(name), sec1(base), per ? trf(" + {}×(rank−1)", sec1(per)) : "", sec1(base + per * rk))
                               : trf("{} = {}{} = {}", tr(name), base, per ? trf(" + {}×(rank−1)", per) : "", base + per * rk));
        // [U-464] what multiplies the skill's damage by its kind
        const bool martial = !d->arcane && d->sub == SubElement::Physical;
        const bool arcane_bonus = d->arcane && allows(StatKey::ArcanePower);
        const bool martial_bonus = martial && allows(StatKey::MartialPower);
        if (d->dmg && allows(StatKey::SkillAmp) && (me.skill_amp || (arcane_bonus && me.arcane_power) || (martial_bonus && me.martial_power)))
            L.push_back(trf("   × (1 + skill amp {}%{})", stat_icon(StatKey::SkillAmp) + std::to_string(me.skill_amp / 100),
                                    arcane_bonus ? trf(" + arcane {}%", stat_icon(StatKey::ArcanePower) + std::to_string(me.arcane_power / 100))
                                    : martial_bonus ? trf(" + martial {}%", stat_icon(StatKey::MartialPower) + std::to_string(me.martial_power / 100)) : ""));
        for (const SkillDef::Learned& l : d->learned)
            if (l.key != StatKey::Count && allows(l.key))
                L.push_back(trf("{} = {:.1f}%{} = {:.1f}%", stat_icon(l.key) + tr(combat_stat_name(l.key, kStatKeyNames[int(l.key)])), l.base / 100.0,
                                        l.per_rank ? trf(" + {:.1f}%×(rank−1)", l.per_rank / 100.0) : "", (l.base + l.per_rank * rk) / 100.0));
    }
    // [U-770] long lines wrap (an ultimate's text was wider than the screen: the box started left of it)
    const float max_w = std::max(120.f, std::min(560.f, view_.sw - 24));
    std::vector<std::pair<std::string, bool>> rows;  // (line, the title's)
    for (std::size_t k = 0; k < L.size(); ++k)
        if (text_w(L[k]) <= max_w) rows.emplace_back(L[k], k == 0);
        else
            for (std::string& part : wrap_lines(L[k], max_w)) rows.emplace_back(std::move(part), k == 0);
    float w = 0;
    for (const auto& row : rows) w = std::max(w, text_w(row.first));
    const float h = float(rows.size()) * 12 + 8;
    x = std::clamp(x, 4.f, std::max(4.f, view_.sw - w - 16));
    y = std::max(h + 4, y);
    y -= h;
    fill_rect(r_, x, y, w + 12, h, {8, 8, 14, 240});
    rect(r_, x, y, w + 12, h, {150, 130, 90});
    for (std::size_t k = 0; k < rows.size(); ++k) text(r_, x + 6, y + 5 + float(k) * 12, rows[k].first, rows[k].second ? Rgba{255, 220, 120} : Rgba{225, 225, 225});
}

// ------------------------------------------------------------------ bottom panel [U-166][U-169][U-170]
void GameView::draw_bottom_panel(NetClient& net, double now_s, Ui& ui) {
    const Snapshot& cur = net.cur;
    const auto& me = cur.me;
    const float W = view_.sw, H = view_.sh;
    const double since = now_s - cur.arrived;
    const net::NetUnit* mu = nullptr;
    for (const auto& u : cur.units)
        if (u.id == net.my_unit) mu = &u;
    const auto it = net.roster.find(net.my_unit);
    if (it == net.roster.end()) return;
    const int champ = it->second.champ;
    const ChampionDef& cd = champions()[std::size_t(champ)];
    const bool alt = (SDL_GetModState() & SDL_KMOD_ALT) != 0;

    // [U-289] items = 4 × 2 square icon slots (44 px), then two columns of icon buttons; on narrow screens the
    // skills move closer (pitch 56 → down to 52) so the whole panel always fits
    constexpr float kItemPitch = 44, kItemsW = 4 * kItemPitch, kButtonsW = 4 * 42 + 6;  // [U-580] four columns of buttons (the third one stood outside)
    // [fin-ui][U-646] a window too narrow for that (640 x 360 …): the compact panel. Smaller icons (skills 30, items 22), one column of stats,
    // the buttons in 3 columns × 4 rows (short labels, the key in the tooltip) — every skill, item and button stays on the screen
    // Compress only the visual columns. Input and snapshots keep their real slots.
    std::array<int, kSkillSlots> columns{};
    int drawn_slots = 0;
    for (int slot = 0; slot < kSkillSlots; ++slot) {
        const auto* skill = skill_of(net, slot);
        columns[slot] = skill && skill->kind != SkillKind::None ? drawn_slots++ : -1;
    }
    const auto column = [&](int slot) { return columns[slot]; };
    const bool compact = W - 8 < 250 + float(drawn_slots) * 52 + 12 + 4 + kItemsW + 6 + kButtonsW;
    const float lw = compact ? 124.f : 250.f, ph = compact ? 96.f : 128.f;
    const float ss = compact ? 30.f : 50.f;  // a skill slot
    const float ipx = compact ? 24.f : kItemPitch, ipy = compact ? 24.f : 41.f, isz = compact ? 22.f : 38.f;  // item slots (pitch x, pitch y, size)
    const float itemsw = compact ? 4 * ipx : kItemsW, buttonsw = compact ? 3 * 36.f : kButtonsW;
    const float sp = compact ? 32.f : std::clamp((W - 8 - 250 - 4 - kItemsW - 6 - kButtonsW - 12) / float(drawn_slots), 52.f, 56.f);
    const float skills_w = float(drawn_slots) * sp + (compact ? 8.f : 12.f);
    const float panel_w = lw + skills_w + 4 + itemsw + 6 + buttonsw;
    const float x0 = std::max(4.f, (W - panel_w) / 2), y0 = H - ph;
    fill_rect(r_, x0-2, y0-3, panel_w+4, ph+3, {6, 12, 19, 110});
    fill_rect(r_, x0, y0, panel_w, ph, hudInk);
    fill_rect(r_, x0, y0, lw-4, ph, hudSurface);
    rect(r_, x0, y0, panel_w, ph, hudEdge);
    fill_rect(r_, x0+lw, y0, skills_w-(compact ? 8.f : 12.f), 2, hudAmber);
    fill_rect(r_, x0+panel_w-buttonsw-6, y0+7, 1, ph-14, hudEdge);
    panel_x_ = x0, panel_w_ = panel_w, panel_top_ = y0;  // [U-771] (the touch layer keeps off it)
    mouse_on_hud_ = hover(ui, x0, y0 - 70, panel_w, 200) || (set_.minimap && hover(ui, mini_rect().x - 4, mini_rect().y - 8, mini_rect().w + 8, mini_rect().h + 8)) ||
                    (show_shop_ && hover(ui, shop_x_, shop_y_ - 24, std::min(W - 80, 1100.f), ItemBrowser::match_height(H) + 24));  // [U-389] the real shop rect

    // [U-776] A dragged or compact shop can cover the bottom panel. The window gets the pointer.
    const float pointer_x = ui.mx;
    if (show_shop_ && hover(ui, shop_x_, shop_y_-24, std::min(W-80, 1100.f), ItemBrowser::match_height(H)+24)) ui.mx = -1000;
    // left: icon + name + level/XP, stats beside it
    const float isl = compact ? 40.f : 72.f;  // the champion's icon
    draw_icon(champ, x0 + (compact ? 4 : 8), y0 + (compact ? 4 : 8), isl, mu && !mu->alive);
    if (mu) {
        const float badge = compact ? 17.f : 23.f, end = (compact ? 4 : 8) + isl;
        const std::string level = std::to_string(mu->level);
        const float ls = compact ? .9f : 1.18f;
        fill_rect(r_, x0 + end - badge, y0 + end - badge, badge, badge, hudInk);
        rect(r_, x0 + end - badge, y0 + end - badge, badge, badge, hudAmber);
        text(r_, x0 + end - (badge + text_w(level, ls)) / 2, y0 + end - badge/2 - 5*ls, level, hudAmber, ls);
    }
    const float xp = std::clamp(float(me.xp_this) / float(std::max<std::int64_t>(1, me.xp_next)), 0.f, 1.f);
    if (compact) {  // (the name of the player is in the score table)
        text_fit(r_, x0 + 4, y0 + 46, tr(cd.name), 42, hudIvory);
        fill_rect(r_, x0 + 4, y0 + 59, 40, 4, {30, 30, 30, 255});
        fill_rect(r_, x0 + 4, y0 + 59, 40 * xp, 4, {161, 144, 231});
        if (me.skill_points > 0) text_fit(r_, x0 + 4, y0 + 65, trf("+{} pts", me.skill_points), 42, hudAmber);
    } else {
        // [U-747] both names stay left of the stats column (a long champion name ran under the gold beside it)
        text_fit(r_, x0 + 8, y0 + 84, tr(cd.name), 78, hudIvory);
        text(r_, x0 + 8, y0 + 96, fit_text(it->second.name, 78), hudMuted);
        fill_rect(r_, x0 + 8, y0 + 110, 72, 5, {30, 30, 30, 255});
        fill_rect(r_, x0 + 8, y0 + 110, 72 * xp, 5, {161, 144, 231});
        if (me.skill_points > 0) text(r_, x0 + 8, y0 + 117, trf("+{} pts", me.skill_points), {255, 220, 120});
    }
    const float sx0 = x0 + (compact ? 50 : 90);
    // [U-238] basic stats like LoL; C = all of them; the second page = my loadout and what it did
    const float tab_x = compact ? x0 : sx0;  // (compact: left of the skills' "+" buttons)
    if (button(r_, ui, tab_x, y0 - 20, compact ? 56.f : 70.f, 18, tr("Stats"), panel_page_ == 0)) panel_page_ = 0;
    if (button(r_, ui, tab_x + (compact ? 60.f : 74.f), y0 - 20, compact ? 64.f : 80.f, 18, tr("Loadout"), panel_page_ == 1)) panel_page_ = 1;
    if (panel_page_ == 0) {
        // [U-626] like LoL: the stat's icon, then its value; hovering one shows its name
        // [U-698] which stats and in which order: the game key hud.stats (the version / mode / rules / a patch; by default the
        // sections on). The first six are always there; the rest with C, each only where it means something (as before)
        struct Cand {
            std::string text;
            std::string_view name;
            bool relevant;
        };
        std::map<std::string_view, Cand> cand;
        auto put = [&](std::string_view key, auto icon, const char* name, std::string value, bool relevant = true) {
            std::string_view label = name;
            if constexpr (std::is_same_v<decltype(icon), StatKey>) {
                if (!allows(icon)) return;
                label = combat_stat_name(icon, name);
            }
            cand[key] = {stat_icon(icon) + " " + value, label, relevant};
        };
        put("attack", StatKey::Attack, "Attack", std::format("{}", me.attack));
        put("elemental_power", StatKey::ElementalPower, "Elemental power", std::format("{}", me.ep));
        put("defence", StatKey::Defence, "Defence", std::format("{}", me.def));
        put("elemental_defence", StatKey::ElementalDefence, "Elemental defence", std::format("{}", me.edef));
        put("attack_speed", StatKey::AttackSpeed, "Attack speed", std::format("{:.2f}", me.as100x / 100.0));
        put("move_speed", StatKey::MoveSpeed, "Move speed", std::format("{}", me.move_speed));
        put("attack_range", StatIcon::AttackRange, "Attack range", std::format("{}", me.attack_range));
        put("haste", StatKey::Haste, "Haste", std::format("{}", me.haste));
        put("tenacity", StatKey::Tenacity, "Tenacity", std::format("{}%", me.tenacity));
        put("model_size", StatKey::ModelSize, "Size", std::format("{}%", me.model_size));
        put("cast_speed", StatKey::CastSpeed, "Cast speed", std::format("{}", me.cast_speed / 100));
        // [U-463][U-464] only what this champion can use: crits (champions that crit), the skill power of its kinds of skills
        put("crit_chance", StatKey::CritChance, "Crit chance", std::format("{}%", me.crit_chance / 100), me.uses & 1);
        put("crit_damage", StatKey::CritDamage, "Crit damage", std::format("{}%", me.crit_damage / 100), me.uses & 1);
        put("arcane_power", StatKey::ArcanePower, "Arcane skill damage", std::format("+{}%", me.arcane_power / 100), me.uses & 2);
        put("martial_power", StatKey::MartialPower, "Martial skill damage", std::format("+{}%", me.martial_power / 100), me.uses & 4);
        put("skill_amp", StatKey::SkillAmp, "Skill damage (all)", std::format("+{}%", me.skill_amp / 100), me.skill_amp != 0);
        put("omnivamp", StatKey::Omnivamp, "Healing from damage (all vamps)", std::format("{}%", me.vamp / 100), me.vamp != 0);
        put("heal_amp", StatKey::HealAmp, "Healing received", std::format("{:+}%", me.heal_amp / 100), me.heal_amp != 0);  // [U-481]
        put("self_heal", StatKey::SelfHeal, "Self-healing", std::format("{:+}%", me.self_heal / 100), me.self_heal != 0);  // [U-484]
        put("heal_shield_power", StatKey::HealShieldPower, "Heal and shield power", std::format("{:+}%", me.heal_shield_power / 100), me.heal_shield_power != 0);
        put("buff_power", StatKey::BuffPower, "Buff power", std::format("{:+}%", me.buff_power / 100), me.buff_power != 0);
        // [U-475] LoL: ability power / magic pen — only when this champion has AP skills or the stats
        put("ability_power", StatKey::AbilityPower, "Ability power", std::format("{}", me.ap / 100), (me.uses & 8) || me.ap);
        put("magic_pen", StatKey::MagicPen, "Magic penetration", std::format("{}|{}%", me.mpen / 100, me.mpen_pct / 100), me.mpen || me.mpen_pct);
        // [U-476] Dota: attributes, magic resistance, evasion, regen — only when present
        const bool attrs = me.str || me.agi || me.intel;
        put("strength", StatKey::Strength, "Strength", std::format("{}", me.str / 100), attrs);
        put("agility", StatKey::Agility, "Agility", std::format("{}", me.agi / 100), attrs);
        put("intelligence", StatKey::Intelligence, "Intelligence", std::format("{}", me.intel / 100), attrs);
        put("magic_resist", StatKey::MagicResist, "Magic resistance", std::format("{}%", me.mres / 100), me.mres != 0);
        put("evasion", StatKey::Evasion, "Evasion", std::format("{}%", me.eva / 100), me.eva != 0);
        put("hp_regen", StatKey::HpRegen, "Health regeneration", std::format("{:.1f}/s", me.hp_regen / 100.0), me.hp_regen != 0);  // [U-613] base + bonuses
        put("elemental_strength", StatKey::ElementalStrength, "Elemental strength", std::format("{:.2f}", me.elem_strength / 100.0), me.elem_strength != 0);  // [fin-bending] [U-314]
        // [U-764] post-mitigation damage: dealt / taken % and the flat block (only when present)
        put("post_mitigation_pct", StatKey::PostMitigationPct, "Damage dealt after mitigation", std::format("{:+}%", me.pm_dealt / 100), me.pm_dealt != 0);
        put("post_mitigation_taken_pct", StatKey::PostMitigationTakenPct, "Damage taken after mitigation", std::format("{:+}%", me.pm_taken / 100), me.pm_taken != 0);
        put("post_mitigation_block", StatKey::PostMitigationBlock, "Damage blocked from every hit (after mitigation)", std::format("{}", me.pm_block / 100), me.pm_block != 0);
        // [U-612] healing cut / regen cut / shield breaking: the % and the HP it took away this game
        put("grievous_on_hit", StatKey::GrievousOnHit, "Healing cut on hit (HP it took away)", std::format("{}% {}", me.heal_cut / 100, me.cut_total[0]), me.heal_cut || me.cut_total[0]);
        put("regen_cut_on_hit", StatKey::RegenCutOnHit, "Regeneration cut on hit (HP it took away)", std::format("{}% {}", me.regen_cut / 100, me.cut_total[1]),
            me.regen_cut || me.cut_total[1]);
        put("shield_break", StatKey::ShieldBreak, "Shield breaking (shield it took away)", std::format("{}% {}", me.shield_break / 100, me.cut_total[2]),
            me.shield_break || me.cut_total[2]);
        put("shield_break_on_hit", StatKey::ShieldBreakOnHit, "Shield breaking on hit (shield it took away)", std::format("{}% {}", me.shield_break_hit / 100, me.cut_total[3]),
            me.shield_break_hit || me.cut_total[3]);
        std::vector<std::pair<std::string, std::string_view>> stats;
        int k = 0;
        for (const std::string& key : game_key_list(GK::HudStats, champ)) {
            const auto c = cand.find(key);
            if (c == cand.end()) continue;
            if (k < 6 || (stats_open() && c->second.relevant)) stats.push_back({c->second.text, c->second.name});
            ++k;
        }
        std::string_view hovered_stat;
        const std::size_t shown = compact ? 6 : 12;  // (what fits beside the skills; the rest goes in the panel above)
        for (std::size_t k = 0; k < std::min<std::size_t>(stats.size(), shown); ++k) {
            const float pitch = compact ? 13.f : 16.f;
            const float tx = sx0 + float(k / 6) * 78, ty = y0 + (compact ? 5.f : 10.f) + float(k % 6) * pitch;
            if (hover(ui, tx, ty - 2, compact ? 69.f : 76.f, pitch)) {
                hovered_stat = stats[k].second;
                fill_rect(r_, tx-2, ty-2, compact ? 69.f : 76.f, pitch, {38, 65, 77});
            }
            text_fit(r_, tx, ty, stats[k].first, compact ? 68.f : 74.f, hudIvory, compact ? 1.f : 1.08f);
        }
        if (stats.size() > shown) {  // [U-476] more stats than fit beside the skills: a panel above the bar
            const std::size_t more = stats.size() - shown, cols = (more + 5) / 6;
            const float px = sx0, py = y0 - 28 - 6 * 12;
            fill_rect(r_, px - 4, py - 4, float(cols) * 92 + 6, 6 * 12 + 8, {8, 8, 14, 225});
            for (std::size_t k = 0; k < more; ++k) {
                const float tx = px + float(k / 6) * 92, ty = py + float(k % 6) * 12;
                text_fit(r_, tx, ty, stats[shown + k].first, 88, hudIvory);
                if (hover(ui, tx, ty - 2, 90, 12)) hovered_stat = stats[shown + k].second;
            }
        }
        if (!hovered_stat.empty()) {  // [U-626] the name of the stat under the mouse
            const TipLayer on_top(*this);  // [U-747]
            hud_hint(r_, W, ui.mx+12, ui.my-26, tr(hovered_stat), hudIvory);
        }
        if (!stats_open() && !compact) {
            const char* key = SDL_GetScancodeName(set_.keys[std::size_t(Action::ExpandStats)]);
            text_fit(r_, sx0+74, y0+10, trf("{} · All stats", key), 78, hudMuted);
        }
    } else {
        const auto lo = visible_loadout(me.loadout);
        float ly = y0 + 8;
        auto put = [&](const std::string& t2, Rgba c) {
            text_fit(r_, sx0, ly, t2, x0 + lw - sx0 - 6, c, compact ? .8f : 1.f);  // [U-747] (never under the skills)
            ly += compact ? 9.f : 12.f;
        };
        if (lo.keystone >= 0) {
            const KeystoneDef& k = keystones()[std::size_t(lo.keystone)];
            put(tr(k.name), {255, 230, 150});
            put(std::format("{} {}", me.keystone_impact, tr(k.impact)), {200, 230, 200});
        } else if (loadout_part_on(LoadoutPart::Keystone)) {
            put(tr("no keystone"), {150, 150, 160});
        }
        if (lo.tree >= 0) {
            put(tr(spec_trees()[std::size_t(lo.tree)].name), {220, 220, 230});
            for (std::size_t t = 0; t < 3; ++t)
                if (lo.nodes[t] >= 0) put("  " + tr(spec_trees()[std::size_t(lo.tree)].tiers[t][std::size_t(lo.nodes[t])].name), {190, 190, 205});
        }
        if (lo.league.era || classic_loadout_only()) {
            const auto stats = loadout_stat_lines(lo);
            if (stats.empty()) put(tr("No stat bonuses"), hudMuted);
            for (const auto& line : stats)
                if (ly < y0 + 108) put(line, hudIvory);
        }
        for (std::size_t r2 = 0; r2 < 3; ++r2)
            if (lo.runes[r2] >= 0 && ly < y0 + 118) put(tr(shards()[r2][std::size_t(lo.runes[r2])].name), {190, 190, 205});
    }
    // [U-747] the stance under the stats (on the Loadout page its lines fill that place); the gold went over the items (below)
    if (cd.stance && (compact || panel_page_ == 0))
        text(r_, compact ? x0 + 4 : sx0, compact ? y0 + 85 : y0 + 108, me.stance_b ? tr("stance: knives") : tr("stance: fists"), {200, 200, 220});
    if (cd.p.duelist_era && cd.p.duelist_era < 813 && me.rank[int(Slot::W)] && (compact || panel_page_ == 0))
        text_fit(r_, compact ? x0 + 4 : sx0, compact ? y0 + 85 : y0 + 108, me.stance_b ? tr("Damage stance") : tr("Healing stance"),
                 lw - 10, me.stance_b ? Rgba{245, 145, 128} : Rgba{132, 228, 185});

    // middle: skills, then HP + resource UNDER the skills [U-170]
    const float kx = x0 + lw, ky = y0 + (compact ? 6.f : 10.f);
    int hover_slot = -1;
    bool hover_plus = false;
    for (int i = 0; i < kSkillSlots; ++i) {  // P Q W E R T Y | G H (the specials a little apart)
        if (column(i) < 0) continue;
        const float sx = kx + float(column(i)) * sp + (i >= int(Slot::F) ? (compact ? 8.f : 12.f) : 0.f), sy = ky;
        const SkillDef* d = skill_of(net, i);
        const bool learned = i == 0 || me.rank[i] > 0;
        const std::int64_t cd_left = std::max<std::int64_t>(0, me.cd_left_ms[i] - std::int64_t(since * 1000));
        fill_rect(r_, sx, sy, ss, ss, learned ? Rgba{48, 48, 66, 255} : Rgba{22, 22, 28, 255});
        if (d) {
            if (SDL_Texture* ic = res_.skill_icon(*d)) {  // [U-257] the ComfyUI icon
                const SDL_FRect dst{sx + 1, sy + 1, ss - 2, ss - 2};
                SDL_SetTextureColorMod(ic, learned ? 255 : 90, learned ? 255 : 90, learned ? 255 : 90);
                SDL_RenderTexture(r_, ic, nullptr, &dst);
                SDL_SetTextureColorMod(ic, 255, 255, 255);
            } else {
                const Rgba ec = hex(element_colour(base_element(d->sub)));
                fill_circle(r_, sx + ss / 2, sy + ss / 2, ss * 0.32f, with_alpha(ec, learned ? 200 : 60), 16);
                text(r_, sx + ss / 2 - text_w(utf8_cut(tr(d->name), 5)) / 2, sy + ss / 2 - 4, utf8_cut(tr(d->name), 5), learned ? Rgba{255, 255, 255} : Rgba{110, 110, 110});
            }
        }
        if (cd_left > 0 && learned && me.cd_total_ms[i] > 0) {  // [U-444] a clockwise sweep + the exact time
            const float f = std::min(1.f, float(cd_left) / float(std::max<std::int64_t>(me.cd_total_ms[i], cd_left)));
            cooldown_sweep(r_, sx, sy, ss, f, {0, 0, 0, 185});
            const std::string ts = cd_left < 1'000 ? std::format("{:.1f}", cd_left / 1000.0) : std::format("{}", (cd_left + 999) / 1000);
            const float ts_sc = compact ? 1.2f : 1.6f, ts_y = sy + ss / 2 - (compact ? 6.f : 7.f);
            text(r_, sx + ss / 2 + 1 - text_w(ts, ts_sc) / 2, ts_y + 1, ts, {0, 0, 0}, ts_sc);  // (a shadow)
            text(r_, sx + ss / 2 - text_w(ts, ts_sc) / 2, ts_y, ts, {255, 255, 255}, ts_sc);
            cd_was_[std::size_t(i)] = true;
        } else if (cd_was_[std::size_t(i)]) {  // just became ready: a short bright flash
            cd_was_[std::size_t(i)] = false;
            cd_ready_t_[std::size_t(i)] = last_frame_;
        }
        if (const double fl = last_frame_ - cd_ready_t_[std::size_t(i)]; fl >= 0 && fl < 0.35)
            fill_rect(r_, sx, sy, ss, ss, {255, 255, 230, std::uint8_t(160 * (1 - fl / 0.35))});
        if (me.stolen_ms > 0 && (me.stolen_slot & 0x7f) == i)  // ([avl-b2] [U-719] E2 bit 128: its bending was taken)
            text(r_, sx + 2, sy + ss - 12, me.stolen_slot & 0x80 ? tr(compact ? "LO" : "LOST") : tr(compact ? "ST" : "STOLEN"), {255, 80, 255});
        if (me.recast[i] > 0 && d && d->casts > 1) {  // [U-458] a multicast: which cast is next + how long it stays open
            const std::int64_t wl = std::max<std::int64_t>(0, me.recast_left_ms[i] - std::int64_t(since * 1000));
            for (int k = 0; k < std::min(d->casts, 6); ++k) {  // one pip per cast: done = dim, next = bright, later = outline
                const float px = sx + ss / 2 - float(std::min(d->casts, 6) - 1) * 4.f + float(k) * 8.f, py = sy - 6;
                if (k < me.recast[i]) fill_circle(r_, px, py, 3, {120, 110, 60, 255}, 8);
                else if (k == me.recast[i]) fill_circle(r_, px, py, 3.5f, {255, 240, 120, 255}, 8);
                else ring_arc(r_, px, py, 3, 1.f, {200, 200, 160, 200}, 1);
            }
            if (wl > 0 && me.recast_total_ms[i] > 0) {
                ring_arc(r_, sx + ss / 2, sy + ss / 2, ss / 2 + 2, float(wl) / float(me.recast_total_ms[i]), {255, 225, 90, 255}, 3);  // the window running out
                const std::string ns = std::format("{}", me.recast[i] + 1);  // the number of the NEXT cast, big
                text(r_, sx + ss / 2 + 1 - text_w(ns, 1.6f) / 2, sy + ss / 2 - 9, ns, {0, 0, 0}, 1.6f);
                text(r_, sx + ss / 2 - text_w(ns, 1.6f) / 2, sy + ss / 2 - 10, ns, {255, 240, 120}, 1.6f);
                const std::string ws = std::format("{:.1f}s", wl / 1000.0);  // seconds before it goes on cooldown
                text(r_, sx + ss / 2 - text_w(ws) / 2, sy + ss / 2 + 8, ws, wl < 1'000 ? Rgba{255, 120, 90} : Rgba{255, 240, 180});
            }
        }
        if (me.charges[i] != 255) {  // [U-433][U-444] charges ready + a ring filling up to the next charge
            const float cxp = sx + ss - 9, cyp = sy + ss - 10;
            fill_circle(r_, cxp, cyp, 9, {20, 20, 30, 235}, 16);
            if (me.charge_total_ms[i] > 0 && me.charge_left_ms[i] > 0)
                ring_arc(r_, cxp, cyp, 9, 1.f - float(me.charge_left_ms[i]) / float(me.charge_total_ms[i]), {140, 230, 255, 255}, 2);
            const std::string cs = std::format("{}", me.charges[i]);
            text(r_, cxp - text_w(cs) / 2, cyp - 4, cs, me.charges[i] > 0 ? Rgba{140, 230, 255} : Rgba{150, 150, 150});
            if (me.charges[i] == 0 && me.charge_total_ms[i] == 0) fill_rect(r_, sx, sy, ss, ss, {0, 0, 0, 150});  // [U-614] waits for a charge by a hit / takedown
        }
        if (i == int(Slot::P) && d && (d->innate != Innate::None || d->disguise_ms)) {
            const auto label = innate_label(me, *d);
            if (!label.badge.empty()) {
                fill_rect(r_, sx+1, sy+ss-13, ss-2, 12, {9,16,24,237});
                text_fit(r_, sx+2, sy+ss-12, label.badge, ss-4, {159,235,215}, .85f);
            }
            if ((innate_action(d->innate) || d->disguise_ms) && !cd_left)
                fill_rect(r_, sx+ss-9, sy+2, 6, 3, {242,192,87});
        }
        if ((i == int(Slot::Q) || i == int(Slot::W) || i == int(Slot::E)) &&
            me.innate_kind == std::uint8_t(Innate::Arsenal)) {
            const int gun = i == int(Slot::Q) ? net::innate_value(me.innate_value) >> 8 :
                            i == int(Slot::W) ? net::innate_value(me.innate_extra) >> 8 :
                                               net::innate_value(me.innate_info) & 7;
            constexpr const char* names[]{"Rifle", "Siphon", "Gravity", "Flame", "Disc"};
            constexpr Rgba ink[]{{156,226,228},{252,156,163},{204,161,255},{255,177,106},{167,201,255}};
            if (gun >= 0 && gun < 5) {
                fill_rect(r_, sx+1, sy+ss-15, ss-2, 11, {9,16,24,237});
                text_fit(r_, sx+2, sy+ss-14, tr(names[gun]), ss-4, ink[gun], .78f);
            }
        }
        if (i == int(Slot::Q) && me.blade_edge) {
            const auto edge = Unit::Edge(me.blade_edge);
            const Rgba ink = edge == Unit::Edge::Brush ? Rgba{101,233,145} :
                             edge == Unit::Edge::River ? Rgba{111,213,255} : Rgba{255,164,92};
            const auto label = tr(edge == Unit::Edge::Brush ? "Brush" : edge == Unit::Edge::River ? "River" : "Wall");
            rect(r_, sx, sy, ss, ss, ink);
            fill_rect(r_, sx+1, sy+ss-13, ss-2, 12, {9,16,24,237});
            text_fit(r_, sx+2, sy+ss-12, label, ss-4, ink, .85f);
        }
        if (d && me.s_cost[i] > 0 && me.res < me.s_cost[i] * 100 && cd.resource != ResourceKind::Rage)  // no resource
            fill_rect(r_, sx, sy, ss, ss, cd.resource == ResourceKind::Fuel ? Rgba{140, 30, 30, 90} : Rgba{20, 40, 140, 90});  // fuel: HP pays
        rect(r_, sx, sy, ss, ss, pending_ == i ? Rgba{255, 255, 255} : Rgba{95, 95, 125});
        if (ui.clicked && hover(ui, sx, sy, ss, ss) && d) {  // [U-408] click the icon = press its key (aim with the next click)
            ui.clicked = false;
            cast_key(net, i, true);
        }
        text_fit(r_, sx + 2, sy + 2, key_of_slot(i), ss - 4, {255, 220, 120});
        const int ranks = me.innate_kind == std::uint8_t(Innate::Arsenal) && !me.lent[i]
            ? Arsenal::paid_ranks(Slot(i), me.rank[i]) : me.rank[i];
        for (int p = 0; p < std::min(ranks, 6) && i > 0; ++p)
            fill_rect(r_, sx + 3 + float(p) * (compact ? 4.f : 7.f), sy + ss - 4, compact ? 3.f : 5.f, 3, {255, 210, 90});
        // [U-297][U-301] a "+" for every rankable skill (Q … Y, the ultimate too); a blocked one is grey and only says why
        if (me.skill_points > 0 && i >= int(Slot::Q) && i <= int(Slot::Y)) {
            const SkillDef* sd = skill_of(net, i);
            if (sd && skill_rankable(*sd)) {
                const bool can = mu && me.rank[i] < skill_max_rank(*sd, mu->level);  // [U-291] the skill's own rule
                const float plx = sx + ss / 2 - 8;
                if (hover(ui, plx, sy - 17, 16, 15)) hover_slot = i, hover_plus = true;
                if (button(r_, ui, plx, sy - 17, 16, 15, "+", false, can)) net.send_cmd({.kind = CmdKind::LevelUp, .slot = std::uint8_t(i)});
                else if (!can && ui.clicked && hover(ui, plx, sy - 17, 16, 15)) {
                    ui.clicked = false;
                    hint(std::format("{}: {}", tr(sd->name), tr("cannot level up now — pick another skill")));
                }
            }
        }
        if (hover(ui, sx, sy, ss, ss) && d) hover_slot = i;
    }
    if (mu) {  // HP + resource under the skills
        const float bw = skills_w - (compact ? 8.f : 12.f), bx = kx;
        const float hpy = ky + ss + 8, hph = compact ? 14.f : 18.f, rsy = hpy + hph + 4, rsh = compact ? 12.f : 14.f;
        draw_health_bar(bx, hpy, bw, hph, mu->hp / 100, mu->hp_max / 100, mu->shield, mu->shield_sub, {48, 172, 112}, true);
        const std::string hp_t = mu->shield > 0 ? std::format("{} / {}  (+{})", mu->hp / 100, mu->hp_max / 100, mu->shield)
                                                : std::format("{} / {}", mu->hp / 100, mu->hp_max / 100);
        const float hs = compact ? 1.f : 1.12f, hw = text_w(hp_t, hs);
        fill_rect(r_, bx+(bw-hw)/2-5, hpy, hw+10, hph, {8, 41, 36, 124});
        text(r_, bx+(bw-hw)/2, hpy + (hph-10*hs)/2, hp_t, {255, 255, 255}, hs);
        if (me.res_max > 0 && cd.resource != ResourceKind::None) {
            fill_rect(r_, bx - 1, rsy, bw + 2, rsh, {0, 0, 0, 230});
            const Rgba rc = resource_colour(std::uint8_t(cd.resource), SDL_GetTicks());  // [U-268] calm flame / chaotic rage
            fill_rect(r_, bx, rsy + 1, bw * std::clamp(float(me.res) / float(me.res_max), 0.f, 1.f), rsh - 2, rc);
            const std::string rt = std::format("{} / {}{}", me.res / 100, me.res_max / 100,
                                               cd.resource == ResourceKind::Fuel && sky_enabled() && unlimited_fuel(map_sky(net.start_ms + cur.now_ms)) ? tr("  comet: unlimited") : "");
            const auto shown = fit_text(rt, bw-8);
            text(r_, bx + (bw-text_w(shown))/2, rsy + (rsh-10)/2, shown, hudIvory);
        }
    }
    // above the skills: cast / channel bar (small) and buffs [U-167][U-169]
    const float above = y0 - 8;
    if ((me.cast_left_ms > 0 && me.cast_total_ms > 0) || me.channel_left_ms > 0) {
        const bool chan = me.channel_left_ms > 0;
        const std::int64_t left = std::max<std::int64_t>(0, (chan ? me.channel_left_ms : me.cast_left_ms) - std::int64_t(since * 1000));
        const float total = chan ? (left > 4'000 ? 8'000.f : 4'000.f) : float(me.cast_total_ms);
        const float bw = 180, bx = kx + (skills_w - 12) / 2 - bw / 2, by = above - 14;
        fill_rect(r_, bx - 1, by - 1, bw + 2, 9, {0, 0, 0, 220});
        fill_rect(r_, bx, by, bw * (1 - float(left) / total), 7, chan ? Rgba{140, 190, 255} : Rgba{255, 220, 120});
        text(r_, bx + bw + 6, by - 1, chan ? trf("Channeling · {} s", sec1(left)) : trf("Casting · {} s", sec1(left)), {220, 220, 230});
    }
    draw_buffs(net, kx, above - 50, since);
    if (me.wind_sense_ms > 0) text(r_, kx + 300, above - 44, trf("Wind Sense · {} s", sec1(me.wind_sense_ms)), {240, 250, 255});
    if (me.no_cd) text(r_, kx + 300, above - 30, tr("No cooldowns"), {255, 120, 120});

    // right: items (key on the slot), icon buttons (key only on the icon) [U-169]
    const float ix = kx + skills_w + 4;
    {  // [U-747] my gold on a plate over the items (like LoL): beside the stats it covered the loadout's rune lines and long champion names
        const std::string g = stat_icon(StatIcon::Gold) + " " + std::to_string(me.gold);
        const float gs = compact ? 1.f : 1.4f, gw = text_w(g, gs) + 12, gh = compact ? 14.f : 20.f, gx = ix + itemsw - gw, gy = y0 - gh - 2;
        // [U-745] League: the gold lights up where I can buy, and a click on it opens the shop
        const bool lit = (me.shop_at & (kShopAtMain | kShopAtDead | kShopAtSecret | kShopAtSide | kShopAtAnywhere | kShopAtForge)) && !(me.shop_at & kShopAtClosed);
        fill_rect(r_, gx, gy, gw, gh, lit ? Rgba{67, 53, 33, 248} : hudInk);
        rect(r_, gx, gy, gw, gh, lit ? hudAmber : hudEdge);
        text(r_, gx + 6, gy + (gh - 9 * gs) / 2, g, hudAmber, gs);
        if (ui.clicked && hover(ui, gx, gy, gw, gh)) show_shop_ = !show_shop_, ui.clicked = false;
        Bag bag{};
        for (int i = 0; i < kItemSlots; ++i) bag[std::size_t(i)] = me.items[i];
        shop_.features = net.features;
        shop_.ruleset = net.ruleset;
        shop_.classic = classic_rules(net.ruleset);
        shop_.step_queue(bag);
        if (const int q = shop_.queued; q >= 0) {  // [U-745] League's Item Queue beside the gold: what it still costs fills its bar (bright: I can pay)
            const ItemDef& qd = kItems[std::size_t(q)];
            const int left = dota_item_price(qd, plan_buy(bag, q).price), full = std::max(1, dota_item_price(qd, qd.cost));
            const float qs = compact ? 22.f : 30.f, qx = gx - qs - 6, qy = gy + gh - qs;
            fill_rect(r_, qx - 1, qy - 1, qs + 2, qs + 2, {10, 10, 18, 225});
            draw_item_icon(r_, q, qx, qy, qs);
            const int available_gold = me.gold + inspiration::credit(it->second.loadout.league, cur.now_ms);
            const float k = std::clamp(float(available_gold + full - left) / float(full), 0.f, 1.f);
            const bool can_pay = available_gold >= left;
            fill_rect(r_, qx, qy + qs - 4, qs, 4, {0, 0, 0, 200});
            fill_rect(r_, qx, qy + qs - 4, qs * k, 4, can_pay ? Rgba{255, 230, 90, 255} : Rgba{90, 160, 255, 255});
            rect(r_, qx - 1, qy - 1, qs + 2, qs + 2, can_pay ? Rgba{255, 230, 90} : Rgba{90, 160, 255});
            if (hover(ui, qx, qy, qs, qs)) {
                mouse_on_hud_ = true;
                if (ui.clicked) show_shop_ = true, shop_.selected = shop_.tree_root = q, ui.clicked = false;  // (League: a click opens it there)
                if (ui.rclicked) shop_.queued = -1, ui.rclicked = false;                                         // (a right-click drops it)
                const TipLayer on_top(*this);
                const std::string t = trf("Queued: {} ({} gold to go)", tr(qd.name), std::max(0, left - available_gold));
                hud_hint(r_, W, qx, qy-26, t, hudAmber);
            }
        }
    }
    const auto owner_page=net.roster.find(net.my_unit);
    const bool predator=owner_page!=net.roster.end() && owner_page->second.loadout.league.era==2 &&
                        rune_page::has(owner_page->second.loadout.league,8124);
    for (int i = 0; i < kItemSlots; ++i) {
        // [U-322] a 3 × 3 box (slot 0 = special, key 1 … slot 8, key 9) and the boots slot left of its bottom row
        const bool boots = i == kBootsSlot, role = i == kRoleSlot;
        // [sec-roles] [U-687] the League role quest slot: above the boots, only once a finished path trial opens it (a click uses its item)
        if (role && !me.role_slot && me.items[i] < 0) continue;
        const float sx = boots || role ? ix : ix + ipx + float(i % 3) * ipx;
        const float sy = boots ? y0 + 6 + 2 * ipy : role ? y0 + 6 + ipy : y0 + 6 + float(i / 3) * ipy;
        fill_rect(r_, sx, sy, isz, isz, boots ? Rgba{27, 47, 49} : i == kSpecialSlot ? Rgba{46, 41, 33} : hudSurface);
        rect(r_, sx, sy, isz, isz, i == kSpecialSlot ? hudAmber : role ? Rgba{120, 170, 230} : hudEdge);
        if (role && me.items[i] < 0 && !compact) text_fit(r_, sx + 3, sy + 14, tr("role"), isz-6, hudMuted);
        if (innate_controls::virtual_trinket(me, i)) {
            // Mouse and touch both arm P. The next world click or tap chooses the destination.
            constexpr int p = int(Slot::P);
            const auto* passive = skill_of(net, p);
            if (!passive || passive->innate != Innate::Effigy) continue;
            if (SDL_Texture* icon = res_.skill_icon(*passive)) {
                const SDL_FRect dst{sx + 1, sy + 1, isz - 2, isz - 2};
                SDL_RenderTexture(r_, icon, nullptr, &dst);
            } else {
                text(r_, sx + (isz - text_w("P")) / 2, sy + isz / 2 - 5, "P", hudMint);
            }
            const auto left = me.cd_left_ms[p] - std::int64_t(since * 1000);
            if (left > 0) {
                fill_rect(r_, sx + 1, sy + 1, isz - 2, isz - 2, {0, 0, 0, 150});
                text_fit(r_, sx + 2, sy + isz / 2 - 5, std::format("{}s", (left + 999) / 1000), isz - 4, hudAmber);
            }
            text(r_, sx + 2, sy + 2, std::format("{}", i + 1), hudAmber);
            if (pending_ == p) rect(r_, sx, sy, isz, isz, hudIvory);
            if (hover(ui, sx, sy, isz, isz)) {
                hud_hint(r_, W, sx, sy - 25, innate_label(me, *passive).prompt, hudAmber);
                if (!show_shop_ && ui.clicked) ui.clicked = false, cast_key(net, p, true);
            }
            continue;
        }
        if (me.items[i] >= 0 && !held_item_visible(me.items[i])) continue;
        const bool boot_active = boots && me.items[i] >= 0 && (predator || kItems[std::size_t(me.items[i])].active != ItemActive::None);
        if ((role || (boot_active && !show_shop_)) && me.items[i] >= 0 && ui.clicked && hover(ui, sx, sy, isz, isz))
            if (mu) ui.clicked = false, net.send_cmd({.kind = CmdKind::UseItem, .slot = std::uint8_t(i), .x = mu->x, .y = mu->y});
        if (!boots && !role) text(r_, sx + 2, sy + 2, std::format("{}", i + 1), {150, 150, 170});
        else if (boots && me.items[i] < 0 && !compact) text_fit(r_, sx + 3, sy + 14, tr("boots"), isz-6, hudMuted);
        if (me.items[i] >= 0) {
            const ItemDef& d = kItems[std::size_t(me.items[i])];
            draw_item_icon(r_, me.items[i], sx + 1, sy + 1, isz - 2);  // [U-257] the item picture
            if ((d.active != ItemActive::None || (boots && predator)) && me.item_cd_ms[i] > 0) {
                fill_rect(r_, sx + 1, sy + 1, isz - 2, isz - 2, {0, 0, 0, 150});
                text(r_, sx + (compact ? 2 : 6), sy + isz / 2 - 5, std::format("{}s", me.item_cd_ms[i] / 1000), {255, 220, 120});
            }
            // [U-657] its charges (bottom right), switched on / a kept rune (a green dot)
            if (d.charges || d.passive == ItemPassive::WandCharges || d.passive == ItemPassive::KillCharges || d.passive == ItemPassive::BarrierCharges) {
                const std::string ch = std::format("{}", me.item_charges[i]);
                text(r_, sx + isz - 2 - text_w(ch), sy + isz - 12, ch, {255, 255, 255});
            }
            if (me.item_state[i]) fill_rect(r_, sx + 3, sy + isz - 7, 5, 5, {120, 255, 120, 255});
            // [sec-vision] [U-688] a trinket: the next charge (none left: dark, its seconds; else a thin bar); my wards of its kind on the map / at most
            if (d.recharge_ms > 0 && me.item_recharge_ms[i] > 0) {
                const float q = 1.f - std::clamp(float(me.item_recharge_ms[i]) / float(std::max(d.recharge_ms, d.recharge_lv18_ms)), 0.f, 1.f);
                if (me.item_charges[i] == 0) {
                    fill_rect(r_, sx + 1, sy + 1, isz - 2, isz - 2, {0, 0, 0, 150});
                    text(r_, sx + (compact ? 2 : 6), sy + isz / 2 - 5, std::format("{}s", (me.item_recharge_ms[i] + 999) / 1000), {255, 220, 120});
                }
                fill_rect(r_, sx + 2, sy + isz - 4, (isz - 4) * q, 2, {255, 210, 110, 230});
            }
            if (const WardDef* wd = ward_def_of(d.ward); wd && wd->group >= 1 && wd->group <= 2 && me.wards_cap[wd->group - 1]) {
                const std::string wc = std::format("{}/{}", me.wards_out[wd->group - 1], me.wards_cap[wd->group - 1]);
                text(r_, sx + isz - 2 - text_w(wc), sy + 2, wc, me.wards_out[wd->group - 1] >= me.wards_cap[wd->group - 1] ? Rgba{255, 170, 90} : Rgba{200, 230, 255});
            }
            if (i >= me.backpack_from && i < kBootsSlot) {  // [sec-dota] [U-692] the backpack: it gives nothing until taken out
                fill_rect(r_, sx + 1, sy + 1, isz - 2, isz - 2, {0, 0, 0, 140});
                text(r_, sx + 2, sy + isz - 12, tr("bag"), {200, 190, 150});
            } else if (me.bag_ready_ms[i] > 0) {  // … just taken out: it waits
                fill_rect(r_, sx + 1, sy + 1, isz - 2, isz - 2, {40, 20, 0, 140});
                text(r_, sx + (compact ? 2 : 6), sy + isz / 2 - 5, std::format("{}s", (me.bag_ready_ms[i] + 999) / 1000), {255, 180, 90});
            }
            if (touch_on() && !show_shop_ && d.active != ItemActive::None && i < 9 && hover(ui, sx, sy, isz, isz) && ui.clicked)  // [U-771] touch: a tap uses it
                touch_item(net, i), ui.clicked = false;
            if (hover(ui, sx, sy, isz, isz) && ui.clicked && (SDL_GetModState() & SDL_KMOD_CTRL) && me.backpack_from < kBootsSlot) {
                // [sec-dota] Ctrl + click: into the backpack / out of it (the first free place there, else its first slot)
                const bool in_bag = i >= me.backpack_from && i < kBootsSlot;
                int to = -1;
                for (int k = in_bag ? 1 : me.backpack_from; k < (in_bag ? me.backpack_from : kBootsSlot) && to < 0; ++k)
                    if (me.items[k] < 0) to = k;
                if (to < 0) to = in_bag ? 1 : me.backpack_from;
                net.send_cmd({.kind = CmdKind::MoveItem, .slot = std::uint8_t(i), .x = to});
                ui.clicked = false;
            }
            if (show_shop_ && hover(ui, sx, sy, isz, isz)) {  // [U-745] League, the shop open: a click shows it in the shop, a right-click sells it
                if (ui.clicked) shop_.selected = shop_.tree_root = me.items[i], shop_.bag_sel = i, ui.clicked = false;
                if (ui.rclicked) {
                    ui.rclicked = false;
                    if (me.sell_gold[i] >= 0) net.send_cmd({.kind = CmdKind::Sell, .slot = std::uint8_t(i)});
                }
            }
            if (hover(ui, sx, sy, isz, isz)) {
                const TipLayer on_top(*this);  // [U-747]
                // [U-209] what this item's effect did this game
                std::string impact;
                if (me.item_impact[i] > 0) {
                    if (d.resist_fire || d.resist_water || d.resist_air || d.resist_earth) impact = std::format(" — {} {}", tr("prevented"), me.item_impact[i]);
                    else if (d.active == ItemActive::SpiritFlask) impact = std::format(" — {} {} HP", tr("healed"), me.item_impact[i]);
                    else if (d.active != ItemActive::None) impact = std::format(" — {} {}×", tr("used"), me.item_impact[i]);
                    else if (item_more(d, StatKey::ShieldBreak) || item_more(d, StatKey::ShieldBreakOnHit)) impact = std::format(" — {} {}", tr("shields broken"), me.item_impact[i]);  // [U-612]
                    else if (item_more(d, StatKey::RegenCutOnHit)) impact = std::format(" — {} {}", tr("regen cut"), me.item_impact[i]);
                    else if (d.grievous_on_hit || item_more(d, StatKey::GrievousOnHit)) impact = std::format(" — {} {}", tr("healing cut"), me.item_impact[i]);
                }
                if (i < kBootsSlot && dota_shareable(d)) {  // [U-692]
                    const auto hint = tr("Alt + item key over a nearby ally gives them one charge.");
                    hud_hint(r_, W, sx, sy-49, hint, hudIvory);
                }
                const std::string t = std::format("{} ({} g){}{}", tr(d.name), shop_price(me.items[i]),
                                                  boots && predator ? tr(" — click to channel Predator") :
                                                  d.active != ItemActive::None ? std::format(" — {} {}", tr("active, key"), i + 1) : "", impact);
                hud_hint(r_, W, sx, sy-25, t, hudAmber);
            }
        }
    }
    auto key_name = [&](Action a) { return std::string(SDL_GetScancodeName(set_.keys[std::size_t(a)])); };
    const float bx = ix + itemsw + 6;  // the buttons, never on the item slots
    // [fin-ui][U-646] (col, row) of a button: 4 columns × 3 rows; the compact panel packs the same order into 3 columns × 4 rows
    auto bpos = [&](int col, int row) {
        if (!compact) return std::pair{bx + float(col) * 42, y0 + 6 + float(row) * 40};
        const int n = col * 3 + row;
        return std::pair{bx + float(n % 3) * 36, y0 + 4 + float(n / 3) * 22};
    };
    const float bw_ = compact ? 34.f : 38.f, bh_ = compact ? 20.f : 38.f;
    // (the compact buttons are 34 × 20 with a short label: the state is the colour; the key is in the tooltip)
    auto btn = [&](int col, int row, std::string_view label, std::string_view short_label, std::string_view key, bool active) {
        const auto [x, y] = bpos(col, row);
        return compact ? icon_button(ui, x, y, bw_, short_label, key, active, bh_) : icon_button(ui, x, y, bw_, label, key, active);
    };
    if (btn(0, 0, "SHOP", "SHOP", key_name(Action::Shop), show_shop_)) show_shop_ = !show_shop_;
    if (btn(0, 1, me.companion_coming ? "STOP" : "HOME", me.companion_coming ? "STOP" : "HOME", key_name(Action::Recall), me.channel_left_ms > 0 || me.companion_coming)) net.send_cmd({.kind = CmdKind::Recall});
    if (me.companion_left_ms > 0 && !me.companion_coming) {  // [U-508] its 3 min cooldown, like a skill
        const auto [hx, hy] = bpos(0, 1);
        if (compact) fill_rect(r_, hx, hy, bw_, bh_, {0, 0, 0, 150});
        else cooldown_sweep(r_, hx, hy, 38, float(me.companion_left_ms) / 180'000.f, {0, 0, 0, 170});
        const std::string cs = std::format("{}", (me.companion_left_ms + 999) / 1000);
        text(r_, hx + bw_ / 2 - text_w(cs) / 2, hy + bh_ / 2 + (compact ? -4 : 6), cs, {255, 255, 255});
    }
    if (portal_action_available() && btn(0, 2, "PORT", "PORT", key_name(Action::Portal), false))
        net.send_cmd({.kind = CmdKind::Portal});
    if (btn(1, 0, "SCORE", "SCORE", key_name(Action::Score), show_score_)) show_score_ = !show_score_;
    if (btn(1, 1, set_.auto_attack ? "AA on" : "AA off", "AA", key_name(Action::ToggleAutoAttack), set_.auto_attack))
        on_action(Action::ToggleAutoAttack, false, net);
    if (btn(1, 2, set_.quick_cast_all ? "QC on" : "QC off", "QC", key_name(Action::QuickCastAll), set_.quick_cast_all))  // [U-447]
        on_action(Action::QuickCastAll, false, net);
    if (btn(2, 2, cam_lock_ || set_.camera_mode >= 2 ? "CAM on" : "CAM off", "CAM", key_name(Action::CamLock), cam_lock_ || set_.camera_mode >= 2))  // [U-494] camera lock
        on_action(Action::CamLock, false, net);
    // [U-580][U-581] casting switches: skill queueing, and what a point skill aimed out of range does
    if (btn(3, 1, set_.cast_queue ? "QUE on" : "QUE off", "QUE", key_name(Action::CastQueue), set_.cast_queue))
        on_action(Action::CastQueue, false, net);
    if (btn(3, 2, set_.cast_walk_in ? "WALK" : "FAR", set_.cast_walk_in ? "WALK" : "FAR", key_name(Action::CastRangeMode), set_.cast_walk_in))
        on_action(Action::CastRangeMode, false, net);
    for (const auto [row, tip] : {std::pair{1, set_.cast_queue ? "Skill queueing ON: a skill pressed during a cast goes right after it"
                                                              : "Skill queueing OFF: a skill pressed during a cast is refused"},
                                  std::pair{2, set_.cast_walk_in ? "Out of range: walk into range first, then cast"
                                                                 : "Out of range: cast at the farthest point in that direction"}}) {
        const auto [tbx, tby] = bpos(3, row);
        if (hover(ui, tbx, tby, bw_, bh_)) {
            const TipLayer on_top(*this);  // [U-747]
            const std::string t = tr(tip);
            hud_hint(r_, W, tbx, tby - 49, t, hudIvory);
        }
    }
    if ((net.practice || net.practice_tools) && btn(2, 1, set_.dev_mode ? "DEV on" : "DEV off", "DEV", "C+S+D", set_.dev_mode)) {  // [U-507] practice tool only
        set_.dev_mode = !set_.dev_mode;
        set_.save();
    }

    // [U-478] switchable features (only when this match has them)
    if (net.features & kFeatGlyph) {
        const std::string gl = me.glyph_active_ms > 0 ? std::format("{:.0f}s", me.glyph_active_ms / 1000.0)
                             : me.glyph_left_ms > 0  ? std::format("{}s", (me.glyph_left_ms + 999) / 1000) : "";
        if (btn(2, 0, "GLYPH", "GLYPH", gl, me.glyph_active_ms > 0) && me.glyph_left_ms == 0) net.send_cmd({.kind = CmdKind::Glyph});
    }
    if (allows(Mech::Scan)) {  // [sec-dota] [U-692] Spirit Sight: the button arms it, a click on the map or the minimap aims it
        const std::string sc = me.scan_active_ms > 0 ? std::format("{:.0f}s", me.scan_active_ms / 1000.0) : me.scan_left_ms > 0 ? std::format("{}s", (me.scan_left_ms + 999) / 1000) : "";
        if (btn(3, 0, "SCAN", "SCAN", sc, scan_arm_ || me.scan_active_ms > 0) && me.scan_left_ms == 0) {
            scan_arm_ = !scan_arm_;
            if (scan_arm_) hint(tr("Spirit Sight: click where it looks (the map or the minimap)"));
        }
    }
    {
        float ly = above - 16;
        if ((net.features & kFeatCourier) && me.courier_n > 0) {  // ([U-657] the stash and the flying courier)
            static constexpr const char* kState[] = {"", "waits at home", "on its way", "going home", "fetching the stash"};
            text(r_, ix, ly, std::format("{}: {} {}, {}{}", tr("Courier"), me.courier_n, tr("items"), tr(kState[std::min<int>(me.courier_state, 4)]),
                                         me.courier_state == 2 ? std::format(" ({} s)", (me.courier_left_ms + 999) / 1000) : std::string()),
                 {200, 230, 255}), ly -= 14;
            float sx2 = ix;
            for (const std::int16_t st : me.stash)
                if (held_item_visible(st)) draw_item_icon(r_, st, sx2, ly - 6, 18), sx2 += 20;
            if (sx2 > ix) ly -= 22;
        }
        if ((net.features & allowed_features() & kFeatNeutralItems) && me.neutral >= 0 && me.neutral < int(neutral_items().size()) && item_allowed(neutral_items()[std::size_t(me.neutral)].item)) {
            const auto& neutral = neutral_items()[std::size_t(me.neutral)];
            const auto label = neutral.mint ? trf("{} (T{}) +{} gold/min", tr(neutral.item.name), neutral.tier, dota_rule(RuleKey::DotaMintGpm))
                                            : std::format("{}: {} (T{})", tr("Neutral"), tr(neutral.item.name), neutral.tier);
            text(r_, ix, ly, label, {190, 230, 160}), ly -= 14;
        }
        // [sec-dota] [U-692][U-693] the Dota-like things I carry: the extra life, the shard, Spirit Stones, my courier's level
        std::string dl;
        if (me.aegis_ms > 0) dl += std::format("{} {}:{:02}   ", tr("Spirit Cloak of Rebirth"), me.aegis_ms / 60'000, me.aegis_ms / 1000 % 60);
        if (me.shard) dl += tr("Avatar Shard") + "   ";
        if (me.stones > 0) dl += std::format("{}: {}   ", tr("Spirit Stones"), me.stones);
        if (allows(Mech::CourierLevels) && me.courier_level > 0)
            dl += std::format("{} {} {}{}", tr("Courier"), tr("level"), me.courier_level, me.courier_fly ? " — " + tr("flying") : std::string());
        if (!dl.empty()) text(r_, ix, ly, dl, {230, 210, 150}), ly -= 26;
        if (allows(Mech::CourierLevels) && me.courier_level >= dota_rule(RuleKey::DotaCourierShieldLevel)) {  // its shield (a button: no key of its own)
            const std::string lab = me.courier_shield_ms > 0 ? std::format("{} {}s", tr("Courier shield"), (me.courier_shield_ms + 999) / 1000) : tr("Courier shield");
            if (button(r_, ui, ix, ly, text_w(lab) + 12, 20, lab) && me.courier_shield_ms == 0) net.send_cmd({.kind = CmdKind::Courier, .slot = 3});
        }
    }
    if ((net.features & allowed_features() & kFeatNeutralItems) && me.offer[0] >= 0) {  // [sec-dota] a neutral item to pick (a token, Spirit Stones): one button each
        const float pitch = std::min(206.f, (W-16)/4), tx = std::min(kx, W-4*pitch-8), ty = above - 130;
        fill_rect(r_, tx - 4, ty - 18, 4 * pitch + 4, 46, hudInk);
        text(r_, tx, ty - 14, tr("Pick a neutral item:"), {190, 230, 160});
        for (int k = 0; k < 4; ++k)
            if (const int it = me.offer[k]; it >= 0 && it < int(neutral_items().size()) && item_allowed(neutral_items()[std::size_t(it)].item) &&
                button(r_, ui, tx + float(k) * pitch, ty, pitch-6, 24, fit_text(std::format("T{} {}", neutral_items()[std::size_t(it)].tier, tr(neutral_items()[std::size_t(it)].item.name)), pitch-14)))
                net.send_cmd({.kind = CmdKind::NeutralPick, .slot = std::uint8_t(k)});
    }
    if (me.attr_bonus != 255 && me.attr_bonus < 10 && me.skill_points > 0) {  // [sec-dota] [U-693] the old Attribute Bonus: a skill point for +2 to all
        if (button(r_, ui, kx, above - 160, 200, 22, std::format("{} ({}/10)", tr("Attribute Bonus +2 all"), me.attr_bonus)))
            net.send_cmd({.kind = CmdKind::LevelUp, .slot = 254});
    }
    draw_talents(net, ui, kx, y0 - 26, champ);  // [U-732] the talent tree (above P)
    bool alt_tip = alt;
    if (const char* t = std::getenv("EM_SKILL_TIP"); t && hover_slot < 0)  // [U-626] (a test: that slot's tooltip, "2a" = with Alt)
        hover_slot = std::clamp(std::atoi(t), 0, kSkillSlots - 1), alt_tip |= std::string_view(t).ends_with('a');
    ui.mx = pointer_x;
    if (hover_slot >= 0) draw_skill_tooltip(net, hover_slot, kx + float(column(hover_slot)) * sp, above - 54, alt_tip, hover_plus);  // [U-238]
}

// ------------------------------------------------------------------ [U-732] the talent tree: a small icon above P (the picked sides lit,
// it glows while a talent can be learned), the whole tree while the mouse is on it; a click on it or its key (F) opens it to pick
bool GameView::talents_on(const NetClient& net) { return (net.features & allowed_features() & kFeatTalents) != 0; }

void GameView::draw_talents(NetClient& net, Ui& ui, float x, float y, int champ) {
    if (!talents_on(net) || champ < 0 || champ >= int(champions().size())) return;
    const auto& me = net.cur.me;
    const std::array<std::uint8_t, kTalentTiers> picked = std::to_array(me.talents);
    const TalentTree& tree = talent_tree(champ);
    if (talent_text_champ_ != champ || talent_text_gen_ != aspects_gen()) {  // (in words once: skill_change_lines is not for every frame)
        talent_text_champ_ = champ, talent_text_gen_ = aspects_gen();
        for (std::size_t b = 0; b < talent_text_.size(); ++b) talent_text_[b] = talent_lines(champions()[std::size_t(champ)], tree[b / 2][b % 2]);
    }
    const auto can = [&](int t, int sd) { return talent_refusal(picked, me.level, me.skill_points, t, sd, champ).empty(); };
    bool any = false;
    for (int t = 0; t < kTalentTiers; ++t) any |= can(t, 0) || can(t, 1);
    if (!any && talents_open_ && std::ranges::all_of(picked, [](std::uint8_t p) { return p != 0; })) talents_open_ = false;  // (all taken: it closes)
    const std::string key = SDL_GetScancodeName(set_.keys[std::size_t(Action::TalentTree)]);
    // the icon: a trunk, four rows of two leaves (the first tier at the bottom, like Dota's tree)
    constexpr float iw = 24, ih = 22;
    const bool hot = hover(ui, x, y, iw, ih);
    const float glow = any ? 0.5f + 0.5f * float(std::sin(last_frame_ * 6.0)) : 0.f;
    fill_rect(r_, x, y, iw, ih, {16, 14, 10, 235});
    rect(r_, x, y, iw, ih, any ? Rgba{255, std::uint8_t(170 + 85 * glow), 60} : talents_open_ || hot ? Rgba{255, 220, 120} : Rgba{110, 95, 60});
    fill_rect(r_, x + iw / 2 - 1, y + 3, 2, ih - 6, {130, 100, 60, 255});
    for (int t = 0; t < kTalentTiers; ++t)
        for (int sd = 0; sd < 2; ++sd) {
            const bool on = (picked[std::size_t(t)] >> sd) & 1;
            fill_rect(r_, x + (sd == 0 ? 3.f : iw - 9.f), y + ih - 6 - float(t) * 4.5f, 6, 3,
                      on ? Rgba{255, 215, 80, 255} : can(t, sd) ? Rgba{210, 210, 220, 255} : Rgba{60, 60, 72, 255});
        }
    if (any && !talents_open_) text(r_, x + iw + 4, y + 7, trf("Talent ({})", key), {255, 220, 120});
    if (hot) mouse_on_hud_ = true;
    if (hot && ui.clicked) ui.clicked = false, talents_open_ = !talents_open_;
    if (!hot && !talents_open_) return;
    // the tree: the last tier on top, its level in the middle column, the left and the right talent beside it
    const TipLayer on_top(*this);
    constexpr float cw = 250, mid = 40, lh = 12;
    const float pw = 2 * cw + mid + 16;
    std::array<float, kTalentTiers> rh{};
    float h = 34;
    for (std::size_t t = 0; t < rh.size(); ++t)
        h += rh[t] = float(std::max<std::size_t>({1, talent_text_[t * 2].size(), talent_text_[t * 2 + 1].size()})) * lh + 10;
    const int late = talent_late_level(champ);
    if (late > 0) h += lh;
    const float px = std::clamp(x - pw / 2 + iw / 2, 4.f, view_.sw - pw - 4), py = std::max(4.f, y - h - 6);
    fill_rect(r_, px, py, pw, h, {12, 11, 9, 240});
    rect(r_, px, py, pw, h, {150, 125, 70});
    text(r_, px + 8, py + 6, tr("Talents"), {255, 220, 120});
    text(r_, px + 70, py + 6, fit_text(!talents_open_ ? trf("click the tree or press {} to choose", key) : talent_cost(champ) > 0 ? tr("click a lit talent to learn it (it costs a skill point)") : tr("click a lit talent to learn it"), pw - 80),
         {170, 170, 185});
    float ry = py + 24;
    for (int t = kTalentTiers - 1; t >= 0; --t) {
        const std::string lv = std::to_string(talent_level(t, champ));
        fill_rect(r_, px + 8 + cw + 4, ry, mid, rh[std::size_t(t)] - 4, {40, 34, 22, 255});
        text(r_, px + 8 + cw + 4 + mid / 2 - text_w(lv, 1.4f) / 2, ry + (rh[std::size_t(t)] - 4) / 2 - 6, lv, me.level >= talent_level(t, champ) ? Rgba{255, 230, 140} : Rgba{130, 120, 100}, 1.4f);
        for (int sd = 0; sd < 2; ++sd) {
            const float cx = px + 8 + float(sd) * (cw + mid + 8);
            const bool on = (picked[std::size_t(t)] >> sd) & 1, ok = can(t, sd);
            const bool over = talents_open_ && ok && hover(ui, cx, ry, cw, rh[std::size_t(t)] - 4);
            fill_rect(r_, cx, ry, cw, rh[std::size_t(t)] - 4, on ? Rgba{70, 56, 18, 255} : over ? Rgba{60, 60, 80, 255} : ok ? Rgba{34, 34, 46, 255} : Rgba{22, 22, 26, 255});
            if (on || ok) rect(r_, cx, ry, cw, rh[std::size_t(t)] - 4, on ? Rgba{255, 215, 80} : Rgba{200, 200, 220});
            const auto& L = talent_text_[std::size_t(t * 2 + sd)];
            for (std::size_t k = 0; k < L.size(); ++k)
                text(r_, cx + 5, ry + 4 + float(k) * lh, fit_text(L[k], cw - 10), on ? Rgba{255, 230, 150} : ok ? Rgba{235, 235, 240} : Rgba{130, 130, 140});
            if (over && ui.clicked) ui.clicked = false, net.send_cmd({.kind = CmdKind::Talent, .slot = std::uint8_t(t * 2 + sd)});
        }
        ry += rh[std::size_t(t)];
    }
    if (late > 0) text(r_, px + 8, ry, fit_text(trf("From level {}: the other talent of a tier too, one more each level", late), pw - 16), {170, 170, 185});
    if (hover(ui, px, py, pw, h)) mouse_on_hud_ = true;
}

// ------------------------------------------------------------------ portraits: allies left, enemies right [U-171]
void GameView::draw_portraits(NetClient& net, Ui& ui) {
    const Snapshot& cur = net.cur;
    const float W = view_.sw;
    int na = 0, ne = 0, n_right = 0;
    for (const auto& s : cur.scores)  // [U-592] how many go on the right
        if (const auto r = net.roster.find(s.id); r != net.roster.end() && s.id != net.my_unit && !(net.spectator ? r->second.team == 0 : r->second.team == net.my_team))
            ++n_right;
    // [U-592] the right column ends above the minimap: at 1280 x 720 the last two enemies were drawn over it (from 180 px down,
    // 60 apart). Short windows start it higher and pack it closer.
    const auto mini = mini_rect();
    const float right_end = set_.minimap ? mini.y - (map_frame_.custom() ? 24.f : 10.f) : view_.sh-158;
    const bool small = view_.sh < 480;
    const float step = small ? 28.f : 54.f;
    // At 960×540 the portraits sit beside the minimap and reach into the
    // translated capture banner, which occupies y=120..180.
    const float right_start = !small && twin_altar_ribbon(net) ? 186.f : 76.f;
    const bool beside = set_.minimap && !small && right_end < right_start + float(n_right) * step;
    const float right_top = small || beside ? right_start :
        std::clamp(right_end - float(n_right) * step, right_start, std::max(right_start, 180.f));
    const float right_edge = beside ? mini.x-5 : W-2;
    const float pw = small ? 19.f : std::clamp(W*.072f, 78.f, 104.f), barw = small ? 11.f : pw-12;
    for (const auto& s : cur.scores) {
        const auto r = net.roster.find(s.id);
        if (r == net.roster.end() || s.id == net.my_unit) continue;
        const bool ally = r->second.team == net.my_team;
        const float sz = small ? 24.f : 44.f;
        // [U-430] my allies' portraits: under the info panel of a selected unit (they overlapped its stats)
        const float ally_top = selected_ ? std::max(76.f, info_bottom_ + 10) : 76.f;
        const bool left = net.spectator ? r->second.team == 0 : ally;  // [U-584] watching: Fire always on the left
        const int row = left ? na++ : ne++;
        const float start = left ? ally_top : right_top;
        const float end = left || beside || small ? view_.sh - (small ? 120.f : 152.f) : right_end;
        const int rows = std::max(1, int((end-start)/step));
        const float shift = float(row/rows)*(sz+pw+5);
        const float x = left ? 8+shift : right_edge-sz-pw-shift, y = start+float(row%rows)*step;
        // [U-592] none over the shop window (at 1280 x 720 it covers the left column; the portraits were drawn on its filters)
        const float shop_w = std::min(W - 80, 1100.f), shop_h = ItemBrowser::match_height(view_.sh);
        if (show_shop_ && x + sz + pw > shop_x_ && x < shop_x_ + shop_w && y + sz + 8 > shop_y_ - 24 && y < shop_y_ + shop_h) continue;
        const DrawUnit* du = nullptr;
        for (const DrawUnit& d : draw_)
            if (d.u.id == s.id && !innate_controls::enemy_mimic(d.u, net.my_team, net.spectator)) du = &d;
        const bool pointed = hover(ui, x, y, sz, sz);
        const float card_h = sz + (small ? 3 : 6);
        fill_rect(r_, x - 2, y - 2, sz + pw, card_h, pointed ? hudSurface : Rgba{12, 22, 32, 220});
        rect(r_, x-2, y-2, sz+pw, card_h, pointed ? hudAmber : hudEdge);
        fill_rect(r_, x+sz+pw-4, y-1, 2, card_h-2, team_colour(r->second.team));
        draw_icon(r->second.champ, x, y, sz, !s.alive);
        fill_rect(r_, x, y+sz-12, 17, 12, hudInk);
        text_fit(r_, x+2, y+sz-11, std::to_string(s.level), 14, hudAmber, small ? .8f : 1.f);
        if (!s.alive) text_fit(r_, x+4, y+(small ? 1 : 13), std::format("{}", std::max(0, s.respawn_ms / 1000)), sz-5, {255, 144, 135}, small ? .86f : 1.45f);
        // health (+ resource) when I can see them; allies always
        if (du && du->u.alive) {
            const float bx = small ? x+2+sz : x+sz+5, by = y+(small ? 4 : 18);
            draw_health_bar(bx, by, barw, small ? 5.f : 7.f, du->u.hp / 100, du->u.hp_max / 100, du->u.shield, du->u.shield_sub,
                            ally ? Rgba{70, 160, 255} : Rgba{230, 60, 50}, false);
            if (du->u.res_max > 0) fill_rect(r_, bx, by+(small ? 8 : 10), barw * std::clamp(float(du->u.res) / float(du->u.res_max), 0.f, 1.f), 3, {120, 160, 255});
        } else if (s.alive && !small) {
            text_fit(r_, x + sz + 5, y + 18, tr("unseen"), barw, hudMuted);
        }
        // ultimate ready? (allies only — enemy cooldowns are hidden) [U-171]
        if (ally && !small) {
            const bool learned = s.rank[5] > 0;
            const bool ready = learned && s.cd_left[5] == 0;
            fill_circle(r_, x + sz + 12, y + 39, 6, !learned ? hudEdge : ready ? hudMint : hudMuted, 12);
            text(r_, x + sz + 9, y + 35, "T", hudInk, .8f);
            if (learned && !ready) text(r_, x + sz + 24, y + 34, std::format("{}s", s.cd_left[5] / 1000), {200, 200, 200});
        }
        if (!small) text_fit(r_, x+sz+5, y+3, player_label(r->second.name), barw, hudIvory);
        if (pointed && (small || text_w(r->second.name) > barw || player_label(r->second.name) != r->second.name)) {
            const TipLayer on_top(*this);
            hud_hint(r_, W, x, y-25, r->second.name, hudIvory);
        }
        if (pointed && ui.clicked) {  // click → camera on them
            ui.clicked = false;
            if (du) center_on(du->x, du->y);
            else hint("not visible");
        }
    }
}

// ------------------------------------------------------------------ info panel of the clicked unit [U-161][U-205][U-238]
// Hovering shows nothing; a left click selects; the panel sits top-left: main part → modifiers → items → stats.
void GameView::draw_tooltip(NetClient& net, Ui& ui) {
    const DrawUnit* du = nullptr;
    for (const DrawUnit& d : draw_)
        if (d.u.id == selected_) du = &d;
    // [U-586] a selected champion's panel stays when it leaves my sight (as last seen), until another click / Esc
    const DrawUnit last{selected_last_, 0, 0};
    if (du && UnitKind(du->u.kind) == UnitKind::Champion) selected_last_ = du->u;
    const bool unseen = !du && selected_ && selected_last_.id == selected_;
    if (unseen) du = &last;
    if (!du) return;
    const auto& u = du->u;
    const UnitKind k = UnitKind(u.kind);
    const bool ally = u.team == net.my_team;
    const auto side = u.team == int(Team::Neutral) ? tr("Neutral") : team_display_name(u.team);
    const net::NetScore* sc = nullptr;
    for (const auto& s2 : net.cur.scores)
        if (s2.id == u.id) sc = &s2;
    const float x = 8, w = std::min(360.f, view_.sw-16);
    float y = 8;
    std::vector<std::string> L;
    std::string title;
    switch (k) {
        case UnitKind::Champion: {
            const auto r = net.roster.find(u.id);
            title = std::format("{} — {}", r != net.roster.end() ? r->second.name : "?", tr(champions()[std::size_t(std::max<int>(0, u.champ))].name));
            break;
        }
        case UnitKind::Minion: {
            static const char* kM[] = {"melee", "ranged", "siege", "super"};
            title = u.name_id > 0 ? std::format("{} — {}", side, tr(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]))  // [U-695] a map object, a summon: its name
                                  : std::format("{} {} ({})", side, tr("minion"), tr(kM[std::min<int>(u.mtype, 3)]));
            break;
        }
        case UnitKind::Turret: title = std::format("{} {}", side, tr(league_combat() ? "Turret" : "turret — a fixed wall, cannot be bent")); break;
        case UnitKind::Inhibitor: title = std::format("{} {}", side, tr("inhibitor")); break;
        case UnitKind::Nexus: title = std::format("{} {}", side, tr(league_combat() ? "Nexus" : "Nation Shrine")); break;
        case UnitKind::Monster: case UnitKind::Boss: title = tr(net::kMobNames[std::min<int>(u.name_id, int(std::size(net::kMobNames)) - 1)]); break;
    }
    // main part
    const float h_main = 54;
    fill_rect(r_, x, y, w, h_main, hudInk);
    rect(r_, x, y, w, h_main, ally ? Rgba{80, 150, 255} : u.team == 2 ? Rgba{220, 170, 70} : Rgba{230, 80, 70});
    if (k == UnitKind::Champion && u.champ >= 0) draw_icon(u.champ, x + 4, y + 4, 46, false);
    const float tx = x + (k == UnitKind::Champion ? 56 : 6);
    text(r_, tx, y + 6, fit_text(std::format("{}  {} {}", title, tr("lvl"), u.level), x + w - tx - 6), {255, 230, 150});
    if (k == UnitKind::Champion && u.id != net.my_unit) {  // [U-586] their loadout at the side (stays until clicked off)
        if (button(r_, ui, x + w - 84, y + 33, 78, 17, tr("Loadout"), loadout_shown_ == u.id)) loadout_shown_ = loadout_shown_ == u.id ? 0 : u.id;
        if (hover(ui, x + w - 84, y + 33, 78, 17)) mouse_on_hud_ = true;
    }
    draw_health_bar(tx, y + 22, w - (tx - x) - 8, 10, u.hp / 100, u.hp_max / 100, u.shield, u.shield_sub, ally ? Rgba{70, 160, 255} : Rgba{230, 60, 50}, true);
    text(r_, tx, y + 36, unseen ? tr("out of sight (as last seen)") : std::format("{} / {}{}", u.hp / 100, u.hp_max / 100, u.shield ? std::format("  (+{})", u.shield) : ""),
         unseen ? Rgba{150, 150, 165} : Rgba{220, 220, 230});
    y += h_main + 2;
    // modifiers [U-237][U-255]: sky → terrain → statuses, each with its name and what it does
    {
        std::vector<ModView> mods;
        if (k == UnitKind::Champion && u.champ >= 0) {
            const Element el = champions()[std::size_t(u.champ)].element;
            const SkyState sky = sky_enabled() ? map_sky(net.start_ms + net.cur.now_ms) : SkyState{};
            for (ModView& m : env_modifiers(el, sky))
                if (!m.minor) mods.push_back(std::move(m));
            const int cx = int(du->x) / kCellUnits, cy = int(du->y) / kCellUnits;
            if (!unseen && Grid::in_bounds(cx, cy))
                for (ModView& m : terrain_modifiers(net.seen.at(cx, cy), el, cx, cy)) mods.push_back(std::move(m));
        }
        status_modifiers(net::status_mask(u), mods);
        if (!mods.empty()) {
            fill_rect(r_, x, y, w, float(mods.size()) * 14 + 4, {8, 8, 14, 225});
            for (const ModView& m : mods) {
                fill_rect(r_, x + 3, y + 3, 26, 11, mixc(m.colour, {0, 0, 0, 255}, 55));
                rect(r_, x + 3, y + 3, 26, 11, m.environment ? Rgba{255, 210, 90} : m.debuff ? Rgba{230, 70, 70} : Rgba{80, 220, 110});
                text_fit(r_, x + 4, y + 5, tr(m.tag), 24, hudIvory);
                text(r_, x + 34, y + 5, fit_text(tr(m.name) + ": " + tr(m.detail), w - 40), m.environment ? Rgba{255, 225, 150} : Rgba{225, 225, 235});
                y += 14;
            }
            y += 6;
        }
    }
    // items + stats
    if (k == UnitKind::Champion && sc) {
        float ix = x;
        for (std::int16_t it : sc->items) {
            if (it >= 0) draw_item_icon(r_, it, ix, y, 24);
            else fill_rect(r_, ix, y, 24, 24, {30, 30, 40, 220});
            ix += 27;
        }
        y += 28;
        std::string summary;
        const auto stat = [&](StatKey key, auto value) {
            if (allows(key)) summary += (summary.empty() ? "" : "  ") + stat_icon(key) + std::format("{}", value);
        };
        stat(StatKey::Attack, sc->attack);
        stat(league_combat() ? StatKey::AbilityPower : StatKey::ElementalPower, sc->ep);
        stat(StatKey::Defence, sc->def);
        stat(StatKey::ElementalDefence, sc->edef);
        stat(StatKey::AttackSpeed, std::format("{:.2f}", sc->as100x / 100.0));
        stat(StatKey::MoveSpeed, sc->ms);
        L.push_back(std::move(summary));
        if (stats_open()) {
            auto range = std::format("{}{} {}", stat_icon(StatIcon::AttackRange), tr("range"), sc->range);
            if (allows(StatKey::ModelSize)) range += std::format("  {}{} {}%", stat_icon(StatKey::ModelSize), tr("size"), sc->size);
            L.push_back(std::move(range));
            const auto r = net.roster.find(u.id);
            const ChampionDef& c = champions()[std::size_t(std::max<int>(0, u.champ))];
            for (int i = 1; i < kSkillSlots; ++i) {
                const int qid = r != net.roster.end() ? r->second.q : -1;
                const int spec = r == net.roster.end() ? -1 : i == int(Slot::F) ? r->second.f : i == int(Slot::G) ? r->second.g : -1;
                const SkillDef* d = i == 1 ? (qid >= 0 ? &q_options()[std::size_t(qid)] : nullptr)
                                  : i == 2 ? &c.w : i == 3 ? &c.e : i == 4 ? &c.r : i == 5 ? &c.t : i == 6 ? &c.y
                                  : spec >= 0 ? &specials()[std::size_t(spec)] : nullptr;
                if (!d || d->kind == SkillKind::None) continue;
                std::string line = std::format("{} {:<18}{} {} {}", key_of_slot(i), tr(d->name), d->ultimate ? " (" + tr("ult") + ")" : "", tr("rank"), sc->rank[i]);
                if (!d->passive_desc.empty()) line += "  +" + tr("passive");
                if (sc->dmg[i] > 0) line += std::format("  {} {}", league_combat() ? skill_effect_name(*d) : tr("dmg"), sc->dmg[i]);
                line += std::format("  cd {} s", sec1(sc->cd_total[i]));
                if (ally && sc->cd_left[i] >= 0)  // timers only for allies [U-161]
                    line += sc->rank[i] == 0 ? "" : sc->cd_left[i] > 0 ? std::format("  {} {} s", tr("ready in"), sec1(sc->cd_left[i])) : "  " + tr("READY");
                L.push_back(line);
            }
        } else {
            L.push_back(tr("C = all stats, skills and cooldowns"));
        }
    } else {
        std::string summary;
        const auto stat = [&](auto icon, int value) {
            if (!summary.empty()) summary += "  ";
            summary += stat_icon(icon) + std::to_string(value);
        };
        // A non-shooting Nexus still carries base attack and range in the snapshot.
        const bool attacks = k != UnitKind::Inhibitor && (k != UnitKind::Nexus || rule_value(RuleKey::NexusShoots));
        if (attacks) {
            if (allows(StatKey::Attack)) stat(StatKey::Attack, u.atk);
            stat(StatIcon::AttackRange, u.range);
        }
        if (allows(StatKey::Defence)) stat(StatKey::Defence, u.def);
        if (allows(StatKey::ElementalDefence)) stat(StatKey::ElementalDefence, u.edef);
        if (!summary.empty()) L.push_back(std::move(summary));
    }
    float lw = w;
    for (const auto& l : L) lw = std::max(lw, text_w(l) + 12);
    lw = std::min(lw, view_.sw-x-8);
    fill_rect(r_, x, y, lw, float(L.size()) * 15 + 8, hudInk);
    for (std::size_t i = 0; i < L.size(); ++i) text_fit(r_, x + 6, y + 5 + float(i)*15, L[i], lw-12, hudIvory);
    info_bottom_ = y + float(L.size())*15 + 8;  // [U-430] the ally portraits go below this
}

// ------------------------------------------------------------------ [U-586] loadouts
void GameView::draw_special_icons(const RosterEntry& e, float x, float y, float size) {
    const SkillDef* list[] = {e.q >= 0 && e.q < int(q_options().size()) ? &q_options()[std::size_t(e.q)] : nullptr,
                              e.f >= 0 && e.f < int(specials().size()) ? &specials()[std::size_t(e.f)] : nullptr,
                              e.g >= 0 && e.g < int(specials().size()) ? &specials()[std::size_t(e.g)] : nullptr};
    const int slot[] = {int(Slot::Q), int(Slot::F), int(Slot::G)};
    for (int i = 0; i < 3; ++i) {
        const float ix = x + float(i) * (size + 6);
        fill_rect(r_, ix - 1, y - 1, size + 2, size + 2, {10, 10, 16, 230});
        if (const SkillDef* d = list[i]) {
            if (SDL_Texture* ic = res_.skill_icon(*d)) {
                const SDL_FRect dst{ix, y, size, size};
                SDL_RenderTexture(r_, ic, nullptr, &dst);
            } else {
                fill_circle(r_, ix + size / 2, y + size / 2, size * 0.35f, with_alpha(hex(element_colour(base_element(d->sub))), 210), 14);
            }
        }
        text_fit(r_, ix + 2, y + 2, key_of_slot(slot[i]), size - 4, {255, 230, 120});  // the key it sits on
    }
}

float GameView::draw_loadout_card(const RosterEntry& e, float x, float y, float w, bool compact, bool ally, bool embedded) {
    const auto lo = visible_loadout(e.loadout);
    const float scale = embedded ? std::clamp(w / 365.f, 1.f, 1.45f) : 1.f;
    const float line_h = embedded ? std::ceil(17 * scale) : 13.f;
    const KeystoneDef* ks = lo.keystone >= 0 ? &keystones()[std::size_t(lo.keystone)] : nullptr;
    // the text first (the height comes from it), then the card
    std::vector<std::pair<std::string, Rgba>> L;
    if (ks && !compact)
        for (const std::string& l : wrap_lines(combat_description(ks->desc), w - 16)) L.push_back({l, {200, 200, 215}});
    if (!compact) {
        if (lo.tree >= 0) {
            const SpecTree& t = spec_trees()[std::size_t(lo.tree)];
            std::string nodes;  // [U-626] the tree, its nodes and the shards with their icons
            for (std::size_t i = 0; i < 3; ++i)
                if (lo.nodes[i] >= 0) {
                    const SpecNode& n = t.tiers[i][std::size_t(lo.nodes[i])];
                    nodes += (nodes.empty() ? "" : ", ") + loadout_icon("loadout", n.name, n.mod.key) + tr(n.name);
                }
            L.push_back({std::format("{}: {}{}{}", tr("Tree"), loadout_icon("loadout", t.name, StatKey::Count), tr(t.name), nodes.empty() ? "" : " - " + nodes), {220, 220, 235}});
        }
        std::string sh;
        for (std::size_t r = 0; r < 3; ++r)
            if (lo.runes[r] >= 0) {
                const RuneDef& d = shards()[r][std::size_t(lo.runes[r])];
                sh += (sh.empty() ? "" : ", ") + stat_icon(d.mod.key) + tr(d.name);
            }
        if (!sh.empty()) L.push_back({std::format("{}: {}", tr("Shards"), sh), {220, 220, 235}});
        if (const int mp = mastery_points(lo); mp > 0)
            L.push_back({std::format("{}: {} / {} / {}", tr("Masteries"), mastery_points_in_tree(lo, 0), mastery_points_in_tree(lo, 1), mastery_points_in_tree(lo, 2)), {220, 220, 235}});
    }
    if (lo.aspects) L.push_back({std::format("{}: {}", tr("Aspects"), aspects_text(e.champ, lo.aspects)), {200, 190, 255}});  // [U-680] [fin-aspects]
    const std::vector<std::string> gives = loadout_stat_lines(lo);
    L.push_back({gives.empty() ? tr("No stat bonuses") : tr("Gives in total:"), {255, 220, 140}});
    for (std::size_t i = 0; i < gives.size() && (!compact || i < 6); ++i) L.push_back({"  " + gives[i], {170, 230, 170}});
    if (compact && gives.size() > 6) L.push_back({std::format("  +{} …", gives.size() - 6), {170, 230, 170}});
    // classic runes: one icon per kind, with how many
    std::vector<std::pair<std::string, int>> pics;  // [U-626] icon tag (its own picture, else its stat's) + how many
    for (std::size_t sec = 0; sec < std::size_t(kClassicSections); ++sec)
        for (std::size_t k = 0; k < std::size_t(kClassicKinds); ++k)
            if (lo.classic[sec][k]) pics.push_back({loadout_icon("runes", classic_runes()[sec][k].name, classic_runes()[sec][k].mod.key), lo.classic[sec][k]});
    for (auto q : lo.quints)
        if (q >= 0) pics.push_back({loadout_icon("runes", quints()[std::size_t(q)].name, quints()[std::size_t(q)].mod.key), 1});
    {  // [fin-lang] a long line (the aspects, the tree with its nodes) wraps under itself instead of ending in "…"
        std::vector<std::pair<std::string, Rgba>> wrapped;
        for (const auto& [l, c] : L) {
            bool first = true;
            const float available = embedded ? (w - 36) / (scale * 1.05f) : w - 16;
            for (const std::string& part : wrap_lines(l, available)) wrapped.push_back({first ? part : "  " + part, c}), first = false;
            if (first) wrapped.push_back({l, c});
        }
        L = std::move(wrapped);
    }
    const float pic = compact ? 20.f : 26.f, head = compact || embedded ? 0.f : 26.f, skills = compact || embedded ? 0.f : 34.f;
    const int per_row = std::max(1, int((w - 12) / (pic + 4)));
    const float rows = pics.empty() ? 0.f : float((int(pics.size()) + per_row - 1) / per_row) * (pic + 4) + 2;
    const float keystone_h = !loadout_part_on(LoadoutPart::Keystone) ? 0.f : embedded ? line_h + 8 : 18.f;
    const float h = 8 + head + skills + keystone_h + rows + float(L.size()) * line_h + 6;
    fill_rect(r_, x, y, w, h, embedded ? chrome::indigo : Rgba{10, 10, 18, 238});
    if (!embedded) rect(r_, x, y, w, h, ally ? Rgba{80, 150, 255} : Rgba{230, 80, 70});
    float ly = y + 6;
    if (!compact && !embedded) {
        draw_icon(e.champ, x + 6, ly, 22, false);
        text(r_, x + 34, ly + 7, fit_text(std::format("{} - {}", e.name, tr(champions()[std::size_t(std::max<int>(0, e.champ))].name)), w - 40), {255, 230, 150});
        ly += head;
        draw_special_icons(e, x + 8, ly, 28);
        ly += skills;
    }
    // the keystone: its picture if the pack has one ([U-626] else the icon of its stat), else a gold mark
    if (keystone_h > 0) {
        const float kx = x + 8;
        if (!ks || !tag_picture(r_, loadout_icon("keystones", ks->name, ks->mod.key), kx, ly, 16)) {
            fill_circle(r_, kx + 8, ly + 8, 7, ks ? Rgba{255, 200, 90} : Rgba{70, 70, 80}, 14);
        }
        text(r_, kx + 22, ly + (embedded ? 0 : 4), fit_text(ks ? tr(ks->name) : tr("no keystone"), w - 36, scale),
             ks ? Rgba{255, 230, 150} : Rgba{150, 150, 160}, scale);
        ly += keystone_h;
    }
    for (std::size_t i = 0; i < pics.size(); ++i) {
        const float px = x + 6 + float(int(i) % per_row) * (pic + 4), py = ly + float(int(i) / per_row) * (pic + 4);
        if (!tag_picture(r_, pics[i].first, px, py, pic)) fill_rect(r_, px, py, pic, pic, {60, 60, 80, 255});
        if (pics[i].second > 1) {  // how many of this kind
            const std::string n = std::to_string(pics[i].second);
            fill_rect(r_, px + pic - text_w(n) - 2, py + pic - 9, text_w(n) + 2, 9, {0, 0, 0, 200});
            text(r_, px + pic - text_w(n) - 1, py + pic - 9, n, {255, 255, 255});
        }
    }
    ly += rows;
    for (const auto& [l, c] : L) {
        text(r_, x + 8, ly, fit_text(l, w - 14, scale), c, scale);
        ly += line_h;
    }
    return h;
}

void GameView::draw_loadout_side(NetClient& net, Ui& ui) {
    if (!loadout_shown_) return;
    const auto it = net.roster.find(loadout_shown_);
    if (it == net.roster.end()) {
        loadout_shown_ = 0;
        return;
    }
    const float w = 300, x = view_.sw - 118 - 12 - w, y = 180;  // left of the enemy portraits
    const float h = draw_loadout_card(it->second, x, y, w, false, it->second.team == net.my_team);
    if (button(r_, ui, x + w - 24, y + 4, 20, 18, "x")) loadout_shown_ = 0;  // clicked off
    if (hover(ui, x, y, w, h)) mouse_on_hud_ = true;
}

// ------------------------------------------------------------------ [U-640] skills that met: a short label at the spot, drawn like the
// drawn look of the elements (a flat band in the effect's colour with a dark ink line): "Firestorm — strong +40%"
bool GameView::mix_label(const net::NetMix& m, std::string& s, std::uint32_t& col) const {
    col = 0xffffff;
    {
        if (m.kind == 2) {  // an enemy clash
            if (m.rule >= std::size(kClashRules)) return false;
            const ClashRule& r = kClashRules[m.rule];
            s = m.n > 0 ? trf("{} — {}% left", tr(r.says), m.n) : trf("{} — both gone", tr(r.says));
            col = 0xffb090;
        } else {
            const MixRule* r = nullptr;
            const SkillDef* outcome = nullptr;
            if (m.champ < 0 && m.rule < std::size(kMixRules)) r = &kMixRules[m.rule];
            else if (m.champ >= 0 && std::size_t(m.champ) < champions().size() && m.rule < champions()[std::size_t(m.champ)].combos.size()) {
                const ChampionDef::Combo& k = champions()[std::size_t(m.champ)].combos[m.rule];
                r = &k.meet, outcome = k.skill.kind != SkillKind::None ? &k.skill : nullptr;
            }
            if (!r || m.level > 3) return false;
            const std::string name = mix_rule_name(*r, outcome);
            const int pct = mix_pct(MixLevel(m.level), m.n);
            s = m.kind == 1 ? trf("{} — unique", name) : pct > 0 ? trf("{} — {} +{}%", name, tr(kMixLevelNames[m.level]), pct) : trf("{} — {}", name, tr(kMixLevelNames[m.level]));
            if (m.fx < std::size(kMixFx)) col = kMixFx[m.fx].colour;
        }
    }
    return true;
}

// [U-716][U-723] the look of what skills did together (a combined ability's damage number, the label of skills that met), centred on x:
// see-through, no box, a thin edge in two colours (dark ink above left, the joined mint below right: readable on bright effects too)
// and before the words the mark: two small linked rings, one in each colour
void GameView::mix_tag(float x, float y, const std::string& s, Rgba c, float scale, std::uint8_t a) {
    const Rgba own = with_alpha(mixc(c, {255, 255, 255, 255}, 45), a), fuse{110, 255, 205, std::uint8_t(a * 4 / 5)}, ink{16, 12, 24, std::uint8_t(a * 3 / 4)};
    const float rr = 3.4f * scale, mark = 3.3f * rr, x0 = x - (mark + text_w(s, scale)) / 2, cy = y + 7.5f * scale, tx = x0 + mark;
    for (float k = 0; k < 2; k += 0.6f) {  // (a ring 1.2 px thick, on a dark one)
        circle(r_, x0 + rr, cy, rr + 1 - k, ink, 14), circle(r_, x0 + 2.2f * rr, cy, rr + 1 - k, ink, 14);
        circle(r_, x0 + rr, cy, rr - k, own, 14), circle(r_, x0 + 2.2f * rr, cy, rr - k, fuse, 14);
    }
    text(r_, tx - 1, y, s, ink, scale), text(r_, tx, y - 1, s, ink, scale);
    text(r_, tx + 1, y + 1, s, fuse, scale);
    text(r_, tx, y, s, own, scale);
}

// ------------------------------------------------------------------ gold / XP pop-ups [U-159]
void GameView::draw_rewards(NetClient& net, double now_s) {
    if (!set_.show_rewards) return;
    for (const LocalReward& lr : net.rewards) {
        const float t = float(now_s - lr.born);
        const std::uint8_t a = std::uint8_t(std::clamp(170.f * (1.f - t / 1.6f), 0.f, 170.f));  // transparent
        const float x = view_.sx(float(lr.r.x)), y = view_.sy(float(lr.r.y)) - 20 - 30 * t;
        std::string s;
        if (lr.r.xp > 0) s += std::format("+{}xp ", lr.r.xp);
        if (lr.r.gold > 0) s += std::format("+{}g", lr.r.gold);
        text(r_, x - text_w(s) / 2, y, s, {255, 225, 90, a});
    }
}

}  // namespace em
