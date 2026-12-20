// [U-777] Sewn, lacquered and hammered pieces. A related set repeats its trim.
void Art::boots() {
    const bool shoe = has("sandal slippers soles"), fur = has("seal swamp");
    const bool flight = has("sky gale tempest quicksilver speed mercury messenger swift");
    pose(50, 51, -13 + pick(18), .96);
    if (shoe) {
        for (int i : {-1, 1}) {
            begin(50 + 17 * i, 50 + 7 * i, 20 + i * 4, .94);
            path("M-12 25L-15 -19Q-16 -34 -3 -37Q15 -38 16 -22L11 29Q0 41 -12 32Z", wood);
            path("M-11 20L-12 -22Q-12 -34 -1 -34Q10 -34 12 -23L9 25Q-2 34 -11 27Z", paper);
            if (has("slippers soles")) {
                path("M-13 7L-14 -24Q-12 -37 1 -37Q14 -35 15 -18L12 7Q0 -7 -13 7", silk);
                line("M-10 -25Q-3 -32 7 -30", white, 2.1);
                gem(0, -11, 7);
            } else if (has("wayfarer messenger")) {
                path("M-13 -19L12 -7V2L-13 -7ZM12 3L-10 15 -10 23 10 14Z", silk);
                if (has("messenger"))
                    wing(0, -18, i, .55);
                else
                    dot(1, 7, 5, gil, ink, 1.6);
            } else {
                line("M-12 7L0 -16 12 6M0 -16V-29", ink, 8);
                line("M-12 7L0 -16 12 6M0 -16V-29", d.body, 5);
                if (has("moonlit ghost"))
                    emblem(0, -13, .8, 3);
                else
                    bead(0, -14, 5);
                if (has("lucid")) lotus(0, 14, .49, silk);
            }
            end();
        }
    } else {
        path("M18 18H65L60 57Q74 71 86 65Q95 74 84 81Q66 90 44 82L35 80 31 85H13L16 65 21 55Z", has("leather fur") ? wood : silk);
        path("M15 66L30 59 51 59Q60 76 86 68L91 77Q78 88 52 83L31 78 28 82 14 82Z", has("greave treads") ? iron : wood);
        fill("M24 24L38 27 35 52 23 62Z", ink, .36);
        path("M14 77L31 74Q71 85 89 72L89 81Q66 92 33 82L28 87H14Z", gil);
        line("M52 62L41 69M58 67L51 74M66 70L60 76", gold, 2.8);
        if (fur) {
            path("M10 15L18 17 20 9 27 13 40 7 47 12 55 9 60 15 71 13 68 27 74 32 59 31 56 40 48 35 37 40 32 34 19 36 21 31 11 30Z", paper);
            line("M20 24L27 29 30 25 37 31 43 26 52 30 58 26", ivory, 3);
        } else {
            path("M12 16L64 10 69 26 16 32Z", has("greave iron") ? iron : gil);
            line("M17 20L60 15M21 39L52 34M21 49L50 44", ivory, 2);
        }
        if (has("gale"))
            feather(48, 47, 52, .73, paper);
        else if (flight)
            wing(47, 45, 1, 1.26);
        else if (grand || has("greave"))
            path("M34 28L53 19 61 46 41 61 34 51Z", iron);
        if (has("sky"))
            gem(40, 50, 9);
        else if (has("mercury quicksilver"))
            bead(40, 50, 10, iron);
        else if (has("spell"))
            emblem(40, 48, 1.15, has("seeker") ? 2 : 6);
        else if (has("stride current"))
            line("M26 62Q35 76 41 59Q49 42 57 58", d.tip, 4.6);
        else
            gem(40, flight ? 50 : 46, 9);
        if (name.ends_with("_ii")) sparkle(25, 34, 1.2);
    }
    finish();
}

