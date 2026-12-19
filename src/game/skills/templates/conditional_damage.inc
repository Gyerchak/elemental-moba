add("@execute", "+100 % damage to a target under 30 % health", [&](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 80, s.speed = 1'800;
    s.conds[0] = row(If::HpBelow, 30, Do::Damage, 100);
});
add("@petrify", "A wide gaze: those facing you are stunned, the others slowed", [&](SkillDef& s) {
    s.kind = SkillKind::Cone, s.range = 600, s.width = 600, s.cc_ms = 1'500, s.arcane = true, s.cd_ms = 60'000, s.ultimate = true;
    s.conds[0] = row(If::Facing, 0, Do::Cc, int(StatusKind::Stun)), s.conds[1] = row(If::Facing, 0, Do::Cc, int(StatusKind::Slow) | 40 << 8, true);
});
add("@isolation", "A strike: +60 % damage to a target with no unit of its team close by", [&](SkillDef& s) {
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 325, s.width = 120, s.melee = true;
    s.conds[0] = row(If::Isolated, 400, Do::Damage, 60);
});
add("@third_hit", "A strike: +60 % damage when the target took 2 of your hits in the last 4 s", [&](SkillDef& s) {
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 300, s.width = 120, s.melee = true;
    s.conds[0] = row(If::Hits, 2, Do::Damage, 60);
});
add("@moon_wave", "A wave: +3 % damage per 10 % of the moon (at most +30 %), +20 % at night", [&](SkillDef& s) {
    s.kind = SkillKind::Wave, s.sub = SubElement::Water, s.range = 900, s.width = 260, s.speed = 1'100, s.ep = 60, s.ad = 0;
    s.scale_by = std::uint8_t(ScaleBy::Moon), s.scale_pm = 30, s.scale_max = 30;
    s.conds[0] = row(If::Sky, int(SkyIs::Night), Do::Damage, 20);
});
