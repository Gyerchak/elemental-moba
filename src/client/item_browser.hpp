#pragma once
// [U-220][U-236][U-245] The shop / item browser, LoL-like: categories + search on the left, sorting,
// an icon grid in the middle, and the clicked item's tooltip (stats, how they stack, active, limits)
// with the PRICE AT THE BOTTOM. Used in the main menu (builds) and in the match (buying).
// [U-745] rebuilt like League's shop: tabs (Recommended / All items), combinable stat filters, the grid grouped by tier, the
// recipe tree with what I own, a click selects and a right-click / double-click buys, the button says why it cannot buy, the
// Item Queue, selling and undo by the sim's own numbers (research: work/…/research/shop-league.md)
#include <SDL3/SDL.h>

#include <cstdint>
#include <array>
#include <algorithm>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "client/draw.hpp"
#include "core/items.hpp"

namespace em {

enum class ItemCategory : std::uint8_t {
    All, Attack, ElementalPower, AttackSpeed, Health, Defence, ElementalDefence, MoveSpeed, Haste,
    SkillSize, ElementResist, SlowResist, Actives, Count
};

struct ItemBrowser {
    // [U-776] Share the exact shop bounds between layout and pointer capture.
    static float match_height(float height) { return std::min(height - 32, std::clamp(height - 200, 400.f, 620.f)); }
    std::uint32_t cats = 0;      // [U-745] the stat filters on (bit = ItemCategory; 0 = none): an item must match each (League)
    int sort = 0;                // [U-745] 0 by tier (League), 1 name, 2 price up, 3 price down, 4 amount of the chosen stats, 5 gold efficiency [U-547]
    bool reverse = false;        // [U-745] League's "Swap Item Order"
    std::vector<std::string> sort_stats;  // [U-547] the stats that count (empty = all of them)
    bool choosing_stats = false;
    int selected = -1;           // clicked item
    int tree_root = -1;          // [U-745] the item whose recipe tree is shown (a click on a part inside it keeps the tree, like League)
    int tier = -1;               // [U-261] −1 all, 0 basic, 1 epic, 2 legendary
    std::string search;
    const Bag* bag = nullptr;    // [U-261] my items (in the match): prices count the parts I carry
    void use_menu_profile();
    [[nodiscard]] bool available(int item) const;
    std::uint16_t features = 0;
    bool classic = true;        // [U-416] show the classic-only items (LoL- / Dota-like rule sets)
    std::uint8_t ruleset = 0;   // [U-745] RuleSet: the tier names (Smite-like: Tier 1 … 3), no Starter group in the Dota-like one

    // [U-619] League-like shop extras. In: `recommended` (filled by the caller, in the order to show).
    // The class filter (−1 = all) uses the same Role values as champions. Out (per draw): `sell_slot` (−1 = none) and `undo`.
    bool recommended_on = false;
    std::vector<int> recommended;
    bool recommended_build = false;  // [U-745] `recommended` is my own build: shown in its order, not by tier
    std::string recommended_why;  // "Your build: …" / "For a Mage"
    int role = -1;                // class filter: Role, −1 = all classes
    float scroll = 0;             // grid scroll (px)
    int sell_slot = -1;
    bool undo = false;
    int bag_sel = -1;             // my clicked slot (for selling)

    // [U-745] in the match (bag set): what the sim says (NetMe): where I may shop now (ShopAt bits), what selling each slot pays (−1: not
    // here), the undo steps and the gold the newest gives back, my stash, charges, level and the role quest slot
    std::uint8_t shop_at = 0;
    const std::int32_t* sell_gold = nullptr;
    int undo_n = 0, undo_gold = 0;
    std::span<const std::int16_t> stash;
    const std::uint8_t* charges = nullptr;
    int level = 99;
    bool role_slot = false;
    int queued = -1;              // [U-745] League's Item Queue: one item, shown on the HUD by the gold
    bool focus_search = false;    // [U-745] Ctrl+L: the search field takes the keys
    bool buy_parts = false;       // [U-745] out: buy the returned item by its parts (CmdKind::BuyParts)
    static constexpr int kSearchId = 70;  // (gfx::Ui::focus of the search field)