void Art::armour() {
    const bool textile = has("cloth hide jerkin");
    const bool thorn = has("briar bramble");
    const S base = textile ? wood : has("platinum mirror scale") ? iron : silk;
    pose(50, 50, -6 + pick(12), .96);
    path("M20 15L38 11Q50 27 62 11L81 16 77 40 68 55 74 83 52 91 27 85 33 55 21 39Z", base);
    fill("M30 22L57 31 69 23 65 59 53 73 35 66Z", ink, .26);
    for (int side : {-1, 1}) {
        begin(50, 0, 0, side, 1);
        path("M11 12L27 10 43 21 45 38 26 44 18 26Z", base);
        fill("M21 16L27 13 39 22 42 32 36 26Z", ivory, .74);
        line("M28 37L43 32", gold, 3);
        if (thorn) path("M25 14L37 4 35 20 47 13 41 29 35 23Z", paper);
        end();
    }
    if (has("jerkin")) {
        path("M34 22Q43 40 34 66L61 66Q55 39 66 22L49 31Z", wood);
        line("M39 37L60 43 39 52 60 59M58 37L40 44 59 52 39 59", gold, 2.4);
    } else if (textile) {
        path("M29 15L67 54 68 65 23 25Z", paper);
        path("M71 14L77 25 33 70 29 57Z", paper);
        line("M65 70L33 69M64 76L36 77", ink, 2);
    } else if (has("mail vest lamellar scale")) {
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                begin(31 + i * 12, 32 + 10 * j);
                path("M-6 0H6L5 9 0 12 -6 9Z", base, ink, 1.6);
                dot(0, 4, 1.5, gold);
                end();
            }
    } else {
        path("M26 29L50 38 74 29 68 53 50 68 32 53Z", base);
        line("M33 35L50 44 67 35M32 46L50 56 68 46", ivory, 2.6);
        if (has("mountain"))
            emblem(50, 41, 1.24, 4);
        else
            gem(50, 43, 9);
    }
    if (has("briar_vest")) emblem(49, 44, 1.35, 4);
    if (has("briarthorn")) path("M31 39L46 44 50 27 57 43 70 37 52 65Z", gil);
    if (has("pauldron"))
        for (int i : {-1, 1}) {
            begin(50, 32, 0, i, 1);
            path("M8 3Q9 -24 26 -20Q46 -19 47 10L32 23Z", iron);
            path("M18 -3L29 -17 40 7 31 13Z", gil);
            end();
        }
    path("M27 67Q49 75 73 67V78Q49 85 27 78Z", gil);
    gem(50, 75, 7);
    finish();
}

void Art::mantle() {
    const bool veil = has("veil shawl");
    if (veil || has("windbreaker")) {
        pose(49, 51, 10 + pick(21));
        path("M11 51Q32 5 63 18Q88 27 94 13Q90 41 62 35Q38 28 31 48Q24 70 54 65Q81 65 87 50Q89 84 49 90Q6 86 11 51Z", silk);
        fill("M15 47Q28 20 57 23Q44 23 29 40L23 61 37 73Q20 72 15 57Z", d.tip, .73);
        line("M18 63Q43 101 81 67M29 49Q32 27 64 32", gold, 2.2);
        if (has("dancer"))
            lotus(39, 70, .64, paper);
        else if (has("windbreaker"))
            wing(34, 65, 1, 1.12);
        else
            gem(40, 67, 7);
        if (veil) tassel(30, 62, 47, .85);
        finish();
        return;
    }
    pose(50, 49, 6 - pick(15), .98);
    path("M31 19Q50 7 66 22Q76 38 83 57L95 73Q81 73 77 86Q48 98 18 78L8 81Q23 63 21 44Z", silk);
    fill("M46 32Q53 55 68 87L45 85 36 81Q46 60 46 32M60 26L84 71 78 76Z", ink, .54);
    fill("M30 39L21 72 34 79Q45 57 42 34Z", d.light, .64);
    line("M12 78Q18 71 27 79Q57 96 76 82L84 72", gold, 3);
    if (has("glacier fur frost")) {
        path("M15 30L23 18 32 23 49 9 57 16 64 12 77 23 86 26 75 40 71 34 64 43 51 34 42 44 31 36 22 40Z", paper);
        line("M24 27L33 32 35 27 42 35 51 29 64 35", white, 3);
    } else {
        path("M24 28Q24 9 41 8Q62 5 73 28L63 36 40 38Z", silk);
        path("M32 27Q43 7 63 27L53 35H43Z", night, gold, 2.5);
        line("M21 34L48 48 77 31", gold, 3);
    }
    if (has("fire phoenix"))
        for (int i = 0; i < 3; i++) {
            begin(32 + 16 * i, 72 + i * 3, 0, .62);
            emblem(0, 0, 1.3, 5);
            end();
        }
    if (has("many_hands"))
        for (int k = 0; k < 3; k++) tassel(36 + k * 10, 50, 18 - k * 20, .79, gil);
    if (has("mirror")) {
        oval(49, 58, 14, 20, iron, gold, 2.9);
        line("M44 62L55 52M44 69L49 64", white, 2.5);
    }
    if (has("lotus moss rootweave"))
        lotus(47, 52, .82, paper);
    else
        gem(49, 40, 9);
    finish();
}

