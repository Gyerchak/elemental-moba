#pragma once
#include <algorithm>
#include <cstdlib>
#include <string>

namespace em::net {

// [U-786] LoadState carries both limits as unsigned 16-bit seconds.
inline constexpr int kLoadMinS = 10, kLoadMaxS = 180, kLoadLimitS = 65'535;

inline int loading_seconds(const std::string& text, int fallback) {
    char* end = nullptr;
    const long seconds = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0') return fallback;
    return int(std::clamp<long>(seconds, 0, kLoadLimitS));
}

}  // namespace em::net
