// Smite: true damage to a monster or minion (2 charges) — [sec-roles] [U-687] League's current one, World::lol_smite (lol_jungle.cpp)
{{.name = "Spirit Strike", .kind = K::Redirect, .range = 500, .cast_ms = 0, .cd_ms = 15'000, .targeted = true,
  .desc = "Strike a monster or minion for 600 damage that no defence lowers (an epic monster near the cursor if none is under it). A hatchling makes it grow: 15 offerings 1 000 and champions too (40, 20 % slow), 35 offerings 1 400 to every monster around. Only the jungler takes it. 2 charges (the second at 0:48), 90 s each",
  .turns_caster = false, .hits = 0x3e, .charges = 2, .charge_ms = 90'000, .charge_gap_ms = 15'000, .summoner = std::uint8_t(Summoner::Smite)}},  // ([cmp-lol] 15 s between casts: the gap was the 0.3 s default)
