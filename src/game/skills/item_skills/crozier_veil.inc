{.name = "Crozier Veil", .kind = K::Burst, .sub = S::Air, .range = 0, .radius = 500, .cast_ms = 0, .cd_ms = 0, .cc = C::Slow,
 .cc_ms = 4'000, .cc_val = 30, .desc = "You turn half-spirit for 4 s (no autoattacks, much more defence); enemies around are slowed by 30 %",
 .self_cc = C::Disarm, .self_cc_ms = 4'000, .stat_changes = {{SC{.key = StatKey::Defence, .value = 50'000, .how = 1, .ms = 4'000}}}},
