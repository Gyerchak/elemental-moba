// [U-263] Announcements: a banner in the middle-top + the announcer voice, and an "events" window with the whole
// match history. [U-253] Sky events (eclipse, comet, full moon, alignment) are announced too.
// [U-262] Death recap like LoL: a short line when I die, a button to open the full window with graphs.
#include "game/match/pipeline.hpp"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <format>

#include "client/game_view.hpp"
#include "client/locale.hpp"
#include "client/modifiers.hpp"
#include "client/skill_text.hpp"
#include "game/world.hpp"
#include "client/item_browser.hpp"
#include "game/loadout/aspects.hpp"  // [U-680] [fin-aspects]

namespace em {

using namespace gfx;

namespace {
struct AnnLook {
    const char* id;     // voice file: sounds/<lang>/announce/<id>.wav
    const char* title;
};
// index = AnnounceKind
constexpr AnnLook kAnn[] = {
    {"first_blood", "FIRST BLOOD"},  {"enemy_slain", "AN ENEMY HAS BEEN SLAIN"}, {"double_kill", "DOUBLE KILL"},
    {"triple_kill", "TRIPLE KILL"},  {"quadra_kill", "QUADRA KILL"},             {"penta_kill", "PENTA KILL"},
    {"shutdown", "SHUTDOWN"},        {"killing_spree", "KILLING SPREE"},         {"rampage", "RAMPAGE"},
    {"unstoppable", "UNSTOPPABLE"},  {"dominating", "DOMINATING"},               {"godlike", "GODLIKE"},
    {"legendary", "LEGENDARY"},      {"ace", "ACE"},                             {"executed", "EXECUTED"},
    {"turret_destroyed", "TURRET DESTROYED"}, {"inhibitor_destroyed", "INHIBITOR DESTROYED"},
    {"shrine_destroyed", "NATION SHRINE DESTROYED"}, {"objective_taken", "OBJECTIVE TAKEN"},
    {"minions_spawned", "MINIONS HAVE SPAWNED"},
    {"awakened", "A NON-BENDER AWAKENS"},  // [U-296]
    // [U-689] [sec-epic] the League-like objectives
    {"objective_spawning", "AN EPIC MONSTER IS COMING"}, {"objective_stolen", "OBJECTIVE STOLEN"}, {"soul_gained", "DRAKE SOUL"},
    {"rift_formed", "ELEMENTAL CONVERGENCE"}, {"objective_bounty", "OBJECTIVE BOUNTIES"},
};
static_assert(std::size(kAnn) == std::size_t(AnnounceKind::Count));

std::string mmss2(std::int64_t ms) { return std::format("{:02}:{:02}", std::max<std::int64_t>(0, ms) / 60'000, std::max<std::int64_t>(0, ms) / 1'000 % 60); }
}  // namespace

std::string GameView::unit_label(NetClient& net, std::uint32_t id) const {
    if (auto r = net.roster.find(id); r != net.roster.end())
        return std::format("{} ({})", r->second.name, tr(champions()[std::size_t(std::max<int>(0, r->second.champ))].name));
    for (const DrawUnit& d : draw_)
        if (d.u.id == id) {
            switch (UnitKind(d.u.kind)) {
                case UnitKind::Minion: return tr("minion");
                case UnitKind::Turret: return tr("turret");
                case UnitKind::Inhibitor: return tr("inhibitor");
                case UnitKind::Nexus: return tr("Nation Shrine");
                default: return tr(net::kMobNames[std::min<int>(d.u.name_id, int(std::size(net::kMobNames)) - 1)]);
            }
        }
    return id ? tr("unknown") : tr("nobody");
}

void GameView::announce_text(NetClient& net, const net::NetAnnounce& a, std::string& title, std::string& line, std::string& voice,
                             bool play_cue) const {
    AnnounceKind k = AnnounceKind(std::min<int>(a.kind, int(AnnounceKind::Count) - 1));
    const bool ours = a.team == net.my_team;
    title = tr(kAnn[int(k)].title);
    voice = kAnn[int(k)].id;
    // [avl-b6] [U-719] a spirit champion (ChampionDef spirit_return) is never shown slain: it returns to the Spirit World
    if (k == AnnounceKind::Kill || k == AnnounceKind::FirstBlood || k == AnnounceKind::Shutdown || k == AnnounceKind::Executed)
        if (const auto r = net.roster.find(a.b); r != net.roster.end() && r->second.champ >= 0 && r->second.champ < int(champions().size()) &&
                                                 champions()[std::size_t(r->second.champ)].spirit_return) {
            title = a.b == net.my_unit ? tr("YOU RETURN TO THE SPIRIT WORLD") : a.a == net.my_unit ? tr("YOU DROVE A SPIRIT BACK TO ITS WORLD")
                    : ours ? tr("AN ENEMY SPIRIT RETURNS TO THE SPIRIT WORLD") : tr("AN ALLIED SPIRIT RETURNS TO THE SPIRIT WORLD");
            voice.clear();  // (the voices say "slain")
            k = AnnounceKind::Count;  // (no other title below)
        }
    switch (k) {
        case AnnounceKind::Kill:
            if (a.a == net.my_unit) title = tr("YOU HAVE SLAIN AN ENEMY"), voice = "you_slain";
            else if (a.b == net.my_unit) title = tr("YOU HAVE BEEN SLAIN"), voice = "you_died";
            else if (!ours) title = tr("AN ALLY HAS BEEN SLAIN"), voice = "ally_slain";
            break;
        case AnnounceKind::TurretDestroyed:
        case AnnounceKind::InhibitorDestroyed:
            // The point's network ID survives fog and a change of spectator camera.
            // Only play the cue for a live banner, never while redrawing event history.
            if (twin_altar_ribbon(net)) {
                const auto& points = net.cur.points;
                if (a.a == points[0].unit || a.a == points[1].unit) {
                    const bool west = (a.a == points[0].unit) == (points[0].x < points[1].x);
                    title = tr(west ? "WEST ALTAR TAKEN" : "EAST ALTAR TAKEN");
                    line = team_display_name(a.team);
                    voice.clear();
                    if (play_cue) audio_.play(res_.sound(west ? "world/altar_west" : "world/altar_east"), SoundCat::Effects);
                    return;
                }
            }
            // [tune-3v3] a capture point taken (the mode block announces it as a turret: "TURRET DESTROYED" stood over an altar): its own
            // words, and no turret voice
            for (const DrawUnit& d : draw_)
                if (d.u.id == a.a && UnitKind(d.u.kind) == UnitKind::Minion) {
                    const std::string_view n = net::kMobNames[std::min<int>(d.u.name_id, int(std::size(net::kMobNames)) - 1)];
                    if (n == "Spirit Altar" || n == "Spirit Seal") {
                        title = std::format("{} — {}", tr(n == "Spirit Altar" ? "SPIRIT ALTAR TAKEN" : "SPIRIT SEAL TAKEN"), ours ? tr("by your team") : tr("by the enemy team"));
                        voice.clear();
                        return;
                    }
                }
            title = std::format("{} — {}", title, ours ? tr("by your team") : tr("your team lost it"));
            voice += ours ? "_theirs" : "_ours";
            break;
        case AnnounceKind::BossSlain:
            title = std::format("{} — {}", title, ours ? tr("your team") : tr("the enemy team"));
            voice += ours ? "_ours" : "_theirs";
            break;
        case AnnounceKind::MinionsSpawned:
        case AnnounceKind::Ace:
            break;
        case AnnounceKind::Awakened:  // b = the element, not a unit
            line = std::format("{}  →  {}", unit_label(net, a.a), tr(element_name(Element(std::min<std::uint32_t>(a.b, 4)))));
            return;
        // [cmp-lol] [U-689] the objective banners whose b is not a unit (it was shown as one: some unrelated unit or "unknown")
        case AnnounceKind::SoulGained:  // b = the drake kind (the soul), a = the champion who took the 4th drake
            line = std::format("{} — {}", tr(std::format("Soul of the {}", kDrakeElements[std::min<std::uint32_t>(a.b, std::size(kDrakeElements) - 1)])),
                               ours ? tr("your team") : tr("the enemy team"));
            return;
        case AnnounceKind::RiftFormed:  // b = the drake kind: the map takes its element
            line = tr(kDrakeElements[std::min<std::uint32_t>(a.b, std::size(kDrakeElements) - 1)]);
            return;
        case AnnounceKind::ObjectiveBounty:  // team = whose objective bounties turned on (b = 1) or off (b = 0)
            line = tr(a.b ? (ours ? "Your team can claim Spoils on objectives" : "The enemy team can claim Spoils on objectives")
                          : (ours ? "Your team's Spoils are gone" : "The enemy team's Spoils are gone"));
            return;
        default: break;
    }
    // [U-363] the killer by what it was, also when it is not on my screen (a jungle monster in the fog)
    std::string killer = unit_label(net, a.a);
    if (a.a_kind != 255 && !net.roster.contains(a.a)) {
        net::NetRecapHit h{};
        h.src = a.a, h.src_kind = a.a_kind, h.src_extra = a.a_extra;
        killer = recap_who(net, h);
    }
    if (k == AnnounceKind::ObjectiveSpawning) return void(line = killer);  // [cmp-lol] a = the monster that comes (unseen: by its kind and name)
    if (a.a && a.b) line = std::format("{}  →  {}", killer, unit_label(net, a.b));
    else if (a.b) line = unit_label(net, a.b);
    else line.clear();
}

void GameView::play_voice(const std::string& id) {
    if (id.empty()) return;  // ([tune-3v3] a banner without a voice)
    const std::string lang = set_.voice_follows_text ? set_.language : set_.voice_language;
    const Sound* s = res_.sound(lang + "/announce/" + id);
    if (!s) s = res_.sound("en/announce/" + id);  // fallback: English voice
    if (SDL_getenv("EM_VOICE_LOG")) std::fprintf(stderr, "voice %s/announce/%s -> %s\n", lang.c_str(), id.c_str(), s ? "played" : "missing");  // [U-512] (a test: which voice file played)
    audio_.play(s, SoundCat::Voice);
}

// [U-722] the pause banner: what it does now and its countdown, who paused and how long it stands, what I may do (/unpause and when),
// my team's pause time left. Fixed size and place (only its numbers change).
void GameView::draw_pause(const NetClient& net, double now_s) {
    const net::NetPause& p = net.pause;
    if (p.phase == net::PausePhase::Running || net.state != NetClient::State::Match) return;
    const float W = view_.sw;
    const double ago_ms = (now_s - net.pause_at) * 1000;
    const int count_s = std::max(0, int(std::ceil((p.countdown_ms - ago_ms) / 1000)));
    const double still_s = (p.paused_ms + (p.phase == net::PausePhase::Paused ? ago_ms : 0)) / 1000;
    const auto mmss = [](double s) { const int t = std::max(0, int(s)); return std::format("{}:{:02}", t / 60, t % 60); };
    const int wi = team_index(Team(p.by_team));
    const std::string team = wi < 2 ? team_display_name(wi) : trf("Team {}", wi + 1);
    const std::string title = p.phase == net::PausePhase::Pausing ? trf("PAUSING IN {}", count_s) : p.phase == net::PausePhase::Resuming ? trf("RESUMING IN {}", count_s) : tr("PAUSED");
    const std::string who = trf("Paused by {} ({})", net.pause_by, team) + (p.phase == net::PausePhase::Pausing ? std::string() : "   " + mmss(still_s));
    std::string what;
    if (p.phase == net::PausePhase::Pausing) what = p.by_team == net.my_team && !net.spectator ? tr("/unpause calls it off") : std::string();
    else if (p.phase == net::PausePhase::Paused && p.my_unpause_ms >= 0) {
        const int wait_s = std::max(0, int(std::ceil((p.my_unpause_ms - ago_ms) / 1000)));
        what = wait_s == 0 ? tr("/unpause resumes the game") : trf("/unpause: your vote ({} / {}); alone in {} s", p.votes, p.voters, wait_s);
    }
    if (p.team_left_ms >= 0 && !net.spectator) what += (what.empty() ? "" : "   ·   ") + trf("pause time left: {}", mmss((p.team_left_ms - (p.phase == net::PausePhase::Paused && p.by_team == net.my_team ? ago_ms : 0)) / 1000));
    const float bw = std::min(560.f, W - 16), bh = 74, bx = (W - bw) / 2, by = 68;  // (under the top panels, over the fight: never on my champion)
    fill_rect(r_, bx, by, bw, bh, {0, 0, 0, 200});
    rect(r_, bx, by, bw, bh, {255, 200, 90});
    text(r_, (W - text_w(title, 2.f)) / 2, by + 8, title, {255, 220, 120}, 2.f);
    const std::string who_fit = fit_text(who, bw - 16, 1.2f), what_fit = fit_text(what, bw - 16);
    text(r_, (W - text_w(who_fit, 1.2f)) / 2, by + 36, who_fit, {235, 235, 240}, 1.2f);
    text(r_, (W - text_w(what_fit)) / 2, by + 56, what_fit, {190, 210, 255});
}

void GameView::draw_announcements(NetClient& net, double now_s) {
    const float W = view_.sw;
    // [U-253] sky events become announcements when they begin (client-side: the clock is shared)
    if (!sky_enabled()) sky_banners_.clear();
    std::vector<std::string> now_names;
    for (const ModView& m : sky_mods_)
        if (m.tag == "ECL" || m.tag == "CMT" || m.tag == "MON" || m.tag == "ALN") now_names.push_back(m.tag);
    for (const std::string& t : now_names)
        if (std::ranges::find(sky_prev_, t) == sky_prev_.end() && sky_seen_once_) {
            const ModView* m = nullptr;
            for (const ModView& mm : sky_mods_)
                if (mm.tag == t) m = &mm;
            if (!m) continue;
            sky_banners_.push_back({m->name, m->detail, m->colour, now_s});
            play_voice(t == "ECL" ? "eclipse_begins" : t == "CMT" ? "comet_arrives" : t == "MON" ? "full_moon_rises" : "alignment_begins");
        }
    sky_prev_ = std::move(now_names);
    sky_seen_once_ = true;

    // one banner at a time: newest unseen announcement first in line, each 2.6 s
    if (announce_next_ > net.announces.size()) announce_next_ = 0;  // a new match
    if (now_s - announce_t_ > 2.6 && announce_next_ < net.announces.size()) {
        const auto& la = net.announces[announce_next_++];
        if (now_s - la.born < 8) {
            std::string title, line, voice;
            announce_text(net, la.a, title, line, voice, true);
            banner_title_ = title;
            banner_line_ = line;
            banner_ours_ = la.a.team == net.my_team;
            announce_t_ = now_s;
            play_voice(voice);
        }
    }
    auto banner = [&](const std::string& title, const std::string& line, Rgba col, double age) {
        if (age > 2.6) return;
        const std::uint8_t al = std::uint8_t(std::clamp(255.0 * std::min(1.0, (2.6 - age) * 3), 0.0, 255.0));
        // The space between the roster and event feed is narrower in the two-altar modes.
        const auto ribbon = altar_ribbon_bounds(net);
        const auto mini = mini_rect();
        const bool beside_map = set_.minimap && map_frame_.custom() && mini.y < 200 && mini.y + mini.h > 120;
        const float right = beside_map ? mini.x - 6.f : W;
        const float room = std::min(ribbon.w > 0 ? ribbon.w - 36.f : W - 40.f,
                                    beside_map ? std::max(48.f, right - 92.f) : W);
        float heading = 2.5f;
        while (heading > 1.15f && text_w(title, heading) > room) heading = std::max(1.15f, heading - .1f);
        const std::string top = fit_text(title, room, heading), sub = fit_text(line, room, 1.5f);
        const float tw = std::max(text_w(top, heading), text_w(sub, 1.5f)) + 36;
        const float y = 120;
        const float center = std::min(W / 2, right - tw / 2);
        fill_rect(r_, center - tw / 2, y, tw, 60, {0, 0, 0, std::uint8_t(al * 3 / 4)});
        rect(r_, center - tw / 2, y, tw, 60, with_alpha(col, al));
        text(r_, center - text_w(top, heading) / 2, y + 10, top, with_alpha(col, al), heading);
        text(r_, center - text_w(sub, 1.5f) / 2, y + 40, sub, {235, 235, 235, al}, 1.5f);
    };
    banner(banner_title_, banner_line_, banner_ours_ ? Rgba{120, 190, 255} : Rgba{255, 110, 100}, now_s - announce_t_);
    // sky banners sit lower so both can show
    std::erase_if(sky_banners_, [&](const SkyBanner& b) { return now_s - b.born > 6; });
    if (!sky_banners_.empty()) {
        const SkyBanner& b = sky_banners_.front();
        const double age = now_s - b.born;
        const std::uint8_t al = std::uint8_t(std::clamp(255.0 * std::min(1.0, (6 - age) * 2), 0.0, 255.0));
        const std::string t = tr("THE SKY CHANGES") + ": " + b.name;
        const float tw = std::max(text_w(t, 2.f), text_w(b.detail, 1.2f)) + 40;
        fill_rect(r_, (W - tw) / 2, 190, tw, 48, {0, 0, 0, std::uint8_t(al * 3 / 4)});
        rect(r_, (W - tw) / 2, 190, tw, 48, with_alpha(b.colour, al));
        text(r_, (W - text_w(t, 2.f)) / 2, 198, t, with_alpha(b.colour, al), 2.f);
        text(r_, (W - text_w(b.detail, 1.2f)) / 2, 222, b.detail, {235, 235, 235, al}, 1.2f);
    }

    // [U-263] the events window: button under the sky box, the whole match's announcements
    if (!ui_ || show_shop_ || show_score_) return;
    Ui& ui = *ui_;
    if (button(r_, ui, W - 92, 4, 86, 16, show_events_ ? tr("events ▴") : tr("events ▾"), show_events_)) show_events_ = !show_events_;
    if (show_events_) {  // drawn over the kill feed while open
        const float x = W - 470, w = 462;
        float y = 86;
        const std::size_t n = std::min<std::size_t>(net.announces.size(), std::min(24, std::max(0, int((view_.sh - y - 28) / 14))));
        fill_rect(r_, x, y, w, float(n) * 14 + 22, {0, 0, 0, 215});
        rect(r_, x, y, w, float(n) * 14 + 22, {120, 120, 150});
        text(r_, x + 6, y + 5, tr("Events this match (newest first)"), {255, 230, 150});
        y += 18;
        for (std::size_t i = 0; i < n; ++i) {
            const LocalAnnounce& la = net.announces[net.announces.size() - 1 - i];
            std::string title, line, voice;
            announce_text(net, la.a, title, line, voice);
            const std::int64_t at = net.cur.now_ms - std::int64_t((now_s - la.born) * 1000);
            text(r_, x + 6, y + 2, fit_text(std::format("{}  {}  {}", mmss2(at), title, line), w - 12),
                 la.a.team == net.my_team ? Rgba{150, 200, 255} : Rgba{255, 150, 140});
            y += 14;
        }
        mouse_on_hud_ |= hover(ui, x, 86, w, y - 86);
    }
}

// ---------------------------------------------------------------- death recap [U-262]
// the skill behind a recap hit (the attacker's champion + slot + its picks), or nullptr
const SkillDef* GameView::recap_skill(NetClient& net, const net::NetRecapHit& h, bool mine) const {
    if (DmgFrom(h.from) != DmgFrom::Skill) return nullptr;
    if (mine) return skill_of(net, h.slot);  // [U-655] my own skill on that key
    const auto r = net.roster.find(h.src);
    if (r == net.roster.end()) return nullptr;
    const ChampionDef& c = champions()[std::size_t(std::max<int>(0, r->second.champ))];
    if (const SkillDef* a = aspect_skill(r->second.champ, h.slot, r->second.loadout.aspects)) return a;  // [U-680] [fin-aspects] as their aspects made it
    switch (h.slot) {
        case 0: return &c.p;
        case 1: return r->second.q >= 0 && r->second.q < int(q_options().size()) ? &q_options()[std::size_t(r->second.q)] : nullptr;
        case 2: return &c.w;
        case 3: return &c.e;
        case 4: return &c.r;
        case 5: return &c.t;
        case 6: return &c.y;
        case 7: return r->second.f >= 0 ? &specials()[std::size_t(r->second.f)] : nullptr;
        case 8: return r->second.g >= 0 ? &specials()[std::size_t(r->second.g)] : nullptr;
        default: return nullptr;
    }
}

// [U-335] the icon of a recap row: skill icon, item icon, else the icon of the source kind (icons/sources/<kind>.png)
SDL_Texture* GameView::recap_icon(NetClient& net, const net::NetRecapHit& h, bool mine) {
    if (const SkillDef* d = recap_skill(net, h, mine))
        if (SDL_Texture* t = res_.skill_icon(d->name)) return t;
    if (DmgFrom(h.from) == DmgFrom::Item && held_item_visible(h.item)) return res_.item_icon(kItems[std::size_t(h.item)].icon.empty() ? kItems[std::size_t(h.item)].name : kItems[std::size_t(h.item)].icon);  // ([U-656])
    static const char* kSrc[] = {"other", "autoattack", "skill", "item", "passive", "burn", "keystone", "combo", "chain", "turret", "minion", "monster",
                                 "turret"};  // ([U-710] a fountain: the turret's picture)
    const int f = std::min<int>(h.from, int(std::size(kSrc)) - 1);
    if (DmgFrom(h.from) == DmgFrom::Auto && UnitKind(h.src_kind) != UnitKind::Champion)  // minions / monsters / turrets hitting
        return res_.texture(std::format("icons/sources/{}.png", UnitKind(h.src_kind) == UnitKind::Turret ? "turret" : UnitKind(h.src_kind) == UnitKind::Minion ? "minion" : "monster"));
    return res_.texture(std::format("icons/sources/{}.png", kSrc[f]));
}

std::string GameView::recap_source(NetClient& net, const net::NetRecapHit& h, bool mine) const {
    switch (DmgFrom(h.from)) {
        case DmgFrom::Auto: return tr("Autoattack");
        case DmgFrom::Burn:  // ([fin-bending] [U-59][U-614] the sub-element tells the kind of damage over time)
            if (league_combat()) return tr("Damage over time");
            return SubElement(h.sub) == SubElement::Physical ? tr("Bleeding (damage over time)")
                 : SubElement(h.sub) == SubElement::Ice    ? tr("Frostbite (damage over time)") : tr("Burn (damage over time)");
        case DmgFrom::Keystone: return tr("Keystone");
        case DmgFrom::Combo: return tr("Element combo");
        case DmgFrom::Chain: return tr("Lightning through water");
        case DmgFrom::Turret: return tr("Turret shot");
        case DmgFrom::Minion: return tr("Minion");
        case DmgFrom::Monster: return tr("Monster");
        case DmgFrom::Fountain: return tr("Fountain");  // [U-710]
        case DmgFrom::Item: return held_item_visible(h.item) ? tr(kItems[std::size_t(h.item)].name) : tr("Item");
        case DmgFrom::Passive: return tr("Passive");
        case DmgFrom::Skill: {
            const SkillDef* d = recap_skill(net, h, mine);
            // [U-680] [fin-aspects] the aspects that changed that skill, by name
            std::string asp;
            if (const auto r = net.roster.find(mine ? net.my_unit : h.src); r != net.roster.end() && r->second.champ >= 0 && r->second.champ < int(champions().size()))
                for (int i = 0; i < kAspectOptions; ++i)
                    if ((aspects_on_slot(champions()[std::size_t(r->second.champ)], h.slot, r->second.loadout.aspects) >> i) & 1)
                        asp += (asp.empty() ? " · " : ", ") + tr(champions()[std::size_t(r->second.champ)].aspects[std::size_t(i)].name);
            return std::format("{} [{}]{}", d ? tr(d->name) : tr("Skill"), key_of_slot(h.slot), asp);
        }
        default: return tr("Other");
    }
}

// [U-302] who dealt a recap hit: a known champion by name, else what it was when it hit (never "unknown")
std::string GameView::recap_who(NetClient& net, const net::NetRecapHit& h) const {
    if (net.roster.contains(h.src)) return unit_label(net, h.src);
    switch (UnitKind(h.src_kind)) {
        case UnitKind::Minion: {
            static const char* kM[] = {"melee", "ranged", "siege", "super"};
            return std::format("{} ({})", tr("minion"), tr(kM[std::min<int>(h.src_extra, 3)]));
        }
        case UnitKind::Turret: return tr("turret");
        case UnitKind::Inhibitor: return tr("inhibitor");
        case UnitKind::Nexus: return tr("Nation Shrine");
        case UnitKind::Monster:
        case UnitKind::Boss: return tr(net::kMobNames[std::min<int>(h.src_extra, int(std::size(net::kMobNames)) - 1)]);
        case UnitKind::Champion: return h.src_extra < champions().size() ? tr(champions()[h.src_extra].name) : tr("champion");
        default: return DmgFrom(h.from) == DmgFrom::Burn ? tr("fire") : tr("the world");
    }
}

// [U-626] (a test) a recap of hits by the first enemy champions: autoattacks, skills, a burn and a stun; [U-655] two of them
// hit me (the first is the killer), and my own hits on them
void GameView::test_recap(NetClient& net) {
    if (!net.recap.hits.empty()) return;
    int n = 0;
    for (const auto& [id, e] : net.roster) {
        if (e.team == net.my_team || n >= 2) continue;
        if (n++ == 0) net.recap.killer = id;
        net.recap.born = 0;
        const auto hit = [&](int i, bool mine) {
            net::NetRecapHit h{};
            h.before_ms = 4'000 - i * 450 - (mine ? 200 : 0) - (n - 1) * 300, h.src = id, h.src_kind = std::uint8_t(UnitKind::Champion), h.src_extra = std::uint16_t(e.champ), h.cc = 255;
            h.from = std::uint8_t(i % 3 == 0 ? DmgFrom::Auto : i % 3 == 1 ? DmgFrom::Skill : DmgFrom::Burn);
            h.slot = std::uint8_t(1 + i % 4), h.physical = i % 3 == 0, h.sub = std::uint8_t(champions()[std::size_t(e.champ)].w.sub);
            h.amount = (60 + i * 15) / n / (mine ? 2 : 1), h.pre = h.amount * 3 / 2, h.pre_pen = h.amount * 4 / 3, h.shielded = i == 4 ? 40 : 0, h.item = -1;
            if (mine) h.from = std::uint8_t(i % 2 ? DmgFrom::Skill : DmgFrom::Auto), h.physical = i % 2 == 0;  // (my skills: Q, E)
            return h;
        };
        for (int i = 0; i < 9 / n; ++i) net.recap.hits.push_back(hit(i, false));
        for (int i = 0; i < 5; ++i) net.recap.dealt.push_back(hit(i, true));
        net::NetRecapHit cc{};
        cc.before_ms = 2'000, cc.src = id, cc.src_kind = std::uint8_t(UnitKind::Champion), cc.src_extra = std::uint16_t(e.champ), cc.cc = 0, cc.cc_cs = 150, cc.item = -1;
        if (n == 1) net.recap.hits.push_back(cc);
    }
    std::ranges::sort(net.recap.hits, std::greater{}, &net::NetRecapHit::before_ms);
}

void GameView::draw_death_recap(NetClient& net, double now_s) {
    (void)now_s;
    const DeathRecapView& rc = net.recap;
    if (rc.born < 0 || rc.hits.empty() || !ui_) return;
    Ui& ui = *ui_;
    const float W = view_.sw, H = view_.sh;
    // [U-655] who: a champion by its id, any other unit by what it was ("minion (melee)", "turret" …); one can be picked
    const auto who_key = [&](const net::NetRecapHit& h) { return net.roster.contains(h.src) ? std::format("#{}", h.src) : recap_who(net, h); };
    if (recap_pick_born_ != rc.born) recap_pick_.clear(), recap_pick_born_ = rc.born;  // a new death: everybody
    const auto picked = [&](const net::NetRecapHit& h) { return recap_pick_.empty() || who_key(h) == recap_pick_; };
    const bool league = league_combat();
    const auto magic_icon = stat_icon(league ? StatKey::AbilityPower : StatKey::ElementalPower);
    const auto magic_label = tr(league ? "magic" : "elemental");
    const auto true_label = tr(league ? "true damage" : "true / absolute");
    // totals by damage type (of everybody, or of the picked one)
    struct Sum {
        std::int64_t total = 0, phys = 0, dot = 0, shielded = 0, pre = 0, pre_pen = 0, truedmg = 0;  // [U-492]
    };
    const auto sum = [&](const std::vector<net::NetRecapHit>& list, bool only_picked) {
        Sum s;
        for (const auto& h : list) {
            if (h.cc != 255 || (only_picked && !picked(h))) continue;
            s.total += h.amount, s.shielded += h.shielded;
            s.pre += h.pre, s.pre_pen += h.pre_pen, s.truedmg += h.dtype ? h.amount : 0;
            if (h.physical && !(league && h.dtype)) s.phys += h.amount;
            if (DmgFrom(h.from) == DmgFrom::Burn) s.dot += h.amount;
        }
        return s;
    };
    const auto magic = [league](const Sum& s) { return s.total - s.phys - (league ? s.truedmg : 0); };
    const Sum all = sum(rc.hits, false), mine = sum(rc.dealt, false);
    const float span_s = float(rc.hits.front().before_ms) / 1000.f;
    std::string killer_name = unit_label(net, rc.killer);  // [U-302] from the hits when the killer is not known on screen
    std::string killer_key = std::format("#{}", rc.killer);
    bool killer_hit = false;
    for (const auto& h : rc.hits)
        if (h.src == rc.killer) killer_name = recap_who(net, h), killer_key = who_key(h), killer_hit = true;
    if (!killer_hit && !net.roster.contains(rc.killer))  // [U-363] never "unknown": the last hit's source
        killer_name = recap_who(net, rc.hits.back()), killer_key = who_key(rc.hits.back());
    // short line under "respawn in"
    // [U-626] each kind of damage with its icon
    const auto me = net.roster.find(net.my_unit);  // [avl-b6] [U-719] a spirit champion is driven back, not killed
    const bool spirit = me != net.roster.end() && me->second.champ >= 0 && me->second.champ < int(champions().size()) && champions()[std::size_t(me->second.champ)].spirit_return;
    const std::string line = std::format("{} {} — {} {} {:.1f} s ({}{} {}, {}{} {}, {}{} {})", spirit ? tr("Driven back by") : tr("Killed by"), killer_name, all.total, tr("damage in"), span_s,
                                         stat_icon(StatKey::Attack), all.phys, tr("physical"), magic_icon, magic(all), magic_label,
                                         stat_icon(league ? StatIcon::TrueDamage : StatIcon::DamageOverTime), league ? all.truedmg : all.dot, league ? true_label : tr("over time"));
    // [U-592] only between the portrait columns (126 px each side): at 1280 x 720 "Killed by" and the end ran under them
    const float room = W - 2 * 130;
    const float ls = text_w(line, 1.5f) > room ? 1.f : 1.5f;
    const std::string line_fit = fit_text(line, room, ls);
    text(r_, (W - text_w(line_fit, ls)) / 2, H * 0.3f - 18, line_fit, {255, 220, 200}, ls);
    if (button(r_, ui, W / 2 - 90, H * 0.3f + 2, 180, 22, show_recap_ ? tr("Hide death recap") : tr("Death recap ▸"), show_recap_)) show_recap_ = !show_recap_;
    {  // [U-655] what I dealt before I died: in all, and to my killer
        std::int64_t to_killer = 0;
        for (const auto& h : rc.dealt) to_killer += who_key(h) == killer_key ? h.amount : 0;
        text(r_, W / 2 + 98, H * 0.3f + 9, trf("You dealt {}{} (to {}: {})", stat_icon(StatKey::DamageDealt), mine.total, killer_name, to_killer), {200, 230, 255});
    }
    if (!show_recap_) return;

    // full window: [U-655] the players / units involved (pick one), one row per (source unit, what) with a bar, my own hits
    // (to whom, with what), then a timeline graph
    struct Who {
        std::string key, name;
        std::int64_t taken = 0, dealt = 0;
    };
    std::vector<Who> whos;
    const auto who_of = [&](const net::NetRecapHit& h) -> Who& {
        const std::string k = who_key(h);
        auto it = std::ranges::find(whos, k, &Who::key);
        if (it == whos.end()) whos.push_back({k, recap_who(net, h)}), it = whos.end() - 1;
        return *it;
    };
    for (const auto& h : rc.hits) who_of(h).taken += h.cc == 255 ? h.amount : 0;
    for (const auto& h : rc.dealt) who_of(h).dealt += h.amount;
    std::ranges::stable_sort(whos, [&](const Who& a, const Who& b) { return (a.key == killer_key) > (b.key == killer_key) || ((a.key == killer_key) == (b.key == killer_key) && a.taken > b.taken); });
    if (!recap_pick_.empty() && std::ranges::find(whos, recap_pick_, &Who::key) == whos.end()) recap_pick_.clear();
    struct Row {
        std::string key, who, what;  // ([U-655] by who_key: the turrets / minions of one kind in one row, as in the list above)
        net::NetRecapHit first{};
        std::int64_t dmg = 0, shield = 0;
        int hits = 0;
        bool physical = false;
        std::uint8_t sub = 0;
    };
    const auto rows_of = [&](const std::vector<net::NetRecapHit>& list, bool mine_list) {
        std::vector<Row> rows;
        for (const auto& h : list) {
            if (h.cc != 255 || !picked(h)) continue;
            const std::string what = recap_source(net, h, mine_list);
            const std::string key = who_key(h);
            auto it = std::ranges::find_if(rows, [&](const Row& r) { return r.key == key && r.what == what &&
                (!league || (r.first.dtype == h.dtype && (h.dtype || r.first.physical == h.physical))); });
            if (it == rows.end()) rows.push_back({key, recap_who(net, h), what, h, 0, 0, 0, h.physical != 0, h.sub}), it = rows.end() - 1;
            it->dmg += h.amount;
            it->shield += h.shielded;
            ++it->hits;
        }
        std::ranges::sort(rows, std::greater{}, &Row::dmg);
        return rows;
    };
    const std::vector<Row> rows = rows_of(rc.hits, false), my_rows = rows_of(rc.dealt, true);
    std::vector<std::string> ccs;  // [U-343] crowd control lines
    for (const auto& h : rc.hits)
        if (h.cc != 255 && picked(h) && ccs.size() < 6) ccs.push_back(std::format("{} {:.1f} s — {}", tr(h.cc == 254 ? "displaced" : status_name(h.cc)), h.cc_cs / 100.0, recap_who(net, h)));
    const Sum got = sum(rc.hits, true), gave = sum(rc.dealt, true);
    const float w = 640, x = (W - w) / 2;
    float y = H * 0.3f + 30;  // [U-430] higher: the bottom HUD stays readable
    // the buttons of the players / units (as many rows as they need)
    std::vector<std::pair<std::string, float>> tabs{{tr("Everybody"), 0.f}};
    for (const Who& o : whos)
        tabs.push_back({std::format("{}{} {}{} / {}{}", o.key == killer_key ? tr("killer") + ": " : std::string(), o.name, stat_icon(StatIcon::DamageTaken), o.taken, stat_icon(StatKey::DamageDealt), o.dealt), 0.f});
    float tx = 0;
    int tab_rows = 1;
    for (auto& [label, bw] : tabs) {
        bw = std::min(w - 20, text_w(label) + 16);
        if (tx > 0 && tx + bw > w - 20) tx = 0, ++tab_rows;
        tx += bw + 4;
    }
    const int taken_rows = int(std::min<std::size_t>(rows.size(), 8)), dealt_rows = int(std::min<std::size_t>(my_rows.size(), 6));
    const float cc_h = ccs.empty() ? 0.f : 18.f + float(ccs.size()) * 14.f;
    const float h_total = 40 + float(tab_rows) * 24 + 18 + float(taken_rows) * 20 + 22 + float(dealt_rows) * 20 + cc_h + 110;
    fill_rect(r_, x, y, w, h_total, {6, 6, 12, 240});
    rect(r_, x, y, w, h_total, {200, 120, 100});
    text(r_, x + 10, y + 8, std::format("{} — {}{} {}  ({}{} {})", tr("Death recap"), stat_icon(StatIcon::DamageTaken), all.total, tr("damage taken"), stat_icon(StatIcon::Shield), all.shielded, tr("absorbed by shields")),
         {255, 230, 200}, 1.4f);
    y += 32;
    // [U-492] LoL-style: before defences → what penetration added → after (+ true / absolute damage) — of the picked one
    text(r_, x + 10, y - 6, std::format("{} {}   {} {}{}   {} {}   {} {}{}   {} {}{}", tr("pre-mitigation"), got.pre, tr("without penetration"), stat_icon(league ? StatKey::MagicPen : StatKey::ElementalPenetration), got.pre_pen,
                                        tr("post-mitigation"), got.total, tr("mitigated"), stat_icon(StatIcon::Mitigated), std::max<std::int64_t>(0, got.pre - got.total), true_label, stat_icon(StatIcon::TrueDamage), got.truedmg),
         {200, 200, 220});
    y += 10;
    tx = 0;  // [U-655] pick a player / unit: its damage to me and mine to it (an assist list)
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        const auto& [label, bw] = tabs[i];
        if (tx > 0 && tx + bw > w - 20) tx = 0, y += 24;
        const std::string key = i == 0 ? std::string() : whos[i - 1].key;
        if (button(r_, ui, x + 10 + tx, y, bw, 21, label, recap_pick_ == key)) recap_pick_ = key;
        tx += bw + 4;
    }
    y += 26;
    text(r_, x + 10, y, fit_text(std::format("{}: {}{} {} ({}{} {}, {}{} {}, {}{} {})", recap_pick_.empty() ? tr("Damage taken from everybody") : tr("Damage taken from this one"), stat_icon(StatIcon::DamageTaken),
                                             got.total, tr("in all"), stat_icon(StatKey::Attack), got.phys, tr("physical"), magic_icon, magic(got), magic_label,
                                             stat_icon(league ? StatIcon::TrueDamage : StatIcon::DamageOverTime), league ? got.truedmg : got.dot, league ? true_label : tr("over time")), w - 20),
         {255, 220, 200});
    y += 16;
    auto colour_of = [](bool physical, std::uint8_t sub) {
        if (physical) return Rgba{255, 150, 60};
        switch (base_element(SubElement(sub))) {
            case Element::Water: return Rgba{80, 170, 255};
            case Element::Earth: return Rgba{205, 165, 95};
            case Element::Fire: return Rgba{255, 90, 50};
            case Element::Air: return Rgba{220, 230, 240};
            default: return Rgba{200, 200, 200};
        }
    };
    const std::int64_t top = std::max<std::int64_t>({1, rows.empty() ? 0 : rows.front().dmg, my_rows.empty() ? 0 : my_rows.front().dmg});
    // [fin-lang] the "what" column (the skill and its aspects) is as wide as its longest line needs, up to 250: the bars give way
    float what_w = 152;
    for (const auto* list : {&rows, &my_rows})
        for (const Row& r : *list) what_w = std::max(what_w, std::min(250.f, text_w(r.what)));
    float who_w = 170;  // the "who" column too (a champion with its name in brackets)
    for (const auto* list : {&rows, &my_rows})
        for (const Row& r : *list) who_w = std::max(who_w, std::min(250.f, text_w(r.who)));
    const float dx = who_w - 170;
    float mx = ui.mx, my = ui.my;
    if (const char* hv = std::getenv("EM_RECAP_HOVER")) std::sscanf(hv, "%f,%f", &mx, &my);  // (a test: the mouse rests there)
    std::string tip_full;  // [final-look] the full skill text of a cut row (aspects make it long), shown at the mouse
    const auto draw_rows = [&](const std::vector<Row>& list, int n, bool mine_list) {
        for (int i = 0; i < n; ++i) {
            const Row& r = list[std::size_t(i)];
            text_fit(r_, x + 10, y + 5, r.who, who_w, mine_list ? Rgba{200, 230, 255} : Rgba{230, 230, 240});
            if (SDL_Texture* ic = recap_icon(net, r.first, mine_list)) {  // [U-335]
                const SDL_FRect d{x + 182 + dx, y + 1, 18, 18};
                SDL_RenderTexture(r_, ic, nullptr, &d);
            }
            text_fit(r_, x + 204 + dx, y + 5, r.what, what_w, {210, 210, 220});
            if (text_w(r.what) > what_w && mx >= x && mx < x + 204 + dx + what_w && my >= y && my < y + 20) tip_full = r.what;  // [final-look] still cut: all of it at the mouse
            const float bar_x = x + 210 + dx + what_w, bw = std::max(40.f, 200.f - (what_w - 152) - dx) * float(r.dmg) / float(top);
            fill_rect(r_, bar_x, y + 3, bw, 13, league ? (r.first.dtype ? Rgba{220, 230, 240} : r.physical ? Rgba{255, 150, 60} : Rgba{80, 170, 255})
                                                          : colour_of(r.physical, r.sub));
            text(r_, bar_x + 6 + bw, y + 5, std::format("{}{}  ({}×){}", league && r.first.dtype ? stat_icon(StatIcon::TrueDamage)
                                                      : !league && DmgFrom(r.first.from) == DmgFrom::Burn ? stat_icon(StatIcon::DamageOverTime)
                                                      : r.physical ? stat_icon(StatKey::Attack) : magic_icon, r.dmg, r.hits,
                                                      r.shield ? std::format(" +{}{} {}", stat_icon(StatIcon::Shield), r.shield, tr("shield")) : ""), {255, 255, 255});
            y += 20;
        }
    };
    draw_rows(rows, taken_rows, false);
    // [U-655] my damage before I died: to the picked one (or to everybody), by type and by skill / autoattack
    y += 4;
    text(r_, x + 10, y, fit_text(std::format("{}: {}{} ({}{} {}, {}{} {}, {}{} {})", recap_pick_.empty() ? tr("Your damage before you died") : tr("Your damage to this one"), stat_icon(StatKey::DamageDealt),
                                             gave.total, stat_icon(StatKey::Attack), gave.phys, tr("physical"), magic_icon, magic(gave), magic_label,
                                             stat_icon(StatIcon::TrueDamage), gave.truedmg, true_label), w - 20),
         {200, 230, 255});
    y += 18;
    draw_rows(my_rows, dealt_rows, true);
    if (!ccs.empty()) {  // [U-343]
        y += 4;
        text(r_, x + 10, y, tr("Crowd control on you:"), {255, 220, 150});
        y += 14;
        for (const std::string& l : ccs) {
            text(r_, x + 20, y, fit_text(l, w - 30), {230, 210, 255});
            y += 14;
        }
    }
    // timeline: damage per 0.5 s before the death, stacked by type (physical / element colours) — of the picked one
    y += 8;
    text(r_, x + 10, y, tr("Timeline (left = start of the fight, right = death)"), {200, 200, 210});
    y += 14;
    const int buckets = std::clamp(int(span_s * 2) + 1, 4, 60);
    const float gw = w - 20, bwid = gw / float(buckets), gh = 70;
    std::vector<std::array<std::int64_t, 6>> b(std::size_t(buckets), std::array<std::int64_t, 6>{});  // physical, water, earth, fire, air, other
    std::int64_t bmax = 1;
    for (const auto& h : rc.hits) {
        if (!picked(h)) continue;
        const float from_start = span_s - float(h.before_ms) / 1000.f;
        const int bi = std::clamp(int(from_start * 2), 0, buckets - 1);
        const int ty = league ? (h.dtype ? 4 : h.physical ? 0 : 1) : h.physical ? 0 : 1 + std::min(4, int(base_element(SubElement(h.sub))));
        b[std::size_t(bi)][std::size_t(ty)] += h.amount;
    }
    for (const auto& col : b) {
        std::int64_t s = 0;
        for (auto v : col) s += v;
        bmax = std::max(bmax, s);
    }
    fill_rect(r_, x + 10, y, gw, gh, {20, 20, 30, 255});
    const Rgba kCols[] = {{255, 150, 60}, {80, 170, 255}, {205, 165, 95}, {255, 90, 50}, {220, 230, 240}, {200, 200, 200}};
    for (int i = 0; i < buckets; ++i) {
        float yy = y + gh;
        for (int t = 0; t < 6; ++t) {
            const float hh = gh * float(b[std::size_t(i)][std::size_t(t)]) / float(bmax);
            if (hh <= 0) continue;
            fill_rect(r_, x + 10 + float(i) * bwid + 1, yy - hh, bwid - 2, hh, kCols[t]);
            yy -= hh;
        }
    }
    mouse_on_hud_ |= hover(ui, x, H * 0.3f + 30, w, h_total);
    if (!tip_full.empty()) {  // [final-look] a cut row shows all of it
        const float tw = text_w(tip_full) + 16;
        const float tx = std::min(mx + 14.f, view_.sw - tw - 4.f), ty = my + 16.f;
        fill_rect(r_, tx, ty, tw, 22, {12, 12, 22, 245});
        rect(r_, tx, ty, tw, 22, {200, 190, 255});
        text(r_, tx + 8, ty + 5, tip_full, {235, 235, 245});
    }
}

}  // namespace em
