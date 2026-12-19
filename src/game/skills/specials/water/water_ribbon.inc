{Element::Water, {.name = "Water Ribbon", .kind = K::Bolt, .sub = S::Water, .dmg = 85, .dmg_rank = 40, .ep = 55, .range = 1'800, .width = 90,
                  .speed = 1'000, .cast_ms = 150, .cd_ms = 12'000, .cost = 50, .cc = C::Slow, .cc_ms = 1'000, .cc_val = 30,
                  .pierce = true, .move = CastMove::Free,
                  .desc = "Hold the key: a ribbon of water follows your mouse as fast as you move it (at most 1 200 a second) and waits where the "
                          "mouse rests, for up to 3 s; then it flies on by itself",
                  .control = 1, .draw_speed = 2, .draw_cap = 1'200, .draw_ms = 3'000}},
