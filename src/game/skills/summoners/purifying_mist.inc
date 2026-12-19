// Cleanse: every crowd control off (usable while held), then tenacity
{{.name = "Purifying Mist", .kind = K::Redirect, .cast_ms = 0, .cd_ms = 210'000,
  .desc = "Usable while held: every crowd control and slow is washed off, then 65 % tenacity for 3 s. Cooldown 210 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Cleanse)}},
