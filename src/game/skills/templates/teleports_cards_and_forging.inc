add("@team_teleport", "After 2 s you and your allies around you appear at the point (up to 3 000 away)", [&](SkillDef& s) {  // (Ryze R-like)
    none(s);
    s.kind = SkillKind::Blink, s.teleport = true, s.range = 3'000, s.cast_ms = 2'000, s.cd_ms = 150'000, s.ultimate = true, s.team_radius = 450;
});
add("@global_gate", "Reveals every enemy champion for 6 s; after 1.5 s you appear at the point (anywhere close to 5 500)", [&](SkillDef& s) {  // (Twisted Fate R-like)
    none(s);
    s.kind = SkillKind::Blink, s.teleport = true, s.range = 5'500, s.cast_ms = 1'500, s.cd_ms = 150'000, s.ultimate = true, s.reveal_all_ms = 6'000;
});
add("@cards", "The cards turn; recast to pick one; your next autoattack plays it: 1 cost back, 2 hits all around and slows, 3 stuns", [&](SkillDef& s) {  // (Twisted Fate W-like)
    none(s);
    s.kind = SkillKind::Haste, s.dmg = 60, s.dmg_rank = 30, s.ep = 60, s.cd_ms = 8'000, s.cost = 40, s.cycle_ms = 500, s.radius = 200, s.cc = StatusKind::Stun, s.cc_ms = 1'200,
    s.cc2 = StatusKind::Slow, s.cc2_ms = 1'500, s.arcane = true;
    s.stages[0].dmg_pct = 100, s.stages[1].dmg_pct = 80, s.stages[2].dmg_pct = 70;
});
add("@forge", "Forges one item of yours and of each ally within 1 000 into its masterwork", [&](SkillDef& s) {  // (Ornn passive-like)
    none(s);
    s.kind = SkillKind::Haste, s.radius = 1'000, s.cd_ms = 240'000, s.ultimate = true, s.forge = true;
});
add("@forge_anywhere", "Passive: you buy items anywhere after 3 s without taking damage", [](SkillDef& s) {  // (Ornn passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.forge_anywhere = true;
});
add("@portal", "A portal for 10 s from where you stand to the point: champions walking into it come out at its end", [&](SkillDef& s) {  // (Bard E-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 900, s.radius = 90, s.dur_ms = 10'000, s.cd_ms = 22'000, s.portal = true;
});
