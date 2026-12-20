// [U-777] Edged weapons share a wrapped hilt, with different blade profiles and guards.
void Art::edge_weapon() {
    const bool knife = has("knife dagger shiv whittler stiletto needle thief");
    const bool twin = has("twin waltz scatter");
    const bool heavy = has("greatblade cleaver breaker warlord broad ruinous giantsbane");
    const bool sabre = has("saber sabre dao swallow shade bloodthirst sky_cutter phantom moon_edge");
    auto sword = [&](double x, double y, double angle, double scale) {
        begin(x, y, angle, scale);
        line("M0 -46L0 41", ink, 10);
        line("M0 -42L0 41", wood, 5);
        for (int i = 0; i < 5; i++) {
            begin(0, 22 + i * 4);
            line("M-3 -1L3 1", i % 2 ? d.light : gold, 2);
            end();
        }
        if (knife) tassel(0, 41, 145, .7);
        path("M0 50L-6 44 -4 39H4L6 44Z", gil);
        const S blade = has("moon_edge whirlstorm") ? "M-6 17C-16 -5 3 -5 -5 -21Q-13 -36 2 -49Q-3 -35 5 -24C17 -7 0 -7 7 17Z"
                        : has("jagged notched")     ? "M-6 17L-11 0 -6 -1 -11 -17 -6 -18 -9 -27 4 -46 7 17Z"
                        : heavy                     ? "M-12 17L-16 -25 -5 -45 11 -50 12 -8 6 -4 10 0 9 17Z"
                        : sabre                     ? "M-7 17Q-14 -27 14 -49Q3 -15 7 17Z"
                        : knife                     ? "M-7 17L-11 0 0 -36 9 -5 6 17Z"
                        : has("rapier needle")      ? "M-4 17L-5 -3 0 -53 5 -3 4 17Z"
                        : pick(3) == 0              ? "M-7 17L-12 -19 0 -51 11 -19 7 17Z"
                        : pick(3) == 1              ? "M-7 17L-6 -26 2 -51 11 -11 5 17Z"
                                                    : "M-8 17L-6 2 -10 -3 -9 -35 0 -50 8 -34 9 -5 5 0 8 17Z";
        path(blade, has("bone") ? paper : grand || pick(2) ? silk : iron, ink, 3.8);
        line(blade, ivory, 1.15, .84);
        if (heavy) {
            fill("M-11 14L-15 -24 -5 -44 8 -48 -7 -22Z", white, .85);
            fill("M6 -41L6 -11 -2 8Z", ink, .49);
            line("M-8 -29L6 -38M-9 -21L-4 -24", gold, 1.8);
        } else if (sabre) {
            fill("M-6 13Q-11 -24 12 -46Q-4 -19 -2 10Z", white, .88);
            line("M2 5Q-1 -13 8 -32", d.dark, 2.1);
        } else if (!has("moon_edge whirlstorm")) {
            fill(knife ? "M-6 14L-10 0 0 -34 -3 -2Z" : "M-5 12L-5 -24 0 -46 0 -13Z", white, .86);
            line(knife ? "M1 7L1 -20" : "M1 7V-27", d.dark, 2.2);
            if (!knife) fill("M2 -16L5 -25 4 6 2 10Z", ink, .25);
        } else
            line("M-2 9Q-6 -1 0 -8T0 -24Q-7 -32 0 -43", white, 2.8);
        if (grand || pick(4) == 1) {
            for (int side : {-1, 1}) {
                begin(0, 16, 0, side, 1);
                path("M0 -5L13 -12 23 -19 19 -6 24 -7 17 2 4 5Z", gil, ink, 2.4);
                fill("M6 -3L20 -14 14 -4Z", d.light);
                end();
            }
        } else {
            path(pick(2) ? "M-19 10L0 15 19 10 16 19 0 21 -16 19Z" : "M-18 17L-10 12 0 15 10 12 18 17 18 21 5 19 0 23 -5 19 -18 21Z", gil, ink,
                 2.5);
            line("M-13 15L0 18 13 15", ivory, 1.4);
        }
        gem(0, 16, grand ? 7 : 5);
        if (has("ancient_relic")) {
            path("M-14 -34L-3 -28 0 -39 7 -26 15 -31 8 -14 -6 -11Z", gil);
            gem(0, -21, 6);
        }
        if (has("labyrinth")) line("M-3 -13H5V-5H-3V4H3", gold, 2.6);
        if (has("squire guardian")) line("M-10 23L-6 28M9 22L6 28", ivory, 2.2);
        if (has("storm")) path("M-14 -36L-19 -18 -11 -19 -15 -3 2 -26 -7 -23Z", gold, ink, 1.2);
        if (has("venom draining blood")) {
            path("M10 -23Q19 -14 13 -10C6 -7 5 -13 10 -23", silk, ink, 1.5);
            dot(16, -4, 2, d.light);
        }
        end();
    };
    if (twin) {
        sword(48, 50, -40, .95);
        sword(53, 50, 37, 1.03);
        if (has("waltz")) {
            line("M11 45Q2 95 83 65L97 52", ivory, 2.4);
            sparkle(81, 63, 1.29);
        }
        if (has("scatter")) sword(51, 49, 6, .83);
    } else if (knife)
        sword(51, 48, has("swift") ? 54 : 33 + pick(18), 1.09);
    else
        sword(50, 50, has("novices") ? 40 : 32 + pick(24), 1.04);
    sparkle(72, 20, 1);
}

