// [U-777] Original equipment miniatures for the default pack. Run from the project root.
// c++ -std=c++23 -O2 -Isrc tools/art/painted_equipment.cpp $(pkg-config --cflags --libs librsvg-2.0) -o paint
// ./paint resourcepacks/default/icons/items [one_icon_stem ...]
// The client adds the item tier and active mark. Keep the art free of text and frames.
#include "core/items.hpp"
#include <librsvg/rsvg.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <format>
#include <iostream>
#include <map>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using std::string;
using S = std::string_view;

constexpr S ink = "#101b2c", night = "#273651", gold = "#ffce80", ivory = "#fff2c2", white = "#fffbe0", brass = "#aa6239";
constexpr S gil = "url(#gold)", iron = "url(#iron)", wood = "url(#wood)", red = "url(#red)", silk = "url(#silk)", glass = "url(#glass)",
            paper = "url(#paper)";
struct Dye {
    S deep, dark, body, light, tip;
};
constexpr Dye jade{"#103044", "#106459", "#1eaf86", "#79edb1", "#e4ffd2"}, sky{"#173656", "#256483", "#5daeda", "#9ce5fb", "#f3ffed"},
    sea{"#182f56", "#165885", "#1fa2bb", "#64e1e6", "#d6fff1"}, flame{"#531c35", "#942735", "#de4633", "#ff9560", "#ffe5a7"},
    rose{"#48183b", "#97294f", "#e74968", "#ff938a", "#ffe0cb"}, leaf{"#143745", "#326447", "#6fab46", "#c1df77", "#faffb8"},
    violet{"#302046", "#563284", "#945ccd", "#d59bfb", "#ffdefb"}, amber{"#583132", "#995032", "#e88f3f", "#ffcb63", "#fff3b7"},
    indigo{"#1d2249", "#343f83", "#586ed2", "#9fb7ff", "#e4faff"}, stone{"#1b2c3d", "#324b59", "#688893", "#b5ccbd", "#fff1ca"},
    bone{"#43333a", "#885548", "#c7925c", "#f0ce99", "#fff7d1"}, orchid{"#322143", "#792e6b", "#c85a93", "#ffadbc", "#fff3e0"};
constexpr Dye dyes[] = {jade, sky, sea, flame, rose, leaf, violet, amber, indigo, stone, bone, orchid};

string stem(S name) { // Resources::slug including section suffixes
    string out;
    for (unsigned char c : name)
        if (c != '\'') out += c == ' ' || c == '-' ? '_' : char(std::tolower(c));
    return out;
}
bool contains(S name, S terms) {
    for (auto term : std::views::split(terms, ' '))
        if (name.contains(S(term))) return true;
    return false;
}

