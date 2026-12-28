// [X-19][X-20] Playback uses the match seed and recorded commands. Every ten seconds a simulation checksum detects drift.
// Protocol 46 also keeps setup data and a portable observation track at the end of each recording.
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <functional>
#include <fstream>
#include <iterator>

#include "game/match/maps.hpp"
#include "game/match/map_file.hpp"
#include "game/versions.hpp"
#include "net/server.hpp"

namespace em::net {

namespace {
constexpr std::uint32_t kReplayMagic = 0x31524d45;  // "EMR1"
constexpr std::uint32_t kHistoryMagic = 0x31484d45;  // "EMH1" [U-587]
// [U-769] after a replay's events / a record's time line: each champion by name. An index alone means another champion
// when the roster changes (files from before had the generic champions at 0 … 72); readers of older builds skip it.
constexpr std::uint32_t kChampionNamesMagic = 0x31434d45;  // "EMC1"
constexpr std::uint32_t kPortableTrackMagic = 0x31525445;  // ETR1
constexpr std::uint32_t kReplaySkinsMagic = 0x31534b52;  // RKS1
constexpr std::uint32_t kBotLevelsMagic = 0x314c4245;  // "EBL1" [U-752] the replay's bot levels

std::string champion_name(int champ) { return champ >= 0 && champ < int(champions().size()) ? std::string(champions()[std::size_t(champ)].name) : std::string(); }

int champion_by_name(std::string_view name) {  // [U-769] (-1: not in this roster)
    for (std::size_t i = 0; !name.empty() && i < champions().size(); ++i)
        if (champions()[i].name == name) return int(i);
    return -1;
}
}

// [U-587] <date>_<map>, the same for this match's replay and its history record
const std::string& Server::match_stem() {
    if (match_stem_.empty()) {
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
#if defined(_WIN32)
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        char stamp[32] = {};
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
        match_stem_ = std::format("{}_{}_{}", stamp, cur_map().id, replay_.config.seed);
    }
    return match_stem_;
}

std::uint64_t Server::world_checksum() const {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    for (const Unit& u : world_->units) mix(std::uint64_t(std::uint32_t(u.x)) << 32 | std::uint32_t(u.y)), mix(std::uint32_t(u.hp)), mix(std::uint32_t(u.gold));
    mix(world_->rng);
    return h;
}

void Server::replay_note_champion(const ReplayChampion& c) { replay_.champions.push_back(c); }

void Server::replay_note(std::uint8_t type, std::uint32_t unit, const Cmd& c, std::uint64_t value) {
    if (replaying_ || !world_) return;
    replay_.events.push_back({world_->tick, type, unit, c, value});
}

// A portable, append-only observation stream alongside deterministic playback.
// The footer is readable without knowing any network packet or simulation structure.
void Server::capture_replay() {
    const auto& w = *world_;
    if (track_.buf.empty()) {
        track_.put(kPortableTrackMagic);
        track_.str(cfg_.version);
        track_.str(cur_map().name);
        track_.put<std::uint32_t>(kGridSize * kCellUnits);
        for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
            const auto c = w.grid.at(x * kGridSize / 128, y * kGridSize / 128);
            track_.put<std::uint8_t>(c.wall() != Wall::None ? 0 : c.surface() == Surface::StoneRoad ? 2 : c.bush() == Bush::Alive ? 3 : 1);
        }
    }
    track_.var(std::uint32_t(w.now_ms));
    for (auto it = track_last_.begin(); it != track_last_.end();) {
        const auto* u = w.find(it->first);
        if (u && u->alive) { ++it; continue; }
        track_.var(it->first);
        track_.put<std::uint8_t>(0);
        it = track_last_.erase(it);
    }
    for (const Unit& u : w.units) {
        if (!u.alive || !u.id) continue;
        const std::array<int, 3> state{u.ux(), u.uy(), std::clamp(int(100LL * u.hp / std::max(1, u.stats.health.total())), 0, 100)};
        auto [it, fresh] = track_last_.try_emplace(u.id, state);
        if (!fresh && it->second == state) continue;
        it->second = state;
        track_.var(u.id);
        track_.put<std::uint8_t>(fresh ? 2 : 1);
        if (fresh) {
            track_.put<std::uint8_t>(std::uint8_t(u.kind));
            track_.put<std::uint8_t>(std::uint8_t(u.team));
            track_.str(u.kind == UnitKind::Champion ? std::format("{} · {}", u.name, champion_name(u.champ)) : u.name);
        }
        track_.put<std::uint16_t>(std::uint16_t(std::clamp(state[0], 0, 65535)));
        track_.put<std::uint16_t>(std::uint16_t(std::clamp(state[1], 0, 65535)));
        track_.put<std::uint8_t>(std::uint8_t(state[2]));
    }
    track_.var(0);
    track_at_ = w.now_ms + 250;
}

