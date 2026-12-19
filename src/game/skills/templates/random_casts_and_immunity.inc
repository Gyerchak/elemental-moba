add("@chaos_bolt", "Dota-like: a bolt whose damage rolls 50 … 200 %; a weak roll stuns longer (1 … 4 s)", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 750, s.width = 80, s.speed = 1'400, s.dmg = 100, s.dmg_rank = 50, s.cc = StatusKind::Stun, s.cc_ms = 2'000,
    s.cd_ms = 12'000, s.arcane = true, s.roll_lo = 50, s.roll_hi = 200, s.roll_cc = 2;
});
add("@wild_magic", "Dota-like: a blast with one random effect each cast: a stun, a slow, a push or double damage", [&](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 700, s.radius = 220, s.delay_ms = 300, s.cc_ms = 1'500, s.cd_ms = 10'000, s.arcane = true;
    s.conds[0] = row(If::Random, 1, Do::Cc, int(StatusKind::Stun)), s.conds[1] = row(If::Random, 1, Do::Cc, int(StatusKind::Slow) | 50 << 8);
    s.conds[2] = row(If::Random, 1, Do::Knock, 300), s.conds[3] = row(If::Random, 1, Do::Damage, 100);
});
add("@multicast", "Dota-like passive: each of your skills has a 30 % chance to be cast again (rolled again, up to 3 more)", [](SkillDef& s) {
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.multicast_pct = 30, s.multicast_max = 3;
});
add("@spell_immunity", "Dota-like: 8 s immune to magic damage, enemy debuffs and enemy targeted skills; each cast lasts 1 s less (at least 4 s)", [](SkillDef& s) {
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 1, s.cc_val = 0, s.cd_ms = 70'000, s.immune_ms = 8'000,
    s.immune_less_ms = 1'000, s.immune_min_ms = 4'000;
});
add("@skill_ward", "For 4 s you take 40 % less damage from skills", [](SkillDef& s) {
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cd_ms = 20'000, s.self_cc = StatusKind::DamageReduction,
    s.self_cc_ms = 4'000, s.self_cc_val = 40, s.cc_groups = kDrSkill;
});