struct Art {
    S id, name;
    unsigned seed = 0;
    int variation;
    Dye d;
    bool grand;
    string svg;
    Art(S key, int cost) : id(key), name(key.substr(0, key.find("_("))), grand(cost >= 2400 || key.contains("masterforged")) {
        constexpr S forged = "masterforged_";
        if (name.starts_with(forged)) name.remove_prefix(forged.size());
        // Keep palette, tilt and ornament choices stable when another item joins the shop.
        for (unsigned char c : name) seed = seed * 131u + c;
        variation = int(seed % 97);
        d = colour();
    }
    bool has(S tokens) const { return contains(name, tokens); }
    Dye colour() const {
        // A few families need a deliberate separation even among close neighbours in the shop.
        if (has("oasis")) return sea;
        if (has("comet_hammer watchful_totem")) return sky;
        if (has("quarrel_maul citadel_cracker")) return stone;
        if (has("clearwater whispering grand_spirit titans_mallet spirit_still mercy warden")) return jade;
        if (has("hollow_staff rebels_brand nightfall oracles purifying_bell")) return indigo;
        if (has("sundering_brand ruinous_maul fire_and_stone infernal")) return flame;
        if (has("heavy_cudgel rift_seeker spirit_cloak ash_shield spellcut_blade quicksilver_thong")) return violet;
        if (has("ravenous briarthorn avatar_seal hymn titans_fist")) return rose;
        if (has("wind_and_fire starfall echo_of_dawn silverglow_dawn comet_shard")) return sky;
        if (has("ancient_relic noble guardian_hammer time_disc dawnbringer royal")) return amber;
        if (has("armour rune_bracelet spirit_net")) return bone;
        if (has("twilight glass gale_hatchling fading_bloom eclipse wizards_armband hexed radiant spirit_bell mist_cloak")) return violet;
        if (has("galewing glacial_ light_sandal silver_ gale_talon apprentice frostchain blessed dew_cloak")) return sky;
        if (has("cinderclaw berserker cinder_heart dragonrage brawler_gloves pack_banner")) return flame;
        if (has("wind_staff tidecallers wayfarer wellspring spirit_wand spirit_staff rain_beads tide")) return sea;
        if (has("burrower wooden fox lizard blood_armlet hide_jerkin")) return bone;
        if (has("razorblood ancient_ sleet shadow sunken dusk")) return indigo;
        if (has("kings triad wide_stance spring_charm rootweave novices_blade gale_runners moonwell")) return jade;
        if (has("silencing_orchid shimmer dawn dancers_veil pathfinders")) return orchid;
        if (has("duelist_ copper_ elders guardian_ leech_thorn starlit maul_tooth")) return amber;
        if (has("thorned sages_lantern corroding lucid_sandal blessing harvest mossy menders_mechanism")) return leaf;
        if (has("spirit_veil moon_edge moonlit clay_ring ash_urn bone_dagger")) return sea;
        if (has("ash_ gargoyle scale_ battle_drum hook windbreaker ringed_m")) return stone;
        if (has("glacier frost ice_ sky_ quartz")) return sky;
        if (has("ruby red_ blood thirst crimson health wound heart swift_dagger")) return rose;
        if (has("ember cinder fire scorch fury fervo phoenix wrath")) return flame;
        if (has("jade spirit_pearl talisman novice heal spring mossback_seedling bamboo ironwood")) return jade;
        if (has("root briar viper venom moss rotbrew vital_seed")) return leaf;
        if (has("dark ghost void wither soul haunted malig abyss gloom phantom")) return violet;
        if (has("mist water tidal gale_ wind_ mana truth current brook")) return sea;
        if (has("storm prism spell arcane lightning mercury ether mage glider")) return indigo;
        if (has("sand gold gild sun_ lion sage ogre")) return amber;
        if (has("iron rock stone_ chain platinum mountain lodestone quarry siege stout")) return stone;
        if (has("bone skull monk clay fur_ bark")) return bone;
        if (has("lotus veil")) return orchid;
        return dyes[(seed / 97) % std::size(dyes)];
    }
    int pick(int n) const { return variation % n; }
    template <class... T> void add(std::format_string<T...> fmt, T &&...args) { svg += std::format(fmt, std::forward<T>(args)...); }
    void path(S shape, S fill, S edge = ink, double sw = 2.7, double op = 1) {
        add("<path d='{}' fill='{}' stroke='{}' stroke-width='{}' opacity='{}'/>", shape, fill, edge, sw, op);
    }
    void fill(S shape, S color, double op = 1) { path(shape, color, "none", 0, op); }
    void line(S shape, S color, double sw = 1.6, double op = 1) { path(shape, "none", color, sw, op); }
    void oval(double x, double y, double rx, double ry, S color, S edge = ink, double sw = 2.4, double op = 1) {
        add("<ellipse cx='{}' cy='{}' rx='{}' ry='{}' fill='{}' stroke='{}' stroke-width='{}' opacity='{}'/>", x, y, rx, ry, color, edge, sw,
            op);
    }
    void dot(double x, double y, double r, S color, S edge = "none", double sw = 0, double op = 1) { oval(x, y, r, r, color, edge, sw, op); }
    void begin(double x = 0, double y = 0, double rot = 0, double scale = 1, double sy = 0) {
        add("<g transform='translate({} {}) rotate({}) scale({} {})'>", x, y, rot, scale, sy == 0 ? scale : sy);
    }
    void end() { svg += "</g>"; }
    void pose(double x = 50, double y = 50, double rot = 0, double scale = 1) {
        begin(x, y, rot, scale);
        svg += "<g transform='translate(-50 -50)'>";
    }
    void finish() {
        end();
        end();
    }
    void defs() {
        add("<svg xmlns='http://www.w3.org/2000/svg' width='100' height='100' stroke-linejoin='round' stroke-linecap='round'><defs>");
        const auto gradient = [&](S key, S a, S b, S c, S e, S f, int x = 27) {
            add("<linearGradient id='{}' x1='0%' y1='0%' x2='{}%' y2='100%'>", key, x);
            add("<stop stop-color='{}'/><stop offset='.24' stop-color='{}'/><stop offset='.48' stop-color='{}'/>", a, b, c);
            add("<stop offset='.79' stop-color='{}'/><stop offset='1' stop-color='{}'/></linearGradient>", e, f);
        };
        gradient("gold", white, "#ffdb85", "#c27b3a", "#82402b", "#edab55", 41);
        gradient("iron", "#edffeb", "#aecbd2", "#758da3", "#394664", "#a3bacc", 38);
        gradient("wood", "#e8bc78", "#bd7844", "#864135", "#572735", "#311e35");
        gradient("red", "#ffb469", "#eb633e", "#c83b33", "#7d2537", "#4d2434");
        gradient("paper", "#ffffe2", "#ffeab9", "#f6d395", "#ce9457", "#894933");
        gradient("silk", d.tip, d.light, d.body, d.dark, d.deep);
        add("<radialGradient id='glass' cx='.33' cy='.26' r='.78'><stop stop-color='{}'/><stop offset='.36' stop-color='{}'/>", d.tip, d.light);
        add("<stop offset='.62' stop-color='{}'/><stop offset='.86' stop-color='{}'/><stop offset='1' stop-color='{}'/></radialGradient>",
            d.body, d.dark, d.deep);
        add("<radialGradient id='sky' cx='.42' cy='.42' r='.72'><stop stop-color='{}'/><stop offset='.37' stop-color='{}'/>", d.light, d.dark);
        add("<stop offset='.74' stop-color='#15283a'/><stop offset='1' stop-color='#080f21'/></radialGradient>");
        add("</defs>");
    }
    void sparkle(double x, double y, double k, S colour = white) {
        begin(x, y, 0, k);
        fill("M0 -9 L1.6 -2 7 0 1.6 1.5 0 9 -1.6 1.5 -7 0 -1.6 -2Z", colour);
        end();
    }
    void background() {
        fill("M0 0H100V100H0Z", "url(#sky)");
        fill("M0 0H100V100H0Z", ink, .22);
        // Faint ink mountains, coloured mist and wind lines. The equipment stays high contrast.
        begin(0, -pick(9));
        fill("M0 62L13 43 21 55 38 25 65 62 77 48 82 54 94 32 100 48V110H0Z", ink, .29);
        fill("M0 71L17 58 29 69 44 58 64 79 82 62 100 59V110H0Z", ink, .44);
        fill("M0 24L39 26 10 28 20 29 0 30ZM100 58L71 60 100 62ZM0 78L41 79 0 82Z", d.tip, .14);
        end();
        if (has("frost winter snow ice_ sleet glaci")) {
            for (int i : {-1, 1}) {
                begin(50, 50, 0, i, 1);
                fill("M-12 48L42 -38 21 24 48 -6 33 45Z", d.tip, .133);
                line("M-12 48L42 -38M21 24L48 -6", d.tip, 1.2, .35);
                end();
            }
        } else if (has("bolt fire blood ember flame rage red_ wrath scorch")) {
            fill("M10 95Q-2 64 28 45L21 62Q52 55 60 17L64 45Q84 50 89 27Q94 72 66 91Z", d.body, .37);
            line("M7 86Q-4 62 26 45M71 88Q91 74 88 53", gold, 1.8, .66);
        } else if (has("dusk moon ghost hollow phantom gloom night twilight")) {
            begin(18, 21, -24, .64);
            fill("M6 -22A22 22 0 1 0 20 9Q-9 12 6 -22Z", ivory, .82);
            end();
        } else if (has("wind storm gale lightning swift wing haste pulse echo sky")) {
            line("M4 35Q21 39 61 12M39 87Q68 79 92 43", ivory, 1.2, .51);
            fill("M13 46Q21 44 31 39L8 43ZM44 78L88 49Q77 71 44 78", d.light, .64);
        }
        if (grand) {
            dot(50, 49, 38, "none", gold, .9, .42);
            dot(50, 49, 33, "none", d.light, 1, .35);
            for (int i = 0; i < 8; i++) {
                begin(50, 49, i * 45 + 12);
                fill("M-1 -37L0 -47 1 -37Z", gold, .87);
                end();
            }
        }
        for (int i = 0; i < 13; i++) {
            seed = seed * 1664525u + 1013904223u;
            double x = 7 + (seed >> 16) % 87, y = 6 + (seed >> 8) % 88;
            if (i % 5 == 1)
                sparkle(x, y, .41, ivory);
            else
                dot(x, y, .6 + double(seed % 9) * .055, i % 2 ? d.tip : gold, "none", 0, .66);
        }
    }
    void bead(double x, double y, double r, S c = glass) {
        dot(x, y, r, c, ink, std::max(1.35, r * .11));
        dot(x - r * .31, y - r * .4, r * .20, white, "none", 0, .89);
        if (r > 10) {
            begin(x, y, 0, r / 20);
            line("M-5 15Q10 19 16 4", d.light, 2.1, .85);
            line("M-14 -7Q-9 -16 2 -16", white, 1.7);
            end();
        }
    }
    void gem(double x, double y, double r, S c = glass) {
        begin(x, y, 0, r / 10);
        path("M0 -12L10 0 0 12 -10 0Z", c, ink, 2.4);
        fill("M0 -12L-10 0 -1 -2Z", white, .86);
        fill("M0 12L10 0 -1 -2Z", ink, .32);
        line("M-7 0L0 8 7 0", d.light, 1.5);
        end();
    }
    void tassel(double x, double y, double a, double size, S c = red) {
        begin(x, y, a, size);
        line("M0 0Q-2 9 2 15", ink, 5);
        line("M0 0Q-2 9 2 15", gold, 2.2);
        path("M0 10Q-6 14 -6 33L-1 30 3 35 10 31Q10 15 3 10Z", c, ink, 2);
        line("M0 18L-2 28M4 19L6 27", ivory, .9, .72);
        oval(1, 13, 5, 3, gil, ink, 1.5);
        end();
    }
    void lotus(double x, double y, double size, S c = silk) {
        begin(x, y, 0, size);
        for (int i : {-2, 2, -1, 1, 0}) {
            begin(0, 0, i * 35, i ? 1 : .94);
            path("M0 0Q-18 -9 0 -31Q17 -8 0 0Z", c, ink, 2.1);
            fill("M0 -2Q-8 -16 0 -27L0 -6Z", ivory, .65);
            end();
        }
        dot(0, -3, 4, gold, ink, 1.4);
        end();
    }
    void feather(double x, double y, double a, double size, S c = silk) {
        begin(x, y, a, size);
        path("M-1 -4Q-24 -22 -12 -48L-8 -42L-10 -52Q-5 -63 5 -72Q18 -55 14 -41L6 -34L13 -36Q11 -20 -1 -4Z", c);
        fill("M-2 -10L5 -68Q-3 -58 -4 -39L-10 -47L-5 -27L-10 -30Z", white, .52);
        line("M-3 3Q1 -17 4 -61M0 -22L8 -31M0 -37L-7 -50", gold, 1.6);
        end();
    }
    void eye(double x, double y, double k) {
        begin(x, y, 0, k);
        path("M-24 0Q0 -25 24 0Q1 23 -24 0Z", paper, ink, 3);
        dot(0, 0, 10, glass, ink, 2);
        oval(1, -1, 3.8, 7.5, ink, "none", 0);
        dot(-3, -4, 2.6, white);
        end();
    }
    void wing(double x, double y, double side, double size) {
        begin(x, y, 0, side * size, size);
        path("M0 0Q17 -1 34 -24Q35 -9 25 -4L30 -5Q27 3 18 6L23 6Q15 16 2 13Z", paper, ink, 2.2);
        line("M3 9Q13 7 25 -6M3 6L24 -10", brass, 1.3);
        end();
    }
    void emblem(double x, double y, double k, int shape) {
        begin(x, y, 0, k);
        switch (shape % 7) {
        case 0:
            gem(0, 0, 9);
            break;
        case 1:
            lotus(0, 7, .55, paper);
            break;
        case 2:
            eye(0, 0, .63);
            break;
        case 3:
            fill("M5 -12A12 12 0 1 0 12 6A11 11 0 0 1 5 -12Z", gold);
            sparkle(7, -4, .79);
            break;
        case 4:
            path("M-13 9L-4 -9 0 -1 6 -13 14 9Z", gil, ink, 1.4);
            break;
        case 5:
            path("M-9 4Q-12 -4 -1 -16Q-3 -6 4 -4L7 -9Q15 2 7 9Q0 15 -9 4", red, ink, 2);
            fill("M-4 8L0 -2Q9 9 1 10Z", gold);
            break;
        case 6:
            dot(0, 0, 10, "none", gold, 2.4);
            sparkle(0, 0, 1.15);
            break;
        }
        end();
    }
    void edge_weapon();
    void pole();
    void staff();
    void ranged();
    void boots();
    void armour();
    void mantle();
    void cuff();
    void gauntlet();
    void shield();
    void headdress();
    void mask();
    void strap();
    void scroll();
    void herbs();
    void vial();
    void bowl();
    void pouch();
    void light();
    void ward();
    void beads();
    void stonework();
    void pendant();
    void band();
    void chain();
    void relic();
    void creature();
    void draw();
};

