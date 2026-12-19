add("@rebound_ward", "1.5 s: enemy projectiles that reach you fly back at their owner, and you run 30 % faster", [](SkillDef& s) {  // (Mel W-like, the older one; the newer one: @reflect)
    s.kind = SkillKind::Shield, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cast_ms = 0, s.cd_ms = 22'000, s.dur_ms = 1'500, s.self_cc = StatusKind::Reflect, s.self_cc_ms = 1'500;
    s.stat_changes[0] = {StatKey::MoveSpeedPct, 3'000, false, 1, 1, 1'500};
});
add("@aura_taunt", "Ultimate: 2 s you stand still, taunting the enemies around you every half second and taking 50 % less damage", [](SkillDef& s) {  // (old Galio R-like)
    s.kind = SkillKind::Field, s.range = 0, s.radius = 550, s.dmg = 30, s.dmg_rank = 20, s.ad = 0, s.ap = 20, s.dur_ms = 2'000, s.tick_ms = 500, s.follow = true,
    s.cc = StatusKind::Taunt, s.cc_ms = 600, s.cd_ms = 120'000, s.ultimate = true, s.self_cc = StatusKind::DamageReduction, s.self_cc_ms = 2'000, s.self_cc_val = 50,
    s.self_root_ms = 2'000, s.arcane = true;
});
add("@package_drop", "Passive: every 4 minutes a package appears by your fountain; picking it up makes your next W twice as strong and twice as big (within 60 s)", [](SkillDef& s) {  // (old Corki package-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.pickup_ms = 240'000, s.pickup_at = 1, s.pickup_max = 1, s.empower_skills = 1,
    s.empower_skill_pct = 100, s.empower_skill_size = 100, s.empower_skill_ms = 60'000, s.empower_slots = 4;
});
add("@chimes", "Passive: a chime appears somewhere on the map every 30 s (4 at most, seen by your team); taking one gives 30 XP, 5 % health and a short burst of speed, and your chime skills grow", [](SkillDef& s) {  // (Bard passive-like)
    s.kind = SkillKind::Passive, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.pickup_ms = 30'000, s.pickup_max = 4, s.xp_on_hit = 30, s.drop_heal_pct = 5,
    s.drop_buff = StatusKind::Haste, s.drop_buff_ms = 2'000, s.drop_buff_val = 25;
});
add("@chime_bolt", "A bolt that slows; +4 % damage for each chime you took (at most +200 %)", [](SkillDef& s) {  // (Bard meep-like)
    s.kind = SkillKind::Bolt, s.range = 900, s.width = 70, s.speed = 1'500, s.dmg = 60, s.dmg_rank = 30, s.ad = 0, s.ap = 50, s.cd_ms = 6'000, s.arcane = true,
    s.cc = StatusKind::Slow, s.cc_ms = 1'000, s.cc_val = 30, s.scale_by = std::uint8_t(ScaleBy::Pickups), s.scale_pm = 40, s.scale_max = 200;
});
