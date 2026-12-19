add("@execute_strike", "A wide strike; an enemy champion it leaves under 25 % health is executed", [](SkillDef& s) {  // (Urgot R / Pyke R-like)
    s.kind = SkillKind::Cone, s.range = 450, s.width = 400, s.cd_ms = 60'000, s.ultimate = true, s.execute_pct = 25;
});
add("@execute_middle", "A blast: in its middle it executes enemy champions under 15 % health", [](SkillDef& s) {  // (Aurelion Sol E-like)
    s.kind = SkillKind::Burst, s.range = 800, s.radius = 320, s.delay_ms = 400, s.sweet_pct = 20, s.sweet_zone = SweetZone::Centre, s.sweet_size = 35,
    s.execute_pct = 15, s.execute_sweet = true, s.arcane = true;
});
add("@devour", "Takes the unit nearest the point inside you for 3 s: an ally rides safe, an enemy is swallowed (you are slowed); recast spits it out", [&](SkillDef& s) {  // (Tahm Kench R-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 250, s.cd_ms = 100'000, s.ultimate = true, s.devour = 3, s.devour_ms = 3'000, s.vanish_range = 500, s.dmg = 100, s.dmg_rank = 75;
    s.self_cc = StatusKind::Slow, s.self_cc_ms = 3'000, s.self_cc_val = 30;
});
add("@takedown_rush", "Passive: a champion takedown resets Q W E and gives +30 move speed for 4 s", [](SkillDef& s) {  // (Katarina / Darius-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 5, s.cd_reset_slots = 2 | 4 | 8, s.cd_reset_pct = 100;
    s.stat_changes[0] = {StatKey::MoveSpeed, 3'000, false, 1, 1, 4'000};
});
add("@bloodlust", "A strike: +40 % damage within 10 s of a champion takedown of yours", [&](SkillDef& s) {  // (Rengar / Kha'Zix-like)
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 350, s.width = 130, s.melee = true;
    s.conds[0] = row(If::Takedown, 10'000, Do::Damage, 40);
});
add("@stasis", "You become a golden statue for 2.5 s: nothing can target or hurt you, you cannot act", [&](SkillDef& s) {  // (Zhonya-like)
    none(s);
    s.kind = SkillKind::Haste, s.cd_ms = 120'000, s.self_cc = StatusKind::Stasis, s.self_cc_ms = 2'500;
});
add("@frozen_tomb", "You freeze yourself into a statue for 2.5 s while the ground around you slows enemies", [](SkillDef& s) {  // (Lissandra R-like)
    s.kind = SkillKind::Field, s.sub = SubElement::Ice, s.range = 0, s.radius = 400, s.dmg = 30, s.dmg_rank = 20, s.dur_ms = 2'500, s.tick_ms = 500,
    s.cc = StatusKind::Slow, s.cc_ms = 600, s.cc_val = 40, s.cd_ms = 100'000, s.ultimate = true, s.self_cc = StatusKind::Stasis, s.self_cc_ms = 2'500;
});
add("@weaken", "The target deals 40 % less damage and is slowed 30 % for 3 s", [](SkillDef& s) {  // (Exhaust-like)
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 2'500, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 120'000,
    s.cc = StatusKind::Slow, s.cc_ms = 3'000, s.cc_val = 30;
    s.stat_changes[0] = {StatKey::DamageDealt, -4'000, false, 0, 1, 3'000};
});
