add("@guardian_leap", "After 3 s you appear beside the ally champion nearest the point, anywhere on the map", [&](SkillDef& s) {  // (Shen R / Galio R-like)
    none(s);
    s.kind = SkillKind::Blink, s.teleport = true, s.range = 9'000, s.cast_ms = 3'000, s.cd_ms = 160'000, s.ultimate = true;
    s.conds[0] = row(If::AllyUnit, 0, Do::DashTo);
});
add("@cage", "A ring of stone walls at the point for 2.5 s: nobody walks in or out", [](SkillDef& s) {  // (Veigar E-like)
    s.kind = SkillKind::Wall, s.sub = SubElement::Earth, s.range = 900, s.radius = 330, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 2'500, s.cd_ms = 18'000;
});
add("@sand_soldier", "Raises a soldier at the point for 10 s: it holds its spot and strikes enemies within 320 (what you attack first)", [](SkillDef& s) {  // (Azir W-like; [fin-kits] it guards its spot)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cc_val = 0, s.range = 700, s.cd_ms = 10'000, s.summon = 1, s.summon_ms = 10'000,
    s.summon_pct = 50, s.summon_ai = 1, s.summon_reach = 320, s.summon_look = 16, s.charges = 2, s.charge_ms = 10'000;
});
