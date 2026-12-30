// [U-518] em_map_maker: make or change a map without touching a file. Left: what you edit (tabs). Right: the map, always live.
// Everything a map is can be set here: every field of every cell, the bases, lanes, turrets, camps, monsters, minion waves, match
// features, textures. The result is custom_maps/<id>.emap: the game, practice and servers read it (servers send it to players).
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <print>
#include <queue>
#include <string>
#include <vector>

#include "client/locale.hpp"
#include "apps/maker_ui.hpp"
#include "apps/map_inspection.hpp"
#include "apps/makers.hpp"
#include "apps/rules_ui.hpp"  // [U-718]
#include "client/tool_shell.hpp"
#include "core/surface_rules.hpp"
#include "game/match/map_file.hpp"
#include "game/mobs/monsters.hpp"
#include "game/world.hpp"

using namespace em;
using namespace em::gfx;
namespace fs = std::filesystem;

namespace {

constexpr int N = kGridSize;
[[nodiscard]] constexpr std::size_t idx(int x, int y) { return std::size_t(y) * N + std::size_t(x); }

constexpr const char* kSurfaceNames[] = {"Land", "Dryland", "Glacier", "Shallow water", "Sand", "Stone", "Wood", "Deep water", "Magma", "Metal", "Platinum", "Stone road", "Forest path", "Mud"};
constexpr Rgba kSurfaceCol[] = {{70, 124, 62}, {134, 118, 74}, {206, 228, 240}, {80, 150, 200}, {214, 196, 136}, {128, 128, 134}, {130, 90, 56}, {26, 62, 124}, {230, 90, 30}, {150, 156, 168}, {226, 226, 236}, {150, 140, 120}, {120, 100, 66}, {92, 70, 48}};

// ---- what the brush paints
enum class Layer : std::uint8_t { Preset, Surface, Elevation, Walk, Wall, Tree, Bush, VisionFog, SoundFog, SkillFog, SeismicFog, HeatFog, Count };
constexpr const char* kLayerNames[] = {"Ready made", "Ground", "Height", "Walking", "Wall", "Tree", "Bush", "Blocks sight", "Blocks sound", "Blocks skills", "Blocks seismic sense", "Blocks heat sense"};
constexpr const char* kWalkNames[] = {"Blocked", "Walkable", "Only flying", "Only benders"};
constexpr const char* kWallNames[] = {"None", "Ice wall", "Stone wall", "Metal wall"};
constexpr const char* kTreeNames[] = {"None", "Tree", "Burned", "Destroyed"};
constexpr const char* kBushNames[] = {"None", "Bush", "Burned"};
constexpr const char* kFogNames[] = {"None", "Partly", "Fully", "Like a bush"};

// [U-528] the symmetries of painting
struct SymName { const char* name; const char* tip; };
constexpr SymName kSymNames[] = {
    {"Off", "Only where you paint"},
    {"Mirror of the two teams", "The point mirror: both teams get the same side"},
    {"Left - right", "An upright axis"},
    {"Top - bottom", "A level axis"},
    {"Diagonal, falling", "An axis from top left to bottom right"},
    {"Diagonal, rising", "An axis from bottom left to top right"},
    {"Four corners", "Left - right and top - bottom together"},
    {"Both diagonals", "The two diagonal axes together"},
    {"Four turns", "The same thing turned by 90 degrees, four times"},
    {"All eight", "All axes together"},
    {"Free axis", "An axis at any angle"},
    {"Turning copies", "Any number of copies around the centre"},
};

struct Preset {
    const char* name;
    const char* tip;
    Rgba col;
    void (*apply)(Cell&);
};
void ground(Cell& c, Surface s) {
    c.set_surface(s);
    c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::None);
    c.set_vision_fog(SenseBlock::None), c.set_skill_fog(SenseBlock::None);
    c.set_walk(s == Surface::DeepWater ? Walk::Blocked : Walk::Walk);
}
const Preset kPresets[] = {
    {"Grass", "Plain land: walkable, earth can be bent", kSurfaceCol[0], [](Cell& c) { ground(c, Surface::Land); }},
    {"Dry land", "Earth can be bent", kSurfaceCol[1], [](Cell& c) { ground(c, Surface::Dryland); }},
    {"Sand", "", kSurfaceCol[4], [](Cell& c) { ground(c, Surface::Sand); }},
    {"Stone floor", "", kSurfaceCol[5], [](Cell& c) { ground(c, Surface::Stone); }},
    {"Stone road", "", kSurfaceCol[11], [](Cell& c) { ground(c, Surface::StoneRoad); }},
    {"Forest path", "", kSurfaceCol[12], [](Cell& c) { ground(c, Surface::ForestPath); }},
    {"Shallow water", "Walkable; a source of water, earth and mud", kSurfaceCol[3], [](Cell& c) { ground(c, Surface::Water); }},
    {"Mud", "Swamp: walkers are slowed, earth can be bent, half a source of water", kSurfaceCol[13], [](Cell& c) { ground(c, Surface::Mud); }},
    {"Deep water", "Not walkable; swimmers only where the game allows it", kSurfaceCol[7], [](Cell& c) { ground(c, Surface::DeepWater); }},
    {"Glacier", "Water without limit for waterbenders", kSurfaceCol[2], [](Cell& c) { ground(c, Surface::Glacier); }},
    {"Lava", "Burns; lights the area", kSurfaceCol[8], [](Cell& c) { ground(c, Surface::Magma); }},
    {"Wood floor / bridge", "No earth to bend here", kSurfaceCol[6], [](Cell& c) { ground(c, Surface::Wood); }},
    {"Metal floor", "", kSurfaceCol[9], [](Cell& c) { ground(c, Surface::Metal); }},
    {"Tree", "Blocks walking, sight and skills; fire burns it", {30, 90, 40}, [](Cell& c) { c.set_bush(Bush::None), c.set_wall(Wall::None), c.set_tree(Tree::Alive), c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full); }},
    {"Bush", "Hides who stands inside", {60, 150, 60}, [](Cell& c) { c.set_tree(Tree::None), c.set_wall(Wall::None), c.set_bush(Bush::Alive), c.set_vision_fog(SenseBlock::Brush); }},
    {"Rock", "A real rock: blocks, can be broken, bendable as a source", {96, 88, 80}, [](Cell& c) { c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::Stone), c.set_elevation(2), c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full); }},
    {"Ice wall", "", {190, 230, 250}, [](Cell& c) { c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::Ice), c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full); }},
    {"Metal wall", "Attracts lightning", {170, 176, 190}, [](Cell& c) { c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::Metal), c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full); }},
    {"Clear objects", "Removes trees, bushes and walls, keeps the ground", {40, 40, 50}, [](Cell& c) { c.set_tree(Tree::None), c.set_bush(Bush::None), c.set_wall(Wall::None), c.set_vision_fog(SenseBlock::None), c.set_skill_fog(SenseBlock::None); }},
};

enum class Tool : std::uint8_t { Brush, Rect, Line, Fill, Scatter, Picker, Copy, Stamp };
constexpr const char* kToolNames[] = {"Paintbrush", "Rectangle", "Line", "Fill", "Scatter", "Pick from map"};
constexpr const char* kToolTips[] = {"Paint by dragging", "Drag a rectangle", "Drag a line (brush size = width)", "Fills the connected area of the same kind", "Paints only some cells: for forests and bushes", "Click a cell: its value becomes the current one"};

// ---- what can be placed
enum class Obj : std::uint8_t { None, Base, Fountain, Nexus, Pole, Portal, SpiritIsland, NexusTurret, Camp, AggroCamp, BuffCamp, DarkSpirit, Epic, Spot, Storm, Swamp, Volcano, Waypoint, T1, T2, T3, Inhib,
                               SecretShop, PowerRune, BountyRune, WisdomRune,  // [U-657]
                               Shrine, RoshanPit, Tormentor, Watcher, Outpost, LotusPool, SideShop, Objective, Mode, Temple, SmiteSpot, Prop, Site, Teleporter };  // [U-718] (the places the file keeps)
struct ObjLook { Obj kind; const char* name; const char* tip; const char* tag; Rgba col; };
constexpr ObjLook kObjs[] = {
    {Obj::Base, "Base centre", "The middle of the base of the Fire side (the Earth side is its mirror)", "BASE", {255, 190, 90}},
    {Obj::Fountain, "Fountain", "Where champions start and come back to life; the shop ring is around it", "FTN", {120, 220, 255}},
    {Obj::Nexus, "Nation Shrine", "Destroying it wins the match", "NEX", {255, 120, 90}},
    {Obj::Pole, "Pole", "Optional", "POL", {220, 240, 255}},
    {Obj::Portal, "Spirit portal", "Optional: channel here to travel to the other portal", "POR", {180, 120, 255}},
    {Obj::SpiritIsland, "Spirit island", "Optional", "ISL", {180, 255, 200}},
    {Obj::NexusTurret, "Shrine turret", "Add as many as you like", "TUR", {255, 150, 120}},
    {Obj::Camp, "Jungle camp", "Peaceful spirits and animals", "CMP", {130, 230, 130}},
    {Obj::AggroCamp, "Aggressive camp", "Attacks who comes close", "AGR", {240, 180, 80}},
    {Obj::BuffCamp, "Buff camp", "Its killer carries a buff", "BUF", {120, 200, 240}},
    {Obj::DarkSpirit, "Dark spirit", "", "DRK", {150, 90, 170}},
    {Obj::Epic, "Epic monster", "One on the map, not mirrored", "EPC", {255, 90, 200}},
    {Obj::Spot, "Any monster", "Any monster anywhere; mirrored by default", "MON", {255, 230, 120}},
    {Obj::Mode, "Mode object", "Place a capture point, relic, gate or spawn. Set its mode rules in Settings.", "M", {104, 239, 213}},
    {Obj::Storm, "Storm", "A stormy place: lightning strikes there at random times (mirrored)", "STM", {150, 170, 230}},  // [U-562]
    {Obj::Swamp, "Swamp", "Mud and murky water with reeds and a few gnarled trees: slows walkers, a source of mud and water (mirrored)", "SWP", {120, 132, 70}},  // [U-638]
    {Obj::Volcano, "Volcano", "A mountain with a lava crater, burning lava streams and cooled black rock; it erupts now and then (mirrored)", "VOL", {230, 100, 45}},
    // [U-657] Dota-like places (mirrored): a secret shop sells its own items; rune spots (each power rune at one of the power spots)
    {Obj::SecretShop, "Secret shop", "Dota-like: its own items are sold only here (mirrored)", "SEC", {190, 130, 255}},
    {Obj::PowerRune, "Power rune spot", "Dota-like: each power rune appears at one of these (mirrored)", "PWR", {90, 140, 255}},
    {Obj::BountyRune, "Bounty rune spot", "Dota-like: a bounty rune (gold for the team) appears at each (mirrored)", "BNT", {255, 200, 50}},
    {Obj::WisdomRune, "Wisdom rune spot", "Dota-like: a wisdom rune (experience) appears at each (mirrored)", "WIS", {210, 170, 255}},
    // [U-718] the other places of the map file: shrines, the Dota-like map objects, the League-like objectives' places
    {Obj::Shrine, "Shrine", "Dota-like: a shrine that heals and restores (mirrored: the other team's)", "SHR", {120, 255, 230}},
    {Obj::RoshanPit, "Colossus pit", "Dota-like: a pit of the Ancient Colossus, day and night (as placed, not mirrored)", "COL", {200, 90, 60}},
    {Obj::Tormentor, "Spirit idol", "Dota-like: where a spirit idol stands (mirrored)", "IDO", {255, 150, 220}},
    {Obj::Watcher, "Eye of Wan Shi Tong", "Dota-like: a watcher's place (mirrored)", "EYE", {160, 255, 160}},
    {Obj::Outpost, "Watchtower camp", "Dota-like: an outpost to capture (mirrored)", "OUT", {255, 215, 130}},
    {Obj::LotusPool, "Spirit lotus pond", "Dota-like: a pond of lotuses (mirrored)", "LOT", {255, 160, 190}},
    {Obj::SideShop, "Side shop", "Dota-like: an old side shop (mirrored)", "SSH", {170, 200, 255}},
    {Obj::Objective, "Objective place", "League-like: where a pit, a river objective or a boss stands (pick which; one each, not mirrored)", "OBJ", {255, 120, 255}},
};
// [U-775] Many Smite camps occupy the same cells as the main jungle. Edit one layer at a time.
constexpr ObjLook kPlacements[] = {
    {Obj::Temple, "Air temple", "A decorative building on both sides, in every mode.", "TEM", {150, 237, 245}},
    {Obj::SmiteSpot, "Camp or boss", "Choose a Smite camp or monster. Its era and the enabled rules determine when it appears.", "CMP", {250, 159, 93}},
    {Obj::Prop, "Breakable prop", "A mirrored pot, vase, crate or stash. Availability depends on the era.", "PRP", {230, 202, 125}},
    {Obj::Site, "Ritual site", "One ritual or capture site. Place each side separately.", "RIT", {222, 154, 246}},
    {Obj::Teleporter, "Base teleporter", "Place the Fire side's teleporter. The Earth side gets a mirrored copy.", "TEL", {109, 232, 161}},
};

std::size_t placement_count(const MapDoc& d, Obj k) {
    switch (k) {
        case Obj::Temple: return d.decor.size();
        case Obj::SmiteSpot: return d.smite_spots.size();
        case Obj::Prop: return d.props.size();
        case Obj::Site: return d.smite_sites.size();
        case Obj::Teleporter: return d.teleporters.size();
        default: return 0;
    }
}

void each_placement(const MapDoc& d, auto visit) {
    for (int i = 0; i < int(d.decor.size()); ++i) visit(Obj::Temple, i, d.decor[i].first, "Air temple", true);
    for (int i = 0; i < int(d.smite_spots.size()); ++i) {
        const auto& s = d.smite_spots[i];
        visit(Obj::SmiteSpot, i, s.cell, s.monster, s.mirrored);
    }
    for (int i = 0; i < int(d.props.size()); ++i) {
        const auto& [p, kind] = d.props[i];
        visit(Obj::Prop, i, p, smite::kProps[kind].name, true);
    }
    for (int i = 0; i < int(d.smite_sites.size()); ++i) visit(Obj::Site, i, d.smite_sites[i], "Ritual site", false);
    for (int i = 0; i < int(d.teleporters.size()); ++i) visit(Obj::Teleporter, i, d.teleporters[i], "Base teleporter", true);
}

constexpr const char* kObjSlotTitles[] = {"Dragon pit", "Baron pit", "River top", "River bottom", "Atakhan top", "Atakhan bottom", "Vilemaw pit"};
static_assert(std::size(kObjSlotTitles) == std::size(kObjSlotIds));
// [U-718] the lists of cells the kinds are kept in (the file keeps up to 128 of a list; the places a map may have at most kMaxPlaces)
inline constexpr Obj kListObjs[] = {Obj::NexusTurret, Obj::Camp, Obj::AggroCamp, Obj::BuffCamp, Obj::DarkSpirit, Obj::Storm, Obj::Swamp, Obj::Volcano, Obj::SecretShop, Obj::PowerRune,
                                    Obj::BountyRune, Obj::WisdomRune, Obj::Shrine, Obj::RoshanPit, Obj::Tormentor, Obj::Watcher, Obj::Outpost, Obj::LotusPool, Obj::SideShop};
[[nodiscard]] std::vector<CellPt>* list_of(MapDoc& d, Obj k) {
    switch (k) {
        case Obj::NexusTurret: return &d.nexus_turrets;
        case Obj::Camp: return &d.camps;
        case Obj::AggroCamp: return &d.aggro_camps;
        case Obj::BuffCamp: return &d.buff_camps;
        case Obj::DarkSpirit: return &d.dark_spirits;
        case Obj::Storm: return &d.storms;
        case Obj::Swamp: return &d.swamps;  // [U-638]
        case Obj::Volcano: return &d.volcanoes;
        case Obj::SecretShop: return &d.secret_shops;  // [U-657]
        case Obj::PowerRune: return &d.rune_power;
        case Obj::BountyRune: return &d.rune_bounty;
        case Obj::WisdomRune: return &d.rune_wisdom;
        case Obj::Shrine: return &d.shrines;
        case Obj::RoshanPit: return &d.dota.roshan_pits;
        case Obj::Tormentor: return &d.dota.tormentors;
        case Obj::Watcher: return &d.dota.watchers;
        case Obj::Outpost: return &d.dota.outposts;
        case Obj::LotusPool: return &d.dota.lotus_pools;
        case Obj::SideShop: return &d.dota.side_shops;
        default: return nullptr;
    }
}
[[nodiscard]] std::size_t list_cap(Obj k) { return k == Obj::Storm || k == Obj::Swamp || k == Obj::Volcano ? std::size_t(kMaxPlaces) : 128; }
[[nodiscard]] const ObjLook& look_of(Obj k) {
    for (const ObjLook& o : kObjs)
        if (o.kind == k) return o;
    for (const ObjLook& o : kPlacements)
        if (o.kind == k) return o;
    return kObjs[0];
}

using Pick = makers::Pick;

// [U-718] a map without lane structures (the Arena-like ones) has none in its file or its definition: the maker keeps one empty entry per lane
void fit_structs(MapDoc& d) { d.lane_structs.resize(d.lanes.size(), LaneStructs{kNoCell, kNoCell, kNoCell, kNoCell}); }
[[nodiscard]] bool bare(const LaneStructs& s) { return s.t1 == kNoCell && s.t2 == kNoCell && s.t3 == kNoCell && s.inhib == kNoCell; }

// [U-718] the rule lines that version.txt reads at its top level (for every map); any other rule goes in map.<id or *>.<key>
[[nodiscard]] bool is_top_level_rule(const std::string& key) {
    return key.starts_with("rule.") || key.starts_with("allow.") || key.starts_with("variant.") || key.starts_with("epic.") || game_key_index(key) >= 0;
}

class MapMaker {
public:
    ~MapMaker() { if (tex_) SDL_DestroyTexture(tex_); }
    bool init(const std::string& open);
    void frame();
    void run() {
        std::string drop;
        while (win.begin([&](const SDL_Event& e) {
            if (sets_.active()) return;
            if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !picker_.active() && !saving_ && !inspection_) drop = e.drop.data;
            if (e.type == SDL_EVENT_KEY_DOWN) hotkey(e.key);
        })) {
            if (!drop.empty()) {
                take_drop(drop);
                drop.clear();
            }
            if (sets_.active()) sets_.draw(win); else frame();
            tour();  // [fin-ui]
            win.dirty = dirty_;
            win.end();
        }
    }
    // [fin-ui] (EM_MAKER_TOUR: the five tabs; the Settings tab also scrolled to its end; [U-696] and to its match rules)
    void tour() {
        static tool::Tour t;
        t.run(win, 8, [&](std::size_t i) {
                  placements_ = i == 7;
                  tab_ = placements_ ? 1 : i < 4 ? int(i) : i == 5 ? 4 : 3;
                  scroll_ = i == 4 ? 1e6f : i == 6 ? rules_at_ : 0.f;
                  if (i == 5) check_map();
              },
              [&](std::size_t i) { return std::format("map{}", i); });
    }
    void take_drop(const std::string& path, bool confirmed = false);
    void start_at(int tab, bool preview) { tab_ = std::clamp(tab, 0, 4), inspect_requested_ = preview; }
    tool::Window win;
    makers::SetDialog sets_;

