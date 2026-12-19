add("@risen_again", "Passive: when you die you rise at once with full health that drains away over 8 s (a takedown keeps you up; once every 4 minutes)", [](SkillDef& s) {  // (Sion-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 240'000, s.bailout_ms = 8'000;
});
add("@avenge", "Passive: killing the champion that killed an ally (in the last 60 s) brings that ally back at once", [](SkillDef& s) {  // (Akshan-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.avenge = true;
});
add("@hunt", "Passive: enemy champions under 50 % health are sensed by you, and you run 25 % faster toward them", [](SkillDef& s) {  // (Warwick-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.seek_pct = 50, s.seek_who = 1, s.seek_haste = 25;
});
add("@mercy", "Passive: you run 30 % faster toward ally champions under 40 % health", [](SkillDef& s) {  // (Soraka-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.seek_pct = 40, s.seek_who = 2, s.seek_haste = 30;
});
add("@blob_strike", "A punch that drops a blob where it ends: picking it up heals you 4 % of your max health", [](SkillDef& s) {  // (Zac-like)
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 90, s.speed = 1'600, s.cd_ms = 9'000, s.drop_ms = 6'000, s.drop_pick = 1, s.drop_heal_pct = 4;
});
add("@fourth_spell", "Passive: every 4th skill hit stuns the enemy it hits for 1.2 s", [](SkillDef& s) {  // (Annie-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.proc = 2, s.proc_every = 4, s.proc_counts = 2, s.proc_cc = StatusKind::Stun, s.proc_cc_ms = 1'200;
});