void Art::cuff() {
    const bool cloth = has("wrap");
    pose(50, 49, 21 + pick(20), .97);
    path("M20 20L27 78Q49 95 73 78L80 20Z", cloth ? paper : silk);
    if (cloth) {
        for (int i = 0; i < 5; i++) {
            begin(50, 26 + 10 * i, i % 2 ? -8 : 7, 1 - i * .04);
            path("M-29 -6H30L27 5 -26 11Z", i % 2 ? paper : silk, ink, 2);
            end();
        }
    } else {
        fill("M27 25L38 28 44 80 33 77Z", white, .5);
        fill("M66 23L75 24 68 79 53 85Z", ink, .37);
        for (int i = 0; i < 3; i++) {
            begin(50, 39 + i * 13, 0, .87 - i * .05);
            path("M-30 -8L0 2 30 -9 29 0 1 11 -29 1Z", has("iron") ? iron : gil, ink, 2.2);
            end();
        }
    }
    path("M20 19Q48 9 80 19V28Q52 42 19 28Z", gil);
    oval(50, 18, 30, 9, ink, gold, 3);
    line("M29 19Q48 10 69 18", brass, 2.6);
    path("M25 72Q50 87 75 72V81Q50 97 25 81Z", gil);
    if (has("triad"))
        for (int i = -1; i <= 1; i++) bead(50 + 13 * i, 50 - 5 * std::abs(i), 7, i == 0 ? red : i == 1 ? glass : gil);
    else if (has("wizards"))
        emblem(50, 50, 1.52, 6);
    else if (has("glacial tidal")) {
        gem(44, 42, 8);
        gem(56, 58, 8);
    } else if (has("blood")) {
        bead(50, 46, 9, red);
        tassel(73, 51, -26, .91);
    } else if (has("wide_stance")) {
        path("M25 35H74V62H25Z", gil);
        emblem(50, 47, 1.25, 4);
    } else if (!cloth)
        gem(51, 48, 11);
    else
        tassel(65, 49, -49, .89);
    finish();
}

void Art::gauntlet() {
    const bool open = has("palm hand spellstrike");
    const S base = has("quarry brawler") ? wood : silk;
    pose(50, 50, -26 + pick(41));
    path("M21 32Q42 22 76 28L80 52 66 72 32 72 19 54Z", base);
    for (int i = 0; i < 4; i++) {
        const int ext = i == 3 ? 11 : i == 0 ? 6 : i == 1 ? 0 : 3;
        const int h = open ? 42 - ext : 25 - ext / 2;
        begin(27 + 14 * i, 40, open ? i * 5 - 8 : 0);
        path(std::format("M-7 0V-{}Q-6 -{} 7 -{}V1L0 6Z", h - 5, h, h - 2), base, ink, 2);
        line(std::format("M-5 -{}h9M-4 -5H4", h - 6), gold, 2);
        end();
    }
    path("M32 66L14 50Q7 43 15 33L27 29 44 38 38 45 29 44 43 55Z", base);
    path("M27 67L69 63 74 87 25 91Z", base);
    path("M24 66L71 61 75 70 23 76Z", gil);
    line("M28 85L69 81M51 53L64 50 71 39", ivory, 2.6);
    if (open || grand)
        emblem(51, 49, 1.14, has("spellstrike") ? 6 : pick(7));
    else
        for (int i = 0; i < 3; i++) dot(36 + i * 11, 80 - i, 3, gold, ink, 1.2);
    finish();
}

void Art::shield() {
    const bool round = has("buckler shell scale guard");
    pose(50, 50, -22 + pick(34), .96);
    if (round) {
        dot(50, 50, 42, gil, ink, 4);
        dot(50, 50, 34, has("wood beggar") ? wood : silk, ink, 2);
        for (int i = 0; i < 8; i++) {
            begin(50, 50, i * 45);
            dot(0, -38, 2.2, ivory, ink, 1.4);
            line("M0 -34V-20", ink, 2.4, .8);
            if (grand || has("warden")) path("M-5 -21L0 -32 5 -21 0 -16Z", gil, ink, 1.5);
            end();
        }
        dot(50, 50, 20, iron, ink, 2.6);
        dot(50, 50, 15, gil, ink, 1.8);
        if (has("warden"))
            emblem(50, 50, 1, 4);
        else
            bead(50, 50, 10);
    } else {
        path("M9 22L50 5 92 21Q89 75 51 95Q10 79 9 22Z", gil, ink, 3.8);
        path("M18 28L49 15 83 27Q78 66 50 84Q20 69 18 28Z", silk);
        fill("M49 17L49 81Q25 65 20 28Z", ink, .28);
        line("M25 30L49 21 75 32M33 57L50 71 66 57", ivory, 2.3);
        emblem(50, 44, 1.67, has("earth") ? 4 : pick(7));
    }
    finish();
}