private:
    MapDoc d_;
    std::string file_id_;          // the file it came from ("" = not saved yet)
    bool from_builtin_ = false, dirty_ = false;
    struct Edit { MapDoc doc; int turn; };
    std::vector<Edit> undo_, redo_;
    int last_setting_ = -1;
    bool insert_point_ = true, markers_ = true;
    std::vector<Pick> anchors_;
    void anchor(const std::string& title, float y, const std::string& note = {}) {
        anchors_.push_back({title, std::to_string(std::max(0.f, y + scroll_ - 124)), note});
    }
    void add_point(CellPt at);
    void view_bar();
    std::unique_ptr<makers::MapInspection> inspection_;  // [U-775]
    bool inspect_requested_ = false;
    bool inspect();
    void panel(float x, float y, float w);
    int tab_ = 0;
    std::string tip_, status_;
    float scroll_ = 0, scroll_max_ = 0;  // [fin-ui] (the Settings page's height measured last frame: it never scrolls past its end)
    float rules_at_ = 0;                 // [U-696] (the tour) the scroll that shows "Rules on this map" at the top
    // view
    SDL_Texture* tex_ = nullptr;
    std::vector<std::uint32_t> px_;
    bool tex_dirty_ = true;
    float zoom_ = 1.5f, cam_x_ = 256, cam_y_ = 256;
    float vx_ = 0, vy_ = 0, vw_ = 0, vh_ = 0;
    bool panning_ = false, fitted_ = false;
    float pan_mx_ = 0, pan_my_ = 0;
    bool grid_lines_ = false;
    // paint
    Layer layer_ = Layer::Preset;
    int preset_ = 0, value_ = 0;
    Tool tool_ = Tool::Brush;
    int size_ = 6;
    bool round_ = true;
    std::vector<std::uint32_t> stamp_;
    int stamp_w_ = 0, stamp_h_ = 0;
    void copy_area(int x, int y);
    void paste_area(int cx, int cy);
    void rotate_stamp();
    // [U-528] symmetry of what is painted: more than the mirror of the two teams
    int sym_mode_ = 1, sym_angle_ = 45, sym_copies_ = 6, sym_cx2_ = N - 1, sym_cy2_ = N - 1;  // the centre in half cells
    void sym_images(int x, int y, std::vector<CellPt>& out) const;
    void draw_sym_axes();
    // [U-532] the view can be turned by quarters; the map's own orientation only changes with "make it the default"
    int view_turn_ = 0;
    void turn_view(int quarters);
    static void rotate_doc(MapDoc& d, int quarters);
    int scatter_ = 25;
    bool stroke_ = false;
    int sx_ = 0, sy_ = 0;
    // objects
    Obj place_ = Obj::None;
    bool placements_ = false, smite_mirrored_ = true;
    std::uint8_t prop_kind_ = smite::kPot;
    std::string smite_name_;
    Obj focus_kind_ = Obj::None;
    int focus_i_ = 0;
    void tab_placements(float x, float y, float w);
    void choose_placement(Obj k);
    std::string placement_label() const;
    std::string place_monster_;
    ObjSlot place_slot_ = ObjSlot::DragonPit;  // [U-718] the objective place being placed
    bool place_mirrored_ = true;
    ModeObjKind place_mode_ = ModeObjKind::Point;
    std::string mode_name_;
    bool mode_mirrored_ = false, scale_layout_ = false;
    int resize_from_ = 0;
    void choose_mode_object();
    Obj drag_ = Obj::None;
    int drag_i_ = 0, drag_j_ = 0;
    int lane_ = 0, road_width_ = 17;
    // check
    struct Problem { bool error; std::string text; CellPt at; };
    std::vector<Problem> problems_;
    // dialogs
    makers::Picker picker_;
    void open_picker(std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done);
    bool saving_ = false;
    std::string save_name_;
    int overwrite_armed_ = 0;
    makers::FileChoice file_choice_;
    void ask_file(const std::string& what, bool picture);
    void got_file(const std::string& what, const std::string& path);
    // work
    void choose_map(bool create, bool confirmed = false);
    void reset_editor();
    void landscape(int lanes);
    void new_map(int lanes, bool terrain);
    void open_map(const std::string& value);
    void remember(MapDoc before);
    void push_undo();
    void history(bool redo);
    void hotkey(const SDL_KeyboardEvent& key);
    void paint_cell(int x, int y);
    void paint_op(Cell& c);
    // [U-577] map size: the playable square sits in the middle of the 512 grid; everything around it is blocked deep water
    [[nodiscard]] static Cell border_cell();
    [[nodiscard]] int play_lo() const;             // first cell of the playable square (0 = the whole grid)
    void set_play_size(int size);
    int play_lo_ = 0, checked_border_ = 0;
    bool sizing_ = false;
    [[nodiscard]] int value_of(Cell c) const;
    void brush(int x, int y);
    void rect_op(int x0, int y0, int x1, int y1);
    void line_op(int x0, int y0, int x1, int y1);
    void fill_op(int x, int y);
    void rebuild_texture();
    void check_map();
    void save_new(const std::string& name);
    void overwrite();
    void write_file(const std::string& id);
    void auto_structures(int lane);
    // draw
    void toolbar();
    [[nodiscard]] float panel_w() const { return std::min(640.f, win.w * 0.42f); }  // the settings on the left, the map on the right
    void tab_paint(float x, float y, float w);
    void tab_objects(float x, float y, float w);
    void tab_lanes(float x, float y, float w);
    void tab_settings(float x, float y, float w);
    // [U-590][U-591] rule values and allowed stats / mechanics, at a level: 0 this map (its file), 1 a game version for
    // every map, 2 a game version for this map (version.txt lines rule. / allow. / map.<id>.rule. / map.<id>.allow.)
    void rules_and_allowed(float x, float& y, float w);
    void load_version_level();
    void set_version_line(const std::string& key, const std::string& value);  // "" = remove the line
    int level_ = 0;
    std::string level_version_;
    MapRuleDoc level_rules_;          // what the chosen version level sets (every rule line of it)
    makers::RulesUi rules_ui_;      // [U-718] the keys the Settings page has no row of its own for
    std::vector<std::pair<std::string, std::string>> shown_lines_;  // … the lines of the rules as they were last frame: what differs is written
    bool shown_valid_ = false;
    void more_rules(float x, float& y, float w);
    [[nodiscard]] std::string version_key(const std::string& key) const;
    void sync_rules();
    void set_version_lines(const std::string& key, const std::vector<std::string>& values);
    std::uint8_t sections_open_ = 0;
    void tab_check(float x, float y, float w);
    void map_view();
    void draw_objects();
    bool object_at(float mx, float my, Obj& kind, int& i, int& j);
    void move_object(Obj kind, int i, int j, CellPt to);
    void remove_object(Obj kind, int i, int j);
    void place_object(CellPt at);
    [[nodiscard]] float sxf(float cx) const { return vx_ + vw_ / 2 + (cx - cam_x_) * zoom_; }
    [[nodiscard]] float syf(float cy) const { return vy_ + vh_ / 2 + (cy - cam_y_) * zoom_; }
    [[nodiscard]] float cxf(float mx) const { return (mx - vx_ - vw_ / 2) / zoom_ + cam_x_; }
    [[nodiscard]] float cyf(float my) const { return (my - vy_ - vh_ / 2) / zoom_ + cam_y_; }
    [[nodiscard]] Cell cell(int x, int y) const { return Cell(d_.cells[idx(x, y)]); }
};

// ---------------------------------------------------------------- start
// [U-775] Use actual editable cells throughout. A base, a camp or a road
// always wins over scenery, and each bank has an exact team mirror.
void MapMaker::landscape(int lanes) {
    const bool frost = lanes == 2, coast = lanes == 1;
    d_.name = coast ? tr("Tidal pass") : frost ? tr("Frostwater") : tr("River grove");
    d_.team_size = coast ? 2 : frost ? 3 : 5;
    d_.camps = coast ? std::vector<CellPt>{{134, 300}} : std::vector<CellPt>{{124, 234}, {277, 387}};
    if (!coast) d_.buff_camps = {{172, 283}, {228, 339}};
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N / 2; ++x) {
            const int a = std::min(x, N - 1 - y), b = std::max(x, N - 1 - y);
            const double diagonal = std::abs(a - b) * 0.707107;
            const double road = std::min(lanes == 2 ? 1000. : diagonal, coast ? 1000. : std::min(std::abs(double(a - 62)), std::abs(double(b - 449))));
            const double base = std::min(std::hypot(a - 40., b - 40.), std::hypot(a - 471., b - 471.));
            const double river = std::abs(x - y + 13 * std::sin((x + y - 511) * 0.037)) * 0.707107;
            const double ripple = std::sin(0.17 * x + 0.11 * y) + std::cos(y * 0.23) + std::cos((x - y) * 0.096);
            const double trees = std::sin(x * 0.053) + std::cos(y * 0.065) + 0.6 * std::sin((x + y) * 0.107) + ripple * 0.16;
            const double shore = diagonal + 11 * std::sin(0.04 * (x - y)) + ripple;
            auto near = [&](const std::vector<CellPt>& sites) {
                for (auto [u, v] : sites)
                    if (std::min(std::hypot(x - u, y - v), std::hypot(x + u - 511, y + v - 511)) < 18) return true;
                return false;
            };
            Cell c;
            if (base < 53) ground(c, base < 43 && base > 35 ? Surface::StoneRoad : Surface::Stone);
            else if (road < 13) ground(c, river < 25 ? Surface::Wood : road < 10 ? Surface::StoneRoad : Surface::Dryland);
            else if (near(d_.camps) || near(d_.buff_camps)) ground(c, Surface::ForestPath);
            else if (coast && shore > 101) ground(c, Surface::DeepWater);
            else if (coast && shore > 80) ground(c, Surface::Water);
            else if (river < 14 + ripple) ground(c, Surface::Water);
            else if (river < 21 + ripple || (coast && shore > 62)) ground(c, Surface::Sand);
            else {
                ground(c, frost ? Surface::Glacier : coast ? Surface::Sand : trees < -1.3 ? Surface::Dryland : Surface::Land);
                if (road > 24 && trees > 0.95) {
                    if (frost) c.set_wall(Wall::Ice);
                    else c.set_tree(Tree::Alive);
                    c.set_vision_fog(SenseBlock::Full), c.set_skill_fog(SenseBlock::Full);
                } else if (trees > 0.58 && road > 16) {
                    c.set_bush(Bush::Alive);
                    c.set_vision_fog(SenseBlock::Brush);
                }
            }
            d_.cells[idx(x, y)] = d_.cells[idx(N - 1 - x, N - 1 - y)] = c.raw();
        }
}

// [U-775] Opening, dropping and creating a map must all clear the same
// state, including stale lane indices and the previous map's rules.
void MapMaker::reset_editor() {
    fit_structs(d_);
    undo_.clear(), redo_.clear();
    dirty_ = false, stroke_ = false, sizing_ = false, panning_ = false;
    place_ = drag_ = focus_kind_ = Obj::None;
    placements_ = false;
    view_turn_ = lane_ = overwrite_armed_ = 0;
    scroll_ = scroll_max_ = 0;
    level_ = 0;
    file_choice_ = {};
    shown_valid_ = false;
    last_setting_ = -1;
    rules_ui_.reset();
    win.ui.focus = win.ui.drag = win.ui.num_id = -1;
    tex_dirty_ = true, fitted_ = false;
    cam_x_ = cam_y_ = float(N) / 2;
    check_map();
    play_lo_ = checked_border_;
}

void MapMaker::choose_map(bool create, bool confirmed) {
    if (!confirmed && !makers::confirm_switch(win, picker_, dirty_, [this, create] { choose_map(create, true); })) return;
    if (create) {
        open_picker(tr("New map"), {{tr("River grove"), "3", tr("5v5 · Three lanes, woodland camps and bridges")},
                                    {tr("Frostwater"), "2", tr("3v3 · Two lanes, ice walls and river crossings")},
                                    {tr("Tidal pass"), "1", tr("2v2 · One lane with beaches and deep water")},
                                    {tr("Three lanes"), "-3", tr("Empty land, ready to paint")},
                                    {tr("Two lanes"), "-2", tr("Empty land, ready to paint")},
                                    {tr("One lane"), "-1", tr("Empty land, ready to paint")}},
                    [this](const std::string& v) { const int n = std::atoi(v.c_str()); new_map(std::abs(n), n > 0); });
        return;
    }
    std::vector<Pick> items;
    for (const MapDef& m : maps()) items.push_back({std::string(m.name), std::string(m.id), std::format("{}{}", is_builtin_map_id(m.id) ? tr("built in") + " - " : "", tr(m.desc))});
    open_picker(tr("Open a map (you can change it and save it as new)"), std::move(items), [this](const std::string& v) { open_map(v); });
}

void MapMaker::new_map(int lanes, bool terrain) {
    MapDoc d;
    d.cells.assign(std::size_t(N) * N, Cell().raw());
    d.name = tr("New map"), d.id = "new_map";
    d.desc = "";
    d.exact_terrain = true;
    const CellPt from{62, 449}, to{449, 62};
    auto lane_via = [&](CellPt via) {
        std::vector<CellPt> l{from};
        if (via != kNoCell) l.push_back(via);
        l.push_back(to);
        return l;
    };
    if (lanes == 1) d.lanes = {lane_via(kNoCell)};
    else if (lanes == 2) d.lanes = {lane_via({62, 62}), lane_via({449, 449})};
    else d.lanes = {lane_via({62, 62}), lane_via(kNoCell), lane_via({449, 449})};
    d.lane_structs.assign(d.lanes.size(), LaneStructs{kNoCell, kNoCell, kNoCell, kNoCell});
    d_ = std::move(d);
    for (int i = 0; i < int(d_.lanes.size()); ++i) auto_structures(i);
    d_.nexus_turrets = {{60, 458}, {53, 451}};
    if (terrain) landscape(lanes);
    file_id_.clear();
    from_builtin_ = false;
    status_.clear();
    reset_editor();
}

void MapMaker::open_map(const std::string& value) {
    for (const MapDef& m : maps())
        if (m.id == value) {
            d_ = doc_of(m);
            from_builtin_ = is_builtin_map_id(m.id);
            std::error_code ec;
            file_id_ = fs::exists(fs::path("custom_maps") / (d_.id + ".emap"), ec) || from_builtin_ ? d_.id : "";
            reset_editor();
            status_ = trf("opened {}", d_.name);
            return;
        }
}

bool MapMaker::init(const std::string& open) {
    if (!win.embedded() && !win.open("Elemental MOBA - Map maker", 1600, 900)) return false;
    load_custom_maps();
    px_.resize(std::size_t(N) * N);
    tex_ = SDL_CreateTexture(win.ren(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, N, N);
    if (!tex_) return false;
    SDL_SetTextureScaleMode(tex_, SDL_SCALEMODE_NEAREST);
    new_map(3, true);
    if (!open.empty()) open_map(open);
    return true;
}

// ---------------------------------------------------------------- painting
void MapMaker::paint_op(Cell& c) {
    switch (layer_) {
        case Layer::Preset: kPresets[std::size_t(preset_)].apply(c); break;
        case Layer::Surface: c.set_surface(Surface(value_)); break;
        case Layer::Elevation: c.set_elevation(value_); break;
        case Layer::Walk: c.set_walk(Walk(value_)); break;
        case Layer::Wall: c.set_wall(Wall(value_)); break;
        case Layer::Tree: c.set_tree(Tree(value_)); break;
        case Layer::Bush: c.set_bush(Bush(value_)); break;
        case Layer::VisionFog: c.set_vision_fog(SenseBlock(value_)); break;
        case Layer::SoundFog: c.set_sound_fog(SenseBlock(value_)); break;
        case Layer::SkillFog: c.set_skill_fog(SenseBlock(value_)); break;
        case Layer::SeismicFog: c.set_seismic_fog(SenseBlock(value_)); break;
        case Layer::HeatFog: c.set_heat_fog(SenseBlock(value_)); break;
        default: break;
    }
}

int MapMaker::value_of(Cell c) const {
    switch (layer_) {
        case Layer::Surface: return int(c.surface());
        case Layer::Preset:  // Stop a fill at a wall, tree or change in walkability.
            return int(c.surface()) | int(c.walk()) << 4 | int(c.wall()) << 6 | int(c.tree()) << 8 | int(c.bush()) << 10;
        case Layer::Elevation: return c.elevation();
        case Layer::Walk: return int(c.walk());
        case Layer::Wall: return int(c.wall());
        case Layer::Tree: return int(c.tree());
        case Layer::Bush: return int(c.bush());
        case Layer::VisionFog: return int(c.vision_fog());
        case Layer::SoundFog: return int(c.sound_fog());
        case Layer::SkillFog: return int(c.skill_fog());
        case Layer::SeismicFog: return int(c.seismic_fog());
        case Layer::HeatFog: return int(c.heat_fog());
        default: return 0;
    }
}

Cell MapMaker::border_cell() {  // [U-577]
    Cell c;
    c.set_surface(Surface::DeepWater);
    c.set_walk(Walk::Blocked);
    return c;
}
int MapMaker::play_lo() const {  // [U-577] how many rings of border cells surround the map
    const std::uint32_t b = border_cell().raw();
    for (int k = 0; k < N / 2; ++k)
        for (int i = k; i < N - k; ++i)
            if (d_.cells[idx(i, k)] != b || d_.cells[idx(i, N - 1 - k)] != b || d_.cells[idx(k, i)] != b || d_.cells[idx(N - 1 - k, i)] != b) return k;
    return 0;  // [U-775] An all-water map must still be paintable.
}
// [U-775] Rotation and resizing must cover every editable placement.
void transform_positions(MapDoc& d, auto update) {
    for (CellPt* p : {&d.base, &d.fountain, &d.nexus, &d.pole, &d.portal, &d.spirit_island, &d.away.nexus}) update(*p);
    for (CellPt& p : d.away.nexus_turrets) update(p);
    for (auto& lane : d.lanes)
        for (CellPt& p : lane) update(p);
    for (auto* rows : {&d.lane_structs, &d.away.lane_structs})
        for (LaneStructs& l : *rows)
            for (CellPt* p : {&l.t1, &l.t2, &l.t3, &l.inhib}) update(*p);
    for (const Obj k : kListObjs)
        for (CellPt& p : *list_of(d, k)) update(p);
    for (ObjSlotAt& o : d.objective_slots) update(o.cell);  // [U-718]
    for (auto& [p, name] : d.epics) update(p);
    for (MapDoc::Spot& sp : d.spots) update(sp.cell);
    for (auto& [p, model] : d.decor) update(p);
    for (auto& sp : d.smite_spots) update(sp.cell);
    for (auto& [p, kind] : d.props) update(p);
    for (auto& p : d.smite_sites) update(p);
    for (auto& p : d.teleporters) update(p);
    for (auto& obj : d.rules.mode.objects) update(obj.cell);
}

void MapMaker::set_play_size(int size) {
    size = std::clamp(size, 64, N) & ~1;  // even: the square stays in the middle and the two sides stay mirrored
    const int lo = (N - size) / 2, hi = lo + size;
    // Always resample the original at the start of this slider gesture.
    // Repeatedly resampling the last preview would erase small features.
    const int old_size = N - 2 * resize_from_;
    d_ = undo_.back().doc;
    const bool scale = scale_layout_ && old_size > 0;
    auto convert = [](int v, int from, int to) {
        const int half = v < N / 2 ? v : N - 1 - v;
        const int offset = std::clamp(half - (N - from) / 2, 0, from / 2 - 1);
        const int mapped = (N - to) / 2 + (2 * offset + 1) * to / (2 * from);
        return v < N / 2 ? mapped : N - 1 - mapped;
    };
    if (scale) transform_positions(d_, [&](CellPt& p) {
        if (p != kNoCell) p = {convert(p.first, old_size, size), convert(p.second, old_size, size)};
    });
    const std::uint32_t b = border_cell().raw();
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            std::uint32_t& c = d_.cells[idx(x, y)];
            if (x < lo || x >= hi || y < lo || y >= hi) c = b;
            else if (scale) c = undo_.back().doc.cells[idx(convert(x, size, old_size), convert(y, size, old_size))];
            else if (x < resize_from_ || y < resize_from_ || x >= N - resize_from_ || y >= N - resize_from_) c = Cell().raw();  // newly opened ground: plain land
        }
    play_lo_ = lo;
    tex_dirty_ = true;
    check_map();
}

void MapMaker::paint_cell(int x, int y) {
    if (!Grid::in_bounds(x, y)) return;
    if (x < play_lo_ || y < play_lo_ || x >= N - play_lo_ || y >= N - play_lo_) return;  // [U-577] outside the playable square
    if (tool_ == Tool::Scatter) {  // the same cells every time: dragging twice does not fill it up
        const std::uint32_t h = (std::uint32_t(x) * 73856093u) ^ (std::uint32_t(y) * 19349663u);
        if ((h ^ (h >> 13)) % 100 >= std::uint32_t(scatter_)) return;
    }
    Cell c = cell(x, y);
    paint_op(c);
    d_.cells[idx(x, y)] = c.raw();
    static thread_local std::vector<CellPt> images;
    sym_images(x, y, images);
    for (const auto& [ix, iy] : images)
        if (ix >= play_lo_ && iy >= play_lo_ && ix < N - play_lo_ && iy < N - play_lo_) {
            // [U-775] Mirroring a single layer must leave all other layers intact.
            Cell other = cell(ix, iy);
            paint_op(other);
            d_.cells[idx(ix, iy)] = other.raw();
        }
}

// [U-528] where else a painted cell appears. Turning and free axes round to whole cells.
void MapMaker::sym_images(int x, int y, std::vector<CellPt>& out) const {
    out.clear();
    if (sym_mode_ == 0) return;
    if (sym_mode_ == 1) {  // the mirror of the two teams always has the map's own centre
        out.push_back({N - 1 - x, N - 1 - y});
        return;
    }
    const int cx2 = sym_cx2_, cy2 = sym_cy2_;
    const int dx2 = 2 * x - cx2, dy2 = 2 * y - cy2;  // from the centre, in half cells
    auto at = [&](int ax2, int ay2) { out.push_back({int(std::floor(double(ax2 + cx2) / 2)), int(std::floor(double(ay2 + cy2) / 2))}); };
    switch (sym_mode_) {
        case 2: at(-dx2, dy2); break;                                     // left - right
        case 3: at(dx2, -dy2); break;                                     // top - bottom
        case 4: at(dy2, dx2); break;                                      // diagonal \.
        case 5: at(-dy2, -dx2); break;                                    // diagonal /
        case 6: at(-dx2, dy2), at(dx2, -dy2), at(-dx2, -dy2); break;      // four corners
        case 7: at(dy2, dx2), at(-dy2, -dx2), at(-dx2, -dy2); break;      // both diagonals
        case 8: at(-dy2, dx2), at(-dx2, -dy2), at(dy2, -dx2); break;      // four turns of 90 degrees
        case 9:                                                           // all eight
            at(-dx2, dy2), at(dx2, -dy2), at(-dx2, -dy2), at(dy2, dx2), at(-dy2, -dx2), at(-dy2, dx2), at(dy2, -dx2);
            break;
        case 10: {  // a free axis through the centre, at any angle
            const double a = double(sym_angle_) * 3.14159265358979 / 180, c = std::cos(2 * a), sn = std::sin(2 * a);
            at(int(std::lround(double(dx2) * c + double(dy2) * sn)), int(std::lround(double(dx2) * sn - double(dy2) * c)));
            break;
        }
        case 11:  // any number of turning copies
            for (int k = 1; k < sym_copies_; ++k) {
                const double a = 2 * 3.14159265358979 * double(k) / double(sym_copies_), c = std::cos(a), sn = std::sin(a);
                at(int(std::lround(double(dx2) * c - double(dy2) * sn)), int(std::lround(double(dx2) * sn + double(dy2) * c)));
            }
            break;
        default: break;
    }
}

