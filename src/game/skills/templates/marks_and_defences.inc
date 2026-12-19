add("@death_mark", "Marks the target: 3 s later 40 % of all your damage to it in that time hits it again", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Bolt, s.range = 700, s.width = 90, s.speed = 2'200, s.ultimate = true, s.cd_ms = 80'000, s.echo_pct = 40, s.echo_ms = 3'000;
});
add("@guard", "1.5 s: you block all damage from the front (120°) and stand still", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 14'000, s.dur_ms = 1'500, s.range = 300,
    s.self_cc = StatusKind::Guard, s.self_cc_ms = 1'500, s.self_cc_val = 120, s.self_root_ms = 1'500;
});
add("@reflect", "1 s: enemy projectiles that reach you fly back at their owner", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 20'000, s.dur_ms = 1'000,
    s.self_cc = StatusKind::Reflect, s.self_cc_ms = 1'000;
});
add("@nearsight", "The target sees 70 % less far for 2 s", [](SkillDef& s) {  // [U-614] coreB
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'600, s.cc = StatusKind::Nearsight, s.cc_ms = 2'000, s.cc_val = 70;
});
