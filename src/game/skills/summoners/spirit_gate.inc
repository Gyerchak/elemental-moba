// Teleport: a 4 s channel to an own building, minion or ward
{{.name = "Spirit Gate", .kind = K::Redirect, .cast_ms = 0, .cd_ms = 360'000,
  .desc = "Open a spirit gate: after 4 s you step out at the own building, minion or ward nearest the cursor. Cooldown 360 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Teleport)}},
