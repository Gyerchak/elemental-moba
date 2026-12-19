// [U-510][U-513] more shapes and mud
add("@square_slam", "A square slam at a point", [](SkillDef& s) { s.kind = SkillKind::Burst, s.geo = Geo::Square, s.range = 700, s.radius = 180, s.delay_ms = 400; });
add("@triangle_fan", "A straight-edged fan from you, the far side widest", [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Triangle, s.range = 500, s.width = 380; });
add("@star_field", "A star on the ground that hurts every half second", [](SkillDef& s) {
    s.kind = SkillKind::Field, s.geo = Geo::Star, s.range = 800, s.radius = 260, s.dmg = 20, s.dmg_rank = 10, s.dur_ms = 3'000, s.tick_ms = 500;
});
add("@ellipse_blast", "A long oval blast along your aim", [](SkillDef& s) { s.kind = SkillKind::Burst, s.geo = Geo::Ellipse, s.range = 700, s.radius = 280, s.width = 200, s.delay_ms = 500; });
add("@growing_bolt", "A projectile that grows as it flies", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 90, s.speed = 1'300, s.pierce = true, s.nkeys = 2;
    s.keys[0] = {.at = 0, .size = 40, .len = 40};
    s.keys[1] = {.at = 100, .size = 200, .len = 200};
});
add("@sweeping_line", "A line from you that turns while it lasts", [](SkillDef& s) {
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 550, s.width = 90, s.dur_ms = 800, s.nkeys = 2;
    s.keys[0] = {.at = 0, .rot = -60};
    s.keys[1] = {.at = 100, .rot = 60};
});
