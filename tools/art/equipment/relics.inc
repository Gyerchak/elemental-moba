// [U-777] Crystals, talismans, spirits and unusual equipment.
void Art::stonework() {
    const bool heart = has("heart"), raw = has("shard prism chip crystal splinter core frost");
    pose(50, 50, heart ? pick(24) - 12 : pick(42) - 21);
    if (heart) {
        path("M50 88L10 47 12 25 22 14 39 13 50 24 61 12 79 15 90 31 88 47Z", silk, ink, 4.4);
        fill("M51 85L29 43 50 30 69 44Z", glass);
        fill("M29 43L12 42 17 26 37 17 47 25Z", white, .64);
        fill("M51 85L69 44 87 46Z", ink, .32);
        line("M50 88L30 44 50 26 69 44 50 88M13 44H30M69 44H87M61 18L77 22", d.tip, 1.9);
        if (grand) {
            for (int i : {-1, 1}) wing(50 + 10 * i, 62, i, .91);
        }
        if (has("cinder")) emblem(50, 45, 1.69, 5);
        sparkle(27, 25, 1.3);
    } else if (raw) {
        const auto crystal = [&](double x, double y, double a, double size) {
            begin(x, y, a, size);
            path("M-22 12L-17 -20 2 -40 20 -19 20 18 2 38Z", silk, ink, 3.8);
            fill("M-18 -14L-5 -7 0 32 -18 13Z", d.tip, .78);
            fill("M-4 -9L2 -37 18 -17Z", white, .88);
            fill("M-3 -5L18 -16 8 17 0 30Z", d.body);
            line("M-16 -19L-5 -8 19 -17M-3 -6L1 32", white, 1.8);
            end();
        };
        if (has("prism core")) {
            crystal(50, 44, 0, 1.14);
            path("M49 85L13 69 22 50 47 60 77 48 87 70Z", gil);
            path("M23 60L50 68 75 58 51 77Z", silk);
            gem(51, 67, 9);
        } else {
            crystal(49, 45, 11, 1.07);
            if (!has("moon shard") || has("void")) crystal(72, 58, 47, .56);
            if (has("quartz void frost"))
                crystal(26, 65, -26, .46);
            else
                line("M20 74Q44 95 78 71", gold, 2.1);
        }
        sparkle(40, 27, 1.11);
    } else if (has("tear")) {
        path("M50 7Q5 56 24 77Q51 103 77 77Q94 58 50 7Z", glass);
        line("M26 56Q33 40 41 35M28 66L30 71", white, 4.4);
    } else if (has("gem")) {
        const auto cut = [&](int side, double scale) {
            begin(side == 0 ? 50 : 50 + 19 * side, side == 0 ? 50 : 50 + 6 * side, 14 * side, scale);
            path("M-41 -11L-21 -31 21 -31 41 -11 0 36Z", silk);
            fill("M-20 -29L-9 -10 15 -29Z", white, .93);
            fill("M-39 -10L-12 -9 0 34Z", d.tip, .63);
            line("M-39 -10H39M-21 -29L-11 -10 0 35 14 -10 22 -28", ivory, 2);
            end();
        };
        if (has("twin")) {
            cut(-1, .74);
            cut(1, .63);
        } else
            cut(0, 1);
        sparkle(18, 34, 1.1);
    } else {
        path("M10 58L21 23 43 11 69 19 89 47 79 76 41 88 19 77Z", silk);
        fill("M14 57L45 68 77 48 85 51 76 74 40 85 20 74Z", ink, .39);
        fill("M24 28L44 14 64 21 41 31 16 53Z", d.tip, .8);
        line("M20 62L41 70 76 57M46 78L68 71", gold, 2.1);
        if (has("truth watcher"))
            eye(51, 43, 1.25);
        else if (has("warden"))
            emblem(51, 43, 1.34, 4);
        else if (has("lodestone")) {
            line("M26 49L74 43M31 55L71 49", ivory, 3);
            gem(52, 47, 9);
        } else
            emblem(50, 45, 1.33, pick(7));
    }
    finish();
}

