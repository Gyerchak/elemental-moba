// [U-735] See dev_share.hpp.
#include "net/dev_share.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>

namespace em::net {

namespace fs = std::filesystem;

std::string dev_name_problem(DevKind k, std::string_view name) {
    if (k >= DevKind::Count) return "unknown kind";
    const std::string_view ext = kDevKinds[std::size_t(k)].ext;
    if (name.size() <= ext.size() || name.size() > 80) return "the name is empty or longer than 80 characters";
    if (!name.ends_with(ext)) return std::format("not a {} file", ext);
    if (name.front() == '.' || name.front() == ' ' || name.find("..") != std::string_view::npos) return "the name starts with a dot or a space, or holds ..";
    if (!std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-' || c == '.'; }))
        return "only letters a-z, digits, space, _ - . in the name";
    std::string stem(name.substr(0, name.size() - ext.size()));
    if (stem.back() == ' ' || stem.back() == '.') return "the name ends with a space or a dot";
    for (char& c : stem) c = char(std::toupper(static_cast<unsigned char>(c)));
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" || ((stem.starts_with("COM") || stem.starts_with("LPT")) && stem.size() == 4 && std::isdigit(static_cast<unsigned char>(stem[3]))))
        return "a name Windows keeps for itself";
    return {};
}

std::uint64_t dev_hash(std::string_view bytes) {
    std::uint64_t h = 1469598103934665603ull;
    for (const char c : bytes) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

namespace {
std::optional<std::string> read_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string((std::istreambuf_iterator<char>(in)), {});
}
}  // namespace

bool dev_write(const fs::path& file, std::string_view bytes) {
    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    const fs::path tmp = fs::path(file).concat(".part");
    {
        std::ofstream out(tmp, std::ios::binary);
        if (!out.write(bytes.data(), std::streamsize(bytes.size()))) return false;
    }
    fs::rename(tmp, file, ec);
    return !ec;
}

// ---------------------------------------------------------------- the server's collection
void DevCollection::open(const fs::path& root) {
    root_ = root, files_.clear();
    std::ifstream in(root_ / "index.txt");
    for (std::string line; std::getline(in, line);) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        for (std::string part; std::getline(ss, part, '\t');) f.push_back(part);
        if (f.size() < 6) continue;
        DevFile d;
        d.kind = DevKind(std::min<int>(std::atoi(f[0].c_str()), int(DevKind::Count)));
        d.name = f[1];
        d.size = std::uint32_t(std::strtoul(f[2].c_str(), nullptr, 10));
        d.hash = std::strtoull(f[3].c_str(), nullptr, 16);
        d.sender = f[4];
        d.time = std::atoll(f[5].c_str());
        std::error_code ec;
        if (!dev_name_problem(d.kind, d.name).empty() || !fs::is_regular_file(root_ / kDevKinds[std::size_t(d.kind)].id / d.name, ec)) continue;
        if (std::ranges::none_of(files_, [&](const DevFile& o) { return o.kind == d.kind && o.name == d.name; }) && files_.size() < kDevMaxFiles) files_.push_back(std::move(d));
    }
}

std::uint64_t DevCollection::bytes() const {
    std::uint64_t n = 0;
    for (const DevFile& f : files_) n += f.size;
    return n;
}

void DevCollection::save_index() const {
    std::error_code ec;
    fs::create_directories(root_, ec);
    std::string text;
    for (const DevFile& f : files_) text += std::format("{}\t{}\t{}\t{:016x}\t{}\t{}\n", int(f.kind), f.name, f.size, f.hash, f.sender, f.time);
    dev_write(root_ / "index.txt", text);
}

std::string DevCollection::store(DevKind k, const std::string& name, std::string_view bytes, const std::string& sender, std::uint32_t max_file, std::uint64_t max_total) {
    if (std::string why = dev_name_problem(k, name); !why.empty()) return why;
    const std::uint32_t cap = std::min(max_file, kDevKinds[std::size_t(k)].max_bytes);
    if (bytes.size() > cap) return std::format("the file is bigger than {} KB", cap / 1024);
    const auto old = std::ranges::find_if(files_, [&](const DevFile& o) { return o.kind == k && o.name == name; });
    if (old == files_.end() && files_.size() >= kDevMaxFiles) return std::format("the collection is full ({} files)", kDevMaxFiles);
    if (this->bytes() - (old == files_.end() ? 0 : old->size) + bytes.size() > max_total) return std::format("the collection is full ({} MB)", max_total >> 20);
    if (!dev_write(root_ / kDevKinds[std::size_t(k)].id / name, bytes)) return "the server could not write the file";
    DevFile d{k, name, std::uint32_t(bytes.size()), dev_hash(bytes), sender, std::int64_t(std::time(nullptr)), {}};
    if (old != files_.end()) *old = std::move(d);
    else files_.push_back(std::move(d));
    save_index();
    return {};
}

std::optional<std::string> DevCollection::read(DevKind k, std::string_view name) const {
    if (!dev_name_problem(k, name).empty() || std::ranges::none_of(files_, [&](const DevFile& o) { return o.kind == k && o.name == name; })) return std::nullopt;
    return read_file(root_ / kDevKinds[std::size_t(k)].id / std::string(name));
}

// ---------------------------------------------------------------- the player's side
bool dev_is_private(std::string_view name) {
    const auto text = read_file("dev_share_private.txt");
    if (!text) return false;
    std::size_t at = 0;
    while (at < text->size()) {
        std::size_t end = text->find('\n', at);
        if (end == std::string::npos) end = text->size();
        std::string_view line(text->data() + at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
        if (!line.empty() && line.front() != '#' && line == name) return true;
    }
    return false;
}

std::vector<DevFile> dev_own_files() {
    std::vector<DevFile> out;
    std::error_code ec;
    const auto add = [&](DevKind k, std::string name, const fs::path& p) {
        if (!dev_name_problem(k, name).empty() || dev_is_private(name) || std::ranges::any_of(out, [&](const DevFile& o) { return o.kind == k && o.name == name; })) return;
        const std::uintmax_t size = fs::file_size(p, ec);
        if (ec) return;
        // (a file over the kind's limit stays in the list, unhashed: sending refuses it, a full sync moves it like any other)
        const auto bytes = size <= kDevKinds[std::size_t(k)].max_bytes ? read_file(p) : std::nullopt;
        out.push_back({k, std::move(name), std::uint32_t(std::min<std::uintmax_t>(size, 0xffff'ffffu)), bytes ? dev_hash(*bytes) : 0, {}, 0, p});
    };
    for (std::size_t k = 0; k < std::size_t(DevKind::Count); ++k)
        for (const char* dir : kDevKinds[k].dirs) {
            if (!dir) continue;
            std::vector<fs::path> found;  // (sorted: the same order on every system)
            for (const auto& e : fs::directory_iterator(dir, ec)) found.push_back(e.path());
            std::ranges::sort(found);
            for (const fs::path& p : found) {
                if (DevKind(k) == DevKind::Version) {  // versions/<name>/version.txt
                    if (fs::is_regular_file(p / "version.txt", ec)) add(DevKind::Version, p.filename().string() + ".txt", p / "version.txt");
                } else if (fs::is_regular_file(p, ec)) {
                    add(DevKind(k), p.filename().string(), p);
                }
            }
        }
    return out;
}

fs::path dev_new_path(DevKind k, std::string_view name) {
    const fs::path dir = kDevKinds[std::size_t(k)].dirs[0];
    if (k == DevKind::Version) return dir / std::string(name.substr(0, name.size() - 4)) / "version.txt";
    return dir / std::string(name);
}

fs::path dev_backup_dir() {
    char at[32] = {};
    const std::time_t now = std::time(nullptr);
    std::strftime(at, sizeof at, "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
    return fs::path("sync_backup") / at;
}

bool dev_to_backup(const fs::path& file, const fs::path& backup) {
    std::error_code ec;
    const fs::path to = backup / file.relative_path();
    fs::create_directories(to.parent_path(), ec);
    fs::rename(file, to, ec);
    if (!ec) return true;
    ec.clear();  // (another drive: a copy, then the original goes)
    if (!fs::copy_file(file, to, fs::copy_options::overwrite_existing, ec) || ec) return false;
    return fs::remove(file, ec);
}

}  // namespace em::net
