#pragma once
// [X-01][X-02][X-24] Network protocol. enet UDP: channel 0 reliable (lobby, cells, feed, cmds),
// channel 1 unreliable (snapshots). Little-endian byte packing, no external serializer.
// Server-authoritative: clients send only intents (Cmd), the server sends what the team may see.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/abilities.hpp"  // (kSkillSlots: the header compiles on its own, whatever came before it)
#include "core/items.hpp"
#include "game/content.hpp"  // [roster16] ChampId, kMaxChampions
#include "game/fx_script.hpp"  // [U-726] FxScript (fx_script)
#include "game/loadout/loadout.hpp"

namespace em::net {

inline constexpr std::size_t kLongStrMax = 16'000'000;  // [U-518] own champion files up to 64 KB, own maps up to 16 MB
inline constexpr std::uint16_t kProtocol = 47;  // era-specific loadout pages (46 added votes, moderation, controlled units)
//inline constexpr std::uint16_t kProtocol = 44;  // [U-752] BotLevels, per-seat levels in Lobby and EBL1 in replays
//inline constexpr std::uint16_t kProtocol = 43;  // 43: [U-771] Msg ReplayList / ReplayIndex / ReplayGet (a server's stored replays for every client), gamepad / touch input on the client
//inline constexpr std::uint16_t kProtocol = 42;  // 42: [U-769] the generic champions are gone: champion numbers start with the packs' (older builds number them otherwise), replays / histories name their champions
//inline constexpr std::uint16_t kProtocol = 41;  // 41: [U-765] Welcome last_hit_marker, NetMe autoattack timer + my last-hit units, Move / attack-move bits (finish the swing, cursor first)
//inline constexpr std::uint16_t kProtocol = 40;  // 40: [U-726] NetFx key phase (keyq), NetUnit cast_range / cast_width / cast_radius / cast_ms (112 bytes)
//inline constexpr std::uint16_t kProtocol = 39;  // 39: [leftovers] Q / F / G picks int16 (LobbySlot, FinalRow 196 bytes), the cell own-bending bits for 2-8 teams (CellChange.more), the Spectate byte = a team index
//inline constexpr std::uint16_t kProtocol = 38;  // 38: [roster16] champion numbers are int16 (ChampId: lobby picks / bans, the bench, the roster, units, ghosts, mix labels, final rows, kill / recap sources), the own-champion list counts in u16; the loading screen, the pause, the collision box, the batch-3 … 5 unit flags; [U-745] shop Buy parts + sell / undo values in NetMe; [U-735] shared development data; [U-748] Ping / Pong and the slow snapshot parts sent as changes; [U-742] setup parts in the lobby; [U-755] the timeline carries damage to minions / monsters
//inline constexpr std::uint16_t kProtocol = 37;  // 37: the real 3D world, the section systems (League vision / roles / objectives / modes, Dota, Smite), 2–8 teams, aspects, accounts and friends, waypoints, the game-setup pipeline and packs
//inline constexpr std::uint16_t kProtocol = 36;  // 36: match accept, match files, loadouts in MatchStart, shop undo, skill upgrades, new statuses / effects / stats of the core, League, Dota and Smite sections
//inline constexpr std::uint16_t kProtocol = 35;  // 35: snapshots as changes against the last one the client got [U-572]
//inline constexpr std::uint16_t kProtocol = 34;  // 34: Ground Twist, three more companions [U-560][U-561]
//inline constexpr std::uint16_t kProtocol = 33;  // 33: practice tools on any server [U-571]
//inline constexpr std::uint16_t kProtocol = 32;  // 32: voice in its own program, Ice Surf, Tide Ring [U-553][U-556]
//inline constexpr std::uint16_t kProtocol = 31;  // 31: voice chat, lag compensation, Sinkhole, wall push [X-23][X-03]
//inline constexpr std::uint16_t kProtocol = 30;  // 30: mud ground, heat of autoattacks [U-527][U-534]
//inline constexpr std::uint16_t kProtocol = 29;  // 29: versions by content, snapshots [U-525]
//inline constexpr std::uint16_t kProtocol = 28;  // 28: heat levels, new statuses [U-523][U-524]
//inline constexpr std::uint16_t kProtocol = 27;  // 27: version id, version download [U-374][U-375]
//inline constexpr std::uint16_t kProtocol = 26;  // 26: spectators, replays [X-19][X-20]
//inline constexpr std::uint16_t kProtocol = 25;  // 25: server password, match timeline [U-371][U-374]
//inline constexpr std::uint16_t kProtocol = 24;  // 24: own maps are sent to players [U-518]
//inline constexpr std::uint16_t kProtocol = 23;  // 23: mud, polygon skills, skill pictures [U-510][U-513]
//  // 22: companion cooldown on the HUD [U-508]  // 21: damage types + record, companion / body [U-491..U-495]  // 20: snapshot wall order fixed + end marker [U-487]  // 19: animation info (stage, form, dash) [U-486]  // 18: heal / shield / buff power, polymorph, setup per version [U-483][U-484]  // 17: healing received [U-481]  // 16: switchable Dota features, version mods [U-478]  // 15: LoL AP / magic pen, Dota attributes + statuses [U-474..U-476]  // 14: crits, skill powers, sweet spots + shapes [U-461..U-471]  // 13: cast stages, chains, skill visuals, proc + recast timers [U-456..U-459]  // 12: maps, lobby owner / queue, charges [U-420..U-433]  // 11: rule sets, own emotes [U-414][U-416]  // 7: ten item slots [U-322]; 8: cast sources [U-340]; 9: camps, jungle buffs [U-364..U-366]; 10: bounties, companions [U-407][U-413]
inline constexpr std::uint32_t kSnapshotEnd = 0x5EA1ED07;  // [U-487] last 4 bytes of every snapshot ([U-330] after a u16: the server's tick time, 0.01 ms)
inline constexpr std::size_t kSnapBases = 32;  // [U-572] how many sent unit tables each side keeps
// [U-748] the slow parts of a snapshot (state that mostly stays the same from one snapshot to the next) go last, each as its
// change against the same part of the confirmed base: 0 lights · 1 paths + falcons + ghosts · 2 clouds + marked ground ·
// 3 damaged walls + segments · 4 companions + camps + objectives · 5 pickups + the mode block. Each: var length, u8 how
// (0 whole: the bytes · 1 changes: var n + n bytes of xor_pack_bytes against the base's part, cut / padded with zeros to the length ·
// 2 the same as the base's part)
inline constexpr std::size_t kSnapParts = 6;

// [U-572] one record as its change against an older one: (zero bytes to skip, n bytes that differ, those bytes XOR the old) …
// An unchanged unit costs 2 bytes instead of its whole size. Both sides use the same two functions.
// [U-748] the same bytes at the end are not sent at all (the reader stops after its length): an unchanged record is 0 bytes.
inline void xor_pack_bytes(const std::uint8_t* a, const std::uint8_t* b, std::size_t n, std::vector<std::uint8_t>& out) {
    std::size_t i = 0, keep = out.size();
    while (i < n) {
        std::size_t z = i;
        while (z < n && z - i < 255 && a[z] == b[z]) ++z;
        std::size_t l = z;
        while (l < n && l - z < 255 && (a[l] != b[l] || (l + 1 < n && a[l + 1] != b[l + 1]))) ++l;  // (one same byte between two changes stays in)
        out.push_back(std::uint8_t(z - i));
        out.push_back(std::uint8_t(l - z));
        for (std::size_t k = z; k < l; ++k) out.push_back(std::uint8_t(a[k] ^ b[k]));
        if (l > z) keep = out.size();
        i = l;
    }
    out.resize(keep);
}
template <class T>
inline void xor_pack(const T& now, const T& old, std::vector<std::uint8_t>& out) {
    xor_pack_bytes(reinterpret_cast<const std::uint8_t*>(&now), reinterpret_cast<const std::uint8_t*>(&old), sizeof(T), out);
}
inline constexpr std::string_view kVersion = "official-0.1";  // [U-95][X-14]
inline constexpr std::uint16_t kDefaultPort = 7777;
inline constexpr int kMaxPlayers = 32;  // [U-09]

enum class Msg : std::uint8_t {
    // client → server
    Hello = 1, Pick, StartMatch, Command, Chat, Leave,  // ([U-103] Hello ends with u8 AccountMode + 16 B client nonce)
    StatusQuery,   // [U-212] server list ping: answered with StatusReply, no join; [U-182] then u8 n + n names: which of them are online here
    Ban,           // [U-181] ban one champion in the ban phase
    SkinUpload,    // [U-200] my skin image for this match (Minecraft-like)
    Spectate,      // [X-20] whose vision I watch (team), replay speed % (0 = pause)
    GetVersion,    // [U-374] send me this server's game version files
    EmoteUpload,   // [U-414] one of my own emotes (picture + optional sound), separate from skins
    LobbyConfig,   // [U-422] the owner sets the map + rule set (u8 map, u8 ruleset)
    TransferOwner, // [U-422] the owner hands the lobby to another player (u8 slot id)
    Queue,         // [U-423] queue mode: u8 on, u8 map, u8 ruleset
    SnapAck,       // [U-572] u64: the last snapshot I got whole (the server sends the units as changes against it)
    // server → client
    Welcome = 64, Reject, Lobby, MatchStart, Cells, Snapshot, Feed, GameOver, ChatLine, Notice,
    StatusReply,   // [U-212]
    SkinData,      // [U-200] another player's skin
    FinalStats,    // [U-179] post-game statistics
    Announce,      // [U-263] kill / multikill / objective announcement
    DeathRecap,    // [U-262] what killed you (only to the dead player)
    CustomChampions,  // [U-277] the server's own champion files (sent on joining)
    CustomMaps,       // [U-518] the server's own maps (sent on joining)
    EmoteData,     // [U-414] another player's own emote (only when the server allows own emotes)
    Timeline,      // [U-371] numbers of every champion over the match, for the graphs
    VersionFiles,  // [U-374] the server's game version: its name, id, how many files …
    VersionFile,   // [U-525] … then each file: relative path, bytes
    VoiceUp,       // (unused since [U-554]: voice goes through em_voice)
    VoiceDown,     // (unused)
    VoiceInfo,     // [U-553] server → me: the voice server's port, my key, what it allows (bits: team, near, all)
    AcceptMatch,   // [U-623] client → server: u8 1 = I accept the found match, 0 = I decline it
    MatchFiles,    // [U-587] server → players after a match: u8 n, then n × (file name, bytes): its replay and its match history record
    // [fin-net]
    LoginAsk,      // [U-103] server → client (registration servers): u8 AccountMode, str nickname, 16 B salt, u32 PBKDF2 rounds, 16 B server nonce
    LoginProof,    // [U-103] client → server: u8 AccountMode, 32 B (log in: the SCRAM proof; register: the stored key) — accounts.hpp
    Friend,        // [U-182] client → server: u8 FriendOp, str name; FriendOp::List: u8 n + n names (my friends on this server)
    FriendInfo,    // [U-182] server → client: u8 FriendOp; Online: u8 n + n × (str name, u8 where: 1 lobby, 2 match, 3 watching);
                   //         Request / Accept / Decline / Remove: str name (who asked / accepted / declined / removed me)
    PositionSwap,  // [sec-roles] [U-687] client → server: u8 slot id — I ask this ally to swap positions (or accept its ask)
    // [U-721] the one loading screen: the match starts when every player has loaded (at least load_min_s, at most load_max_s)
    LoadProgress,  // client → server: u8 % of the match loaded on my side (100 = ready to play)
    LoadState,     // server → players: u8 LoadPhase, u32 elapsed ms, u16 min s, u16 max s, u8 holds enabled, u8 n + n × (u32 unit,
                   //   u8 %, u8 holding); LoadPhase::Disbanded: then u8 m + m × str name (who did not load in time)
    PauseState,    // [U-722] server → player: NetPause (its numbers seen by that player), str the name of who paused
    // [U-735] shared development data (net/dev_share.hpp: u8 DevOp, then what it carries)
    DevShare,      // client → server: list the collection, upload my makers' files, ask for some
    DevShareInfo,  // server → client: the collection's list, a file, the result of an op
    // [U-748] the ping the HUD shows: enet's own round trip (integer steps of 1/8) never comes back down by less than 8 ms,
    // so after any lag spike it stayed up to 7 ms too high for the rest of the match. The client measures it itself.
    Ping,          // client → server (unreliable, every 0.5 s): u64 the client's clock (µs); the server answers at once
    Pong,          // server → client (unreliable): that u64 back
    // [U-771] the server's stored matches, browsable from any client (no Hello needed, like StatusQuery; the server's password if it has one)
    ReplayList,    // client → server: str password
    ReplayIndex,   // server → client: u8 ReplayShare, u16 n + n × (str stem, u16 protocol, str map id, u8 mode, u8 rule set, u8 winner team
                   //   (255 = unknown), u32 length ms, u32 bytes, u8 m + m × (u8 team, str champion, str player)), the newest first
    ReplayGet,     // client → server: str password, str stem; answered by MatchFiles (its .emr and .emh) or by a ReplayIndex with the reason
    // [U-752] the lobby owner sets bots' levels (BotLevel): u8 team (255 = every team), u8 seat (the k-th bot of that team; 255 = all of
    // them), u8 level. The levels go out at the end of Msg::Lobby: u8 teams, then each team: u8 seats + one BotLevel per seat
    BotLevels,
    LoadHold,      // [U-788] client → server: u8 set (1) or release (0) my hold on match start
    Ballot,        // server → voters: NetBallot, requester name
    Vote,          // voter → server: u32 ballot serial, u8 yes
    Report,        // reporter → server: u32 player unit, optional description
    Control,       // controller → server: selected units and focus
};
inline constexpr int kMaxBotSeats = 16;  // [U-752] bots' level seats kept per team
// [U-769][U-771] Replays before 42 lack the champion names needed after the roster changed.
// 43 only adds replay browsing messages. Keep the player and Watch button in sync.
[[nodiscard]] constexpr bool replay_protocol_supported(std::uint16_t proto) { return proto >= 42 && proto <= kProtocol; }

enum class Proposal : std::uint8_t { None, Load, Pause, Surrender, Accept };
struct NetBallot {
    std::uint32_t serial = 0;
    Proposal type = Proposal::None;
    std::uint8_t yes = 0, needed = 0, total = 0, choice = 0, left_s = 0, no = 0, reserved = 0;
};

// [U-771] the answer to ReplayList / ReplayGet
enum class ReplayShare : std::uint8_t { Ok, Off, WrongPassword, Missing, TooOften };
enum class LoadPhase : std::uint8_t { Loading, Started, Disbanded };  // [U-721]
// [U-722] the pause (Dota-like rules, server_match.cpp): what one player is told
enum class PausePhase : std::uint8_t { Running, Pausing, Paused, Resuming };
struct NetPause {
    PausePhase phase = PausePhase::Running;
    std::uint8_t by_team = 0;     // the team of who paused
    std::uint8_t votes = 0, voters = 0;  // /unpause votes so far, of how many players
    std::int32_t countdown_ms = 0;  // Pausing / Resuming: left until it stops / runs again
    std::int32_t paused_ms = 0;     // how long it has stood still
    std::int32_t my_unpause_ms = 0; // when my /unpause alone resumes it (0: now; −1: only by the vote of all)
    std::int32_t team_left_ms = 0;  // my team's pause time left (−1: no limit)
    std::int32_t my_pause_ms = 0;   // when I may pause again (0: now; −1: pausing is off)
};
// [U-103] what a player's Hello asks for on a server with registration
enum class AccountMode : std::uint8_t { None, Login, Register };
// [U-182] friend messages (both ways); Online only comes from the server
enum class FriendOp : std::uint8_t { List, Request, Accept, Decline, Remove, Online };
inline constexpr std::size_t kMaxFriends = 100;

// [U-414] own emotes: up to 4 per player, a PNG ≤ 96 KB (≤ 256 × 256) + an optional WAV ≤ 256 KB; emote slots 6…9
inline constexpr int kOwnEmotes = 4, kOwnEmoteSlot0 = 6;
inline constexpr std::uint32_t kOwnEmotePngMax = 96 * 1024, kOwnEmoteWavMax = 256 * 1024;

// [U-213] platforms; a server may allow only some (default all)
enum Platform : std::uint8_t { kLinux = 1, kWindows = 2, kMacOS = 4, kAllPlatforms = 7 };
[[nodiscard]] constexpr Platform this_platform() {
#if defined(_WIN32)
    return kWindows;
#elif defined(__APPLE__)
    return kMacOS;
#else
    return kLinux;
#endif
}
[[nodiscard]] constexpr const char* platform_name(std::uint8_t p) {
    return p == kWindows ? "Windows" : p == kMacOS ? "macOS" : p == kLinux ? "Linux" : "?";
}

// [U-182] chat channels
enum class Chat : std::uint8_t {
    Lobby,     // everyone in the lobby / champion select of this server ("server chat")
    Team,      // my team (champion select + in game)
    All,       // everyone in the match
    Whisper,   // one player by name — friends chat
    System,    // server messages
};
[[nodiscard]] constexpr const char* chat_name(Chat c) {
    switch (c) {
        case Chat::Lobby: return "lobby";
        case Chat::Team: return "team";
        case Chat::All: return "all";
        case Chat::Whisper: return "friend";
        case Chat::System: return "server";
    }
    return "?";
}

// [U-181] draft phases
enum class DraftPhase : std::uint8_t { Picking, Banning };

class Writer {
public:
    template <class T>
    void put(T v) {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* p = reinterpret_cast<const std::uint8_t*>(&v);
        buf.insert(buf.end(), p, p + sizeof(T));
    }
    void str(std::string_view s) {
        put<std::uint16_t>(std::uint16_t(std::min<std::size_t>(s.size(), 4'000)));
        buf.insert(buf.end(), s.begin(), s.begin() + std::min<std::size_t>(s.size(), 4'000));
    }
    // [U-425] a long text (own champion files: up to 16 000 bytes, the .champ limit) — never cut
    void long_str(std::string_view s) {
        const std::size_t n = std::min<std::size_t>(s.size(), kLongStrMax);
        put<std::uint32_t>(std::uint32_t(n));
        buf.insert(buf.end(), s.begin(), s.begin() + std::ptrdiff_t(n));
    }
    void var(std::uint32_t v) {  // [U-748] 7 bits a byte, the high bit = more follow (a small number: 1 byte)
        for (; v >= 0x80; v >>= 7) buf.push_back(std::uint8_t(v | 0x80));
        buf.push_back(std::uint8_t(v));
    }
    void bytes(std::span<const std::uint8_t> b) { buf.insert(buf.end(), b.begin(), b.end()); }
    std::vector<std::uint8_t> buf;
};

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> d) : d_(d) {}
    template <class T>
    T get() {
        T v{};
        if (pos_ + sizeof(T) > d_.size()) {
            bad_ = true;
            return v;
        }
        std::memcpy(&v, d_.data() + pos_, sizeof(T));
        pos_ += sizeof(T);
        return v;
    }
    std::string long_str() {  // [U-425]
        const std::uint32_t n = get<std::uint32_t>();
        if (n > kLongStrMax || pos_ + n > d_.size()) {
            bad_ = true;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(d_.data() + pos_), n);
        pos_ += n;
        return s;
    }
    std::uint32_t var() {  // [U-748] (Writer::var)
        std::uint32_t v = 0;
        for (int shift = 0; shift < 35; shift += 7) {
            const std::uint8_t b = get<std::uint8_t>();
            v |= std::uint32_t(b & 0x7f) << shift;
            if (!(b & 0x80) || bad_) return v;
        }
        bad_ = true;
        return v;
    }
    bool bytes(std::uint8_t* out, std::size_t n) {  // [U-748] n raw bytes
        if (pos_ + n > d_.size()) return bad_ = true, false;
        std::memcpy(out, d_.data() + pos_, n);
        pos_ += n;
        return true;
    }
    std::string str(std::size_t max = std::numeric_limits<std::uint16_t>::max()) {
        const std::uint16_t n = get<std::uint16_t>();
        if (n > max || pos_ + n > d_.size()) {
            bad_ = true;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(d_.data() + pos_), n);
        pos_ += n;
        return s;
    }
    [[nodiscard]] bool bad() const { return bad_; }
    [[nodiscard]] bool done() const { return pos_ >= d_.size(); }
    [[nodiscard]] std::size_t remaining() const { return d_.size() - pos_; }

private:
    std::span<const std::uint8_t> d_;
    std::size_t pos_ = 0;
    bool bad_ = false;
};

// [roster16] champion numbers go over the wire (and into replays / match history files) as ChampId (game/content.hpp): every
// champion the roster may hold must fit, −1 (none) too
static_assert(std::is_signed_v<ChampId> && kMaxChampions <= std::size_t(std::numeric_limits<ChampId>::max()));
// [leftovers] the same for a Q option's / a special's number (PickId): lobby picks, the match roster, the final rows. (roster.cpp checks that the
// tables, with the own skills a roster may add, fit it.)
static_assert(std::is_signed_v<PickId> && sizeof(PickId) == 2);

// Lobby slot (also used for practice bots).
struct LobbySlot {
    std::uint8_t id = 0;
    std::string name;
    std::int8_t team = 0;    // 0 Fire Nation, 1 Earth Nation [U-06]
    ChampId champ = -1;      // −1 = not picked ([roster16] was int8: sent as ChampId)
    PickId q = 0, f = -1, g = -1;  // [leftovers] was int8 (the lobby's picks: protocol 38 changes this struct already)
    bool ready = false;
    bool bot = false;
    bool host = false;
    Loadout loadout;           // [U-177]
    ChampId ban = -1;          // [U-181] ([roster16] was int8)
    std::uint8_t platform = 0; // [U-213]
    bool has_skin = false;     // [U-200]
    std::int32_t lp = -1;      // [U-276] ranking LP (−1 = not rated: bot / guest / unranked server)
    bool queued = false;       // [U-423] queue mode: in the queue for q_map / q_rules …
    std::uint8_t q_map = 0, q_rules = 0;
    bool plays = true;         // … and taking part in the match being prepared (false = waiting in the lobby)
    std::uint8_t accept = 0;   // [U-623] a found queue match: 0 not in one, 1 asked (no answer yet), 2 accepted
    // [sec-roles] [U-687] League positions (lol::Position; 255 none): my first and second choice (5 = Fill); I asked this slot id to swap
    // (255 none). Enemies' choices are not sent (255).
    std::uint8_t position = 255, position2 = 255, swap_ask = 255;
    std::uint8_t redraws = 0;  // [U-691] [sec-modes] redraws left (random + bench champion select)
};

// [U-179] one row of the post-game statistics
struct FinalRow {
    std::uint32_t unit;
    std::uint8_t team;
    std::int8_t keystone;
    ChampId champ;  // [roster16] was an int8 before keystone (protocol 37 rows: read_match_history converts them)
    std::uint16_t level, kills, deaths, assists, cs, vscore;  // [sec-vision] [U-688] vscore: the vision score × 10 (was padding)
    std::int32_t gold, dmg_champs, dmg_taken, healing, shielding, keystone_impact;
    std::int16_t items[kItemSlots];
    std::int16_t lp_delta, pad3;  // [U-276] LP won / lost (0 = not rated)
    std::int32_t lp_after;        //         LP now (−1 = not rated)
    std::int32_t dealt_pre, taken_pre;  // [U-520] the same damage before any defence
    std::int32_t highest_hit, highest_auto, dmg_minions, dmg_monsters;  // [U-371]
    std::int32_t ks_best, ks_uses, ks_gold, ks_xp;  // [U-587] the keystone: best single value, times it worked, gold / XP of kills it helped
    PickId q, f, g;                                  // [U-587] the loadout: Q option, the specials … ([leftovers] was int8 q, f, g + a pad byte: read_match_history converts those rows)
    Loadout loadout;                                 //         … keystone, tree, runes, classic runes, masteries
};

// Rows from a server or a match history file: a champion / item / loadout out of range is made harmless (never trusted)
void sanitize_rows(std::vector<FinalRow>& rows);

// [U-371] one point of a champion's graphs
struct NetTimeline {
    std::uint32_t unit;
    std::int32_t ms, gold, xp, dealt, taken, healing, cs;
    std::int32_t dmg_minions, dmg_monsters;  // [U-755] (added at the end)
};

// [U-341] a wall piece that just fell (the client animates it once)
struct NetWallBreak {
    std::int16_t x, y, dx, dy;
    std::uint8_t kind, pad[3];
    std::int64_t ms;
};
// [U-288] a damaged wall piece (only damaged ones are sent): HP left in %
struct NetWallHp {
    std::int16_t x, y;
    std::uint8_t pct, pad;
};
// [U-443] one wall segment as it is: centre, direction, thickness, height, kind, HP % — drawn rotated (any angle)
struct NetWallSeg {
    std::int32_t x, y;
    std::int16_t dx, dy;           // along (Q14)
    std::int16_t len, thick;
    std::uint8_t level, kind, pct, pad;  // pad == 1 requests the optional drawn-wall mesh
};
// [U-241] a cloud everyone sees (it blocks vision for both teams)
struct NetCloud {
    std::int32_t x, y;
    std::int16_t radius;
    std::uint8_t kind, pad;
};

// [U-235] my team's falcons and the ghosts they show (a falcon report being replayed)
struct NetFalcon {
    std::int32_t x, y;
    std::uint8_t state, pad[3];
};
struct NetGhost {
    std::uint32_t id;
    ChampId champ;  // [roster16] was int8 (+ a pad byte)
    std::uint8_t team, kind;
    std::int32_t x, y;
};

// [U-246] a ping of my team
struct NetPing {
    std::uint8_t kind, pad[3];
    std::uint32_t from;
    std::int32_t x, y;
    std::int64_t ms;
};

// [U-203] path of an allied champion (cells), for the map / minimap
struct NetPath {
    std::uint32_t unit;
    std::uint8_t n, pad[3];
    std::int16_t pts[8][2];
};

// Unit as the client sees it. Positions in game units.
inline constexpr std::uint8_t kCastMulti = 0x80;  // [U-763] NetUnit::cast_stage: the skill being cast has more casts (its stage's clip and look)
// Only while not casting with Channel active. A non-home channel replaces
// the last action until the channel stops. Older readers ignore both clear flags.
inline constexpr std::uint8_t kOtherChannel = 0x20;
static_assert(!(kOtherChannel & kCastMulti));
inline constexpr std::uint8_t kLastAction = 0x40; // Only while not casting. Low bits give the last completed Q, W, E or R.
static_assert(!(kOtherChannel & kLastAction));
// Two instant orders can share a simulation tick. The active order breaks
// that tie, while a never-cast slot (-1) must not produce an action.
constexpr bool newer_action(std::int64_t at, std::int64_t last, bool active_slot) {
    return at >= 0 && (at > last || (at == last && active_slot));
}
// Values below 0x7000 are reserved for the existing ride / spirit model flags.
enum class InnateMarker : std::uint16_t {
    Ruin = 0x7001, Guard, Mimic, Spirit, Grove, Ripe
};
struct NetUnit {
    std::uint32_t id;
    std::uint8_t kind, team;
    ChampId champ;  // [roster16] was int8
    std::uint8_t mtype, body, alive, attack_phase;  // AttackFrame::phase (formerly pad_champ)
    std::int32_t x, y;
    std::int16_t fx, fy;
    std::uint16_t walk, size_pct, sight, model_pct, pad_model;  // size_pct: the hitbox; [U-536] model_pct: the picture; pad_model: 1 on Ice Surf, [U-710]
                                                                 // a fountain spirit awake: 2 + its next element (kSpiritElements)
    std::int32_t hp, hp_max, res, res_max;
    std::uint16_t level;
    std::uint32_t status;  // bit per StatusKind
    std::uint8_t casting;  // 0 none, else slot + 1
    std::uint8_t name_id;  // monsters: index into kMobNames
    std::int32_t shield;   // shield HP points [U-155]
    std::uint8_t shield_sub, riding;  // [U-407] riding = on the companion's back
    std::int16_t atk, def, edef, range;  // for the info panel [U-161]
    std::uint8_t cc_kind, emote;         // strongest crowd control now [U-193] (255 = none); emote [U-246]
    std::uint16_t cc_left_cs;            // … time left in 1/100 s
    std::uint8_t cast_stage, anim_flags;  // [U-486] multicast cast now (0 = first; [U-763] + kCastMulti: the skill being cast has more casts); bit 1 transformed (or a second form), 2 dashing, 4 hasted; [U-614] 8 empowered autoattacks wait, 16 the next skill is empowered, 32 holds a thing; [U-396] 64 a magic stance is on; [avl-b2] 128 a projected spirit
    std::uint16_t status_hi;              // [U-612] bits for StatusKind 32 … 47 (`status` holds 0 … 31)
    std::uint16_t status_top;             // [fin-bending] bits for StatusKind 48 … 63 ([U-59] cold and roots, [U-614] bleeding)
    std::uint32_t target;                 // [U-232] minions: the unit they attack now (0 = none) — the developer view's lines
    // ---- [sec-vision] [U-688] vision and stealth
    std::uint8_t vis;           // kVis… bits
    std::uint8_t ward;          // a ward: 1 + its WardId (core/ward_rules.hpp; 0 = none)
    std::uint16_t ward_left_s;  // ward lifetime, or ExtraCues on a non-ward allied champion [U-828]
    std::int16_t camo_r;        // camouflaged (to its own team): its detection radius
    std::int16_t sweep_r;       // a sweeper drone around it: its radius (0 = none)
    // [U-761] the walking body that blocks (the collision box of the Elemental-Moba hitboxes, a circle system's walking circle): its body
    // index (as `body`) and size % (as `size_pct`)
    std::uint8_t move_body, attack_span;  // AttackFrame::span (formerly pad_move)
    std::uint16_t move_pct;
    // [U-726] while casting: the size the sim will give it (World::cast_sized) and its cast time, so the wind-up the
    // clients draw is the hitbox it becomes, with every rank, item, aspect, stat and empowered-cast change
    std::int16_t cast_range, cast_width, cast_radius; // when idle: cast_range identifies motion, negative cast_width identifies variant audio
    std::uint16_t cast_ms; // while !casting only: optional movement and completion cues below
};
static_assert(sizeof(NetUnit) == 112);  // the attack timing uses existing bytes, including in snapshot deltas

// Last action drives stance, but it need not be the skill that started a
// grapple or empowered a strike. Only send an exact Q..R match for visible
// champions. Older snapshots and veiled units have zero, meaning generic.
constexpr bool has_motion_source(const NetUnit& u) {
    if (!u.alive || u.casting) return false;
    if (u.attack_span) return !(u.attack_phase & 128) && (u.anim_flags & 8);
    return u.anim_flags & 2;
}

constexpr std::int16_t motion_source(const NetUnit& u, const auto& skills, const SkillDef* dash, const SkillDef* empower) {
    if (!has_motion_source(u)) return 0;
    const auto* source = u.attack_span ? empower : dash;
    if (!source) return 0;
    std::int16_t slot = 0;
    for (int i = int(Slot::Q); i <= int(Slot::R); ++i) {
        if (skills[i] != source) continue;
        if (slot) return 0;  // Ambiguous shared definition.
        slot = std::int16_t(i);
    }
    return slot;
}

constexpr char motion_skill(const NetUnit& u) {
    return has_motion_source(u) && u.cast_range >= int(Slot::Q) && u.cast_range <= int(Slot::R)
        ? "pqwer"[u.cast_range] : 0;
}

// Instant abilities complete within one tick. Only when casting is clear,
// reuse the otherwise zero windup duration for a short-lived cue. Existing
// readers only use cast_ms during a cast. The slot is already in kLastAction.
inline constexpr std::uint16_t kHomeguard = 0x0200, kFastRun = 0x0400, kCastFinished = 0x0800;
struct InstantCast {
    static constexpr int window_ms = 450;
    static constexpr int age_mask = 0x01ff;
    static_assert(window_ms <= age_mask);
    std::uint8_t slot{}, stage{}; // Q..R, stage 0 for single-cast
    int age_ms{};

    static constexpr std::uint16_t pack(std::int64_t age, int stage) {
        if (age < 0 || age >= window_ms || stage < 0 || stage > 7) return 0;
        return std::uint16_t(0x8000 | (stage << 12) | int(age));
    }
    // A cast with a windup has its own animation. Send its completed
    // stage to audio without setting the instant-animation marker.
    static constexpr std::uint16_t finished(std::int64_t age, int stage) {
        // A custom skill can have up to ten stages. Larger stages
        // still need the old unnumbered completion and its exact age.
        const auto word = pack(age, stage > 7 ? 0 : stage);
        return word ? std::uint16_t(kCastFinished | (word & 0x7fff)) : 0;
    }
    static constexpr InstantCast read(const NetUnit& u) {
        const int slot = u.cast_stage & ~kLastAction;
        const int age = u.cast_ms & age_mask;
        if (!u.alive || u.casting || !(u.cast_stage & kLastAction) || !(u.cast_ms & 0x8000) ||
            slot < int(Slot::Q) || slot > int(Slot::R) || age >= window_ms) return {};
        return {std::uint8_t(slot), std::uint8_t((u.cast_ms >> 12) & 7), age};
    }
};
// [U-828] Five independent three-bit stamps in a field that champions
// never use for ward lifetime. Expire each stamp before its value wraps.
// These are short, best-effort audio hints, never simulation commands.
struct ExtraCues {
    static constexpr int source(int width, int slot) {
        if (width > -14 || width < -29 || slot < 1 || slot > 4) return 0;
        const int id = -width;
        const int key = id >= 26 ? id - 26 : id < 18 ? id - 14 : (id - 18)/2;
        return key == slot - 1 ? id : 0;
    }
    static constexpr char keys[] = "pLMNO";
    static constexpr std::uint16_t encode(const std::array<std::int64_t,5>& times, std::int64_t now) {
        std::uint16_t word = 0;
        for (unsigned i = 0; i < times.size(); ++i) {
            const auto time = times[i];
            if (time >= 0 && time <= now && now-time < 160)
                word |= std::uint16_t((1 + (time / 64) % 7) << (3*i));
        }
        return word ? std::uint16_t(word | 0x8000) : 0;
    }
    static constexpr bool started(std::uint16_t before, std::uint16_t after, unsigned i) {
        if (i >= 5 || !(after & 0x8000)) return false;
        const auto mask = std::uint16_t(7u << (3*i));
        return (after & mask) && ((before ^ after) & mask);
    }
};
// [sec-vision] [U-688] NetUnit::vis: a unit the team does not see but gets as a shimmer (only where it is: no numbers) or a silhouette
// (obscured); to its own team: camouflaged, an enemy champion near (300 outside the radius) / inside the radius, exposed (seen by the
// enemies though hidden); a ward disabled / still arming (seen by everybody)
inline constexpr std::uint8_t kVisShimmer = 1, kVisObscured = 2, kVisCamo = 4, kVisNear = 8, kVisSpotted = 16, kVisExposed = 32, kVisDisabled = 64,
                              kVisArming = 128;
[[nodiscard]] constexpr std::uint64_t status_mask(const NetUnit& u) {
    return u.status | std::uint64_t(u.status_hi) << 32 | std::uint64_t(u.status_top) << 48;
}
// ([U-667] the wards at the end: a ward unit (World::place_ward) gets its name id, so the client draws it by its model, ward / sentry_ward)
inline constexpr const char* kMobNames[] = {"", "Spirit Wolf", "Wandering Spirit", "Cursed Spirit", "Angry Beast", "Bandit", "Face Stealer", "Bandit Archer", "Platypus Bear", "Knowledge Seeker", "Lion Turtle", "Sun Dragons", "Dark Spirit", "Swamp Monster", "Ward", "Sentry Ward",
                                     "Sand Soldier", "Water Tentacle", "Plant Sapling",  // ([fin-kits] summon looks 16 … 18, World kMobNameList)
                                     "Shrine", "Courier", "Smite Deployable",  // [fin-sections] still objects (Unit::still): models shrine, courier, smite_deployable
                                     // [U-689] [sec-epic] the League-like objectives (22 … 38: models by their slug, ember_drake …)
                                     "Ember Drake", "Tide Drake", "Stone Drake", "Gale Drake", "Storm Drake", "Mire Drake", "Elder Sun Dragon", "Great Gloom",
                                     "Gloom Grub", "Shade Mite", "Spirit Herald", "Spirit Charger", "Hungering Spirit", "Ravaging Spirit", "Thorned Spirit",
                                     "River Crab", "Web Mother",
                                     // [sec-roles] [U-687][U-693] the jungle hatchlings' bodies, the old Wight (39 … 42; [merge] one River Crab: 37)
                                     "Gale Hatchling", "Mossback Seedling", "Cinderclaw Pup", "Wight",
                                     // [sec-dota] [U-692] models ancient_colossus, spirit_idol, eye_of_wan_shi_tong, watchtower_camp, spirit_lotus_pond, nation_banner
                                     "Ancient Colossus", "Spirit Idol", "Eye of Wan Shi Tong", "Watchtower Camp", "Spirit Lotus Pond", "Nation Banner",
                                     // [U-690] (sec-smite) the Smite section's monsters and lane units (World kMobNameList; models by their slug)
                                     "Ember Sovereign", "Ashen Oni", "Primal Cinder Beast", "Magma Colossus", "Awakened Colossus", "Ash Effigy", "Flame Seer", "Ox-Spirit King", "Totem of the Four Winds", "Fire-Ferret Manticore", "Pond Satyr-Spirit", "Chimera of Three Nations", "Saber-Moose Centaur", "Tree Dryad", "Sand Scorpion", "Dune Scorpion", "Void Lurker", "Wind Harpy", "Elder Wind Harpy", "Bandit Brute", "Moon-Spirit Queen", "Elder Cinder", "Cinder Imp", "Siege Golem", "Stone Ox", "Rune-Fire Charge",
                                     // [U-691][U-693] [sec-modes] the League modes' objects (Unit::still kStillMode; models: their slugs)
                                     "Spirit Seal", "Spirit Altar", "Life Bloom", "Wind Ring", "Wisp Bloom", "Great Spirit Core", "Spirit Lotus",
                                     "Geyser Cone", "Earth Pillar", "Wind Gate", "Surge Cannon", "Elemental Forge", "Frost Pup", "Star Well",
                                     "Mist Gate", "Training Dummy", "Escort Boat",
                                     "Fountain Spirit",  // [U-710] a fountain spirit's body (models raava_spirit / vaatu_spirit by the viewer's team)
                                     "Fang", "Light Spirit", "Darkened Spirit",  // [avl-b3] [U-719] E6 summon looks 19 … 21 (World kMobNameList)
                                     "Shirshu", "Metal Monument", "Standard Bearer", "Korg",
                                     "Cairn Golem", "Cairn Shard", "Briar Wolf", "Briar Pup", "Veil Wraith", "Veil Wisp"};

struct NetFx {
    std::uint32_t id, seed;
    std::uint8_t kind, team, sub, flow;
    std::int32_t x, y;
    std::int16_t radius, width, length, dx, dy;
    std::uint8_t feeds, combo, armed, ally;
    // [U-459] the skill's own look (SkillDef::vis), drawn on the exact hitbox above: 0 = the default for its shape
    std::uint32_t vcol;
    std::uint8_t vfill, vglow, vtrail, vflash, vpart, vpad;
    std::uint16_t vmark_ms;
    std::uint8_t geo, szone, ssize, spct;  // [U-461][U-462] shape rule, sweet zone / size, sweet % (0 = none)
    std::int16_t inner, sfrom;                  // [U-510] sfrom: where a custom sweet band starts, %
    std::uint8_t life, pad4;                    // life 0 … 255 of the skill; pad4 = heat level [U-523]
    std::int16_t vchamp;                        // [U-510] whose skill (−1 none): its picture and sound come from that champion's slot
    std::uint8_t vslot, pad3;                   // vslot 26..29 = alternate Q..R. pad3 = heat of the sweet spot [U-523]
    std::uint8_t vstage;                        // [U-763] the cast of a multicast (1 … 3, 0 = none): its own look; (the struct's old tail padding)
    std::uint8_t keyq;                          // [U-726] the phase of its keys 0 … 255 (FxScript::q): the look script's clock (was pad5)
};
static_assert(sizeof(NetFx) == 64);  // [U-763] vstage took the 2 padding bytes at the end: the size (and every other offset) stays

// [U-510] the corners of a Geo::Custom skill (few skills: sent apart, so every other effect stays small)
struct NetFxPoly {
    std::uint32_t id;
    std::int8_t pts[48];
    std::uint8_t n, pad[3];
};

// [U-726] the kinds that fly: their life is how far the flight went (World::script_of), so the Tip sweet spot is known from it
[[nodiscard]] constexpr bool fx_flies(FxKind k) {
    return k == FxKind::Bolt || k == FxKind::Wave || k == FxKind::Tornado || k == FxKind::Lantern || k == FxKind::Boulder || k == FxKind::Auto ||
           k == FxKind::TowerShot;
}
// [U-726] an effect's shape script from the snapshot: the client evaluates the same script the sim tests (game/fx_script.hpp)
[[nodiscard]] inline FxScript fx_script(const NetFx& f, const NetFxPoly* poly) {
    FxScript s;
    s.kind = FxKind(f.kind), s.geo = Geo(f.geo), s.flow = Flow(f.flow);
    s.x = f.x, s.y = f.y, s.radius = f.radius, s.width = f.width, s.length = f.length, s.inner = f.inner;
    s.dir = Dir{f.dx, f.dy}, s.seed = f.seed;
    if (poly) s.poly = poly->pts, s.npoly = poly->n;
    s.zone = SweetZone(f.szone), s.sweet_size = f.ssize, s.sweet_from = f.sfrom, s.sweet_pct = f.spct;
    if (fx_flies(s.kind)) s.total = 255, s.left = 255 - f.life;
    s.q = f.keyq * 1'000 / 255, s.life = f.life * 1'000 / 255;
    return s;
}
// [U-726] a script written back on the effect (the look the client draws: its place, size and turn)
[[nodiscard]] inline NetFx with_script(NetFx f, const FxScript& s) {
    f.x = s.x, f.y = s.y, f.radius = std::int16_t(s.radius), f.width = std::int16_t(s.width), f.length = std::int16_t(s.length), f.inner = std::int16_t(s.inner);
    f.dx = std::int16_t(std::clamp(s.dir.x, -32'767, 32'767)), f.dy = std::int16_t(std::clamp(s.dir.y, -32'767, 32'767));
    return f;
}

// [U-456] a chain between a caster and an enemy: pulled to the anchor if still inside the circle when it ends
struct NetTether {
    std::int32_t sx, sy, dx, dy, ax, ay;
    std::int16_t radius;
    std::uint8_t team, sub;
    std::int32_t left_ms, total_ms;
};

struct NetLight {
    std::int32_t x, y;
    std::int16_t radius;
    std::uint8_t strength, pad;
};

struct NetWave {
    std::uint8_t kind, pad;
    std::int16_t dx, dy;
    std::int32_t x, y;
    std::int64_t ms;
};

struct NetAnnounce {  // [U-263]
    std::uint8_t kind, team, a_kind, pad;  // [U-363] the killer's UnitKind (255 = none) …
    std::uint16_t a_extra, pad2;           // … + minion type / monster name / champion ([roster16] was uint8)
    std::uint32_t a, b;  // killer / victim (or structure)
};
struct NetRecapHit {  // [U-262]
    std::int32_t before_ms;  // how long before the death
    std::uint32_t src;
    std::uint8_t from, slot, sub, physical;  // DmgFrom, skill slot, sub-element
    std::int16_t item;
    std::uint8_t src_kind, pad1;       // [U-302] UnitKind (255 = none) …
    std::uint16_t src_extra, pad4;     // … + minion type / monster name id / champion ([roster16] was uint8)
    std::int32_t amount, shielded;
    std::uint8_t cc, pad2;             // [U-343] crowd control (StatusKind, 255 = a damage entry)
    std::uint16_t cc_cs;               //         its time in 1/100 s
    std::int32_t pre, pre_pen;         // [U-492] pre-mitigation / pre-penetration damage
    std::uint8_t dtype, pad3[3];       // [U-492] 0 normal, 1 true, 2 absolute
};
struct NetHit {  // [X-103]
    std::uint32_t src, dst;
    std::int32_t amount;
    std::uint8_t is_auto, sub;
    std::int16_t pad;
    std::int64_t ms;
};

// Protocol 47 used only values 0..4 for damage number styles. Keep every
// custom style unchanged. With default numbers, slots 1..8 use the spare
// bits and older clients continue to render the default number.
constexpr std::int16_t hit_detail(std::uint8_t flags, std::uint8_t popup, std::uint8_t ability) {
    const auto tag = !popup && ability >= 1 && ability <= 8 ? ability : 0;
    return std::int16_t(flags | (popup << 8) | (tag << 11));
}
constexpr int hit_ability(std::int16_t pad) {
    const auto tag = std::uint16_t(pad) >> 11;
    return tag <= 8 && !(pad & 0x0700) ? tag : 0;
}
static_assert(hit_ability(hit_detail(8,0,4)) == 4 && hit_detail(64,3,2) == 832 &&
              hit_ability(hit_detail(2,1,1)) == 0 && hit_ability(hit_detail(2,0,9)) == 0);

struct NetScore {
    std::uint32_t id;
    std::uint16_t kills, deaths, assists, cs, level;
    std::uint8_t alive, xp_pct;  // [U-585] % of the way to the next level (the average level 6.45 when watching)
    std::int32_t respawn_ms;
    std::int16_t items[kItemSlots];
    // [U-161] skills for the tooltip: ranks, full cooldown, damage; cooldown LEFT only for allies (−1 = hidden)
    std::uint8_t rank[kSkillSlots];
    std::int32_t cd_total[kSkillSlots], cd_left[kSkillSlots], dmg[kSkillSlots];
    std::int16_t attack, ep, def, edef, ms, as100x, range, size;  // ep carries ability power with combat.profile = league
    std::int16_t bounty;         // [U-413] gold for killing this champion (above 300 = shutdown)
    std::uint16_t vscore;        // [sec-vision] [U-688] the vision score × 10 (was padding)
    std::int32_t gold;           // [U-584] gold earned in the match: to spectators and the own team (−1 = hidden)
};

struct NetReward {  // [U-159]
    std::int32_t x, y, gold, xp;
    std::int64_t ms;
};
struct NetMix {  // [U-640] skills met (World::MixEvent): a short label at the spot
    std::int32_t x, y;
    std::int64_t ms;
    std::uint8_t kind, rule, level, n, fx, pad;  // kind 0 a combination, 1 a unique outcome, 2 an enemy clash (n = % left)
    ChampId champ;                               // whose rule (−1 = the built-in table) ([roster16] was int8 + a pad byte)
};

// Private state of the player's own champion.
constexpr void set_innate_value(std::uint8_t (&dst)[3], std::int64_t value) {
    const auto n = std::clamp<std::int64_t>(value, 0, 0xffffff);
    for (int i = 0; i < 3; ++i) dst[i] = std::uint8_t(n >> (8*i));
}
constexpr int innate_value(const std::uint8_t (&src)[3]) {
    return int(src[0]) | (int(src[1]) << 8) | (int(src[2]) << 16);
}
static_assert([] {
    std::uint8_t value[3]{};
    set_innate_value(value, -1);
    if (innate_value(value)) return false;
    set_innate_value(value, 0x123456);
    if (innate_value(value)!=0x123456) return false;
    set_innate_value(value, 0x1000000);
    return innate_value(value)==0xffffff;
}());

struct NetMe {
    std::uint32_t unit;
    std::int32_t gold, skill_points;
    std::int64_t xp, xp_next, xp_this;
    std::uint8_t rank[kSkillSlots];
    std::int32_t cd_left_ms[kSkillSlots];
    std::int32_t cd_total_ms[kSkillSlots];
    std::uint8_t recast[kSkillSlots];       // multicast casts used [U-106]
    std::int16_t items[kItemSlots];
    std::int32_t item_cd_ms[kItemSlots];
    std::int32_t cast_left_ms, cast_total_ms, channel_left_ms, respawn_ms, wind_sense_ms, stolen_ms;
    std::uint8_t stolen_slot, stance_b, no_cd, can_shop;  // ([avl-b2] [U-719] stolen_slot bit 128: its bending was taken, E2)
    std::int32_t attack_range;
    std::int32_t move_speed;
    std::int32_t attack, ep, def, edef, as100x, haste, tenacity, model_size;
    // resolved skill sizes → the indicator shows the exact edges [U-131]
    std::int32_t s_range[kSkillSlots], s_width[kSkillSlots], s_radius[kSkillSlots], s_cost[kSkillSlots];
    std::int32_t res, res_max;
    std::uint8_t auto_attack, own_comet, blade_edge, innate_kind;  // ([avl-b4] [U-719] E9 own_comet: my own comet's % now, 0 = none: my screen turns red)
    std::int32_t s_dmg[kSkillSlots], s_cast_ms[kSkillSlots], s_speed[kSkillSlots], s_length[kSkillSlots];  // resolved numbers for the skill tooltip [U-168]
    std::int32_t ep_raw, attack_raw, bonus_attack_raw, cast_speed, power_pct, size_pct;  // for the Alt formulas
    std::int32_t item_impact[kItemSlots];  // [U-209]
    Loadout loadout;              // [U-238] my runes / tree / keystone …
    std::int32_t keystone_impact; // … and what the keystone did so far
    std::uint8_t nstatus, innate_value[3];
    struct St {
        std::uint8_t kind, pad;
        std::int16_t value;
        std::int32_t left_ms;
    } status[20];  // my buffs / debuffs [U-167]; kind ≥ kModWireBase = a ModKind [U-255]
    std::uint8_t jbuff, innate_extra[3];  // [U-366] my jungle buff (JungleBuff) …
    std::int32_t jbuff_ms;        // … time left
    std::int32_t water, water_max;  // [U-339] the Avatar's carried water
    std::int16_t lion_stacks[2];    // [U-364] Lion Turtle stacks per team
    std::uint8_t charges[kSkillSlots];  // [U-433] charges ready per skill (255 = the skill has no charges)
    std::int32_t charge_left_ms[kSkillSlots], charge_total_ms[kSkillSlots];  // [U-444] the next charge: time left / full
    std::int32_t recast_left_ms[kSkillSlots], recast_total_ms[kSkillSlots];  // [U-458] a multicast's open window: time left / full
    // [U-463][U-464][U-468] 100 = 1 %; uses bit 1 = can crit, 2 = has arcane skills, 4 = has martial (physical) skills
    std::int32_t crit_chance, crit_damage, arcane_power, martial_power, skill_amp, vamp;
    std::uint8_t uses, innate_info[3];
    // [U-475][U-476] LoL ability power / magic pen; Dota attributes, magic resistance, evasion, HP regen
    std::int32_t ap, mpen, mpen_pct, str, agi, intel, mres, eva, hp_regen;
    // [U-478] switchable features: buyback, glyph (my team), courier, neutral item, talents
    std::int32_t buyback_cost, buyback_left_ms, glyph_left_ms, glyph_active_ms, courier_left_ms;
    std::uint8_t courier_n, talents[4], level;
    std::int8_t neutral;
    std::uint8_t first_path;  // Former pad8. Owner only, 0 unknown/locked, 1 melee, 2 ranged.
    std::int32_t heal_amp;  // [U-481] healing received %, 100 = 1 %
    std::int32_t self_heal, heal_shield_power, buff_power;  // [U-484]
    std::int32_t companion_left_ms;                         // [U-508] its 3 min cooldown
    std::uint8_t companion_coming, pad10[3];                // [U-508] it is on its way (the key cancels it)
    // [U-612] my healing cut / regen cut on hit, shield breaking now / as a debuff (100 = 1 %), and the HP each took away
    std::int32_t heal_cut, regen_cut, shield_break, shield_break_hit;
    std::int32_t cut_total[4];  // healing cut, regen cut, shields broken at once, shields lost to the debuff
    std::int32_t coins;                  // [U-614] the champion's own currency …
    std::uint8_t upgrades[kSkillSlots];  // … and the skill upgrades bought with it
    std::uint8_t pad12[3];
    std::int16_t lent[kSkillSlots];      // [U-614] a borrowed (League) or stolen (skill stealing) skill on each key (1 + skill_ref; 0 = my own)
    // [U-657] Dota-like: the stash at the fountain, my items' charges and states (switched on, a kept rune), my courier
    // (courier_n / courier_left_ms above: items in the stash + on the courier, when it reaches me)
    std::int16_t stash[6];
    std::uint8_t item_charges[kItemSlots], item_state[kItemSlots];
    std::uint8_t courier_state, pad13[3];  // 0 none, 1 waits at home, 2 brings items, 3 goes home, 4 fetches the stash
    std::int32_t courier_burst_ms;         // its burst: ready in (0 = ready)
    // [U-333] my planned move points (Shift + right click) in walking order, the first = where I walk now; way_n 0 = no plan
    std::uint8_t way_n, pad14[3];
    std::int16_t way[10][2];               // game units (kMaxWaypoints, world.hpp)
    std::int32_t elem_strength;            // [fin-bending] [U-314] elemental strength (100 = 1.00; 0 = it has none)
    // ---- [sec-vision] [U-688] trinkets: the next charge of each bag slot (ms; 0 = none coming), my wards on the map (stealth wards,
    // beacons) and how many may be
    std::int32_t item_recharge_ms[kItemSlots];
    std::uint8_t wards_out[2], wards_cap[2];
    // [sec-roles] [U-687] League: my position (255 none), my path trial (points ×100, its goal), the jungle (offerings eaten / stored,
    // Spirit Strike's stage, my hatchling, Cinder Rake's embers), the support quest (Shared Bounty charges, its gold, the goal), the role
    // quest slot is open (1)
    std::uint8_t position, trial_done, treats, stored, smite_stage, pet, riches, role_slot;
    std::int32_t trial, trial_need, quest_gold, quest_need;
    std::int16_t embers, pad15;
    // ---- [sec-dota] [U-692][U-693] Dota-like section
    std::int32_t scan_left_ms, scan_active_ms;  // my team's Spirit Sight: ready in / still looking for (0 = not)
    std::int32_t scan_x, scan_y, scan_radius;   // … where (game units), how far
    std::uint8_t scan_found, shard, attr_bonus, backpack_from;  // it finds enemy champions; my Avatar Shard; Attribute Bonus points (255: none in this match); the first backpack slot (10: none)
    std::int16_t stones, offer[4];              // my Spirit Stones; neutral items offered to me (index in neutral_items(); −1 none)
    std::uint8_t courier_level, courier_fly, pad16[2];
    std::int32_t courier_shield_ms;             // my courier's shield: ready in
    std::int32_t bag_ready_ms[kItemSlots];      // an item just out of the backpack: works again in
    std::int32_t aegis_ms;                      // my extra life (the Spirit Cloak of Rebirth) lasts (0 none)
    // [U-690][U-693] (sec-smite) the Smite section's match numbers per team (Fire, Earth): tickets (Arena-like), capture points
    // (Domination-like), moon shards, siege points; the moon phase, the era in use (smite::Era), the fire giant's state
    std::int16_t smite_tickets[2], smite_points[2], smite_shards[2], smite_siege[2];
    std::uint8_t moon_phase, smite_era, smite_pad[2];
    std::int32_t pm_dealt, pm_taken, pm_block;  // [U-764] my post-mitigation damage stats (Stats post_mit_*: %, 100 = 1 %; the block in hundredths)
    // ---- [U-745] the shop like League's: where I may shop now (ShopAt bits, game/world.hpp), what selling each bag slot pays now (−1: not
    // here / never), and the undo: the steps it can take back (0: greyed out) and the gold the newest gives back (< 0: it takes gold)
    std::int32_t sell_gold[kItemSlots];
    std::int32_t undo_gold;
    std::uint8_t shop_at, undo_n, shop_pad[2];
    // ---- [U-765] my autoattack's timer (the attack-timer bar under my health bar): the windup left / its whole time, then the recovery
    // left / its whole time (ms; 0 = none); the units my next autoattack kills (the last-hit marker; only while the server allows it)
    std::int32_t windup_left_ms, windup_total_ms, recover_left_ms, recover_total_ms;
    std::uint8_t last_hit_n, aa_pad[3];
    std::uint32_t last_hit[12];
};

// Old snapshots leave first_path zero. Never infer the tie breaker from totals.
constexpr int sole_ready_path(const NetMe& me) {
    if (me.innate_kind != std::uint8_t(Innate::DualPath) || innate_value(me.innate_info) || !innate_value(me.innate_extra)) return 0;
    return me.first_path == 1 || me.first_path == 2 ? me.first_path : 0;
}

// [U-407] a travel companion on its way (or carrying its rider home)
// Skill companions have no ride interaction. Tag the owner separately so
// travel and skill companions can share the snapshot and smoothing cache.
inline constexpr std::uint8_t kSkillCompanion = 255;
inline constexpr std::uint32_t kCompanionSource = 0x80000000u;
struct NetCompanion {
    std::uint32_t owner;
    std::int32_t x, y;
    std::uint8_t kind, carrying, pad[2];
};

// [U-657] Dota-like things on the map my team sees: items and neutral items on the ground, runes, couriers (my team's always)
struct NetPickup {
    std::uint32_t id;      // couriers: the owner
    std::int32_t x, y;
    std::int16_t what;     // the item / neutral item (index) / RuneKind
    std::uint8_t kind;     // 0 an item, 1 a neutral item, 2 a rune, 3 a courier; [U-690] (sec-smite) 5 a pot / vase (what = smite::PropKind),
                           // 6 a fallen Smite buff (what = smite::BuffId), 8 a ritual / capture site, 9 a base teleporter
    std::uint8_t extra;    // couriers: CompanionKind + 16 × state; items: charges
};

// [U-691][U-693] [sec-modes] the League mode blocks as my team sees them (sent only while a mode block is on): the scores, the bout,
// the omen, my ring, my offer (charms, forges, ultimates), my charms and treats, and every capture point (public, like Dominion's)
struct NetModePoint {
    std::uint32_t unit;
    std::int32_t x, y;
    std::uint8_t owner, toward, pct, sealed_s;  // teams (2 = none), progress %, seconds still sealed / locked
};
struct NetMode {
    std::uint8_t teams, phase, round, event;    // phase: 0 no bouts, 1 shop, 2 fight, 3 after a fight; event: the omen now (0 none)
    std::uint8_t event_next, win, npoints, offer_kind;  // the next omen (announced), match.win, capture points below, what is offered
    std::int32_t phase_left_ms, event_left_ms, event_in_ms;
    std::int32_t score[8];                      // per team: the score block (Nation Flame HP / race points)
    std::int16_t health[8];                     // per team: the Spirit Pool
    std::int8_t place[8];                       // per team: its place when out (0 = still in)
    std::int32_t ring_x, ring_y, ring_r;        // my Circle of Flame (r 0 = none)
    std::int16_t offer[6];
    std::uint8_t offer_n, rerolls, treats, mantle;
    std::int32_t offer_left_ms;
    std::int16_t shells, pad;
    std::uint8_t brawler[3], ablaze;            // my team's brawlers: attack level, health level, hired; I am ablaze
    std::uint8_t charms[8];                     // my charms (augments(); 255 = none)
    std::uint8_t quest, ready, pad2[2];         // my Spirit Pledge: 0 none, 1 take quest_unit, 2 hold it; the shop phase: ready
    std::uint32_t quest_unit;
    std::int32_t score_target, claim_x, claim_y;  // the race target (0: a Nation Flame score), the open Mantle circle (x −1 = none)
    std::int16_t forged[4];                     // my forge stats (forge_stats(); −1 = none)
};

// [U-365] every jungle camp: where, what, alive or the respawn time (public, like LoL timers)
struct NetCamp {
    std::int16_t x, y;            // home cell
    std::uint8_t name_id, epic;   // kMobNames index; 1 = epic monster ([U-689] [sec-epic] 2 + ObjKind: a League-like objective)
    std::uint16_t respawn_s;      // 0 = alive
    // [U-689] [sec-epic] an objective's kind / form (a drake: DrakeKind; the Great Gloom / the Hungering Spirit: 1 + its form), what
    // the minimap and Tab show: flags kCamp…, the seconds until it leaves (grubs, the Herald: kCampLeaves)
    std::uint8_t form, flags;
    std::uint16_t extra_s;  // A visible web warning uses radius in units here and progress 1..255 in form.
};
inline constexpr std::uint8_t kCampObjective = 1, kCampBountyFire = 4, kCampBountyEarth = 8, kCampLeaves = 16, kCampComing = 32;
inline constexpr std::uint8_t kCampBig = 64;  // [U-750] a big jungle monster (great / epic size, a buff or a team reward, a boss): its timer in Tab
// [U-689] [sec-epic] the League-like objectives' public state (World::obj_, mechanics/lol_objectives.cpp), one per snapshot
struct NetObjectives {
    std::uint8_t on, next_drake, rift, soul_team;  // next_drake: DrakeKind of the next drake (255: the Elder or none); soul_team 255: none
    std::uint8_t soul, baron_form, atakhan_form, atakhan_side;
    std::uint8_t drakes[2][6];                     // drakes taken per team and kind
    std::uint8_t drake_total[2], grubs[2], heralds[2], barons[2], elders[2], crown[2], hunger[2], bounty[2];
    std::int16_t petals[2];
    std::uint16_t bounty_gold[2][5];               // a team's bounty now: drake, Elder, the Great Gloom, the Herald, grubs (0: none)
    std::uint16_t baron_left_s[2], elder_left_s[2], aspect_left_s[2];  // the team's longest buff time left
    std::uint8_t slayer, pool, soul_at, era;       // epic.drake.slayer, .pool, .soul_at; the era (index in epic_eras())
};

}  // namespace em::net
