add("@shield_wall", "Hold up a stone shield in front of you for 4 s: it stops enemy projectiles and autoattacks (you walk with it)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Shield, s.sub = SubElement::Earth, s.dmg = 60, s.dmg_rank = 30, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.width = 220,
    s.cd_ms = 16'000, s.barrier = 1, s.barrier_blocks = 1 | 2;
});
add("@wind_barrier", "Wind Barrier: a wall of wind across your aim for 4 s; enemy projectiles and autoattacks die in it, everyone walks through", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Wall, s.sub = SubElement::Air, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 400, s.width = 600, s.dur_ms = 4'000,
    s.cd_ms = 24'000, s.barrier = 2, s.barrier_blocks = 1 | 2, s.self_root_ms = 0;
});
add("@phase_walk", "For 3 s you walk through walls and trees, a little faster", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 3'000, s.cc_val = 15, s.cd_ms = 20'000, s.phase_ms = 3'000;
});
add("@wall_breaker", "A slam that hits walls four times as hard and breaks every wall piece it covers", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.sub = SubElement::Earth, s.range = 600, s.radius = 160, s.delay_ms = 300, s.wall_hit_pct = 400, s.cd_ms = 10'000;
});
