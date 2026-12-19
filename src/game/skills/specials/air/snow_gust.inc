{Element::Air, {.name = "Snow Gust", .kind = K::Burst, .sub = S::Air, .dmg = 40, .dmg_rank = 15, .ep = 25, .range = 800, .radius = 200,
                .cast_ms = 250, .cd_ms = 16'000, .dur_ms = 4'000, .delay_ms = 300, .cc = C::Blind, .cc_ms = 1'200, .cc_val = 30,
                .desc = "Snow bending: takes a snow cloud, or the snow of glacier and ice, near you and throws it at a point: a snow cloud for 4 s "
                        "(it blocks sight) and a weak blind (30 %); needs snow close by",
                .env_bend = true, .needs_range = 400, .snow_bend = true}},
