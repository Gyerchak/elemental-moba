#pragma once
// [U-510][U-511] What the small apps (champion maker, server) share with the game: the game folder, a Vulkan window, the
// immediate-mode UI input of client/draw.hpp, the language, opening another program of the build.
#include <SDL3/SDL.h>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <string>

#include "client/draw.hpp"

namespace em::tool {

void go_to_game_folder();          // the game may be started from anywhere: work from where resourcepacks/ and lang/ are
[[nodiscard]] std::string lan_address();
// [U-537] asks a public STUN server what this network's address looks like from outside (only on the user's click). Empty = no answer.
[[nodiscard]] std::string public_address(std::string* error = nullptr);
[[nodiscard]] std::string language_of_game();          // `language=` of settings.cfg ("en" if none)
[[nodiscard]] std::string next_language(const std::string& code);  // the next one of lang/ (cycles)
bool open_program(const char* name, std::string* error = nullptr);  // starts em_… next to this program; it runs on its own
// [U-596] how much a row of buttons (these widths, 4 px apart) must shrink to fit between x0 and x1 (1 = it fits as it is)
[[nodiscard]] inline float fit_row(float x0, float x1, std::initializer_list<float> widths) {
    float sum = 0;
    for (const float w : widths) sum += w + 4;
    return sum > 0 && x1 - x0 < sum ? std::max(0.5f, (x1 - x0) / sum) : 1.f;
}

// [U-529] what a maker asked for when it was left, when it runs inside the game's window
struct ToolExit {
    bool quit = false;                   // the whole window was closed
    std::string practice_file, practice_map;  // "Test in practice": go straight into it
    std::string use_version;             // [U-535] switch the game to this version
};

class Window {
public:
    bool open(const char* title, int w, int h);
    void attach(SDL_Window* w, SDL_Renderer* r);  // [U-529] inside the window of the game: nothing of it is closed at the end
    [[nodiscard]] bool embedded() const { return embedded_; }
    // [U-596] where a tool's top bar must end: the language button (and in the game the Back button) sit right of it
    [[nodiscard]] float bar_end() const { return w - (embedded_ ? 290.f : 130.f); }
    void leave() { closing_ = true; }
    ToolExit exit;
    enum class Shortcut { None, Undo, Redo, Save };
    Shortcut shortcut = Shortcut::None;
    bool escape = false;  // [U-775] one press, for the innermost open editor panel
    bool dirty = false;                  // unsaved work: Back asks a second click
    ~Window();
    // One frame: reads the input; `extra` sees every event first. Returns false when the window is closed.
    bool begin(const std::function<void(const SDL_Event&)>& extra = {});
    void end();
    [[nodiscard]] SDL_Renderer* ren() const { return ren_; }
    [[nodiscard]] SDL_Window* win() const { return win_; }
    gfx::Ui ui;
    float w = 0, h = 0;
    double now_s = 0;

private:
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    std::uint64_t t0_ = 0;
    int frames_ = 0;
    bool closing_ = false, embedded_ = false;
    int back_armed_ = 0;
};

// [fin-ui] (a test: EM_MAKER_TOUR=<prefix>: a maker goes through its screens by itself, a picture of each as <prefix>_<name>.bmp, then it leaves.
//  run() is called every frame after the drawing: set(i) puts screen i on, name(i) names its picture. Saves nothing.)
class Tour {
public:
    template <class Set, class Name>
    void run(Window& w, std::size_t n, Set&& set, Name&& name) {
        if (!prefix_ || --wait_ > 0) return;
        if (idx_ >= 0)
            if (SDL_Surface* pic = SDL_RenderReadPixels(w.ren(), nullptr)) {
                SDL_SaveBMP(pic, (std::string(prefix_) + "_" + name(std::size_t(idx_)) + ".bmp").c_str());
                SDL_DestroySurface(pic);
            }
        if (++idx_ >= int(n)) return w.leave();
        set(std::size_t(idx_));
        wait_ = 10;
    }

private:
    const char* prefix_ = SDL_getenv("EM_MAKER_TOUR");
    int idx_ = -1, wait_ = 12;
};

}  // namespace em::tool
