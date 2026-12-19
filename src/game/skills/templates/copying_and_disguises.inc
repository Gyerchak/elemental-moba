add("@take_form", "Aimed at a fallen enemy champion: you enter its body and take its form and Q W E for 10 s", [&](SkillDef& s) {  // (Viego passive-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 600, s.cd_ms = 5'000, s.borrow = 2, s.borrow_ms = 10'000;
});
add("@mimic", "Casts the last skill you cast again (not an ultimate)", [](SkillDef& s) {  // (LeBlanc R-like)
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 80, s.speed = 1'600, s.cd_ms = 40'000, s.ultimate = true, s.borrow = 3;
});
add("@disguise", "Enemies see you as the ally champion nearest the point for 8 s (a champion's hit ends it)", [&](SkillDef& s) {  // (Neeko-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 1'500, s.cd_ms = 20'000, s.disguise_ms = 8'000;
});
add("@spell_shard", "Throws a shard that lies on the ground; picking it up gives you a random special skill (on T or Y) for 12 s", [](SkillDef& s) {  // (Zoe-like)
    s.kind = SkillKind::Bolt, s.range = 700, s.width = 70, s.speed = 1'400, s.cd_ms = 14'000, s.drop_ms = 8'000, s.drop_pick = 1, s.grant_ms = 12'000;
});