void MapMaker::draw_sym_axes() {
    SDL_Renderer* r = win.ren();
    const float cx = sym_mode_ <= 1 ? float(N) / 2 : float(sym_cx2_ + 1) / 2, cy = sym_mode_ <= 1 ? float(N) / 2 : float(sym_cy2_ + 1) / 2;
    auto axis = [&](double deg) {
        const float dx = float(std::cos(deg * 3.14159265358979 / 180)) * N * 2, dy = float(std::sin(deg * 3.14159265358979 / 180)) * N * 2;
        line(r, sxf(cx - dx), syf(cy - dy), sxf(cx + dx), syf(cy + dy), {255, 255, 255, 90});
    };
    switch (sym_mode_) {
        case 1: axis(135); break;
        case 2: axis(90); break;
        case 3: axis(0); break;
        case 4: axis(45); break;
        case 5: axis(135); break;
        case 6: axis(0), axis(90); break;
        case 7: axis(45), axis(135); break;
        case 9: axis(0), axis(90), axis(45), axis(135); break;
        case 10: axis(sym_angle_); break;
        default: break;
    }
    if (sym_mode_ >= 2) circle(r, sxf(cx), syf(cy), 6, {255, 230, 120, 230}, 16);
}

void MapMaker::rotate_doc(MapDoc& d, int quarters) {
    quarters = ((quarters % 4) + 4) % 4;
    if (!quarters) return;
    auto turn = [&](CellPt& p) {
        if (p.first < 0) return;
        for (int i = 0; i < quarters; ++i) p = {N - 1 - p.second, p.first};
    };
    transform_positions(d, turn);
    if (d.cells.empty()) return;
    std::vector<std::uint32_t> out(d.cells.size());
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            int nx = x, ny = y;
            for (int i = 0; i < quarters; ++i) {
                const int t = N - 1 - ny;
                ny = nx, nx = t;
            }
            out[std::size_t(ny) * N + std::size_t(nx)] = d.cells[std::size_t(y) * N + std::size_t(x)];
        }
    d.cells = std::move(out);
}

void MapMaker::turn_view(int quarters) {
    rotate_doc(d_, quarters);
    const float old_x = cam_x_;
    cam_x_ = quarters > 0 ? N - cam_y_ : cam_y_;
    cam_y_ = quarters > 0 ? old_x : N - old_x;
    if (level_ == 0) shown_valid_ = false;
    view_turn_ = ((view_turn_ + quarters) % 4 + 4) % 4;
    tex_dirty_ = true;
    check_map();
}

// [U-775] The clipboard holds every terrain layer, including the fog
// channels. Nothing on the clipboard refers back to the source map.
void MapMaker::copy_area(int x, int y) {
    const int left = std::min(x, sx_), top = std::min(y, sy_);
    stamp_w_ = std::abs(x - sx_) + 1, stamp_h_ = std::abs(y - sy_) + 1;
    stamp_.clear();
    for (int j = 0; j < stamp_h_; ++j)
        for (int i = 0; i < stamp_w_; ++i) stamp_.push_back(d_.cells[idx(left + i, top + j)]);
    tool_ = Tool::Stamp;
}

void MapMaker::rotate_stamp() {
    auto original = stamp_;
    for (int y = 0; y < stamp_h_; ++y)
        for (int x = 0; x < stamp_w_; ++x)
            stamp_[std::size_t(x * stamp_h_ + stamp_h_ - 1 - y)] = original[std::size_t(y * stamp_w_ + x)];
    std::swap(stamp_w_, stamp_h_);
}

void MapMaker::paste_area(int cx, int cy) {
    push_undo();
    std::vector<CellPt> copies;
    auto put = [&](int x, int y, std::uint32_t raw) {
        if (x >= play_lo_ && y >= play_lo_ && x < N - play_lo_ && y < N - play_lo_) d_.cells[idx(x, y)] = raw;
    };
    for (int j = 0; j < stamp_h_; ++j)
        for (int i = 0; i < stamp_w_; ++i) {
            const int x = cx + i - stamp_w_ / 2, y = cy + j - stamp_h_ / 2;
            const auto raw = stamp_[std::size_t(j * stamp_w_ + i)];
            put(x, y, raw);
            sym_images(x, y, copies);
            for (const auto& [ix, iy] : copies) put(ix, iy, raw);
        }
    tex_dirty_ = true;
    check_map();
}

void MapMaker::brush(int x, int y) {
    const int r = size_ / 2;
    for (int yy = y - r; yy <= y + (size_ - 1) / 2; ++yy)
        for (int xx = x - r; xx <= x + (size_ - 1) / 2; ++xx) {
            const int dx = 2 * (xx - x) + (size_ % 2 == 0), dy = 2 * (yy - y) + (size_ % 2 == 0);
            if (round_ && size_ > 2 && dx * dx + dy * dy > size_ * size_) continue;
            paint_cell(xx, yy);
        }
    tex_dirty_ = true;
}

void MapMaker::rect_op(int x0, int y0, int x1, int y1) {
    for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y)
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) paint_cell(x, y);
    tex_dirty_ = true;
}

void MapMaker::line_op(int x0, int y0, int x1, int y1) {
    const int n = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
    for (int i = 0; i <= n; ++i) brush(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n);
}

void MapMaker::fill_op(int x, int y) {
    if (!Grid::in_bounds(x, y)) return;
    const int was = value_of(cell(x, y));
    std::vector<std::uint8_t> seen(std::size_t(N) * N, 0);
    std::vector<std::pair<int, int>> st{{x, y}};
    seen[idx(x, y)] = 1;
    while (!st.empty()) {
        const auto [cx, cy] = st.back();
        st.pop_back();
        for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const int nx = cx + dx, ny = cy + dy;
            if (nx < play_lo_ || ny < play_lo_ || nx >= N - play_lo_ || ny >= N - play_lo_ || seen[idx(nx, ny)] || value_of(cell(nx, ny)) != was) continue;
            seen[idx(nx, ny)] = 1;
            st.push_back({nx, ny});
        }
    }
    const Tool keep = tool_;
    tool_ = Tool::Fill;
    for (int yy = 0; yy < N; ++yy)
        for (int xx = 0; xx < N; ++xx)
            if (seen[idx(xx, yy)]) paint_cell(xx, yy);
    tool_ = keep;
    tex_dirty_ = true;
}

// [U-775] One snapshot per operation. Keep the saved file identity across
// history traversal, even when a view rotation intervenes.
void MapMaker::push_undo() {
    remember(d_);
}

void MapMaker::remember(MapDoc before) {
    undo_.push_back({std::move(before), view_turn_});
    if (undo_.size() > 30) undo_.erase(undo_.begin());
    redo_.clear();
    dirty_ = true;
    status_.clear();
    last_setting_ = -1;
}

void MapMaker::history(bool redo) {
    auto& from = redo ? redo_ : undo_;
    auto& to = redo ? undo_ : redo_;
    if (from.empty() || stroke_ || drag_ != Obj::None || sizing_) return;
    to.push_back({std::move(d_), view_turn_});
    d_ = std::move(from.back().doc);
    rotate_doc(d_, view_turn_ - from.back().turn);
    from.pop_back();
    d_.id = to.back().doc.id;
    tex_dirty_ = dirty_ = true;
    lane_ = std::clamp(lane_, 0, std::max(0, int(d_.lanes.size()) - 1));
    rules_ui_.reset();
    shown_valid_ = false;
    win.ui.focus = win.ui.num_id = win.ui.drag = -1;
    last_setting_ = -1;
    focus_kind_ = Obj::None;
    status_ = redo ? tr("Redo") : tr("Undo");
    check_map();
}

void MapMaker::hotkey(const SDL_KeyboardEvent& key) {
    if (inspection_ || inspect_requested_) return;
    if (picker_.active() || saving_ || stroke_ || drag_ != Obj::None || win.ui.focus >= 0) return;
    if (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
        if (key.key == SDLK_Z) history((key.mod & SDL_KMOD_SHIFT) != 0);
        if (key.key == SDLK_Y) history(true);
        if (tab_ == 0 && key.key == SDLK_C) tool_ = Tool::Copy;
        if (tab_ == 0 && key.key == SDLK_V && !stamp_.empty()) tool_ = Tool::Stamp;
        return;
    }
    if (key.key == SDLK_V && !key.repeat && !sizing_ && !file_choice_) inspect_requested_ = true;
    if (key.key == SDLK_HOME) fitted_ = false;
    if (tab_ != 0) return;
    if (key.key == SDLK_LEFTBRACKET) size_ = std::max(1, size_ - 1);
    if (key.key == SDLK_RIGHTBRACKET) size_ = std::min(80, size_ + 1);
    if (key.repeat) return;
    if (key.key == SDLK_ESCAPE) tool_ = Tool::Brush;
    if (key.key == SDLK_R && tool_ == Tool::Stamp) rotate_stamp();
    if (key.key == SDLK_G) grid_lines_ = !grid_lines_;
    if (key.key >= SDLK_1 && key.key <= SDLK_6) tool_ = Tool(key.key - SDLK_1);
}

void MapMaker::rebuild_texture() {
    const bool fog_layer = layer_ >= Layer::VisionFog && layer_ < Layer::Count;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const Cell c = cell(x, y);
            Rgba col = kSurfaceCol[std::min<std::size_t>(std::size_t(c.surface()), std::size(kSurfaceCol) - 1)];
            const int shade = (c.elevation()) * 14;
            auto add = [](std::uint8_t v, int d) { return std::uint8_t(std::clamp(int(v) + d, 0, 255)); };
            col = {add(col.r, shade), add(col.g, shade), add(col.b, shade), 255};
            if (c.bush() == Bush::Alive) col = mixc(col, {60, 160, 60, 255}, 70);
            if (c.tree() == Tree::Alive) col = {24, 78, 36, 255};
            if (c.tree() == Tree::Burned || c.bush() == Bush::Burned) col = {50, 42, 36, 255};
            if (c.wall() == Wall::Stone) col = {92, 84, 76, 255};
            if (c.wall() == Wall::Ice) col = {190, 230, 250, 255};
            if (c.wall() == Wall::Metal) col = {170, 176, 190, 255};
            // [U-775] Relief separates the walkable paths from cliffs,
            // canopies and walls even when both use a similar colour.
            if (layer_ == Layer::Preset || layer_ == Layer::Surface) {
                const auto relief = [](Cell v) { return v.elevation() + 2 * (v.tree() == Tree::Alive || v.wall() != Wall::None); };
                const int edge = relief(cell(std::min(x + 1, N - 1), std::min(y + 1, N - 1))) - relief(cell(std::max(x - 1, 0), std::max(y - 1, 0)));
                const unsigned grain = unsigned(x) * 73856093u ^ unsigned(y) * 19349663u;
                const int light = std::clamp(edge * 14, -32, 32) + int((grain ^ (grain >> 9)) % 13) - 6;
                col = {add(col.r, light), add(col.g, light), add(col.b, light)};
            }
            if (layer_ == Layer::Walk) {
                const Walk w = c.walk();
                col = mixc(col, w == Walk::Walk ? Rgba{0, 200, 0, 255} : w == Walk::Blocked ? Rgba{220, 0, 0, 255} : w == Walk::FlyOnly ? Rgba{0, 120, 255, 255} : Rgba{240, 200, 0, 255}, 40);
            }
            if (layer_ == Layer::Elevation) {
                const int e = c.elevation();
                col = mixc(col, e < 0 ? Rgba{0, 60, 200, 255} : Rgba{std::uint8_t(40 + e * 35), std::uint8_t(40 + e * 35), std::uint8_t(40 + e * 35), 255}, 60);
            }
            if (fog_layer) {
                const int v = value_of(c);
                if (v) col = mixc(col, v == 1 ? Rgba{240, 220, 60, 255} : v == 2 ? Rgba{230, 40, 40, 255} : Rgba{60, 230, 60, 255}, 60);
            }
            px_[idx(x, y)] = std::uint32_t(col.r) | std::uint32_t(col.g) << 8 | std::uint32_t(col.b) << 16 | 0xff000000u;
        }
    SDL_UpdateTexture(tex_, nullptr, px_.data(), N * 4);
    tex_dirty_ = false;
}

// ---------------------------------------------------------------- objects
bool MapMaker::object_at(float mx, float my, Obj& kind, int& i, int& j) {
    const float r = std::max(8.f, 0.75f * zoom_);
    auto near = [&](CellPt c) { return c != kNoCell && std::hypot(sxf(float(c.first) + 0.5f) - mx, syf(float(c.second) + 0.5f) - my) <= r; };
    if (tab_ == 2 && d_.lanes.empty()) return false;
    if (tab_ == 2 && lane_ < int(d_.lanes.size())) {
        const LaneStructs& s = d_.lane_structs[std::size_t(lane_)];
        if (near(s.t1)) return kind = Obj::T1, i = lane_, true;
        if (near(s.t2)) return kind = Obj::T2, i = lane_, true;
        if (near(s.t3)) return kind = Obj::T3, i = lane_, true;
        if (near(s.inhib)) return kind = Obj::Inhib, i = lane_, true;
        const auto& l = d_.lanes[std::size_t(lane_)];
        for (int k = 0; k < int(l.size()); ++k)
            if (near(l[std::size_t(k)])) return kind = Obj::Waypoint, i = lane_, j = k, true;
        return false;
    }
    if (tab_ == 1 && placements_) {
        float best = r;
        kind = Obj::None;
        each_placement(d_, [&](Obj k, int n, CellPt p, std::string_view, bool) {
            const float distance = std::hypot(sxf(p.first + .5f) - mx, syf(p.second + .5f) - my);
            if (distance > best || (distance == best && kind != Obj::None && (k != focus_kind_ || n != focus_i_))) return;
            best = distance, kind = k, i = n;
        });
        return kind != Obj::None;
    }
    if (near(d_.base)) return kind = Obj::Base, true;
    if (near(d_.fountain)) return kind = Obj::Fountain, true;
    if (near(d_.nexus)) return kind = Obj::Nexus, true;
    if (near(d_.pole)) return kind = Obj::Pole, true;
    if (near(d_.portal)) return kind = Obj::Portal, true;
    if (near(d_.spirit_island)) return kind = Obj::SpiritIsland, true;
    for (const Obj k : kListObjs) {
        const std::vector<CellPt>& v = *list_of(d_, k);
        for (int n = 0; n < int(v.size()); ++n)
            if (near(v[std::size_t(n)])) return kind = k, i = n, true;
    }
    for (int n = 0; n < int(d_.rules.mode.objects.size()); ++n)
        if (near(d_.rules.mode.objects[std::size_t(n)].cell)) return kind = Obj::Mode, i = n, true;
    for (int n = 0; n < int(d_.objective_slots.size()); ++n)
        if (near(d_.objective_slots[std::size_t(n)].cell)) return kind = Obj::Objective, i = n, true;  // [U-718]
    for (int n = 0; n < int(d_.epics.size()); ++n)
        if (near(d_.epics[std::size_t(n)].first)) return kind = Obj::Epic, i = n, true;
    for (int n = 0; n < int(d_.spots.size()); ++n)
        if (near(d_.spots[std::size_t(n)].cell)) return kind = Obj::Spot, i = n, true;
    return false;
}

void MapMaker::move_object(Obj kind, int i, int j, CellPt to) {
    switch (kind) {
        case Obj::Temple: d_.decor[i].first = to; break;
        case Obj::SmiteSpot: d_.smite_spots[i].cell = to; break;
        case Obj::Prop: d_.props[i].first = to; break;
        case Obj::Site: d_.smite_sites[i] = to; break;
        case Obj::Teleporter: d_.teleporters[i] = to; break;
        case Obj::Base: d_.base = to; break;
        case Obj::Fountain: d_.fountain = to; break;
        case Obj::Nexus: d_.nexus = to; break;
        case Obj::Pole: d_.pole = to; break;
        case Obj::Portal: d_.portal = to; break;
        case Obj::SpiritIsland: d_.spirit_island = to; break;
        case Obj::Mode: d_.rules.mode.objects[std::size_t(i)].cell = to; break;
        case Obj::Objective: d_.objective_slots[std::size_t(i)].cell = to; break;  // [U-718]
        case Obj::Epic: d_.epics[std::size_t(i)].first = to; break;
        case Obj::Spot: d_.spots[std::size_t(i)].cell = to; break;
        case Obj::Waypoint: d_.lanes[std::size_t(i)][std::size_t(j)] = to; break;
        case Obj::T1: d_.lane_structs[std::size_t(i)].t1 = to; break;
        case Obj::T2: d_.lane_structs[std::size_t(i)].t2 = to; break;
        case Obj::T3: d_.lane_structs[std::size_t(i)].t3 = to; break;
        case Obj::Inhib: d_.lane_structs[std::size_t(i)].inhib = to; break;
        default:
            if (auto* l = list_of(d_, kind)) (*l)[std::size_t(i)] = to;
            break;
    }
    dirty_ = true;
}

void MapMaker::remove_object(Obj kind, int i, int j) {
    push_undo();
    focus_kind_ = Obj::None;
    auto del = [&](auto& v) { v.erase(v.begin() + i); };
    switch (kind) {
        case Obj::Temple: del(d_.decor); break;
        case Obj::SmiteSpot: del(d_.smite_spots); break;
        case Obj::Prop: del(d_.props); break;
        case Obj::Site: del(d_.smite_sites); break;
        case Obj::Teleporter: del(d_.teleporters); break;
        case Obj::Pole: d_.pole = kNoCell; break;
        case Obj::Portal: d_.portal = kNoCell; break;
        case Obj::SpiritIsland: d_.spirit_island = kNoCell; break;
        case Obj::Mode:
            d_.rules.mode.objects.erase(d_.rules.mode.objects.begin() + i);
            rules_ui_.reset();
            break;
        case Obj::Objective: d_.objective_slots.erase(d_.objective_slots.begin() + i); break;  // [U-718]
        case Obj::Epic: d_.epics.erase(d_.epics.begin() + i); break;
        case Obj::Spot: d_.spots.erase(d_.spots.begin() + i); break;
        case Obj::Waypoint:
            if (d_.lanes[std::size_t(i)].size() > 2) d_.lanes[std::size_t(i)].erase(d_.lanes[std::size_t(i)].begin() + j);
            else status_ = tr("a lane needs at least two points");
            break;
        case Obj::T3: d_.lane_structs[std::size_t(i)].t3 = kNoCell; break;
        default:
            if (auto* l = list_of(d_, kind)) del(*l);
            else status_ = tr("this one is required: drag it instead");
            break;
    }
    check_map();
}

void MapMaker::place_object(CellPt at) {
    const auto* list = list_of(d_, place_);
    if (placement_count(d_, place_) >= MapDoc::kPlacementLimit ||
        (place_ == Obj::Mode && d_.rules.mode.objects.size() >= 256) || (list && list->size() >= list_cap(place_)) || (place_ == Obj::Epic && d_.epics.size() >= 32) || (place_ == Obj::Spot && d_.spots.size() >= 256)) {
        status_ = tr("The map file cannot hold more of this object.");
        return;
    }
    push_undo();
    switch (place_) {
        case Obj::Temple: d_.decor.emplace_back(at, MapDoc::kTempleModel); break;
        case Obj::SmiteSpot: d_.smite_spots.push_back({at, smite_name_, smite_mirrored_}); break;
        case Obj::Prop: d_.props.emplace_back(at, prop_kind_); break;
        case Obj::Site: d_.smite_sites.push_back(at); break;
        case Obj::Teleporter: d_.teleporters.push_back(at); break;
        case Obj::Base: d_.base = at; break;
        case Obj::Fountain: d_.fountain = at; break;
        case Obj::Nexus: d_.nexus = at; break;
        case Obj::Pole: d_.pole = at; break;
        case Obj::Portal: d_.portal = at; break;
        case Obj::SpiritIsland: d_.spirit_island = at; break;
        case Obj::Mode: d_.rules.mode.objects.push_back({place_mode_, at, mode_mirrored_, mode_name_}); break;
        case Obj::Objective:  // [U-718] one place per slot: placing it again moves it
            std::erase_if(d_.objective_slots, [&](const ObjSlotAt& o) { return o.slot == place_slot_; });
            d_.objective_slots.push_back({place_slot_, at});
            break;
        case Obj::Epic: d_.epics.push_back({at, place_monster_}); break;
        case Obj::Spot: d_.spots.push_back({at, place_monster_, place_mirrored_}); break;
        default:
            if (auto* l = list_of(d_, place_))
                if (l->size() < list_cap(place_)) l->push_back(at);
            break;
    }
    if (placements_) focus_kind_ = place_, focus_i_ = int(placement_count(d_, place_)) - 1;
    // one of a kind: done; lists stay ready for the next click
    if (place_ <= Obj::SpiritIsland) place_ = Obj::None;
    check_map();
}

