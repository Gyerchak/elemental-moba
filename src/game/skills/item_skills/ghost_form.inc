{.name = "Ghost Form", .kind = K::Haste, .cast_ms = 0, .cd_ms = 0, .dur_ms = 4'000,
 .desc = "You turn half-spirit for 4 s: no autoattacks, much more defence", .self_cc = C::Disarm, .self_cc_ms = 4'000,
 .stat_changes = {{SC{.key = StatKey::Defence, .value = 50'000, .how = 1, .ms = 4'000}}}},
