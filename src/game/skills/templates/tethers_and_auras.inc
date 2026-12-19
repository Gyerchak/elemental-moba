add("@break_strike", "A strike that switches off the target's passives for 4 s", [](SkillDef& s) {
    s.kind = SkillKind::Cone, s.geo = Geo::Line, s.range = 300, s.width = 120, s.melee = true, s.cc = StatusKind::Break, s.cc_ms = 4'000, s.cd_ms = 14'000;
});
add("@ride_ally", "League- and Dota-like: you ride inside the ally nearest the point (nobody can hit you, you move with them, you can cast) and heal them; cast again to jump off", [](SkillDef& s) {
    s.kind = SkillKind::Heal, s.ally = true, s.range = 600, s.radius = 120, s.dmg = 40, s.dmg_rank = 20, s.ep = 20, s.ad = 0, s.cast_ms = 0,
    s.cd_ms = 10'000, s.attach = 1, s.attach_share = 0, s.arcane = true;
});
add("@tether", "League- and Dota-like: a tether to the ally nearest the point for 12 s: you follow them, half of your healing goes to them too", [](SkillDef& s) {
    s.kind = SkillKind::Haste, s.ally = true, s.range = 700, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 12'000, s.cc_val = 15,
    s.cd_ms = 14'000, s.attach = 2, s.attach_range = 500, s.attach_share = 50, s.arcane = true;
});
add("@war_aura", "Dota-like passive: you and your allies within 900 get +10 attack and +10 % attack speed", [](SkillDef& s) {
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.aura = 900;
    s.learned[0] = {StatKey::Attack, 1'000, 500}, s.learned[1] = {StatKey::AttackSpeed, 1'000, 500};
});
add("@mana_burn", "Dota-like: burns 80 mana of the target and deals the burned mana as damage", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 650, s.width = 60, s.speed = 1'800, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 14'000,
    s.arcane = true, s.mana_burn = 80, s.mana_burn_pct = 100;
});
