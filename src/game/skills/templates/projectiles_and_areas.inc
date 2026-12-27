add("@bolt", "A projectile that stops on the first enemy; the end of its flight hits harder",
    [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 70, s.speed = 1'600, s.sweet_pct = 25; });
add("@line", "An instant straight cut from you", [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 600, s.width = 120, s.melee = true; });
add("@cone", "An instant fan in front of you; the tip hits harder",
    [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Cone, s.range = 450, s.width = 350, s.sweet_pct = 30; });
add("@arc", "A fan that misses what is right next to you",
    [](SkillDef& s) { s.kind = SkillKind::Cone, s.geo = Geo::Arc, s.range = 500, s.width = 400, s.inner = 150; });
add("@circle_blast", "A delayed blast at a point; the centre hits harder",
    [](SkillDef& s) { s.kind = SkillKind::Burst, s.geo = Geo::Circle, s.range = 800, s.radius = 200, s.delay_ms = 600, s.sweet_pct = 30; });
add("@ring_blast", "A delayed ring: the middle is safe, the outer edge hits harder", [](SkillDef& s) {
    s.kind = SkillKind::Burst, s.geo = Geo::Ring, s.range = 800, s.radius = 320, s.inner = 160, s.delay_ms = 700, s.sweet_pct = 30,
    s.sweet_zone = SweetZone::Edge;
});
add("@rect_slam", "A long slam at a point, along your aim", [](SkillDef& s) {
    s.kind = SkillKind::Burst, s.geo = Geo::Rect, s.range = 400, s.radius = 260, s.width = 120, s.delay_ms = 300;
});
add("@field", "A zone that hurts every half second",
    [](SkillDef& s) { s.kind = SkillKind::Field, s.range = 800, s.radius = 230, s.dmg = 20, s.dmg_rank = 10, s.dur_ms = 3'000, s.tick_ms = 500; });