void Server::save_replay() {
    if (replaying_ || replay_saved_ || replay_.champions.empty() || !cfg_.record_replays) return;
    replay_saved_ = true;
    Writer w;
    w.put<std::uint32_t>(kReplayMagic);
    w.put<std::uint16_t>(kProtocol);
    w.str(cfg_.version);
    w.str(std::string(cur_map().id));
    w.put(replay_.config);
    w.put<std::uint32_t>(replay_.rng);
    w.put<std::uint16_t>(std::uint16_t(replay_.champions.size()));
    for (const ReplayChampion& c : replay_.champions) {
        w.put(c.team), w.put(c.champ), w.put(c.q), w.put(c.f), w.put(c.g), w.put(c.bot), w.put(c.slot_id);
        w.str(c.name);
        w.put(c.loadout);
        w.put(c.position);  // [sec-roles]
    }
    w.put<std::uint32_t>(std::uint32_t(replay_.events.size()));
    for (const ReplayEvent& e : replay_.events) {
        w.put(e.tick), w.put(e.type), w.put(e.unit), w.put(e.value);
        if (e.type == 0) w.put(e.cmd);
    }
    w.put<std::uint32_t>(kChampionNamesMagic);  // [U-769]
    for (const ReplayChampion& c : replay_.champions) w.str(champion_name(c.champ));
    w.put<std::uint32_t>(kBotLevelsMagic);  // [U-752] each champion's bot level (after the names: an older build stops before)
    for (const ReplayChampion& c : replay_.champions) w.put(c.level);
    w.put<std::uint32_t>(0x31565245);  // ERV1: read the balance data from memory, never install a replay's files
    w.long_str(replay_.numbers);
    w.long_str(replay_.map);
    w.long_str(replay_.rules);
    w.long_str(replay_.parts);
    w.put<std::uint16_t>(std::uint16_t(custom_files_.size()));
    for (const auto& [name, text] : custom_files_) w.str(name), w.long_str(text);
    if (world_) capture_replay();
    if (std::ranges::any_of(replay_.champions, [](const ReplayChampion& c) { return valid_skin_key(c.skin_key); })) {
        // Original readers check ETR1 here. The portable viewer finds the real
        // track through the unchanged footer and skips this optional block.
        w.put(kPortableTrackMagic);
        w.put(kReplaySkinsMagic);
        for (const ReplayChampion& c : replay_.champions)
            w.str(valid_skin_key(c.skin_key) ? c.skin_key : std::string_view{});
    }
    w.bytes(track_.buf);
    w.put<std::uint32_t>(std::uint32_t(track_.buf.size()));
    w.put<std::uint32_t>(0x31464d45); // EMF1
    track_ = {};
    track_last_.clear();
    std::error_code ec;
    std::filesystem::create_directories("replays", ec);
    std::ofstream out(std::filesystem::path("replays") / (match_stem() + ".emr"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(w.buf.data()), std::streamsize(w.buf.size()));
    out.close();
    if (out && !cfg_.practice) {
        std::ofstream(std::filesystem::path("replays") / (match_stem() + ".owner")) << cfg_.port;
        prune_replays();
    }
}

// Only this server's completed recordings. Human downloads, legacy files and other ports are untouched.
void Server::prune_replays() {
    namespace fs = std::filesystem;
    next_prune_ = wall_ms() + 60'000;
    if (cfg_.practice || replaying_ || (cfg_.replay_max_count <= 0 && cfg_.replay_max_hours <= 0)) return;
    std::vector<std::pair<fs::file_time_type, fs::path>> files;
    std::error_code ec;
    for (fs::directory_iterator it("replays", ec), end; !ec && it != end; it.increment(ec)) {
        const auto& path = it->path();
        if (path.extension() != ".emr" || !it->is_regular_file(ec) || it->is_symlink(ec)) continue;
        auto owner = path;
        owner.replace_extension(".owner");
        int port = -1;
        if (!(std::ifstream(owner) >> port) || port != cfg_.port) continue;
        const auto time = it->last_write_time(ec);
        if (!ec) files.emplace_back(time, path);
    }
    std::ranges::sort(files, std::greater{});
    const auto now = fs::file_time_type::clock::now();
    for (std::size_t n = 0; n < files.size(); ++n) {
        auto& [time, path] = files[n];
        const bool too_old = cfg_.replay_max_hours > 0 && std::chrono::duration_cast<std::chrono::hours>(now - time).count() >= cfg_.replay_max_hours;
        if (!too_old && (cfg_.replay_max_count <= 0 || n < std::size_t(cfg_.replay_max_count))) continue;
        if (fs::remove(path, ec)) fs::remove(path.replace_extension(".owner"), ec);
    }
}

// [U-587] the match history record next to the replay: where and how it was played, who played what with which loadout, the final
// statistics (with the keystones' effects) and the graphs. Kept even when the server keeps no replays (servers gather it too).
void Server::save_history(const std::vector<FinalRow>& rows) {
    if (replaying_ || !world_) return;
    Writer w;
    w.put<std::uint32_t>(kHistoryMagic);
    w.put<std::uint16_t>(kProtocol);
    w.put<std::uint16_t>(std::uint16_t(sizeof(FinalRow)));  // (a build with other statistics cannot read the rows)
    w.str(cfg_.version), w.str(std::string(cur_map().id)), w.str(cfg_.name);
    w.put(cfg_.mode), w.put(cfg_.ruleset), w.put<std::uint8_t>(cfg_.practice), w.put<std::uint8_t>(std::uint8_t(world_->winner));
    w.put<std::int64_t>(world_->now_ms);
    w.put<std::uint8_t>(std::uint8_t(rows.size()));
    for (const FinalRow& r : rows) {
        w.put(r);
        const Unit* u = world_->find(r.unit);
        w.str(u ? u->name : std::string("?"));
    }
    put_timeline(w);
    w.put<std::uint32_t>(kChampionNamesMagic);  // [U-769]
    for (const FinalRow& r : rows) w.str(champion_name(r.champ));
    std::error_code ec;
    std::filesystem::create_directories("replays", ec);
    std::ofstream out(std::filesystem::path("replays") / (match_stem() + ".emh"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(w.buf.data()), std::streamsize(w.buf.size()));
}

// [U-755] the count, then the points (the order of NetTimeline: World::TimelinePoint has the same fields)
void Server::put_timeline(Writer& w) const {
    w.put<std::uint32_t>(std::uint32_t(world_->timeline.size()));
    for (const World::TimelinePoint& q : world_->timeline)
        w.put(NetTimeline{q.unit, q.ms, q.gold, q.xp, q.dealt, q.taken, q.healing, q.cs, q.dmg_minions, q.dmg_monsters});
}

void sanitize_rows(std::vector<FinalRow>& rows) {
    for (FinalRow& r : rows) {
        if (r.champ < 0 || r.champ >= int(champions().size())) r.champ = -1;  // [U-769] (not 0: that is a real champion, and none with no roster)
        for (auto& it : r.items)
            if (it < -1 || it >= int(kItems.size())) it = -1;
        if (r.q < -1 || r.q >= int(q_options().size())) r.q = -1;  // [leftovers] (the picks are int16 now: never trusted either)
        for (PickId* s : {&r.f, &r.g})
            if (*s < -1 || *s >= int(specials().size())) *s = -1;
        r.loadout = validated(r.loadout);
    }
}

namespace {
// [leftovers] a row written before the picks (q, f, g) were int16: the same fields, q / f / g + one pad byte instead (protocol 37, and
// protocol 38 until then). Everything before q is the same; the loadout follows the 4 bytes. In a protocol 37 row the champion was an
// int8 at byte 5 and the keystone at byte 6 (roster16 moved them).
constexpr std::size_t kLoadout46 = offsetof(Loadout, league);
constexpr std::size_t kRow46 = (offsetof(FinalRow, loadout) + kLoadout46 + alignof(FinalRow) - 1) / alignof(FinalRow) * alignof(FinalRow);
constexpr std::size_t kOldRowSize = (offsetof(FinalRow, q) + 4 + kLoadout46 + alignof(FinalRow) - 1) / alignof(FinalRow) * alignof(FinalRow);
static_assert(kOldRowSize != sizeof(FinalRow), "the old and the new row must differ in size: the size in the file tells them apart");
static_assert(offsetof(FinalRow, keystone) == 5 && offsetof(FinalRow, champ) == 6);
FinalRow read_old_row(Reader& r, bool proto37) {
    std::array<std::uint8_t, kOldRowSize> raw{};
    r.bytes(raw.data(), raw.size());
    FinalRow row{};
    std::memcpy(static_cast<void*>(&row), raw.data(), offsetof(FinalRow, q));  // (the plain fields before the picks; FinalRow has default member initialisers, so GCC wants the void* cast)
    constexpr std::size_t kPicks = offsetof(FinalRow, q);
    row.q = std::int8_t(raw[kPicks]), row.f = std::int8_t(raw[kPicks + 1]), row.g = std::int8_t(raw[kPicks + 2]);
    std::memcpy(static_cast<void*>(&row.loadout), raw.data() + kPicks + 4, kLoadout46);
    if (proto37) row.champ = std::int8_t(raw[5]), row.keystone = std::int8_t(raw[6]);
    return row;
}
}  // namespace

bool read_match_history(const std::string& path, MatchHistory& h, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), {});
    Reader r({data.data(), data.size()});
    auto fail = [&](std::string_view why) {
        if (error) *error = std::string(why);
        return false;
    };
    if (data.empty() || r.get<std::uint32_t>() != kHistoryMagic) return fail("this is not a match history file");
    // [roster16] protocol 37 (and 38) rows are read too; [leftovers] so are rows of the layout before the picks were int16 (read_old_row)
    const std::uint16_t proto = r.get<std::uint16_t>();
    const std::uint16_t row_size = r.get<std::uint16_t>();
    const bool old_rows = row_size == kOldRowSize;
    if (proto < 37 || proto > kProtocol || (row_size != sizeof(FinalRow) && row_size != kRow46 && !old_rows)) return fail("recorded with another build of the game");
    h.version = r.str(), h.map_id = r.str(), h.server = r.str();
    h.mode = r.get<std::uint8_t>(), h.ruleset = r.get<std::uint8_t>(), h.practice = r.get<std::uint8_t>(), h.winner = r.get<std::uint8_t>();
    h.ms = r.get<std::int64_t>();
    const std::uint8_t n = r.get<std::uint8_t>();
    for (int i = 0; i < n && !r.bad(); ++i) {
        FinalRow row{};
        if (old_rows) row = read_old_row(r, proto == 37);
        else if (row_size == kRow46) {
            std::array<std::uint8_t, kRow46> raw{};
            r.bytes(raw.data(), raw.size());
            std::memcpy(static_cast<void*>(&row), raw.data(), offsetof(FinalRow, loadout) + kLoadout46);
        } else row = r.get<FinalRow>();
        h.rows.push_back(row);
        h.names.push_back(r.str());
    }
    h.timeline.resize(std::min<std::uint32_t>(r.get<std::uint32_t>(), 200'000));
    for (NetTimeline& q : h.timeline) q = r.get<NetTimeline>();
    // [U-769] the champions by name; a record from before has only indices of the roster with the generic champions first: no champion shown
    std::vector<std::string> champs;
    if (!r.bad() && !r.done() && r.get<std::uint32_t>() == kChampionNamesMagic)
        for (std::size_t i = 0; i < h.rows.size() && !r.bad(); ++i) champs.push_back(r.str());
    for (std::size_t i = 0; i < h.rows.size(); ++i) h.rows[i].champ = ChampId(i < champs.size() ? champion_by_name(champs[i]) : -1);
    sanitize_rows(h.rows);  // (a file another server sent)
    return r.bad() ? fail("the file is damaged") : true;
}

// [U-587] every player (and watcher) gets this match's replay and history record: server matches are in their match history too
void Server::send_match_files() {
    Writer w;
    w.put(Msg::MatchFiles);
    std::vector<std::pair<std::string, std::string>> files;
    for (const char* ext : {".emr", ".emh"}) {
        const std::string name = match_stem() + ext;
        std::ifstream in(std::filesystem::path("replays") / name, std::ios::binary);
        if (std::string bytes((std::istreambuf_iterator<char>(in)), {}); in && !bytes.empty() && bytes.size() < kLongStrMax) files.push_back({name, std::move(bytes)});
    }
    if (files.empty()) return;
    w.put<std::uint8_t>(std::uint8_t(files.size()));
    for (const auto& [name, bytes] : files) w.str(name), w.long_str(bytes);
    for (Player& p : players_)
        if (p.connected && p.joined && (p.unit || p.spectator)) send(p.peer, w, true);
}

// [U-771] the file's match (load_replay plays it; the server's list shows it)
bool Server::read_replay(std::span<const std::uint8_t> data, ReplayData& out, std::uint16_t& proto, std::string& version, std::string& map_id,
                         std::string* error, bool summary_only) {
    Reader r(data);
    auto fail = [&](std::string_view why) {
        if (error) *error = std::string(why);
        return false;
    };
    if (data.empty() || r.get<std::uint32_t>() != kReplayMagic) return fail("this is not a replay file");
    proto = r.get<std::uint16_t>();
    if (!replay_protocol_supported(proto)) return fail("this replay was recorded with another build of the game");
    version = r.str(), map_id = r.str();
    out.config = r.get<MatchConfig>();
    out.rng = r.get<std::uint32_t>();
    out.champions.resize(std::min<std::size_t>(r.get<std::uint16_t>(), 64));  // (a damaged count: the reads below fail, no huge table)
    for (ReplayChampion& c : out.champions) {
        c.team = r.get<std::uint8_t>(), c.champ = r.get<std::int32_t>(), c.q = r.get<std::int32_t>(), c.f = r.get<std::int32_t>(), c.g = r.get<std::int32_t>();
        c.bot = r.get<std::uint8_t>(), c.slot_id = r.get<std::int32_t>();
        c.name = r.str();
        c.loadout = {};
        r.bytes(reinterpret_cast<std::uint8_t*>(&c.loadout), proto < 47 ? kLoadout46 : sizeof(Loadout));
        c.position = r.get<std::uint8_t>();  // [sec-roles]
    }
    // [U-744] Browsing only needs the final event for the duration. Validate
    // all ticks as they arrive, without building a command list for every row.
    const std::uint32_t count = r.get<std::uint32_t>();
    if (r.bad() || count > data.size() / 21) return fail("the replay file is damaged");
    out.events.resize(summary_only ? std::min(count, 1u) : count);
    std::uint64_t last = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        ReplayEvent& e = out.events[summary_only ? 0 : i];
        e.tick = r.get<std::uint64_t>(), e.type = r.get<std::uint8_t>(), e.unit = r.get<std::uint32_t>(), e.value = r.get<std::uint64_t>();
        if (e.type == 0) e.cmd = r.get<Cmd>();
        if (r.bad() || e.tick < last || e.tick >= (1ull << 40)) return fail("the replay file is damaged");
        last = e.tick;
    }
    // [U-769] the champions by name: a replay from before has only indices of the roster with the generic champions first
    if (r.bad() || r.done() || r.get<std::uint32_t>() != kChampionNamesMagic) return fail("this replay was recorded by an older release of the game (its champions are numbered otherwise)");
    for (ReplayChampion& c : out.champions) c.champion = r.str();
    // [U-752] Older recordings have no level block. Keep their default of Intermediate.
    if (proto >= 44) {
        if (r.get<std::uint32_t>() != kBotLevelsMagic) return fail("the replay file is damaged");
        for (ReplayChampion& c : out.champions) {
            c.level = r.get<BotLevel>();
            if (c.level >= BotLevel::Count) return fail("the replay file is damaged");
        }
    }
    if (proto >= 46 && !summary_only) {
        if (r.get<std::uint32_t>() != 0x31565245) return fail("missing replay data");
        out.archived = true;
        out.numbers = r.long_str();
        out.map = r.long_str();
        out.rules = r.long_str();
        out.parts = r.long_str();
        const auto n = r.get<std::uint16_t>();
        if (!n || n > kMaxChampions) return fail("invalid replay roster");
        for (int i = 0; i < n; ++i) {
            auto file = r.str(), text = r.long_str();
            if (r.bad() || text.empty() || text.size() > 64000) return fail("damaged replay roster");
            out.roster.emplace_back(std::move(file), std::move(text));
        }
        if (r.get<std::uint32_t>() != kPortableTrackMagic || data.size() < 8) return fail("missing replay track");
        Reader footer(data.last(8));
        const auto track_size = footer.get<std::uint32_t>();
        if (track_size < sizeof(kPortableTrackMagic) || track_size > data.size() - 8 ||
            footer.get<std::uint32_t>() != 0x31464d45) return fail("incomplete replay track");
        const auto track_remainder = std::size_t(track_size) + 8 - sizeof(kPortableTrackMagic);
        if (r.remaining() > track_remainder) {
            if (r.get<std::uint32_t>() != kReplaySkinsMagic) return fail("invalid replay appearance block");
            for (ReplayChampion& c : out.champions) {
                c.skin_key = r.str(kMaxSkinKey);
                if (!c.skin_key.empty() && !valid_skin_key(c.skin_key)) return fail("invalid replay skin key");
            }
            if (r.get<std::uint32_t>() != kPortableTrackMagic) return fail("missing replay track");
        }
        if (r.bad() || r.remaining() != track_remainder) return fail("incomplete replay track");
    }
    // (a damaged file must not get further: a tick rate of 0 divides by zero in the World, ticks out of order or huge
    //  overflowed the length shown on the time line, a team / rule set out of range indexes past tables)
    bool sane = out.config.tick_hz >= 16 && out.config.tick_hz <= 256 && out.config.ruleset < std::uint8_t(RuleSet::Count) &&
                out.config.mode < std::uint8_t(GameMode::Count);
    for (const ReplayChampion& c : out.champions) sane = sane && c.team < kMaxTeams;
    if (r.bad() || !sane) return fail("the replay file is damaged");
    return true;
}

bool Server::load_replay(std::string* error) {
    std::ifstream in(cfg_.replay_file, std::ios::binary);
    const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), {});
    std::uint16_t proto = 0;
    std::string version, map_id;
    if (!read_replay({data.data(), data.size()}, replay_, proto, version, map_id, error)) return false;
    if (replay_.archived) {
        cfg_.version = kOfficialVersion;  // the snapshot includes all version and pack lines
        cfg_.rules = replay_.rules;
        cfg_.parts = replay_.parts;
        if (!replay_.map.empty()) set_custom_maps({replay_.map});
    } else {
        if (version == "." || version == ".." || version.find_first_of("/\\:") != std::string::npos) {
            if (error) *error = "invalid replay version";
            return false;
        }
        cfg_.version = version;
    }
    const int mi = map_index(map_id);
    if (mi < 0) {
        if (error) *error = "this replay's map is not here";
        return false;
    }
    replay_.config.map = std::uint8_t(mi);
    // Welcome and Lobby run on the same rules registry as a local replay server.
    // Advertising the defaults here resets the replay's mode just before its first tick.
    cfg_.mode = replay_.config.mode;
    cfg_.ruleset = replay_.config.ruleset;
    cfg_.preset = replay_.config.preset;
    cfg_.blocks = replay_.config.blocks;
    cfg_.features = replay_.config.features;
    cfg_.start_ms = replay_.config.start_ms;
    cfg_.first_wave_ms = replay_.config.first_wave_ms;
    cfg_.tick_hz = replay_.config.tick_hz;  // (played at the rate it was recorded at: another server rate ran it faster / slower)
    cfg_.map = mi;
    replaying_ = true;
    if (!replay_.events.empty()) replay_total_ms_ = std::int64_t(replay_.events.back().tick) * 1000 / std::max<std::int64_t>(1, cfg_.tick_hz);  // [U-549]
    return true;
}

