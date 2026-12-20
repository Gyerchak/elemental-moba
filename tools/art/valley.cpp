// [U-776] Hand-composed menu landscape. Coordinates are on a 1600 by 900 artboard.
// c++ -O2 -std=c++23 tools/art/valley.cpp $(pkg-config --cflags --libs cairo) -o valley
// ./valley menu.png [dusk|moon|1..8]
#include <cairo.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string_view>
#include <vector>

namespace {
using Ink = std::uint32_t;
struct Pt {
    double x, y;
};
cairo_t *c;
std::mt19937 rng{42621};
double rnd(double lo, double hi) {
    return lo + (hi - lo) * (rng() / 4294967296.0);
}
double channel(Ink a, int n) {
    return double((a >> n) & 255) / 255;
}
Ink mix(Ink a, Ink b, double f) {
    Ink col = 0;
    for (int n : {16, 8, 0})
        col |= std::uint32_t(255 * std::clamp(std::lerp(channel(a, n), channel(b, n), f), 0., 1.)) << n;
    return col;
}
void color(Ink a, double v = 1) {
    cairo_set_source_rgba(c, channel(a, 16), channel(a, 8), channel(a, 0), v);
}
void stop(cairo_pattern_t *p, double at, Ink a, double alpha = 1) {
    cairo_pattern_add_color_stop_rgba(p, at, channel(a, 16), channel(a, 8), channel(a, 0), alpha);
}
void gradient(cairo_pattern_t *p) {
    cairo_set_source(c, p);
    cairo_pattern_destroy(p);
    cairo_fill(c);
}
void path(std::initializer_list<Pt> ps) {
    cairo_new_path(c);
    for (auto a : ps)
        cairo_line_to(c, a.x, a.y);
}
void poly(Ink a, std::initializer_list<Pt> ps, double opacity = 1) {
    path(ps);
    color(a, opacity);
    cairo_fill(c);
}
void rect(double x, double y, double w, double h, Ink a, double opacity = 1) {
    cairo_rectangle(c, x, y, w, h);
    color(a, opacity);
    cairo_fill(c);
}
void stroke(Ink a, double w, std::initializer_list<Pt> ps, double opacity = 1) {
    path(ps);
    color(a, opacity);
    cairo_set_line_width(c, w);
    cairo_stroke(c);
}
void oval(double x, double y, double w, double h, Ink a, double opacity = 1) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, w, h);
    cairo_arc(c, 0, 0, 1, 0, 6.284);
    cairo_restore(c);
    color(a, opacity);
    cairo_fill(c);
}
void glow(double x, double y, double w, double h, Ink a, double alpha) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, w, h);
    auto p = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1);
    stop(p, 0, a, alpha);
    stop(p, 1, a, 0);
    cairo_rectangle(c, -1, -1, 2, 2);
    gradient(p);
    cairo_restore(c);
}
void fracture(Pt a, Pt b, double rough, int level) {
    if (!level)
        return cairo_line_to(c, b.x, b.y);
    Pt m{(a.x + b.x) * .5 + rnd(-rough, rough) * .34, (a.y + b.y) * .5 + rnd(-rough, rough)};
    fracture(a, m, rough * .59, level - 1);
    fracture(m, b, rough * .59, level - 1);
}
void ridge(double x, double y, double w, double h, Ink a, Ink light, int n) {
    Pt q{x, y};
    cairo_new_path(c);
    cairo_move_to(c, x, 960);
    cairo_line_to(c, x, y);
    for (int j = 1; j <= n; j++) {
        Pt v{x + w * j / n, y - rnd(-.3, 1.) * h};
        fracture(q, v, h * .34, 6);
        q = v;
    }
    cairo_line_to(c, x + w, 960);
    cairo_close_path(c);
    auto p = cairo_pattern_create_linear(0, y - h, 0, y + .42 * h);
    stop(p, 0, a);
    stop(p, 1, light);
    gradient(p);
}
void peak(double x, double y, double span, double h, Ink dark, Ink light, Ink snow) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, span / 300, h / 340);
    cairo_new_path(c);
    Pt q{-330, 355};
    cairo_move_to(c, q.x, q.y);
    for (Pt b : std::array<Pt, 9>{{{-153, 182}, {-132, 106}, {-89, 118}, {-56, 60}, {-38, 64}, {0, 0}, {34, 49}, {136, 222}, {310, 365}}}) {
        fracture(q, b, 9, 5);
        q = b;
    }
    cairo_close_path(c);
    cairo_clip(c);
    rect(-350, 0, 700, 400, dark);
    poly(light, {{-6, -10}, {-18, 24}, {-6, 75}, {-37, 130}, {-10, 134}, {-24, 253}, {3, 216}, {10, 255}, {112, 316}, {306, 364}, {370, -40}});
    for (int j = 0; j < 62; ++j) {
        double u = rnd(-154, 136), v = std::abs(u) * 1.44 + rnd(26, 104);
        poly(u < 0 ? light : dark, {{u, v}, {u + rnd(-10, 8), v + 27}, {u * 1.52 - 9, v + rnd(98, 173)}, {u - 23, v + 40}}, rnd(.09, .27));
    }
    poly(snow, {{-260, -100}, {350, -100}, {271, 260}, {99, 124},  {82, 138}, {28, 61},   {53, 122},  {31, 101},   {29, 133},   {8, 64},    {-1, 72},
                {-15, 37},    {-27, 93},   {-39, 69},  {-48, 107}, {-53, 95}, {-85, 156}, {-91, 118}, {-127, 165}, {-139, 155}, {-195, 203}});
    poly(light, {{-3, -4}, {-19, 28}, {-13, 25}, {-27, 95}, {-44, 67}, {-65, 124}, {-89, 104}, {-147, 169}, {-154, 103}}, .76);
    for (int k = 0; k < 38; ++k) {
        double u = rnd(-151, 101), v = std::abs(u) * 1.4 + rnd(-5, 38);
        stroke(snow, rnd(.5, 2.1), {{u, v}, {u - 5, v + 19}, {u + 1, v + 22}, {u + rnd(-11, 6), v + rnd(35, 81)}}, .47);
    }
    cairo_restore(c);
}
void bank(double x, double y, double w, double h, Ink a, double op) {
    for (int i = 0; i < 42; i++) {
        const double t = rnd(-1, 1);
        oval(x + w * t, y + rnd(-.3, .24) * h, w * rnd(.028, .39), h * rnd(.05, .65) * (1.08 - std::abs(t)), a, op);
    }
}
void pine(double x, double y, double h, Ink a) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, h, h);
    const double lean = rnd(-.17, .17);
    stroke(a, .029, {{0, .05}, {lean * .31, -.42}, {lean, -.92}});
    for (int k = 0; k < 10; k++) {
        double t = (k + 1) * .075, s = k % 2 ? -1 : 1;
        double bx = lean * (1 - t), by = t - .96, ex = bx + s * (.05 + t * .27), ey = by - .045;
        stroke(a, .011, {{bx, by + .14}, {ex * .71 + bx * .29, by + .06}, {ex, ey}});
        for (int j = 0; j < 7; j++) {
            double f = rnd(.32, 1.14);
            oval(bx + (ex - bx) * f, ey + rnd(-.034, .046), rnd(.038, .125), rnd(.018, .056), a);
        }
    }
    cairo_restore(c);
}
void cliff(double x, double y, double w, double h, Ink a, Ink b, Ink moss) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, w / 260, h / 290);
    cairo_new_path(c);
    Pt q{-130, 310};
    cairo_move_to(c, q.x, q.y);
    for (Pt v :
         std::array<Pt, 11>{{{-95, 209}, {-100, 167}, {-86, 145}, {-84, 103}, {-114, 65}, {-119, 15}, {-82, -1}, {57, -7}, {114, 25}, {95, 109}, {135, 312}}}) {
        fracture(q, v, 6, 4);
        q = v;
    }
    cairo_close_path(c);
    cairo_save(c);
    cairo_clip_preserve(c);
    auto p = cairo_pattern_create_linear(-103, 0, 75, 72);
    stop(p, 0, b);
    stop(p, .46, a);
    stop(p, 1, mix(a, b, .2));
    gradient(p);
    for (int j = 0; j < 135; j++) {
        double sx = rnd(-121, 130), sy = rnd(-90, 291), l = rnd(22, 195), v = rnd(-17, 9), w1 = rnd(1, 19);
        poly(j % 3 ? a : b, {{sx, sy}, {sx + w1, sy - 7}, {sx + w1 + v, sy + l * .77}, {sx + v - 6, sy + l}, {sx + v * .48, sy + l * .56}}, rnd(.06, .64));
        stroke(b, .83, {{sx, sy}, {sx + v, sy + l * .55}, {sx + v + 2, sy + l * .61}}, .3);
    }
    for (int j = 0; j < 24; j++) {
        double sx = rnd(-114, 106), sy = rnd(17, 290), r = rnd(8, 51);
        poly(a, {{sx - r, sy}, {sx, sy - 6}, {sx + 18, sy - 6}, {sx + 12, sy + 1}, {sx, sy + 4}});
        stroke(b, 1.1, {{sx - r, sy}, {sx, sy - 7}, {sx + 17, sy - 6}}, .6);
    }
    cairo_restore(c);
    for (int j = 0; j < 105; j++) {
        double u = rnd(-1, 1), v = u * 112, sy = u * u * 13 + rnd(-9, 6) - 5, r = rnd(2, 15);
        oval(v, sy, r, r * .49, mix(moss, b, rnd(0, .27)));
        if (j % 4 == 0)
            stroke(moss, 1.5, {{v, sy}, {v - 2, sy + r * 1.66}, {v + 2, sy + r * 2.7}}, .66);
    }
    cairo_restore(c);
}
void temple(double x, double y, double size, Ink a, Ink red, Ink gold) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, size, size);
    rect(-76, -7, 152, 9, a);
    rect(-64, -14, 128, 8, red);
    for (int j = 0; j < 4; ++j) {
        const double w = 59 - j * 8, z = -12 - j * 37, roof = w + 29;
        rect(-w, z - 37, w * 2, 36, a);
        rect(-w * .86, z - 31, w * 1.64, 29, red);
        for (int i = -3; i <= 3; ++i) {
            double bx = i * w / 4;
            rect(bx - 4, z - 27, 8, 18, i % 3 ? mix(red, gold, .78) : gold);
            stroke(a, 1.1, {{bx, z - 27}, {bx, z - 6}});
        }
        for (int i = -4; i <= 4; ++i)
            rect(i * w / 4 - 2, z - 30, 4, 30, a);
        rect(-w - 10, z - 3, w * 2 + 20, 5, a);
        for (int i = -6; i <= 6; ++i)
            rect((w + 8) * i / 6 - 1, z - 11, 2, 9, a);
        rect(-w - 10, z - 10, w * 2 + 20, 2, a);
        const double e = z - 24, crown = j == 3 ? e - 54 : e - 38;
        for (int s : {-1, 1}) {
            cairo_save(c);
            cairo_scale(c, s, 1);
            cairo_move_to(c, -1, crown);
            cairo_curve_to(c, w * .35, crown + 16, w * .95, e - 1, roof, e - 17);
            cairo_line_to(c, roof - 7, e - 8);
            cairo_curve_to(c, w * .88, e + 3, w * .54, e + 5, -1, e + 7);
            cairo_close_path(c);
            color(a);
            cairo_fill(c);
            cairo_move_to(c, 0, crown + 4);
            cairo_curve_to(c, w * .29, crown + 17, w * .86, e + 3, roof, e - 17);
            color(gold, .84);
            cairo_set_line_width(c, 1.6);
            cairo_stroke(c);
            stroke(a, 2.2, {{roof - 8, e - 9}, {roof + 1, e - 19}, {roof, e - 23}});
            for (int i = 1; i < 13; ++i) {
                double t = i / 13.;
                stroke(gold, .66, {{t * 5, crown + 6}, {w * t, e - 7 - (1 - t) * 9}, {roof * t, e + 4 - t * t * 11}}, .28);
            }
            if (j == 0 || j == 2) {
                stroke(a, 1.1, {{roof - 11, e - 3}, {roof - 11, e + 16}});
                oval(roof - 11, e + 14, 3.8, 5.5, red);
                oval(roof - 12, e + 14, 1.7, 3.6, gold);
            }
            cairo_restore(c);
        }
    }
    stroke(a, 2.7, {{0, -204}, {0, -250}});
    for (int j = 0; j < 5; ++j)
        oval(0, -217 - j * 5, 7. - j, 2.3, a);
    oval(0, -249, 2.3, 4, gold);
    cairo_restore(c);
}
void bridge(double x, double y, double r, Ink a, Ink trim) {
    auto arc = [=](double u) { return y + r * .17 * std::sin(u * 3.14159265); };
    for (int i = 0; i < 72; ++i) {
        double u = i / 72., v = (i + 1) / 72., b = x + r * u;
        stroke(a, 5, {{b, arc(u)}, {x + r * v, arc(v)}});
        stroke(trim, 1.2, {{b, arc(u) - 2}, {x + r * v, arc(v) - 2}});
        stroke(a, 1.4, {{b, arc(u) - 18}, {x + r * v, arc(v) - 18}});
        if (i % 3 == 0)
            stroke(a, 1.9, {{b, arc(u) + 4}, {b, arc(u) - 21}});
    }
}
void cascade(double x, double y, double w, double end, Ink light, Ink deep) {
    for (int i = 0; i < 95; ++i) {
        double b = x + rnd(0, w), k = rnd(-30, -3), mid = (y + end) * .5;
        cairo_move_to(c, b + 18, y - 5);
        cairo_curve_to(c, b - 12, y + 5, b + k * .73, mid, b + k, end);
        color(i % 5 ? light : deep, rnd(.14, .66));
        cairo_set_line_width(c, rnd(.44, 4.7));
        cairo_stroke(c);
    }
    for (int i = 0; i < 48; ++i)
        oval(x + rnd(-53, w + 32), end + rnd(-9, 7), rnd(4, 22), rnd(2, 14), light, .22);
    glow(x + w * .5, end, 85, 42, light, .57);
}
void frame(bool night, bool dusk) {
    const Ink sky = night  ? 0x16233f
                    : dusk ? 0x433752
                           : 0x365568,
              pale = night  ? 0x80b1c9
                     : dusk ? 0xef996e
                            : 0xf3bd86,
              air = night  ? 0x487f9d
                    : dusk ? 0xd8866e
                           : 0xf6d8a8,
              glowCol = night ? 0xe2faf6 : 0xfff0bb,
              far = night  ? 0x303f65
                    : dusk ? 0x69556c
                           : 0x738b94,
              rock = night  ? 0x223751
                     : dusk ? 0x493849
                            : 0x365b64,
              dark = night  ? 0x0d1a31
                     : dusk ? 0x211e33
                            : 0x162f3b,
              pineInk = night ? 0x0a1828 : 0x0d2630,
              red = night  ? 0xab5352
                    : dusk ? 0xb33e29
                           : 0xb14931;
    cairo_rectangle(c, 0, 0, 1600, 900);
    auto p = cairo_pattern_create_linear(0, 0, 0, 680);
    stop(p, 0, sky);
    stop(p, .33, pale);
    stop(p, .76, air);
    stop(p, 1, far);
    gradient(p);
    glow(1079, 218, 360, 360, glowCol, .51);
    oval(1079, 218, 99, 99, glowCol);
    for (int i = 0; i < 22; i++) {
        double x = rnd(240, 1660), y = rnd(18, 338), w = rnd(40, 212);
        bank(x, y, w, rnd(6, 28), i % 4 ? air : sky, rnd(.035, .135));
    }
    for (int i = 0; i < 4; i++) {
        double y = 120 + i * 39;
        stroke(glowCol, 1.3, {{668., y + 17}, {917., y}, {1043., y + 4}, {1184., y - 5}}, .37);
    }
    ridge(0, 392, 1620, 132, mix(sky, air, .38), air, 19);
    peak(826, 144, 307, 354, far, mix(air, far, .44), mix(air, glowCol, .8));
    peak(1537, 106, 354, 399, far, mix(air, far, .48), glowCol);
    ridge(0, 465, 1620, 120, far, mix(far, air, .79), 15);
    bank(854, 384, 420, 39, air, .22);
    for (int i = 0; i < 5; i++) {
        double x = 602 + 117 * i, y = 450 + rnd(-50, 115), h = rnd(185, 300);
        cliff(x, y, rnd(89, 207), h, mix(rock, air, .25), mix(far, air, .60), mix(rock, air, .25));
        for (int k = 0; k < 7; ++k)
            pine(x + rnd(-26, 38), y + 5, rnd(12, 65), mix(rock, air, .22));
    }
    temple(934, 466, .45, mix(rock, far, .29), mix(rock, red, .3), pale);
    bank(943, 535, 500, 108, air, .21);
    ridge(0, 656, 1600, 120, rock, mix(air, far, .72), 16);
    bank(960, 637, 764, 86, air, .19);
    cairo_rectangle(c, 0, 646, 1600, 257);
    p = cairo_pattern_create_linear(0, 646, 0, 900);
    stop(p, 0, mix(air, rock, .37));
    stop(p, .38, rock);
    stop(p, 1, dark);
    gradient(p);
    for (int i = 0; i < 1200; i++) {
        double x = rnd(100, 1600), y = rnd(647, 900), w = rnd(2, 48), f = std::abs(x - 1079) / (18 + (y - 628) * .66);
        stroke(i % 2 ? air : dark, rnd(.4, 2.2), {{x, y}, {x + w, y}}, rnd(.03, .31));
        if (f < 1.6)
            stroke(glowCol, rnd(.6, 3), {{x - w * .44, y}, {x + w * .61, y}}, .84 / (1 + f));
    }
    cliff(742, 529, 190, 154, rock, far, rock);
    for (int i = 0; i < 40; i++)
        pine(rnd(660, 806), rnd(518, 553), rnd(20, 83), mix(dark, rock, rnd(0, 1)));
    cliff(1284, 452, 335, 286, dark, rock, pineInk);
    cliff(1416, 507, 285, 240, dark, rock, 0x354e48);
    cliff(1156, 538, 90, 160, mix(rock, dark, .72), rock, pineInk);
    cascade(776, 541, 21, 685, mix(air, 0xc0ebe1, .6), rock);
    cascade(1174, 500, 40, 714, mix(air, 0xc0ebe1, .6), rock);
    cascade(1226, 493, 9, 743, mix(air, 0xc0ebe1, .5), rock);
    bridge(768, 527, 392, dark, pale);
    for (double bx : {768., 1160.}) {
        stroke(dark, 4.0, {{bx, 540}, {bx, 482}});
        stroke(dark, 2.3, {{bx - 10, 487}, {bx + 10, 487}});
        oval(bx + 7, 495, 3.8, 6, red);
        oval(bx + 6, 495, 1.8, 4, 0xffdb94);
        glow(bx + 7, 495, 13, 16, 0xffb03f, .42);
    }
    for (int i = 0; i < 24; i++)
        pine(rnd(1340, 1510), rnd(440, 517), rnd(47, 136), dark);
    for (int i = 0; i < 15; i++)
        pine(rnd(1115, 1190), rnd(446, 474), rnd(16, 54), dark);
    temple(1263, 448, 1.16, dark, red, 0xffc46c);
    temple(1400, 511, .62, mix(dark, pineInk, .45), mix(red, dark, .13), 0xfec777);
    for (int i = 0; i < 11; ++i) {
        double x = rnd(898, 1052), y = 302 - (x - 898) * .36 + rnd(-18, 10), r = rnd(3, 8);
        stroke(dark, 1.7, {{x - r, y - r * .56}, {x - r * .28, y - r * .32}, {x, y}, {x + r * .23, y - r * .41}, {x + r, y - r * .7}});
    }
    glow(1215, 720, 260, 46, air, .38);
    bank(1510, 699, 296, 62, far, .15);
    poly(pineInk, {{-1, 81}, {321, 169}, {548, 336}, {600, 493}, {788, 665}, {826, 722}, {1024, 891}, {1064, 901}, {-1, 901}});
    poly(pineInk, {{1142, 901}, {1294, 828}, {1343, 810}, {1527, 645}, {1601, 567}, {1601, 902}});
    for (int i = 0; i < 55; ++i) {
        double k = rnd(0, 1);
        pine(1210 + k * 410, 915 - 285 * k, rnd(24, 178) * (.5 + k), mix(pineInk, dark, rnd(0, 1)));
        pine(926 - 478 * k, 847 - 357 * k, rnd(23, 126) * (.7 + k), mix(pineInk, dark, rnd(0, 1)));
    }
    pine(1551, 771, 464, pineInk);
    pine(483, 581, 382, pineInk);
    // A branch frames the upper corner above the gate.
    stroke(pineInk, 12, {{1606, 3}, {1546, 73}, {1471, 85}, {1434, 119}});
    stroke(pineInk, 5, {{1535, 73}, {1490, 46}, {1400, 46}, {1372, 59}});
    for (int i = 0; i < 19; ++i) {
        const double k = rnd(0, 1), x = 1597 - 183 * k, y = 18 + 82 * k;
        const double dx = rnd(-105, -8), dy = rnd(-26, 38);
        stroke(pineInk, rnd(1, 4), {{x, y}, {x + dx * .6, y + dy * .3}, {x + dx, y + dy}});
        for (int j = 0; j < 95; j++) {
            double px = x + dx + rnd(-45, 45), py = y + dy + rnd(-16, 17);
            const auto leaf = mix(red, 0xf7953f, rnd(0, .86));
            poly(i % 4 ? leaf : dark, {{px - 3, py}, {px + 4, py - 2}, {px + 11, py - 11}, {px + 9, py + 1}, {px + 2, py + 3}}, rnd(.43, 1));
        }
    }
    // The rich, quiet left margin belongs to the navigation.
    cairo_rectangle(c, 0, 0, 1600, 900);
    p = cairo_pattern_create_linear(0, 0, 1100, 0);
    stop(p, 0, 0x07141e, 1);
    stop(p, .35, 0x081722, .964);
    stop(p, .53, 0x0a1a25, .82);
    stop(p, .73, 0x112732, .21);
    stop(p, 1, 0x112732, 0);
    gradient(p);
    cairo_rectangle(c, 0, 0, 1600, 900);
    p = cairo_pattern_create_linear(0, 650, 0, 900);
    stop(p, 0, 0x06121d, 0);
    stop(p, 1, 0x06121d, .85);
    gradient(p);
}
// [U-777] Views along the same river. The order follows the five loading
// slots, then the portrait stage and the two end-of-match paintings.
struct Light {
    Ink zenith, horizon, cloud, sun, far, stone, ink, timber, light;
    double x, y;
};
constexpr Light seasons[] = {
    {0x09213f, 0x68bace, 0x97e2e8, 0xf5ffff, 0x477f9e, 0x214569, 0x0c2138, 0x477ba1, 0xffd484, 1056, 185},
    {0x446e86, 0xffe6af, 0xfff1d8, 0xfff5c2, 0x759d9d, 0x386565, 0x152c38, 0xc96633, 0xffc674, 658, 203},
    {0x342137, 0xe87b50, 0xffab68, 0xffedb7, 0x8e4f50, 0x4b2a38, 0x1b182b, 0xbe4023, 0xffa646, 1052, 324},
    {0x182b48, 0xb57772, 0xf4af7e, 0xffefbf, 0x625772, 0x353950, 0x131d32, 0x99533d, 0xffce88, 452, 259},
    {0x0b243c, 0x3c9294, 0xb3ded0, 0xefffed, 0x407580, 0x184256, 0x081d2e, 0x476468, 0xf8c278, 807, 232},
    {0x254967, 0xd7b481, 0xfce7b0, 0xffedb0, 0x728a8a, 0x34505d, 0x101f31, 0xb84932, 0xf7b65e, 1010, 202},
    {0x365568, 0xfaca7e, 0xffedbc, 0xfffad6, 0xb28462, 0x613337, 0x132036, 0xcb4726, 0xffcb70, 799, 255},
    {0x111930, 0x596c86, 0x95afb6, 0xd4e8e4, 0x425973, 0x2d3f5b, 0x0a162b, 0x5d4150, 0xe99566, 703, 193},
};

