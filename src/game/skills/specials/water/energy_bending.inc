{Element::Water, {.name = "Energy Bending", .kind = K::Burst, .range = 300, .radius = 70, .cast_ms = 800, .cd_ms = 60'000,
                  .cc = C::Mute, .cc_ms = 3'000, .targeted = true,
                  .desc = "Energy bending, not magic: touch an enemy close by and block all of its bending for 3 s (chi block); long cooldown. "
                          "It takes no water from around you: it changes the state of the energy in the body. Cast by an Avatar it also gives the allies "
                          "near it back the bending they lost",
                  .restore_bending = true}},  // [avl-b2] [U-719] E2
