// [U-614] Dota-like / Smite-like sections (worker dota); each works only where its section is allowed
add("@steal_last", "Dota-like: a bolt; the enemy champion it hits loses nothing, but you get its last cast skill on T (or Y) for 60 s", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 20'000, s.ultimate = true,
    s.arcane = true, s.steal = 1, s.steal_ms = 60'000;
});
add("@steal_pick", "Dota-like: a bolt; then press the key of the hit champion's skill you want (not its ultimate) within 3 s: it is yours for 45 s", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 24'000, s.arcane = true,
    s.steal = 2, s.steal_ms = 45'000;
});
add("@steal_any", "Dota-like: a bolt; then press the key of ANY skill of the hit champion, its ultimate too, within 3 s: it is yours for 45 s", [](SkillDef& s) {
    s.kind = SkillKind::Bolt, s.range = 800, s.width = 70, s.speed = 2'000, s.dmg = 40, s.dmg_rank = 20, s.cd_ms = 60'000, s.ultimate = true,
    s.arcane = true, s.steal = 3, s.steal_ms = 45'000;
});
// [U-614] one skill for both sections (League's @ultimate_thief is a second name of it, see find_skill)
add("@steal_ultimate", "Chains an enemy champion: you get its ultimate on this key for 60 s (one cast)", [](SkillDef& s) {  // (Sylas R-like)
    s.kind = SkillKind::Bolt, s.targeted = true, s.range = 950, s.width = 60, s.speed = 2'000, s.dmg = 0, s.dmg_rank = 0, s.ad = 0, s.cd_ms = 80'000,
    s.ultimate = true, s.arcane = true, s.steal = 4, s.steal_to = 9, s.steal_once = true, s.steal_ms = 60'000;
});
