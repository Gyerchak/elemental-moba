{.name = "Crushing Step", .kind = K::Blink, .range = 1'200, .cast_ms = 0, .cd_ms = 0,
 .desc = "Blink up to 1200; +25 strength and +20 % attack for 6 s", .teleport = true,
 .stat_changes = {{SC{.key = StatKey::Strength, .value = 2'500, .how = 1, .ms = 6'000}, SC{.key = StatKey::Attack, .value = 2'000, .pct = true, .how = 1, .ms = 6'000}}}},