    // Draws the browser in (x, y, w, h). `action` is the button under the tooltip ("Add to build"; in the match the button says
    // what buying does, like League's); `can` says if it is allowed now (menus); returns the item when it is bought / added, else −1.
    int draw(SDL_Renderer* r, gfx::Ui& ui, float x, float y, float w, float h, std::string_view action,
             const std::function<bool(int)>& can, int gold = -1);
    // [U-745] the queued item leaves the queue once I carry one more of it (bought, by the button or by its parts)
    void step_queue(const Bag& b);

private:
    struct Act {  // [U-745] what the button does for an item now, League's labels
        std::string label, why;
        bool on = false, parts = false, queue = false, locked = false;
    };
    [[nodiscard]] Act act_for(int item, int gold, std::string_view action, const std::function<bool(int)>& can) const;
    [[nodiscard]] std::string lock_why(int item, const BuyPlan& plan, int place) const;
    int act(int item, int gold, std::string_view action, const std::function<bool(int)>& can);  // the button / right-click / double-click
    [[nodiscard]] int picked(SDL_Renderer* r, gfx::Ui& ui, int item, float x, float y, float s, float width = 0, bool in_pane = true);  // a click on an icon: 0 none, 1 select, 2 buy
    // Cache only catalogue membership and order. Inventory, permission,
    // gold and cooldowns still use the current snapshot on every draw.
    struct Catalogue {
        std::uint64_t revision = 0;
        unsigned rules = 0;
        std::uint32_t cats = 0;
        int role = 0, tier = 0, sort = 0, group = -1;
        std::uint16_t features = 0;
        std::uint8_t ruleset = 0;
        bool classic = false, reverse = false, recommended = false, build = false;
        std::string lang, search;
        std::vector<std::string> stats;
        std::vector<int> picks, order;
    } catalogue_;
    // A quick-buy shelf follows the active rules and item definitions, independently of grid filters.
    struct Shelf {
        std::uint64_t revision = 0;
        unsigned rules = 0;
        std::uint16_t features = 0;
        bool classic = false;
        std::uint8_t ruleset = 0;
        std::array<std::vector<int>, 2> rows;
        std::array<int, 2> pages{};
    } shelf_;
    bool pinned_ = true, shelf_open_ = false;
    int group_ = -1;  // Starter, consumables, or boots. Independent of stat filters.
    int queued_have_ = 0;
    int click_item_ = -1;
    std::uint64_t click_ms_ = 0;
    // [U-776] Each pane owns its scroll offset. Narrow layouts share the grid with the filters.
    float filter_scroll_ = 0, stat_scroll_ = 0, desc_scroll_ = 0, desc_height_ = 0;
    bool filters_open_ = false, details_open_ = false;
    int desc_for_ = -1;
    bool into_open_ = false;
    int buy_now_ = -1;
};

// [U-619] the items a class buys (League-like "Recommended"): [U-745] starters, consumables and boots, then the best value per tier by
// the class's core stats (`ruleset`: the Dota-like set has no starters)
[[nodiscard]] std::vector<int> recommended_items(int role, std::uint16_t features, bool classic, std::uint8_t ruleset);
// A granted item can be visible without being sold (quest evolutions and drops).
[[nodiscard]] bool held_item_visible(int item);
[[nodiscard]] int shop_price(int item);
// Item icon: the resource pack picture if there is one [U-257], else colour by main stat + two letters [U-236].
void draw_item_icon(SDL_Renderer* r, int item, float x, float y, float size);
// Where item pictures come from (set once by the app; returns nullptr when a pack has none).
void set_item_icon_source(std::function<SDL_Texture*(int item)> f);
// Every stat line of an item, already translated, with the stacking rule [U-219].
std::vector<std::string> item_lines(const ItemDef& d);

}  // namespace em