void Art::pendant() {
    const bool tile = has("talisman token seal signet");
    pose(50, 48, pick(40) - 20);
    line("M12 12L20 26Q25 37 51 43Q81 31 83 11", ink, 8);
    line("M12 12L20 26Q25 37 51 43Q81 31 83 11", gil, 4.1);
    for (double x : {25, 75}) bead(x, 29, 6);
    dot(50, 34, 7, ink, gold, 4);
    tassel(50, 78, -14, .56, has("fire") ? silk : red);
    if (tile) {
        path("M50 30L80 50 74 78 50 87 25 79 19 51Z", gil);
        path("M50 39L72 53 68 72 49 81 31 73 27 53Z", silk);
        if (has("unbowed bulwark"))
            emblem(50, 59, 1.39, 4);
        else
            emblem(50, 59, 1.14, pick(7));
    } else if (has("jade twin spring mossy oasis shade moonstone")) {
        dot(50, 59, 28, glass, ink, 3.4);
        dot(50, 59, 12, ink, brass, 2.6);
        line("M27 58Q31 37 50 36M54 82Q72 80 74 60", d.tip, 3.1);
        if (has("moon")) emblem(51, 60, .85, 3);
        if (has("oasis")) {
            for (int i : {-1, 1}) wing(50 + 7 * i, 54, i, .93);
            bead(50, 58, 14);
            lotus(50, 80, .79, paper);
        } else if (has("spring"))
            lotus(51, 76, .62, paper);
        if (has("twin")) {
            path("M22 59A28 28 0 0 1 77 58Q66 39 49 56Q36 69 22 59Z", paper);
            dot(52, 45, 5, silk);
        }
        if (has("jade")) sparkle(32, 43, 1.26);
    } else {
        if (has("wind quickstep"))
            for (int i : {-1, 1}) wing(50 + 10 * i, 53, i, .91);
        path("M50 32Q53 42 76 50Q70 72 50 90Q32 78 23 50Q44 42 50 32Z", gil);
        path("M50 42L67 54 62 68 50 81 37 68 32 54Z", silk);
        if (has("stone_and_wind wind_and_fire fire_and_stone")) {
            const S secondary = has("wind_and_fire") ? red : has("stone_and_wind") ? iron : gil;
            path("M50 41Q73 56 50 80C34 66 64 58 50 41Z", secondary, ink, 1.8);
            dot(47, 54, 3, ivory);
            dot(54, 67, 3, ink);
        } else
            emblem(50, 60, .97, has("fire") ? 5 : pick(7));
    }
    finish();
}

void Art::band() {
    const bool lens = has("lens sight"), ring = has("ring halo"), pupil = has("eye sight seers");
    pose(50, 50, ring ? pick(46) - 24 : pick(20) - 10);
    if (ring) {
        oval(47, 56, 30, 35, "none", ink, 16);
        oval(47, 56, 30, 35, "none", has("clay bone") ? wood : gil, 11);
        line("M20 53Q22 80 42 85M55 86L65 82", ivory, 3);
        path("M23 16Q46 10 69 19L65 36 30 36Z", gil);
        if (has("moss"))
            lotus(48, 38, .96);
        else if (has("squire turtle")) {
            dot(48, 24, 16, silk, gold, 2.9);
            emblem(48, 24, .92, 4);
        } else
            gem(48, 24, 16);
        sparkle(31, 15, .88);
    } else if (lens) {
        begin(44, 42, -39);
        path("M-8 22H8L10 51 5 64H-4L-10 52Z", wood);
        line("M-8 41H7M-7 54H7", gold, 3.9);
        dot(0, 0, 35, gil, ink, 3.2);
        dot(0, 0, 28, glass, ink, 3.8);
        if (has("four_nations")) {
            int n = 0;
            for (S col : {"#e47556", "#b5cc66", "#69cbeb", "#f0dfc2"}) {
                begin(0, 0, n++ * 90);
                path("M0 0L-14 -14Q0 -24 14 -14Z", col, ink, 1.5);
                end();
            }
        } else if (!pupil)
            emblem(0, 0, 1.14, has("ember") ? 5 : has("void") ? 3 : 6);
        line("M-21 -7Q-16 -20 1 -22", white, 3);
        end();
        if (pupil) eye(44, 42, .94);
        sparkle(27, 18, .96);
    } else {
        if (has("focus") || grand) {
            path("M11 40L28 50 50 75 76 48 88 38 81 75 50 91 19 75Z", gil);
            path("M11 40L31 48 50 10 71 48 89 40 71 66 50 84 28 67Z", silk);
        } else if (has("spirit_pearl")) {
            path("M9 49Q7 89 50 88Q91 87 92 44L66 59 49 84 30 60Z", gil);
        }
        bead(49, 46, has("focus") || grand ? 27 : 33);
        if (pupil)
            eye(49, 46, 1.27);
        else if (has("lotus pearl"))
            lotus(50, 84, .95, has("spirit") ? paper : gil);
        else if (has("warriors"))
            emblem(49, 46, 1.41, 4);
        else if (!has("frost_bead"))
            emblem(49, 46, 1.24, pick(7));
        if (has("orb")) line("M18 45Q-12 96 66 60Q107 40 78 26", gold, 3);
        sparkle(29, 24, 1.12);
    }
    finish();
}

