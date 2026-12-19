// [sec-vision] [U-693] Clairvoyance (V1.0 … V5.21, rule value ward_era 3 or 4): 5 s of sight 1 200 around a point anywhere, its bushes too;
// no true sight (hidden units stay hidden) [CV]
{{.name = "Far Glimpse", .kind = K::Redirect, .radius = 1'200, .cast_ms = 0, .cd_ms = 60'000,
  .desc = "Glimpse any place of the map: you see 1200 around it, its bushes too, for 5 s (hidden units stay hidden). Cooldown 60 s",
  .turns_caster = false, .summoner = std::uint8_t(Summoner::Clairvoyance)}},
