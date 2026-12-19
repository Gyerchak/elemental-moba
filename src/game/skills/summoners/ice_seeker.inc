// [U-691] [sec-modes] Mark / Dash (ARAM's snowball): a long thin bolt; the first enemy hit takes true damage and is marked (seen
// 3 s); cast again within 3 s: an Ice Dash to it (World::snowball_cast; a hit gives back 25 % of the cooldown). Its range, width,
// cooldown and damage are the mode's numbers (snowball.*, lol_modes.cpp mode_ability)
{{.name = "Ice Seeker", .kind = K::Bolt, .range = 1'600, .width = 80, .speed = 1'300, .cast_ms = 0, .cd_ms = 80'000, .casts = 2, .recast_ms = 3'000,
  .desc = "Throw a snowball: the first enemy hit takes 15 + 5 per level damage that no defence lowers and is seen for 3 s. Cast again within 3 s to dash to it (the same damage again; a dash gives back 25 % of the cooldown). Cooldown 80 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::IceSeeker)}, 15, 5},