void birds(double x, double y, double size, int count, Ink col) {
    for (int i = 0; i < count; ++i) {
        double u = x + i * 19, v = y - 7 * i + rnd(-14, 14), w = rnd(.35, 1.3) * size;
        stroke(col, w * .16, {{u - w, v - w * .51}, {u - w * .36, v - w * .45}, {u, v}, {u + w * .26, v - w * .47}, {u + w * .93, v - w * .77}}, .81);
    }
}
void lantern(double x, double y, double w, const Light &a) {
    glow(x, y, 6 * w, 5 * w, a.light, .24);
    oval(x, y, w, 1.24 * w, a.timber);
    oval(x, y, w * .71, 1.15 * w, a.light, .82);
    oval(x, y, w * .35, w * .94, a.sun, .68);
    for (double d : {-1., 1.})
        rect(x - .64 * w, y + d * w * 1.10, 1.28 * w, .18 * w, a.ink);
    stroke(a.timber, .17 * w, {{x, y + 1.26 * w}, {x, y + 2.35 * w}});
}
void sail(double x, double y, double s, const Light &a) {
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_scale(c, s, s);
    for (int i = 0; i < 38; ++i) {
        double dx = rnd(-68, 48), yy = rnd(1, 63);
        stroke(a.ink, rnd(.7, 3.8), {{dx, yy}, {dx + rnd(2, 27), yy}}, .26);
    }
    poly(a.ink, {{-87, -26}, {-35, -15}, {74, -18}, {96, -37}, {83, -4}, {-65, 1}});
    stroke(a.light, 1.7, {{-79, -19}, {-31, -10}, {83, -14}});
    for (int j = 0; j < 2; ++j) {
        double k = j ? .58 : 1, px = j ? 49 : -5;
        stroke(a.ink, 3.7, {{px, -12}, {px, -155 * k - 13}});
        for (int i = 0; i < 8; i++) {
            double top = -153 + 15 * i, wid = std::min(57., 30 + i * 7.);
            poly(mix(a.timber, a.light, .15 + .04 * i),
                 {{px + 9 * k, top * k}, {px + 9 * k, (top + 17) * k}, {px - (wid + 3) * k, (top + 17) * k}, {px - wid * k, top * k}});
            stroke(a.ink, 1.7 * k, {{px - (wid + 2) * k, (top + 16) * k}, {px + 11 * k, (top + 16) * k}});
        }
        stroke(a.ink, 1.2, {{px, -154 * k - 8}, {px - 75 * k, -23}});
    }
    lantern(74, -27, 4, a);
    cairo_restore(c);
}
void city(const Light &a) {
    for (int layer = 0; layer < 3; layer++) {
        double x = -75;
        while (x < 1670) {
            double w = rnd(15, 77), h = rnd(73, 362) * (1 - .14 * layer) * (.45 + .93 * std::exp(-std::pow((x - 995) / 435., 2)));
            if (layer == 1 && x > 935 && x < 1006)
                h = 486;
            double y = 620 - h;
            Ink tone = mix(a.far, a.ink, .16 + layer * .34);
            rect(x, y, w, h, tone);
            rect(x, y, w * .26, h, mix(tone, a.cloud, .12));
            if (h > 203) {
                for (int j = 1; j <= 3; ++j)
                    rect(x + w * j * .11, y - j * 13, w * (1 - .22 * j), 14, tone);
                stroke(tone, 2, {{x + w * .48, y}, {x + w * .48, y - 78}});
                oval(x + w * .48, y - 78, 2, 2, a.light);
            }
            for (double u = x + 3; u < x + w - 3; u += 8)
                for (double v = y + 6; v < 602; v += 11)
                    if (rnd(0, 1) < .38)
                        rect(u, v, 3, 5, a.light, rnd(.22, .96));
            x += w + rnd(-5, 7);
        }
        bank(910, 529, 820, 60, a.cloud, .029);
    }
    for (double x = -80; x < 1660; x += 214) {
        stroke(a.ink, 12, {{x, 617}, {x + 12, 528}, {x + 200, 528}, {x + 214, 616}});
        poly(a.ink, {{x + 4, 616}, {x + 25, 527}, {x + 58, 529}, {x + 17, 561}});
        poly(a.ink, {{x + 174, 529}, {x + 203, 527}, {x + 212, 616}, {x + 199, 558}});
        rect(x, 517, 218, 14, a.ink);
        for (double u = x; u < x + 211; u += 29)
            rect(u, 518, 19, 3, a.light, .76);
    }
    // A ribbed mail dirigible crossing the sun.
    cairo_save(c);
    cairo_translate(c, 457, 209);
    cairo_rotate(c, -.13);
    poly(a.stone, {{-82, 0}, {-135, -39}, {-126, 7}, {-122, 38}});
    oval(0, 0, 124, 33, a.stone);
    oval(5, -9, 109, 20, mix(a.horizon, a.stone, .24));
    for (int i = -4; i <= 4; ++i) {
        const double x = 24 * i, h = 32 * std::sqrt(1 - x * x / (123. * 123));
        stroke(a.ink, 1.15, {{x, -h}, {x - 3, 0}, {x, h}}, .64);
    }
    stroke(a.ink, 1.8, {{-54, 24}, {-26, 47}, {22, 47}, {51, 23}});
    rect(-35, 41, 69, 11, a.ink);
    for (int j = -4; j <= 4; j++)
        rect(j * 7 - 1, 44, 4, 3, a.light, .85);
    cairo_restore(c);
}
void panorama(int n) {
    const auto &a = seasons[n - 1];
    rng.seed(6657 + n);
    auto wash = [](double y, double end, Ink one, Ink two, Ink three) {
        cairo_rectangle(c, 0, y, 1600, end - y);
        auto *p = cairo_pattern_create_linear(0, y, 0, end);
        stop(p, 0, one);
        stop(p, .58, two);
        stop(p, 1, three);
        gradient(p);
    };
    wash(0, 659, a.zenith, a.horizon, a.cloud);
    const bool night = n == 1 || n == 5 || n == 8;
    if (night || n == 4)
        for (int j = 0; j < 760; j++)
            oval(rnd(0, 1600), rnd(0, 400), .74, .81, a.sun, rnd(.04, .65));
    if (n == 1)
        for (int ribbon = 0; ribbon < 3; ++ribbon) {
            for (int x = 0; x < 1600; x += 2) {
                const double y = 48 + ribbon * 49 + 63 * std::sin(x * .0041 + .53 * ribbon) + 32 * std::cos(x * .007);
                const double q = .05 + .08 * std::pow(std::cos(x * .004), 2);
                stroke(0x61ffdc, 2, {{double(x), y + 98}, {x - 35., y + 36}, {x - 44., y - rnd(21, 119)}}, rnd(.01, q));
                stroke(0xa6ffe4, 2, {{double(x), y + 98}, {x - 6., y + 87}}, q);
            }
        }
    const double r = n == 5 ? 152 : n == 3 ? 164 : n == 7 ? 134 : 102;
    glow(a.x, a.y, r * 3.7, r * 3.7, a.sun, .57);
    oval(a.x, a.y, r, r, a.sun, .94);
    if (n == 8)
        oval(a.x - 26, a.y - 19, r * .92, r * .92, mix(a.horizon, a.zenith, .52));
    for (int j = 0; j < 34; ++j) {
        double y = rnd(29, 415);
        bank(rnd(0, 1600), y, rnd(45, 268), rnd(8, 53), j % 3 ? a.cloud : a.zenith, rnd(.035, .18));
    }
    ridge(-4, 445, 1610, 108, a.far, a.horizon, 18);
    for (int j = 0; j < 8; ++j) {
        double x = j * 223 + rnd(-74, 82);
        if (std::abs(x - a.x) < 226)
            continue;
        double h = rnd(237, 435);
        peak(x, 523 - h, rnd(229, 453), h, a.far, mix(a.far, a.horizon, .53), mix(a.far, a.sun, night ? .77 : .63));
    }
    ridge(-6, 535, 1612, 123, a.stone, mix(a.cloud, a.far, .51), 12);
    bank(797, 455, 816, 87, a.cloud, .118);
    if (n == 4)
        city(a);
    else if (n == 1) {
        // Frosted ramparts, with steps spreading out from the central hall.
        for (int i = -8; i <= 8; i++) {
            double x = 594 + i * 77, h = 97 + std::exp(-.15 * i * i) * 210 + rnd(-17, 21), w = 48 + std::abs(i % 3) * 7;
            Ink dark = mix(a.stone, a.cloud, rnd(.11, .29));
            poly(dark, {{x - w, 625}, {x - .6 * w, 616 - h}, {x, 571 - h}, {x + w * .68, 616 - h}, {x + w, 625}});
            poly(mix(a.sun, a.far, .39), {{x, 571 - h}, {x + w * .68, 616 - h}, {x + w, 625}, {x + 15, 625}});
            for (int j = 0; j < 3; j++)
                rect(x - w * .37 + j * 11, 630 - h, 6, 14, a.light, .91);
            for (int j = 1; j < 5; j++)
                stroke(a.cloud, 2, {{x - w + (j % 3) * 7, 617 - h + j * 19}, {x + w * .76, 611 - h + j * 19}}, .49);
        }
        for (int j = 0; j < 7; j++) {
            rect(38, 603 - j * 15, 1124, 15, mix(a.stone, a.far, .09 * j));
            rect(38, 601 - j * 15, 1124, 3, a.cloud);
        }
        poly(a.ink, {{497, 630}, {521, 517}, {607, 447}, {684, 515}, {701, 630}});
        poly(a.far, {{528, 629}, {542, 534}, {607, 475}, {657, 532}, {681, 629}});
        poly(a.ink, {{539, 629}, {553, 542}, {607, 491}, {647, 539}, {672, 628}});
        for (double x : {511., 705.})
            lantern(x, 546, 9, a);
    } else {
        for (int j = 0; j < 14; j++) {
            const double x = -15 + j * 128 + rnd(-30, 13), h = rnd(98, 239);
            const auto ink = mix(a.far, a.stone, rnd(.16, .88));
            cliff(x, 660 - h, rnd(112, 201), h, ink, mix(a.far, a.horizon, .32), a.stone);
            for (int k = 0; k < 8; ++k)
                pine(x + rnd(-48, 42), 663 - h, rnd(16, 54), ink);
            if (j % 4 == 1 && n != 5)
                temple(x, 661 - h, rnd(.34, .59), ink, mix(a.timber, ink, .47), a.light);
        }
        bank(667, 556, 1050, 126, a.cloud, .087);
        if (n == 5 || n == 8) {
            for (int j = 0; j < 2; ++j) {
                const double x = j ? 1300 : 244;
                for (int b = 0; b < 14; ++b) {
                    const double v = x + rnd(-280, 257), h = rnd(150, 428);
                    stroke(a.ink, 12, {{x, 627}, {x - 11, 443}, {v + (x - v) * .68, h + 38}, {v, h}});
                    bank(v, h, 183, 92, a.stone, .62);
                    bank(v, h - 24, 112, 54, mix(a.far, a.cloud, .36), .16);
                    for (int t = 0; t < 27; t++) {
                        const double u = v + rnd(-112, 112);
                        stroke(a.ink, rnd(.5, 2), {{u, h}, {u + 7, h + rnd(38, 216)}}, .5);
                    }
                }
            }
        } else {
            const double x = n == 6 ? 618 : n == 3 ? 458 : n == 7 ? 764 : 1110;
            const double y = n == 7 ? 424 : 359;
            cliff(x, y, 421, 394, a.ink, a.stone, mix(a.stone, a.timber, .25));
            cliff(x + 389, y + 81, 245, 323, a.ink, a.far, a.stone);
            temple(x, y, 1.17, a.ink, a.timber, a.light);
            temple(x + 389, y + 81, .69, a.ink, a.timber, a.light);
            bridge(x + 107, y + 17, 226, a.ink, a.light);
            if (n != 3)
                cascade(x + 143, y + 61, 43, 679, mix(a.sun, 0xa0e6dc, .45), a.far);
            if (n == 3) {
                for (int j = 0; j < 9; j++) {
                    double m = 802 + 83 * j;
                    rect(m, 486, 19, 168, a.ink);
                    rect(m - 4, 478, 28, 12, a.timber);
                    bank(m + 64, 432 - rnd(0, 78), 136, 33, a.stone, .17);
                }
            }
        }
        birds(n == 6 ? 611 : a.x - 155, a.y + 87, 10, 10, a.ink);
    }
    // Reflections use the actual silhouette at the water's edge.
    auto *reflected = cairo_surface_create_similar(cairo_get_target(c), CAIRO_CONTENT_COLOR, 1600, 620);
    auto *rc = cairo_create(reflected);
    double sx = 1, sy = 1;
    cairo_user_to_device_distance(c, &sx, &sy);
    cairo_scale(rc, 1 / sx, 1 / sy);
    cairo_set_source_surface(rc, cairo_get_target(c), 0, 0);
    cairo_paint(rc);
    cairo_destroy(rc);
    wash(619, 901, mix(a.horizon, a.stone, .15), a.stone, a.ink);
    for (int j = 0; j < 280; j += 2) {
        cairo_save(c);
        cairo_rectangle(c, 0, 620 + j, 1600, 2.1);
        cairo_clip(c);
        cairo_set_source_surface(c, reflected, rnd(-1, 1) * (4 + j * .071), 620 + j - (618 - 2 * j));
        cairo_paint_with_alpha(c, .39 * (1 - j / 300.));
        cairo_restore(c);
    }
    cairo_surface_destroy(reflected);
    for (int j = 0; j < 2020; ++j) {
        double x = rnd(0, 1600), y = rnd(620, 903), w = rnd(2, 46);
        const bool bright = std::abs(x - a.x) < (y - 605) * .61 && n != 7;
        stroke(bright ? a.sun : j % 2 ? a.ink : a.cloud, rnd(.4, 2.0), {{x, y}, {x + w, y}}, rnd(.04, bright ? .65 : .27));
    }
    if (n == 1 || n == 4 || n == 8)
        sail(n == 1 ? 944 : 1095, 727, n == 4 ? 1.02 : .68, a);
    if (n == 5)
        for (int i = 0; i < 85; i++) {
            double x = rnd(34, 1580), y = rnd(376, 855);
            glow(x, y, 26, 30, 0x96ffd0, .37);
            oval(x, y, 1.8, 1.9, 0xc3ffda);
        }
    if (n == 6) {
        for (int j = 0; j < 20; j++) {
            const double y = 737 + 8 * j;
            rect(0, y, 1600, 8, mix(a.stone, a.ink, std::min(.99, j * .082)));
            rect(0, y, 1600, 1, a.light, .12);
        }
        for (int j = 0; j < 10; j++)
            stroke(a.ink, 2, {{1000 + (j - 5) * 42., 737}, {1000 + (j - 5) * 61., 900}}, .37);
    }
    for (int sign : {-1, 1}) {
        cairo_save(c);
        if (sign > 0) {
            cairo_translate(c, 1600, 0);
            cairo_scale(c, -1, 1);
        }
        const double x = n == 6 ? (sign < 0 ? 698 : 280) : n == 4 ? 165 : 284;
        cliff(x * .15, 704, x * 1.47, 310, a.ink, a.stone, a.ink);
        if (n == 1)
            peak(35, 516, 212, 350, a.ink, a.stone, a.cloud);
        else
            for (int j = 0; j < 25; j++)
                pine(rnd(-22, x), rnd(687, 777), rnd(75, 312), a.ink);
        if (n == 7 || n == 8) {
            stroke(a.ink, 11, {{x - 67, 794}, {x - 67, 162}});
            poly(a.timber, {{x - 63, 180}, {x + 29, 181}, {x + 19, 417}, {x - 20, 362}, {x - 63, 431}});
            for (double d : {3., 62.})
                stroke(a.light, 2.5, {{x - 59 + d, 182}, {x - 59 + d, 399}}, .78);
            stroke(a.ink, 8, {{x - 86, 176}, {x + 46, 176}});
            lantern(x + 28, 211, 12, a);
        }
        if (n == 6 || n == 3 || n == 4) {
            stroke(a.ink, 6, {{0, 45}, {x - 92, 122}, {x + 66, 149}});
            for (int j = 0; j < 4; j++) {
                double u = x + 42 - 56 * j, v = 148 - j * 11;
                stroke(a.ink, 2, {{u, v}, {u, v + 26}});
                lantern(u, v + 44, 14 - j, a);
            }
        }
        cairo_restore(c);
    }
    if (n == 7)
        for (int j = 0; j < 178; ++j) {
            double x = rnd(0, 1600), y = rnd(0, 849), s = rnd(2, 10);
            poly(j % 3 ? a.light : a.timber, {{x, y}, {x + 1.6 * s, y - s}, {x + 1.42 * s, y}, {x + .4 * s, y + 1.1 * s}}, .85);
        }
    if (n == 8)
        for (int j = 0; j < 1600; ++j) {
            double x = rnd(0, 1600), y = rnd(0, 900);
            stroke(a.cloud, .83, {{x, y}, {x - 7, y + 16}}, rnd(.07, .24));
        }
    auto *shade = cairo_pattern_create_linear(0, 697, 0, 900);
    stop(shade, 0, a.ink, 0);
    stop(shade, 1, a.ink, .8);
    cairo_rectangle(c, 0, 697, 1600, 203);
    gradient(shade);
}

} // namespace
int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    const std::string_view look = argc > 2 ? argv[2] : "sunrise";
    const bool scene = look.size() == 1 && look[0] >= '1' && look[0] <= '8';
    const int w = scene ? 1920 : 2560, h = scene ? 1080 : 1440;
    auto *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    c = cairo_create(surface);
    cairo_scale(c, w / 1600., h / 900.);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
    if (scene)
        panorama(look[0] - '0');
    else
        frame(look == "moon", look == "dusk");
    cairo_surface_flush(surface);
    for (int j = 0; j < h; ++j) {
        auto *scan = cairo_image_surface_get_data(surface) + j * cairo_image_surface_get_stride(surface);
        for (int i = 0; i < w; ++i) {
            const int d = int(std::lround((rnd(0, 1) + rnd(0, 1) - 1) * 7));
            for (int k = 0; k < 3; ++k)
                scan[i * 4 + k] = std::clamp(scan[i * 4 + k] + d, 0, 255);
        }
    }
    cairo_surface_mark_dirty(surface);
    const auto result = cairo_surface_write_to_png(surface, argv[1]);
    cairo_destroy(c);
    cairo_surface_destroy(surface);
    return result == CAIRO_STATUS_SUCCESS ? 0 : 1;
}
