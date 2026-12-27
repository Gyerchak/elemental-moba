#pragma once

#include <string>
#include <string_view>

#include "game/ai/bot_level.hpp"
#include "client/locale.hpp"

namespace em {

// The server puts the difficulty after each generated bot name. Retain the
// complete name for messages, mute commands and hover details.
[[nodiscard]] inline std::string player_label(const std::string& full) {
    const std::string_view s = full;
    if (s.starts_with("Bot ") && s.ends_with(')')) {
        const auto open = s.rfind(" (");
        if (open != s.npos && open > 4)
            for (std::string_view level : kBotLevelNames)
                if (s.substr(open + 2, s.size() - open - 3) == level) return loc::tr(s.substr(0, open));
    }
    return full;
}

}  // namespace em
