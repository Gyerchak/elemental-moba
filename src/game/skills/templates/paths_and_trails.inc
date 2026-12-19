add("@path_wall", "Cast 1: run faster; cast 2 within 4 s: a stone wall rises along the way you ran", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.sub = SubElement::Earth, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 25,
    s.casts = 2, s.recast_ms = 4'000, s.cd_ms = 16'000, s.width = 800, s.path_use = 1, s.path_ms = 4'000;
    s.stages[0] = {.kind = SkillKind::Haste};
    s.stages[1] = {.kind = SkillKind::Wall};
});
add("@rewind", "You go back to where you were 4 s ago and hit everything around you there", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.range = 0, s.radius = 300, s.cast_ms = 0, s.cd_ms = 90'000, s.dmg = 150, s.dmg_rank = 100, s.path_use = 2,
    s.path_ms = 4'000, s.ultimate = true, s.arcane = true;
});
add("@poison_trail", "For 6 s you leave a trail of poison behind you; each piece stays 3 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Field, s.sub = SubElement::Physical, s.range = 0, s.radius = 70, s.dmg = 12, s.dmg_rank = 6, s.ad = 0, s.ep = 10,
    s.dur_ms = 6'000, s.tick_ms = 500, s.trail_ms = 3'000, s.cast_ms = 0, s.cd_ms = 12'000, s.arcane = true, s.vis.colour = 0x7ac040;
});
add("@flip", "Grabs the enemy in front of you and throws it over you: it lands 350 behind you", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 200, s.width = 140, s.melee = true, s.cd_ms = 10'000, s.pull_to = 3, s.pull = 350,
    s.grapple_speed = 1'300, s.dmg = 50, s.dmg_rank = 30;
});
add("@sticky_ground", "A sticky field for 4 s: enemies inside cannot dash, blink or fly, and are slowed", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Field, s.sub = SubElement::Mud, s.range = 750, s.radius = 260, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 4'000,
    s.tick_ms = 250, s.cc = StatusKind::Slow, s.cc_ms = 500, s.cc_val = 30, s.cd_ms = 16'000, s.no_dash = kMoveDash | kMoveBlink | kMoveFlight | kMoveGrapple;
});
