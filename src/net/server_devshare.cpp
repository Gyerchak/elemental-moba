// [U-735] The shared development data on the server (server.cfg dev_share): the collection's list, uploads of the players' makers'
// files (Begin, one packet per file, End) and downloads (Get: one packet per file, then Done). Only in the lobby: while a match runs
// (or loads) everything is refused. Who sent each file is kept in the collection's index.
#include <enet/enet.h>
#undef near  // (Windows headers define these words)
#undef far

#include <algorithm>
#include <format>

#include "net/server.hpp"

namespace em::net {

void Server::dev_done(Player& p, DevOp op, DevRefuse why, int done, int refused, std::uint64_t bytes) {
    Writer w;
    w.put(Msg::DevShareInfo);
    w.put(DevOp::Done);
    w.put(op), w.put(why);
    w.put<std::uint16_t>(std::uint16_t(std::clamp(done, 0, 65'535))), w.put<std::uint16_t>(std::uint16_t(std::clamp(refused, 0, 65'535)));
    w.put<std::uint32_t>(std::uint32_t(std::min<std::uint64_t>(bytes, 0xffff'ffffu)));
    send(p.peer, w, true);
}

void Server::on_dev_share(Player& p, Reader& r) {
    const DevOp op = r.get<DevOp>();
    if (r.bad()) return;
    const DevRefuse why = !cfg_.dev_share ? DevRefuse::Off : world_ ? DevRefuse::Match : DevRefuse::Ok;
    const std::uint32_t file_max = std::uint32_t(cfg_.dev_share_file_kb) << 10;
    const std::uint64_t upload_max = std::uint64_t(cfg_.dev_share_upload_mb) << 20, total_max = std::uint64_t(cfg_.dev_share_total_mb) << 20;
    switch (op) {
        case DevOp::List: {
            if (why != DevRefuse::Ok) return dev_done(p, op, why, 0, 0, 0);
            Writer w;
            w.put(Msg::DevShareInfo);
            w.put(DevOp::List);
            const auto& all = dev_.files();
            w.put<std::uint16_t>(std::uint16_t(std::min(all.size(), kDevMaxFiles)));
            for (std::size_t i = 0; i < all.size() && i < kDevMaxFiles; ++i) {
                w.put(all[i].kind), w.str(all[i].name);
                w.put<std::uint32_t>(all[i].size), w.put<std::uint64_t>(all[i].hash);
                w.str(all[i].sender);
            }
            send(p.peer, w, true);
            break;
        }
        case DevOp::Begin: {
            const std::uint16_t n = r.get<std::uint16_t>();
            const std::uint32_t bytes = r.get<std::uint32_t>();
            if (r.bad()) return;
            p.dev_up = {};
            if (why != DevRefuse::Ok) return dev_done(p, op, why, 0, n, bytes);
            if (bytes > upload_max) return dev_done(p, op, DevRefuse::TooBig, 0, n, bytes);
            p.dev_up.open = true;
            break;
        }
        case DevOp::File: {
            const DevKind k = r.get<DevKind>();
            const std::string name = r.str(), bytes = r.long_str();
            if (r.bad() || !p.dev_up.open) return;  // (no upload open: End says so)
            p.dev_up.bytes += bytes.size();
            std::string e = why != DevRefuse::Ok ? "a match started"  // (the upload began in the lobby)
                            : p.dev_up.bytes > upload_max ? std::format("over the upload limit of {} MB", cfg_.dev_share_upload_mb)
                                                          : dev_.store(k, name, bytes, p.slot.name, file_max, total_max);
            if (e.empty()) ++p.dev_up.stored;
            else if (++p.dev_up.refused <= 8)  // why, for the first few (the count says how many in all)
                send_chat(Chat::System, "server", std::format("{}: {}", name.substr(0, 80), e), nullptr, &p);
            break;
        }
        case DevOp::End: {
            if (!p.dev_up.open) return dev_done(p, op, DevRefuse::NoUpload, 0, 0, 0);
            dev_done(p, op, why, p.dev_up.stored, p.dev_up.refused, p.dev_up.bytes);
            if (p.dev_up.stored)  // (everyone in the lobby sees that there is something new)
                send_chat(Chat::System, "server", std::format("{} shared {} development files", p.slot.name, p.dev_up.stored), nullptr, nullptr);
            p.dev_up = {};
            break;
        }
        case DevOp::Get: {
            std::vector<std::pair<DevKind, std::string>> want(std::min<std::size_t>(r.get<std::uint16_t>(), kDevMaxFiles));
            for (auto& [k, name] : want) k = r.get<DevKind>(), name = r.str();
            if (r.bad()) return;
            if (why != DevRefuse::Ok) return dev_done(p, op, why, 0, int(want.size()), 0);
            std::uint64_t sent_bytes = 0;  // at most one upload's worth per Get (the client asks again for the rest)
            int sent = 0, left = 0;
            for (const auto& [k, name] : want) {
                const auto it = std::ranges::find_if(dev_.files(), [&](const DevFile& f) { return f.kind == k && f.name == name; });
                const auto bytes = sent_bytes < upload_max && it != dev_.files().end() ? dev_.read(k, name) : std::nullopt;
                if (!bytes) {
                    ++left;
                    continue;
                }
                Writer w;  // one packet per file (a map can be big)
                w.put(Msg::DevShareInfo);
                w.put(DevOp::File);
                w.put(k), w.str(name), w.str(it->sender);
                w.long_str(*bytes);
                send(p.peer, w, true);
                sent_bytes += bytes->size(), ++sent;
            }
            dev_done(p, op, DevRefuse::Ok, sent, left, sent_bytes);
            break;
        }
        case DevOp::Done: break;
    }
}

}  // namespace em::net
