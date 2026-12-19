{.name = "Blood Thorn", .kind = K::Burst, .range = 900, .radius = 60, .cast_ms = 0, .cd_ms = 0, .cc = C::Silence, .cc_ms = 5'000,
 .targeted = true, .desc = "Silences an enemy for 5 s; it takes 30 % more damage from autoattacks meanwhile",
 .stat_changes = {{SC{.key = StatKey::Defence, .value = -3'000, .pct = true, .ms = 5'000}}}},
