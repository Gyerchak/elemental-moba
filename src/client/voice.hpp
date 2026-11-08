#pragma once
// [X-23][U-553] The voice codec: 16 kHz mono, IMA ADPCM (4 : 1, about 64 kbit/s). The voice chat itself runs in its own program (em_voice).
#include <cstdint>
#include <string>
#include <vector>

namespace em {

struct Voice {
    [[nodiscard]] static std::string encode(const std::int16_t* pcm, int n);
    [[nodiscard]] static std::vector<std::int16_t> decode(const std::string& packet);
};

}  // namespace em