void Art::pole() {
    const bool maul = has("hammer maul cudgel mallet mace cracker");
    const bool pickaxe = has("_pick");
    const bool hook = has("scythe hook sickle");
    const bool axe = has("axe hatchet halberd reaver glaive");
    const double roll = has("ice_pick") ? -37 : 28 + pick(22);
    begin(48, 51, roll);
    line("M0 -34V49", ink, 11);
    line("M0 -34V49", maul ? wood : silk, 6);
    line("M-2 -34V48", ivory, 1.5);
    for (int y : {-13, -8, 24, 29, 34, 46}) {
        begin(0, y, -5);
        path("M-5 -2H5V2H-5Z", gil, ink, 1.2);
        end();
    }
    if (!maul && !pickaxe) tassel(0, -12, 56, .92);
    if (pickaxe) {
        path("M-42 -7Q-29 -31 -7 -35L5 -35Q25 -34 32 -21L26 -10Q10 -23 -9 -24Q-27 -22 -42 -7Z", iron);
        fill("M-36 -14Q-9 -44 26 -24Q-6 -35 -36 -14Z", white);
        path("M-7 -39L6 -37 8 -20 -6 -16Z", gil);
        gem(0, -29, 6);
    } else if (maul) {
        const bool club = has("cudgel mace");
        if (club) {
            path("M-5 -9L-19 -30 -13 -47 12 -47 18 -30 6 -9Z", iron);
            path("M-8 -18L-12 -41 0 -50 12 -41 8 -18Z", has("skull") ? paper : silk);
            if (has("skull")) {
                fill("M-9 -35L-2 -31 -6 -28ZM9 -35L2 -31 5 -28ZM-2 -23L0 -29 3 -23Z", ink);
                line("M-4 -21V-17M1 -21V-17", ink, 2);
            } else
                gem(0, -32, 7);
        } else {
            path("M-30 -36L-22 -45 21 -45 31 -36 28 -12 -24 -12 -30 -17Z", iron);
            fill("M-27 -34L-19 -41H18L27 -34Z", ivory);
            path("M-25 -33H25V-13H-25Z", silk);
            for (int x : {-23, 23}) {
                begin(x, -25);
                path("M-5 -11L4 -16 6 12 1 17 -6 14Z", gil);
                end();
            }
            path("M-9 -41H10L12 -15 5 -8H-5L-11 -16Z", gil);
            gem(0, -25, 9);
            line("M-14 -29V-24M16 -29V-24", ivory, 1.6);
        }
        if (has("quarrel")) {
            path("M-13 -23L-6 -45 6 -45 12 -23 0 -12Z", red);
            gem(0, -29, 6, gil);
            tassel(22, -12, -12, 1.1);
        }
        if (has("ruinous"))
            for (int i : {-1, 1}) {
                begin(0, -26, 0, i, 1);
                path("M17 -13L18 -29 25 -14 37 -23 29 -6Z", red);
                end();
            }
        if (has("titans")) {
            for (int i : {-1, 1}) {
                begin(i * 25, -26, 0, i, 1);
                path("M-2 -8L13 0 -2 9Z", iron);
                end();
            }
        }
    } else if (axe || hook) {
        const auto half = [&](int side) {
            begin(0, 0, 0, side, 1);
            if (hook) {
                path("M-5 -42Q35 -43 43 -2Q34 -19 14 -19L4 -26 -4 -26Z", silk);
                fill("M2 -29Q24 -35 40 -9Q25 -23 14 -21Z", ivory);
            } else {
                path("M0 -38Q14 -28 25 -45Q41 -22 27 0L12 -12 19 -13 0 -20Z", iron);
                path("M1 -34L19 -33 25 -39Q31 -24 25 -12L4 -22Z", silk, ink, 1.7);
                line("M28 -36Q35 -25 28 -7", white, 2.4);
            }
            end();
        };
        half(1);
        if (has("axe halberd twin")) half(-1);
        if (has("halberd glaive")) path("M-6 -36L0 -56 6 -36 0 -21Z", paper);
        gem(0, -29, 7);
    } else {
        const auto rank = name.starts_with("fire_lance") ? name.substr(11) : S{};
        if (grand || has("dragon fire_lance harpoon")) {
            for (int side : {-1, 1}) {
                begin(0, 0, 0, side, 1);
                path("M2 -12Q28 -18 18 -40Q16 -27 7 -26L4 -33Z", gil);
                end();
            }
        }
        path("M0 -58L13 -29 6 -17 0 -14 -7 -17 -12 -29Z", iron, ink, 3.4);
        fill("M0 -56L-10 -29 -4 -21Z", white);
        fill("M1 -50L10 -29 2 -19Z", d.body);
        line("M0 -48V-21", ink, 1.75);
        gem(0, -18, 6);
        if (!rank.empty()) {
            int n = rank == "iv" ? 4 : rank == "v" ? 5 : int(rank.size());
            for (int i = 0; i < n; ++i) {
                begin(0, -6 + i * 6);
                path("M-8 -3L0 0 8 -3 6 2 0 5 -6 2Z", gil, ink, 1.2);
                end();
            }
            if (n >= 3) wing(-4, -10, -1, .76);
            if (n >= 4) wing(4, -10, 1, .76);
            if (n == 5) sparkle(0, -25, 1.65);
        }
    }
    end();
}