// [U-518] turrets along the Fire half of a lane: from the base out (tier 3, tier 2, tier 1) + the inhibitor closest to the base
void MapMaker::auto_structures(int lane) {
    const auto& l = d_.lanes[std::size_t(lane)];
    std::vector<double> len{0};
    for (std::size_t i = 1; i < l.size(); ++i) len.push_back(len.back() + std::hypot(double(l[i].first - l[i - 1].first), double(l[i].second - l[i - 1].second)));
    auto at = [&](double f) {
        const double want = len.back() * f;
        for (std::size_t i = 1; i < l.size(); ++i)
            if (want <= len[i]) {
                const double t = (want - len[i - 1]) / std::max(1.0, len[i] - len[i - 1]);
                return CellPt{int(l[i - 1].first + (l[i].first - l[i - 1].first) * t), int(l[i - 1].second + (l[i].second - l[i - 1].second) * t)};
            }
        return l.back();
    };
    d_.lane_structs[std::size_t(lane)] = {at(0.36), at(0.24), at(0.13), at(0.05)};
    // Adding a lane to an asymmetric draft needs one new Earth row.
    // Recalculating an existing Fire row keeps hand-placed Earth towers intact.
    if (!d_.away.lane_structs.empty() && d_.away.lane_structs.size() == std::size_t(lane))
        d_.away.lane_structs.push_back({at(0.64), at(0.76), at(0.87), at(0.95)});
    dirty_ = true;
}

// ---------------------------------------------------------------- is it playable?
void MapMaker::check_map() {
    problems_.clear();
    auto err = [&](std::string t, CellPt at = kNoCell) { problems_.push_back({true, std::move(t), at}); };
    auto warn = [&](std::string t, CellPt at = kNoCell) { problems_.push_back({false, std::move(t), at}); };
    auto open_cell = [&](CellPt c) {
        if (!Grid::in_bounds(c.first, c.second)) return false;
        const Cell k = cell(c.first, c.second);
        return k.walk() == Walk::Walk && k.wall() == Wall::None && k.tree() != Tree::Alive;
    };
    if (!open_cell(d_.fountain)) err(tr("The fountain stands on a cell nobody can walk on"), d_.fountain);
    if (!open_cell(d_.nexus)) warn(tr("The shrine stands on a blocked cell"), d_.nexus);
    if (d_.away.nexus != kNoCell && !open_cell(d_.away.nexus)) warn(tr("The shrine stands on a blocked cell"), d_.away.nexus);
    if (d_.lanes.empty()) err(tr("A map needs at least one lane"));
    // can a champion walk from my fountain to every waypoint and to the enemy fountain?
    std::vector<std::uint8_t> reached(std::size_t(N) * N, 0);
    if (open_cell(d_.fountain)) {
        std::vector<std::pair<int, int>> st{d_.fountain};
        reached[idx(d_.fountain.first, d_.fountain.second)] = 1;
        while (!st.empty()) {
            const auto [x, y] = st.back();
            st.pop_back();
            const Cell here = cell(x, y);
            for (auto [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const int nx = x + dx, ny = y + dy;
                if (!Grid::in_bounds(nx, ny) || reached[idx(nx, ny)]) continue;
                const Cell to = cell(nx, ny);
                if (to.walk() != Walk::Walk || to.wall() != Wall::None || to.tree() == Tree::Alive || std::abs(to.elevation() - here.elevation()) > 1) continue;
                reached[idx(nx, ny)] = 1;
                st.push_back({nx, ny});
            }
        }
        const CellPt other = mirror(d_.fountain);
        if (!reached[idx(other.first, other.second)]) err(tr("You cannot walk from one fountain to the other"), other);
    }
    const bool no_structures = std::ranges::all_of(d_.lane_structs, bare);  // [U-718] (no lane has any: the Arena-like maps)
    for (std::size_t i = 0; i < d_.lanes.size(); ++i) {
        for (const CellPt& p : d_.lanes[i])
            if (!Grid::in_bounds(p.first, p.second) || !reached[idx(p.first, p.second)]) {
                err(trf("Lane {}: a point cannot be reached on foot", i + 1), p);
                break;
            }
        const LaneStructs& s = d_.lane_structs[i];
        if (!no_structures && (s.t1 == kNoCell || s.t2 == kNoCell || s.inhib == kNoCell)) err(trf("Lane {}: it needs two turrets and an inhibitor", i + 1));
    }
    if (d_.lanes.size() > 1)
        for (std::size_t i = 0; i < d_.lanes.size(); ++i) {
            const auto& a = d_.lanes[i];
            const auto& b = d_.lanes[d_.lanes.size() - 1 - i];
            if (a.empty() || b.empty()) continue;
            if (a.front() != mirror(b.back()) && std::hypot(double(a.front().first - mirror(b.back()).first), double(a.front().second - mirror(b.back()).second)) > 40)
                warn(trf("Lane {}: it does not mirror its opposite lane: the sides are not equal", i + 1), a.front());
        }
    bool symmetric = true;
    for (int y = 0; y < N && symmetric; ++y)
        for (int x = 0; x < N; ++x)
            if (d_.cells[idx(x, y)] != d_.cells[idx(N - 1 - x, N - 1 - y)]) {
                symmetric = false;
                warn(tr("The terrain is not mirrored: the two sides are not equal"), {x, y});
                break;
            }
    if (d_.exact_terrain)  // (otherwise the game clears a pit or an island for them)
        for (const auto& [c, n] : d_.epics) if (!open_cell(c)) warn(trf("{} stands on a blocked cell", n), c);
    {  // [U-577] everything must stand inside the playable square
        const int lo = play_lo();
        checked_border_ = lo;
        auto outside = [&](CellPt c) { return c != kNoCell && (c.first < lo || c.second < lo || c.first >= N - lo || c.second >= N - lo); };
        bool out = false;
        transform_positions(d_, [&](CellPt c) { out |= outside(c); });
        if (out) warn(tr("Something stands outside the playable square of the map"));
    }
    int gates = 0;
    for (const auto& o : d_.rules.mode.objects) {
        if (o.kind == ModeObjKind::Gate) gates += o.mirrored ? 2 : 1;
        if (o.kind == ModeObjKind::Spawn && (o.name.size() != 1 || o.name.front() < '1' || o.name.front() > '8'))
            err(tr("Use a team number from 1 to 8."), o.cell);
    }
    if (gates % 2) warn(tr("Wind Gates need a matching exit."));
    if (d_.fountain != kNoCell && d_.nexus != kNoCell && std::hypot(double(d_.fountain.first - d_.nexus.first), double(d_.fountain.second - d_.nexus.second)) > 120)
        warn(tr("The fountain is far from the shrine"), d_.fountain);
}

// ---------------------------------------------------------------- files
void MapMaker::write_file(const std::string& id) {
    MapDoc to_save = d_;
    to_save.id = id;
    if (to_save.pack.empty()) to_save.pack = "map_" + id;
    rotate_doc(to_save, -view_turn_);  // [U-532] only "make it the default" changes the map's own orientation
    const std::string blob = doc_to_blob(to_save);
    MapDoc test;
    if (const std::string e = doc_from_blob(blob, test); !e.empty()) {
        status_ = trf("It cannot be saved: {}", tr(e));
        return;
    }
    std::error_code ec;
    fs::create_directories("custom_maps", ec);
    const fs::path file = fs::path("custom_maps") / (id + ".emap");
    {
        std::ofstream out(file.string() + ".tmp", std::ios::binary);
        out << blob;
        out.close();
        if (!out) {
            status_ = trf("could not write {}", file.string());
            return;
        }
    }
    fs::rename(file.string() + ".tmp", file, ec);
    if (ec) {
        status_ = trf("could not write {}", file.string());
        return;
    }
    file_id_ = d_.id = id;
    d_.pack = to_save.pack;
    if (level_ == 2) load_version_level();
    dirty_ = false;
    load_custom_maps();
    from_builtin_ = false;
    status_ = trf("saved custom_maps/{}.emap: choose it as the map when you play or host", id);
}

void MapMaker::save_new(const std::string& name) {
    const std::string old_name = d_.name;
    d_.name = name.empty() ? d_.name : name;
    std::string id = map_id_of(d_.name);
    while (id.ends_with('_')) id.pop_back();
    const std::string base = id;
    std::error_code ec;
    for (int n = 2; is_builtin_map_id(id) || fs::exists(fs::path("custom_maps") / (id + ".emap"), ec); ++n) {
        const std::string suffix = "_" + std::to_string(n);
        id = base.substr(0, 40 - suffix.size());
        while (id.ends_with('_')) id.pop_back();
        id += suffix;
    }
    const std::string old_id = file_id_;
    if (!ec) write_file(id);
    else status_ = ec.message();
    if (file_id_ == old_id) d_.name = old_name;
}

void MapMaker::overwrite() {
    if (file_id_.empty()) return save_new(d_.name);
    write_file(file_id_);
}

void MapMaker::ask_file(const std::string& what, bool picture) {
    static const SDL_DialogFileFilter kPic[] = {{"PNG", "png"}};
    static const SDL_DialogFileFilter kWav[] = {{"WAV", "wav"}};
    file_choice_.open(win.win(), what, picture ? kPic : kWav);
}

// A texture or music file goes into the map's own resource pack (tried first while the map is played).
void MapMaker::got_file(const std::string& what, const std::string& path) {
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        status_ = trf("file not found: {}", path);
        return;
    }
    const std::string pack = d_.pack.empty() ? "map_" + map_id_of(d_.name) : d_.pack;
    if (pack == "." || pack == ".." || pack.find_first_of("/\\:") != std::string::npos) {
        status_ = tr("Use a folder name without a path.");
        return;
    }
    const fs::path root = fs::path("resourcepacks") / pack;
    const fs::path to = root / what;
    fs::create_directories(to.parent_path(), ec);
    fs::copy_file(path, to, fs::copy_options::overwrite_existing, ec);
    status_ = ec ? trf("could not write {}", to.string()) : trf("picked {}", fs::path(path).filename().string());
    if (!ec) d_.pack = pack, dirty_ = true;
}

void MapMaker::take_drop(const std::string& path, bool confirmed) {
    std::string ext = fs::path(path).extension().string();
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".emap") {
        if (!confirmed && !makers::confirm_switch(win, picker_, dirty_, [this, path] { take_drop(path, true); })) return;
        std::ifstream in(path, std::ios::binary);
        const std::string blob((std::istreambuf_iterator<char>(in)), {});
        MapDoc m;
        const std::string e = doc_from_blob(blob, m);
        if (!e.empty()) {
            status_ = tr(e);
            return;
        }
        d_ = std::move(m);
        file_id_.clear();
        from_builtin_ = false;
        reset_editor();
        dirty_ = true;
        status_ = trf("opened {}", d_.name);
    }
}

void MapMaker::open_picker(std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done) {
    picker_.open(win, std::move(title), std::move(items), [this, done = std::move(done)](const std::string& value) {
        if (tab_ != 3) return done(value);
        if (level_ != 0) {
            done(value);
            if (shown_valid_) sync_rules();
            return;
        }
        // Rule choices commit after the settings panel has already rendered.
        auto before = std::make_unique<MapDoc>(d_);
        done(value);
        if (shown_valid_ && before->rules.lines() != d_.rules.lines()) {
            remember(std::move(*before));
            sync_rules();
        }
    });
}

// ---------------------------------------------------------------- tab: terrain
void MapMaker::tab_paint(float x, float y0, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float y = y0 - scroll_;
    text_fit(r, x, y + 3, tr("1–6 tools   [ ] size   G grid   Home fit"), w, {123, 212, 200}, 1.15f);
    y += 24;
    const float tw = (w - 8) / 3;
    for (int i = 0; i < 6; ++i) {
        const float bx = x + tw * float(i % 3), by = y + 28 * float(i / 3);
        if (hover(ui, bx, by, tw, 26)) tip_ = tr(kToolTips[i]);
        if (button(r, ui, bx, by, tw - 4, 24, tr(kToolNames[i]), tool_ == Tool(i))) tool_ = Tool(i);
    }
    y += 56;
    if (button(r, ui, x, y, tw - 4, 24, tr("Copy terrain"), tool_ == Tool::Copy)) tool_ = Tool::Copy;
    const auto stamp = stamp_.empty() ? tr("Paste terrain") : trf("Stamp {} × {}", stamp_w_, stamp_h_);
    if (button(r, ui, x + tw, y, tw - 4, 24, stamp, tool_ == Tool::Stamp, !stamp_.empty())) tool_ = Tool::Stamp;
    if (button(r, ui, x + tw * 2, y, tw - 4, 24, tr("Rotate stamp"), false, !stamp_.empty())) rotate_stamp(), tool_ = Tool::Stamp;
    if (hover(ui, x, y, w, 24) || tool_ == Tool::Copy || tool_ == Tool::Stamp)
        tip_ = tr("Ctrl+C then drag to copy all terrain layers. Ctrl+V to stamp, R to rotate, Esc to paint.");
    y += 32;
    slider(r, ui, 40, x, y, w, size_, 1, 80, tr("Brush size"));
    y += 26;
    if (button(r, ui, x, y, w / 2 - 4, 24, round_ ? tr("Round brush") : tr("Square brush"))) round_ = !round_;
    if (hover(ui, x + w / 2, y, w / 2, 26)) tip_ = tr("Whatever you paint also appears at the other places of this symmetry. Objects always use the mirror of the two teams");
    if (button(r, ui, x + w / 2, y, w / 2 - 4, 24, fit_text(std::format("{}: {}", tr("Symmetry"), tr(kSymNames[std::size_t(sym_mode_)].name)), w / 2 - 12), sym_mode_ != 0)) {
        std::vector<Pick> items;
        for (std::size_t i = 0; i < std::size(kSymNames); ++i) items.push_back({tr(kSymNames[i].name), std::to_string(i), tr(kSymNames[i].tip)});
        open_picker(tr("Symmetry"), std::move(items), [this](const std::string& v) { sym_mode_ = std::atoi(v.c_str()); });
    }
    y += 30;
    if (sym_mode_ == 10) {
        slider(r, ui, 142, x, y, w, sym_angle_, 0, 179, tr("Angle of the axis"));
        y += 26;
    }
    if (sym_mode_ == 11) {
        slider(r, ui, 143, x, y, w, sym_copies_, 2, 16, tr("How many copies"));
        y += 26;
    }
    if (sym_mode_ >= 2) {
        slider(r, ui, 144, x, y, w / 2 - 4, sym_cx2_, 0, 2 * N - 2, tr("Centre, left - right"));
        slider(r, ui, 145, x + w / 2, y, w / 2 - 4, sym_cy2_, 0, 2 * N - 2, tr("Centre, top - bottom"));
        y += 26;
    }
    if (tool_ == Tool::Scatter) {
        slider(r, ui, 41, x, y, w, scatter_, 1, 100, tr("How many cells %"));
        y += 26;
    }
    y += 4;
    text_fit(r, x, y, tr("What it paints"), w * 0.54f, {255, 220, 150}, 1.55f);
    if (layer_ == Layer::Preset) {
        fill_rect(r, x + w * 0.56f, y, 16, 16, kPresets[preset_].col);
        text_fit(r, x + w * 0.56f + 22, y + 2, tr(kPresets[preset_].name), w * 0.44f - 28, {205, 231, 228}, 1.22f);
    }
    y += 26;
    const float lw = (w - 8) / 4;
    for (int i = 0; i < int(Layer::Count); ++i) {
        const float bx = x + lw * float(i % 4), by = y + 26 * float(i / 4);
        if (button(r, ui, bx, by, lw - 3, 24, tr(kLayerNames[i]), layer_ == Layer(i))) {
            layer_ = Layer(i);
            if (tool_ == Tool::Copy || tool_ == Tool::Stamp) tool_ = Tool::Brush;
            value_ = layer_ == Layer::Elevation ? 0 : layer_ == Layer::Walk ? 1 : 1;
            tex_dirty_ = true;
        }
    }
    y += 26 * 3 + 6;
    auto values = [&](const char* const* names, int n) {
        const float vw = (w - 8) / 4;
        for (int i = 0; i < n; ++i) {
            const float bx = x + vw * float(i % 4), by = y + 28 * float(i / 4);
            if (button(r, ui, bx, by, vw - 3, 26, tr(names[i]), value_ == i)) value_ = i;
        }
        y += 28 * float((n + 3) / 4) + 4;
    };
    switch (layer_) {
        case Layer::Preset: {
            const float pw = (w - 8) / 3;
            for (std::size_t i = 0; i < std::size(kPresets); ++i) {
                const float bx = x + pw * float(i % 3), by = y + 34 * float(i / 3);
                if (hover(ui, bx, by, pw, 32) && *kPresets[i].tip) tip_ = tr(kPresets[i].tip);
                if (button(r, ui, bx, by, pw - 3, 30, "", preset_ == int(i))) {
                    preset_ = int(i);
                    if (tool_ == Tool::Copy || tool_ == Tool::Stamp) tool_ = Tool::Brush;
                }
                fill_rect(r, bx + 5, by + 7, 16, 16, kPresets[i].col);
                rect(r, bx + 5, by + 7, 16, 16, {220, 220, 230, 255});
                text(r, bx + 26, by + 11, fit_text(tr(kPresets[i].name), pw - 34), {235, 235, 240});
            }
            y += 34 * float((std::size(kPresets) + 2) / 3);
            break;
        }
        case Layer::Surface: {
            const float pw = (w - 8) / 3;
            for (int i = 0; i < int(std::size(kSurfaceNames)); ++i) {
                const float bx = x + pw * float(i % 3), by = y + 34 * float(i / 3);
                if (button(r, ui, bx, by, pw - 3, 30, "", value_ == i)) value_ = i;
                fill_rect(r, bx + 5, by + 7, 16, 16, kSurfaceCol[i]);
                text(r, bx + 26, by + 11, fit_text(tr(kSurfaceNames[i]), pw - 34), {235, 235, 240});
            }
            y += 34 * 5;
            text_fit(r, x, y, tr("Only the ground: walking stays as it was. Ready made sets both."), w, {150, 150, 170});
            y += 18;
            break;
        }
        case Layer::Elevation:
            slider(r, ui, 42, x, y, w, value_, kMinElevation, kMaxElevation, tr("Height"));
            y += 26;
            text_fit(r, x, y, tr("Height differences of 2 or more cannot be walked: that makes cliffs."), w, {150, 150, 170});
            y += 18;
            break;
        case Layer::Walk: values(kWalkNames, 4); break;
        case Layer::Wall: values(kWallNames, 4); break;
        case Layer::Tree: values(kTreeNames, 4); break;
        case Layer::Bush: values(kBushNames, 3); break;
        default: values(kFogNames, 4); break;
    }
    y += 6;
    if (button(r, ui, x, y, w / 2 - 4, 26, tr("Copy this half to the other"))) {
        push_undo();
        for (int yy = 0; yy < N; ++yy)
            for (int xx = 0; xx < N; ++xx)
                if (xx + yy < N - 1 || (xx + yy == N - 1 && xx < yy)) d_.cells[idx(N - 1 - xx, N - 1 - yy)] = d_.cells[idx(xx, yy)];
        tex_dirty_ = true;
        check_map();
    }
    if (hover(ui, x, y, w / 2, 26)) tip_ = tr("The Fire side (top left of the diagonal) is copied over the Earth side");
    if (button(r, ui, x + w / 2, y, w / 2 - 4, 26, std::format("{}: {}", tr("Cell grid"), grid_lines_ ? tr("ON") : tr("OFF")), grid_lines_)) grid_lines_ = !grid_lines_;
    scroll_max_ = std::max(0.f, y + scroll_ + 34 - (win.h - 56));
}

// ---------------------------------------------------------------- tab: objects
// [U-775] These are the same mode objects as the advanced rule rows.
void MapMaker::choose_mode_object() {
    std::vector<Pick> items;
    for (std::size_t k = 0; k < std::size(kObjKindKeys); ++k) {
        const auto* name = kObjUnitNames[k];
        items.push_back({name ? tr(name) : tr(kObjKindKeys[k]), std::to_string(k), kObjKindKeys[k]});
    }
    open_picker(tr("Which kind of object"), std::move(items), [this](const std::string& value) {
        const auto kind = ModeObjKind(std::atoi(value.c_str()));
        auto select = [this, kind](const std::string& name) {
            place_ = Obj::Mode;
            place_mode_ = kind;
            mode_name_ = name;
            mode_mirrored_ = false;
        };
        std::vector<Pick> names;
        if (kind == ModeObjKind::Spawn) {
            for (int team = 1; team <= 8; ++team) names.push_back({trf("Team {}", team), std::to_string(team), ""});
            open_picker(tr("Team"), std::move(names), select);
        } else if (kind == ModeObjKind::Claim) {
            for (const MonsterDef& m : kMonsters) names.push_back({tr(m.name), std::string(m.name), m.boss ? tr("epic") : ""});
            open_picker(tr("Which monster"), std::move(names), select);
        } else select("");
    });
}

