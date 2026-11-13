#pragma once
// [U-323][U-324] Auto-buy and auto-levelling: follow the build and the skill order of the setup chosen for my
// champion (auto-buy: a switch of each setup [U-620]; Settings::auto_level, off by default). Call once per frame during a match.
namespace em {
class NetClient;
struct Settings;
struct SavedSetup;
struct ChampionDef;
// [U-323][U-619] the setup chosen for my champion (nullptr = none); `champ` is set to my champion. [U-636] `match` = the one made in
// champion select for this match, used when my champion is `match_champ`
[[nodiscard]] const SavedSetup* my_setup(const NetClient& net, const Settings& set, const ChampionDef*& champ, const SavedSetup* match = nullptr, int match_champ = -1);
void run_auto_play(NetClient& net, const Settings& set, double now_s, const SavedSetup* match = nullptr, int match_champ = -1);
}  // namespace em
