add("@worked_ground", "Five stones in a fan; the ground under you is worked for 8 s: there only one stone, half as strong", [&](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Earth, s.range = 900, s.width = 60, s.speed = 1'500, s.dmg = 45, s.dmg_rank = 20, s.ad = 30;
    s.ground_mark = 1, s.ground_ms = 8'000, s.ground_radius = 320;
    s.conds[0] = row(If::MeOnGround, 1, Do::Copies, 4, true), s.conds[1] = row(If::MeOnGround, 1, Do::Damage, -50);
});
add("@flag", "Plants a flag where you aim (8 s); your flag skills react to it", [&](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 750, s.radius = 90, s.dmg = 40, s.dmg_rank = 20, s.delay_ms = 150;
    s.ground_mark = 7, s.ground_ms = 8'000, s.ground_radius = 90;
});
add("@flag_dash", "A spear thrust; aimed over your flag it becomes a dash to the flag that knocks up everyone on the way", [&](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 850, s.width = 90, s.speed = 1'900, s.pierce = true, s.cc_ms = 750, s.pass_units = true;
    s.conds[0] = row(If::OverGround, 7, Do::Kind, int(SkillKind::Dash)), s.conds[1] = row(If::OverGround, 7, Do::DashTo);
    s.conds[2] = row(If::OverGround, 7, Do::Cc, int(StatusKind::Airborne));
});
add("@gate", "Opens a gate on the ground for 6 s: your projectiles that fly through it speed up and grow", [&](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 500, s.radius = 140, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.delay_ms = 0, s.cd_ms = 14'000;
    s.ground_mark = 8, s.ground_ms = 6'000, s.ground_radius = 140;
});
add("@gate_bolt", "A bolt; through your gate it flies 60 % faster, 50 % bigger, +40 % damage", [&](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 70, s.speed = 1'300;
    s.conds[0] = row(If::OverGround, 8, Do::Speed, 60), s.conds[1] = row(If::OverGround, 8, Do::Size, 50), s.conds[2] = row(If::OverGround, 8, Do::Damage, 40);
});
