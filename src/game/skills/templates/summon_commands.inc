add("@soldier_march", "Sends your standing soldiers to the point: each flies there, hitting the enemies on its way", [&](SkillDef& s) {  // (Azir Q-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 800, s.width = 120, s.speed = 1'600, s.dmg = 60, s.dmg_rank = 30, s.ap = 35, s.cd_ms = 9'000, s.summon_move = true,
    s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 25;
});
add("@soldier_dash", "A dash to your summon nearest the point (none in range: to the point)", [&](SkillDef& s) {  // (Azir E-like)
    s.kind = SkillKind::Dash, s.range = 1'100, s.width = 100, s.speed = 1'700, s.dmg = 40, s.dmg_rank = 20, s.ap = 30, s.cd_ms = 16'000, s.pass_units = true, s.cast_ms = 0;
    s.conds[0] = row(If::MySummon, 0, Do::DashTo);
});
add("@tentacles", "Raises a tentacle at the point for 20 s: every 3 s it slams a line 650 long toward the nearest enemy (a 0.6 s warning)", [&](SkillDef& s) {  // (Illaoi passive-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 600, s.width = 180, s.dmg = 80, s.dmg_rank = 40, s.ad = 60, s.cd_ms = 12'000, s.summon = 1, s.summon_ms = 20'000,
    s.summon_hp = 300, s.summon_ai = 3, s.summon_reach = 650, s.summon_every_ms = 3'000, s.summon_look = 17, s.sub = SubElement::Water;
});
add("@saplings", "Throws a hidden sapling to the point (30 s): the first enemy within 400 makes it rush there and burst, slowing", [&](SkillDef& s) {  // (Maokai E-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 900, s.radius = 220, s.dmg = 70, s.dmg_rank = 35, s.ap = 40, s.cd_ms = 14'000, s.summon = 1, s.summon_ms = 30'000,
    s.summon_hp = 200, s.summon_ai = 2, s.summon_reach = 400, s.summon_look = 18, s.cc = StatusKind::Slow, s.cc_ms = 1'500, s.cc_val = 35, s.sub = SubElement::Wood;
});
add("@turret_summon", "Builds a turret beside you for 25 s: it holds its spot and shoots enemies within 500 (3 charges)", [&](SkillDef& s) {  // (Heimerdinger Q-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 0, s.cd_ms = 1'000, s.summon = 1, s.summon_ms = 25'000, s.summon_pct = 30, s.summon_ai = 1, s.summon_reach = 500,
    s.charges = 3, s.charge_ms = 20'000;
});
