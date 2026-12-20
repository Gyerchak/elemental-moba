// [U-667] em_view3d: the 3D renderer alone (src/render3d, docs/RENDER3D.md). The default map's real terrain (the game's own map code),
// its turrets / inhibitors / nexuses, rocks and trees as instanced models, and N animated champions from .glb files.
//
//   em_view3d [--units N] [--trees N] [--quality 0..3] [--cam 0..4] [--size WxH] [--hour H] [--fog] [--novsync] [--at X,Y] [--zoom Z]
//             [--frames N] [--shot file.png] [--pack resourcepacks/default] [--champ <file.glb>] [--lineup]
//   em_view3d --studio DIR [--pack PATH] [--only NAME,NAME,...] [--anim NAME] [--pose 0..1] [--size 2560x960]
//             one NAME.png per model, showing the same pose from the front, three quarters, side and back
//   em_view3d --check [--motion] [--pack …]   every <pack>/models3d/*.glb read by the renderer's reader (no window): triangles, joints,
//             --motion also checks local stretching during each clip and the near/far pairing.
//             --edges prints the affected source vertex indices, disabling preview subdivision.
//             animations and what breaks the asset rules (docs/RENDER3D.md "Asset format"); exit code 1 when a file has a problem
//
// Keys: 1 classic, 2 the map turns, 3 behind, 4 first person, 5 free (WASD, right mouse = look, Space / C = up / down);
// --at X,Y = the crowd's middle (cells; the trees nearest to it are placed). Q / E turn, the wheel zooms, T = one hour later, F = fog of war test, M = MSAA, click = pick a unit, Esc = quit.
// --frames N: run N frames (vsync off), print the mean frame time, quit. --shot: save the picture after --frames (default 90).
// --lineup: every model of models3d/ in rows round --at, each scaled to the same size, the moving ones walking (or idle);
//   [U-667] --only a,b (names; a* = every name starting so), --turn DEG[,DEG…] (each turned: 90 = its right side to the camera, 180 =
//   its back; several = each model once per turn, a row each), --anim NAME[,NAME…] (the animations shown: a row each), --pose F (each held at F of its length: a still picture of one pose).
//   [U-719] --per-row N (models in a row), --real (each at its own size: the heights compare), --eye X,Y,Z (units) and --pitch P
//   (radians down) = where the free camera (--cam 4) stands: a close look at the lineup from the front.
// [U-667] phase C, the skill effects in 3D (render3d/effects.hpp):
//   --fx                     every element × kind round --at (like EM_FX_SHOWCASE), map hazards, coreA objects, marked ground, a storm,
//                            labels, hit reactions, champions casting projectiles out of their hands, an own picture on a hitbox
//   --fx-style drawn|soft    the best look's style; --fx-level 0..4 the "Look of skills" level; --fx-dev the developer view
//   --fx-fight N             N effects at once round the crowd (a big fight's worth: frame times)
//   --fx-record F --minutes M  (no window) a bot match of the game's own World, every effect as the server sends it (net_fx), into F
//   --fx-replay F [--from S] those records played back at real time (from second S), the camera on the effects
//   --auto-looks             [U-684] every autoattack look (AutoLook) flying east and landing, one per place, five to a row
//   --comet Q                the comet in the sky (0 … 1)
// (A run through the shared test lock: rule 18.)
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <print>
#include <random>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <fstream>

#include "render3d/fx_noise.hpp"
#include "core/grid.hpp"  // kUnitsPerMetre
#include "game/content.hpp"  // [U-684] AutoLook
#include "game/match/maps.hpp"
#include "game/mechanics/element_rules.hpp"
#include "game/world.hpp"
#include "net/server.hpp"     // [U-667] net_fx: the effects as the server sends them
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

// [U-667] the .glb files of a folder, by name
std::vector<std::filesystem::path> glb_files(const std::string& dir) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".glb") out.push_back(e.path());
    std::ranges::sort(out);
    return out;
}

// [U-667] CPU equivalent of skin.vert for both --check and --studio.
Vec3 posed_point(const Vertex& v, std::span<const JointRows> rows) {
    if (rows.empty()) return {v.pos[0], v.pos[1], v.pos[2]};
    Vec3 p{};
    for (int k = 0; k < 4; ++k) {
        const JointRows& r = rows[v.joints[k]];
        const float w = float(v.weights[k]) / 255.f;
        p = p + Vec3{r.r[0][0] * v.pos[0] + r.r[0][1] * v.pos[1] + r.r[0][2] * v.pos[2] + r.r[0][3],
                     r.r[1][0] * v.pos[0] + r.r[1][1] * v.pos[1] + r.r[1][2] * v.pos[2] + r.r[1][3],
                     r.r[2][0] * v.pos[0] + r.r[2][1] * v.pos[1] + r.r[2][2] * v.pos[2] + r.r[2][3]} * w;
    }
    return p;
}