void Art::staff() {
    const bool crescent = has("moon crook hollow lantern");
    const bool wand = has("wand stick");
    begin(49, 52, wand ? 47 : 23 + pick(18));
    path("M-6 -26L6 -26 4 32 0 51 -4 34Z", wood);
    line("M-3 -20L-2 32", gold, 1.7);
    for (int y : {-12, -6, 26, 32}) {
        begin(0, y, -12);
        path("M-5 -2H5V2H-5Z", gil, ink, 1.3);
        end();
    }
    if (has("arcane_spire")) {
        path("M-11 -17L-15 -28 0 -49 16 -28 9 -17Z", silk);
        gem(0, -29, 12);
        emblem(0, -12, .89, 3);
    } else if (has("bo_staff bamboo")) {
        path("M-6 -13L-5 -48H6L5 -13Z", silk);
        line("M-6 -43H6M-6 -35H6M-6 -18H6", gold, 3);
        feather(-1, -18, -64, .64);
        tassel(3, -23, 18, 1.16);
    } else if (crescent) {
        path("M10 -46C-20 -58 -34 -21 -3 -12Q10 -7 22 -26Q9 -18 -2 -24C-10 -30 -6 -43 10 -46Z", gil);
        line("M-4 -46Q-28 -31 -4 -18", white, 1.5);
        bead(7, -34, 10);
        tassel(-12, -19, 15, 1);
    } else {
        if (wand)
            path("M-6 -15L-15 -35 0 -28 14 -35 6 -15Z", gil);
        else {
            for (int k : {-1, 1}) {
                begin(0, 0, 0, k, 1);
                path("M0 -10L13 -14 25 -33 15 -28 17 -45 1 -31Z", gil);
                fill("M6 -17L18 -28 12 -17Z", d.light);
                end();
            }
        }
        if (has("brook tidecallers")) {
            path("M-15 -38Q-17 -24 0 -23Q18 -26 15 -38L22 -37Q25 -17 0 -15Q-22 -15 -23 -37Z", iron);
            bead(0, -33, 12);
            if (has("tidecallers")) {
                path("M0 -47L-6 -36 0 -30 6 -38Z", paper);
                line("M-29 -11Q-27 -20 -6 -15Q14 -11 29 -21", sky.tip, 3);
            }
        } else if (has("wind gale tornado")) {
            path("M-7 -12Q-28 -38 0 -48Q16 -49 12 -37Q4 -42 1 -36Q-5 -30 11 -24L3 -13Z", silk);
            line("M-9 -25Q-21 -48 7 -44", ivory, 2);
        } else if (pick(2) || has("spirit"))
            bead(0, -34, 14);
        else
            gem(0, -34, 15);
        if (has("sage_scepter")) {
            lotus(0, -18, .9, paper);
            tassel(11, -22, -27, .93);
        } else if (has("oracles"))
            eye(0, -33, .93);
        else if (has("starfall"))
            sparkle(0, -33, 1.6);
        else if (grand)
            emblem(0, -32, .67, pick(7));
    }
    end();
}

