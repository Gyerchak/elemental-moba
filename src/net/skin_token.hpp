#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "net/protocol.hpp"

namespace em::net {

// Optional protocol-47 trailer after the length-delimited BMP. Old peers stop
// at the BMP. The token can accompany an empty BMP for an installed 3D skin.
inline constexpr std::uint32_t kSkinTokenMagic = 0x314e4b53;  // SKN1
inline constexpr std::size_t kMaxSkinKey = 64, kMaxSkinKit = 96;
inline constexpr std::size_t kMaxSkinBmp = 512 * 1024;

struct SkinToken {
    std::string kit, key;
};

constexpr bool valid_skin_key(std::string_view key) {
    return !key.empty() && key.size() <= kMaxSkinKey && std::ranges::all_of(key, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

constexpr bool valid_skin_kit(std::string_view kit) {
    return !kit.empty() && kit.size() <= kMaxSkinKit && std::ranges::all_of(kit, [](unsigned char c) {
        return c >= 32 && c != 127;
    });
}

static_assert(valid_skin_key("winter_tint6") && !valid_skin_key("../winter") &&
              !valid_skin_key("winter/snow") && !valid_skin_key("") && !valid_skin_key(std::string_view("x\0y", 3)));
static_assert(valid_skin_kit("Archer_1_10") && !valid_skin_kit("Archer\n1.10"));
static_assert(!valid_skin_key("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-x"));
static_assert(kProtocol == 47 && kMaxSkinKey <= 64 && kMaxSkinKit <= 96);

inline std::string_view skin_kit_name(int champ) {
    const auto roster = champions();
    return champ >= 0 && std::size_t(champ) < roster.size() ? roster[std::size_t(champ)].name : std::string_view{};
}

inline void write_skin_token(Writer& w, const SkinToken& skin) {
    if (!valid_skin_kit(skin.kit) || !valid_skin_key(skin.key)) return;
    w.put(kSkinTokenMagic);
    w.str(skin.kit);
    w.str(skin.key);
}

inline std::optional<SkinToken> read_skin_token(Reader& r) {
    if (r.get<std::uint32_t>() != kSkinTokenMagic) return std::nullopt;
    SkinToken skin{r.str(kMaxSkinKit), r.str(kMaxSkinKey)};
    if (r.bad() || !r.done() || !valid_skin_kit(skin.kit) || !valid_skin_key(skin.key)) return std::nullopt;
    return skin;
}

}  // namespace em::net
