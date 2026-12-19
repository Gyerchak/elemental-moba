add("@dash", "Rush to a point, hitting on the way", [](SkillDef& s) { s.kind = SkillKind::Dash, s.range = 400, s.width = 100, s.speed = 1'400, s.cast_ms = 0; });
add("@ghost_dash", "A dash through units and over walls", [](SkillDef& s) {
    s.kind = SkillKind::Dash, s.dmg = 0, s.dmg_rank = 0, s.range = 350, s.width = 100, s.speed = 1'200, s.cast_ms = 0, s.pass_units = true,
    s.through_walls = true, s.free_cast = true;
});
add("@blink", "Teleport a short distance", [](SkillDef& s) { s.kind = SkillKind::Blink, s.dmg = 0, s.dmg_rank = 0, s.range = 400, s.cast_ms = 0; });
add("@chain", "A projectile that chains its target: still close after 1.5 s = pulled back and hit again", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 825, s.width = 120, s.speed = 1'800, s.tether_ms = 1'500, s.tether_radius = 400, s.pull = 400;
});
add("@shield", "A shield on yourself", [](SkillDef& s) { s.kind = SkillKind::Shield, s.dmg = 100, s.cast_ms = 0, s.dur_ms = 3'000, s.cd_ms = 14'000; });
add("@heal", "Heal yourself", [](SkillDef& s) { s.kind = SkillKind::Heal, s.dmg = 90, s.ad = 0, s.ep = 40, s.cd_ms = 14'000; });
add("@haste", "Run faster for a while", [](SkillDef& s) { s.kind = SkillKind::Haste, s.dmg = 0, s.cast_ms = 0, s.dur_ms = 3'000, s.cc_val = 35; });
add("@transform", "A stronger form: attack, healing, speed, size", [](SkillDef& s) {
    s.kind = SkillKind::Transform, s.dmg = 0, s.dmg_rank = 0, s.cd_ms = 100'000, s.dur_ms = 10'000, s.cc_val = 40, s.size_bonus = 1'500,
    s.buff_attack_pct = 20, s.buff_heal_pct = 30, s.ultimate = true;
});
add("@three_strikes", "Three casts in 4 s: a line, a fan, a slam (each its own shape)", [](SkillDef& s) {
    s.kind = SkillKind::Cone, s.range = 600, s.width = 180, s.cast_ms = 500, s.casts = 3, s.recast_ms = 4'000, s.sweet_pct = 50, s.melee = true;
    s.stages[0] = {.kind = SkillKind::Cone, .range = 600, .width = 160, .dmg_pct = 100, .geo = Geo::Line};
    s.stages[1] = {.kind = SkillKind::Cone, .range = 450, .width = 340, .dmg_pct = 125, .geo = Geo::Cone};
    s.stages[2] = {.kind = SkillKind::Burst, .range = 220, .radius = 200, .dmg_pct = 150, .geo = Geo::Circle, .sweet_zone = SweetZone::Centre};
});
