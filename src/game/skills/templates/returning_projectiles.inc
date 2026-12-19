add("@returning_bolt", "A bolt that flies through enemies and comes back to you, hitting them again", [](SkillDef& s) {  // (Aurora Q-like)
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'500, s.pierce = true, s.returns = true, s.dmg = 50, s.dmg_rank = 25, s.ad = 0, s.ap = 40,
    s.cd_ms = 8'000, s.arcane = true;
});
add("@feather_throw", "Two daggers that fly through enemies and leave feathers where they end (6 s)", [&](SkillDef& s) {  // (Xayah Q-like)
    s.kind = SkillKind::Bolt, s.range = 1'000, s.width = 60, s.speed = 2'000, s.pierce = true, s.cd_ms = 9'000, s.drop_ms = 6'000, s.drop_pick = 0, s.drop_radius = 30;
    s.conds[0] = row(If::Level, 1, Do::Copies, 1);
});
add("@feather_recall", "Calls your feathers back: each flies to you, hitting the enemies on its way; the third one on an enemy roots it", [&](SkillDef& s) {  // (Xayah E-like)
    none(s);
    s.kind = SkillKind::Haste, s.width = 60, s.speed = 2'200, s.dmg = 50, s.dmg_rank = 10, s.ad = 60, s.cd_ms = 12'000, s.recall_drops = true, s.cc_ms = 1'200;
    s.conds[0] = row(If::Hits, 2, Do::Cc, int(StatusKind::Root));
});