void Art::chain() {
    if (has("net cage")) {
        pose(50, 50, -18);
        for (int i = 18; i <= 80; i += 15) {
            line(std::format("M{} 14V82M14 {}H82", i, i), ink, 6);
            line(std::format("M{} 14V82M14 {}H82", i, i), gil, 3);
        }
        gem(48, 48, 13);
        finish();
        return;
    }
    pose(49, 51, 10 + pick(18));
    for (int i = 0; i < 5; i++) {
        begin(22 + i * 14, 81 - i * 16, i % 2 ? 70 : 29);
        oval(0, 0, 10, 19, "none", ink, 11);
        oval(0, 0, 10, 19, "none", i % 2 ? gil : iron, 6);
        line("M-7 8Q-12 -10 -3 -17", white, 1.4);
        if (has("thorn")) path("M8 6L20 0 9 -5Z", paper, ink, 1.8);
        end();
    }
    if (has("binding")) {
        path("M35 42Q35 18 63 26L69 50H58L53 33 46 36 44 48Z", gil);
        path("M25 42H74L69 79 33 75Z", silk);
        gem(50, 58, 10);
    }
    finish();
}

void Art::creature() {
    if (has("fang tooth talon claw jaw horn") && !has("pup")) {
        pose(51, 51, has("horn") ? -31 : pick(38) - 19);
        if (has("horn")) {
            path("M15 75Q42 63 46 17L85 42Q63 86 15 75Z", paper);
            fill("M23 74Q56 62 57 29L77 44Q56 76 23 74Z", brass, .44);
            path("M34 59Q49 73 61 71L68 62 42 48Z", silk);
            oval(65, 29, 22, 10, ink, gold, 4);
        } else {
            if (has("claw pack jaw"))
                for (int i : {-1, 1}) {
                    begin(49 + i * 21, 38, i * 22, .72);
                    path("M-13 0L18 -3Q23 33 -19 56Q-4 32 -13 0Z", silk);
                    end();
                }
            path("M30 22Q51 6 80 23C83 54 57 82 23 89Q47 64 30 22Z", paper, ink, 3.6);
            fill("M34 26Q58 60 26 87Q70 64 70 28Z", silk, .85);
            line("M42 70Q55 62 61 49", white, 2.7);
            path("M26 19Q46 3 82 19L77 34Q48 27 30 39Z", gil);
            gem(53, 25, 11);
            if (has("leech thirsty venom blood")) path("M25 70Q11 86 23 93Q39 92 25 70Z", glass, ink, 1.8);
            if (has("bloodied")) tassel(67, 30, -32, 1.17);
            if (has("shattering")) line("M49 39L58 49 51 52 61 61", ink, 3.1);
        }
        finish();
        return;
    }
    if (has("wing")) {
        for (int i : {-1, 1}) {
            wing(50, 54, i, 1.31);
            wing(50, 67, i, .84);
        }
        gem(50, 56, 11);
        return;
    }
    if (has("falcon hawk hatchling")) {
        pose(49, 50, -4);
        if (has("hatchling")) {
            feather(54, 44, 38, .68);
            feather(61, 42, 70, .52, paper);
        }
        path("M9 25L32 29Q57 3 84 35L94 35 82 49 90 49 72 62 74 75 59 69 44 89 37 72 21 76 28 57Z", silk);
        path("M17 44Q34 17 66 30L85 43 61 44 80 54 51 54 65 67 43 64 29 73Z", paper);
        path("M26 41L57 34 47 49 37 51Z", ink);
        dot(42, 42, 4, gold);
        path("M26 43Q5 47 14 66Q18 57 35 55Z", gil);
        line("M28 69L42 78 58 70", gold, 3);
        finish();
        return;
    }
    pose(50, 51, pick(16) - 8);
    for (int i : {-1, 1}) {
        begin(50, 0, 0, i, 1);
        path(has("bison") ? "M13 36Q39 42 42 6Q54 41 29 51Z" : "M14 25L44 9 35 43Z", has("bison") ? paper : silk);
        end();
    }
    path("M16 53Q15 24 46 16Q85 13 85 54L81 69 73 67Q53 96 27 72L18 76Z", has("bison") ? paper : silk);
    if (has("seedling")) lotus(50, 28, .76, silk);
    if (has("lizard pup")) emblem(50, 24, .85, 5);
    for (int i : {-1, 1}) {
        begin(50, 50, 0, i, 1);
        path("M10 4L30 -6 22 8 13 9Z", ink);
        dot(19, 3, 3, ivory);
        end();
    }
    oval(50, 70, 19, 13, wood);
    dot(42, 69, 3, ink);
    dot(58, 69, 3, ink);
    finish();
}

