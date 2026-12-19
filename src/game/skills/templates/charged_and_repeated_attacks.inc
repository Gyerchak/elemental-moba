add("@locus", "You plant yourself for 6 s: +400 skill range and +20 % magic penetration", [&](SkillDef& s) {  // (Xerath old W-like)
    none(s);
    s.kind = SkillKind::Haste, s.cd_ms = 20'000, s.self_cc = StatusKind::Root, s.self_cc_ms = 6'000;
    s.stat_changes[0] = {StatKey::SkillRange, 40'000, false, 1, 1, 6'000}, s.stat_changes[1] = {StatKey::MagicPenPct, 2'000, false, 1, 1, 6'000};
});
add("@charged_lance", "Hold to charge up to 1.5 s: the line grows from 750 to 1 450 long", [](SkillDef& s) {  // (Xerath Q-like)
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 750, s.width = 140, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 75, s.cd_ms = 9'000, s.charge_up_ms = 1'500,
    s.charge_range_pct = 195, s.move = CastMove::Slowed, s.arcane = true;
});
add("@barrage", "Three casts within 10 s: each a blast anywhere up to 5 000 away, 0.6 s after the cast", [](SkillDef& s) {  // (Xerath R-like)
    s.kind = SkillKind::Burst, s.range = 5'000, s.radius = 200, s.delay_ms = 600, s.dmg = 150, s.dmg_rank = 50, s.ad = 0, s.ap = 45, s.casts = 3, s.recast_ms = 10'000,
    s.cd_ms = 120'000, s.ultimate = true, s.arcane = true;
});
add("@sweeping_rush", "A dash through enemies: the ones on its way are knocked up and pulled along to its end", [](SkillDef& s) {  // (Yone R-like)
    s.kind = SkillKind::Dash, s.range = 1'000, s.width = 225, s.speed = 2'000, s.cast_ms = 750, s.dmg = 200, s.dmg_rank = 200, s.ad = 80, s.cd_ms = 120'000,
    s.ultimate = true, s.pass_units = true, s.cc = StatusKind::Airborne, s.cc_ms = 750, s.knock = 350;  // (the push goes the dash's way: to its end)
});
