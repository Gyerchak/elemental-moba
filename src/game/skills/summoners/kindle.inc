// Ignite: true damage over 5 s + grievous wounds
{{.name = "Kindle", .kind = K::Bolt, .range = 600, .cast_ms = 0, .cd_ms = 180'000, .targeted = true,
  .desc = "Set an enemy alight: 70 + 20 per level damage over 5 s that no defence lowers, and 40 % less healing for them (a wet enemy does not catch fire). Cooldown 180 s",
  .summoner = std::uint8_t(Summoner::Ignite)}, 70, 20},