// [U-775] Use the same camp and prop identifiers as the map reader. Boss variants,
// phase spawns and summoned units are chosen by the match itself.
std::vector<Pick> smite_choices() {
    std::vector<Pick> items;
    for (const auto& c : smite::kCamps) items.push_back({tr(c.id), std::string(c.id), tr(c.mobs[0])});
    for (const MonsterDef& m : kMonsters) {
        using enum smite::Role;
        if (m.role == None || m.role == MoonQueen || m.role == AncientFury || m.role == Effigy || m.role == GiantAwake) continue;
        if (m.role == Fury && m.name != "Ember Sovereign") continue;
        if (std::ranges::find(items, m.name, &Pick::value) == items.end())
            items.push_back({tr(m.name), std::string(m.name), m.boss ? tr("epic") : ""});
    }
    return items;
}

void MapMaker::choose_placement(Obj k) {
    focus_kind_ = Obj::None;
    if (k == Obj::SmiteSpot) {
        open_picker(tr("Camp or boss"), smite_choices(), [this](const std::string& id) {
            smite_name_ = id;
            place_ = Obj::SmiteSpot;
        });
    } else if (k == Obj::Prop) {
        std::vector<Pick> items;
        for (std::size_t n = 0; n < smite::kProps.size(); ++n)
            items.push_back({tr(smite::kProps[n].name), std::to_string(n), ""});
        open_picker(tr("Breakable prop"), std::move(items), [this](const std::string& id) {
            prop_kind_ = std::uint8_t(std::stoi(id));
            place_ = Obj::Prop;
        });
    } else place_ = place_ == k ? Obj::None : k;
}

std::string MapMaker::placement_label() const {
    if (place_ == Obj::SmiteSpot) return tr(smite_name_);
    if (place_ == Obj::Prop) return tr(smite::kProps[prop_kind_].name);
    return tr(look_of(place_).name);
}

void MapMaker::tab_placements(float x, float y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const float bw = w / 2;
    for (std::size_t i = 0; i < std::size(kPlacements); ++i) {
        const auto& o = kPlacements[i];
        const float bx = x + bw * float(i % 2), by = y + 34 * float(i / 2);
        if (hover(ui, bx, by, bw, 30)) tip_ = tr(o.tip);
        if (button(r, ui, bx, by, bw - 4, 30, "", place_ == o.kind)) choose_placement(o.kind);
        fill_circle(r, bx + 14, by + 15, 7, o.col, 12);
        text(r, bx + 27, by + 11, fit_text(std::format("{} ({})", tr(o.name), placement_count(d_, o.kind)), bw - 36), {235, 235, 240});
    }
    y += 34 * float((std::size(kPlacements) + 1) / 2);
    if (place_ != Obj::None) {
        text_fit(r, x, y, trf("Click on the map to place: {}", placement_label()), w, {170, 240, 180});
        y += 22;
        if (place_ == Obj::SmiteSpot && button(r, ui, x + bw, y, bw - 4, 26, smite_mirrored_ ? tr("Mirrored") : tr("Single"), smite_mirrored_))
            smite_mirrored_ = !smite_mirrored_;
        if (button(r, ui, x, y, bw - 4, 26, tr("Stop placing"))) place_ = Obj::None;
        y += 32;
    }
    text_fit(r, x, y, tr("Select a row to focus a marker where several overlap."), w, {180, 214, 230});
    y += 22;
    each_placement(d_, [&](Obj k, int i, CellPt p, std::string_view name, bool mirrored) {
        if (y + 26 > 110 && y < win.h - 56) {
            const auto label = std::format("{}   {}, {}", tr(name), p.first, p.second);
            if (hover(ui, x, y, w, 26)) tip_ = label + "  ·  " + (mirrored ? tr("Mirrored") : tr("Single"));
            if (button(r, ui, x, y, w - 4, 26, fit_text(label, w - 36), focus_kind_ == k && focus_i_ == i)) {
                place_ = Obj::None;
                focus_kind_ = k, focus_i_ = i;
                cam_x_ = p.first + .5f, cam_y_ = p.second + .5f;
                zoom_ = std::max(zoom_, 3.f);
            }
            fill_circle(r, x + 12, y + 13, 5, look_of(k).col, 12);
        }
        y += 29;
    });
    scroll_max_ = std::max(0.f, y + scroll_ + 8 - (win.h - 56));
}

void MapMaker::tab_objects(float x, float y0, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float y = y0 - scroll_;
    text_fit(r, x, y, tr("Pick one, click on the map. Drag to move, right click removes."), w, {255, 220, 150});
    y += 20;
    text_fit(r, x, y, tr("Dim markers show automatic copies on the opposite side."), w, {150, 150, 170});
    y += 22;
    if (placements_) return tab_placements(x, y, w);
    const float bw = (w - 8) / 2;
    auto count_of = [&](Obj k) -> int {
        switch (k) {
            case Obj::Mode: return int(d_.rules.mode.objects.size());
            case Obj::Objective: return int(d_.objective_slots.size());  // [U-718]
            case Obj::Epic: return int(d_.epics.size());
            case Obj::Spot: return int(d_.spots.size());
            default: {
                const auto* l = list_of(d_, k);
                return l ? int(l->size()) : -1;
            }
        }
    };
    int i = 0;
    for (const ObjLook& o : kObjs) {
        const float bx = x + bw * float(i % 2), by = y + 34 * float(i / 2);
        if (hover(ui, bx, by, bw, 32) && *o.tip) tip_ = tr(o.tip);
        if (button(r, ui, bx, by, bw - 4, 30, "", place_ == o.kind)) {
            if (o.kind == Obj::Mode) choose_mode_object();
            else if (o.kind == Obj::Epic || o.kind == Obj::Spot) {
                std::vector<Pick> items;
                for (const MonsterDef& m : kMonsters) items.push_back({tr(m.name), std::string(m.name), m.boss ? tr("epic") : ""});
                const Obj k = o.kind;
                open_picker(tr("Which monster"), std::move(items), [this, k](const std::string& v) {
                    place_ = k;
                    place_monster_ = v;
                });
            } else if (o.kind == Obj::Objective) {  // [U-718] which place: one of the slots of the League-like objectives
                std::vector<Pick> items;
                for (std::size_t k = 0; k < std::size(kObjSlotIds); ++k) items.push_back({tr(kObjSlotTitles[k]), kObjSlotIds[k], ""});
                open_picker(tr("Which objective place"), std::move(items), [this](const std::string& v) {
                    for (std::size_t k = 0; k < std::size(kObjSlotIds); ++k)
                        if (v == kObjSlotIds[k]) place_slot_ = ObjSlot(k);
                    place_ = Obj::Objective;
                });
            } else {
                place_ = place_ == o.kind ? Obj::None : o.kind;
            }
        }
        fill_circle(r, bx + 14, by + 15, 7, o.col, 12);
        const int n = count_of(o.kind);
        text(r, bx + 28, by + 11, fit_text(n >= 0 ? std::format("{} ({})", tr(o.name), n) : tr(o.name), bw - 36), {235, 235, 240});
        ++i;
    }
    y += 34 * float((std::size(kObjs) + 1) / 2) + 6;
    if (place_ == Obj::Mode) {
        const int k = int(place_mode_);
        const std::string label = mode_name_.empty() ? tr(kObjUnitNames[k] ? kObjUnitNames[k] : kObjKindKeys[k]) : mode_name_;
        text_fit(r, x, y, trf("Click on the map to place: {}", label), w, {170, 240, 180});
        y += 22;
        if (place_mode_ != ModeObjKind::Spawn && place_mode_ != ModeObjKind::Claim) {
            if (button(r, ui, x, y, w, 26, mode_mirrored_ ? tr("Mirrored") : tr("Single"), mode_mirrored_)) mode_mirrored_ = !mode_mirrored_;
            y += 32;
        }
    }
    if (place_ == Obj::Spot) {
        if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Also at the mirror point"), place_mirrored_ ? tr("ON") : tr("OFF")), place_mirrored_)) place_mirrored_ = !place_mirrored_;
        y += 32;
    }
    if (place_ == Obj::Epic || place_ == Obj::Spot) {
        text(r, x, y, fit_text(trf("Click on the map to place: {}", place_monster_), w), {170, 240, 180});
        y += 20;
    }
    if (place_ == Obj::Objective) {
        text(r, x, y, fit_text(trf("Click on the map to place: {}", tr(kObjSlotTitles[std::size_t(place_slot_)])), w), {170, 240, 180});
        y += 20;
    }
    if (place_ != Obj::None && button(r, ui, x, y, 160, 26, tr("Stop placing"))) place_ = Obj::None;
    y += 34;
    if (hover(ui, x, y, w, 26)) tip_ = tr("Off: camps get a clearing, the base gets ponds, epics get fords. On: exactly what you painted");
    if (button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Terrain exactly as painted"), d_.exact_terrain ? tr("ON") : tr("OFF")), d_.exact_terrain)) {
        push_undo();
        d_.exact_terrain = !d_.exact_terrain;
    }
    y += 30;
    if (!d_.exact_terrain && button(r, ui, x, y, w, 26, std::format("{}: {}", tr("Epics on sea islands with a ford"), d_.epic_islands ? tr("ON") : tr("OFF")), d_.epic_islands)) {
        push_undo();
        d_.epic_islands = !d_.epic_islands;
    }
    y += 30;
    {  // [U-562] the stormy places (Objects: Storm): how big, how often
        static constexpr int kR[] = {6, 9, 12, 16, 24, 32}, kE[] = {3'000, 5'000, 7'000, 10'000, 15'000, 30'000};
        if (button(r, ui, x, y, bw, 26, std::format("{}: {}", tr("Storm size (cells)"), d_.storm_radius))) {
            push_undo();
            int i = 0;
            while (i < 6 && kR[i] <= d_.storm_radius) ++i;
            d_.storm_radius = kR[i % 6];
        }
        if (button(r, ui, x + bw + 8, y, bw, 26, std::format("{}: {}", tr("A strike about every (s)"), d_.storm_every_ms / 1000))) {
            push_undo();
            int i = 0;
            while (i < 6 && kE[i] <= d_.storm_every_ms) ++i;
            d_.storm_every_ms = kE[i % 6];
        }
    }
    scroll_max_ = std::max(0.f, y + scroll_ + 34 - (win.h - 56));
}

// ---------------------------------------------------------------- tab: lanes
void MapMaker::tab_lanes(float x, float y0, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float y = y0 - scroll_;
    if (d_.lanes.empty()) {
        if (button(r, ui, x, y, w, 30, tr("Add a lane"))) {
            push_undo();
            d_.lanes.push_back({d_.base, mirror(d_.base)});
            fit_structs(d_);
            lane_ = 0;
            check_map();
        }
        scroll_max_ = 0;
        return;
    }
    text_fit(r, x, y, tr("A lane goes from the Fire base to the Earth base: minions walk it."), w, {255, 220, 150});
    y += 20;
    text_fit(r, x, y, tr("Drag points and turrets. Right-click a point to remove it."), w, {173, 194, 206});
    y += 24;
    const float half = (w - 6) / 2;
    if (button(r, ui, x, y, half, 27, tr("Insert on nearest segment"), insert_point_)) insert_point_ = true;
    if (button(r, ui, x + half + 6, y, half, 27, tr("Append to lane"), !insert_point_)) insert_point_ = false;
    y += 35;
    const float bw = std::min(112.f, w / float(d_.lanes.size()) - 4);
    for (int i = 0; i < int(d_.lanes.size()); ++i)
        if (button(r, ui, x + (bw + 4) * float(i), y, bw, 30, trf("Lane {}", i + 1), lane_ == i)) lane_ = i;
    y += 38;
    if (d_.lanes.size() < 8 && button(r, ui, x, y, half, 28, tr("Add a lane"))) {
        push_undo();
        const auto& source = d_.lanes[std::size_t(lane_)];
        d_.lanes.push_back({source.front(), source.back()});
        d_.lane_structs.push_back({kNoCell, kNoCell, kNoCell, kNoCell});
        lane_ = int(d_.lanes.size()) - 1;
        if (!std::ranges::all_of(d_.lane_structs, bare)) auto_structures(lane_);
        check_map();
    }
    if (d_.lanes.size() > 1 && button(r, ui, x + half + 6, y, half, 28, tr("Remove this lane"))) {
        push_undo();
        d_.lanes.erase(d_.lanes.begin() + lane_);
        d_.lane_structs.erase(d_.lane_structs.begin() + lane_);
        if (!d_.away.lane_structs.empty()) d_.away.lane_structs.erase(d_.away.lane_structs.begin() + lane_);
        if (std::ranges::all_of(d_.lane_structs, bare)) d_.away.lane_structs.clear();
        lane_ = std::clamp(lane_, 0, int(d_.lanes.size()) - 1);
        check_map();
    }
    y += 36;
    if (hover(ui, x, y, w, 28)) tip_ = tr("Puts the turrets and the inhibitor along this lane, evenly on the Fire half");
    if (button(r, ui, x, y, half, 28, tr("Place turrets automatically"))) {
        push_undo();
        auto_structures(lane_);
        check_map();
    }
    if (hover(ui, x + half + 6, y, half, 28)) tip_ = tr("The opposite lane becomes this lane's mirror, so both teams have the same way");
    if (d_.lanes.size() > 1 && button(r, ui, x + half + 6, y, half, 28, tr("Mirror to the opposite lane"))) {
        push_undo();
        const std::size_t other = d_.lanes.size() - 1 - std::size_t(lane_);
        std::vector<CellPt> m;
        for (auto it = d_.lanes[std::size_t(lane_)].rbegin(); it != d_.lanes[std::size_t(lane_)].rend(); ++it) m.push_back(mirror(*it));
        d_.lanes[other] = std::move(m);
        check_map();
    }
    y += 40;
    const auto& l = d_.lanes[std::size_t(lane_)];
    const LaneStructs& s = d_.lane_structs[std::size_t(lane_)];
    text(r, x, y, trf("Points: {}", l.size()), {230, 230, 235});
    y += 18;
    for (const auto& [name, c] : {std::pair{"Outer turret", s.t1}, {"Middle turret", s.t2}, {"Base turret (optional)", s.t3}, {"Inhibitor", s.inhib}}) {
        text(r, x, y, c == kNoCell ? std::format("{}: {}", tr(name), tr("none")) : std::format("{}: {}, {}", tr(name), c.first, c.second), {200, 200, 210});
        y += 18;
    }
    if (button(r, ui, x + half + 6, y + 4, half, 26, tr("No structures on this lane"))) {  // [U-718] (all lanes without: a map without turrets)
        push_undo();
        d_.lane_structs[std::size_t(lane_)] = {kNoCell, kNoCell, kNoCell, kNoCell};
        if (std::ranges::all_of(d_.lane_structs, bare)) d_.away.lane_structs.clear();
        check_map();
    }
    if (s.t3 == kNoCell && s.t2 != kNoCell && s.inhib != kNoCell && button(r, ui, x, y + 4, half, 26, tr("Add the base turret"))) {
        push_undo();
        d_.lane_structs[std::size_t(lane_)].t3 = {(s.t2.first + s.inhib.first) / 2, (s.t2.second + s.inhib.second) / 2};
        check_map();
    }
    y += 44;
    slider(r, ui, 146, x, y, w, road_width_, 1, 64, tr("Road width"));
    y += 28;
    if (hover(ui, x, y, w, 30)) tip_ = tr("Levels the ground and clears obstacles along the selected lane.");
    if (button(r, ui, x, y, w, 30, tr("Build a walkable road"))) {
        push_undo();
        const int radius = road_width_ / 2;
        for (std::size_t k = 1; k < l.size(); ++k) {
            const auto [a, b] = l[k - 1];
            const int dx = l[k].first - a, dy = l[k].second - b;
            const int steps = std::max({std::abs(dx), std::abs(dy), 1});
            for (int i = 0; i <= steps; ++i) {
                const int cx = a + int(std::lround(double(dx * i) / steps)), cy = b + int(std::lround(double(dy * i) / steps));
                for (int v = -radius; v < road_width_ - radius; ++v)
                    for (int u = -radius; u < road_width_ - radius; ++u) {
                        const int xx = cx + u, yy = cy + v;
                        if (xx < play_lo_ || yy < play_lo_ || xx >= N - play_lo_ || yy >= N - play_lo_) continue;
                        const Surface old = cell(xx, yy).surface();
                        Cell c;
                        ground(c, old == Surface::Water || old == Surface::DeepWater || old == Surface::Wood ? Surface::Wood : Surface::StoneRoad);
                        d_.cells[idx(xx, yy)] = c.raw();
                    }
            }
        }
        tex_dirty_ = true;
        check_map();
    }
    scroll_max_ = std::max(0.f, y + scroll_ + 42 - (win.h - 56));
}

// ---------------------------------------------------------------- tab: settings
// [U-590][U-591] the version level: read what the chosen game version sets (for every map / for this map)
void MapMaker::load_version_level() {
    level_rules_ = {};
    shown_valid_ = false;
    rules_ui_.reset();
    if (level_version_.empty()) return;
    makers::VersionDoc doc;  // (every line: the ones that are rules of this level are read, in the file's order)
    doc.load(level_version_);
    const std::string per_map = std::format("map.{}.", level_ == 1 ? "*" : d_.id);
    for (const auto& l : doc.lines) {
        if (level_ == 1 && is_top_level_rule(l.key)) level_rules_.read_rule(l.key, l.value);
        else if (l.key.starts_with(per_map)) level_rules_.read_rule(l.key.substr(per_map.size()), l.value);
    }
}
// [U-718] the line of a rule at the chosen version level: every map: the top-level lines of version.txt (rule. allow. game keys variant. epic.)
// or map.*.<key>; one map: map.<id>.<key>
std::string MapMaker::version_key(const std::string& key) const {
    if (level_ == 1) return is_top_level_rule(key) ? key : "map.*." + key;
    return std::format("map.{}.{}", d_.id, key);
}
// the lines of one key at the chosen level, all replaced by these (none: the key is unset there)
void MapMaker::set_version_lines(const std::string& key, const std::vector<std::string>& values) {
    const std::string full = version_key(key);
    makers::VersionDoc doc;
    doc.prefix = full;  // (only these lines are the doc's: every other line stays as it is)
    doc.load(level_version_);
    std::erase_if(doc.lines, [&](const auto& l) { return l.key == full; });
    for (const std::string& v : values) doc.lines.push_back({full, v});
    std::string err;
    status_ = doc.save(&err) ? trf("saved in versions/{}/version.txt (used when that version is played)", level_version_) : err;
}
void MapMaker::set_version_line(const std::string& key, const std::string& value) {
    set_version_lines(key, value.empty() ? std::vector<std::string>{} : std::vector<std::string>{value});
    load_version_level();
}

// [U-718] the keys that have no row of their own on this page: game keys, mode blocks, shop, objects, unit lines, variants, objectives
void MapMaker::more_rules(float x, float& y, float w) {
    if (level_ > 0 && level_version_.empty()) return;
    MapRuleDoc& ru = level_ == 0 ? d_.rules : level_rules_;
    anchor(tr("More rules, key by key"), y);
    text(win.ren(), x, y, tr("More rules, key by key"), {255, 220, 150}, 2);
    y += 26;
    rules_ui_.draw(win, [this](std::string t, std::vector<Pick> items, std::function<void(const std::string&)> done) { open_picker(std::move(t), std::move(items), std::move(done)); }, ru, x, y, w,
                   118, win.h - 56, tip_, status_);
    for (const auto& entry : rules_ui_.sections) anchor(entry.first, entry.second);
    sync_rules();
}

void MapMaker::sync_rules() {
    const auto& ru = level_ == 0 ? d_.rules : level_rules_;
    auto now = ru.lines();
    if (!shown_valid_) {
        shown_lines_ = std::move(now);
        shown_valid_ = true;
        return;
    }
    if (now == shown_lines_) return;
    if (level_ == 0) {
        dirty_ = true;
    } else {  // the keys whose lines changed: written (all their lines), or taken out
        std::vector<std::string> keys;
        for (const auto* lines : {&shown_lines_, &now})
            for (const auto& [k, v] : *lines)
                if (std::ranges::find(keys, k) == keys.end()) keys.push_back(k);
        for (const std::string& k : keys) {
            std::vector<std::string> before, after;
            for (const auto& [lk, lv] : shown_lines_)
                if (lk == k) before.push_back(lv);
            for (const auto& [lk, lv] : now)
                if (lk == k) after.push_back(lv);
            if (before != after) set_version_lines(k, after);
        }
    }
    shown_lines_ = std::move(now);
}