void Art::ranged() {
    if (has("glider")) {
        pose(49, 50, 16, .94);
        for (int side : {-1, 1}) {
            begin(50, 14, 0, side, 1);
            path("M0 0L47 44 24 41 1 61Z", silk);
            path("M2 5L25 40 14 29 1 42Z", paper, ink, 2);
            line("M3 9L40 41M4 13L4 53", gold, 2.4);
            end();
        }
        line("M50 7V89", ink, 8);
        line("M50 7V89", gold, 4);
        path("M50 66L67 86 50 83 32 86Z", gil);
        gem(50, 36, 8);
        finish();
    } else if (has("fan")) {
        begin(50, 81, -9);
        for (int i = -4; i < 4; i++) {
            begin(0, 0, i * 15, .88, .99);
            path("M0 0V-69L7 -75 18 -68Z", i % 2 == 0 ? gil : silk, ink, 2.2);
            line("M0 -58L14 -56", white, 2);
            end();
        }
        path("M-9 -10L8 -10 3 10H-4Z", gil);
        gem(0, -7, 7);
        end();
    } else if (has("banner")) {
        pose(49, 49, 9);
        path("M22 22Q39 9 62 22Q75 29 89 18L83 38 90 55Q79 67 58 60Q38 51 24 61Z", silk);
        fill("M57 23Q68 39 61 59L72 58Q67 44 71 26Z", ink, .3);
        line("M26 26Q40 15 65 27L78 29M28 54Q46 45 68 55", gold, 2.5);
        emblem(49, 38, .96, pick(7));
        line("M24 13V90", ink, 9);
        line("M24 13V90", gil, 5);
        gem(24, 13, 7);
        tassel(21, 27, 19, 1);
        finish();
    } else if (has("quiver fletching")) {
        begin(50, 49, 22);
        for (int i = -1; i <= 1; i++) {
            begin(i * 9, 0, i * 12);
            line("M0 -28V30", wood, 5);
            feather(0, -14, 0, .49);
            end();
        }
        if (has("fletching")) {
            line("M-14 3L7 39M14 4L-6 38", gold, 3.8);
            gem(0, 12, 10);
            tassel(0, 12, 22, .95);
            end();
            return;
        }
        path("M-20 -6H19L15 41H-16Z", wood);
        path("M-21 -8H21V1H-21ZM-18 33H16V42H-17Z", gil);
        emblem(0, 17, .92, pick(7));
        end();
    } else if (has("cannon")) {
        pose(47, 50, 33);
        path("M33 95L30 40H66L65 86Z", wood);
        path("M31 19L72 17 65 63 35 65Z", iron);
        path("M25 25L27 14 74 12 77 25 72 33H29Z", gil);
        oval(51, 17, 23, 11, ink, gold, 3);
        oval(51, 17, 13, 6, glass);
        path("M28 54H72V65H28Z", gil);
        gem(50, 58, 8);
        finish();
    } else {
        pose(50, 50, 30 + pick(28));
        path("M10 24Q22 26 33 37L50 44 67 37Q83 24 90 24Q84 27 80 46L55 53H44L20 46Q14 28 10 24Z", gil);
        line("M11 25L50 82 89 25", paper, 2.2);
        line("M50 81V14", ink, 7);
        line("M50 81V14", ivory, 2.4);
        path("M50 5L39 26 50 21 61 26Z", iron);
        gem(50, 48, 9);
        if (!has("sling")) path("M44 74L49 68V83L42 90ZM56 74L51 68V83L58 90Z", silk, ink, 1.7);
        finish();
    }
}
