add("@shroud", "A cloud for 5 s: your team inside is invisible", [](SkillDef& s) {  // (Akali W-like)
    s.kind = SkillKind::Field, s.range = 0, s.radius = 350, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.dur_ms = 5'000, s.tick_ms = 5'000, s.cd_ms = 20'000, s.shroud = true;
});
add("@blood_pool", "For 2 s nobody can target you; a pool around you hurts enemies and heals you 30 % of it", [](SkillDef& s) {  // (Vladimir W-like)
    s.kind = SkillKind::Field, s.sub = SubElement::Blood, s.range = 0, s.radius = 300, s.dmg = 20, s.dmg_rank = 10, s.ad = 0, s.ep = 15, s.dur_ms = 2'000,
    s.tick_ms = 500, s.follow = true, s.cd_ms = 22'000, s.untargetable_ms = 2'000, s.drain_pct = 30, s.cc = StatusKind::Slow, s.cc_ms = 600, s.cc_val = 40;
});
add("@transfusion", "Drains the target: you heal 60 % of the damage", [](SkillDef& s) {  // (Vladimir Q-like)
    s.kind = SkillKind::Bolt, s.sub = SubElement::Blood, s.targeted = true, s.range = 600, s.width = 50, s.speed = 2'000, s.cd_ms = 8'000, s.drain_pct = 60;
});
add("@demon_form", "8 s: you drain the enemies around you every half second and heal 50 % of it", [](SkillDef& s) {  // (Swain R-like)
    s.kind = SkillKind::Field, s.range = 0, s.radius = 650, s.dmg = 20, s.dmg_rank = 15, s.ad = 0, s.ep = 15, s.dur_ms = 8'000, s.tick_ms = 500, s.follow = true,
    s.cd_ms = 120'000, s.ultimate = true, s.drain_pct = 50, s.arcane = true;
});
add("@rewind_heal", "You go back to where you were 4 s ago, hit everything there and heal 40 % of the damage you took since", [](SkillDef& s) {  // (Ekko R-like)
    s.kind = SkillKind::Burst, s.range = 0, s.radius = 380, s.delay_ms = 100, s.dmg = 150, s.dmg_rank = 100, s.cd_ms = 110'000, s.ultimate = true,
    s.path_use = 2, s.path_ms = 4'000, s.heal_taken_pct = 40, s.arcane = true;
});
