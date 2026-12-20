// [U-777] Papers, drops, medicinal plants and utility items.
void Art::scroll() {
    if (has("scroll chart")) {
        pose(49, 50, 19 + pick(10));
        path("M22 18L77 13Q69 44 79 75L30 86Q11 55 22 18Z", paper);
        fill("M24 26L73 19 70 28 26 33ZM59 51L72 38 76 72 44 82Z", brass, .3);
        for (int i : {0, 1}) {
            begin(48 + i * 6, 17 + i * 61, -7);
            path("M-36 -3H36V4H-36Z", wood);
            path("M-28 -7H28V7H-28Z", gil);
            oval(-28, 0, 4, 7, wood, gold, 1.8);
            line("M-23 -4H24", white, 1.4);
            end();
        }
        line("M30 36L31 48M36 33L38 44M42 35L43 42M55 32V39", ink, 2.1);
        if (has("chart")) {
            line("M32 63L42 52 57 59 67 34", d.dark, 3);
            emblem(51, 41, 1.12, 4);
            finish();
            return;
        }
        path("M20 46L73 40 75 50 21 55Z", red, ink, 1.7);
        tassel(65, 49, -16, 1.1);
        dot(50, 49, 11, red, gold, 2.2);
        sparkle(50, 48, .85);
        finish();
    } else {
        pose(50, 51, 14 + pick(11));
        path("M19 11L73 9 83 21 83 81 24 91 15 83Z", wood);
        path("M20 74L81 66V80L24 87Z", paper);
        line("M28 80L77 73", brass);
        path("M15 12L75 7 80 66 16 75Z", silk);
        line("M24 12L26 71M30 18L68 14 71 59 34 65Z", gold, 2.5);
        path("M59 74L71 73V95L65 89 59 95Z", red);
        if (has("siphon")) {
            emblem(50, 40, 1.36, 5);
            tassel(70, 50, -28, .83);
        } else if (has("manual")) {
            line("M36 50L60 23M37 24L61 49", ivory, 4);
            gem(49, 38, 7);
        } else
            emblem(49, 39, 1.42, pick(7));
        tassel(20, 59, 19, .83);
        finish();
    }
}

void Art::herbs() {
    const auto sprig = [&](double x, double y, double a, double size) {
        begin(x, y, a, size);
        line("M0 6Q-6 -26 2 -55", ink, 6);
        line("M0 5Q-6 -26 2 -55", gold, 2);
        for (int i = 0; i < 5; i++) {
            int side = i % 2 ? -1 : 1;
            begin(-2, -8 - i * 8, 0, side * (1 - i * .064), 1 - i * .08);
            path("M0 1Q1 -29 25 -27Q23 -2 0 1Z", silk, ink, 2.4);
            fill("M2 -1Q6 -21 22 -24Z", d.tip, .73);
            end();
        }
        end();
    };
    if (has("orchid lotus bloom")) {
        for (int i : {-1, 1}) {
            begin(50, 67, 0, i, 1);
            path("M-4 5Q14 -9 42 -1Q29 23 -4 5Z", "#419172");
            line("M0 6L34 2", gold, 1.7);
            end();
        }
        lotus(50, 66, 1.39, has("lotus") ? paper : silk);
        lotus(50, 70, .85, has("blood") ? red : silk);
        if (has("great")) bead(50, 45, 9, gil);
        if (has("greater")) sparkle(50, 32, 1.7);
    } else if (has("mango seed") && !has("seeds")) {
        pose(50, 51, 23);
        path("M42 24Q86 18 79 61Q65 99 19 77Q35 65 25 48Q26 29 42 24Z", has("mango") ? gil : glass);
        fill("M31 67Q39 83 61 74Q83 58 74 43Q68 63 31 67Z", has("mango") ? red : d.dark, .72);
        line("M33 46Q34 34 44 34", white, 3);
        path("M50 25Q54 3 82 6Q75 29 50 25Z", "#7cba63");
        line("M47 25L71 13", ivory, 2);
        finish();
    } else if (has("root thorn twig")) {
        pose(52, 54, 23);
        path("M22 78L37 60 41 43 23 23 12 21 33 16 44 31 56 1 54 26 86 12 63 37 51 41 44 60 69 83 47 71 36 83 42 64Z", wood);
        line("M36 68L45 56 47 33 53 24M34 23L44 39 61 31", gold, 2.1);
        if (has("thorn")) {
            for (int i : {-1, 1}) {
                begin(41, 40, 0, i, 1);
                path("M3 -6L31 -9 14 2 23 7 8 11Z", silk);
                end();
            }
        } else if (has("twig"))
            sprig(58, 26, 54, .43);
        else {
            gem(45, 45, 9);
            tassel(44, 55, 40, .8, silk);
        }
        finish();
    } else if (has("moss")) {
        path("M9 65L21 48 52 41 83 52 93 73 70 86 33 85 11 76Z", iron);
        for (int i = 0; i < 5; i++) sprig(21 + 15 * i, 68 - 5 * (i % 2), -22 + 11 * i, .68 + .13 * (i % 2));
        for (int i = 0; i < 4; i++) dot(27 + i * 14, 51 + (i % 2) * 10, 3, gold, ink, 1);
    } else {
        for (int i = -1; i <= 1; i++) sprig(48 + i * 3, 84, 24 * i, .88 + .15 * (i == 0));
        path("M31 59L62 65 57 77 30 72Z", red);
        gem(43, 69, 7);
        if (has("herb")) lotus(65, 52, .65, paper);
    }
}