void MapMaker::rules_and_allowed(float x, float& y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    anchor(tr("Rule values and what is allowed"), y);
    text(r, x, y, tr("Rule values and what is allowed"), {255, 220, 150}, 2);
    y += 26;
    static constexpr const char* kLevels[] = {"This map", "A game version: every map", "A game version: this map"};
    for (int i = 0; i < 3; ++i) {
        if (hover(ui, x + (w / 3) * float(i), y, w / 3, 26))
            tip_ = tr("Where the changes go. The later wins: the game, this map, a game version for every map, a game version for this map");
        if (button(r, ui, x + (w / 3) * float(i), y, w / 3 - 4, 24, fit_text(tr(kLevels[i]), w / 3 - 12), level_ == i) && level_ != i) {
            level_ = i;
            if (level_ > 0 && level_version_.empty())
                for (const std::string& v : list_versions())
                    if (v != kOfficialVersion && level_version_.empty()) level_version_ = v;
            load_version_level();
        }
    }
    y += 28;
    if (level_ > 0) {
        if (level_version_.empty()) {
            text_fit(r, x, y + 6, tr("No own game version yet (make one with the item maker or in versions/)"), w, {255, 160, 140});
            y += 28;
            return;
        }
        if (button(r, ui, x, y, w, 24, fit_text(std::format("{}: {}", tr("Game version"), level_version_), w - 8))) {
            std::vector<Pick> versions;
            for (const auto& v : list_versions())
                if (v != kOfficialVersion) versions.push_back({v, v, version_description(v)});
            open_picker(tr("Game version"), std::move(versions), [this](const std::string& v) { level_version_ = v; load_version_level(); });
        }
        y += 30;
        text_fit(r, x, y, tr("Version changes save immediately and are outside map undo."), w, {255, 195, 115});
        y += 22;
    }
    MapRules& ru = level_ == 0 ? d_.rules : level_rules_;
    // [U-590] rule values (a champion's own value wins over the map; a game version wins over both)
    for (std::size_t k = 0; k < std::size(kRules); ++k) {
        const RuleInfo& ri = kRules[k];
        anchor(tr(ri.title), y, ri.key);
        const bool set = ru.values.v[k] != kRuleUnset;
        int v = (set ? ru.values.v[k] : ri.def) / 100;
        if (hover(ui, x, y, w, 24)) tip_ = tr("Unset = the game's value. A champion's own value and a game version win over the map");
        const auto save_value = [&](int value) {
            if (level_ == 0) ru.values.v[k] = value * 100, dirty_ = true;
            else set_version_line(std::string("rule.") + ri.key, std::to_string(value));
        };
        if (slider(r, ui, 2200 + int(k), x, y, w - 60, v, ri.lo / 100, ri.hi / 100, set ? tr(ri.title) : tr(ri.title) + " " + tr("(not set)")))
            save_value(v);
        if (set && button(r, ui, x + w - 56, y, 54, 22, tr("Unset"))) {
            if (level_ == 0) ru.values.v[k] = kRuleUnset, dirty_ = true;
            else set_version_line(std::string("rule.") + ri.key, "");
        }
        y += 26;
        if (RuleKey(k) == RuleKey::AttackSwingHold || RuleKey(k) == RuleKey::DotaSwingHold || RuleKey(k) == RuleKey::SmiteSwingHold) {
            const bool unlimited = v == kUnlimitedSwingHold;
            if (hover(ui, x, y, w - 60, 24)) tip_ = tr("After an autoattack starts, distance alone cannot cancel it.");
            if (button(r, ui, x, y, w - 60, 24, tr("No range limit"), unlimited))
                save_value(unlimited ? ri.def / 100 : kUnlimitedSwingHold);
            y += 26;
        }
    }
    y += 6;
    // [U-591] allowed sections, stats and mechanics: a click goes unset → allowed → not allowed → unset
    const AllowList none;
    const AllowList* lv[] = {&d_.rules.allow, level_ == 0 ? &none : &level_rules_.allow};  // (shown: the game, this map, the chosen level)
    const Allowed now = resolve_allowed(lv);
    auto next = [](std::int8_t v) -> std::string { return v < 0 ? "1" : v == 1 ? "0" : ""; };
    auto set = [&](const std::string& name, std::int8_t cur) {
        if (level_ == 0) set_allow(ru.allow, name, next(cur)), dirty_ = true;
        else set_version_line("allow." + name, next(cur));
    };
    auto state = [&](std::int8_t v, bool on) { return std::format("{}{}", on ? tr("ON") : tr("OFF"), v < 0 ? " " + tr("(not set)") : std::string()); };
    for (std::size_t sI = 0; sI < std::size(kSectionKeys); ++sI) {
        anchor(tr(kSectionTitles[sI]), y, kSectionKeys[sI]);
        const bool open = (sections_open_ >> sI) & 1;
        if (button(r, ui, x, y, 26, 24, open ? "-" : "+", open)) sections_open_ ^= std::uint8_t(1u << sI);
        if (hover(ui, x + 30, y, w - 30, 26)) tip_ = tr("Not allowed: not shown, not available, not working at all. Items and champions that use it do not show or use it");
        if (button(r, ui, x + 30, y, w - 30, 24, fit_text(std::format("{}: {}", tr(kSectionTitles[sI]), state(ru.allow.section[sI], now.section[sI])), w - 40), now.section[sI]))
            set(kSectionKeys[sI], ru.allow.section[sI]);
        y += 28;
        if (!open) continue;
        int col = 0;
        for (int t = 0; t < kAllowThings; ++t) {
            if (!(thing_sections(t) & (1 << sI))) continue;
            std::string label = t < int(StatKey::Count) ? std::string(kStatKeyNames[t]) : std::string(kMechs[std::size_t(t - int(StatKey::Count))].title);
            if (t < int(StatKey::Count)) std::ranges::replace(label, '_', ' ');
            const std::int8_t v = ru.allow.thing[std::size_t(t)];
            const float bx = x + 30 + ((w - 30) / 2) * float(col);
            if (button(r, ui, bx, y, (w - 30) / 2 - 4, 22, fit_text(std::format("{}: {}", tr(label), state(v, now.on[std::size_t(t)])), (w - 30) / 2 - 12), now.on[std::size_t(t)]))
                set(thing_key(t), v);
            if (++col == 2) col = 0, y += 24;
        }
        if (col) y += 24;
        y += 4;
    }
    y += 10;
}

void MapMaker::tab_settings(float x, float y0, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    // [U-775] Keep a snapshot only for an interaction. Continuous slider
    // motion and consecutive keystrokes in one field form a single edit.
    const bool was_dirty = dirty_;
    dirty_ = false;
    if (ui.clicked || (ui.drag < 0 && ui.focus < 0)) last_setting_ = -1;
    const bool editing = ui.clicked || ui.drag >= 0 || !ui.typed.empty() || ui.backspace || ui.enter || ui.num_id >= 0;
    auto previous = editing && !sizing_ ? std::make_unique<MapDoc>(d_) : nullptr;
    anchors_.clear();
    anchor(tr("Map name"), y0 - scroll_);
    float y = y0 + 14 - scroll_;
    {
        const std::string before = d_.name;
        text_field(r, ui, 1, x, y, w, d_.name, tr("Map name"));
        if (d_.name != before) dirty_ = true;
    }
    y += 50;  // [fin-ui] (the label of the next field sits over its top: it touched the name field)
    const std::string old_desc = d_.desc;
    text_field(r, ui, 2, x, y, w, d_.desc, tr("Description (shown when choosing the map)"), false, 300);
    if (old_desc != d_.desc) dirty_ = true;
    y += 38;
    if (hover(ui, x, y, w, 26)) tip_ = tr("ON: the map is turned for the Earth side, so each team has its base at the bottom. OFF: everyone sees the map the same way. Players can choose in Options");
    if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr("Each team sees its own base at the bottom"), d_.turn_for_team ? tr("ON") : tr("OFF")), d_.turn_for_team)) d_.turn_for_team = !d_.turn_for_team, dirty_ = true;
    y += 30;
    {  // [U-577] map size: a standard size, or any size by dragging / typing
        anchor(tr("Map size (cells)"), y);
        text(r, x, y, tr("Map size (cells)"), {255, 220, 150}, 2);
        y += 26;
        const float half = (w - 4) / 2;
        if (button(r, ui, x, y, half, 24, tr("Crop or extend"), !scale_layout_)) scale_layout_ = false;
        if (button(r, ui, x + half + 4, y, half, 24, tr("Scale terrain and positions"), scale_layout_)) scale_layout_ = true;
        y += 28;
        static constexpr int kSizes[] = {128, 192, 256, 384, 512};
        const int cur = N - 2 * play_lo_;
        if (!sizing_) resize_from_ = play_lo_;
        for (int i = 0; i < 5; ++i)
            if (button(r, ui, x + (w / 5) * float(i), y, w / 5 - 4, 24, std::to_string(kSizes[i]), cur == kSizes[i]) && cur != kSizes[i]) push_undo(), sizing_ = true, set_play_size(kSizes[i]);
        y += 28;
        int size = cur;
        if (slider(r, ui, 51, x, y, w, size, 64, N, tr("Size"))) {
            if (!sizing_) push_undo(), sizing_ = true;
            set_play_size(size);
        }
        y += 30;
        if (hover(ui, x, y - 58, w, 58)) tip_ = tr("The map inside the frame is played; outside it is blocked deep water. Objects must stay inside the frame (the Check tab warns)");
    }
    int ts = d_.team_size;
    if (slider(r, ui, 43, x, y, w, ts, 1, 10, tr("Players per team"))) d_.team_size = ts, dirty_ = true;
    y += 30;
    anchor(tr("Minion waves"), y);
    text(r, x, y, tr("Minion waves"), {255, 220, 150}, 2);
    y += 26;
    auto num = [&](int id, const char* label, int v, int lo, int hi, auto&& set) {
        if (slider(r, ui, id, x, y, w, v, lo, hi, tr(label))) set(v), dirty_ = true;
        y += 26;
    };
    num(44, "Melee minions", d_.minions.melee, 0, 12, [&](int v) { d_.minions.melee = v; });
    num(45, "Ranged minions", d_.minions.ranged, 0, 12, [&](int v) { d_.minions.ranged = v; });
    num(46, "A siege minion every N waves (0 = never)", d_.minions.siege_every, 0, 20, [&](int v) { d_.minions.siege_every = v; });
    num(47, "First wave (s)", int(d_.minions.first_ms / 1000), 1, 600, [&](int v) { d_.minions.first_ms = v * 1000LL; });
    num(48, "Between waves (s)", int(d_.minions.period_ms / 1000), 5, 300, [&](int v) { d_.minions.period_ms = v * 1000LL; });
    y += 6;
    anchor(tr("Match features this map turns on"), y);
    text(r, x, y, tr("Match features this map turns on"), {255, 220, 150}, 2);
    y += 26;
    for (int i = 0; i < kFeatureCount; ++i) {
        const bool on = (d_.features >> i) & 1;
        const float bx = x + (w / 2) * float(i % 2);
        if (hover(ui, bx, y, w / 2, 26)) tip_ = tr(kFeatureDescs[i]);
        if (button(r, ui, bx, y, w / 2 - 4, 24, std::format("{}: {}", tr(kFeatureNames[i]), on ? tr("ON") : tr("OFF")), on)) d_.features = std::uint16_t(d_.features ^ (1u << i)), dirty_ = true;
        if (i % 2) y += 28;
    }
    y += 34;
    {  // [U-574][U-578] rules of the match on this map (a game version can change them per map)
        MapRules& ru = d_.rules;
        rules_at_ = y + scroll_ - y0 - 24;
        anchor(tr("Rules on this map"), y);
        text(r, x, y, tr("Rules on this map"), {255, 220, 150}, 2);
        y += 26;
        auto toggle = [&](float bx, const char* label, bool on, const char* tip, auto&& flip) {
            if (hover(ui, bx, y, w / 2, 26)) tip_ = tr(tip);
            if (button(r, ui, bx, y, w / 2 - 4, 24, std::format("{}: {}", tr(label), on ? tr("ON") : tr("OFF")), on)) flip(), dirty_ = true;
        };
        toggle(x, "Classic recall", ru.classic_recall, "ON: B channels 8 s and teleports home (damage or moving breaks it), like League of Legends. OFF: the travel companion comes",
               [&] { ru.classic_recall = !ru.classic_recall; });
        toggle(x + w / 2, "Day and night", ru.day_night, "OFF: it is always day", [&] { ru.day_night = !ru.day_night; });
        y += 28;
        toggle(x, "Skills hit structures", ru.skills_hit_structures, "OFF: skills do not hurt turrets, inhibitors and shrines (autoattacks still do)",  // [U-614]
               [&] { ru.skills_hit_structures = !ru.skills_hit_structures; });
        y += 28;
        static constexpr struct { std::uint8_t bit; const char* name; } kSky[] = {{kSkyEclipse, "Solar eclipse"}, {kSkyFullMoon, "Full moon"}, {kSkyComet, "Comet"}, {kSkyAlignment, "Planetary alignment"}};
        for (int i = 0; i < 4; ++i) {
            toggle(x + (w / 2) * float(i % 2), kSky[i].name, ru.sky_events & kSky[i].bit, "Sky event: ON = it happens on this map", [&] { ru.sky_events ^= kSky[i].bit; });
            if (i % 2) y += 28;
        }
        int ds = ru.day_seconds;
        if (slider(r, ui, 49, x, y, w, ds, 30, 600, tr("Length of a day (s)"))) ru.day_seconds = ds, dirty_ = true;
        y += 26;
        int vp = ru.vision_pct;
        if (slider(r, ui, 50, x, y, w, vp, 30, 300, tr("Vision range %"))) ru.vision_pct = vp, dirty_ = true;
        y += 28;
        static constexpr const char* kShapes[] = {"Eyes (210 degrees)", "Circle (all around)", "Narrow cone (120 degrees)"};
        if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr("Vision shape"), tr(kShapes[int(ru.vision_shape)])))) ru.vision_shape = VisionShape((int(ru.vision_shape) + 1) % int(VisionShape::Count)), dirty_ = true;
        y += 30;
        {  // [U-696] the elevation system (core/elevation_rules.hpp); Dota-like: the uphill misses by era
            static constexpr const char* kElevTips[] = {
                "Higher ground stops sight (its edge is seen); melee autoattacks and ground skills reach only 1 level up",
                "The heights are only a look: sight, hits and skills ignore them",
                "No sight of higher ground (flying units see over it and over trees); trees do not hide what is 2 or more levels below; ranged autoattacks uphill can miss",
                "Plain line of sight over the heights: a cliff hides what is behind it, both ways; a cliff stops skill projectiles like a wall"};
            ElevRules& el = ru.elevation;
            if (hover(ui, x, y, w, 26)) tip_ = tr(kElevTips[int(el.system)]);
            if (button(r, ui, x, y, w, 24, std::format("{}: {}", tr("Elevation system"), tr(kElevTitles[int(el.system)]))))
                el.system = ElevSystem((int(el.system) + 1) % int(ElevSystem::Count)), dirty_ = true;
            y += 30;
            if (el.system == ElevSystem::Dota) {
                if (hover(ui, x, y, w, 26)) tip_ = tr("A ranged autoattack at a target on higher ground misses 25 % of the time (true strike cancels it); the patch decides how");
                if (button(r, ui, x, y, w, 24, fit_text(tr(kUphillEras[int(el.uphill)].title), w - 10)))
                    el.uphill = UphillEra((int(el.uphill) + 1) % int(UphillEra::Count)), dirty_ = true;
                y += 30;
            }
        }
        // [U-657] Dota-like runes: how often each kind appears at its spots (Objects: rune spots); 0 = never
        int rp = ru.rune_power_s, rb = ru.rune_bounty_s, rw = ru.rune_wisdom_s;
        if (slider(r, ui, 61, x, y, w, rp, 0, 600, tr("Power runes every (s)"))) ru.rune_power_s = rp, dirty_ = true;
        y += 26;
        if (slider(r, ui, 62, x, y, w, rb, 0, 600, tr("Bounty runes every (s)"))) ru.rune_bounty_s = rb, dirty_ = true;
        y += 26;
        if (slider(r, ui, 63, x, y, w, rw, 0, 1'200, tr("Wisdom runes every (s)"))) ru.rune_wisdom_s = rw, dirty_ = true;
        y += 34;
        // [U-638] the places (Objects: Swamp, Volcano): how many of them are used, how big; eruptions; rain as a water source
        auto num = [&](int id, const char* label, int& v, int lo, int hi, const char* tip) {
            if (hover(ui, x, y, w, 24)) tip_ = tr(tip);
            if (int t = v; slider(r, ui, id, x, y, w, t, lo, hi, tr(label))) v = t, dirty_ = true;
            y += 26;
        };
        num(52, "Swamps used (0 = none)", ru.swamps, 0, kMaxPlaces, "How many of the placed swamps are on the map (each with its mirror); a game version can change it");
        num(53, "Swamp size (cells)", ru.swamp_size, 6, 40, "The radius of every swamp");
        num(54, "Volcanoes used (0 = none)", ru.volcanoes, 0, kMaxPlaces, "How many of the placed volcanoes are on the map (each with its mirror); a game version can change it");
        num(55, "Volcano size (cells)", ru.volcano_size, 10, 40, "The radius of every volcano with its slopes (the mountain is the inner part)");
        toggle(x, "Eruptions", ru.eruptions, "Volcanoes erupt: burning rocks fall on their slopes, each place marked first", [&] { ru.eruptions = !ru.eruptions; });
        toggle(x + w / 2, "Rain: a water source", ru.rain_water, "Waterbenders draw water from the rain of the stormy places (a weak source)", [&] { ru.rain_water = !ru.rain_water; });
        y += 28;
        if (ru.eruptions) num(56, "An eruption about every (s)", ru.eruption_every_s, 10, 600, "On average, for each volcano");
        y += 6;
    }
    rules_and_allowed(x, y, w);  // [U-590][U-591]
    more_rules(x, y, w);         // [U-718]
    anchor(tr("The map's own look"), y);
    text(r, x, y, tr("The map's own look"), {255, 220, 150}, 2);
    y += 26;
    {  // [U-718] the folder of its pack (empty = map_<its id>)
        const std::string before = d_.pack;
        text_field(r, ui, 70, x, y + 14, w, d_.pack, trf("Pack folder (empty: map_{}); its files are used first while this map is played", map_id_of(d_.name)), false, 60);
        if (d_.pack != before) dirty_ = true;
        y += 50;
    }
    struct Tex { const char* label; const char* file; bool pic; };
    static constexpr Tex kTex[] = {
        {"Grass texture", "textures/grass.png", true}, {"Dry land texture", "textures/dirt.png", true}, {"Sand texture", "textures/sand.png", true}, {"Stone texture", "textures/structure_stone.png", true},
        {"Road texture", "textures/stone_road.png", true}, {"Path texture", "textures/forest_path.png", true}, {"Glacier texture", "textures/glacier.png", true}, {"Wood texture", "textures/wood.png", true},
        {"Shallow water texture", "textures/shallow_water.png", true}, {"Deep water texture", "textures/deep_water.png", true}, {"Lava texture", "textures/lava.png", true},
        {"Bush picture", "textures/bush.png", true}, {"Picture of the whole map", "textures/map_picture.png", true},
        {"Music of the match", "music/match.wav", false},
    };
    for (const Tex& t : kTex) {  // ([U-326] the last: one picture for the whole map; how much of the ground it covers is the slider under the list)
        anchor(tr(t.label), y, t.file);
        if (y + 28 < y0 || y > win.h - 56) {  // [U-778] skip disk lookups for hidden rows
            y += 28;
            continue;
        }
        if (button(r, ui, x, y, 240, 24, tr(t.label))) ask_file(t.file, t.pic);
        std::error_code ec;
        const bool has = !d_.pack.empty() && fs::exists(fs::path("resourcepacks") / d_.pack / t.file, ec);
        text_fit(r, x + 250, y + 8, has ? tr("own file") : tr("the game's usual one"), w - 252, has ? Rgba{170, 240, 180} : Rgba{150, 150, 170});
        y += 28;
    }
    if (hover(ui, x, y, w, 24)) tip_ = tr("0 = the map picture is not used; 100 = it replaces the surfaces' textures; in between it lies over them. One picture is stretched over the whole map.");
    if (int g = d_.ground_picture; slider(r, ui, 64, x, y, w, g, 0, 100, tr("Whole-map picture covers the ground (%)"))) d_.ground_picture = g, dirty_ = true;  // [U-326]
    y += 30;
    scroll_max_ = std::max(0.f, y + scroll_ - (win.h - 56) + 14);  // [fin-ui]
    if (dirty_ && !sizing_ && previous) {
        const int group = ui.drag >= 0 ? 200000 + ui.drag : ui.focus;
        if (group < 0 || group != last_setting_) remember(std::move(*previous));
        last_setting_ = group;
    }
    dirty_ |= was_dirty;
    if (ui.enter) ui.focus = -1;
}

// ---------------------------------------------------------------- tab: check
void MapMaker::tab_check(float x, float y0, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float y = y0 - scroll_;
    if (button(r, ui, x, y, 200, 30, tr("Check again"))) check_map();
    y += 40;
    scroll_max_ = std::max(0.f, y + scroll_ + 30 * float(problems_.size()) + 34 - (win.h - 56));
    if (problems_.empty()) {
        text_fit(r, x, y, tr("Everything is fine: this map can be played."), w, {160, 240, 170}, 1.55f);
        return;
    }
    for (const Problem& p : problems_) {
        if (hover(ui, x, y, w, 26)) tip_ = p.text;
        if (button(r, ui, x, y, w, 26, fit_text(p.text, w - 20), false) && p.at != kNoCell) cam_x_ = float(p.at.first), cam_y_ = float(p.at.second), zoom_ = std::max(zoom_, 3.f);
        fill_rect(r, x, y, 5, 26, p.error ? Rgba{255, 90, 80, 255} : Rgba{255, 210, 90, 255});
        y += 30;
    }
    text_fit(r, x, y + 4, tr("Click a line to see the place. Red = it will not work, yellow = it works but is not fair."), w, {150, 150, 170});
}