// ---------------------------------------------------------------- [U-771] the stored matches for any client (the PC's and the phone's list)
namespace {
constexpr std::size_t kListedMatches = 200;  // the newest ones
[[nodiscard]] bool stem_ok(std::string_view s) {  // <date>-<time>_<map>: never a path
    return !s.empty() && s.size() < 80 && s.front() != '.' &&
           std::ranges::all_of(s, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.'; });
}
}  // namespace

bool Server::replay_share_ok(Player& p, Reader& r) {
    const std::string password = r.str();
    const std::int64_t now = wall_ms();
    ReplayShare why = ReplayShare::Ok;
    if (!cfg_.share_replays) why = ReplayShare::Off;
    else if (!cfg_.password.empty() && password != cfg_.password) why = ReplayShare::WrongPassword;
    else if (now - p.replays_asked_ms < 1'000) why = ReplayShare::TooOften;  // (each answer reads files: never in a loop)
    if (why == ReplayShare::Ok) {
        p.replays_asked_ms = now;
        return true;
    }
    Writer w;
    w.put(Msg::ReplayIndex), w.put(why), w.put<std::uint16_t>(0);
    send(p.peer, w, true);
    return false;
}

void Server::on_replay_list(Player& p, Reader& r) {
    if (!replay_share_ok(p, r)) return;
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<std::string> stems;
    for (fs::directory_iterator it("replays", ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".emr" && stem_ok(it->path().stem().string())) stems.push_back(it->path().stem().string());
    // [U-744] Sort only the entries that the browser can show. Bound the cache
    // too, including after files are removed from the replay directory.
    std::ranges::partial_sort(stems, stems.begin() + std::min(stems.size(), kListedMatches), std::greater<>{});
    if (stems.size() > kListedMatches) stems.resize(kListedMatches);
    std::erase_if(stored_, [&](const auto& pair) { return !std::ranges::binary_search(stems, pair.first, std::greater<>{}); });
    Writer w;
    w.put(Msg::ReplayIndex), w.put(ReplayShare::Ok), w.put<std::uint16_t>(std::uint16_t(stems.size()));
    for (const std::string& stem : stems) {
        const fs::path emr = fs::path("replays") / (stem + ".emr"), emh = fs::path("replays") / (stem + ".emh");
        const auto replay_time = fs::last_write_time(emr, ec);
        const auto history_time = fs::last_write_time(emh, ec);
        const bool has_history = !ec;
        const auto file_size = [&](const fs::path& path) {
            const auto n = fs::file_size(path, ec);
            return ec ? std::uintmax_t{0} : n;
        };
        const auto replay_bytes = file_size(emr);
        const auto bytes = replay_bytes + (has_history ? file_size(emh) : 0);
        StoredMatch& m = stored_[stem];
        if (m.entry.empty() || m.bytes != bytes || m.replay_time != replay_time || m.history_time != history_time) {
            m.bytes = bytes, m.replay_time = replay_time, m.history_time = history_time;
            // Do not load old-format commands or oversized matches just to list their names.
            std::ifstream in(emr, std::ios::binary);
            std::array<std::uint8_t, 6> header{};
            in.read(reinterpret_cast<char*>(header.data()), header.size());
            std::uint16_t proto = std::uint16_t(header[4] | header[5] << 8);
            ReplayData rd;
            std::string version, map_id;
            bool ok = false;
            if (in && replay_protocol_supported(proto) && bytes <= (std::uintmax_t(cfg_.share_replays_kb) << 10)) {
                std::vector<std::uint8_t> data(replay_bytes);
                in.seekg(0);
                if (in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size())))
                    ok = read_replay(data, rd, proto, version, map_id, nullptr, true);
            }
            MatchHistory h;
            const bool record = has_history && read_match_history(emh.string(), h);  // (the winner and the real length are only in the record)
            Writer e;
            if (!record && map_id.empty() && stem.find('_') != std::string::npos) map_id = stem.substr(stem.find('_') + 1);  // (another build: from its name)
            e.str(stem), e.put<std::uint16_t>(proto), e.str(record ? h.map_id : map_id);
            e.put<std::uint8_t>(record ? h.mode : ok ? rd.config.mode : 0), e.put<std::uint8_t>(record ? h.ruleset : ok ? rd.config.ruleset : 0);
            e.put<std::uint8_t>(record ? h.winner : 255);
            const std::int64_t ms = record ? h.ms : !ok || rd.events.empty() ? 0 : std::int64_t(rd.events.back().tick) * 1000 / std::max<std::int64_t>(16, rd.config.tick_hz);
            e.put<std::uint32_t>(std::uint32_t(std::clamp<std::int64_t>(ms, 0, 0xffffffff))), e.put<std::uint32_t>(std::uint32_t(std::min<std::uintmax_t>(bytes, 0xffffffff)));
            // ([U-769] by the name the file keeps: its numbers belong to the roster it was recorded with)
            const auto champ_name = [](const ReplayChampion& c) { return c.champion.empty() ? std::string("?") : c.champion; };
            const std::size_t n = ok ? rd.champions.size() : 0;
            e.put<std::uint8_t>(std::uint8_t(std::min<std::size_t>(n, 64)));
            for (std::size_t i = 0; i < n && i < 64; ++i) e.put<std::uint8_t>(rd.champions[i].team), e.str(champ_name(rd.champions[i])), e.str(rd.champions[i].name);
            m.entry = std::move(e.buf);
        }
        w.bytes(m.entry);
    }
    send(p.peer, w, true);
}

void Server::on_replay_get(Player& p, Reader& r) {
    if (!replay_share_ok(p, r)) return;
    const std::string stem = r.str();
    namespace fs = std::filesystem;
    std::error_code ec;
    Writer w;
    w.put(Msg::MatchFiles);
    std::vector<std::pair<std::string, std::string>> files;
    std::uintmax_t total = 0;
    for (const char* ext : {".emr", ".emh"}) {
        const fs::path path = fs::path("replays") / (stem + ext);
        if (!stem_ok(stem) || !fs::exists(path, ec)) continue;
        const auto size = fs::file_size(path, ec);
        if (ec || size > (std::uintmax_t(cfg_.share_replays_kb) << 10) - total) {
            files.clear();
            break;
        }
        total += size;
        std::ifstream in(path, std::ios::binary);
        std::string bytes(std::size_t(size), '\0');
        if (!bytes.empty() && in.read(bytes.data(), std::streamsize(size))) files.push_back({stem + ext, std::move(bytes)});
    }
    if (files.empty() || !files.front().first.ends_with(".emr")) {  // (no replay, or too big)
        Writer no;
        no.put(Msg::ReplayIndex), no.put(ReplayShare::Missing), no.put<std::uint16_t>(0);
        return send(p.peer, no, true);
    }
    w.put<std::uint8_t>(std::uint8_t(files.size()));
    for (const auto& [name, bytes] : files) w.str(name), w.long_str(bytes);
    send(p.peer, w, true);
}

void Server::start_replay_match() {
    set_map(cfg_.map);
    world_ = std::make_unique<World>(replay_.config, !replay_.archived);
    for (ReplayChampion& c : replay_.champions) {
        c.champ = champion_by_name(c.champion);  // [U-769] (by name: this roster may number them otherwise)
        if (c.champ < 0 || c.team >= world_->modes.teams) {
            send_chat(Chat::System, "server", "This replay uses champions that are not here.", nullptr, nullptr);
            world_.reset();
            return;
        }
        const std::uint32_t id = world_->add_champion(team_of_index(c.team), c.champ, c.q, c.f, c.g, c.bot != 0, c.slot_id, c.name, c.loadout);
        c.playback_unit = id;
        if (Unit* u = world_->find(id); u && c.position != 255) world_->lol_set_position(*u, c.position);  // [sec-roles] [U-687]
        if (Unit* u = world_->find(id)) u->botm.level = c.level;  // [U-752]
    }
    world_->rng = replay_.rng;
    for (Player& p : players_) p.new_match();
    replay_next_ = 0;
    in_match = true;
    feed_sent_ = 0;
    over_ms_ = -1, end_msgs_.clear();
    begin_loading();  // [U-721] (it starts when the viewers have loaded)
    for (Player& p : players_)
        if (p.connected && p.joined) send_match_start(p);
    send_skins();
}

// Before each step: what happened at this tick.
void Server::replay_step() {
    while (replay_next_ < replay_.events.size() && replay_.events[replay_next_].tick <= world_->tick) {
        const ReplayEvent& e = replay_.events[replay_next_++];
        switch (e.type) {
            case 0: world_->command(e.unit, e.cmd); break;
            case 5:
                if (auto* u = world_->find(e.unit)) u->controlled_until = world_->now_ms + 15'000;
                break;
            case 4:
                world_->winner = Team(std::uint8_t(e.value));
                world_->over = true;
                break;
            case 1:
            case 2:
                if (Unit* u = world_->find(e.unit)) u->bot = e.type == 1;
                break;
            case 3:
                if (e.value != world_checksum() && !replay_off_) {
                    replay_off_ = true;
                    send_chat(Chat::System, "server", "The replay no longer matches this build: from here on it shows something else.", nullptr, nullptr);
                    std::fprintf(stderr, "replay out of step at tick %llu\n", static_cast<unsigned long long>(e.tick));
                }
                break;
            default: break;
        }
    }
}

}  // namespace em::net
