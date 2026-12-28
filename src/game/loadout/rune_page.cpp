#include "game/loadout/rune_page.hpp"
#include "game/loadout/classic_hooks.hpp"
#include "game/content.hpp"
#include <algorithm>
#include <format>
#include <numeric>

namespace em::rune_page {
namespace {
#include "rune_catalogue.inc"
constexpr Row empty{};
constexpr auto check(const Catalogue& c, int expected) {
    int n = 0;
    for (auto& path : c)
        for (auto& choices : path) {
            if (!choices[2].id) return false;
            for (auto& v : choices) if (v.id) {
                ++n;
                int copies = 0;
                for (auto& p : c) for (auto& r : p) for (auto& a : r) copies += a.id == v.id;
                if (copies != 1 || v.name.empty()) return false;
            }
        }
    return n == expected;
}
static_assert(check(catalogue2,63) && check(catalogue3,62));
constexpr std::string_view shards[2][3][3]{
    {{"+9 adaptive force", "+10% attack speed", "+1–10% cooldown reduction"},
     {"+9 adaptive force", "+6 armor", "+8 magic resistance"},
     {"+15–90 health", "+6 armor", "+8 magic resistance"}},
    {{"+9 adaptive force", "+10% attack speed", "+8 ability haste"},
     {"+9 adaptive force", "+2.5% move speed", "+10–200 health"},
     {"+65 health", "+15% tenacity and slow resist", "+10–200 health"}}
};
}
const Catalogue& catalogue(int era) { return era == 2 ? catalogue2 : catalogue3; }
const Row& row(int era, int path, int tier) {
    return reforged(era) && path>=0 && path<5 && tier>=0 && tier<4
        ? catalogue(era)[std::size_t(path)][std::size_t(tier)] : empty;
}
std::string_view shard(int era, int tier, int index) {
    if (!reforged(era) || tier<0 || tier>=3 || index<0 || index>=3) return {};
    return shards[era-2][tier][index];
}
LeaguePage preset(std::uint8_t era, Role role) {
    if (era==1) return classic510::default_page(role);
    LeaguePage p;
    if (!reforged(era)) return p;
    p.era=era;
    switch (role) {
        case Role::Mage: p.primary=2; p.secondary=1; p.major={1,1,0,0}; p.minor={1,255,1}; break;
        case Role::Assassin: p.primary=1; p.secondary=2; p.major={0,2,1,0}; p.minor={255,2,0}; break;
        case Role::Tank: p.primary=3; p.secondary=0; p.major={0,0,0,0}; p.minor={1,1,255}; break;
        case Role::Support: p.primary=3; p.secondary=2; p.major={2,1,2,1}; p.minor={1,0,255}; break;
        case Role::Marksman: p.major={0,1,0,0}; p.minor={1,255,0}; p.shards[0]=1; break;
        case Role::Fighter: p.major={3,1,0,2}; p.secondary=3; p.minor={255,2,0}; p.shards[0]=1; break;
    }
    return p;
}
LeaguePage canonical(const LeaguePage& in, std::uint8_t era) {
    if (!era || era>3) return {};
    if (in.era!=era) return preset(era,Role::Fighter);
    LeaguePage p;
    p.era=era;
    if (era==1) {
        p.stones=in.stones;
        p.ranks=in.ranks;
        classic510::validate(p);
        return p;
    }
    p.primary=in.primary<5 ? in.primary : 0;
    p.secondary=in.secondary<5 && in.secondary!=p.primary ? in.secondary : (p.primary+1)%5;
    for (int i=0;i<4;++i) {
        auto v=in.major[i];
        if (v<4 && row(era,p.primary,i)[v].id) p.major[i]=v;
    }
    p.minor.fill(255);
    int left=2;
    for (int i=0;i<3;++i) {
        auto v=in.minor[i];
        if (left && v<4 && row(era,p.secondary,i+1)[v].id) { p.minor[i]=v; --left; }
        if (in.shards[i]<3) p.shards[i]=in.shards[i];
    }
    for (auto& v : p.minor) if (left && v==255) { v=0; --left; }
    return p;
}
std::array<Choice,6> picks(const LeaguePage& p) {
    std::array<Choice,6> out{};
    if (!reforged(p.era)) return out;
    for (int i=0;i<4;++i)
        if (p.major[i]<4) out[i]=row(p.era,p.primary,i)[p.major[i]];
    int n=4;
    for (int i=0;i<3 && n<6;++i)
        if (p.minor[i]<4) out[n++]=row(p.era,p.secondary,i+1)[p.minor[i]];
    return out;
}
bool has(const LeaguePage& p, int id) {
    if (!reforged(p.era) || !id || p.primary>=5 || p.secondary>=5) return false;
    const auto& c=catalogue(p.era);
    for (int i=0;i<4;++i)
        if (p.major[i]<4 && c[p.primary][i][p.major[i]].id==id) return true;
    for (int i=0;i<3;++i)
        if (p.minor[i]<4 && c[p.secondary][i+1][p.minor[i]].id==id) return true;
    return false;
}
std::string summary(const LeaguePage& p) {
    if (p.era==1)
        return std::format("5.10 · {}/30 runes · {}/30 masteries",30-std::ranges::count(p.stones,0),
                           std::accumulate(p.ranks.begin(),p.ranks.end(),0));
    if (!reforged(p.era)) return {};
    const auto clean=canonical(p,p.era);
    return std::format("{} · {} / {} · {}",labels[p.era],paths[clean.primary],paths[clean.secondary],picks(clean)[0].name);
}
} // namespace em::rune_page
