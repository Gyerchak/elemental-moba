{{.name = "Raise the Guard", .kind = K::Redirect, .range = 1'000, .cast_ms = 0, .cd_ms = 240'000,
  .desc = "Your minion nearest the cursor (within 1000) rises as a great guard: twice its health, half again its attack. Cooldown 240 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Promote)}, 100, 50},
