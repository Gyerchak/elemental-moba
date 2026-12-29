#include "client/rvc_catalog.hpp"
#include "client/rvc_paths.hpp"
#include "client/net_client.hpp"
#include "client/resources.hpp"
#include "client/settings.hpp"
#include "core/json.hpp"
#include "game/own_games.hpp"

#include <charconv>
#include <fstream>
#include <map>
#include <sstream>

namespace em::rvc {
namespace {
struct Assignment { int id, pitch; };
struct Catalog {
    std::vector<Slot> slots;
    std::map<std::string,Assignment,std::less<>> assignments;
    unsigned revision = 0;
    bool available = false, starters = false;
};
Catalog cache;

bool integer(std::string_view text, int& out) {
    const auto [end,ec] = std::from_chars(text.data(), text.data()+text.size(),out);
    return ec == std::errc{} && end == text.data()+text.size();
}
std::string read_small(const fs::path& path) {
    std::error_code ec;
    if (!regular(path) || fs::is_symlink(path,ec) || ec) return {};
    const auto size = fs::file_size(path,ec);
    if (ec || size > 256*1024) return {};
    std::ifstream in(path,std::ios::binary);
    std::string bytes(std::size_t(size),'\0');
    return in.read(bytes.data(),std::streamsize(size)) ? bytes : std::string{};
}
bool slot_at(const fs::path& dir, int id, Slot& result, bool is_starter=false) {
    std::error_code ec;
    if (fs::is_symlink(dir,ec) || ec) return false;
    const auto json = parse_json(read_small(dir/"params.json"));
    const auto* m = json.get();
    if (!m || str(m,"voiceChangerType")!="RVC" || !m->get("f0") || !m->get("isONNX") ||
        !std::holds_alternative<bool>(m->get("f0")->v) || !std::holds_alternative<bool>(m->get("isONNX")->v) ||
        m->get("isONNX")->boolean() || m->get("f0")->boolean()==is_starter ||
        str(m,"modelType")!=(is_starter ? "pyTorchRVCv2Nono" : "pyTorchRVCv2")) return false;
    const double sample = num(m,"samplingRate"), index = num(m,"slotIndex",-2);
    if ((sample != 32000 && sample != 40000 && sample != 48000) || (index != id && index != -1)) return false;
    auto model = std::string(str(m,"modelFile"));
    if (model.empty() || model.find_first_of("/\\:") != model.npos || model.front() == '.' ||
        model.find('\0') != model.npos || !regular(dir/model) || fs::is_symlink(dir/model,ec) || ec) return false;
    for (char& ch : model) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 'a' - 'A');
    if (!model.ends_with(".pth")) return false;
    std::string name(str(m,"name"));
    if (name.empty() || name.size() > 160 || std::ranges::any_of(name, [](unsigned char ch) { return ch < 32; }))
        name = "RVC";
    result = {id, std::move(name)};
    return true;
}
void read_assignments(const fs::path& path) {
    std::istringstream input(read_small(path));
    for (std::string line; std::getline(input,line);) {
        if (line.empty() || line[0]=='#') continue;
        if (line.back()=='\r') line.pop_back();
        std::istringstream fields(line);
        std::string game,id,slot,pitch;
        if (!std::getline(fields,game,'\t') || !std::getline(fields,id,'\t') ||
            !std::getline(fields,slot,'\t') || !std::getline(fields,pitch) || !valid_id(game) || !valid_id(id)) continue;
        Assignment choice{};
        if (!integer(slot,choice.id) || !integer(pitch,choice.pitch) || choice.id<0 || choice.id>499 ||
            choice.pitch < -24 || choice.pitch > 24) choice={Selection::unassigned,0};
        auto [it, ok] = cache.assignments.try_emplace(game+"/"+id,choice);
        if (!ok) it->second = {Selection::unassigned,0};  // ambiguous rows never select a speaker
    }
}
} // namespace