void Art::vial() {
    const bool narrow = has("vial elixir"), round = has("gourd"), open = has("dust ash");
    const bool urn = has("jar urn balm");
    pose(49, 51, has("spiritual") ? 0 : pick(35) - 17, .93);
    if (!open) {
        path("M33 10L64 6 62 26H37Z", wood);
        line("M39 14L57 11", gold, 2.8);
    }
    const S silhouette = round    ? "M37 21Q19 36 37 48C-2 70 32 98 50 94C86 94 93 58 63 46Q77 32 62 21Z"
                         : narrow ? "M36 22L37 33 28 46 27 76 49 95 71 76 70 46 62 33 62 22Z"
                         : urn    ? "M22 25Q2 46 28 85H70Q95 46 77 25Z"
                                  : "M36 20V35Q-5 60 30 89Q50 98 73 87Q102 55 63 35V20Z";
    path(silhouette, round || urn ? silk : glass, ink, 4);
    if (urn) {
        path("M20 15H77L85 28H13Z", gil);
        path("M24 78H74V88H24Z", gil);
        line("M15 39H82M22 69H77", gold, 3);
        emblem(51, 53, 1.03, pick(7));
    } else {
        S fluid = narrow  ? "M31 50Q47 42 67 52V75L49 90 31 75Z"
                  : round ? "M23 60Q55 72 76 58Q67 91 44 88Q26 87 23 60Z"
                          : "M21 57Q31 49 51 56Q69 63 78 52Q92 82 54 90Q22 91 21 57Z";
        fill(fluid, silk);
        line(fluid, d.tip, 1.6);
        line(narrow ? "M36 55V71" : "M27 60Q19 72 38 82", white, 3.8, .85);
        dot(59, 63, 3.3, white);
        dot(52, 72, 1.7, white);
        if (has("spiritual")) lotus(51, 78, .75, paper);
        if (has("elixir")) emblem(49, 62, .9, pick(7));
        path("M31 19L68 17 70 30 30 31Z", gil);
        line("M34 22L61 21", ivory, 2);
        tassel(61, 29, -39, .79);
    }
    if (open)
        for (int i = 0; i < 4; i++) sparkle(38 + i * 8, 2 + 4 * (i % 3), .65);
    finish();
}

void Art::bowl() {
    if (has("cake")) {
        oval(50, 57, 38, 26, wood);
        oval(50, 44, 38, 25, gil);
        oval(50, 44, 29, 17, "none", brass, 2.4);
        lotus(50, 54, .83, paper);
        return;
    }
    const bool tea = has("tea broth");
    for (int i = -1; i <= 1; i++) {
        begin(50 + i * 15, tea ? 39 : 19, 0, 1, tea ? 1 : .6);
        fill("M0 0C11 -17 -7 -16 2 -34Q-10 -25 -5 -12Z", d.tip, .8);
        end();
    }
    if (tea) {
        oval(50, 79, 41, 9, silk);
        if (has("tea")) oval(78, 52, 14, 12, "none", ivory, 5);
        path("M10 40Q15 69 36 79H64Q86 62 87 40Z", paper);
        line("M22 61Q42 74 77 61", d.dark, 3.1);
        oval(48, 40, 38, 13, ink, gold, 3.5);
        oval(48, 42, 33, 8, has("jasmine") ? "#b79639" : silk, ink, 1.3);
        line("M24 40Q38 33 63 40", ivory, 2);
        if (has("lotus"))
            lotus(49, 47, .65, red);
        else {
            fill("M42 41Q49 25 64 30Q54 44 42 41Z", "#77c879");
            gem(48, 64, 7);
        }
    } else {
        path("M16 20Q15 48 45 63L42 77 23 85Q50 94 77 85L57 76 55 63Q81 47 84 20Z", gil);
        path("M22 29Q49 44 77 29Q65 58 50 59Q28 52 22 29Z", silk);
        oval(50, 21, 34, 11, ink, gold, 3);
        oval(50, 23, 29, 7, has("thirst") ? red : glass);
        if (has("thirsting")) {
            gem(50, 53, 12);
            tassel(79, 24, -3, 1.25);
        } else if (has("ember"))
            emblem(50, 48, 1.39, 5);
        else
            bead(50, 51, 10);
        line("M34 84H63", ivory, 2.1);
    }
}

