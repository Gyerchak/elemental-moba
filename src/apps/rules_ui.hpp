#pragma once
// [U-718] The rules of a match that the map maker sets besides its own numbers (maps.hpp MapRules): the game keys (match/pipeline.hpp),
// the numbers and lists of the mode blocks, the shop lists, the boss, the objects a mode places (match/modes.hpp), the unit lines
// (mobs/unit_tweaks.hpp), the model variants and the League-like objectives (mobs/objectives.hpp). Every key has its own widget (a bar, a
// choice, a list of entries); the rules are changed in place, the caller compares them before and after (MapRuleDoc::lines) and
// writes what changed: into the map, or into a game version's lines.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "apps/maker_ui.hpp"
#include "game/match/map_file.hpp"

namespace em::makers {

using OpenPick = std::function<void(std::string title, std::vector<Pick> items, std::function<void(const std::string&)> done)>;

class RulesUi {
public:
    // Draws the blocks from y on (y moves below them); only what lies between top and bottom is drawn. tip: the line of help under
    // the window, status: what went wrong (a bad unit line).
    void draw(tool::Window& win, const OpenPick& pick, MapRuleDoc& rules, float x, float& y, float w, float top, float bottom, std::string& tip, std::string& status);
    std::vector<std::pair<std::string, float>> sections;  // [U-775] current scroll destinations
    void reset() { typed_.clear(); }  // (another map, another level: the texts being typed are not these rules')

private:
    struct Ctx {
        tool::Window* win = nullptr;
        const OpenPick* pick = nullptr;
        MapRuleDoc* ru = nullptr;
        float x = 0, w = 0, top = 0, bottom = 0;
        float* y = nullptr;
        std::string* tip = nullptr;
        std::string* status = nullptr;
        [[nodiscard]] bool seen(float h = 26) const { return *y + h > top - 4 && *y < bottom; }
    };
    Ctx c_;
    Fold fold_;
    // [U-775] Address widgets by key. A hash collision could operate two
    // unrelated fields when several blocks were expanded.
    std::map<std::string, int> fields_;
    int field_id(const std::string& id) {
        return fields_.try_emplace(id, 50000 + int(fields_.size())).first->second;
    }
    std::map<std::string, std::string> typed_;  // the texts being typed, per row

    // widgets
    bool bar(const std::string& id, const std::string& title, int set);
    bool toggle(const std::string& label, bool on, float width = 0);
    bool text_row(const std::string& id, const std::string& label, const std::string& now, std::string& out, std::size_t max_len = 120);
    bool bar_row(const std::string& id, const std::string& label, int& v, int lo, int hi, int tlo, int thi);
    void choose(const std::string& title, const std::string& shown, std::vector<Pick> items, std::function<void(const std::string&)> done);
    void tokens(const std::string& title, const std::vector<std::string>& list, std::vector<Pick> options, std::function<void(std::vector<std::string>)> set);
    // blocks
    void game_keys();
    void mode_numbers();
    void mode_lists();
    void shop_and_boss();
    void mode_objects();
    void unit_lines();
    void variants();
    void objectives();
};

}  // namespace em::makers
