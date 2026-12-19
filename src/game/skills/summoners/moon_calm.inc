// [U-699] Clarity (League wiki: "Restores 50 % maximum mana to yourself and 25 % to nearby allied champions"; exclusive to the Howling
// Abyss, "[V5.22] Disabled on Summoner's Rift and Twisted Treeline"): only where a mode's pick.summoners lists it (World::cast_summoner)
{{.name = "Moon Calm", .kind = K::Redirect, .radius = 600, .cast_ms = 0, .cd_ms = 240'000,
  .desc = "The calm of the moon: you get back 50 % of your max mana, the allies within 600 25 % of theirs. Cooldown 240 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Clarity)}, 50, 25},
