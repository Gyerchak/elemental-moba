#include "client/app.hpp"
#include "client/locale.hpp"
#include "client/presentation.hpp"

#include <algorithm>
#include <format>

namespace em {
using namespace gfx;
namespace {
namespace fs = std::filesystem;
struct Guide {
    const char *title, *folder, *instructions, *example;
};
constexpr Guide guide[] = {
    {"Champion maker","custom_champions","One .champ text file per champion. Give it a unique name.","name = Ember   /   element = Fire"},
    {"Map maker","custom_maps","Save a .emap in Map maker. Keep its EMAP1 header and binary cells.","custom_maps/island.emap"},
    {"Item maker","versions","Add item properties to <version>/version.txt, one per line.","item.Long Spear.cost = 400"},
    {"Loadout maker","versions","Use setup, kind, name and property in <version>/version.txt.","setup.mastery.Sparks.value = +20%"},
    {"Unit maker","versions","Use a unit name and a percentage in <version>/version.txt.","unit.Ranged Minion.hp = 150"},
    {"Skills","custom_makers/skills","Save a .skill with a name and a template. Reference it by name in a .champ.","skill = @bolt   /   name = Spark Bolt"},
    {"Resource packs","resourcepacks","Use a folder per pack. Add pack.txt and put champions in champions_data/.","my-pack/pack.txt   ·   my-pack/champions_data/ember.champ"},
    {"OwnGames","versions/own_games","Create a game first. Edit its game.cfg and each version’s match.cfg.","my-game/versions/v1/match.cfg"},
};
bool open_folder(const Guide& row) {
    std::error_code ec;
    fs::path path = std::string_view(row.folder) == "versions/own_games" ? games::home() : fs::current_path(ec);
    if (ec) return false;
    for (const auto& part : fs::path(row.folder)) {
        path /= part;
        if (!fs::is_directory(fs::symlink_status(path,ec)) && !fs::create_directory(path,ec)) return false;
    }
    const auto raw = path.generic_u8string();
    std::string url = "file://";
    if (!raw.starts_with(u8"/")) url += '/';
    for (unsigned char c : raw) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            std::string_view("/:-_.~").find(char(c)) != std::string_view::npos) url += char(c);
        else url += std::format("%{:02X}",c);
    }
    return SDL_OpenURL(url.c_str());
}
}  // namespace

void App::refresh_sets() {
    auto updated = creator::list();
    for (auto& set : updated) {
        const auto old = std::ranges::find(creator_sets_,set.name,&creator::Set::name);
        set.selected = old != creator_sets_.end() && old->selected;
    }
    creator_sets_ = std::move(updated);
}

void App::open_creators(bool guide_view) {
    creator_guide_ = guide_view;
    creator_page_ = 0;
    creator_patch_ = false;
    creator_sets_.clear();
    if (!guide_view) refresh_sets();
    games_name_.clear();
    games_note_.clear();
    refresh_games("");
    back_ = Screen::Menu;
    go(Screen::GameCreators);
}

