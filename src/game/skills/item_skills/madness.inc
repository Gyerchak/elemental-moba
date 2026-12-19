{.name = "Madness", .kind = K::Haste, .cast_ms = 0, .cd_ms = 0, .dur_ms = 6'000, .cc_val = 30,
 .desc = "+100 % attack speed, +30 % move speed for 6 s; you are silenced and lose 8 defence", .self_cc = C::Silence, .self_cc_ms = 6'000,
 .stat_changes = {{SC{.key = StatKey::AttackSpeed, .value = 10'000, .how = 1, .ms = 6'000}, SC{.key = StatKey::Defence, .value = -800, .how = 1, .ms = 6'000}}}},
