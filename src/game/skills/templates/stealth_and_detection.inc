// ([sec-vision] [U-688] Twitch's Ambush is camouflage, not invisibility: enemy champions within 500 see him [S])
add("@ambush", "Camouflaged for 4 s and faster (enemy champions within 500 see you); your next autoattack after it hits 50 % harder", [](SkillDef& s) {  // (Twitch Q-like)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 4'000, s.cc_val = 20, s.cd_ms = 16'000,
    s.stealth = 2, s.camo_r = 500, s.stealth_ms = 4'000, s.empower_hits = 1, s.empower_pct = 50, s.empower_ms = 6'000;
});
// ---- [sec-vision] [U-688] stealth, ambush, ally camouflage, traps, true sight of wards and traps (research/lol-vision-stealth.md A6, A7, A5)
add("@camouflage", "Passive: camouflaged after 4 s without attacking, casting or damage from champions (enemy champions within 700 see you)", [](SkillDef& s) {  // (Evelynn passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stealth = 2, s.camo_r = 700, s.stealth_wait_ms = 4'000, s.stealth_rules = kStealthHurt;
});
add("@spirit_walk", "Passive: invisible after 1.5 s standing still (walking ends it outside a bush, not inside one)", [](SkillDef& s) {  // (Teemo passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.stealth = 1, s.stealth_wait_ms = 1'500, s.stealth_rules = kStealthStill;
});
add("@lurk", "Camouflaged for 12 s (enemy champions within 710 see you): your autoattack leaps at a target up to 400 farther and hits 100 % harder", [](SkillDef& s) {  // (Rengar R-like)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.dur_ms = 12'000, s.cc_val = 15, s.cd_ms = 100'000, s.ultimate = true,
    s.stealth = 2, s.camo_r = 710, s.stealth_ms = 12'000, s.stealth_leap = 400, s.empower_hits = 1, s.empower_pct = 100, s.empower_ms = 12'000;
});
add("@mist_cloak", "A mist around you for 6 s: you and the allies who enter it are camouflaged (within 400 enemy champions see you) and 20 % faster; outside it enemies see their silhouettes", [](SkillDef& s) {  // (Senna E-like)
    s.kind = SkillKind::Field, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cc_val = 0, s.range = 0, s.radius = 400, s.dur_ms = 6'000, s.follow = true, s.cast_ms = 1'000,
    s.move = CastMove::Free, s.cd_ms = 26'000, s.veil = true, s.camo_r = 400, s.veil_haste = 20, s.stealth = 2, s.stealth_ms = 6'000, s.stealth_wait_ms = 1'750;
});
add("@spirit_snare", "A hidden snare for 5 min (3 at most): seen 1 s, then hidden; 3 champion autoattacks break it; an enemy within 150 sets it off: it bursts, slows and shows them 4 s", [&](SkillDef& s) {  // (Teemo R-like)
    none(s);
    s.kind = SkillKind::Haste, s.range = 400, s.radius = 200, s.dmg = 100, s.dmg_rank = 60, s.ap = 50, s.cd_ms = 1'000, s.summon = 1, s.summon_ms = 300'000,
    s.summon_hp = 100, s.summon_ai = 2, s.summon_reach = 150, s.summon_look = 18, s.cc = StatusKind::Slow, s.cc_ms = 2'000, s.cc_val = 40, s.reveal_ms = 4'000,
    s.trap_arm_ms = 1'000, s.trap_hits = 3, s.trap_limit = 3, s.charges = 3, s.charge_ms = 30'000, s.sub = SubElement::Wood;
});
add("@ward_sight", "You see hidden wards and traps within 750 for 8 s", [](SkillDef& s) {  // (Oracle-like detection as a skill)
    s.kind = SkillKind::Haste, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 60'000, s.dur_ms = 1, s.true_sight = 750, s.true_sight_ms = 8'000,
    s.true_sight_sees = kSeeWards | kSeeTraps;
});
add("@mud_shot", "Throws mud that slows: needs mud or shallow water close by", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.sub = SubElement::Mud, s.range = 800, s.width = 90, s.speed = 1'200, s.cc = StatusKind::Slow, s.cc_ms = 1'500,
    s.cc_val = 30, s.needs = kNeedMud;
});
