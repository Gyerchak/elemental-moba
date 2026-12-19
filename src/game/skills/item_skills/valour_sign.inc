{.name = "Valour Sign", .kind = K::Burst, .range = 1'000, .radius = 60, .cast_ms = 0, .cd_ms = 0, .targeted = true,
 .desc = "An enemy loses 25 defence for 7 s", .stat_changes = {{SC{.key = StatKey::Defence, .value = -2'500, .ms = 7'000}}}},
