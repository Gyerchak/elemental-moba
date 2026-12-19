add("@tactical_sweep", "A sweep: its outer edge hits 40 % harder, slows and heals you 40 % of its damage", [](SkillDef& s) {  // (Camille W-like)
    s.kind = SkillKind::Cone, s.range = 600, s.width = 450, s.cd_ms = 14'000, s.sweet_pct = 40, s.sweet_zone = SweetZone::Edge, s.cc = StatusKind::Slow,
    s.cc_ms = 2'000, s.cc_val = 50, s.cc_sweet_only = true, s.drain_pct = 40;
});
add("@feast", "Bites the target for true damage; a kill by it gives +80 health and +3 % size for good", [](SkillDef& s) {  // (Cho'Gath R-like)
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 200, s.width = 60, s.speed = 3'000, s.dmg = 300, s.dmg_rank = 175, s.dmg_type = 1, s.cd_ms = 80'000,
    s.ultimate = true, s.stack_key = StatKey::Health, s.stack_value = 8'000, s.stack_size = 300;
});
add("@takedown_stacks", "Passive: every champion takedown gives +3 % attack speed for good", [](SkillDef& s) {  // (Bel'Veth-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 5, s.stack_key = StatKey::AttackSpeed, s.stack_value = 300;
});
add("@soul_harvest", "Passive: every kill of yours gives +1 attack for good", [](SkillDef& s) {  // (Senna / Nasus-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stack_key = StatKey::Attack, s.stack_value = 100;
});
add("@grit", "Passive: half of the damage you take is stored as grit (up to a quarter of your max health, lost 4 s after the last hit)", [](SkillDef& s) {  // (Sett-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.grit_pct = 50;
});
add("@grit_blast", "Turns your grit into a shield and blasts a cone in front of you", [](SkillDef& s) {  // (Sett W-like)
    s.kind = SkillKind::Cone, s.range = 700, s.width = 450, s.delay_ms = 0, s.dmg_type = 1, s.cd_ms = 16'000, s.grit_use = 100;
});