void refresh_slots() {
    cache.slots.clear();
    cache.assignments.clear();
    ++cache.revision;
    const auto rt = Runtime::locate();
    cache.available = rt.available();
    cache.starters = false;
    if (rt.root.empty()) return;
    std::error_code ec;
    for (fs::directory_iterator it(rt.root/"model_dir",fs::directory_options::skip_permission_denied,ec),end;
         !ec && it!=end;it.increment(ec)) {
        const auto text = it->path().filename().string();
        int id = -1;
        if (!integer(text,id) || id<0 || id>499 || std::to_string(id)!=text) continue;
        Slot slot;
        if (slot_at(it->path(),id,slot)) cache.slots.push_back(std::move(slot));
    }
    if (read_small(starter_root()/"READY")=="1\n") {
        const auto count=cache.slots.size();
        for (int id=0;id<Selection::starter_count;++id) {
            Slot extra;
            if (!slot_at(starter_root()/"model_dir"/std::to_string(id),id,extra,true)) break;
            extra.id+=Selection::starter_first;
            cache.slots.push_back(std::move(extra));
        }
        cache.starters=cache.slots.size()==count+Selection::starter_count;
        if (!cache.starters) cache.slots.resize(count);
    }
    std::ranges::sort(cache.slots,{},&Slot::id);
    read_assignments(rt.root/"elemental-voices.tsv");
}
const std::vector<Slot>& slots() {
    if (!cache.revision) refresh_slots();
    return cache.slots;
}
bool installed() { (void)slots(); return cache.available; }
bool starters_ready() { (void)slots(); return cache.starters; }
int assigned_slot(std::string_view key) {
    (void)slots();
    auto it=cache.assignments.find(key);
    if (it!=cache.assignments.end()) return it->second.id;
    if (cache.starters && valid_key(key))
        return Selection::starter_first+int(character_seed(key)%Selection::starter_count);
    return Selection::effect;
}

std::string champion_key(const NetClient& net) {
    // Use the player's draft record. A disguise, clone, or temporary unit
    // under the player's control must not change the voice identity.
    for (const auto& member : net.lobby) {
        if (member.id != net.my_id || member.champ < 0 || std::size_t(member.champ) >= champions().size()) continue;
        const auto& game = games::active();
        const auto id = Resources::champion_id(member.champ);
        const auto scope = game.enabled() ? game.game.id : std::string("base");
        if (!valid_id(scope) || !valid_id(id) || (game.enabled() && scope=="base")) return {};
        return scope+"/"+id;
    }
    return {};
}

Selection select(const Settings& settings, const NetClient& net) {
    if (settings.voice_rvc==0) return {};
    if (settings.voice_mic==0) return {Selection::unassigned};
    if (settings.voice_rvc==3)
        return {Selection::effect,settings.voice_rvc_pitch,0,settings.voice_preset,0};
    if (settings.voice_rvc!=1 && settings.voice_rvc!=2) return {Selection::unavailable};
    const auto& models = slots();
    int id = settings.voice_rvc_slot, pitch = settings.voice_rvc_pitch;
    if (settings.voice_rvc==1) {
        const auto key = champion_key(net);
        if (key.empty()) return {Selection::unassigned,0,cache.revision};
        id = settings.voice_rvc_pin(key);
        if (id<0) {
            const auto found = cache.assignments.find(key);
            if (found==cache.assignments.end()) {
                const auto seed = character_seed(key);
                if (cache.starters) {
                    if (!cache.available) return {Selection::unavailable,0,cache.revision};
                    return {assigned_slot(key),pitch,cache.revision,int(seed % 4u),seed};
                }
                return {Selection::effect,pitch,cache.revision,int(seed % 4u),seed};
            }
            if (found->second.id<0) return {Selection::unassigned,0,cache.revision};
            id=found->second.id;
            pitch+=found->second.pitch;
        }
    }
    // A configured but broken model must never cause a switch of voice.
    if (!cache.available) return {Selection::unavailable,0,cache.revision};
    if (std::ranges::find(models,id,&Slot::id)==models.end()) return {Selection::missing,0,cache.revision};
    return {id,std::clamp(pitch,-24,24),cache.revision};
}
} // namespace em::rvc