void App::game_creators() {
    int w = 0, h = 0;
    screen_size(ren_,&w,&h);
    const float width = std::min(float(w)-48,1120.f), height = std::min(float(h)-32,660.f);
    const float x = (w-width)/2, top = (h-height)/2, y = top+72, bottom = top+height-42;
    const auto paper = chrome::paper, mint = chrome::jade, muted = chrome::soft;
    fill_rect(ren_,0,0,float(w),float(h),{6,15,24,222});
    display_text(ren_,x,top,tr(creator_guide_ ? "Create else" : "Game Creators"),width-344,chrome::brass,32);
    text_fit(ren_,x,top+43,creator_guide_ ? tr("Use UTF-8 text. In examples, a slash between assignments means a new line.")
                                          : tr("Combine saved sets in a new game or a new version of an existing game."),width-340,muted,1.1f);
    if (button(ren_,ui_,x+width-326,top+9,186,35,tr(creator_guide_ ? "Game Creators" : "Create else"))) {
        creator_guide_ = !creator_guide_;
        if (!creator_guide_) refresh_sets();
        games_note_.clear();
        ui_.focus = -1;
        return;
    }
    if (button(ren_,ui_,x+width-132,top+9,132,35,tr("Back"))) return go(Screen::Menu);
    if (creator_guide_) {
        chrome::sheet(ren_,x,y,width,bottom-y);
        const float row = (bottom-y-12)/std::size(guide);
        for (std::size_t i = 0; i < std::size(guide); ++i) {
            const auto& g = guide[i];
            const float yy = y+6+i*row;
            if (i) chrome::rule(ren_,x+14,yy,width-28);
            text_fit(ren_,x+18,yy+row/2-7,tr(g.title),188,mint,1.25f);
            text_fit(ren_,x+213,yy+row/2-18,tr(g.instructions),width-408,paper,1.05f);
            text_fit(ren_,x+213,yy+row/2+5,g.example,width-408,muted);
            if (button(ren_,ui_,x+width-174,yy+row/2-17,156,34,tr("Open folder")))
                games_note_ = open_folder(g) ? g.folder : tr("Could not open the folder.") + "  " + g.folder;
        }
    } else {
        const float left = width*.55f, rx = x+left+32, rw = width-left-50;
        chrome::sheet(ren_,x,y,left,bottom-y);
        chrome::sheet(ren_,rx-18,y,rw+36,bottom-y);
        const int count = int(std::ranges::count(creator_sets_,true,&creator::Set::selected));
        display_text(ren_,x+18,y+13,tr("Saved sets"),left-192,paper,24);
        text_fit(ren_,x+left-162,y+20,trf("Selected · {}",count),144,mint,1.1f);
        const int rows = std::max(1,int((bottom-y-112)/48)), pages = std::max(1,(int(creator_sets_.size())+rows-1)/rows);
        creator_page_ = std::clamp(creator_page_ - int(ui_.wheel),0,pages-1);
        for (int i = 0; i < rows && creator_page_*rows+i < int(creator_sets_.size()); ++i) {
            auto& entry = creator_sets_[std::size_t(creator_page_*rows+i)];
            const auto label = std::format("{}   {}    ·    {}  ({})",entry.selected ? "[x]" : "[ ]",entry.name,tr(creator::labels[int(entry.kind)]),entry.count);
            if (button(ren_,ui_,x+16,y+56+i*48,left-32,41,label,entry.selected)) {
                entry.selected = !entry.selected;
                games_note_.clear();
            }
        }
        if (creator_sets_.empty()) {
            display_text(ren_,x+22,y+114,tr("Create your first set"),left-44,mint,22);
            text_fit(ren_,x+22,y+166,tr("1. Open a maker on the right and save your work."),left-44,paper,1.15f);
            text_fit(ren_,x+22,y+201,tr("2. Choose Create set and select the entries to include."),left-44,paper,1.15f);
            text_fit(ren_,x+22,y+236,tr("3. Name the set, save it and return here."),left-44,paper,1.15f);
        }
        if (button(ren_,ui_,x+16,bottom-49,42,32,"<",false,creator_page_>0)) --creator_page_;
        if (button(ren_,ui_,x+64,bottom-49,42,32,">",false,creator_page_+1<pages)) ++creator_page_;
        text_fit(ren_,x+124,bottom-39,std::format("{} / {}",creator_page_+1,pages),148,muted);
        if (button(ren_,ui_,x+left-146,bottom-49,130,32,tr("Refresh"))) refresh_sets();
        display_text(ren_,rx,y+13,tr("Create set"),rw,paper,24);
        const float half = (rw-8)/2;
        for (int i = 0; i < 5; ++i)
            if (button(ren_,ui_,rx+(i%2)*(half+8),y+53+(i/2)*42,i==4 ? rw : half,35,tr(creator::labels[i]),false,!server_))
                open_maker_ = i+1;
        chrome::rule(ren_,rx,y+189,rw);
        const auto* base = games_index_ < 0 ? nullptr : &games_[std::size_t(games_index_)];
        const auto& versions=base ? base->versions : standard_game_.versions;
        const auto* from=base || !games::active().enabled() ? &versions[std::size_t(games_version_)] : nullptr;
        if (base && button(ren_,ui_,rx+half+8,y+204,half,36,tr("Patch"),creator_patch_))
            creator_patch_=!creator_patch_;
        if (button(ren_,ui_,rx,y+204,base ? half : rw,36,base ? base->name : tr("New game"),false,!games_.empty())) {
            if (++games_index_ >= int(games_.size())) games_index_ = -1;
            games_version_ = 0;
            games_note_.clear();
            return;
        }
        if (from && button(ren_,ui_,rx,y+248,rw,34,trf("Season {}",from->season) + "  ·  " + loc::version_label(*from),false,versions.size()>1))
            games_version_ = (games_version_+1)%int(versions.size());
        text_field(ren_,ui_,844,rx,y+322,rw,games_name_,base ? creator_patch_ ? tr("Patch name") : tr("Version name") : tr("Game name"),false,64);
        text_fit(ren_,rx,bottom-105,tr("Maps are shared across versions. The first map becomes the default."),rw,muted);
        text_fit(ren_,rx,bottom-80,tr("Review mode, packs and rules in OwnGames after saving."),rw,muted);
        if (button(ren_,ui_,rx,bottom-56,rw,41,tr(base ? creator_patch_ ? "Create patch" : "Create version" : "Create game"),true,count && !games_name_.empty() && !server_)) {
            games::Launch launch;
            const auto error = creator::compose(creator_sets_,games_name_,base,from,launch,base && creator_patch_);
            if (error.empty()) {
                games_route_ = games::Route::Menu;
                games_scroll_ = 0;
                refresh_games(launch.game,launch.version);
                games_note_ = tr("Saved");
                go(Screen::OwnGames);
                return;
            }
            games_note_ = tr(error);
        }
    }
    text_fit(ren_,x,bottom+16,server_ && !creator_guide_ ? tr("Stop the server before switching games.") : games_note_,width,chrome::brass,1.15f);
}
}  // namespace em