#include "equipment/weapons.inc"
#include "equipment/armour.inc"
#include "equipment/supplies.inc"
#include "equipment/relics.inc"
#include "equipment/catalogue.inc"

constexpr int size = 96, ss = 3;
void render(Art &art, const std::filesystem::path &out) {
    art.defs();
    art.background();
    art.draw();
    art.svg += "</svg>";
    GError *error = nullptr;
    auto *handle = rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(art.svg.data()), art.svg.size(), &error);
    if (!handle) throw std::runtime_error(std::format("{}: {}", art.id, error->message));
    auto *src = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size * ss, size * ss);
    auto *cr = cairo_create(src);
    const RsvgRectangle target{0, 0, size * ss, size * ss};
    if (!rsvg_handle_render_document(handle, cr, &target, &error)) throw std::runtime_error(std::format("{}: {}", art.id, error->message));
    g_object_unref(handle);
    cairo_destroy(cr);
    cairo_surface_flush(src);
    // Downsample in one pass. A subtle paper grain ties the enamel and the background together.
    auto *dst = cairo_image_surface_create(CAIRO_FORMAT_RGB24, size, size);
    const auto *source = cairo_image_surface_get_data(src);
    auto *pixels = cairo_image_surface_get_data(dst);
    const int stride = cairo_image_surface_get_stride(src);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            art.seed = art.seed * 1664525u + 1013904223u;
            const int noise = int((art.seed >> 22) % 9) - 4;
            for (int c = 0; c < 3; c++) {
                int sum = 0;
                for (int v = 0; v < ss; v++)
                    for (int u = 0; u < ss; u++) sum += source[(y * ss + v) * stride + (x * ss + u) * 4 + c];
                pixels[y * cairo_image_surface_get_stride(dst) + 4 * x + c] = std::clamp(sum / (ss * ss) + noise, 0, 255);
            }
        }
    cairo_surface_mark_dirty(dst);
    const auto status = cairo_surface_write_to_png(dst, out.c_str());
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    if (status != CAIRO_STATUS_SUCCESS) throw std::runtime_error(out.string());
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) return 2;
    std::map<string, int> items;
    const auto collect = [&](const em::ItemDef &d) {
        const auto key = stem(d.icon.empty() ? d.name : d.icon);
        if (key.empty() || key.find_first_of("/\\") != string::npos) throw std::runtime_error(key);
        items.try_emplace(key, d.cost);
    };
    for (const auto &item : em::kItems) collect(item);
    for (const auto &neutral : em::neutral_items()) collect(neutral.item);
    const std::filesystem::path root = argv[1];
    std::filesystem::create_directories(root);
    std::set<string> requested(argv + 2, argv + argc);
    int written = 0;
    for (const auto &[key, cost] : items) {
        if (argc > 2 && !requested.erase(key)) continue;
        Art art(key, cost);
        render(art, root / (key + ".png"));
        ++written;
    }
    std::cout << written << " item icons\n";
    return requested.empty() ? 0 : 1;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
