add("@mirror_images", "Two copies of you for 18 s with 30 % of your attack, health and defence (illusions)", [](SkillDef& s) {
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 500, s.cc_val = 10, s.cd_ms = 30'000, s.summon = 2,
    s.summon_ms = 18'000, s.clone = true, s.summon_pct = 30, s.arcane = true;
});
add("@watcher", "Dota- and Smite-like: places a hidden watcher at the point for 90 s: it sees 1 000 around (true sight shows it)", [](SkillDef& s) {
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 500, s.radius = 1'000, s.cast_ms = 0, s.dur_ms = 1, s.cd_ms = 45'000,
    s.summon = 1, s.summon_ms = 90'000, s.ward = true;
});
add("@leap", "Smite-like: a leap to a point over walls and units; it lands with a blast", [](SkillDef& s) {
    s.kind = SkillKind::Dash, s.range = 650, s.width = 200, s.speed = 1'600, s.cast_ms = 0, s.cd_ms = 14'000, s.pass_units = true, s.dash_terrain = 1 | 2 | 4,
    s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 30;
});
add("@global_strike", "Smite-like: a strike that falls anywhere on the map after 1.5 s", [](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 30'000, s.radius = 260, s.delay_ms = 1'500, s.dmg = 200, s.dmg_rank = 100, s.cd_ms = 100'000, s.ultimate = true;
});
