add("@ally_dash", "A dash to the ally nearest the point (champions)", [&](SkillDef& s) {  // (Lee Sin W-like)
    s.kind = SkillKind::Dash, s.range = 700, s.width = 80, s.speed = 1'600, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 12'000, s.pass_units = true;
    s.conds[0] = row(If::AllyUnit, 0, Do::DashTo);
});
add("@bind_and_throw", "Cast 1 binds the first enemy hit (rooted 1 s); cast 2 within 3 s throws it up to 600 toward the point: the enemies it flies through are hit and knocked up", [&](SkillDef& s) {  // (Renata Q-like; [fin-kits] the throw)
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 70, s.speed = 1'500, s.casts = 2, s.recast_ms = 3'000, s.cd_ms = 14'000, s.cc = StatusKind::Root,
    s.cc_ms = 1'000, s.mark = 61, s.mark_ms = 3'000, s.kick_pct = 100, s.kick_up_ms = 1'000, s.grapple_speed = 1'300;
    s.stages[1] = {.kind = SkillKind::Haste, .range = 900, .dmg_pct = 100};  // (the recast only throws)
    s.conds[0] = row(If::Mark, 61, Do::Throw, 600), s.conds[1] = row(If::Mark, 61, Do::Recast);
});
add("@bailout", "An ally shield for 4 s: the ally does not die then, but rises with full health that drains away over 3 s (a takedown saves it)", [](SkillDef& s) {  // (Renata W-like)
    s.kind = SkillKind::Shield, s.ally = true, s.range = 800, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cd_ms = 28'000, s.bailout_ms = 3'000,
    s.stat_changes[0] = {StatKey::AttackSpeed, 3'000, true, 1, 1, 4'000};
});
add("@berserk_wave", "A wave: enemies it hits go berserk for 2 s and attack the closest unit, their own allies too", [](SkillDef& s) {  // (Renata R-like)
    s.kind = SkillKind::Wave, s.range = 1'400, s.width = 400, s.speed = 650, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 120'000, s.ultimate = true,
    s.cc = StatusKind::Frenzy, s.cc_ms = 2'000, s.cc_val = 4, s.arcane = true;
});
add("@frost_stacks", "Passive: every 4th autoattack on the same enemy within 6 s freezes it for 1 s and makes it brittle (your next hit: +10 % of its max health)", [](SkillDef& s) {  // (Sejuani-like)
    s.kind = SkillKind::Passive, s.sub = SubElement::Ice, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 1, s.proc_every = 4, s.proc_same_target = true,
    s.proc_window_ms = 6'000, s.proc_cc = StatusKind::Frozen, s.proc_cc_ms = 1'000, s.brittle_pct = 10;
});
add("@style", "Passive: every hit with another key than the last raises your style (up to 6 grades, 4 s each): +2 % move speed per grade", [](SkillDef& s) {  // (Samira-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.style_max = 6, s.style_ms = 4'000, s.style_pct = 2;
});
add("@style_finale", "Only at the full style: 2 s of slashes all around you", [](SkillDef& s) {  // (Samira R-like)
    s.kind = SkillKind::Field, s.range = 0, s.radius = 600, s.dmg = 30, s.dmg_rank = 20, s.ad = 50, s.dur_ms = 2'000, s.tick_ms = 250, s.follow = true,
    s.cd_ms = 5'000, s.ultimate = true, s.style_need = true;
});
