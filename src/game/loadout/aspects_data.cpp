// [U-680] [fin-aspects] The built-in champions' aspects (Claude ideas [X-113], edit freely): 6 per champion, by name.
// change = .champ skill lines of ONE skill (docs/champion-file.md §3), ";" between them; group > 0 = the variants that exclude
// each other; ultimate = 1 only on an aspect of an ultimate (rare). Checked by ./build/dump_content --check-aspects.
#include "game/loadout/aspects.hpp"

namespace em {

namespace {
constexpr BuiltinAspects kTable[] = {
    {"Ember Monk", {{}}},
};
}  // namespace

std::span<const BuiltinAspects> builtin_aspect_table() { return kTable; }

}  // namespace em
