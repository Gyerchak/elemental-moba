{.name = "Swift Step", .kind = K::Blink, .range = 1'200, .cast_ms = 0, .cd_ms = 0,
 .desc = "Blink up to 1200; +40 % move speed and +35 agility for 6 s", .teleport = true,
 .stat_changes = {{SC{.key = StatKey::MoveSpeedPct, .value = 4'000, .how = 1, .ms = 6'000}, SC{.key = StatKey::Agility, .value = 3'500, .how = 1, .ms = 6'000}}}},
