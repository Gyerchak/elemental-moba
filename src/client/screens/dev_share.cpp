// [U-735] The lobby's "Shared data" panel (a server with dev_share on): send my makers' files to the server's collection, download
// what I do not have (nothing of mine is overwritten or deleted), or make my makers' folders equal to the collection (behind a warning:
// my files that are replaced or not in it move to sync_backup/<date>_<time>/). Only while no match runs. The work: NetClient::dev_start.
#include <algorithm>
#include <format>

#include "client/app.hpp"
#include "client/locale.hpp"

namespace em {

using namespace gfx;

// every frame in the lobby: a job that just finished switches on the champions that came (my own champions list) and says so
void App::dev_share_done() {
    const NetClient::DevStatus& d = net_.dev;
    if (dev_seen_ == d.seq) return;
    dev_seen_ = d.seq;
    if (d.last == NetClient::DevJob::None) return;  // (a new connection starts counting again)
    if (dev_open_) net_.dev_list();  // (what the collection holds now)
    bool changed = false;
    for (const std::string& f : d.new_champions)
        if (std::ranges::find(set_.custom_champions, f) == set_.custom_champions.end()) set_.custom_champions.push_back(f), changed = true;
    if (changed) set_.save();
    status_ = d.why == net::DevRefuse::Ok ? tr("Shared data: done") : tr("Shared data: the server said no");
}

void App::dev_share_panel(float x, float y, float w, float h) {
    using Job = NetClient::DevJob;
    const NetClient::DevStatus& d = net_.dev;
    fill_rect(ren_, x, y, w, h, {12, 12, 20, 240});
    rect(ren_, x, y, w, h, {150, 130, 90});
    text(ren_, x + 8, y + 6, fit_text(tr("Shared development data"), w - 40, 1.5f), {255, 220, 140}, 1.5f);
    if (button(ren_, ui_, x + w - 26, y + 4, 22, 20, "X")) dev_open_ = false, dev_confirm_ = false;
    float ly = y + 30;
    const auto para = [&](const std::string& s, Rgba c) {  // wrapped, never cut
        for (const std::string& l : wrap_lines(s, w - 16)) text(ren_, x + 8, ly, l, c), ly += 14;
        ly += 4;
    };
    para(tr("Your makers' files (champions, saved skills, own types, maps, the item / unit / loadout makers' versions) and this server's collection of them."), {170, 175, 195});
    // the collection as listed last: how many files of each kind, who sent the newest
    if (d.listed) {
        std::string kinds;
        for (std::size_t k = 0; k < std::size(net::kDevKinds); ++k) {
            const auto n = std::ranges::count_if(d.list, [&](const net::DevFile& f) { return f.kind == net::DevKind(k); });
            if (n) kinds += std::format("{}{} {}", kinds.empty() ? "" : ", ", tr(net::kDevKinds[k].id), n);  // ("champions 3": no "1 skills")
        }
        para(kinds.empty() ? tr("The collection is empty.") : trf("In the collection: {}", kinds), {220, 225, 235});
    }
    const bool free = net_.state == NetClient::State::Lobby && !net_.lobby_in_match && d.job == Job::None;
    if (!free && d.job == Job::None) para(tr("Only in the lobby while no match runs."), {255, 170, 120});
    // the three jobs, each with what it does
    const auto job = [&](Job j, const std::string& label, const std::string& what, bool warn) {
        if (button(ren_, ui_, x + 8, ly, w - 16, 28, fit_text(d.job == j ? tr("Working…") : label, w - 26), d.job == j || warn, free && !dev_confirm_)) {
            if (j == Job::Full) dev_confirm_ = true;
            else net_.dev_start(j);
        }
        ly += 32;
        para(what, {150, 155, 175});
    };
    const auto mb = [](std::uint32_t b) { return b % (1u << 20) ? std::format("{:.1f}", b / 1048576.0) : std::format("{}", b >> 20); };  // (16000 KB: 15.6)
    job(Job::Send, tr("Send my makers' data"), trf("New and changed files go to the collection (the same ones are skipped). At most {} MB at once, {} MB a file.",
                                                   mb(net_.dev_upload_max), mb(net_.dev_file_max)), false);
    job(Job::Missing, tr("Download missing (keep my files)"), tr("Adds only the files you do not have. Nothing of yours is overwritten or deleted."), false);
    job(Job::Full, tr("Full sync…"), tr("Your makers' folders become the collection. Asks first."), true);
    // the result of the last job (or the one running)
    if (d.job != Job::None) {
        para(tr("Working… (big files take a while)"), {255, 230, 150});
    } else if (d.last != Job::None) {
        static constexpr const char* kWhy[] = {"", "this server does not share development data", "a match is running", "over the server's upload limit",
                                               "the server's collection is full", "the upload was not started"};
        if (d.why != net::DevRefuse::Ok) para(trf("Refused: {}", tr(kWhy[std::min<std::size_t>(std::size_t(d.why), std::size(kWhy) - 1)])), {255, 150, 120});
        else if (d.last == Job::Send) para(trf("Sent {} files ({} KB); {} already the same; {} refused.", d.files, d.bytes >> 10, d.same, d.refused), {160, 230, 160});
        else para(trf("Downloaded {} files ({} KB); {} already the same; {} not got; {} not written.", d.files, d.bytes >> 10, d.same, d.refused, d.failed), {160, 230, 160});
        if (!d.backup.empty()) para(trf("{} of your files were moved to {}", d.backed, d.backup), {255, 220, 140});
        if (d.files > 0 && d.last != Job::Send) para(tr("Champions and maps that came are used after you leave this server; saved skills and types after a restart."), {170, 175, 195});
    }
    // the warning before a full sync: nothing is deleted, but my makers' data as it is now is replaced
    if (dev_confirm_) {
        const float cy = std::min(ly + 4, y + h - 150), ch = y + h - 8 - cy;
        fill_rect(ren_, x + 4, cy, w - 8, ch, {40, 16, 14, 250});
        rect(ren_, x + 4, cy, w - 8, ch, {255, 120, 90});
        ly = cy + 6;
        para(tr("FULL SYNC: your own makers' data will be lost from its folders. Files the collection does not have, and yours that differ from it, are moved to sync_backup/<date>_<time>/ (not deleted); then the collection's files are written."), {255, 200, 180});
        if (button(ren_, ui_, x + 12, y + h - 42, (w - 32) * 0.6f, 30, fit_text(tr("Back up and sync"), (w - 32) * 0.6f - 10), true, free))
            dev_confirm_ = false, net_.dev_start(Job::Full);
        if (button(ren_, ui_, x + 20 + (w - 32) * 0.6f, y + h - 42, (w - 32) * 0.4f, 30, tr("Cancel"))) dev_confirm_ = false;
    }
}

}  // namespace em
