add("@spinning_axe", "Hold a spinning axe for 6 s (2 at most): autoattacks +45 %, each throws it up; catch it where it lands to hold it again", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 12'000, s.empower_hits = 1, s.empower_ms = 6'000,
    s.empower_pct = 45, s.empower_max = 2, s.drop_ms = 1'500, s.drop_fly_ms = 1'100, s.drop_ahead = 140, s.drop_radius = 55, s.drop_buff = StatusKind::Haste,
    s.drop_buff_ms = 1'000, s.drop_buff_val = 15;
});
add("@barrel_blast", "A blast at a point that throws everyone in it outward, away from its middle", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.range = 1'000, s.radius = 300, s.delay_ms = 300, s.knock = 380, s.knock_from = 1, s.cd_ms = 80'000, s.dmg = 200,
    s.dmg_rank = 100, s.ultimate = true;
});
add("@grab_and_carry", "Grabs the enemy in front of you and carries it along beside you for 1.5 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 260, s.width = 150, s.melee = true, s.cd_ms = 90'000, s.dmg = 120, s.dmg_rank = 80,
    s.carry_ms = 1'500, s.ultimate = true;
});
add("@dragon_kick", "Kicks the enemy far away; enemies it flies through are hit and knocked up (its body flies on if it dies)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 220, s.width = 140, s.melee = true, s.cd_ms = 85'000, s.dmg = 175, s.dmg_rank = 125,
    s.kick = 700, s.grapple_speed = 1'400, s.kick_pct = 100, s.kick_up_ms = 1'000, s.kick_bodies = 1, s.ultimate = true;
});
add("@wall_slam", "A bolt that pushes the enemy back 420; if a wall stops it, it is stunned 1.5 s and takes half the hit again", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 650, s.width = 80, s.speed = 2'000, s.knock = 420, s.wall_cc = StatusKind::Stun, s.wall_cc_ms = 1'500,
    s.wall_dmg_pct = 50, s.cd_ms = 14'000;
});
add("@sides_hammer", "A hammer blow toward the nearest map side (4 directions): enemies hit are knocked 900 that way", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 180, s.melee = true, s.cast_ms = 400, s.cd_ms = 100'000, s.dmg = 180,
    s.dmg_rank = 100, s.knock = 900, s.base_dirs = 4, s.ultimate = true;
});
