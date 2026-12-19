add("@lotus_storm", "2.5 s of daggers all around you (550): each hit sets off your on-attack effects at 30 %", [](SkillDef& s) {  // [U-694] (Katarina R-like)
    s.kind = SkillKind::Field, s.range = 0, s.radius = 550, s.dmg = 25, s.dmg_rank = 12, s.ad = 18, s.ap = 9, s.dur_ms = 2'500, s.tick_ms = 250, s.follow = true,
    s.cd_ms = 90'000, s.ultimate = true, s.applies_on_attack = true, s.on_attack_pct = 30;
});
add("@fae_bolts", "Passive: a spirit companion fires 3 bolts at what you autoattack the moment the attack leaves (a miss too): 6 + 5 % of your ability power each", [](SkillDef& s) {  // [U-694] (Lulu Pix-like)
    s.kind = SkillKind::Passive, s.sub = SubElement::Air, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 7, s.attack_bolts = 3, s.proc_dmg = 6, s.ap = 5;
});
add("@essence_mark", "A bolt that marks the enemy 4 s; your next autoattack or skill on it sets the mark off for 80 + 20 per level damage", [](SkillDef& s) {  // (Ezreal W-like)
    s.kind = SkillKind::Bolt, s.range = 1'150, s.width = 80, s.speed = 1'700, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 12'000, s.mark = 81, s.mark_ms = 4'000,
    s.mark_trigger = 4 | 8, s.mark_pop = 80, s.mark_pop_lvl = 20, s.arcane = true;
});
add("@resonance", "Passive: every 3rd hit of yours on the same enemy within 4 s deals 50 more damage and slows it 40 % for 1.5 s", [](SkillDef& s) {  // (Ekko passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1, s.proc_every = 3, s.proc_counts = 1 | 2, s.proc_same_target = true,
    s.proc_window_ms = 4'000, s.proc_dmg = 50, s.proc_cc = StatusKind::Slow, s.proc_cc_ms = 1'500, s.cc_val = 40;
});
add("@ablaze_spread", "A fireball that bounces 4 times between enemies (champions first) and sets them on fire; a burning enemy takes 30 % more", [&](SkillDef& s) {  // (Brand R-like)
    s.kind = SkillKind::Bolt, s.sub = SubElement::Fire, s.range = 750, s.width = 70, s.speed = 1'000, s.dmg = 100, s.dmg_rank = 75, s.ad = 0, s.ep = 25, s.ap = 25,
    s.cd_ms = 100'000, s.ultimate = true, s.bounce = 4, s.bounce_range = 600, s.cc = StatusKind::Burn, s.cc_ms = 4'000, s.cc_val = 1'500;
    s.conds[0] = row(If::Status, int(StatusKind::Burn), Do::Damage, 30);
});
