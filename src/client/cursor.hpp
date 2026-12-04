// [U-727] Our own mouse cursor: the Equalist electrified gauntlet (resourcepacks/<pack>/cursors/, drawn by tools/art/cursors.py) in
// five looks, made as SDL colour cursors (they work on Wayland too) with the hotspot at the fingertip (cursors/cursors.txt); its size
// follows the window (32, 48 or 64 px; the bigger pictures serve HiDPI screens). A click throws a short blue-white spark. Options can
// switch back to the system's cursor (Settings::system_cursor).
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <vector>

namespace em {

class Resources;

enum class CursorLook : std::uint8_t { Normal, Attack, Ally, Aim, Unavailable, Count };

class Cursors {
public:
    Cursors() = default;
    Cursors(const Cursors&) = delete;
    Cursors& operator=(const Cursors&) = delete;
    ~Cursors();
    // each frame: the look to show; own = false: the system's cursor (also when the pack has no pictures)
    void show(const Resources& res, SDL_Window* win, CursorLook look, bool own);
    void click(float x, float y, double now_s);  // a click there (render coordinates): its spark
    void draw(SDL_Renderer* r, Resources& res, double now_s);  // the sparks of the last clicks, over everything
    void draw_sheet(SDL_Renderer* r, Resources& res);  // (a test, EM_CURSOR_SHEET=1: every look in the picture, its hotspot marked)

private:
    void make(const Resources& res, int px);
    void drop();
    std::array<SDL_Cursor*, std::size_t(CursorLook::Count)> cur_{};
    std::array<float, 2 * std::size_t(CursorLook::Count)> hot_{};  // each look's hotspot, fractions of its size
    int px_ = 0;            // the size made (0: none yet)
    bool failed_ = false;   // no pictures in the packs: the system's cursor
    bool own_on_ = false;   // ours is shown now
    CursorLook shown_ = CursorLook::Count;
    float spark_px_ = 64;   // a spark's size (render pixels)
    struct Spark {
        float x, y;
        double t;
    };
    std::vector<Spark> sparks_;
};

}  // namespace em
