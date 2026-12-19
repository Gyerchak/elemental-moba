add("@spirit_wolves", "Calls two spirit wolves beside you for 12 s: they follow you and bite what you attack", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 250, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 30'000, s.summon = 2,
    s.summon_ms = 12'000, s.summon_look = 1, s.summon_pct = 30, s.arcane = true;
});
add("@decoy", "You vanish for 1 s and leave a copy of yourself that fights for 6 s (enemies see a champion)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 1'000, s.cc_val = 20, s.cd_ms = 20'000, s.summon = 1,
    s.summon_ms = 6'000, s.clone = true, s.summon_pct = 50, s.self_cc = StatusKind::Invisible, s.self_cc_ms = 1'000, s.arcane = true;
});
add("@ball_throw", "Your ball flies from where it is to the point and stays there, hitting on the way (the first cast makes it)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 820, s.width = 100, s.speed = 1'400, s.pierce = true, s.cd_ms = 4'000, s.ball = 1 | 2, s.arcane = true;
});
add("@ball_shock", "A blast around your ball", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.range = 0, s.radius = 230, s.delay_ms = 100, s.cd_ms = 7'000, s.ball = 2, s.cc = StatusKind::Slow, s.cc_ms = 1'500,
    s.cc_val = 30, s.arcane = true;
});
add("@ball_guard", "Sends your ball to the ally nearest the point: it follows them, and they get a shield", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Shield, s.ally = true, s.range = 1'100, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.dur_ms = 3'000, s.cast_ms = 0, s.speed = 1'800,
    s.cd_ms = 9'000, s.ball = 4, s.arcane = true;
});
