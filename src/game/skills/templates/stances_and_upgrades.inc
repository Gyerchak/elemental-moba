add("@missile_swarm", "Six missiles fanned out toward the point (an evolved copy can fire more: champion key evolved.q)", [&](SkillDef& s) {  // (Kai'Sa Q-like)
    s.kind = SkillKind::Bolt, s.range = 650, s.width = 50, s.speed = 1'800, s.dmg = 40, s.dmg_rank = 15, s.ad = 30, s.ap = 20, s.cd_ms = 9'000;
    s.conds[0] = row(If::Level, 1, Do::Copies, 5);
});
add("@stance", "A stance: +30 % attack speed for 4 s and your next 2 autoattacks hit 40 % harder; your other skills wait 1 s", [](SkillDef& s) {  // (Udyr-like)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 15, s.cd_ms = 6'000, s.empower_hits = 2,
    s.empower_pct = 40, s.empower_ms = 4'000, s.lock_ms = 1'000;
    s.stat_changes[0] = {StatKey::AttackSpeed, 3'000, true, 1, 1, 4'000};
});
add("@augment_ray", "A piercing ray; in the shop it can be upgraded 3 times with your own coins (+25 % damage each)", [](SkillDef& s) {  // (Viktor-like)
    s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 80, s.speed = 2'400, s.pierce = true, s.dmg = 70, s.dmg_rank = 35, s.ad = 0, s.ap = 60, s.cd_ms = 10'000,
    s.arcane = true, s.upgrade_max = 3, s.upgrade_cost = 100, s.upgrade_pct = 25, s.coins_on_kill = 5;
});
add("@storm_stacks", "Passive: each autoattack hit gives +6 % attack speed for 6 s, up to 5 times", [](SkillDef& s) {  // (Volibear passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1;
    s.stat_changes[0] = {StatKey::AttackSpeed, 600, true, 1, 5, 6'000};
});
add("@burst_fire", "A quick shot at the first enemy on the line (cast like an autoattack)", [](SkillDef& s) {  // (Zeri Q-like)
    s.kind = SkillKind::Bolt, s.range = 825, s.width = 40, s.speed = 2'600, s.dmg = 15, s.dmg_rank = 5, s.ad = 110, s.cd_ms = 900, s.cast_ms = 0, s.cost = 0;
});
add("@chain_overdrive", "8 s faster, and your autoattacks switch to your champion's second mode (e.g. chain lightning)", [](SkillDef& s) {  // (Zeri R-like)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 8'000, s.cc_val = 20, s.cd_ms = 90'000, s.ultimate = true, s.auto_mode = 3,
    s.auto_mode_ms = 8'000;
});
add("@whip_stance", "A whip line; for 4 s your autoattacks switch to your champion's second mode (e.g. a sweep)", [](SkillDef& s) {  // (Nilah Q-like)
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 600, s.width = 150, s.cd_ms = 4'000, s.auto_mode = 3, s.auto_mode_ms = 4'000;
});
