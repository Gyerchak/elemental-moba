// Vision [X-10], light [U-25][U-116..U-118][X-60][X-65][X-85] and the senses that are not vision:
// seismic [U-142], heat [U-143], Wind Sense for skills [U-141]. Senses NEVER reveal a unit; they only
// make waves (position, no identity). Things already in vision make no waves.
#include <algorithm>

#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"

namespace em {

// [U-514] one ember per spot: a new one close to an old one renews it instead of stacking
void World::add_glow(std::int32_t x, std::int32_t y, std::int32_t radius, std::uint8_t strength, std::int64_t ms) {
    if (radius <= 0 || ms <= 0) return;
    for (TimedLight& g : glows)
        if (dist2(g.l.x, g.l.y, x, y) <= 48 * 48) {
            g.l.radius = std::max(g.l.radius, radius), g.l.strength = std::max(g.l.strength, strength);
            g.until = std::max(g.until, now_ms + ms), g.born = now_ms;
            return;
        }
    if (glows.size() >= elements::kMaxGlows) glows.erase(glows.begin());
    glows.push_back({{x, y, radius, strength}, now_ms + ms, now_ms});
}

void World::step_lights() {
    lights_tick = tick;
    lights.clear();
    const bool night = vision_range_pct(sky) < 100;
    for (const Effect& e : fx) {
        if (e.dead || e.light <= 0) continue;
        if (e.kind == FxKind::Lantern) {
            lights.push_back({e.ux(), e.uy(), e.light, 100});
            continue;
        }
        lights.push_back({e.ux(), e.uy(), e.light, 90});
    }
    for (const Unit& u : units) {
        if (!u.alive) continue;
        // [X-85] structures carry braziers so lanes are not pitch black at new moon
        if (u.is_structure() && u.kind != UnitKind::Inhibitor) lights.push_back({u.ux(), u.uy(), 420, 80});
        // [X-65] firebenders glow at night (2 cells): see more, but are easier to spot
        if (u.kind != UnitKind::Champion) continue;
        const bool firebender = champions()[std::size_t(u.champ)].element == Element::Fire;
        // [U-228][U-244] light you carry (only matters at night): Fire in Hand > lantern > firebender glow [X-65]
        if (night && has_passive(u, PassiveId::FireInHand)) lights.push_back({u.ux(), u.uy(), elements::kFireInHandLight, 100});
        else if (night && has_passive(u, PassiveId::Lantern)) lights.push_back({u.ux(), u.uy(), elements::kLanternLight, 85});
        else if (night && firebender) lights.push_back({u.ux(), u.uy(), elements::kFirebenderGlow, 100});
        // [U-244] every fire skill lights the caster while it is being cast
        if (u.casting && u.skill[u.cast.slot] && fire_family(u.skill[u.cast.slot]->sub))
            lights.push_back({u.ux(), u.uy(), elements::kFireCastLight, 100});
    }
    // [U-256] afterglows + burning trees
    // [U-514] remaining fire on the ground: it shrinks and dims slowly, faster at the very end
    std::erase_if(glows, [&](const TimedLight& g) { return g.until <= now_ms; });
    for (const TimedLight& g : glows) {
        const std::int64_t life = std::max<std::int64_t>(1, g.until - g.born), left = g.until - now_ms;
        const std::int64_t q = left * 100 / life;                                  // 100 new … 0 gone
        const std::int64_t eased = q * (200 - q) / 100;                            // stays bright first, fades at the end
        lights.push_back({g.l.x, g.l.y, std::int32_t(g.l.radius * (45 + 55 * eased / 100) / 100), std::uint8_t(g.l.strength * eased / 100)});
    }
    // [U-256] magma glows (scanned every 2 s: magma changes slowly)
    if (now_ms - lava_lights_ms_ >= 2'000) {
        lava_lights_ms_ = now_ms;
        lava_lights_.clear();
        for (int y = 1; y < kGridSize; y += 3)
            for (int x = 1; x < kGridSize; x += 3)
                if (grid.at(x, y).surface() == Surface::Magma) lava_lights_.push_back({x * kCellUnits + 16, y * kCellUnits + 16, 110, 75});
    }
    lights.insert(lights.end(), lava_lights_.begin(), lava_lights_.end());
    light.clear();
    for (const LightOut& l : lights) light.add(LightSource{l.x, l.y, l.radius, l.strength}, grid);
}

void World::step_vision(int only_team) {
    const int ambient = vision_range_pct(sky);
    const MapRules rules = cur_rules();  // [U-578] the map's (or its game version's) vision range and shape
    if (only_team <= 0) cloud_mask(clouds, cloud_cells), mask_clouds_ = clouds;  // [U-241] steam / smoke / sand / snow block vision for both teams
    for (int t = 0; t < modes.teams; ++t) {  // ([U-695] every team of the match)
        if (only_team >= 0 && t != only_team) continue;  // [U-287] one team per tick: no 4 ms tick
        const Team team = team_of_index(t);
        std::vector<Viewer> vs;
        const bool blind_misses = allows(Mech::BlindMiss);
        std::vector<std::size_t> still_at;  // [U-592] structures: their cached rays (indices: the list may grow meanwhile)
        for (const Unit& u : units) {
            if (!u.alive || u.team != team) continue;
            if (u.still == kStillMode && !u.sight) continue;  // no minimum sight circle for a point with vision disabled
            if (u.st.has(StatusKind::Blind) && !blind_misses) continue;  // [U-160] blinded: sees nothing, relies on hearing / senses ([U-694] League: its autoattacks miss instead)
            if (u.disabled_until > now_ms) continue;     // [sec-vision] a disabled ward sees nothing
            if (const WardDef* w = ward_def_of(u.ward_id); w && w->brush) {  // [sec-vision] a sight spot that sees into bushes
                vs.push_back(Viewer{.x = u.ux(), .y = u.uy(), .sight = u.sight, .open = true});
                continue;
            }
            if (u.sweep_until > now_ms) vs.push_back(Viewer{.x = u.ux(), .y = u.uy(), .sight = u.tsight, .open = true});  // [sec-vision] a sweeper drone sees its circle
            std::int32_t s = u.sight * rules.vision_pct / 100;  // [U-578]
            if (const std::int32_t ns = u.st.value(StatusKind::Nearsight); ns > 0) s = s * std::max(0, 100 - ns) / 100;  // [U-614] sight shrunk
            Viewer v{u.ux(), u.uy(), std::max(64, s)};
            if (u.is_structure() || u.kind == UnitKind::Inhibitor) {  // [U-592]
                auto it = std::ranges::find(vision_cache_, u.id, &VisionCache::unit);
                if (it == vision_cache_.end()) it = vision_cache_.insert(vision_cache_.end(), VisionCache{.unit = u.id});
                // the clouds near it (they block like walls)
                std::uint64_t sig = 1469598103934665603ull;
                for (const Cloud& c : mask_clouds_)
                    if (dist2(c.x, c.y, v.x, v.y) <= std::int64_t(v.sight + c.radius + 2 * kCellUnits) * (v.sight + c.radius + 2 * kCellUnits))
                        for (const std::int64_t x : {std::int64_t(c.x), std::int64_t(c.y), std::int64_t(c.radius), std::int64_t(c.kind)}) sig = (sig ^ std::uint64_t(x)) * 1099511628211ull;
                if (it->v.x != v.x || it->v.y != v.y || it->v.sight != v.sight || it->clouds_sig != sig) it->v = v, it->clouds_sig = sig, it->valid = false;
                still_at.push_back(std::size_t(it - vision_cache_.begin()));
                continue;
            }
            if (!u.is_structure() && u.kind != UnitKind::Inhibitor) {  // [U-150] living things see with eyes
                const std::int32_t eo = eye_offset(u.body == &kBeastBody, size_pct(u));  // [U-152]
                v.x += u.face.x * eo / kOne;
                v.y += u.face.y * eo / kOne;
                v.fx = u.face.x;
                v.fy = u.face.y;
                v.fov_cos = fov_cos_of_shape(int(rules.vision_shape));  // [U-578]
                v.near = kBodySense;
                v.flying = u.flying();  // [U-696]
            }
            vs.push_back(v);
        }
        for (const Unit& u : units)  // [U-614] League: an enemy shown to my team (a map reveal) is seen where it stands
            if (u.alive && u.team != team && u.shown_until[std::size_t(t)] > now_ms) vs.push_back(Viewer{u.ux(), u.uy(), 160});
        for (const Unit& u : units)  // [sec-vision] [U-688] League: a champion that attacked from fog / a bush is seen around it
            if (u.alive && u.team != team && u.bared_until[std::size_t(t)] > now_ms) vs.push_back(Viewer{u.ux(), u.uy(), u.bared_r[std::size_t(t)] > 0 ? u.bared_r[std::size_t(t)] : kAttackRevealRadius});  // ([U-695])
        for (const auto& wave : fx)
            if (wave.kind == FxKind::Wave && wave.team == team && wave.def && wave.def->wave_sight &&
                !wave.dead && !wave.visual_only && now_ms >= wave.arm_ms)
                vs.push_back(Viewer{wave.ux(), wave.uy(), wave.def->wave_sight});
        for (const ObjVision& ov : obj_.vision)  // [U-689] [sec-epic] the objectives' sight (a Tide Shrine, a Scryer's Bloom, a gloom-touched crab)
            if (ov.team == team && ov.until > now_ms) vs.push_back(Viewer{ov.x, ov.y, ov.sight});
        std::vector<VisionCache*> still;
        for (const std::size_t i : still_at) still.push_back(&vision_cache_[i]);
        // ([final-sim] at most 2 structures' rays built again per step; all of them when the World is made: tick 0)
        vision[std::size_t(t)].set_elevation(elev_.system);  // [U-696]
        vision[std::size_t(t)].compute(grid, vs, light, ambient, &cloud_cells, still, tick == 0 ? -1 : 2, tick);
    }
}

void World::step_senses() {
    // [X-80] seismic every 0.5 s, [X-81] heat every 0.75 s, [X-79] wind every 0.25 s
    const std::int64_t prev_ms = std::int64_t((tick - 1) * 1'000 / cfg.tick_hz);
    auto due = [&](std::int32_t period) { return now_ms / period != prev_ms / period; };
    const bool seis = due(kSeismicPeriodMs), heat = due(kHeatPeriodMs), wind = due(kWindPeriodMs);
    // [U-151] sound: outside vision but inside hearing → sound waves (no identity, a bit off the exact spot)
    if (due(kSoundPeriodMs))
        for (int t = 0; t < modes.teams; ++t) {  // ([U-695] every team of the match)
            const Team team = team_of_index(t);
            auto heard = [&](std::int32_t x, std::int32_t y, std::int64_t range) {
                for (const Unit& h : units)
                    if (h.alive && h.team == team && h.kind == UnitKind::Champion) {
                        const std::int64_t r = has_passive(h, PassiveId::KeenHearing) ? range * kKeenHearingPct / 100 : range;  // [fin-bending] [U-77]
                        if (dist2(h.ux(), h.uy(), x, y) <= r * r) return true;
                    }
                return false;
            };
            for (Unit& o : units) {
                if (!o.alive || o.team == team || o.is_structure() || o.kind == UnitKind::Inhibitor) continue;
                if (now_ms - o.last_move_ms >= 400 || o.st.unsensed(kSenseHearing)) continue;  // [U-466] standing still = silent ([U-614] or unheard)
                const bool loud = o.casting || o.windup_end_ms > 0;  // (moving while casting: a louder wave, same range)
                if (visible_to(team, o)) continue;
                // [U-345] quiet ones are heard from nearer
                if (!heard(o.ux(), o.uy(), std::int64_t(kHearRange) * std::clamp(10'000 - o.stats.quiet, 0, 10'000) / 10'000)) continue;
                const std::int32_t jx = std::int32_t(mix_hash(o.id + 9, std::uint32_t(now_ms / 400)) % 81) - 40;
                const std::int32_t jy = std::int32_t(mix_hash(o.id + 99, std::uint32_t(now_ms / 400)) % 81) - 40;
                waves.push_back({{loud ? WaveKind::SoundLoud : WaveKind::Sound, o.ux() + jx, o.uy() + jy}, now_ms, team, 0});
                o.sensed_until[team_slot(team)] = now_ms + 600;  // [U-431]
            }
            for (const Effect& e : fx)  // explosions, fields, storms
                if (!e.dead && e.team != team && (e.kind == FxKind::Burst || e.kind == FxKind::Field || e.kind == FxKind::Tornado) &&
                    !visible_to(team, e) && heard(e.ux(), e.uy(), kHearRange))
                    waves.push_back({{WaveKind::SoundLoud, e.ux(), e.uy()}, now_ms, team, 0});
        }
    // terrain changed by someone's earthbending → bending wave for the OTHER team's seismic senses [U-142]
    for (std::size_t i = 0; i < earth_events.size(); ++i) {
        const auto [cx, cy] = earth_events[i];
        const Team by = earth_event_team[i];
        for (const Unit& s : units) {
            if (!s.alive || s.kind != UnitKind::Champion || s.team == by || !has_passive(s, PassiveId::SeismicSense)) continue;
            if (s.flying() || s.st.has(StatusKind::Airborne) || s.st.has(StatusKind::WaterRide)) continue;  // [U-345] off the ground
            const std::int32_t x = cx * kCellUnits + 16, y = cy * kCellUnits + 16;
            if (dist2(s.ux(), s.uy(), x, y) > std::int64_t(kSeismicRange) * kSeismicRange) continue;
            if (vis(s.team).at_units(x, y)) continue;
            // one wave per 4×4 cell block per tick is enough
            if ((cx % 4) || (cy % 4)) continue;
            waves.push_back({{WaveKind::SeismicBending, x, y}, now_ms, s.team, 0});
        }
    }
    if (!seis && !heat && !wind) return;  // (sound is above)
    for (const Unit& s : units) {
        if (!s.alive || s.kind != UnitKind::Champion) continue;
        // [U-345] seismic sense needs the feet on the ground: nothing while lifted (self, ally or enemy), airborne or riding water
        const bool grounded = !s.flying() && !s.st.has(StatusKind::Airborne) && !s.st.has(StatusKind::WaterRide);
        const bool use_seis = seis && grounded && has_passive(s, PassiveId::SeismicSense);
        const bool use_heat = heat && has_passive(s, PassiveId::HeatSense);
        const bool use_wind = wind && (has_passive(s, PassiveId::WindSense) || s.wind_sense_until > now_ms);  // [U-274]
        if (!use_seis && !use_heat && !use_wind) continue;
        const VisionMap& vis = this->vis(s.team);
        if (use_seis || use_heat) {
            const std::int64_t range = use_seis ? kSeismicRange : kHeatRange;
            for (Unit& o : units) {
                if (!o.alive || o.team == s.team || o.is_structure() || o.kind == UnitKind::Inhibitor) continue;
                if (dist2(o.ux(), o.uy(), s.ux(), s.uy()) > range * range) continue;
                if (visible_to(s.team, o)) continue;  // vision already shows it
                // waves are centred near the unit, not exactly on it ("not seeing directly")
                const std::int32_t jx = std::int32_t(mix_hash(o.id, std::uint32_t(now_ms / 500)) % 49) - 24;
                const std::int32_t jy = std::int32_t(mix_hash(o.id + 77, std::uint32_t(now_ms / 500)) % 49) - 24;
                const bool moving = now_ms - o.last_move_ms < 400;
                if (use_seis && seismic_feels(o.flying(), o.st.has(StatusKind::Airborne), moving) && !o.st.unsensed(kSenseSeismic)) {  // ([U-614])
                    waves.push_back({{WaveKind::Seismic, o.ux() + jx, o.uy() + jy}, now_ms, s.team, 0});
                    o.sensed_until[team_slot(s.team)] = now_ms + 600;  // [U-431]
                }
                if (use_heat && heat_feels(o.st.has(StatusKind::Frozen)) && !o.st.unsensed(kSenseHeat)) {  // ([U-614])
                    waves.push_back({{WaveKind::Heat, o.ux() + jx, o.uy() + jy}, now_ms, s.team, 0});
                    o.sensed_until[team_slot(s.team)] = now_ms + 900;
                }
            }
            if (use_heat)  // enemy fire skills are heat sources too
                for (const Effect& e : fx)
                    if (!e.dead && e.team != s.team && base_element(e.sub) == Element::Fire && !vis.at_units(e.ux(), e.uy()) &&
                        dist2(e.ux(), e.uy(), s.ux(), s.uy()) <= range * range)
                        waves.push_back({{WaveKind::Heat, e.ux(), e.uy()}, now_ms, s.team, 0});
        }
        if (use_wind)  // [U-141] only HOW a skill moves, only for this airbender
            for (const Effect& e : fx) {
                if (e.dead || e.team == s.team || e.kind == FxKind::Steam || e.kind == FxKind::Dropped || e.kind == FxKind::Barrier || e.kind == FxKind::Orb) continue;  // ([U-599] it does not move)
                if (dist2(e.ux(), e.uy(), s.ux(), s.uy()) > std::int64_t(kWindSenseRange) * kWindSenseRange) continue;
                if (visible_to(s.team, e)) continue;
                if (const Unit* ow = find(e.owner); ow && ow->st.unsensed(kSenseWind)) continue;  // [U-614] its skills are not felt
                const Dir d = (e.vx || e.vy) ? dir_of(e.vx, e.vy) : Dir{0, 0};
                waves.push_back({{WaveKind::Wind, e.ux(), e.uy(), d.x, d.y}, now_ms, s.team, s.id});
            }
    }
}

// [U-235] falcons: out → watch (record every 0.25 s what they see) → back → the team replays it as ghosts
void World::step_falcons() {
    const std::int32_t step = kFalconSpeed * 1'000 / std::int32_t(cfg.tick_hz) / 1'000;
    auto fly = [&](FalconRun& f, std::int32_t x, std::int32_t y) {
        const std::int64_t dx = x - f.x, dy = y - f.y, d = isqrt(dx * dx + dy * dy);
        if (d <= step) {
            f.x = x;
            f.y = y;
            return true;
        }
        f.x += std::int32_t(dx * step / d);
        f.y += std::int32_t(dy * step / d);
        return false;
    };
    for (FalconRun& f : falcons) {
        const Unit* owner = find(f.owner);
        switch (f.state) {
            case 0:
                if (fly(f, f.tx, f.ty)) f.state = 1, f.watch_from = now_ms;
                break;
            case 1:
                if ((now_ms - f.watch_from) % kFalconFrameMs < std::int64_t(1'000 / cfg.tick_hz)) {
                    GhostFrame fr;
                    fr.t = now_ms - f.watch_from;
                    for (const Unit& o : units)
                        if (o.alive && !o.is_structure() && o.kind != UnitKind::Inhibitor &&
                            dist2(o.ux(), o.uy(), f.x, f.y) <= std::int64_t(rules::kSightFalcon) * rules::kSightFalcon)
                            fr.units.push_back({o.id, o.champ, std::uint8_t(o.team), std::uint8_t(o.kind), o.ux(), o.uy()});
                    f.frames.push_back(std::move(fr));
                }
                if (now_ms - f.watch_from >= kFalconWatchMs) f.state = 2;
                break;
            case 2:
                if (!owner) {
                    f.state = 4;  // nobody to return to
                    break;
                }
                if (fly(f, owner->ux(), owner->uy())) {
                    f.state = 3;
                    f.replay_from = now_ms;
                    add_feed("A falcon came back — its report is on the map");
                }
                break;
            default: break;
        }
    }
    std::erase_if(falcons, [&](const FalconRun& f) { return f.state == 4 || (f.state == 3 && now_ms - f.replay_from > kFalconWatchMs); });
}

}  // namespace em
