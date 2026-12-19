add("@shred", "A strike that lowers the target's defence by 8 % for 4 s, up to 4 times", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 120, s.melee = true;
    s.stat_changes[0] = {.key = StatKey::Defence, .value = -800, .pct = true, .stacks = 4, .ms = 4'000};
});
add("@siphon", "Steals 15 attack from the target for 5 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 700, s.width = 80, s.speed = 1'700;
    s.stat_changes[0] = {.key = StatKey::Attack, .value = 1'500, .how = 2, .ms = 5'000};
});
add("@item_guardian", "Smite-like: + 3 defence for every item you carry", [](SkillDef& s) {  // [fin-sections] [U-614]
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.item_stat = StatKey::Defence, s.item_stat_value = 300;
});
add("@exhaust_bolt", "The target attacks 30 % slower and its cooldowns run 20 % slower for 3 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 80, s.speed = 1'600, s.arcane = true;
    s.stat_changes[0] = {.key = StatKey::AttackSpeed, .value = -3'000, .pct = true, .ms = 3'000};
    s.stat_changes[1] = {.key = StatKey::Haste, .value = -2'000, .ms = 3'000};
});
add("@trap", "A hidden trap: the first enemy that steps on it is rooted and hurt (it waits 60 s)", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.range = 500, s.radius = 90, s.delay_ms = 0, s.cc = StatusKind::Root, s.cc_ms = 1'500, s.trap_ms = 60'000,
    s.trap_hidden = true, s.cd_ms = 12'000;
});
add("@shelter", "A mist on the ground: your team inside cannot be hit from outside for 4 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Field, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 0, s.radius = 380, s.dur_ms = 4'000, s.zone = 1, s.cd_ms = 22'000;
});
add("@grove", "Grows brush where you aim for 12 s", [](SkillDef& s) {  // [U-614]
    s.kind = SkillKind::Burst, s.sub = SubElement::Wood, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.range = 700, s.radius = 200, s.delay_ms = 250, s.bush_ms = 12'000;
});
add("@fear", "The enemies around you run straight away from you", [](SkillDef& s) {  // [U-606]
    s.kind = SkillKind::Burst, s.range = 0, s.radius = 300, s.cc = StatusKind::Fear, s.cc_ms = 1'200, s.cc_val = 20, s.arcane = true;
});
