add("@invulnerable", "Takes no damage at all for 2.5 s (it can still be crowd-controlled)", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 90'000, s.dur_ms = 2'500, s.ultimate = true,
    s.self_cc = StatusKind::Invulnerable, s.self_cc_ms = 2'500;
});
add("@undying", "For 5 s your health cannot drop below 1", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 110'000, s.dur_ms = 5'000, s.ultimate = true,
    s.self_cc = StatusKind::Undying, s.self_cc_ms = 5'000;
});
add("@frenzy", "4 s of frenzy: +50 % attack speed, you attack the closest enemy (champions first) and nothing else", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 14'000, s.dur_ms = 4'000, s.cc_val = 15,
    s.self_cc = StatusKind::Frenzy, s.self_cc_ms = 4'000, s.self_cc_val = 1;
    s.stat_changes[0].key = StatKey::AttackSpeed, s.stat_changes[0].value = 5'000, s.stat_changes[0].pct = true, s.stat_changes[0].how = 1, s.stat_changes[0].ms = 4'000;
});
add("@invisible", "Invisible and silent for 3 s (attacking or casting ends the invisibility)", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 20'000, s.dur_ms = 3'000, s.cc_val = 10,
    s.self_cc = StatusKind::Invisible, s.self_cc_ms = 3'000;
    s.stat_changes[0].key = StatKey::Quiet, s.stat_changes[0].value = 10'000, s.stat_changes[0].how = 1, s.stat_changes[0].ms = 3'000;
});
add("@detect", "You see invisible enemies within 900 for 6 s", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 30'000, s.dur_ms = 1, s.true_sight = 900, s.true_sight_ms = 6'000;
});
