// [X-19][X-20] Replays and watching. A replay is small: the match settings, who played what, the random seed and every command
// with its tick. The world is deterministic, so playing it back means running the match again; a checksum every 10 s tells when
// that stopped being true (another build or other own champions). replays/<date>_<map>.emr; the same build plays them.
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

#include "game/match/maps.hpp"
#include "net/server.hpp"

namespace em::net {

namespace {
constexpr std::uint32_t kReplayMagic = 0x31524d45;  // "EMR1"
constexpr std::uint32_t kHistoryMagic = 0x31484d45;  // "EMH1" [U-587]
// [U-769] after a replay's events / a record's time line: each champion by name. An index alone means another champion
// when the roster changes (files from before had the generic champions at 0 … 72); readers of older builds skip it.
constexpr std::uint32_t kChampionNamesMagic = 0x31434d45;  // "EMC1"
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
        match_stem_ = std::format("{}_{}", stamp, cur_map().id);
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
    std::error_code ec;
    std::filesystem::create_directories("replays", ec);
    std::ofstream out(std::filesystem::path("replays") / (match_stem() + ".emr"), std::ios::binary);
    out.write(reinterpret_cast<const char*>(w.buf.data()), std::streamsize(w.buf.size()));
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
constexpr std::size_t kOldRowSize = (offsetof(FinalRow, q) + 4 + sizeof(Loadout) + alignof(FinalRow) - 1) / alignof(FinalRow) * alignof(FinalRow);
static_assert(kOldRowSize != sizeof(FinalRow), "the old and the new row must differ in size: the size in the file tells them apart");
static_assert(offsetof(FinalRow, keystone) == 5 && offsetof(FinalRow, champ) == 6);
FinalRow read_old_row(Reader& r, bool proto37) {
    std::array<std::uint8_t, kOldRowSize> raw{};
    r.bytes(raw.data(), raw.size());
    FinalRow row{};
    std::memcpy(static_cast<void*>(&row), raw.data(), offsetof(FinalRow, q));  // (the plain fields before the picks; FinalRow has default member initialisers, so GCC wants the void* cast)
    constexpr std::size_t kPicks = offsetof(FinalRow, q);
    row.q = std::int8_t(raw[kPicks]), row.f = std::int8_t(raw[kPicks + 1]), row.g = std::int8_t(raw[kPicks + 2]);
    std::memcpy(&row.loadout, raw.data() + kPicks + 4, sizeof(Loadout));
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
    if ((proto != kProtocol && proto != 41 && proto != 40 && proto != 39 && proto != 38 && proto != 37) || (row_size != sizeof(FinalRow) && !old_rows)) return fail("recorded with another build of the game");
    h.version = r.str(), h.map_id = r.str(), h.server = r.str();
    h.mode = r.get<std::uint8_t>(), h.ruleset = r.get<std::uint8_t>(), h.practice = r.get<std::uint8_t>(), h.winner = r.get<std::uint8_t>();
    h.ms = r.get<std::int64_t>();
    const std::uint8_t n = r.get<std::uint8_t>();
    for (int i = 0; i < n && !r.bad(); ++i) h.rows.push_back(old_rows ? read_old_row(r, proto == 37) : r.get<FinalRow>()), h.names.push_back(r.str());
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

bool Server::load_replay(std::string* error) {
    std::ifstream in(cfg_.replay_file, std::ios::binary);
    const std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(in)), {});
    Reader r({data.data(), data.size()});
    auto fail = [&](std::string_view why) {
        if (error) *error = std::string(why);
        return false;
    };
    if (data.empty() || r.get<std::uint32_t>() != kReplayMagic) return fail("this is not a replay file");
    // ([roster16] a protocol 37 replay is the same file: champions were int32 in it already; the checksum tells if the match runs otherwise now)
    if (const std::uint16_t proto = r.get<std::uint16_t>(); proto != kProtocol && proto != 37) return fail("this replay was recorded with another build of the game");
    const std::string version = r.str(), map_id = r.str();
    if (version != cfg_.version) cfg_.version = version;
    const int mi = map_index(map_id);
    if (mi < 0) return fail("this replay's map is not here");
    replay_.config = r.get<MatchConfig>();
    replay_.config.map = std::uint8_t(mi);
    replay_.rng = r.get<std::uint32_t>();
    replay_.champions.resize(std::min<std::size_t>(r.get<std::uint16_t>(), 64));  // (a damaged count: the reads below fail, no huge table)
    for (ReplayChampion& c : replay_.champions) {
        c.team = r.get<std::uint8_t>(), c.champ = r.get<std::int32_t>(), c.q = r.get<std::int32_t>(), c.f = r.get<std::int32_t>(), c.g = r.get<std::int32_t>();
        c.bot = r.get<std::uint8_t>(), c.slot_id = r.get<std::int32_t>();
        c.name = r.str();
        c.loadout = r.get<Loadout>();
        c.position = r.get<std::uint8_t>();  // [sec-roles]
    }
    replay_.events.resize(std::min<std::size_t>(r.get<std::uint32_t>(), data.size() / 21));  // (each event is 21 bytes or more: a damaged count
                                                                                              //  used to reserve gigabytes first)
    for (ReplayEvent& e : replay_.events) {
        e.tick = r.get<std::uint64_t>(), e.type = r.get<std::uint8_t>(), e.unit = r.get<std::uint32_t>(), e.value = r.get<std::uint64_t>();
        if (e.type == 0) e.cmd = r.get<Cmd>();
    }
    // [U-769] the champions by name: a replay from before has only indices of the roster with the generic champions first
    if (r.bad() || r.done() || r.get<std::uint32_t>() != kChampionNamesMagic) return fail("this replay was recorded by an older release of the game (its champions are numbered otherwise)");
    for (ReplayChampion& c : replay_.champions) c.champion = r.str();
    // [U-752] the bots' levels (a replay from before has none: its bots played as Intermediate)
    if (!r.bad() && !r.done() && r.get<std::uint32_t>() == kBotLevelsMagic)
        for (ReplayChampion& c : replay_.champions) c.level = bot_level_clamped(r.get<std::uint8_t>());
    // (a damaged file must not get further: a tick rate of 0 divides by zero in the World, ticks out of order or huge
    //  overflowed the length shown on the time line, a team / rule set out of range indexes past tables)
    bool sane = replay_.config.tick_hz >= 16 && replay_.config.tick_hz <= 256 && replay_.config.ruleset < std::uint8_t(RuleSet::Count) &&
                replay_.config.mode < std::uint8_t(GameMode::Count);
    for (std::size_t i = 0; sane && i < replay_.events.size(); ++i)
        sane = replay_.events[i].tick < (1ull << 40) && (i == 0 || replay_.events[i].tick >= replay_.events[i - 1].tick);
    for (const ReplayChampion& c : replay_.champions) sane = sane && c.team <= 1;
    if (r.bad() || !sane) return fail("the replay file is damaged");
    cfg_.tick_hz = replay_.config.tick_hz;  // (played at the rate it was recorded at: another server rate ran it faster / slower)
    cfg_.map = mi;
    replaying_ = true;
    if (!replay_.events.empty()) replay_total_ms_ = std::int64_t(replay_.events.back().tick) * 1000 / std::max<std::int64_t>(1, cfg_.tick_hz);  // [U-549]
    return true;
}

void Server::start_replay_match() {
    set_map(cfg_.map);
    world_ = std::make_unique<World>(replay_.config);
    for (ReplayChampion& c : replay_.champions) {
        c.champ = champion_by_name(c.champion);  // [U-769] (by name: this roster may number them otherwise)
        if (c.champ < 0) {
            send_chat(Chat::System, "server", "This replay uses champions that are not here.", nullptr, nullptr);
            world_.reset();
            return;
        }
        const std::uint32_t id = world_->add_champion(team_of_index(c.team), c.champ, c.q, c.f, c.g, c.bot != 0, c.slot_id, c.name, c.loadout);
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
}

// Before each step: what happened at this tick.
void Server::replay_step() {
    while (replay_next_ < replay_.events.size() && replay_.events[replay_next_].tick <= world_->tick) {
        const ReplayEvent& e = replay_.events[replay_next_++];
        switch (e.type) {
            case 0: world_->command(e.unit, e.cmd); break;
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
