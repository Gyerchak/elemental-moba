add("@vanish", "You vanish for 1.5 s (nobody can hit or see you); you come out where you click (or recast), up to 450 away", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 18'000, s.vanish_ms = 1'500,
    s.vanish_range = 450;
});
add("@possess", "You go into the enemy nearest the point for up to 2.5 s and burst out of it (recast or move click: where), hitting it", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.range = 550, s.dmg = 150, s.dmg_rank = 100, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 80'000,
    s.vanish_ms = 2'500, s.vanish_range = 400, s.enter = 1, s.ultimate = true, s.arcane = true;
});
add("@rebirth", "Passive: when you die you come back where you fell after 3 s with 40 % HP (once every 4 minutes)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 240'000, s.revive = 2, s.revive_ms = 3'000, s.revive_hp_pct = 40;
});
add("@element_grab", "Take the element of the ground where you aim (water, ice, rock, lava, fire, a tree, mud, metal) and throw it: it has that element's effect; you keep it 8 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 750, s.width = 90, s.speed = 1'500, s.cd_ms = 7'000, s.ground_elem = true, s.ground_elem_ms = 8'000, s.needs_range = 200;
});
add("@through_walls_shot", "A long shot whose range goes through walls, rocks and trees", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 1'200, s.width = 70, s.speed = 2'000, s.cd_ms = 9'000, s.pass_walls = 1 | 2 | 4 | 8;
});
