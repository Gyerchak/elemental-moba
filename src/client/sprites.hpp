#pragma once
// [U-258] Sprite sheets rendered from the Blender placeholder models (tools/art/make_models.py):
//   resourcepacks/<pack>/models/<id>/sheet.png + sheet.txt   (rows = 8 directions, columns = animation frames)
// <id>: champion id ("ember_monk"), minion_melee / _ranged / _siege / _super, a monster ("spirit_wolf"),
// turret / inhibitor / nexus, tree / bush. Missing sheet → the game draws its old placeholder shapes.
// A skin may bring its own model: resourcepacks/<pack>/champions/<id>/skins/<skin>/model/sheet.png + sheet.txt.
#include <SDL3/SDL.h>

#include <atomic>
#include <map>
#include <mutex>
#include <vector>
#include <memory>
#include <string>

#include "client/draw.hpp"
#include "client/resources.hpp"

namespace em {

inline constexpr float kUnitsPerMetre = 38.9f;  // champion 1.8 m = 70 game units

// [U-663] ONE model format for everything that stands on the map (units, buildings, trees, rocks …): `dirs N` directions (the model
// turned in N equal steps, 0 = facing screen right, then clockwise; 8 for animated units, more for still things), `pitches a b …` the
// camera heights it was rendered from (degrees above the ground, the first = the classic view's 51.7; none = only that one), per
// animation its frames. Frames sit in rows (pitch · dirs + dir) and columns (the animations' frames), or with `grid C` one after
// another, C per row (a still model with many views), or [U-639] trimmed on pages (`page` / `t` lines). ENGINE-EXTRAS.md [X-296].
struct SpriteSheet {
    SDL_Texture* tex = nullptr;
    int px = 128, dirs = 8;
    std::vector<float> pitches{51.7f};  // [U-663] degrees above the ground, one row block each
    int grid = 0, cols = 1;             // [U-663] `grid C` (0: rows × columns), cols = the frame columns of all animations
    float ortho_m = 2.6f, ax = 0.5f, ay = 0.8f;
    struct Anim {
        int col = 0, n = 1, fps = 6;
        float x0 = 0, y0 = 0, x1 = 1, y1 = 1;  // [U-627] where its picture really is in the frame (0…1, every frame and direction)
        float ortho = 0, ay = -1;               // [U-630] `anim … <ortho_m> <anchor y>`: its own frame (a re-rendered fall needs a wider one)
        std::vector<SDL_FRect> at_view;        // [U-663] the same box per view (pitch · dirs + dir; x0, y0, x1, y1): each side its own
    };
    [[nodiscard]] float ortho_of(const Anim& a) const { return a.ortho > 0 ? a.ortho : ortho_m; }  // [U-630]
    [[nodiscard]] float ay_of(const Anim& a) const { return a.ay >= 0 ? a.ay : ay; }
    std::map<std::string, Anim> anims;
    std::map<std::string, std::string> use;  // [U-486] `use <key> <anim>`: this model plays <anim> for <key>
    int wrap = 0;                            // [U-486] `wrap N`: N frames per block row, blocks stacked (big sheets)
    float hand_fwd = -1, hand_up = -1;       // [U-632] `hand <forward> <up>`: where its attacks / skills leave, × the model's height (−1: the default)
    float tex_scale = 1;                     // [U-502] the texture is this much smaller than the original sheet
    bool owned = false;                      // … a scaled copy of ours (destroyed on a quality change)
    // [U-639] a sheet of TRIMMED frames on several pictures: `page <file> [use_only]` lines (the first page = `tex`), then one
    // `t <page> <x> <y> <w> <h> <fx> <fy> <fw> <fh>` line per frame and view (frame order of the anim lines, views() each, in the
    // view order pitch · dirs + dir): its pixels on the page and the box (fx, fy, fw, fh) it covers in the frame of frame_px. A
    // use_only page (extra animations) is loaded only when a `use` line names an animation on it. No page lines: the grid of whole frames.
    struct Page {
        std::string file;
        bool use_only = false;
        SDL_Texture* tex = nullptr;
        float scale = 1;  // the texture is this much smaller than the page (quality, a too-small graphics card)
    };
    struct Tile {
        std::uint16_t page = 0;
        float x = 0, y = 0, w = 0, h = 0, fx = 0, fy = 0, fw = 0, fh = 0;
    };
    std::vector<Page> pages;
    std::vector<Tile> tiles;
    [[nodiscard]] bool page_needed(std::size_t p) const;
    [[nodiscard]] const Anim* used(const std::string& key) const;  // the animation a `use` line (chain) plays for key, nullptr = none
    // the animation for a key: remap → exact → fallback chain (client/anim.hpp); nullptr only for an empty sheet
    [[nodiscard]] const Anim* find(std::string key) const;
    [[nodiscard]] int views() const { return dirs * int(pitches.size()); }  // [U-663] every side at every camera height
    [[nodiscard]] int view(int dir, int pitch) const;                         // … one of them: pitch · dirs + dir (both kept in range)
    [[nodiscard]] SDL_Point cell(int col, int dir, int pitch) const;  // [U-663] where a frame sits in the sheet (in frames)
    [[nodiscard]] int pitch_of(float deg) const;                       // [U-663] the rendered pitch nearest to a view from `deg` above
};

class Sprites {
public:
    void init(Resources* res) { res_ = res; }
    // nullptr = no sheet for this model. [U-502] The ORIGINAL is the biggest sheet there is (models_hd/<id>, else models/<id>);
    // lower qualities use that same sheet scaled down, never another picture.
    const SpriteSheet* get(const std::string& id) {
        if (const SpriteSheet* s = get_dir("models_hd/" + id)) return s;
        return get_dir("models/" + id);
    }
    void preload(const std::vector<std::string>& dirs);  // [U-505] decode these on background threads
    int pump(int max_uploads);                           // uploads finished ones; returns how many are still on the way
    void set_scale(float s);  // [U-502] texture size of every sheet (1 = the original); a change reloads them
    [[nodiscard]] double vram_mib() const;  // [U-665] the graphics memory of every loaded sheet (4 bytes a texel)
    // a sheet in any pack folder, e.g. "champions/ember_monk/skins/comet/model" (a skin's own model)
    const SpriteSheet* get_dir(const std::string& dir);
    // [U-636][U-647] champion select: only the front (direction 2) of the sheet in `dir`, with its idle / cast / attack, the frames
    // made for `px_per_m` screen pixels per metre (crisp at that size, never bigger than the sheet's own; small in memory). Decoded
    // and cut on a thread (never a stall when the pick changes), the texture made here; then it has one direction (draw with dir 0).
    // nullptr while on the way or when there is none; `waited` = seconds on the way (−1: there is none).
    const SpriteSheet* preview(const std::string& dir, int px_per_m, double now_s, double& waited);
    // Draws one frame. (sx, sy) = the ground point on the screen; `scale` = screen px per game unit × size;
    // dir 0…dirs-1 (0 = facing screen right, clockwise); t = seconds into the animation; hold = stop on the last frame; pitch = the
    // rendered camera height (SpriteSheet::pitch_of). World objects are drawn through GameView::draw_model, which picks dir and pitch.
    static void draw(SDL_Renderer* r, const SpriteSheet& s, const std::string& anim, double t, int dir, float sx, float sy,
                     float scale, gfx::Rgba tint = {}, bool hold = false, int pitch = 0);
    static inline float tilt = 0;       // [U-508] degrees, for the next draw (tumbling in the air)
    static inline float sink = 0;       // [U-663] 0…1 of its height under the ground, for the next draw (a collapsing building)
    static inline bool smooth = false;  // [U-501] blend each frame into the next (much smoother motion, any frame count)
    static inline float pixel = 1.f;    // [U-608] one pixel of the target in drawing units (positions snap to it); 0 = no snapping (the turning camera)
    static inline SDL_FRect drawn{};    // [U-627] the screen box of the picture the last draw() made (its opaque part): clicks pick by it

private:
    Resources* res_ = nullptr;
    std::map<std::string, std::unique_ptr<SpriteSheet>> cache_;
    float scale_ = 1;
    struct Job {
        std::string key, dir, txt, png;
    };
    struct Decoded {
        std::string key, dir;
        std::unique_ptr<SpriteSheet> sheet;
        SDL_Surface* pic = nullptr;
        std::vector<SDL_Surface*> page_pics;  // [U-639] one per page (nullptr: not needed)
    };
    void upload(Decoded& d);  // the main thread: textures from the decoded pictures
    std::vector<std::string> pending_;  // decoded on a thread or waiting for the upload
    std::vector<Decoded> done_;
    std::mutex done_mutex_;
    struct PreviewJob {  // [U-636] (shared with its thread: nothing of Sprites is touched there)
        std::string key;
        double started = 0;
        std::atomic<bool> done{false};
        std::unique_ptr<SpriteSheet> sheet;
        SDL_Surface* pic = nullptr;
        SDL_Texture* tex = nullptr;  // (filled a slice per frame: a whole picture at once took 13–27 ms, several in one frame ~60 ms)
        int rows_done = 0;
    };
    double slice_s_ = -1;  // the frame that uploaded a slice already
    struct Preview {
        std::unique_ptr<SpriteSheet> sheet;  // nullptr = there is none
        double used = 0;
    };
    std::map<std::string, Preview> previews_;
    std::vector<std::shared_ptr<PreviewJob>> preview_jobs_;
};

// screen direction 0…7 from a world facing vector (flip = the view is turned 180° for the Earth team)
[[nodiscard]] int sprite_dir(float fx, float fy, bool flip);

}  // namespace em
