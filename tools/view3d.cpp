// [U-667] em_view3d: the 3D renderer alone (src/render3d, docs/RENDER3D.md). The default map's real terrain (the game's own map code),
// its turrets / inhibitors / nexuses, rocks and trees as instanced models, and N animated champions from .glb files.
//
//   em_view3d [--units N] [--trees N] [--quality 0..3] [--cam 0..4] [--size WxH] [--hour H] [--fog] [--novsync] [--at X,Y] [--zoom Z]
//             [--frames N] [--shot file.png] [--pack resourcepacks/default]
//
// Keys: 1 classic, 2 the map turns, 3 behind, 4 first person, 5 free (WASD, right mouse = look, Space / C = up / down);
// --at X,Y = the crowd's middle (cells; the trees nearest to it are placed). Q / E turn, the wheel zooms, T = one hour later, F = fog of war test, M = MSAA, click = pick a unit, Esc = quit.
// --frames N: run N frames (vsync off), print the mean frame time, quit. --shot: save the picture after --frames (default 90).
// (A run through the shared test lock: rule 18.)
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <print>
#include <random>
#include <string>
#include <vector>

#include "client/sprites.hpp"  // kUnitsPerMetre
#include "game/world.hpp"
#include "render3d/renderer.hpp"

using namespace em;
using namespace em::r3d;

