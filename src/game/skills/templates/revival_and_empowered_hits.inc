// [sec-roles] [U-614] a Zaahen-like kit (the League champion's name only here): champion stacks with an alive revive, a split
// empowered double hit, a boomerang glaive, a leap with an area, a leap-slam that heals per champion
add("@war_cultivation", "Passive: every enemy champion your autoattacks or skills damage gives a stack (12 at most, 5 s): +1.5 % ... 2.95 % attack each by level, twice that at 12. At 12 stacks a killing blow lets you rise again: 4 s untouchable, unable to act, healing 30 ... 75 % of your health (cooldown 300 ... 120 s by level)", [](SkillDef& s) {
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 300'000, s.revive = 3, s.revive_ms = 4'000, s.revive_hp_pct = 30;
    s.champ_stacks = 12, s.champ_stack_ms = 5'000, s.champ_stack_key = StatKey::Attack, s.champ_stack_lo = 150, s.champ_stack_hi = 295, s.champ_stack_double = true;
    s.lvl_at = {6, 11, 16}, s.lvl_cd_ms = {300'000, 240'000, 180'000, 120'000}, s.lvl_revive_hp = {30, 45, 60, 75}, s.revive_stacks = true;
});
add("@twin_strike", "Your next autoattack (within 4 s) reaches 25 further and strikes twice, half each (with an autoattack mode 2 of two hits: autos2.hits = 2, autos2.hit_pct = 50, autos2.ammo = 1): +20 % damage, +50 % critical chance, double to monsters; it heals you 5 % of your health (half on others)", [](SkillDef& s) {
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 0, s.cc_val = 0, s.cd_ms = 8'000, s.cost = 25, s.aa_reset = true;
    s.empower_hits = 1, s.empower_pct = 20, s.empower_dmg = 30, s.empower_ms = 4'000, s.empower_range = 25, s.auto_mode = 3, s.auto_mode_ms = 4'000;
    s.empower_crit = 50, s.empower_heal = 500, s.monster_pct = 200;
});
add("@boomerang_glaive", "A glaive flies out through enemies and comes back to you, hitting again for 75 %; where it turns the enemies are stunned for 0.25 s and pulled 225 toward you", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 850, s.width = 140, s.speed = 2'900, s.cast_ms = 500, s.pierce = true, s.returns = true, s.dmg = 40, s.dmg_rank = 20, s.ad = 0,
    s.bonus_ad = 50, s.cd_ms = 14'000, s.cost = 50, s.return_pct = 75, s.turn_cc = StatusKind::Stun, s.turn_cc_ms = 250, s.turn_pull = 225;
});
add("@gilded_rush", "You leap up to 350 and land with a blow all around (375); the outer ring hits 50 % harder", [](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 350, s.radius = 375, s.delay_ms = 390, s.leap_ms = 390, s.dmg = 40, s.dmg_rank = 20, s.ad = 0, s.bonus_ad = 50, s.cd_ms = 10'000,
    s.cost = 40, s.sweet_pct = 50, s.sweet_zone = SweetZone::Edge, s.sweet_size = 46;
});
add("@grim_leap", "Ultimate: you leap to a point within 600 (no crowd control on you, 50 % less damage) and slam after 0.6 s around you (550); you heal 82 + 66 % of your bonus attack for every enemy champion hit. Learned: +10 % physical penetration per rank", [](SkillDef& s) {
    s.kind = SkillKind::Burst, s.range = 600, s.radius = 550, s.delay_ms = 600, s.leap_ms = 600, s.leap_dr = 50, s.dmg = 250, s.dmg_rank = 150, s.ad = 0, s.bonus_ad = 200,
    s.cd_ms = 110'000, s.cd_rank = -15'000, s.cost = 100, s.ultimate = true, s.heal_champ = 82, s.heal_champ_ad = 66;
    s.learned[0] = {StatKey::PhysicalPen, 1'000, 1'000, false};
});