void Art::headdress() {
    if (has("hat cowl")) {
        path("M21 52Q29 19 51 7Q70 19 81 52L91 72Q83 90 49 76Q11 87 7 68Z", silk);
        oval(50, 62, 40, 14, ink, gold, 4);
        if (has("fur")) path("M9 54L14 40 26 43 39 36 51 39 69 34 90 49 92 67 77 59 71 64 58 57 41 62 23 58 7 66Z", paper);
        line("M34 31L28 41M64 28L70 43", d.tip, 2.8);
        gem(49, 47, 10);
        return;
    }
    const bool helm = has("helm regalia");
    pose(50, 49, 10 - pick(21), .97);
    if (helm) {
        path("M23 70Q10 22 50 14Q89 21 78 70L68 93 47 65 32 91Z", iron);
        path("M28 51H72L63 83 50 70 36 83Z", ink);
        for (int i : {-1, 1}) wing(50 + 12 * i, 29, i, .88);
        path("M14 41L50 50 86 41 81 55 56 59 50 81 44 59 19 55Z", gil);
        gem(50, 33, 12);
    } else {
        const bool circ = has("circlet tiara diadem");
        oval(50, 57, 38, 19, ink, gold, 6);
        for (int i : {-1, 1}) {
            begin(50, 51, 0, i, 1);
            if (!circ)
                path("M0 24L15 -28 24 -6 42 -26 33 16Z", gil);
            else
                path("M0 24L21 -4 39 -5 33 16Z", gil);
            path("M2 25L14 2 36 -6 33 16Z", silk, ink, 2);
            end();
        }
        if (!circ) {
            path("M30 54L50 6 69 54 52 75Z", gil);
            gem(50, 40, 14);
        }
        path("M11 51Q44 72 89 51L85 70Q52 88 15 70Z", gil);
        line("M21 68Q49 79 78 68", ivory, 2);
        if (has("searing")) emblem(51, 40, 1.32, 5);
        if (has("sage"))
            lotus(50, 69, 1, silk);
        else if (has("ancient"))
            emblem(50, 59, 1.47, 6);
        else if (circ)
            gem(51, 61, 14);
        else
            bead(51, 63, 7);
        for (int x : {25, 75}) bead(x, 64, 5);
    }
    finish();
}

void Art::mask() {
    pose(50, 50, -15 + pick(29));
    for (int k : {-1, 1}) {
        begin(50, 0, 0, k, 1);
        path("M0 15Q18 12 30 29L43 9 39 39 34 62 24 71 14 87 0 92Z", silk);
        fill("M3 43Q19 27 30 36L24 42 13 47 9 58Z", ink);
        fill("M10 44L24 38 16 45Z", white);
        path("M16 65L27 57 19 83Z", paper, ink, 1.7);
        line("M7 39L25 25M15 52L28 45", gold, 2.6);
        end();
    }
    path("M50 46L57 60 50 66 43 60Z", ink);
    if (has("berserker"))
        for (int i : {-1, 1}) {
            begin(50, 48, 0, i, 1);
            path("M12 -18L14 -40 19 -29 30 -39 26 -16Z", gil);
            end();
        }
    gem(50, 29, 9);
    line("M40 73L50 76 60 73", ivory, 2);
    finish();
}

void Art::strap() {
    if (has("sash ribbon cord thong")) {
        pose(50, 50, -9);
        path("M8 70Q24 81 38 53C49 31 67 18 75 10L92 27Q77 24 66 41Q54 65 30 91L22 77Z", silk);
        path("M11 25Q24 7 50 37Q64 68 89 53L77 73 86 83Q60 90 45 55Q26 26 8 46Z", silk);
        line("M13 31Q26 19 42 40M52 55Q69 74 83 61", gold, 2.6);
        if (has("clearwater")) {
            bead(24, 72, 8);
            bead(76, 32, 8);
        }
        if (has("feather")) feather(48, 57, 55, .74, paper);
        gem(46, 45, 10);
        finish();
    } else {
        pose(50, 53, 18 - pick(37));
        oval(49, 38, 40, 21, night, gold, 4);
        path("M9 37Q45 63 89 37L87 67Q45 91 10 65Z", has("belt fox") ? wood : silk);
        line("M14 46Q50 69 85 46M14 61Q47 82 84 62", gold, 3);
        path("M31 53L48 43 71 53 67 77 48 84 29 76Z", gil);
        if (has("rune_")) {
            tassel(73, 61, -22, .83);
            sparkle(22, 27, 1.3);
        }
        if (has("ogre bull")) {
            for (int i : {-1, 1}) {
                begin(49, 57, 0, i, 1);
                path("M3 3Q28 -3 25 -31Q37 -3 13 11Z", paper);
                end();
            }
        }
        gem(50, 64, 12);
        finish();
    }
}
