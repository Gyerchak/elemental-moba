{.name = "Ether Blast", .kind = K::Burst, .sub = S::Air, .dmg = 150, .ep = 60, .range = 800, .radius = 60, .cast_ms = 0, .cd_ms = 0,
 .cc = C::Disarm, .cc_ms = 4'000, .targeted = true, .desc = "An enemy turns half-spirit for 4 s: no autoattacks, 40 % less magic resistance",
 .stat_changes = {{SC{.key = StatKey::MagicResist, .value = -4'000, .ms = 4'000}}}},
