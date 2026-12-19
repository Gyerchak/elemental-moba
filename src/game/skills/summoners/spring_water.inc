// Heal: me and the ally nearest the cursor, a short burst of speed
{{.name = "Spring Water", .kind = K::Heal, .radius = 850, .cast_ms = 0, .cd_ms = 240'000,
  .desc = "Heal yourself and the ally nearest the cursor (within 850) for 80 + 15 per level; both +30 % speed for 2 s. Cooldown 240 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Heal)}, 80, 15},
