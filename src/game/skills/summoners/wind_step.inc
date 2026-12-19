// Flash: a short blink
{{.name = "Wind Step", .kind = K::Blink, .range = 425, .cast_ms = 0, .cd_ms = 300'000,
  .desc = "A gust carries you a short way toward the cursor at once (over walls). Cooldown 300 s", .turns_caster = false, .teleport = true,
  .summoner = std::uint8_t(Summoner::Flash)}},
