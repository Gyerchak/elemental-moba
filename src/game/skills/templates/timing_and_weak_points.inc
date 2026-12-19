// ---- [fin-kits] [U-614] the last League-list and core-list kits: one standard skill per mechanic (League names only in these comments)
add("@waited_strike", "Cast 1 strikes; cast 2 within 4 s strikes again: +6.7 % damage per 0.1 s you waited (double after 1.5 s)", [&](SkillDef& s) {  // (Camille Q-like)
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 325, s.width = 140, s.melee = true, s.casts = 2, s.recast_ms = 4'000, s.cd_ms = 9'000, s.cast_ms = 0,
    s.aa_reset = true, s.scale_by = std::uint8_t(ScaleBy::Waited), s.scale_pm = 67, s.scale_max = 100;
});
add("@ripening_blast", "Thrown to a point, it waits up to 2 s and grows +2.5 % per 0.1 s (+50 % at most); cast again to set it off sooner", [&](SkillDef& s) {  // (Gragas Q-like)
    s.kind = SkillKind::Burst, s.range = 850, s.radius = 250, s.delay_ms = 2'000, s.casts = 2, s.recast_ms = 2'000, s.pop_recast = true, s.cd_ms = 10'000,
    s.cc = StatusKind::Slow, s.cc_ms = 2'000, s.cc_val = 40, s.scale_by = std::uint8_t(ScaleBy::Waited), s.scale_pm = 25, s.scale_max = 50;
});
add("@ally_mark", "A bash that marks the enemy 1.5 s: the next hit of an ally champion sets the mark off for 20 + 8 per level damage", [&](SkillDef& s) {  // (Leona passive-like)
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 250, s.width = 150, s.melee = true, s.cd_ms = 8'000, s.cc = StatusKind::Stun, s.cc_ms = 500, s.mark = 40,
    s.mark_ms = 1'500, s.mark_trigger = 1 | 2, s.mark_pop = 20, s.mark_pop_lvl = 8, s.arcane = true;
});
add("@vital_passive", "Passive: every 12 s a vital appears on one side of the nearest enemy champion; your hit from that side sets it off: 3 % of its max health as true damage, you heal half of it", [](SkillDef& s) {  // (Fiora passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 3, s.proc_cd_ms = 12'000, s.mark = 70, s.mark_ms = 12'000, s.mark_sides = 1,
    s.mark_pop_hp = 300, s.mark_pop_heal = 50, s.dmg_type = 1;
});
add("@grand_vitals", "Puts vitals on all four sides of the enemy champion you click (8 s): each one set off from its side deals 3 % of its max health as true damage", [](SkillDef& s) {  // (Fiora R-like)
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 500, s.width = 60, s.speed = 3'000, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 100'000, s.ultimate = true,
    s.mark = 71, s.mark_ms = 8'000, s.mark_sides = 4, s.mark_pop_hp = 300, s.mark_pop_heal = 30, s.dmg_type = 1, s.hits = 1;
});
