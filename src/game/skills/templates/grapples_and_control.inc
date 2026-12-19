// [U-524] grapples, pins, LoL crowd control
add("@ice_grapple", "A line of ice: it catches a wall or a unit and pulls you there", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 800, s.width = 50, s.speed = 2'200, s.cast_ms = 100, s.grapple = 1;
});
add("@water_grab", "Arms of water: they catch a unit and pull it to you", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Water, s.range = 750, s.width = 90, s.speed = 1'800, s.grapple = 2;
});
add("@metal_cable", "A metal cable: it catches a wall or a unit and pulls you there", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Metal, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 900, s.width = 40, s.speed = 2'400, s.cast_ms = 100, s.grapple = 1;
});
add("@wall_pin", "Throws the target into a wall close by and holds it there (no wall, no pin)", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 800, s.width = 110, s.speed = 1'500, s.pin_range = 300, s.wall_cc_ms = 1'400, s.cc = StatusKind::Stun;
});
add("@sleep_bolt", "Drowsy first, then asleep; a hit wakes it, stronger", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 90, s.speed = 1'300, s.cc = StatusKind::Sleep, s.cc_ms = 1'800, s.cc_val = 25, s.sleep_delay_ms = 1'200, s.arcane = true;
});
add("@charm", "The target walks to you", [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 850, s.width = 80, s.speed = 1'500, s.cc = StatusKind::Charm, s.cc_ms = 1'400, s.arcane = true; });
add("@taunt", "The enemies around you walk to you and attack you", [](SkillDef& s) { s.kind = SkillKind::Burst, s.range = 0, s.radius = 280, s.cc = StatusKind::Taunt, s.cc_ms = 1'500; });
add("@terrify", "Panic: the target runs away in a zig-zag", [](SkillDef& s) { s.kind = SkillKind::Bolt, s.range = 800, s.width = 90, s.speed = 1'400, s.cc = StatusKind::Terrify, s.cc_ms = 1'300, s.arcane = true; });
add("@pull_in", "A blast that draws the enemies in it to its middle", [](SkillDef& s) {  // [U-600]
    s.kind = SkillKind::Burst, s.range = 700, s.radius = 280, s.delay_ms = 500, s.pull_to = 2, s.pull = 240, s.grapple_speed = 1'400;
});
add("@hook", "A projectile that pulls the first enemy it hits toward you", [](SkillDef& s) {  // [U-600]
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'800, s.pull_to = 1, s.pull = 900, s.grapple_speed = 1'800;
});
