#pragma once
// [U-735] The maker, the offline collection and the server must agree on
// which filenames stay on this computer, including copies of private drafts.
#include <fstream>
#include <string>
#include <string_view>

namespace em::net {

inline bool dev_is_private(std::string_view name) {
    std::ifstream in("dev_share_private.txt");
    for (std::string line; std::getline(in, line);) {
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos || line[start] == '#') continue;
        if (std::string_view(line).substr(start, line.find_last_not_of(" \t\r") - start + 1) == name) return true;
    }
    return false;
}

inline bool dev_keep_private(std::string_view name) {
    if (name.empty() || name.find_first_of("\r\n/\\") != std::string_view::npos) return false;
    if (dev_is_private(name)) return true;
    std::ofstream out("dev_share_private.txt", std::ios::app);
    out << '\n' << name << '\n';
    out.close();
    return out && dev_is_private(name);
}

}  // namespace em::net