// [U-667] Four orthographic views of one held pose. Use the actual posed vertices
// for framing so a raised prop or a long tail fits at every angle.
bool studio_sheet(SDL_Renderer* ren, Renderer& stage, const std::filesystem::path& file,
                  const std::filesystem::path& output, const std::string& action, float pose, int w, int h) {
    std::string error;
    auto model = load_glb(file.string(), &error);
    if (!model) return SDL_SetError("%s", error.c_str());
    if (std::ranges::any_of(model->images, [](const auto& image) { return !image; }))
        return SDL_SetError("Unreadable embedded texture");
    const int clip = model->clip(action.empty() ? "idle" : action);
    if (clip < 0 && !action.empty()) return SDL_SetError("Missing clip %s", action.c_str());
    const int id = stage.add_model(std::move(model));
    if (id < 0) return false;
    const ModelData& md = *stage.model(id);
    if (std::ranges::any_of(md.images, [](const auto& image) { return bool(image); }))
        return SDL_SetError("Texture upload failed");
    std::vector<JointRows> rows(md.joints.size());
    const float time = clip < 0 ? 0 : pose * md.clips[std::size_t(clip)].duration;
    if (md.skinned()) {
        AnimState state;
        state.play(clip, 0, false, 1, 0);
        evaluate(md, state, time, rows);
    }
    constexpr float tilt = .045f;
    const float c = std::cos(tilt), s = std::sin(tilt);
    std::array<Instance, 4> views{};
    std::array<float, 4> left{}, right{};
    left.fill(1e30f);
    right.fill(-1e30f);
    float bottom = 1e30f, top = -1e30f;
    constexpr std::array angles{0.f, 45.f, 90.f, 180.f};
    for (int i = 0; i < 4; ++i)
        views[i].world = place({}, angles[i] * 3.14159265f / 180.f, kUnitsPerMetre);
    for (const Vertex& v : md.vertices) {
        const Vec3 point = posed_point(v, rows);
        for (int i = 0; i < 4; ++i) {
            const Vec3 p = transform_point(views[i].world, point);
            const float y = p.y * c - p.z * s;
            left[i] = std::min(left[i], p.x), right[i] = std::max(right[i], p.x);
            bottom = std::min(bottom, y), top = std::max(top, y);
        }
    }
    float width = 0;
    for (int i = 0; i < 4; ++i) width = std::max(width, right[i] - left[i]);
    if (!(width > 0 && top > bottom && std::isfinite(width + top - bottom))) return SDL_SetError("Invalid bounds");
    CamInput ci;
    ci.tilt = tilt;
    ci.zoom = .92f * std::min(float(w) / width, float(h) / (top - bottom));
    Light light;
    light.sun_dir = {-.36f, .48f, .8f};
    light.sun_col = {.86f, .86f, .86f};
    light.sky_col = {.45f, .45f, .45f};
    light.ground_col = {.24f, .24f, .24f};
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface sheet(SDL_CreateSurface(4 * w, h, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!sheet || !SDL_SetRenderDrawColor(ren, 108, 111, 116, 255)) return false;
    for (int i = 0; i < 4; ++i) {
        ci.focus = {(left[i] + right[i]) * .5f, (top + bottom) * .5f / c, 0};
        stage.begin(make_camera(CamMode::Classic, ci, float(w), float(h)), light, time);
        if (md.skinned()) stage.draw_skinned(id, views[i], rows);
        else stage.draw(id, views[i]);
        SDL_Texture* pic = stage.end();
        if (!pic || !SDL_SetTextureBlendMode(pic, SDL_BLENDMODE_BLEND_PREMULTIPLIED) ||
            !SDL_RenderClear(ren) || !SDL_RenderTexture(ren, pic, nullptr, nullptr)) return false;
        if (!stage.stats().draws) return SDL_SetError("No model drawn");
        // SDL_FlushRenderer alone can leave pending GPU copies referencing the
        // stage's single texture. Finish reading this view before reusing it.
        Surface panel(SDL_RenderReadPixels(ren, nullptr), SDL_DestroySurface);
        const SDL_Rect dst{i * w, 0, w, h};
        if (!panel || !SDL_SetSurfaceBlendMode(panel.get(), SDL_BLENDMODE_NONE) ||
            !SDL_BlitSurface(panel.get(), nullptr, sheet.get(), &dst)) return false;
    }
    bool identical = true;
    for (int y = 0; identical && y < h; ++y) {
        const auto* row = static_cast<const Uint8*>(sheet->pixels) + y * sheet->pitch;
        identical = SDL_memcmp(row, row + w * 4, std::size_t(w) * 12) == 0;
    }
    if (identical) std::println(stderr, "{}: all four views are identical", file.string());
    const bool saved = SDL_SavePNG(sheet.get(), output.string().c_str());
    if (saved) {
        std::println("{}  {} {:.3f}s  MSAA {}x", output.string(), clip < 0 ? "rest" : md.clips[std::size_t(clip)].name, time, stage.samples());
        std::fflush(stdout);
    }
    return saved;
}

int studio(int argc, char** argv, const std::string& dir, int quality) {
    const std::string out = arg(argc, argv, "--studio"), only = arg(argc, argv, "--only"), action = arg(argc, argv, "--anim");
    int w{}, h{};
    float pose{};
    char extra;
    if ((flag(argc, argv, "--size") && arg(argc, argv, "--size").empty()) ||
        (flag(argc, argv, "--pose") && arg(argc, argv, "--pose").empty()) ||
        out.empty() || out.starts_with("--") || (flag(argc, argv, "--only") && only.empty()) ||
        (flag(argc, argv, "--anim") && action.empty()) ||
        std::sscanf(arg(argc, argv, "--size", "2560x960").c_str(), "%dx%d%c", &w, &h, &extra) != 2 ||
        w < 256 || w > 16384 || w % 4 || h < 64 || h > 8192 ||
        std::sscanf(arg(argc, argv, "--pose", "0").c_str(), "%f%c", &pose, &extra) != 1 || !(pose >= 0 && pose <= 1))
        return std::println(stderr, "--studio DIR [--only NAME,...] [--anim NAME] [--pose 0..1] [--size 2560x960]"), 1;
    auto files = glb_files(dir);
    if (files.empty()) return std::println(stderr, "No .glb files in {}", dir), 1;
    if (!only.empty()) {
        std::vector<std::filesystem::path> selected;
        for (const auto part : std::views::split(only, ',')) {
            const std::string_view key(part);
            bool found = false;
            for (const auto& file : files) {
                const auto name = file.stem().string();
                if (key.ends_with('*') ? name.starts_with(key.substr(0, key.size() - 1)) : name == key) {
                    if (!std::ranges::contains(selected, file)) selected.push_back(file);
                    found = true;
                }
            }
            if (!found) return std::println(stderr, "No model matching '{}' in {}", key, dir), 1;
        }
        files = std::move(selected);
    }
    std::error_code ec;
    std::filesystem::create_directories(out, ec);
    if (ec) return std::println(stderr, "{}: {}", out, ec.message()), 1;
    if (!SDL_Init(SDL_INIT_VIDEO)) return std::println(stderr, "SDL: {}", SDL_GetError()), 1;
#if !defined(__APPLE__)
    SDL_SetHint(SDL_HINT_GPU_DRIVER, "vulkan");
#endif
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> win(SDL_CreateWindow("studio", 64, 64, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> ren(win ? SDL_CreateRenderer(win.get(), "gpu") : nullptr, SDL_DestroyRenderer);
    if (!ren) return std::println(stderr, "GPU renderer: {}", SDL_GetError()), 1;
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> sheet(
        SDL_CreateTexture(ren.get(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w / 4, h), SDL_DestroyTexture);
    if (!sheet || !SDL_SetRenderTarget(ren.get(), sheet.get())) return std::println(stderr, "Studio target: {}", SDL_GetError()), 1;
    // The stage owns its models until destruction. Release them in small batches.
    std::unique_ptr<Renderer> stage;
    int count = 0;
    for (const auto& file : files) {
        SDL_PumpEvents();
        if (!stage || count == 6 || stage->vram() > 192 * 1024 * 1024) {
            stage = std::make_unique<Renderer>();
            if (!stage->init(ren.get(), true)) return std::println(stderr, "Studio: {}", SDL_GetError()), 1;
            stage->set_quality(quality);
            count = 0;
        }
        const auto output = std::filesystem::path(out) / (file.stem().string() + ".png");
        if (!studio_sheet(ren.get(), *stage, file, output, action, pose, w / 4, h))
            return std::println(stderr, "{} -> {}: {}", file.string(), output.string(), SDL_GetError()), 1;
        ++count;
    }
    return 0;
}

// [U-667] --check: one line per model + its animations + its problems against the asset rules. Returns the files with problems.
int check_models(const std::string& dir, bool motion, bool edges) {
    const std::vector<std::filesystem::path> files = glb_files(dir);
    if (files.empty()) {
        std::println("No GLB files found in {}", dir);
        return 1;
    }
    int bad = 0;
    for (const std::filesystem::path& f : files) {
        const std::string name = f.stem().string();
        std::string err;
        const std::unique_ptr<ModelData> m = load_glb(f.string(), &err, !edges);
        if (!m) {
            std::println("{:<26} PROBLEM: {}", name, err), ++bad;
            continue;
        }
        std::vector<std::string> problems;
        if (motion && name.ends_with("_lod")) {
            const auto full = f.parent_path() / (name.substr(0, name.size() - 4) + ".glb");
            const auto near_model = load_glb(full.string(), &err, false);
            if (!near_model || !matching_lod(*near_model, *m))
                problems.emplace_back("missing or incompatible full model " + full.filename().string());
        }
        // ONE base-colour texture, a PNG inside the file
        int textures = 0, tex_px = 0;
        for (std::size_t i = 0; i < m->images.size(); ++i)
            if (!m->images[i]) problems.push_back(std::format("image {} is not a PNG (drawn white)", i));
            else ++textures, tex_px = m->images[i]->w;
        if (textures != 1) problems.push_back(std::format("{} base-colour textures (one atlas wanted)", textures));
        for (const Part& p : m->parts)
            if (p.texture < 0) problems.push_back(std::format("{} triangles without the texture", p.count / 3));
        // metres, Y up, the origin at the middle of the base
        const Vec3 size = m->hi - m->lo;
        const float big = std::max({size.x, size.y, size.z});
        if (big > 60 || big < 0.05f) problems.push_back(std::format("{:.2f} m big: not in metres", big));
        if (m->lo.y < -0.1f * size.y) problems.push_back(std::format("reaches {:.2f} m under the origin: not Y up, or the origin not on the base", -m->lo.y));
        if (std::abs(m->lo.x + m->hi.x) > 0.35f * size.x + 0.02f || std::abs(m->lo.z + m->hi.z) > 0.35f * size.z + 0.02f)
            problems.push_back(std::format("the origin is not under the middle (box middle {:.2f}, {:.2f})", (m->lo.x + m->hi.x) / 2, (m->lo.z + m->hi.z) / 2));
        int team = 0, glow = 0, loose = 0;
        for (const Vertex& v : m->vertices) {
            team += v.extra[0] > 0, glow += v.extra[1] > 0;
            loose += m->skinned() && v.weights[0] + v.weights[1] + v.weights[2] + v.weights[3] == 0;
        }
        std::println("{:<26} {:>6} triangles {:>3} joints  texture {:>4} px  {:.2f} x {:.2f} x {:.2f} m (lowest {:+.2f})  team {:>3}%  glow {:>3}%", name,
                     m->indices.size() / 3, m->joints.size(), tex_px, size.x, size.y, size.z, m->lo.y, 100 * team / int(m->vertices.size()),
                     100 * glow / int(m->vertices.size()));
        // a moving model: every corner on a joint, the rest pose = the bind pose, an idle, every animation keeps the body together
        if (m->skinned()) {
            if (loose) problems.push_back(std::format("{} corners on no joint (drawn at the origin)", loose));
            std::vector<JointRows> rows(m->joints.size());
            // A robe vertex following a hand can stay inside the body's box.
            // Check the edges of the triangles actually drawn, including UV seams.
            const float diag = std::max(length(size), 1e-3f);
            std::vector<Vec3> points(motion ? m->vertices.size() : 0);
            struct Edge { std::uint32_t a, b; float limit2, peak2; };
            std::vector<Edge> spans;
            if (motion && m->indices.size() % 3 != 0) problems.emplace_back("incomplete triangle");
            else if (motion) {
                spans.reserve(m->indices.size());
                for (std::size_t i = 0; i < m->indices.size(); ++i) {
                    const auto a = m->indices[i], b = m->indices[i % 3 == 2 ? i - 2 : i + 1];
                    const auto rest = posed_point(m->vertices[a], {}) - posed_point(m->vertices[b], {});
                    // Allow ordinary joint bending and tiny triangles at a seam.
                    const float limit = 3.f * length(rest) + 0.12f * diag;
                    spans.push_back({std::min(a, b), std::max(a, b), limit * limit, 0});
                }
                const auto key = [](const Edge& e) { return std::pair{e.a, e.b}; };
                std::ranges::sort(spans, {}, key);
                spans.erase(std::ranges::unique(spans, {}, key).begin(), spans.end());
            }
            float worst = 1.f, when = 0;
            int torn = -1;
            const auto posed = [&](int clip, float t, Vec3& lo, Vec3& hi) {  // the posed body's box (skinned on the CPU like skin.vert)
                AnimState st;
                st.play(clip, 0.0, false, 1, 0);
                evaluate(*m, st, double(t), rows);
                lo = {1e30f, 1e30f, 1e30f}, hi = {-1e30f, -1e30f, -1e30f};
                std::size_t n = 0;
                for (const Vertex& v : m->vertices) {
                    const Vec3 p = posed_point(v, rows);
                    if (motion) points[n++] = p;
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}, hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
                for (auto& edge : spans) {
                    const Vec3 d = points[edge.a] - points[edge.b];
                    const float len2 = dot(d, d);
                    if (len2 <= edge.peak2) continue;
                    edge.peak2 = std::isfinite(len2) ? len2 : 1e30f;
                    if (edge.peak2 > edge.limit2 * worst) {
                        worst = edge.peak2 / edge.limit2;
                        torn = clip;
                        when = t;
                    }
                }
            };
            // how far a box is from another: its farthest side, in parts of the rest box's diagonal (NaN → 1e9)
            const auto apart = [&](Vec3 alo, Vec3 ahi, Vec3 blo, Vec3 bhi) {
                const float d = std::max({std::abs(alo.x - blo.x), std::abs(alo.y - blo.y), std::abs(alo.z - blo.z), std::abs(ahi.x - bhi.x),
                                          std::abs(ahi.y - bhi.y), std::abs(ahi.z - bhi.z)}) / diag;
                return std::isfinite(d) ? d : 1e9f;
            };
            Vec3 lo, hi, lo2, hi2;
            posed(-1, 0, lo, hi);
            if (const float d = apart(lo, hi, m->lo, m->hi); d > 0.02f)
                problems.push_back(std::format("the rest pose is not the bind pose (moved {:.0f}% of its size: inverse bind matrices / armature)", d * 100));
            if (m->clip("idle") < 0) problems.push_back("no idle animation");
            std::string line = "    animations:";
            for (std::size_t c = 0; c < m->clips.size(); ++c) {
                const Clip& clip = m->clips[c];
                float most = 0;
                std::size_t keys = 0;
                for (const Channel& ch : clip.channels) keys = std::max(keys, ch.times.size());
                for (int i = 0; i <= 8; ++i) {
                    posed(int(c), clip.duration * float(i) / 8, lo, hi);
                    most = std::max(most, apart(lo, hi, m->lo, m->hi));
                }
                line += std::format(" {} {:.2f} s ({} keys, moves {:.0f}%)", clip.name, clip.duration, keys, most * 100);
                if (most > 1.0f) problems.push_back(std::format("{}: the body moves more than its own size (broken skin?)", clip.name));
                if (clip.name == "idle" || clip.name == "walk") {  // (they loop: the last key = the first)
                    posed(int(c), 0, lo, hi), posed(int(c), clip.duration, lo2, hi2);
                    if (const float d = apart(lo, hi, lo2, hi2); d > 0.01f) problems.push_back(std::format("{} does not loop (its end is {:.0f}% away from its start)", clip.name, d * 100));
                }
            }
            std::println("{}", line);
            if (edges)
                for (const auto& edge : spans)
                    if (edge.peak2 > edge.limit2)
                        std::println("edge {} {} {:.5f} {}.glb", edge.a, edge.b, std::sqrt(edge.peak2 / edge.limit2), name);
            if (worst > 1.f) problems.push_back(std::format("extreme edge stretch in {} at {:.3f} s ({:.1f}x tolerance)",
                torn < 0 ? "bind pose" : m->clips[std::size_t(torn)].name, when, std::sqrt(worst)));
        }
        for (const std::string& p : problems) std::println("    PROBLEM: {}", p);
        bad += !problems.empty();
    }
    std::println("{} models in {}, {} with problems", files.size(), dir, bad);
    return bad;
}

// ---------------------------------------------------------------- [U-667] the effects' scenes
// the records of --fx-record / --fx-replay: "EMFX", the size of one NetFx, then per frame: ms (int64), count (uint32), the NetFx
struct FxFrame {
    std::int64_t ms = 0;
    std::vector<net::NetFx> fx;
};

int record_fx(const std::string& path, double minutes) {
    MatchConfig cfg;
    cfg.seed = 3;
    World w(cfg);
    const int ts = cur_map().team_size;
    for (int i = 0; i < 2 * ts; ++i) w.add_champion(i < ts ? Team::FireNation : Team::EarthNation, i, int(i % 2), -1, -1, true, -1, "");
    std::ofstream out(path, std::ios::binary);
    if (!out) return std::println("cannot write {}", path), 1;
    const std::uint32_t size = sizeof(net::NetFx);
    out.write("EMFX", 4), out.write(reinterpret_cast<const char*>(&size), 4);
    std::size_t frames = 0, total = 0, most = 0;
    std::vector<net::NetFx> fx;
    while (!w.over && double(w.now_ms) < minutes * 60'000) {
        w.step();
        if (w.tick % 4) continue;  // (32 records a second: the snapshots' own rate is lower)
        fx.clear();
        for (const Effect& e : w.fx)
            if (!e.dead && !(e.kind == FxKind::Steam && e.radius <= 1)) fx.push_back(net::net_fx(w, e));
        const auto n = std::uint32_t(fx.size());
        out.write(reinterpret_cast<const char*>(&w.now_ms), 8), out.write(reinterpret_cast<const char*>(&n), 4);
        out.write(reinterpret_cast<const char*>(fx.data()), std::streamsize(n * sizeof(net::NetFx)));
        ++frames, total += n, most = std::max<std::size_t>(most, n);
    }
    std::println("recorded {} frames, {} effects (at most {} at once) into {}", frames, total, most, path);
    return 0;
}

std::vector<FxFrame> load_fx(const std::string& path) {
    std::vector<FxFrame> out;
    std::ifstream in(path, std::ios::binary);
    char magic[4] = {};
    std::uint32_t size = 0;
    in.read(magic, 4), in.read(reinterpret_cast<char*>(&size), 4);
    if (!in || std::string_view(magic, 4) != "EMFX" || size != sizeof(net::NetFx)) return std::println("{}: not effect records of this build", path), out;
    for (;;) {
        FxFrame f;
        std::uint32_t n = 0;
        if (!in.read(reinterpret_cast<char*>(&f.ms), 8) || !in.read(reinterpret_cast<char*>(&n), 4)) break;
        f.fx.resize(n);
        in.read(reinterpret_cast<char*>(f.fx.data()), std::streamsize(n * sizeof(net::NetFx)));
        out.push_back(std::move(f));
    }
    std::println("{} effect frames ({:.1f} s) from {}", out.size(), out.empty() ? 0.0 : double(out.back().ms - out.front().ms) / 1000.0, path);
    return out;
}

// the sheet of every element and kind round (cx, cy) (units), as world_draw.cpp's EM_FX_SHOWCASE, again and again so bursts are seen
void showcase_fx(float cx, float cy, double now, std::vector<net::NetFx>& out) {
    static const SubElement kS[] = {SubElement::Water, SubElement::Ice, SubElement::Fire, SubElement::BlueFire, SubElement::Earth, SubElement::Air, SubElement::Lightning, SubElement::Lava};
    static const FxKind kK[] = {FxKind::Burst, FxKind::Bolt, FxKind::Field};
    std::uint32_t id = 900'000;
    const auto cycle = std::uint32_t(now / 1.6);
    const auto life = std::uint8_t(std::fmod(now / 1.6, 1.0) * 255);
    for (int a = 0; a < 8; ++a)
        for (int b = 0; b < 4; ++b) {
            net::NetFx f{};
            ++id;
            f.id = id + cycle * 64, f.seed = id;
            f.sub = std::uint8_t(kS[a]), f.kind = std::uint8_t(b == 3 ? FxKind::Field : kK[b]), f.team = std::uint8_t(Team::FireNation);
            f.x = std::int32_t(cx + (float(a) - 3.5f) * 260), f.y = std::int32_t(cy + (float(b) - 1.5f) * 260);
            f.radius = b == 1 ? 26 : 95, f.width = 52, f.length = 300, f.dx = 32'000, f.dy = 0, f.armed = true, f.life = life, f.vchamp = -1;
            f.geo = b == 3 ? std::uint8_t(Geo::Ring) : std::uint8_t(Geo::Auto), f.inner = b == 3 ? 50 : 0;
            if (kS[a] == SubElement::Earth && b == 2) f.vpad = 25;  // [U-561] Ground Twist
            if (kS[a] == SubElement::Air && b == 1) f.kind = std::uint8_t(FxKind::Wave), f.width = 720;  // [U-566] Gale Wall
            out.push_back(f);
        }
    net::NetFx bolt{};  // [U-562] a natural strike, right of the sheet
    bolt.id = 899'000 + std::uint32_t(now / 1.2), bolt.seed = 7, bolt.kind = std::uint8_t(FxKind::Burst), bolt.sub = std::uint8_t(SubElement::Lightning);
    bolt.team = std::uint8_t(Team::Neutral), bolt.x = std::int32_t(cx + 1250), bolt.y = std::int32_t(cy + 125), bolt.radius = 120, bolt.dx = 20'000, bolt.dy = -9'000;
    bolt.armed = true, bolt.life = 90, bolt.vchamp = -1;
    out.push_back(bolt);
    net::NetFx rock = bolt;  // [U-638] an eruption's rock in the air (from the nearest crater) onto its ring
    rock.id = 897'000, rock.sub = std::uint8_t(SubElement::Lava), rock.armed = false, rock.life = std::uint8_t(int(now * 90) % 256);
    rock.x = std::int32_t(cx - 1250), rock.y = std::int32_t(cy + 300), rock.radius = std::int16_t(elements::kEruptionRockRadius);
    out.push_back(rock);
    for (int q = 0; q < 3; ++q) {  // [U-614] a barrier, a controlled ball, a thing falling onto its landing ring
        net::NetFx o{};
        o.id = 898'000 + std::uint32_t(q), o.seed = 5u + std::uint32_t(q), o.vchamp = -1, o.armed = q != 2, o.dx = 0, o.dy = 32'000;
        o.kind = std::uint8_t(q == 0 ? FxKind::Barrier : q == 1 ? FxKind::Orb : FxKind::Dropped);
        o.sub = std::uint8_t(q == 0 ? SubElement::Air : q == 1 ? SubElement::Water : SubElement::Physical);
        o.x = std::int32_t(cx - 300 + 300 * q), o.y = std::int32_t(cy - 600), o.radius = q == 1 ? 26 : 50, o.width = 420;
        o.life = std::uint8_t(int(now * 120) % 256);
        out.push_back(o);
    }
    for (int q = 0; q < 3; ++q) {  // [U-461][U-639] a telegraph with its sweet spot, a cone with a sweet edge, a skill with a hole
        net::NetFx o{};
        o.id = 896'000 + std::uint32_t(q), o.seed = 11u + std::uint32_t(q), o.vchamp = -1, o.team = std::uint8_t(Team::EarthNation), o.dx = q == 1 ? 32'000 : 0, o.dy = q == 1 ? 0 : -32'000;
        o.kind = std::uint8_t(q == 0 ? FxKind::Burst : q == 1 ? FxKind::Cone : FxKind::Field), o.sub = std::uint8_t(q == 1 ? SubElement::Physical : SubElement::Fire);
        o.armed = q != 0, o.spct = 30, o.radius = 110, o.width = 260, o.length = 380, o.life = 100;
        o.geo = std::uint8_t(q == 2 ? Geo::Ring : Geo::Auto), o.inner = q == 2 ? 50 : 0;
        o.x = std::int32_t(cx + (q == 1 ? 1000 : 1300)), o.y = std::int32_t(cy - 470 + 400 * q);
        out.push_back(o);
    }
}

}  // namespace

int main(int argc, char** argv) {
    const int n_trees = std::stoi(arg(argc, argv, "--trees", "5000"));
    int quality = std::stoi(arg(argc, argv, "--quality", "2")), mode = std::stoi(arg(argc, argv, "--cam", "0"));
    const int frames = std::stoi(arg(argc, argv, "--frames", "0"));
    const std::string shot = arg(argc, argv, "--shot"), pack = arg(argc, argv, "--pack", "resourcepacks/default");
    if (flag(argc, argv, "--studio")) {
        const int result = studio(argc, argv, pack + "/models3d", quality);
        SDL_Quit();
        return result;
    }
    if (flag(argc, argv, "--check")) {
        const bool edges = flag(argc, argv, "--edges");
        return check_models(pack + "/models3d", edges || flag(argc, argv, "--motion"), edges) > 0 ? 1 : 0;
    }
    if (const std::string rec = arg(argc, argv, "--fx-record"); !rec.empty()) return record_fx(rec, std::stod(arg(argc, argv, "--minutes", "3")));  // (no window)
    // [U-667] the effects' scenes
    const std::string fx_replay = arg(argc, argv, "--fx-replay");
    const int fx_fight = std::stoi(arg(argc, argv, "--fx-fight", "0"));
    const bool fx_show = flag(argc, argv, "--fx"), auto_looks = flag(argc, argv, "--auto-looks"), auto_hands = flag(argc, argv, "--auto-hands"),  // [U-684] with --fx: the champions throw autoattacks (every look) out of their hands
                // [U-684] every autoattack look flying east and landing
               fx_on = fx_show || auto_looks || fx_fight > 0 || !fx_replay.empty();
    FxView fxv;
    fxv.level = std::stoi(arg(argc, argv, "--fx-level", "4")), fxv.drawn = arg(argc, argv, "--fx-style", "drawn") != "soft", fxv.dev = flag(argc, argv, "--fx-dev");
    const int auto_only = std::stoi(arg(argc, argv, "--auto-only", "0"));  // [U-684] with --auto-looks: only this AutoLook, in the middle (for a close look)
    const float comet_q = std::stof(arg(argc, argv, "--comet", "0"));
    fxv.comet = comet_q;
    const std::vector<FxFrame> replay = fx_replay.empty() ? std::vector<FxFrame>{} : load_fx(fx_replay);
    const double replay_from = std::stod(arg(argc, argv, "--from", "0"));
    const int n_units = std::stoi(arg(argc, argv, "--units", fx_show ? "5" : "24"));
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
    r3.set_ground([&](std::string_view layer) { return pack + "/textures/" + std::string(layer) + ".png"; });
    r3.set_terrain(world.grid);
    const Terrain& ter = r3.terrain();
    const std::string dir = pack + "/models3d/";
    // [U-769] the champion: a pack champion's model (the built-in champions and their models left the default pack)
    const std::string champ_glb = arg(argc, argv, "--champ", "resourcepacks/avatar_legends/models3d/aang.glb");
    const int m_champ = r3.load_model(champ_glb), m_turret = r3.load_model(dir + "turret_fire.glb");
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
    // [U-667] --lineup: every model of models3d/ in rows round --at, 3 m big each (front to the classic camera), the moving ones walking
    struct Shown { int model; Vec3 at; float k; AnimState anim; float yaw = 0; };
    std::vector<Shown> lineup;
    const float hold = std::stof(arg(argc, argv, "--pose", "-1"));
    std::vector<float> turns;  // [U-667] (several: each model once per turn, a row per model and animation)
    for (const std::string list = arg(argc, argv, "--turn", "0") + ","; const auto part : std::views::split(list, ','))
        if (!std::string_view(part).empty()) turns.push_back(std::stof(std::string(std::string_view(part))) * 3.14159265f / 180.f);
    std::vector<std::string> anims;
    for (const std::string list = arg(argc, argv, "--anim", "-") + ","; const auto part : std::views::split(list, ','))
        if (!std::string_view(part).empty()) anims.emplace_back(std::string_view(part));
    if (flag(argc, argv, "--lineup")) {
        std::vector<std::filesystem::path> files = glb_files(dir);
        if (const std::string only = "," + arg(argc, argv, "--only") + ","; only != ",,")  // [U-667]
            std::erase_if(files, [&](const std::filesystem::path& f) {
                const std::string n = f.stem().string();
                for (std::size_t i = 0; i < n.size(); ++i)
                    if (only.contains("," + n.substr(0, i + 1) + "*,")) return false;
                return !only.contains("," + n + ",");
            });
        const std::size_t per_model = turns.size() * anims.size();
        const int n = int(files.size() * per_model);
        const int per_row = std::stoi(arg(argc, argv, "--per-row", turns.size() > 1 ? std::to_string(turns.size()) : std::to_string(std::max(1, int(std::ceil(std::sqrt(double(n)))))))),
                  n_rows = (n + per_row - 1) / per_row;  // [U-719] --per-row
        const bool real = flag(argc, argv, "--real");  // [U-719]
        for (int i = 0; i < n; ++i) {
            const int id = r3.load_model(files[std::size_t(i) / per_model].string());
            if (id < 0) {
                std::println("lineup: {}", SDL_GetError());
                continue;
            }
            const ModelData& md = *r3.model(id);
            const Vec3 sz = md.hi - md.lo;
            const float x = float(at_x * kCellUnits) + (float(i % per_row) - float(per_row - 1) / 2) * 4.f * kUnitsPerMetre;
            const float z = float(at_y * kCellUnits) + (float(i / per_row) - float(n_rows - 1) / 2) * 4.f * kUnitsPerMetre;
            Shown sh{id, ground(x, z), real ? 1.5f * kUnitsPerMetre : 3.f * kUnitsPerMetre / std::max({sz.x, sz.y, sz.z}), {}, turns[std::size_t(i) % turns.size()]};
            const int want = md.clip(anims[std::size_t(i) / turns.size() % anims.size()]);  // [U-667]
            sh.anim.play(want >= 0 ? want : md.clip("walk") >= 0 ? md.clip("walk") : md.clip("idle"), 0.0, hold < 0);
            lineup.push_back(sh);
        }
        std::println("lineup: {} models", lineup.size());
    }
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
        if (fx_show) {  // [U-667] a row in front of the effects' sheet, casting at it (their projectiles leave their hands)
            u.hx = u.x = float(at_x * kCellUnits) + (float(i) - float(n_units - 1) / 2) * (flag(argc, argv, "--fx-overlap") ? 200.f : 320.f), u.hz = u.z = float(at_y * kCellUnits) + (flag(argc, argv, "--fx-overlap") ? 20.f + float(i % 3) * 170.f : 760.f);  // (--fx-overlap: standing IN the sheet)
            u.yaw = yaw_to(0, -1), u.anim.play(c_cast, -0.4 * i);
            continue;
        }
        if (pick < 4) u.radius = 60.f + float(rng() % 60), u.speed = 340.f, u.anim.play(c_walk, now0);
        else if (pick < 6) u.anim.play(c_idle, now0);
        else if (pick < 8) u.anim.play(c_attack, now0);
        else if (pick < 9) u.anim.play(c_cast, now0);
        else u.anim.play(c_death, now0, false);
    }

    // ---- the loop
    CamInput ci;
    ci.zoom = std::stof(arg(argc, argv, "--zoom", fx_show ? "0.6" : "0.85")), ci.body = terrain_scale(), ci.yaw = -1.5708f;
    ci.eye = {float(at_x * kCellUnits), 1400.f, float(at_y * kCellUnits) + 1600.f};
    if (const std::string e = arg(argc, argv, "--eye"); !e.empty()) std::sscanf(e.c_str(), "%f,%f,%f", &ci.eye.x, &ci.eye.y, &ci.eye.z);  // [U-719]
    ci.pitch = std::stof(arg(argc, argv, "--pitch", "0.35"));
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
    std::vector<JointRows> rows(champ.joints.size()), shown_rows;
    std::vector<std::uint32_t> light_px;
    // [U-667] the effects: the champions' hands (U-632), an own picture for two skills of the sheet (U-639), where the effects are
    const FxHandBone hand = find_hand(champ);
    std::vector<FxHand> hands;
    std::vector<net::NetFx> fx_list;
    int own_pic = -1;
    const std::string pic_test = arg(argc, argv, "--pic-test");  // [U-639] a test picture on four skills of different shapes, all cast east
    if (fx_show)
        if (SDL_Surface* s = SDL_LoadPNG(pic_test.empty() ? (pack + "/icons/skills/air_blade.png").c_str() : pic_test.c_str())) own_pic = r3.fx_picture(s), SDL_DestroySurface(s);
    const float sheet_x = float(at_x * kCellUnits), sheet_y = float(at_y * kCellUnits);
    Vec3 fx_centre = ground(sheet_x, sheet_y + 120);
    const int c_cast_clip = c_cast >= 0 ? c_cast : c_idle;
    const float cast_len = c_cast_clip >= 0 ? champ.clips[std::size_t(c_cast_clip)].duration : 1.f;
    bool running = true, look = false;
    const auto t0 = std::chrono::steady_clock::now();
    auto last = t0, report = t0;
    double sum_ms = 0, max_ms = 0, cpu_sum = 0, bench_ms = 0, bench_cpu = 0;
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
        if (fx_on && (mode < 2 || units.empty())) ci.focus = fx_centre;  // [U-667] the classic and turning cameras look at the effects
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
        for (const Shown& s : lineup) {
            const ModelData& md = *r3.model(s.model);
            Instance in{place(s.at, s.yaw, s.k), {1, 1, 1, 1}, {}};
            std::copy_n(kFire, 4, in.team);
            if (!md.skinned()) {
                r3.draw(s.model, in);
                continue;
            }
            shown_rows.resize(md.joints.size());
            evaluate(md, s.anim, hold >= 0 && s.anim.clip >= 0 ? double(hold * md.clips[std::size_t(s.anim.clip)].duration) : now, shown_rows);
            r3.draw_skinned(s.model, in, shown_rows);
        }
        hands.clear();
        for (Unit3& u : units) {
            evaluate(champ, u.anim, now, rows);
            Instance in{place(ground(u.x, u.z), u.yaw, k_champ), u.picked ? Vec4{1.6f, 1.6f, 1.3f, 1} : Vec4{1, 1, 1, 1}, {}};
            std::copy_n(u.team, 4, in.team);
            r3.draw_skinned(m_champ, in, rows);
            if (fx_on) hands.push_back({hand_point(hand, rows, in.world), std::uint8_t(fx_show ? Team::FireNation : u.team[1] > u.team[0] ? Team::EarthNation : Team::FireNation)});
        }
        if (fx_on) {  // ---- [U-667] this frame's effects
            Effects& fx = r3.effects();
            fx.set_hands(hands);
            if (!flag(argc, argv, "--no-unit-fade")) {  // [U-682] the effects fade over the champions' bodies (--no-unit-fade: as before)
                std::vector<FxUnit> bodies;
                for (const Unit3& u : units) bodies.push_back({ground(u.x, u.z), ground(u.x, u.z) + Vec3{0, (champ.hi.y - champ.lo.y) * k_champ, 0}, 0.3f * kUnitsPerMetre * k_champ / kUnitsPerMetre * 2.f});
                fx.set_units(bodies);
            }
            fx_list.clear();
            if (fx_show) {
                showcase_fx(sheet_x, sheet_y, now, fx_list);
                for (std::size_t i = 0; i < units.size(); ++i) {  // each champion casts: its projectile leaves the hand at the release of the cast
                    static const SubElement kSub[] = {SubElement::Fire, SubElement::Water, SubElement::Lightning, SubElement::Ice, SubElement::Air, SubElement::Earth};
                    const Unit3& u = units[i];
                    const double since = now - u.anim.start, k = std::floor(since / double(cast_len) - 0.45);
                    const double age = since - (k + 0.45) * double(cast_len);
                    if (k < 0 || age > 0.9) continue;
                    net::NetFx b{};
                    const SubElement sub = kSub[i % 6];
                    b.id = 880'000 + std::uint32_t(i) * 1'000 + std::uint32_t(k) % 1'000, b.seed = b.id, b.team = std::uint8_t(Team::FireNation);
                    b.kind = std::uint8_t(sub == SubElement::Earth ? FxKind::Boulder : FxKind::Bolt), b.sub = std::uint8_t(sub);
                    if (auto_hands) b.kind = std::uint8_t(FxKind::Auto), b.vpad = std::uint8_t(1 + (i * 5 + std::size_t(k)) % 19);  // [U-684] an autoattack of that AutoLook, out of the hand
                    b.x = std::int32_t(u.x), b.y = std::int32_t(u.z - 20 - float(age) * 900.f), b.radius = 26, b.dx = 0, b.dy = -32'000, b.armed = true, b.vchamp = -1;
                    b.life = std::uint8_t(std::min(255.0, age / 0.9 * 255));
                    fx_list.push_back(b);
                }
                static const SubElement kMarks[4] = {SubElement::Earth, SubElement::Water, SubElement::Fire, SubElement::Air};
                for (int a = 0; a < 4; ++a) fx.marked(sheet_x + (float(a) - 1.5f) * 340.f, sheet_y - 860, 120, kMarks[a]);  // [U-603]
                fx.storm(sheet_x - 1250, sheet_y - 420, 230);  // [U-562]
                static const char* kLabels[4] = {"Firestorm - strong +20%", "Steam - minimal", "Kyren: Avatar State - unique", "Clash - 34% left"};
                static const std::uint32_t kLabelCol[4] = {0xff7030, 0xe0e8f0, 0xb0f0ff, 0xffb090};
                for (int a = 0; a < 4; ++a) fx.label(ground(sheet_x + (float(a) - 1.5f) * 480.f, sheet_y - 760) + Vec3{0, 60, 0}, kLabels[a], fx_hex(kLabelCol[a]));  // [U-640]
                for (std::size_t i = 0; i < units.size(); ++i) {  // [U-633] the champions are hit, again and again
                    const float age = float(std::fmod(now + double(i) * 0.37, 0.8));
                    const Vec3 mid = ground(units[i].x, units[i].z) + Vec3{0, champ.hi.y * k_champ * 0.55f, 0};
                    static const std::uint32_t kHitCol[3] = {0xff6a14, 0x46a5f0, 0xa0a0a0};
                    fx.hit(mid, 70, fx_hex(kHitCol[i % 3]), age, std::uint32_t(i * 977 + std::uint32_t(now / 0.8)));
                }
                const Vec3 shield_at = ground(units.empty() ? sheet_x : units[0].x, units.empty() ? sheet_y : units[0].z) + Vec3{0, champ.hi.y * k_champ * 0.5f, 0};
                fx.shield(shield_at, champ.hi.y * k_champ * 0.6f, fx_hex(0x9fe0ff));
                fx.chain(ground(sheet_x - 600, sheet_y + 560) + Vec3{0, 60, 0}, ground(sheet_x - 150, sheet_y + 470) + Vec3{0, 60, 0}, fx_hex(0x78beff), true);  // [U-456]
                for (std::size_t i = 1; i < units.size() && i < 4; i += 2) {  // [U-639] two swings being cast: where they will land (one with its own picture)
                    const Unit3& u = units[i];
                    const float q = float(std::fmod(now - u.anim.start, double(cast_len)) / double(cast_len));
                    const Shape sw = fx_shape(FxKind::Cone, std::int32_t(u.x), std::int32_t(u.z) - 40, 0, 220, 250, {0, -kOne}, Flow::Plain, 0, 0, 0, 0);
                    const Shape sweet = sweet_shape(FxKind::Cone, Geo::Auto, SweetZone::Edge, 25, std::int32_t(u.x), std::int32_t(u.z) - 40, 0, 220, 250, {0, -kOne}, 0);
                    fx.windup(sw, &sweet, fx_hex(0xff5a46), q, i == 3 ? own_pic : -1, 0, -1, 1);
                }
                if (own_pic >= 0) {  // [U-639] a ribbon with an own picture scrolling along it
                    std::array<FxPoint, 12> arc{};
                    for (int i = 0; i < 12; ++i) {
                        const float a = float(i) / 11 * 2.4f + 2.0f;
                        arc[std::size_t(i)] = {ground(sheet_x - 1250 + std::cos(a) * 160, sheet_y - 60 + std::sin(a) * 160) + Vec3{0, 50, 0}, 34, {255, 255, 255, 255}};
                    }
                    fx.group(arc[6].p);
                    fx.ribbon(arc, FxBlend::Alpha, FxPattern::Picture, 0, float(now) * 0.6f, 0, own_pic);
                }
            }
            if (fx_fight > 0)  // a big fight: N effects of every kind and element round the crowd, each born again when its time is up
                for (int i = 0; i < fx_fight; ++i) {
                    static const SubElement kSub[] = {SubElement::Water, SubElement::Ice, SubElement::Blood, SubElement::Mud, SubElement::Steam, SubElement::Air, SubElement::Earth,
                                                      SubElement::Lava, SubElement::Metal, SubElement::Fire, SubElement::BlueFire, SubElement::Lightning, SubElement::Physical};
                    static const FxKind kKind[] = {FxKind::Bolt, FxKind::Bolt, FxKind::Burst, FxKind::Field, FxKind::Cone, FxKind::Wave, FxKind::Tornado, FxKind::Boulder, FxKind::Bolt};
                    const auto key = std::uint32_t(i);
                    const float len = 1.2f + 1.8f * rnd01(key, 1);
                    const auto cyc = std::uint32_t((now + double(rnd01(key, 2) * len)) / double(len));
                    const float age = float(std::fmod(now + double(rnd01(key, 2) * len), double(len)));
                    net::NetFx f{};
                    f.id = 700'000 + key * 4'096 + cyc % 4'096, f.seed = f.id;
                    f.sub = std::uint8_t(kSub[std::size_t(rnd01(key, cyc + 3) * 12.99f)]), f.kind = std::uint8_t(kKind[std::size_t(rnd01(key, cyc + 4) * 8.99f)]);
                    f.team = std::uint8_t(i % 2 ? Team::EarthNation : Team::FireNation);
                    const float a = rnd01(key, cyc + 5) * 6.2832f, d = 900.f * std::sqrt(rnd01(key, cyc + 6)), da = rnd01(key, cyc + 7) * 6.2832f;
                    const bool moving = FxKind(f.kind) == FxKind::Bolt || FxKind(f.kind) == FxKind::Boulder || FxKind(f.kind) == FxKind::Wave;
                    f.x = std::int32_t(sheet_x + std::cos(a) * d + (moving ? std::cos(da) * age * 700.f : 0.f));
                    f.y = std::int32_t(sheet_y + std::sin(a) * d + (moving ? std::sin(da) * age * 700.f : 0.f));
                    f.dx = std::int16_t(std::cos(da) * 32'000), f.dy = std::int16_t(std::sin(da) * 32'000);
                    f.radius = std::int16_t(moving ? 24 + 20 * rnd01(key, 8) : 60 + 120 * rnd01(key, 8)), f.width = std::int16_t(FxKind(f.kind) == FxKind::Wave ? 300 : 120);
                    f.length = 380, f.armed = !(FxKind(f.kind) == FxKind::Burst && age < 0.3f), f.life = std::uint8_t(age / len * 255), f.vchamp = -1;
                    f.geo = std::uint8_t(FxKind(f.kind) == FxKind::Field && rnd01(key, 9) < 0.3f ? Geo::Ring : Geo::Auto), f.inner = f.geo ? 40 : 0;
                    fx_list.push_back(f);
                }
            if (!replay.empty()) {  // the recorded frame of this moment, the camera on the thickest crowd of effects
                const double want = double(replay.front().ms) + (replay_from + now) * 1000.0;
                auto it = std::ranges::upper_bound(replay, std::int64_t(want), {}, &FxFrame::ms);
                const FxFrame& fr = *std::prev(it == replay.begin() ? std::next(it) : it);
                const FxFrame* nx = it != replay.end() ? &*it : nullptr;  // (the moves between two records: smooth at any frame rate, as the client's snapshots)
                const float q = nx ? std::clamp(float((want - double(fr.ms)) / double(std::max<std::int64_t>(1, nx->ms - fr.ms))), 0.f, 1.f) : 0.f;
                for (net::NetFx f : fr.fx) {
                    if (nx)
                        if (const auto o = std::ranges::find(nx->fx, f.id, &net::NetFx::id); o != nx->fx.end())
                            f.x = std::int32_t(float(f.x) + float(o->x - f.x) * q), f.y = std::int32_t(float(f.y) + float(o->y - f.y) * q);
                    fx_list.push_back(f);
                }
                int best = -1, best_n = 0;
                for (std::size_t i = 0; i < fr.fx.size(); ++i) {
                    int nb = 0;
                    for (const net::NetFx& o : fr.fx) nb += std::hypot(float(o.x - fr.fx[i].x), float(o.y - fr.fx[i].y)) < 1500.f;
                    if (nb > best_n) best_n = nb, best = int(i);
                }
                if (best >= 0) {
                    const Vec3 want_c = ground(float(fr.fx[std::size_t(best)].x), float(fr.fx[std::size_t(best)].y));
                    fx_centre = frame == 0 || length(want_c - fx_centre) > 1500.f ? want_c : lerp(fx_centre, want_c, std::min(1.f, dt * 3.f));
                }
            }
            FxOwn own;
            own.picture = own_pic;
            own.frames = std::stoi(arg(argc, argv, "--pic-frames", "1")), own.mode = own.frames > 1 ? 1 : 0;  // [U-676] a sheet of N frames played once over the life
            if (auto_looks) {  // [U-684] AutoLook 1 … 19: each flies 300 units east (1.2 s), lands (0.5 s), again; in rows of five
                fx_list.clear();
                for (int l = 1; l < int(AutoLook::Count); ++l) {
                    if (auto_only > 0 && l != auto_only) continue;
                    const double cyc = (now + double(l) * 0.17) / 1.8, age = (cyc - std::floor(cyc)) * 1.8;
                    const float x0 = auto_only > 0 ? sheet_x - 100.f : sheet_x - 900.f + float((l - 1) % 5) * 380.f, z0 = auto_only > 0 ? sheet_y + 120.f : sheet_y - 300.f + float((l - 1) / 5) * 210.f;
                    FxOwn o;
                    o.auto_look = std::uint8_t(l);
                    if (age < 1.2) {
                        net::NetFx f{};
                        f.id = 870'000 + std::uint32_t(l) * 4096 + std::uint32_t(std::floor(cyc)), f.seed = f.id, f.team = std::uint8_t(Team::FireNation);
                        f.kind = std::uint8_t(FxKind::Auto), f.sub = std::uint8_t(SubElement::Fire), f.vchamp = -1, f.radius = 14, f.dx = 32'000, f.dy = 0, f.armed = true;
                        f.x = std::int32_t(x0 + float(age) * 250.f), f.y = std::int32_t(z0), f.life = std::uint8_t(age / 1.2 * 255);
                        fx.add(f, fxv, o);
                    } else {
                        fx.auto_impact(std::uint8_t(l), ground(x0 + 300.f, z0) + Vec3{0, 40, 0}, {1, 0, 0}, 30.f, l % 4 == 0, float(age - 1.2), std::uint32_t(l));
                    }
                }
            } else
            if (!pic_test.empty()) {  // a line (wave), a cone, a circle, a rectangle: each with the test picture, cast along +x
                fx_list.clear();
                for (int q = 0; q < 4; ++q) {
                    net::NetFx o{};
                    o.id = 895'000 + std::uint32_t(q), o.seed = 3, o.vchamp = -1, o.team = std::uint8_t(Team::EarthNation), o.dx = 32'000, o.dy = 0, o.armed = true, o.life = 200;
                    o.kind = std::uint8_t(q == 0 ? FxKind::Wave : q == 1 ? FxKind::Cone : q == 2 ? FxKind::Burst : FxKind::Wave), o.sub = std::uint8_t(SubElement::Fire);
                    o.radius = q == 2 ? 150 : 40, o.width = q == 3 ? 300 : 160, o.length = q == 0 ? 500 : 420;
                    o.geo = std::uint8_t(q == 0 ? Geo::Line : q == 1 ? Geo::Cone : q == 2 ? Geo::Circle : Geo::Rect);
                    o.x = std::int32_t(sheet_x - 250 + (q % 2) * 800), o.y = std::int32_t(sheet_y - 150 + (q / 2) * 450);
                    fx_list.push_back(o);
                }
                for (const net::NetFx& f : fx_list) fx.add(f, fxv, own);
            } else
            for (const net::NetFx& f : fx_list) {
                FxOwn o = f.id == 896'001 || f.id == 896'002 ? own : FxOwn{};
                if (FxKind(f.kind) == FxKind::Auto) o.auto_look = f.vpad;  // [U-684]
                fx.add(f, fxv, o);
            }  // (two skills with an own picture)
            if (comet_q > 0) fx.comet(comet_q);
        }
        SDL_Texture* pic = r3.end();
        const double cpu_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpu0).count();
        SDL_SetRenderTarget(ren, nullptr);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (pic) SDL_RenderTexture(ren, pic, nullptr, nullptr);
        for (const FxLabel& l : r3.effects().screen_labels()) {  // [U-640] the labels over the world: a band of their colour, dark or white text
            const float w = float(l.text.size()) * 8.f + 16.f;
            const SDL_FRect box{l.x - w / 2, l.y - 22, w, 16};
            SDL_SetRenderDrawColor(ren, l.col.r, l.col.g, l.col.b, 215);
            SDL_RenderFillRect(ren, &box);
            SDL_SetRenderDrawColor(ren, 22, 16, 26, 235);
            SDL_RenderRect(ren, &box);
            const bool light = l.col.r * 3 + l.col.g * 6 + l.col.b > 1'500;
            SDL_SetRenderDrawColor(ren, light ? 24 : 255, light ? 18 : 255, light ? 28 : 255, 255);
            SDL_RenderDebugText(ren, box.x + 8, box.y + 4, l.text.c_str());
        }
        const Renderer::Stats& st = r3.stats();
        const Effects::Stats& fs = r3.effects().stats();
        const std::string hud = std::format("mode {}  MSAA {}x  {:02}:00  draws {}  instances {}  culled {}  chunks {}  triangles {:.2f} M", mode, r3.samples(), int(hour), st.draws,
                                            st.instances, st.culled, st.chunks, double(st.triangles) / 1e6) +
                                (fx_on ? std::format("  | fx {} ({} {}): {} groups, {} sprites, {} + {} vertices, {} decals, {} particles, {} draws", fx_list.size(),
                                                     fxv.level < 4 ? std::format("level {}", fxv.level) : fxv.drawn ? "drawn" : "soft", fxv.dev ? "dev" : "",
                                                     fs.groups, fs.sprites, fs.vertices, fs.solid_vertices, fs.decals, fs.particles, fs.draws)
                                       : std::string());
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
        if (frame > 30) bench_ms += ms, bench_cpu += cpu_ms, ++bench_n;  // (the first frames compile pipelines and fill caches)
        if (std::chrono::duration<double>(done - report).count() >= 1.0) {
            std::println("{:6.0f} FPS  frame {:.2f} ms (max {:.2f})  cpu {:.2f} ms  | {}", 1000.0 * n / sum_ms, sum_ms / n, max_ms, cpu_sum / n, hud);
            report = done, n = 0, sum_ms = max_ms = cpu_sum = 0;
        }
        if (frames > 0 && frame >= frames && shot.empty()) running = false;
    }
    if (bench_n > 0) {
        const Renderer::Stats& st = r3.stats();
        const Effects::Stats& fs = r3.effects().stats();
        std::println("RESULT mode {} units {} trees {} MSAA {}x {}x{}: mean frame {:.3f} ms = {:.0f} FPS over {} frames (cpu {:.3f} ms); last frame: {} draws, {} instances, {} culled, {} chunks, {:.2f} M triangles{}",
                     mode, n_units, n_trees, r3.samples(), W, H, bench_ms / bench_n, 1000.0 * bench_n / bench_ms, bench_n, bench_cpu / bench_n, st.draws, st.instances, st.culled, st.chunks,
                     double(st.triangles) / 1e6,
                     fx_on ? std::format("; effects {}: {} groups, {} sprites, {} + {} vertices, {} decals, {} particles, {} draws", fx_list.size(), fs.groups, fs.sprites, fs.vertices,
                                         fs.solid_vertices, fs.decals, fs.particles, fs.draws)
                           : std::string());
    }
    return 0;
}
