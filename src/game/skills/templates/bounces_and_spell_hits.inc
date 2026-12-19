add("@bouncing_bomb", "A bomb at a point that bounces on twice along the way, each bounce half as far", [](SkillDef& s) {  // (Ziggs Q-like)
    s.kind = SkillKind::Burst, s.range = 850, s.radius = 180, s.delay_ms = 500, s.bounce = 2, s.dmg = 85, s.dmg_rank = 45, s.ad = 0, s.ap = 65, s.cd_ms = 5'000;
});
add("@cleansing_glow", "Heals your allies around you and cleans their crowd control", [](SkillDef& s) {  // (Milio R-like)
    s.kind = SkillKind::Heal, s.range = 0, s.radius = 700, s.dmg = 100, s.dmg_rank = 50, s.ad = 0, s.ep = 30, s.dispel = 2, s.cd_ms = 120'000, s.ultimate = true;
});
add("@illuminate", "A light bolt: the first enemy is rooted 1.5 s and lit up 6 s; your next autoattack on it sets the light off for 20 + 10 per level damage", [](SkillDef& s) {  // (Lux Q + passive-like)
    s.kind = SkillKind::Bolt, s.range = 1'200, s.width = 70, s.speed = 1'200, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 60, s.cd_ms = 11'000, s.cc = StatusKind::Root,
    s.cc_ms = 1'500, s.mark = 80, s.mark_ms = 6'000, s.mark_trigger = 4, s.mark_pop = 20, s.mark_pop_lvl = 10, s.arcane = true;
});
add("@storm_marks", "Passive: every 3rd hit of yours on the same enemy within 6 s stuns it 1.25 s", [](SkillDef& s) {  // (Kennen passive-like)
    s.kind = SkillKind::Passive, s.sub = SubElement::Lightning, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 3, s.proc_counts = 1 | 2,
    s.proc_same_target = true, s.proc_window_ms = 6'000, s.proc_dmg = 30, s.proc_cc = StatusKind::Stun, s.proc_cc_ms = 1'250;
});
add("@null_orb", "An orb at the enemy you click; you take 60 % less magic damage for 1.5 s", [](SkillDef& s) {  // (Kassadin Q-like; R: @blink)
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 1'600, s.dmg = 65, s.dmg_rank = 30, s.ad = 0, s.ap = 70, s.cd_ms = 9'000,
    s.arcane = true, s.self_cc = StatusKind::DamageReduction, s.self_cc_ms = 1'500, s.self_cc_val = 60, s.cc_groups = kDrMagic;
});
add("@mystic_shot", "A shot: a hit takes 1.5 s off all your cooldowns and sets off your on-attack effects", [](SkillDef& s) {  // (Ezreal Q-like)
    s.kind = SkillKind::Bolt, s.range = 1'150, s.width = 60, s.speed = 2'000, s.dmg = 20, s.dmg_rank = 25, s.ad = 130, s.cd_ms = 5'500, s.cast_ms = 250,
    s.cd_reset_if = 1, s.cd_reset_pct = 0, s.cd_reset_ms = 1'500, s.cd_reset_slots = 2 | 4 | 8 | 16, s.applies_on_attack = true;  // ([U-694])
});