// ---------------------------------------------------------------- the map
void MapMaker::draw_objects() {
    SDL_Renderer* r = win.ren();
    auto mark = [&](CellPt c, const ObjLook& o, float rad = 5, std::string_view label = {}, bool twin = true, bool show_label = true) {
        if (c == kNoCell) return;
        const float sx = sxf(float(c.first) + 0.5f), sy = syf(float(c.second) + 0.5f);
        const CellPt m = mirror(c);
        if (twin) fill_circle(r, sxf(float(m.first) + 0.5f), syf(float(m.second) + 0.5f), rad, with_alpha(o.col, 90), 12);
        fill_circle(r, sx, sy, rad, o.col, 12);
        circle(r, sx, sy, rad, {0, 0, 0, 255}, 12);
        const std::string_view t = label.empty() ? std::string_view(o.tag) : label;
        if (show_label && (zoom_ > 1.8f || (zoom_ > 0.7f && (tab_ == 1 || tab_ == 2 || rad >= 7))))
            text(r, sx + rad + 2, sy - 4, t, {255, 255, 255});
    };
    // lanes under everything
    for (std::size_t i = 0; i < d_.lanes.size(); ++i) {
        const bool sel = tab_ == 2 && int(i) == lane_;
        const Rgba c = sel ? Rgba{255, 240, 120, 255} : Rgba{255, 255, 255, 130};
        const auto& l = d_.lanes[i];
        for (std::size_t k = 1; k < l.size(); ++k) {
            line(r, sxf(float(l[k - 1].first) + 0.5f), syf(float(l[k - 1].second) + 0.5f), sxf(float(l[k].first) + 0.5f), syf(float(l[k].second) + 0.5f), c);
            if (sel) line(r, sxf(float(l[k - 1].first) + 0.5f) + 1, syf(float(l[k - 1].second) + 0.5f), sxf(float(l[k].first) + 0.5f) + 1, syf(float(l[k].second) + 0.5f), c);
        }
        if (sel)
            for (std::size_t k = 0; k < l.size(); ++k) {
                fill_circle(r, sxf(float(l[k].first) + 0.5f), syf(float(l[k].second) + 0.5f), 5, {255, 240, 120, 255}, 10);
                text(r, sxf(float(l[k].first) + 0.5f) + 7, syf(float(l[k].second) + 0.5f) - 4, std::to_string(k + 1), {255, 255, 200});
            }
        const LaneStructs& s = d_.lane_structs[i];
        static constexpr ObjLook kT{Obj::T1, "", "", "T", {255, 110, 90}};
        static constexpr ObjLook kI{Obj::Inhib, "", "", "I", {255, 170, 60}};
        auto row = [&](const LaneStructs& sites, bool twin, bool labels) {
            const float size = sel ? 6.f : 4.f;
            mark(sites.t1, kT, size, "T1", twin, labels);
            mark(sites.t2, kT, size, "T2", twin, labels);
            mark(sites.t3, kT, size, "T3", twin, labels);
            mark(sites.inhib, kI, size, "I", twin, labels);
        };
        row(s, d_.away.lane_structs.empty(), true);
        if (i < d_.away.lane_structs.size()) row(d_.away.lane_structs[i], false, false);
    }
    if (tab_ == 1 && placements_) {
        // A selected row breaks ties on shared cells. Show the label of the drag target.
        Obj target = drag_;
        int index = drag_i_, unused = 0;
        if (target == Obj::None && place_ == Obj::None) object_at(win.ui.mx, win.ui.my, target, index, unused);
        if (target == Obj::None) target = focus_kind_, index = focus_i_;
        each_placement(d_, [&](Obj k, int i, CellPt p, std::string_view name, bool mirrored) {
            mark(p, look_of(k), 6, {}, mirrored, false);
            if (k == target && i == index) {
                const float sx = sxf(p.first + .5f), sy = syf(p.second + .5f);
                circle(r, sx, sy, 10, {255, 243, 163}, 20);
                text(r, sx + 12, sy - 4, tr(name), {255, 255, 255});
            }
        });
        return;
    }
    mark(d_.base, look_of(Obj::Base), 6), mark(d_.fountain, look_of(Obj::Fountain), 7);
    mark(d_.nexus, look_of(Obj::Nexus), 8, {}, d_.away.nexus == kNoCell);
    mark(d_.away.nexus, look_of(Obj::Nexus), 8, {}, false, false);
    for (CellPt c : d_.away.nexus_turrets) mark(c, look_of(Obj::NexusTurret), 5, {}, false, false);
    mark(d_.pole, look_of(Obj::Pole)), mark(d_.portal, look_of(Obj::Portal)), mark(d_.spirit_island, look_of(Obj::SpiritIsland));
    for (const Obj k : kListObjs)  // (the storms, swamps and volcanoes below show how far they reach; the Colossus pits are not mirrored)
        if (k != Obj::Storm && k != Obj::Swamp && k != Obj::Volcano)
            for (const CellPt& c : *list_of(d_, k))
                mark(c, look_of(k), 5, {}, k != Obj::RoshanPit && (k != Obj::NexusTurret || d_.away.nexus_turrets.empty()));
    for (const auto& o : d_.rules.mode.objects)
        mark(o.cell, look_of(Obj::Mode), 5, o.name.empty() ? tr(kObjKindKeys[std::size_t(o.kind)]) : o.name, o.mirrored);
    for (const ObjSlotAt& o : d_.objective_slots) mark(o.cell, look_of(Obj::Objective), 6, kObjSlotIds[std::size_t(o.slot)], false);  // [U-718]
    for (const CellPt& c : d_.storms) {  // [U-562] with how far it reaches (and at the mirror point)
        mark(c, look_of(Obj::Storm));
        for (const CellPt& p : {c, mirror(c)})
            circle(r, sxf(float(p.first) + 0.5f), syf(float(p.second) + 0.5f), float(d_.storm_radius) * (syf(1.f) - syf(0.f)), look_of(Obj::Storm).col, 40);
    }
    // [U-638] swamps and volcanoes: how far they reach (the map's rules: their size; the ones past "how many" are dim), a volcano's mountain
    for (const auto& [list, kind, size, used] : {std::tuple{&d_.swamps, Obj::Swamp, d_.rules.swamp_size, d_.rules.swamps},
                                                 std::tuple{&d_.volcanoes, Obj::Volcano, d_.rules.volcano_size, d_.rules.volcanoes}})
        for (std::size_t n = 0; n < list->size(); ++n) {
            const CellPt c = (*list)[n];
            const Rgba col = n < std::size_t(used) ? look_of(kind).col : with_alpha(look_of(kind).col, 70);
            mark(c, look_of(kind));
            for (const CellPt& p : {c, mirror(c)}) {
                circle(r, sxf(float(p.first) + 0.5f), syf(float(p.second) + 0.5f), float(size) * (syf(1.f) - syf(0.f)), col, 40);
                if (kind == Obj::Volcano)
                    fill_circle(r, sxf(float(p.first) + 0.5f), syf(float(p.second) + 0.5f), float(kMountainDepth) * float(size) * (syf(1.f) - syf(0.f)), with_alpha(col, 60), 24);
            }
        }
    for (const auto& [c, n] : d_.epics) {  // not mirrored
        fill_circle(r, sxf(float(c.first) + 0.5f), syf(float(c.second) + 0.5f), 7, look_of(Obj::Epic).col, 12);
        if (zoom_ > 0.7f) text(r, sxf(float(c.first) + 0.5f) + 9, syf(float(c.second) + 0.5f) - 4, n, {255, 255, 255});
    }
    for (const MapDoc::Spot& s : d_.spots) {
        if (s.mirrored) mark(s.cell, look_of(Obj::Spot), 5, s.monster);
        else {
            fill_circle(r, sxf(float(s.cell.first)), syf(float(s.cell.second)), 5, look_of(Obj::Spot).col, 12);
            if (zoom_ > 0.7f) text(r, sxf(float(s.cell.first)) + 7, syf(float(s.cell.second)) - 4, s.monster, {255, 255, 255});
        }
    }
}

void MapMaker::map_view() {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const SDL_Rect clip{int(vx_), int(vy_), int(vw_), int(vh_)};
    fill_rect(r, vx_, vy_, vw_, vh_, {12, 14, 22, 255});
    SDL_SetRenderClipRect(r, &clip);
    if (tex_dirty_) rebuild_texture();
    const SDL_FRect dst{sxf(0), syf(0), N * zoom_, N * zoom_};
    SDL_RenderTexture(r, tex_, nullptr, &dst);
    rect(r, dst.x, dst.y, dst.w, dst.h, {230, 230, 240, 255});
    if (grid_lines_ && zoom_ >= 4)
        for (int i = 0; i <= N; i += 1) {
            if (sxf(float(i)) >= vx_ && sxf(float(i)) <= vx_ + vw_) line(r, sxf(float(i)), std::max(vy_, dst.y), sxf(float(i)), std::min(vy_ + vh_, dst.y + dst.h), {0, 0, 0, 50});
            if (syf(float(i)) >= vy_ && syf(float(i)) <= vy_ + vh_) line(r, std::max(vx_, dst.x), syf(float(i)), std::min(vx_ + vw_, dst.x + dst.w), syf(float(i)), {0, 0, 0, 50});
        }
    if (tab_ == 0) draw_sym_axes();  // [U-528]
    if (play_lo_ > 0) rect(r, sxf(float(play_lo_)), syf(float(play_lo_)), sxf(float(N - play_lo_)) - sxf(float(play_lo_)), syf(float(N - play_lo_)) - syf(float(play_lo_)), {255, 230, 120, 230});  // [U-577]
    if (markers_ || tab_ == 1 || tab_ == 2 || tab_ == 4) draw_objects();
    if (tab_ == 4) {
        for (const Problem& p : problems_)
            if (p.at != kNoCell) {
                const float x = sxf(p.at.first + 0.5f), y = syf(p.at.second + 0.5f);
                const Rgba col = p.error ? Rgba{255, 100, 84} : Rgba{255, 208, 84};
                circle(r, x, y, 17, {24, 21, 28});
                circle(r, x, y, 16, col);
                circle(r, x, y, 15, col);
            }
    }
    const bool over = hover(ui, vx_, vy_, vw_, vh_) && !picker_.active() && !saving_;
    const int cx = int(std::floor(cxf(ui.mx))), cy = int(std::floor(cyf(ui.my)));
    if (over) {
        if (ui.wheel != 0) {  // zoom towards the cursor
            const float wx = cxf(ui.mx), wy = cyf(ui.my);
            zoom_ = std::clamp(zoom_ * (1.f + ui.wheel * 0.15f), 0.4f, 24.f);
            cam_x_ += wx - cxf(ui.mx), cam_y_ += wy - cyf(ui.my);
        }
        const bool* ks = SDL_GetKeyboardState(nullptr);
        const SDL_MouseButtonFlags mb = SDL_GetMouseState(nullptr, nullptr);
        const bool mid = (mb & SDL_BUTTON_MMASK) || (ks[SDL_SCANCODE_SPACE] && ui.down);
        if (mid && !panning_) panning_ = true, pan_mx_ = ui.mx, pan_my_ = ui.my;
        if (panning_) {
            cam_x_ -= (ui.mx - pan_mx_) / zoom_, cam_y_ -= (ui.my - pan_my_) / zoom_;
            pan_mx_ = ui.mx, pan_my_ = ui.my;
            ui.clicked = false;
        }
        if (Grid::in_bounds(cx, cy)) {
            const Cell c = cell(cx, cy);
            tip_ = std::format("{}, {}: {}, {} {}, {}", cx, cy, tr(kSurfaceNames[std::min<std::size_t>(std::size_t(c.surface()), std::size(kSurfaceNames) - 1)]), tr("height"), c.elevation(), tr(kWalkNames[std::size_t(c.walk())]));
        }
    }
    if (!(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MMASK) && !(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE] && ui.down)) panning_ = false;
    // ---- what a click does depends on the tab
    if (tab_ == 1 && place_ != Obj::None && over && Grid::in_bounds(cx, cy)) {
        const auto& look = look_of(place_);
        circle(r, sxf(cx + 0.5f), syf(cy + 0.5f), 9, look.col);
        text(r, ui.mx + 12, ui.my + 8, placement_label(), {247, 241, 203});
        if (placements_ && place_ != Obj::Site && (place_ != Obj::SmiteSpot || smite_mirrored_)) {
            const auto m = mirror({cx, cy});
            circle(r, sxf(m.first + .5f), syf(m.second + .5f), 9, with_alpha(look.col, 130));
        }
    }
    if (tab_ == 0 && over && !panning_ && Grid::in_bounds(cx, cy)) {
        const int sz = (tool_ == Tool::Brush || tool_ == Tool::Scatter || tool_ == Tool::Line) ? size_ : 1;
        const int width = tool_ == Tool::Stamp ? stamp_w_ : sz, height = tool_ == Tool::Stamp ? stamp_h_ : sz;
        auto preview = [&](int x, int y, Rgba color) {
            const float bx = sxf(float(x - width / 2)), by = syf(float(y - height / 2));
            if (round_ && sz > 2) circle(r, bx + sz * zoom_ / 2, by + sz * zoom_ / 2, std::max(2.f, sz * zoom_ / 2), color, 28);
            else rect(r, bx, by, std::max(2.f, width * zoom_), std::max(2.f, height * zoom_), color);
        };
        preview(cx, cy, {255, 255, 255, 240});
        if (tool_ != Tool::Copy && tool_ != Tool::Picker) {
            std::vector<CellPt> images;
            sym_images(cx, cy, images);
            for (const auto& [ix, iy] : images) preview(ix, iy, {255, 255, 255, 155});
        }
        if (ui.clicked && cx >= play_lo_ && cy >= play_lo_ && cx < N - play_lo_ && cy < N - play_lo_) {
            ui.clicked = false;
            if (tool_ == Tool::Picker) {
                const Cell picked = cell(cx, cy);
                tool_ = Tool::Brush;
                if (layer_ != Layer::Preset) value_ = value_of(picked);
                else {
                    // Prefer a named preset. A custom combination of layers
                    // that none reproduces is kept as a one-cell stamp.
                    tool_ = Tool::Stamp;
                    for (std::size_t k = 0; k + 1 < std::size(kPresets); ++k) {
                        Cell candidate;
                        kPresets[k].apply(candidate);
                        if (candidate.raw() != picked.raw()) continue;
                        preset_ = int(k);
                        tool_ = Tool::Brush;
                        break;
                    }
                    if (tool_ == Tool::Stamp) {
                        sx_ = cx, sy_ = cy;
                        copy_area(cx, cy);
                    }
                }
            } else if (tool_ == Tool::Copy) {
                stroke_ = true;
                sx_ = cx, sy_ = cy;
            } else if (tool_ == Tool::Stamp) {
                paste_area(cx, cy);
            } else if (tool_ == Tool::Fill) {
                push_undo();
                fill_op(cx, cy);
                check_map();
            } else {
                push_undo();
                stroke_ = true;
                sx_ = cx, sy_ = cy;
                if (tool_ == Tool::Brush || tool_ == Tool::Scatter) brush(cx, cy);
            }
        }
    }
    if (tab_ == 0 && stroke_) {
        if (ui.down && over && Grid::in_bounds(cx, cy) && (sx_ != cx || sy_ != cy) && (tool_ == Tool::Brush || tool_ == Tool::Scatter)) {
            line_op(sx_, sy_, cx, cy);
            sx_ = cx, sy_ = cy;
        }
        if (tool_ == Tool::Rect || tool_ == Tool::Copy) rect(r, sxf(float(std::min(sx_, cx))), syf(float(std::min(sy_, cy))), float(std::abs(cx - sx_) + 1) * zoom_, float(std::abs(cy - sy_) + 1) * zoom_, {255, 255, 255, 230});
        if (tool_ == Tool::Line) line(r, sxf(float(sx_)), syf(float(sy_)), sxf(float(cx)), syf(float(cy)), {255, 255, 255, 230});
        if (!ui.down) {
            if (tool_ == Tool::Copy) copy_area(std::clamp(cx, 0, N - 1), std::clamp(cy, 0, N - 1));
            if (tool_ == Tool::Rect) rect_op(sx_, sy_, std::clamp(cx, 0, N - 1), std::clamp(cy, 0, N - 1));
            if (tool_ == Tool::Line) line_op(sx_, sy_, std::clamp(cx, 0, N - 1), std::clamp(cy, 0, N - 1));
            stroke_ = false;
            check_map();
        }
    }
    if ((tab_ == 1 || tab_ == 2) && !panning_) {
        if (win.escape && !picker_.active() && !saving_) place_ = Obj::None;
        const CellPt at{std::clamp(cx, 0, N - 1), std::clamp(cy, 0, N - 1)};
        if (over && ui.rclicked && drag_ == Obj::None) {
            Obj k = Obj::None;
            int i = 0, j = 0;
            if (object_at(ui.mx, ui.my, k, i, j)) remove_object(k, i, j);
            ui.rclicked = false;
        }
        if (over && ui.clicked && Grid::in_bounds(cx, cy)) {
            ui.clicked = false;
            Obj k = Obj::None;
            int i = 0, j = 0;
            if (tab_ == 1 && place_ != Obj::None) {
                place_object(at);
            } else if (object_at(ui.mx, ui.my, k, i, j)) {
                push_undo();
                drag_ = k, drag_i_ = i, drag_j_ = j;
                if (tab_ == 1 && placements_) focus_kind_ = k, focus_i_ = i;
            } else if (tab_ == 2) {
                add_point(at);
            }
        }
        if (drag_ != Obj::None) {
            if (ui.down) move_object(drag_, drag_i_, drag_j_, at);
            else {
                drag_ = Obj::None;
                check_map();
            }
        }
    }
    SDL_SetRenderClipRect(r, nullptr);
    rect(r, vx_, vy_, vw_, vh_, {90, 90, 110, 255});
}

// [U-775] Every canvas command sits outside the paint area. The old
// overlay buttons also painted or placed an object under the cursor.
void MapMaker::view_bar() {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    const float gap = 4;
    const int count = view_turn_ == 0 ? 7 : 9;
    const float unit = std::min(106.f, (vw_ + gap) / float(count));
    float x = vx_;
    auto action = [&](const std::string& label, bool active = false, bool enabled = true, int units = 1) {
        const float width = unit * float(units);
        x += width;
        return button(r, ui, x - width, 44, width - gap, 32, label, active, enabled);
    };
    if (hover(ui, x, 44, unit * 2, 32)) tip_ = tr("Ctrl+Z to undo · Ctrl+Y to redo");
    if (action(tr("Undo"), false, !undo_.empty())) history(false);
    if (action(tr("Redo"), false, !redo_.empty())) history(true);
    if (action(tr("Whole map"))) fitted_ = false;
    if (action(tr("Turn left"))) turn_view(-1);
    if (action(tr("Turn right"))) turn_view(1);
    if (action(tr("Markers"), markers_, tab_ == 0 || tab_ == 3)) markers_ = !markers_;
    if (hover(ui, x, 44, unit, 32)) tip_ = tr("V opens the 3D preview at the centre of this view.");
    if (action(tr("3D preview"), false, !stroke_ && !sizing_ && drag_ == Obj::None && !file_choice_)) inspect_requested_ = true;
    if (count == 9) {
        if (hover(ui, x, 44, unit * 2, 32)) tip_ = tr("The map itself is turned this way: everyone starts with this view");
        if (action(tr("Make this view the map's default"), true, true, 2)) {
            view_turn_ = 0;
            undo_.clear(), redo_.clear();
            dirty_ = true;
        }
    }
    const float space = vx_ + vw_ - x - 8;
    if (space > 58) text_fit(r, x + 5, 54, d_.name, space, {127, 216, 208}, 1.3f);
}