void Art::relic() {
    if (has("sleigh")) {
        pose(49, 51, -13);
        line("M21 68L29 78M68 68L76 78", ink, 8);
        line("M21 68L29 78M68 68L76 78", gold, 4);
        path("M10 19L27 17 42 46 79 48 89 34 85 61 74 69H27Z", silk);
        path("M28 34L38 19 43 23 54 46 34 44Z", red);
        line("M11 80H84Q91 79 93 71M26 51Q67 65 82 48", gold, 4);
        wing(42, 48, 1, .98);
        finish();
        return;
    }
    if (has("seraph echo_of_dawn silverglow sun_crest")) {
        pose(51, 48, has("sun_crest") ? -11 : 0);
        if (has("echo_"))
            for (int i = 1; i < 4; i++) dot(50, 49, 10 * i, "none", d.tip, 2.1);
        for (int i : {-1, 1}) {
            wing(50, 36, i, 1.3);
            wing(50, 54, i, 1.02);
            wing(50, 67, i, .68);
        }
        path("M50 7L65 40 50 92 33 41Z", gil);
        gem(50, 45, 17);
        if (has("seraph")) oval(50, 13, 22, 6, "none", gold, 3.8);
        if (has("sun_crest")) bead(50, 43, 17, gil);
        sparkle(42, 34, 1.25);
        finish();
        return;
    }
    if (has("cage")) {
        line("M32 17Q50 -6 67 18", gold, 4.2);
        path("M22 30Q49 0 78 30L80 75H20Z", silk);
        dot(50, 55, 18, red, ink, 3.3);
        for (int i = 0; i < 4; i++) {
            begin(26 + i * 16, 32);
            path("M-4 -1H5V45H-4Z", iron, ink, 1.7);
            end();
        }
        path("M14 24H85V34H14ZM12 74H87V85H12Z", gil);
        gem(50, 29, 9);
        return;
    }
    if (has("spirit_still")) {
        path("M32 16H57V36Q86 46 77 76Q50 96 21 75Q7 53 33 36Z", glass);
        path("M20 53Q37 47 50 52Q66 58 74 53Q76 86 43 83Q19 81 20 53Z", silk);
        path("M23 13H64L88 29 89 50 82 51 79 36 66 27H23Z", gil);
        line("M23 71L79 64", gold, 5);
        bead(49, 67, 10);
        return;
    }
    if (has("fallen_star starlit eight_fold")) {
        pose(50, 50, 24);
        for (int i = 0; i < 5; i++) {
            begin(50, 50, i * 72);
            path("M-13 -6L0 -47 14 -6Z", gil);
            fill("M0 -43L12 -7 0 -18Z", ivory);
            end();
        }
        dot(50, 50, 19, glass, ink, 3);
        emblem(50, 50, 1.1, pick(7));
        finish();
        return;
    }
    if (has("hourglass")) {
        pose(51, 51, 11 + pick(13), .96);
        for (int side : {-1, 1}) {
            begin(50, 50, 0, 1, side);
            path("M-25 -35Q-27 -12 -3 1H3Q29 -17 25 -35Z", glass);
            path("M-31 -32L-34 -43H33L30 -32Z", gil);
            line("M-26 -38H20", ivory, 2.5);
            end();
        }
        path("M30 27H68Q58 41 49 46Z", gil, brass, 1.8);
        path("M32 79L50 66 69 79Z", paper, brass, 1.5);
        line("M50 44V70", gold, 2);
        finish();
        return;
    }
    if (has("feather relic wisp")) {
        feather(29, 85, 32, 1.21);
        gem(31, 77, 9);
        if (has("wisp")) sparkle(45, 34, 2);
        return;
    }
    if (has("drum hymn")) {
        pose(50, 51, -11);
        path("M15 37L24 79Q58 92 78 77L85 37Z", silk);
        line("M19 48L33 72 46 49 57 76 71 47 80 69", gold, 3);
        oval(50, 36, 35, 17, paper, ink, 4);
        oval(50, 36, 27, 12, "none", brass, 2);
        line("M39 40L76 9M65 39L23 10", ink, 7);
        line("M39 40L76 9M65 39L23 10", gold, 3);
        bead(74, 11, 6, red);
        bead(26, 11, 6, red);
        finish();
        return;
    }
    if (has("pipe")) {
        line("M16 83L77 28", ink, 13);
        line("M16 83L77 28", wood, 7);
        path("M51 13L86 16 83 47 65 51Z", silk);
        oval(69, 16, 19, 6, ink, gold, 3);
        gem(71, 35, 8);
        return;
    }
    if (has("toy reel")) {
        pose(50, 49, -18);
        path("M42 20Q49 2 76 7Q94 11 89 43L84 48Q94 13 73 12Q51 11 48 23Z", paper);
        oval(50, 46, 24, 33, wood, gold, 2.5);
        bead(39, 46, 28);
        dot(39, 46, 16, gil, ink, 3);
        gem(39, 46, 10);
        tassel(49, 76, -24, .64);
        finish();
        return;
    }
    if (has("dice")) {
        for (int i : {-1, 1}) {
            begin(50 + i * 15, 50 + i * 13, 18 * i);
            path("M-22 -13L-7 -26 18 -26 25 9 13 22 -20 22Z", gil);
            path("M-22 -14H11L14 21H-20Z", i < 0 ? paper : silk);
            for (int j : {-1, 1}) dot(j * 9 - 4, j * 8 + 3, 4, ink);
            dot(-4, 3, 3.8, ink);
            end();
        }
        return;
    }
    if (has("wedge cracker")) {
        pose(49, 52, 36);
        path("M26 13H73L70 48 49 95 27 48Z", iron);
        fill("M31 15L46 20 48 84 32 40Z", white);
        path("M21 10L78 11 74 27H24Z", gil);
        gem(49, 38, 10);
        if (has("citadel")) {
            path("M12 5H31V17H41V5H57V17H68V5H87L77 31H24Z", iron);
            gem(50, 26, 8);
        }
        finish();
        return;
    }
    if (has("rite brand fire_charge ember_sprite")) {
        if (has("rebels")) {
            path("M9 29L47 10 92 21 72 51 50 88 23 57Z", gil);
            emblem(50, 45, 2, 5);
            return;
        }
        if (has("brand fire_charge")) {
            pose(50, 50, has("brand") ? -27 : 26);
            path("M21 16H76L83 67 53 89 20 71Z", silk);
            path("M27 23H71L75 65 51 79 27 66Z", night, gold, 2);
            emblem(51, 49, 1.83, has("brand") ? 5 : 6);
            if (has("brand")) tassel(76, 49, -18, .83);
            finish();
            return;
        }
        pose(50, 53, 18);
        path("M20 53Q11 22 48 4Q38 27 63 34L75 17C92 56 82 82 48 89Q15 85 9 50Z", silk);
        fill("M38 81Q20 57 42 33Q41 55 56 59L66 42Q81 73 48 81Z", gold);
        if (has("sprite"))
            eye(48, 59, .94);
        else
            gem(49, 66, 12);
        finish();
        return;
    }
    if (has("lotus_tile")) {
        pose(50, 50, 17);
        path("M13 10H84L90 82 81 90 13 89Z", wood);
        path("M13 10H84V81H13Z", paper);
        line("M18 15H79V75H18Z", brass, 2.4);
        lotus(48, 65, 1.06, silk);
        finish();
        return;
    }
    pose(50, 50, 14 - pick(23));
    dot(50, 50, 40, gil, ink, 3.8);
    dot(50, 50, 34, night, ink, 2.4);
    for (int i = 0; i < 8; i++) {
        begin(50, 50, i * 45);
        path("M-6 -23L0 -35 6 -23 0 -12Z", i % 2 ? silk : paper, ink, 1.8);
        end();
    }
    dot(50, 50, 19, glass, gold, 2);
    emblem(50, 50, 1.22, pick(7));
    if (has("compass disc")) path("M39 72L45 48 65 24 57 52Z", red, ink, 1.6);
    finish();
}