void Art::pouch() {
    pose(50, 49, 11 - pick(22));
    path("M38 31L24 13 41 16 51 6 57 14 76 12 63 35Q107 78 70 88Q27 100 11 77Q6 58 38 31Z", silk);
    fill("M26 53Q3 77 45 88Q18 76 39 42ZM60 38L76 76 72 54Z", ink, .36);
    line("M30 32L67 29M32 37L66 34", gold, 4);
    if (has("reaper"))
        emblem(51, 63, 1.55, 3);
    else
        lotus(49, 74, .88, paper);
    tassel(60, 33, -29, 1.31);
    finish();
}

void Art::light() {
    const bool bell = has("bell"), lamp = has("lamp brazier censer");
    pose(50, 48, has("lantern") ? pick(18) - 9 : 12);
    if (lamp) {
        path("M20 61Q18 23 37 15Q35 30 48 34Q57 17 54 3C89 29 85 51 68 64Z", silk);
        path("M37 60Q29 45 47 29L54 43 64 30Q75 45 58 61Z", gil);
        fill("M43 57Q41 52 50 40L57 58Z", ivory);
        path("M11 53H89L64 71 57 76 73 89H26L44 75 32 70Z", gil);
        line("M25 59H75", ink, 3);
        gem(49, 68, 8);
        return finish();
    }
    oval(50, 19, 12, 12, "none", gold, 4);
    if (bell) {
        path("M14 73Q25 60 26 40Q29 21 50 19Q76 18 75 49Q77 61 86 72Z", gil);
        oval(50, 74, 36, 9, ink, gold, 2.7);
        bead(51, 80, 10);
        line("M23 62H77M30 35H70", ivory, 3);
        if (has("purifying"))
            lotus(51, 60, .8, silk);
        else
            emblem(50, 49, .92, 6);
    } else {
        tassel(49, 76, -4, .59);
        path("M21 33L27 73H74L80 33Z", wood);
        path("M28 30L34 66H65L70 30Z", glass, gold, 2.7);
        path("M11 32L50 14 90 33Q66 41 11 32Z", gil);
        line("M22 31H74M41 37L43 64M59 37L57 64", ink, 2.4);
        path("M23 69L78 68 81 78 20 79Z", gil);
        if (has("truth sentry"))
            eye(50, 51, .93);
        else
            sparkle(50, 51, 1.47);
    }
    finish();
}

void Art::ward() {
    const bool talisman = has("statue idol");
    pose(50, 50, 8 - pick(16));
    path("M21 86L31 72 26 36 75 36 68 73 79 86Z", talisman ? silk : wood);
    path("M17 81H83V91H17ZM26 68H73V75H26Z", gil);
    if (talisman) {
        path("M24 20L40 25 50 7 60 26 78 15 73 44 61 58 38 58 26 45Z", has("gild") ? gil : iron);
        line("M29 33L44 41M68 33L55 41", ink, 5.6);
        line("M31 36L40 41M67 36L59 41", d.light, 2.6);
        path("M48 38L43 47 57 47 53 41", gil);
        if (has("ember"))
            emblem(50, 62, 1.49, 5);
        else if (has("statue"))
            lotus(50, 77, .81, gil);
        else
            gem(50, 63, 9);
    } else {
        for (int i : {-1, 1}) wing(50 + 11 * i, 32, i, .93);
        path("M21 24L50 14 80 24 72 47 50 62 29 49Z", silk);
        if (has("ravenous"))
            for (int k : {-1, 1}) {
                begin(50, 39, 0, k, 1);
                path("M11 2L22 1 17 21Z", paper);
                end();
            }
        if (has("mending"))
            lotus(51, 50, 1, paper);
        else
            eye(50, 37, 1.1);
    }
    finish();
}

void Art::beads() {
    const bool rain = has("rain");
    pose(50, 51, rain ? 26 : -24);
    oval(48, 43, 29, 32, "none", ink, 7);
    oval(48, 43, 29, 32, "none", gold, 3.7);
    const int count = rain ? 9 : has("monk") ? 13 : 11;
    for (int i = 0; i < count; i++) {
        double a = 6.283185 * i / count;
        bead(48 - 29 * std::sin(a), 43 + 32 * std::cos(a), i == 0 ? 11 : rain ? 9 : 7.7, (i % 3) == 1 ? gil : glass);
    }
    if (rain) {
        path("M47 23Q22 51 47 59Q73 56 47 23Z", glass, gold, 2.5);
        line("M42 42L40 48", white, 2.8);
    } else {
        tassel(47, 76, -20, .68);
        emblem(48, 44, 1.1, has("prayer") ? 1 : pick(7));
    }
    finish();
}