// [U-775] Inspect the draft as it would be saved, including unsaved edits.
// No worker or GPU allocations survive returning to the flat editor.
bool MapMaker::inspect() {
    using Inspection = makers::MapInspection;
    Ui& ui = win.ui;
    SDL_Renderer* r = win.ren();
    if (!inspection_) {
        inspect_requested_ = false;
        if (d_.cells.size() != std::size_t(N) * N) return false;
        MapDoc draft = d_;
        rotate_doc(draft, -view_turn_);
        inspection_ = std::make_unique<Inspection>(draft);
        const auto [x, z] = Inspection::turn(cam_x_, cam_y_, -view_turn_);
        inspection_->focus(x, z);
        inspection_->styling = SDL_getenv("EM_MAP_STYLE") != nullptr;  // [U-775] preview check
        inspection_->yaw -= view_turn_ * Inspection::quarter;
        panning_ = false;
        ui.focus = ui.drag = ui.num_id = -1;
        if (tex_dirty_) rebuild_texture();
    }
    Inspection& scene = *inspection_;
    const bool modal = picker_.active();
    const makers::ModalInput input(ui, modal);
    const float panel = std::min(win.w * .34f, 392.f), w = panel - 28;
    const SDL_FRect view{panel, 46, std::max(1.f, win.w - panel - 6), std::max(1.f, win.h - 102)};
    fill_rect(r, 0, 0, win.w, 40, chrome::indigo);
    fill_rect(r, 0, 42, panel - 5, win.h - 94, chrome::indigo);
    chrome::rule(r, 12, 41, win.w - 24);
    const float cmd = std::min(190.f, win.bar_end() * .32f);
    const bool back = button(r, ui, 10, 7, cmd, 29, tr("Back to editor"));
    const bool paint = button(r, ui, 15 + cmd, 7, cmd, 29, tr("Edit here"), true);
    if (back || paint || (win.escape && !modal)) {
        if (paint) {
            const auto [cx, cy] = Inspection::turn(scene.x, scene.z, view_turn_);
            cam_x_ = cx, cam_y_ = cy;
            zoom_ = std::clamp(std::max(zoom_, 6.f), 6.f, 24.f);
            fitted_ = true;
            tab_ = 0, scroll_ = scroll_max_ = 0;
        }
        win.escape = false;
        return false;
    }
    text_fit(r, 28 + cmd * 2, 15, d_.name, win.bar_end() - 34 - cmd * 2, {254, 211, 140}, 1.65f);
    const float toggle = std::min(w * .46f, 148.f);
    text_fit(r, 12, 58, tr("3D preview"), w - toggle - 10, {255, 215, 151}, 2.f);
    if (button(r, ui, 12+w-toggle, 51, toggle, 26, scene.styling ? tr("Overview") : tr("Map style"), scene.styling))
        scene.styling = !scene.styling, scene.confirm_until = 0;
    float y = 110;
    const float size = scene.styling ? 0.f : std::min(w, win.h - 398);
    if (scene.styling) {
        const auto previous = scene.appearance;
        const std::string own = d_.pack.empty() ? "map_" + map_id_of(d_.name) : d_.pack;
        const bool can_save = own.starts_with("map_") && own.size() > 4 && Inspection::folder(own);
        const auto path = fs::path("resourcepacks") / own / "textures/landscape.txt";
        text_fit(r, 12, 86, tr("Preview changes live. Save separately from the map."), w, {172, 212, 221});
        constexpr const char* labels[] = {"Terrain paint", "Foliage motion", "Water motion", "Cast shadows"};
        for (int i = 0; i < 4; ++i) {
            slider(r, ui, 59400 + i, 12, y, w, scene.appearance[std::size_t(i)], 0, 100, tr(labels[i]));
            y += 26;
        }
        const float col = (w-6)/2;
        if (button(r, ui, 12, y, col, 27, tr("Revert style"))) scene.appearance = scene.initial;
        if (button(r, ui, 18+col, y, col, 27, tr("Copy style")))
            scene.feedback = SDL_SetClipboardText(scene.settings_text().c_str()) ? tr("Style copied") : tr("Copy failed");
        if (previous != scene.appearance) scene.feedback.clear(), scene.confirm_until = 0;
        y += 33;
        const bool armed = win.now_s < scene.confirm_until;
        if (button(r, ui, 12, y, w, 28, armed ? tr("Confirm style replacement") : tr("Save map style"), armed, can_save)) {
            std::error_code ec;
            if (fs::exists(path, ec) && !armed) {
                scene.confirm_until = win.now_s + 4;
                scene.feedback = path.generic_string();
            } else {
                scene.confirm_until = 0;
                fs::create_directories(path.parent_path(), ec);
                const fs::path tmp = path.string() + ".tmp-" + std::to_string(SDL_GetTicksNS());
                std::ofstream out(tmp, std::ios::binary);
                out << scene.settings_text();
                out.close();
                if (out && !ec) fs::rename(tmp, path, ec);
                if (out && !ec) {
                    if (d_.pack.empty()) d_.pack = own, dirty_ = true;
                    if (own == scene.pack) scene.initial = scene.appearance;
                    scene.feedback = trf("Style saved to {}", path.generic_string());
                } else scene.feedback = trf("could not write {}", path.generic_string());
            }
        }
        y += 35;
        const std::string info = !scene.feedback.empty() ? scene.feedback : can_save ? path.generic_string() : tr("Use Copy style for a shared pack.");
        text_fit(r, 12, y, info, w, {148, 212, 208});
        y += 24;
    }
    const SDL_FRect mini{12 + (w - size) / 2, y, size, size};
    if (size >= 60) {
        text_fit(r, 12, 84, tr("Click the map to move the camera."), w, {192, 219, 232}, 1.28f);
        SDL_RenderTexture(r, tex_, nullptr, &mini);
        rect(r, mini.x, mini.y, size, size, {91, 158, 163});
        // Small targets on the overview snap to their actual cell centres.
        const bool pick = ui.clicked && hover(ui, mini.x, mini.y, size, size);
        auto [cx, cz] = Inspection::turn((ui.mx - mini.x) * N / size, (ui.my - mini.y) * N / size, -view_turn_);
        float best = 6;
        for (const auto& [at, id] : scene.landmarks()) {
            const auto [sx, sy] = Inspection::turn(at.first + .5f, at.second + .5f, view_turn_);
            const float dx = mini.x + sx * size / N, dy = mini.y + sy * size / N;
            circle(r, dx, dy, 3, {12, 20, 32});
            circle(r, dx, dy, 2, id.ends_with("_fire") ? Rgba{253, 157, 97} : Rgba{152, 229, 188});
            if (const float d = std::hypot(dx - ui.mx, dy - ui.my); pick && d < best) {
                best = d;
                cx = at.first + .5f, cz = at.second + .5f;
            }
        }
        if (pick) {
            scene.focus(cx, cz);
            ui.clicked = false;
        }
        y += size + 12;
    }
    const bool over = hover(ui, view.x, view.y, view.w, view.h);
    if (over) {
        if (ui.wheel) scene.zoom(ui.wheel);
        if (ui.clicked) panning_ = true, pan_mx_ = ui.mx, pan_my_ = ui.my, ui.clicked = false;
    }
    if (!ui.down || !over) panning_ = false;
    if (panning_) {
        const float dx = ui.mx - pan_mx_, dy = ui.my - pan_my_;
        if (SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_SPACE]) {
            const float scale = scene.distance / (view.h * kCellUnits), across = dx * scale, along = dy * scale / std::sin(scene.pitch);
            scene.focus(scene.x + std::sin(scene.yaw) * across + std::cos(scene.yaw) * along,
                        scene.z - std::cos(scene.yaw) * across + std::sin(scene.yaw) * along);
        } else {
            scene.yaw -= dx * .008f;
            scene.pitch = std::clamp(scene.pitch + dy * .006f, .43f, 1.47f);
        }
        pan_mx_ = ui.mx, pan_my_ = ui.my;
    }
    const float third = (w - 8) / 3;
    auto row = [&](int i, const std::string& name, bool on = false, bool enabled = true) {
        return button(r, ui, 12 + i * (third + 4), y, third, 28, name, on, enabled);
    };
    if (row(0, tr("Turn left"))) scene.yaw -= Inspection::quarter * .5f;
    if (row(1, tr("Reset view"))) {
        scene.yaw = -(view_turn_ + 1) * Inspection::quarter;
        scene.pitch = .87f, scene.distance = 2200;
        const auto [cx, cz] = Inspection::turn(cam_x_, cam_y_, -view_turn_);
        scene.focus(cx, cz);
    }
    if (row(2, tr("Turn right"))) scene.yaw += Inspection::quarter * .5f;
    y += 34;
    if (row(0, tr("Zoom out"))) scene.zoom(-1);
    if (row(1, tr("Scenery"), scene.scenery)) scene.scenery = !scene.scenery;
    if (row(2, tr("Zoom in"))) scene.zoom(1);
    y += 40;
    if (row(0, tr("Noon"), scene.light == 0)) scene.light = 0;
    if (row(1, tr("Dusk"), scene.light == 1)) scene.light = 1;
    if (row(2, tr("Night"), scene.light == 2)) scene.light = 2;
    y += 36;
    if (button(r, ui, 12, y, w, 28, trf("Preview pack · {}", scene.pack))) {
        std::vector<Pick> packs;
        const std::string own = d_.pack.empty() ? "map_" + map_id_of(d_.name) : d_.pack;
        if (Inspection::folder(own)) packs.push_back({tr("Map pack"), own, own});
        for (const std::string& name : pack_folders())
            if (Inspection::folder(name) && name != own) packs.push_back({name, name, {}});
        if (packs.empty()) packs.push_back({"default", "default", {}});
        picker_.open(win, tr("Preview only · missing files use default"), std::move(packs),
                     [this](const std::string& pack) { inspection_->select_pack(pack); });
    }
    y += 34;
    if (button(r, ui, 12, y, w, 28, trf("Map picture · {}%", d_.ground_picture), scene.picture && d_.ground_picture > 0, d_.ground_picture > 0))
        scene.picture = !scene.picture;
    y += 40;
    if (size >= 60) {
        const auto [cx, cy] = Inspection::turn(scene.x, scene.z, view_turn_);
        const float mx = mini.x + cx * size / N, my = mini.y + cy * size / N;
        const float a = scene.yaw + view_turn_ * Inspection::quarter;
        circle(r, mx, my, 7, {13, 30, 43}, 24);
        circle(r, mx, my, 6, {255, 231, 125}, 24);
        line(r, mx, my, mx + 15 * std::cos(a), my + 15 * std::sin(a), {255, 231, 125});
    }
    SDL_Texture* image = scene.render(r, view.w, view.h, win.now_s);
    if (!image || !SDL_RenderTexture(r, image, nullptr, &view)) {
        SDL_Log("map maker 3D: %s", SDL_GetError());
        status_ = tr("3D preview unavailable. You can keep editing in 2D.");
        return false;
    }
    rect(r, view.x, view.y, view.w, view.h, {88, 139, 154});
    const float mx = view.x + view.w / 2, my = view.y + view.h / 2;
    circle(r, mx, my, 5, {10, 17, 26, 220}, 20);
    circle(r, mx, my, 4, {255, 235, 155, 230}, 20);
    const auto [cx, cy] = Inspection::turn(scene.x, scene.z, view_turn_);
    text_fit(r, 12, y, trf("Cell {}, {} · height {}", int(cx), int(cy), scene.elevation()), w, {230, 235, 228}, 1.3f);
    const std::string material = scene.material();
    text_fit(r, 12, y + 22, material.empty() ? tr("Missing ground texture") : material, w, {120, 213, 203}, 1.12f);
    const std::string note = scene.picture_missing ? tr("Map picture missing or unreadable. Showing ground materials.") :
        scene.pending ? tr("Loading scenery…") : tr("Preview only · nearby scenery and buildings · no units or match effects");
    makers::editor_footer(win, tr("Drag to turn and tilt · Space + drag to move · Wheel to zoom · Esc to return"), note);
    if (picker_.active()) {
        input.restore(ui);
        picker_.draw(win);
    }
    return true;
}

// [U-775] Scroll and clip all five tabs, including small windows. Keep
// shortcuts to the individual rules fixed above the long settings page.
void MapMaker::panel(float x, float y, float w) {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    if (tab_ == 3) {
        if (button(r, ui, x, y, w, 28, tr("Find a rule or jump to a section"))) {
            open_picker(tr("Settings"), anchors_, [this](const std::string& v) { scroll_ = std::stof(v); });
        }
        y += 34;
    }
    if (tab_ == 1) {
        for (int i = 0; i < 2; ++i)
            if (button(r, ui, x + i * w / 2, y, w / 2 - 4, 28, i ? tr("Temple and Smite") : tr("Map objects"), placements_ == bool(i)) && placements_ != bool(i)) {
                placements_ = bool(i);
                place_ = focus_kind_ = Obj::None;
                scroll_ = scroll_max_ = 0;
            }
        y += 34;
    }
    const float height = win.h - 56 - y;
    const bool over = hover(ui, 0, y, panel_w(), height);
    if (over) scroll_ -= ui.wheel * 52;
    scroll_ = std::clamp(scroll_, 0.f, scroll_max_);
    const SDL_Rect clip{int(x - 8), int(y), int(w + 16), int(height)};
    SDL_SetRenderClipRect(r, &clip);
    const bool click = ui.clicked;
    if (!over) ui.clicked = false;
    if (tab_ == 0) tab_paint(x, y, w);
    else if (tab_ == 1) tab_objects(x, y, w);
    else if (tab_ == 2) tab_lanes(x, y, w);
    else if (tab_ == 3) tab_settings(x, y, w);
    else tab_check(x, y, w);
    if (!over) ui.clicked = click;
    SDL_SetRenderClipRect(r, nullptr);
    makers::scroll_mark(r, panel_w() - 9, y, height, scroll_, scroll_max_);
}

// [U-775] Insert on the closest segment, keeping the two endpoints fixed.
void MapMaker::add_point(CellPt at) {
    if (d_.lanes.empty()) return;
    auto& lane = d_.lanes[std::size_t(lane_)];
    if (lane.size() >= 64) {
        status_ = tr("A lane can have up to 64 points.");
        return;
    }
    std::size_t pos = lane.size();
    if (insert_point_) {
        double best = 2 * N;
        for (std::size_t i = 1; i < lane.size(); ++i) {
            const auto [x, y] = lane[i - 1];
            const double dx = lane[i].first - x, dy = lane[i].second - y;
            const double t = std::clamp(((at.first - x) * dx + (at.second - y) * dy) / std::max(1., dx * dx + dy * dy), 0., 1.);
            const double dist = std::hypot(at.first - x - dx * t, at.second - y - dy * t);
            if (dist < best) pos = i, best = dist;
        }
    }
    push_undo();
    lane.insert(lane.begin() + std::ptrdiff_t(pos), at);
    check_map();
}

// ---------------------------------------------------------------- the bar on top
void MapMaker::toolbar() {
    SDL_Renderer* r = win.ren();
    Ui& ui = win.ui;
    float x = makers::editor_header(win, tr("Map maker"));
    const float k = std::clamp((win.bar_end() - x - 24) / 800, 0.2f, 1.f);  // [U-596] never under the language / Back buttons
    if (button(r, ui, x, 8, 80 * k, 28, tr("New"))) choose_map(true);
    x += 80 * k + 4;
    if (button(r, ui, x, 8, 80 * k, 28, tr("Open"))) choose_map(false);
    x += 80 * k + 4;
    if (hover(ui, x, 8, 170 * k, 28)) tip_ = tr("A new map beside the old one: nothing is overwritten");
    if (button(r, ui, x, 8, 170 * k, 28, dirty_ || file_id_.empty() ? tr("Save as new *") : tr("Save as new"), dirty_)) {
        saving_ = true;
        save_name_ = file_id_.empty() ? d_.name : d_.name + " 2";
        ui.focus = 98;
    }
    x += 170 * k + 4;
    const bool can_over = !file_id_.empty();
    if (can_over && hover(ui, x, 8, 170 * k, 28)) tip_ = from_builtin_ ? tr("Replaces the built-in map on this computer and on servers you host; remove the file to get the original back") : tr("Writes over the file you opened");
    if (button(r, ui, x, 8, 170 * k, 28, overwrite_armed_ > 0 ? tr("Click again to overwrite") : tr("Overwrite"), overwrite_armed_ > 0, can_over)) {
        if (overwrite_armed_ > 0) overwrite_armed_ = 0, overwrite();
        else overwrite_armed_ = 240;
    }
    if (overwrite_armed_ > 0) --overwrite_armed_;
    x += 170 * k + 4;
    if (hover(ui, x, 8, 170 * k, 28)) tip_ = tr("Unsaved work is tested as a new copy.");
    if (button(r, ui, x, 8, 170 * k, 28, tr("Test in practice"))) {
        // [U-775] Testing must never silently replace a map or exit after a failed save.
        if (dirty_ || file_id_.empty()) {
            save_new(d_.name);
            if (dirty_ || file_id_.empty()) return;
        }
        if (win.embedded()) {  // [U-529] the same window goes straight into practice
            win.exit.practice_map = file_id_;
            win.leave();
        } else {
            const char* base = SDL_GetBasePath();
            const std::string exe = (fs::path(base ? base : "") / "elemental_moba").string();
            const char* args[] = {exe.c_str(), "--practice-map", file_id_.c_str(), nullptr};
            if (SDL_Process* p = SDL_CreateProcess(args, false)) SDL_DestroyProcess(p);
            else status_ = SDL_GetError();
        }
    }
    x += 170 * k + 4;
    if (button(r, ui, x, 8, 130 * k, 28, tr("Create set"))) sets_.open(win,creator::Kind::Map);
    if (button(r, ui, win.w - 120, 8, 110, 28, std::format("{}: {}", tr("Language"), loc::current()))) loc::load(tool::next_language(loc::current()));
    const char* const tabs[] = {"Terrain", "Objects", "Lanes", "Settings", "Check"};
    float tx = 14;
    const float tw = std::min(118.f, (panel_w() - 28 - 4 * 4) / 5);  // [U-596] all five tabs over the left panel
    for (int i = 0; i < 5; ++i) {
        std::string lab = tr(tabs[i]);
        if (i == 4 && !problems_.empty()) lab += std::format(" ({})", problems_.size());
        if (chrome::tab(r, ui, tx, 44, tw, 32, lab, tab_ == i)) {
            tab_ = i, scroll_ = scroll_max_ = 0;
            ui.focus = ui.drag = ui.num_id = -1;
            if (i == 4) check_map();
        }
        tx += tw + 4;
    }
}

void MapMaker::frame() {
    Ui& ui = win.ui;
    tip_.clear();
    if (!ui.down) sizing_ = false;
    if (!stroke_ && !sizing_) play_lo_ = checked_border_;  // [U-778] reuse the last validation
    file_choice_.poll([this](const auto& what, const auto& path) { got_file(what, path); });
    if (inspection_ || (inspect_requested_ && !picker_.active() && !saving_)) {
        if (inspect()) return;
        inspection_.reset();
        picker_ = {};  // the GPU may have become unavailable with the pack chooser open
        ui.focus = ui.drag = ui.num_id = -1;
        panning_ = ui.clicked = ui.rclicked = false;
        ui.wheel = 0;
    }
    const bool modal = picker_.active() || saving_;
    const makers::ModalInput input(ui, modal);
    const float panel = panel_w();
    SDL_Renderer* r = win.ren();
    fill_rect(r, 0, 42, panel - 5, win.h - 92, chrome::indigo);
    const float previous_fit = std::min(vw_, vh_) / float(N) * 0.96f;
    vx_ = panel, vy_ = 82, vw_ = std::max(1.f, win.w - panel - 6), vh_ = std::max(1.f, win.h - vy_ - 56);
    if (zoom_ == previous_fit) zoom_ = std::min(vw_, vh_) / float(N) * 0.96f;
    toolbar();
    view_bar();
    if (!fitted_) {  // the whole map at the start
        cam_x_ = cam_y_ = float(N) / 2;
        fitted_ = true;
        zoom_ = std::min(vw_, vh_) / float(N) * 0.96f;
    }
    map_view();
    this->panel(14, 84, panel - 28);
    if (tip_.empty()) tip_ = tr("Wheel = zoom. Middle button or Space + drag = move.");
    const std::string summary = trf("{} × {}   ·   {}v{}   ·   {} lanes", N - 2 * play_lo_, N - 2 * play_lo_, d_.team_size, d_.team_size, d_.lanes.size());
    const auto identity = trf("Map: {}   Saved as: {}", d_.name, file_id_.empty() ? tr("not saved yet") : file_id_);
    makers::editor_footer(win, tip_, status_.empty() ? identity : status_, summary);
    if (saving_) {
        input.restore(ui);
        const float dw = 520, dx = (win.w - dw) / 2, dy = win.h / 2 - 90;
        makers::dialog(win, dx, dy, dw, 170, tr("Save as a new map"));
        text_field(r, ui, 98, dx + 16, dy + 62, dw - 32, save_name_, tr("Name of the new map"));
        if (button(r, ui, dx + 16, dy + 110, 200, 36, tr("Save")) || ui.enter) {
            saving_ = false;
            ui.focus = -1;
            save_new(save_name_);
        }
        if (button(r, ui, dx + 226, dy + 110, 140, 36, tr("Close")) || win.escape) {
            saving_ = false;
            ui.focus = -1;
        }
    } else if (picker_.active()) {
        input.restore(ui);
        picker_.draw(win);
    }
}

}  // namespace

namespace em::makers {

int map_main(int argc, char** argv) {
    tool::go_to_game_folder();
    std::string open;
    int start_tab = 0;
    bool preview = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--tab" && i + 1 < argc) start_tab = std::atoi(argv[++i]);
        else if (a == "--preview") preview = true;
        else open = a;
    }
    loc::load(tool::language_of_game());
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init: {}", SDL_GetError());
        return 1;
    }
    load_standalone_content();
    {
        auto maker = std::make_unique<MapMaker>();
        if (!maker->init(open)) {
            SDL_Quit();
            return 1;
        }
        maker->start_at(start_tab, preview);
        maker->run();
    }
    SDL_Quit();
    return 0;
}

// [U-529] inside the window of the game
tool::ToolExit map_embedded(SDL_Window* win, SDL_Renderer* ren, const std::string& open) {
    auto maker = std::make_unique<MapMaker>();
    maker->win.attach(win, ren);
    if (!maker->init(open)) return {};
    maker->run();
    return maker->win.exit;
}

}  // namespace em::makers
