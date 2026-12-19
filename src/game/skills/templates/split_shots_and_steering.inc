add("@split_bolt", "A bolt that splits in two at right angles where it ends (or when cast again); each piece flies 1 100", [](SkillDef& s) {  // (Vel'Koz Q-like)
    s.kind = SkillKind::Bolt, s.range = 1'050, s.width = 60, s.speed = 1'300, s.dmg = 80, s.dmg_rank = 40, s.ad = 0, s.ap = 60, s.cd_ms = 7'000, s.casts = 2,
    s.recast_ms = 1'150, s.pop_recast = true, s.split = true, s.split_range = 1'100, s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 50, s.arcane = true;
});
add("@third_stack_true", "Passive: every 3rd skill hit on the same enemy within 4 s deals 33 + 2 % of its max health as true damage", [](SkillDef& s) {  // (Vel'Koz passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 3, s.proc_counts = 2, s.proc_same_target = true,
    s.proc_window_ms = 4'000, s.proc_dmg = 33, s.proc_pct_max_hp = 200, s.dmg_type = 1;
});
add("@steered_beam", "Ultimate: a beam from you for 2.6 s; while you hold the key it turns after your cursor", [](SkillDef& s) {  // (Vel'Koz R-like)
    s.kind = SkillKind::Field, s.geo = Geo::Line, s.range = 1'550, s.width = 150, s.dmg = 30, s.dmg_rank = 15, s.ad = 0, s.ap = 12, s.dur_ms = 2'600, s.tick_ms = 250,
    s.follow = true, s.control = 1, s.steer_turn = 500, s.self_root_ms = 2'600, s.cd_ms = 100'000, s.ultimate = true, s.arcane = true, s.cc = StatusKind::Slow,
    s.cc_ms = 500, s.cc_val = 20;
});