namespace {

struct Unit3 {
    float hx, hz;           // home (units)
    float x, z, yaw = 0;    // now
    float radius = 0, phase = 0, speed = 0;
    AnimState anim;
    std::uint8_t team[4];
    bool picked = false;
};

std::string arg(int argc, char** argv, std::string_view name, std::string def = "") {
    for (int i = 1; i + 1 < argc; ++i)
        if (argv[i] == name) return argv[i + 1];
    return def;
}
bool flag(int argc, char** argv, std::string_view name) {
    for (int i = 1; i < argc; ++i)
        if (argv[i] == name) return true;
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    const int n_units = std::stoi(arg(argc, argv, "--units", "24")), n_trees = std::stoi(arg(argc, argv, "--trees", "5000"));
    int quality = std::stoi(arg(argc, argv, "--quality", "2")), mode = std::stoi(arg(argc, argv, "--cam", "0"));
    const int frames = std::stoi(arg(argc, argv, "--frames", "0"));
    const std::string shot = arg(argc, argv, "--shot"), pack = arg(argc, argv, "--pack", "resourcepacks/default");
    int W = 1920, H = 1080;
    std::sscanf(arg(argc, argv, "--size", "1920x1080").c_str(), "%dx%d", &W, &H);
    float hour = std::stof(arg(argc, argv, "--hour", "11"));
    int at_x = 256, at_y = 256;
    std::sscanf(arg(argc, argv, "--at", "256,256").c_str(), "%d,%d", &at_x, &at_y);
    bool fog = flag(argc, argv, "--fog");
    const bool novsync = flag(argc, argv, "--novsync") || frames > 0 || !shot.empty() || SDL_getenv("EM_NO_VSYNC");

    // ---- the window: SDL's GPU renderer on Vulkan, like the game
    if (!SDL_Init(SDL_INIT_VIDEO)) return std::println("SDL: {}", SDL_GetError()), 1;
#if !defined(__APPLE__)
    SDL_SetHint(SDL_HINT_GPU_DRIVER, "vulkan");
#endif
    SDL_Window* win = SDL_CreateWindow("em_view3d", W, H, 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, "gpu") : nullptr;
    if (!ren) return std::println("no GPU renderer: {}", SDL_GetError()), 1;
    SDL_SetRenderVSync(ren, novsync ? 0 : 1);
    Renderer r3;
    if (!r3.init(ren)) return std::println("3D renderer: {}", SDL_GetError()), 1;
    r3.set_quality(quality);

    // ---- the game's own default map: its terrain and buildings
    World world{MatchConfig{}};
    r3.set_ground(pack + "/textures");
    r3.set_terrain(world.grid);
    const Terrain& ter = r3.terrain();
    const std::string dir = pack + "/models3d/";
    const int m_champ = r3.load_model(dir + "ashen_duelist.glb"), m_turret = r3.load_model(dir + "turret_fire.glb");
    const int m_tree = r3.load_model(dir + "tree.glb"), m_rock = r3.load_model(dir + "rock_0.glb");
    if (m_champ < 0 || m_turret < 0 || m_tree < 0 || m_rock < 0) return std::println("models: {}", SDL_GetError()), 1;
    const ModelData& champ = *r3.model(m_champ);
    std::println("champion: {} vertices, {} triangles, {} joints, clips:", champ.vertices.size(), champ.indices.size() / 3, champ.joints.size());
    for (const Clip& c : champ.clips) std::println("  {} {:.2f} s, {} channels", c.name, c.duration, c.channels.size());
    const float k_champ = kUnitsPerMetre * terrain_scale(), k_struct = kUnitsPerMetre * structure_scale();
    const auto ground = [&](float x, float z) { return Vec3{x, ter.height(x, z), z}; };

    struct Still { int model; Instance inst; };
    std::vector<Still> stills;
    const std::uint8_t kFire[4] = {200, 50, 30, 255}, kEarth[4] = {40, 150, 60, 255};
    for (const Unit& u : world.units)  // the buildings (phase A has one building model: every kind is a turret for now)
        if (u.kind == UnitKind::Turret || u.kind == UnitKind::Inhibitor || u.kind == UnitKind::Nexus) {
            const float x = float(u.x / kSub), z = float(u.y / kSub), big = u.kind == UnitKind::Nexus ? 1.5f : 1.f;
            Instance in{place(ground(x, z), u.team == Team::FireNation ? 0.f : 3.14159f, k_struct * big), {1, 1, 1, 1}, {}};
            std::copy_n(u.team == Team::FireNation ? kFire : kEarth, 4, in.team);
            stills.push_back({m_turret, in});
        }
    const int n_buildings = int(stills.size());
    // trees: the cells the game stands a tree model on, nearest to the middle first; rocks: every stone ridge cell
    std::vector<std::pair<float, std::pair<int, int>>> tree_cells;
    int n_rocks = 0;
    for (int y = 0; y < kGridSize; ++y)
        for (int x = 0; x < kGridSize; ++x) {
            const Cell c = world.grid.at(x, y);
            const float wx = float(x * kCellUnits + 16), wz = float(y * kCellUnits + 16);
            const std::uint32_t h = std::uint32_t(x) * 73'856'093u ^ std::uint32_t(y) * 19'349'663u;
            if (c.tree() == Tree::Alive && (x * 7 + y * 13) % 3 == 0) tree_cells.push_back({std::hypot(float(x - at_x), float(y - at_y)), {x, y}});
            else if (c.walk() == Walk::Blocked && c.surface() == Surface::Stone && c.elevation() >= 1 && c.wall() == Wall::Stone) {
                const float hgt = (46 + float(h % 30)) * (1 + terrain_scale()) / 2;  // (the game's rock_size: units)
                stills.push_back({m_rock, {place(ground(wx, wz), float(h % 628) / 100.f, hgt), {1, 1, 1, 1}, {}}});
                ++n_rocks;
            }
        }
    std::ranges::sort(tree_cells);
    for (std::size_t i = 0; i < tree_cells.size() && int(i) < n_trees; ++i) {
        const auto [x, y] = tree_cells[i].second;
        const float k = (0.9f + float((x * 31 + y * 17) % 5) * 0.08f) * terrain_scale() * kUnitsPerMetre * 0.5f;
        stills.push_back({m_tree, {place(ground(float(x * kCellUnits + 16), float(y * kCellUnits + 16)), float((x * 13 + y * 7) % 628) / 100.f, k), {1, 1, 1, 1}, {}}});
    }
    std::println("map: {} buildings, {} rocks, {} trees (of {} tree spots)", n_buildings, n_rocks, std::min<int>(n_trees, int(tree_cells.size())), tree_cells.size());
    for (const Unit& u : world.units)
        if (u.kind == UnitKind::Turret && u.team == Team::FireNation) std::print(" turret at {},{}", u.x / kSub / kCellUnits, u.y / kSub / kCellUnits);
    std::println("");

    // ---- the champions: a crowd in the middle of the map, some walking in circles, the others idle / attacking / casting / dying
    std::vector<Unit3> units(std::size_t(std::max(0, n_units)));
    std::mt19937 rng(7);
    const int side = int(std::ceil(std::sqrt(float(n_units))));
    const int c_idle = champ.clip("idle"), c_walk = champ.clip("walk"), c_attack = champ.clip("attack"), c_cast = champ.clip("cast"), c_death = champ.clip("death");
    for (int i = 0; i < n_units; ++i) {
        Unit3& u = units[std::size_t(i)];
        u.hx = float(at_x * kCellUnits) + float(i % side - side / 2) * 190.f, u.hz = float(at_y * kCellUnits) + float(i / side - side / 2) * 190.f;
        u.x = u.hx, u.z = u.hz, u.yaw = float(rng() % 628) / 100.f, u.phase = float(rng() % 628) / 100.f;
        std::copy_n(i % 2 ? kEarth : kFire, 4, u.team);
        const int pick = int(rng() % 10);
        const double now0 = -double(rng() % 1000) / 1000.0;  // (not all in step)
        if (pick < 4) u.radius = 60.f + float(rng() % 60), u.speed = 340.f, u.anim.play(c_walk, now0);
        else if (pick < 6) u.anim.play(c_idle, now0);
        else if (pick < 8) u.anim.play(c_attack, now0);
        else if (pick < 9) u.anim.play(c_cast, now0);
        else u.anim.play(c_death, now0, false);
    }

    // ---- the loop
    CamInput ci;
    ci.zoom = std::stof(arg(argc, argv, "--zoom", "0.85")), ci.body = terrain_scale(), ci.pitch = 0.35f, ci.yaw = -1.5708f;
    ci.eye = {float(at_x * kCellUnits), 1400.f, float(at_y * kCellUnits) + 1600.f};
    // picking: the nearest champion body the ray through a window point meets (it is drawn brighter)
    const auto pick = [&](float wx, float wy) {
        int out_w = W, out_h = H;
        SDL_GetCurrentRenderOutputSize(ren, &out_w, &out_h);
        const Camera cam = make_camera(CamMode(mode), ci, float(out_w), float(out_h));
        const Ray ray = cam.ray(wx * float(out_w) / float(W), wy * float(out_h) / float(H));
        float best = 1e30f;
        Unit3* hit = nullptr;
        for (Unit3& u : units) {
            u.picked = false;
            const Vec3 foot = ground(u.x, u.z);
            const float t = ray_capsule(ray, foot + Vec3{0, 30, 0}, foot + Vec3{0, champ.hi.y * k_champ - 30, 0}, 0.25f * k_champ);
            if (t >= 0 && t < best) best = t, hit = &u;
        }
        if (hit) hit->picked = true;
        float sx = 0, sy = 0;
        if (hit) cam.to_screen(ground(hit->x, hit->z) + Vec3{0, champ.hi.y * k_champ / 2, 0}, sx, sy);
        std::println("pick at {:.0f},{:.0f}: unit {} (its middle on the screen: {:.0f},{:.0f})", wx, wy, hit ? int(hit - units.data()) : -1, sx, sy);
    };
    // --pick X,Y: a click there on the frame before the picture (a test without a person); --pick unit = on unit 1's drawn body
    float pick_x = -1, pick_y = -1;
    const std::string pick_arg = arg(argc, argv, "--pick", "-1,-1");
    std::sscanf(pick_arg.c_str(), "%f,%f", &pick_x, &pick_y);
    std::vector<JointRows> rows(champ.joints.size());
    std::vector<std::uint32_t> light_px;
    bool running = true, look = false;
    const auto t0 = std::chrono::steady_clock::now();
    auto last = t0, report = t0;
    double sum_ms = 0, max_ms = 0, cpu_sum = 0, bench_ms = 0;
    int n = 0, frame = 0, bench_n = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE)) running = false;
            if (e.type == SDL_EVENT_KEY_DOWN) {
                if (e.key.key >= SDLK_1 && e.key.key <= SDLK_5) mode = int(e.key.key - SDLK_1);
                if (e.key.key == SDLK_T) hour = std::fmod(hour + 1, 24.f);
                if (e.key.key == SDLK_F) fog = !fog;
                if (e.key.key == SDLK_M) quality = (quality + 1) % 4, r3.set_quality(quality), std::println("MSAA {}x", r3.samples());
            }
            if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                if (mode == 0) ci.zoom = std::clamp(ci.zoom * (e.wheel.y > 0 ? 1.1f : 0.9f), 0.2f, 3.f);
                else ci.zoom = std::clamp(ci.zoom * (e.wheel.y > 0 ? 1.1f : 0.9f), 0.3f, 4.f);
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT) look = true;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) look = false;
            if (e.type == SDL_EVENT_MOUSE_MOTION && (look || mode == 2 || mode == 3)) {
                ci.yaw += e.motion.xrel * 0.004f;
                ci.pitch = std::clamp(ci.pitch + e.motion.yrel * 0.004f, -1.4f, 1.4f);
            }
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) pick(e.button.x, e.button.y);
        }
        const auto now_tp = std::chrono::steady_clock::now();
        const double now = std::chrono::duration<double>(now_tp - t0).count();
        const float dt = std::min(0.05f, float(std::chrono::duration<double>(now_tp - last).count()));
        last = now_tp;
        const bool* ks = SDL_GetKeyboardState(nullptr);
        if (ks[SDL_SCANCODE_Q]) ci.yaw -= 1.5f * dt;
        if (ks[SDL_SCANCODE_E]) ci.yaw += 1.5f * dt;
        if (mode == 4) {  // the free (director) camera
            const float sp = 1500.f * dt * (ks[SDL_SCANCODE_LSHIFT] ? 3.f : 1.f);
            const Vec3 fw{std::cos(ci.yaw), 0, std::sin(ci.yaw)}, rt{-std::sin(ci.yaw), 0, std::cos(ci.yaw)};
            ci.eye = ci.eye + fw * (sp * (float(ks[SDL_SCANCODE_W]) - float(ks[SDL_SCANCODE_S]))) + rt * (sp * (float(ks[SDL_SCANCODE_D]) - float(ks[SDL_SCANCODE_A])));
            ci.eye.y += sp * (float(ks[SDL_SCANCODE_SPACE]) - float(ks[SDL_SCANCODE_C]));
        }
        if ((pick_x >= 0 || (pick_arg == "unit" && units.size() > 1)) && frame + 2 == (frames > 0 ? frames : 90)) {
            if (pick_arg == "unit") {  // where unit 1's middle is drawn now, in window pixels
                int out_w = W, out_h = H;
                SDL_GetCurrentRenderOutputSize(ren, &out_w, &out_h);
                const Camera cam = make_camera(CamMode(mode), ci, float(out_w), float(out_h));
                cam.to_screen(ground(units[1].x, units[1].z) + Vec3{0, champ.hi.y * k_champ / 2, 0}, pick_x, pick_y);
                pick_x *= float(W) / float(out_w), pick_y *= float(H) / float(out_h);
            }
            pick(pick_x, pick_y);
        }
        const auto cpu0 = std::chrono::steady_clock::now();
        // walkers go round their circles; the first unit is the one the cameras follow
        for (Unit3& u : units)
            if (u.radius > 0) {
                const float a = u.phase + float(now) * u.speed / u.radius;
                u.x = u.hx + std::cos(a) * u.radius, u.z = u.hz + std::sin(a) * u.radius;
                u.yaw = yaw_to(-std::sin(a), std::cos(a));
            }
        if (!units.empty()) ci.focus = ground(units[0].x, units[0].z);
        else ci.focus = ground(float(at_x * kCellUnits), float(at_y * kCellUnits));
        if (mode >= 2 && !units.empty() && units[0].radius > 0) ci.yaw = std::atan2(std::cos(units[0].yaw), std::sin(units[0].yaw));
        int out_w = W, out_h = H;
        SDL_GetCurrentRenderOutputSize(ren, &out_w, &out_h);
        const Camera cam = make_camera(CamMode(mode), ci, float(out_w), float(out_h));
        SkyState sky;
        sky.second_of_day = int(hour * 3600), sky.moon_light_pct = 70;
        if (fog) {  // the fog of war as the game packs it: unseen = dark blue-grey, seen around the crowd
            light_px.assign(std::size_t(kGridSize) * kGridSize, 0);
            for (int y = 0; y < kGridSize; ++y)
                for (int x = 0; x < kGridSize; ++x)
                    if (std::hypot(float(x - at_x), float(y - at_y)) > 28) light_px[std::size_t(y) * kGridSize + std::size_t(x)] = 60u | 66u << 8 | 90u << 16 | 200u << 24;
            r3.set_light_map(light_px);
        } else if (!light_px.empty()) {
            light_px.clear();
            r3.set_light_map({});
        }
        r3.begin(cam, sky_light(sky), now);
        for (const Still& s : stills) r3.draw(s.model, s.inst);
        for (Unit3& u : units) {
            evaluate(champ, u.anim, now, rows);
            Instance in{place(ground(u.x, u.z), u.yaw, k_champ), u.picked ? Vec4{1.6f, 1.6f, 1.3f, 1} : Vec4{1, 1, 1, 1}, {}};
            std::copy_n(u.team, 4, in.team);
            r3.draw_skinned(m_champ, in, rows);
        }
        SDL_Texture* pic = r3.end();
        const double cpu_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpu0).count();
        SDL_SetRenderTarget(ren, nullptr);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (pic) SDL_RenderTexture(ren, pic, nullptr, nullptr);
        const Renderer::Stats& st = r3.stats();
        const std::string hud = std::format("mode {}  MSAA {}x  {:02}:00  draws {}  instances {}  culled {}  chunks {}  triangles {:.2f} M", mode, r3.samples(), int(hour), st.draws,
                                            st.instances, st.culled, st.chunks, double(st.triangles) / 1e6);
        SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderDebugText(ren, 8, 8, hud.c_str());  // (the 2D HUD on top of the 3D picture)
        if (!shot.empty() && frame + 1 == (frames > 0 ? frames : 90)) {
            if (SDL_Surface* s = SDL_RenderReadPixels(ren, nullptr)) {
                SDL_SavePNG(s, shot.c_str());
                SDL_DestroySurface(s);
                std::println("saved {}", shot);
            }
            running = false;
        }
        SDL_RenderPresent(ren);
        const auto done = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(done - now_tp).count();
        ++frame, ++n, sum_ms += ms, max_ms = std::max(max_ms, ms), cpu_sum += cpu_ms;
        if (frame > 30) bench_ms += ms, ++bench_n;  // (the first frames compile pipelines and fill caches)
        if (std::chrono::duration<double>(done - report).count() >= 1.0) {
            std::println("{:6.0f} FPS  frame {:.2f} ms (max {:.2f})  cpu {:.2f} ms  | {}", 1000.0 * n / sum_ms, sum_ms / n, max_ms, cpu_sum / n, hud);
            report = done, n = 0, sum_ms = max_ms = cpu_sum = 0;
        }
        if (frames > 0 && frame >= frames && shot.empty()) running = false;
    }
    if (bench_n > 0) {
        const Renderer::Stats& st = r3.stats();
        std::println("RESULT mode {} units {} trees {} MSAA {}x {}x{}: mean frame {:.3f} ms = {:.0f} FPS over {} frames; last frame: {} draws, {} instances, {} culled, {} chunks, {:.2f} M triangles",
                     mode, n_units, n_trees, r3.samples(), W, H, bench_ms / bench_n, 1000.0 * bench_n / bench_ms, bench_n, st.draws, st.instances, st.culled, st.chunks, double(st.triangles) / 1e6);
    }
    return 0;
}
