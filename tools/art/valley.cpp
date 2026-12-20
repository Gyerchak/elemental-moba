// [U-776] Hand-composed menu landscape. Coordinates are on a 1600 by 900 artboard.
// c++ -O2 -std=c++23 tools/art/valley.cpp $(pkg-config --cflags --libs cairo) -o valley
// ./valley menu.png [dusk|moon]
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
} // namespace
int main(int argc, char **argv) {
    if (argc < 2)
        return 1;
    const std::string_view look = argc > 2 ? argv[2] : "sunrise";
    constexpr int w = 2560, h = 1440;
    auto *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    c = cairo_create(surface);
    cairo_scale(c, w / 1600., h / 900.);
    cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND);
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
