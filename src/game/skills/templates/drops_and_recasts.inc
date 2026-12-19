add("@axe", "Thrown to a point, it stays on the ground; walk over it to get most of the cooldown back", [](SkillDef& s) {  // [U-599]
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 90, s.speed = 1'600, s.pierce = true, s.cd_ms = 9'000, s.drop_ms = 7'000,
    s.drop_refund_ms = 6'000, s.drop_radius = 45;
});
add("@stone_drop", "A rock that lands at a point and blocks the way for 4 s", [](SkillDef& s) {  // [U-599]
    s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 800, s.width = 90, s.speed = 1'400, s.pierce = true, s.drop_ms = 4'000,
    s.drop_radius = 60, s.drop_solid = true, s.drop_pick = 0;
});
add("@mark_and_dash", "Cast 1 marks the enemy it hits; only then cast 2 dashes to the marked enemy for +50 % damage", [](SkillDef& s) {  // [U-622]
    s.kind = SkillKind::Bolt, s.range = 1'100, s.width = 70, s.speed = 1'800, s.casts = 2, s.recast_ms = 3'000, s.mark = 1, s.mark_use = 1,
    s.mark_ms = 3'000, s.mark_dmg_pct = 50;
    s.stages[0] = {.kind = SkillKind::Bolt};
    s.stages[1] = {.kind = SkillKind::Dash, .range = 1'300, .width = 100};
    s.conds[0] = {.what = std::uint8_t(CondIf::Mark), .value = 1, .then = std::uint8_t(CondDo::DashTo)};  // [U-602]
    s.conds[1] = {.what = std::uint8_t(CondIf::Mark), .value = 1, .then = std::uint8_t(CondDo::Recast)};  // only after a hit
});
