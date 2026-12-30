#include "client/app.hpp"
#include "client/locale.hpp"
#include "client/presentation.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/packs.hpp"
#include "game/versions.hpp"

#include <algorithm>
#include <charconv>
#include <format>

namespace em {
using namespace gfx;
using loc::tr;
using loc::trf;

namespace {
void order_seasons(games::Game& game) {
    const auto season_number = [](std::string_view season) {
        unsigned number = 0;
        const auto [end, error] = std::from_chars(season.data(), season.data() + season.size(), number);
        if (error == std::errc{} && end == season.data() + season.size())
            return std::pair{false, number};
        return std::pair{true, 0u};
    };
    // Keep the catalogue's order within each season, and among named seasons.
    std::ranges::stable_sort(game.versions, {}, [&](const games::Version& v) {
        return season_number(v.season);
    });
}
} // namespace

void App::refresh_games(std::string_view game, std::string_view version) {
    // IDs may come from the old list.
    const std::string id(game), v(version);
    games_ = games::list();
    for (auto& entry : games_) order_seasons(entry);
    const auto it = std::ranges::find(games_, id, &games::Game::id);
    games_index_ = it == games_.end() ? -1 : int(it - games_.begin());
    standard_game_.name="Elemental MOBA";
    standard_game_.default_version=games::active().enabled() ? kOfficialVersion : set_.version;
    standard_game_.versions=games::catalog(games::home() / "versions",true);
    order_seasons(standard_game_);
    const auto& selected=it==games_.end() ? standard_game_ : *it;
    const auto desired=std::ranges::find(selected.versions,v.empty() ? selected.default_version : v,&games::Version::id);
    games_version_=desired==selected.versions.end() ? 0 : int(desired-selected.versions.begin());
    games_form_ = 0;
    ui_.focus = -1;
}

void App::open_games(games::Route route) {
    if (server_) {
        status_ = tr("Stop the server before switching games.");
        return;
    }
    games_route_ = route;
    games_note_.clear();
    games_scroll_ = 0;
    refresh_games(games::active().game.id, games::active().version.id);
    if (games_index_ < 0 && !games_.empty() && route != games::Route::Host && route != games::Route::Server) {
        games_index_=0;
        const auto& g=games_.front();
        games_version_=int(std::ranges::find(g.versions,g.default_version,&games::Version::id)-g.versions.begin());
    }
    back_ = screen_ == Screen::OwnGames ? Screen::Menu : screen_;
    go(Screen::OwnGames);
}

void App::open_build(const games::Launch& launch) {
    if (server_) {
        games_note_ = tr("Stop the server before switching games.");
        return;
    }
    const auto& active = games::active();
    if (games_modified_ || launch.game != active.game.id || (active.enabled() && launch.version != active.version.id)) {
        next_game_ = launch;
        quit_ = true;
        return;
    }
    if (!active.enabled() && !launch.version.empty() && launch.version!=set_.version) {
        if (auto error=apply_version(launch.version); !error.empty()) {
            games_note_=error;
            apply_version(set_.version);
            return;
        }
        set_.version=launch.version;
        set_.save();
    }
    back_ = Screen::Menu;
    switch (launch.route) {
    case games::Route::Practice: return start_practice(false, false, active.enabled() ? active.version.preset : "");
    case games::Route::Hollow: return start_practice(false, false, "hollow_altars");
    case games::Route::Host: return go(Screen::HostMatch);
    case games::Route::Server: return go(Screen::HostServer);
    case games::Route::Join: return go(Screen::Multiplayer);
    case games::Route::Menu: return go(Screen::Menu);
    }
}

void App::own_games() {
    int w = 0, h = 0;
    screen_size(ren_, &w, &h);
    const float width = std::min(float(w) - 48, 1130.f), x = (w - width) / 2;
    const bool short_window = h < 480;
    const float top = std::max(16.f,(h-684.f)/2), bottom = std::min(float(h)-20, top+655);
    const float rail = std::clamp(width * .29f, 230.f, 326.f);
    const float y = top + (short_window ? 55 : 74), end = bottom - (short_window ? 35 : 59);
    const float rx = x + rail + 33, rw = width - rail - 52;
    constexpr Rgba paper{242,237,221}, gold{242,194,122}, mint{123,220,192}, muted{164,187,198};
    fill_rect(ren_,0,0,float(w),float(h),{6,15,24,222});
    display_text(ren_,x,top,tr("OwnGames"),width-230,gold,32);
    text_fit(ren_,x,top+43,tr("Choose a game and the version to use for this match."),width-230,muted,1.12f);
    if (button(ren_,ui_,x+width-148,top+7,148,34,tr("Back"))) {
        const auto previous=back_;
        back_=Screen::Menu;
        go(previous);
        return;
    }
    chrome::sheet(ren_,x,y,rail,end-y);
    chrome::sheet(ren_,rx-18,y,rw+36,end-y);
    const bool base_shortcut = short_window && games_index_ < 0 && !games_form_;
    const float step = short_window ? 42.f : 60.f, list_y = y+42;
    const float list_h = end-list_y-(base_shortcut ? 74 : short_window ? 43 : 61);
    text_fit(ren_,x+14,y+16,tr("Installed games"),rail-29,mint,1.12f);
    const float limit = std::max(0.f,(games_.size()+1)*step-list_h);
    const bool over = hover(ui_,x,list_y,rail,list_h);
    games_scroll_ = std::clamp(games_scroll_ - (over ? ui_.wheel*step : 0),0.f,limit);
    const SDL_Rect clip{int(x),int(list_y),int(rail),int(list_h)};
    SDL_SetRenderClipRect(ren_,&clip);
    for (int i = -1; i < int(games_.size()); ++i) {
        const float row = list_y+(i+1)*step-games_scroll_;
        if (row+step <= list_y || row >= list_y+list_h) continue;
        const bool current = i==games_index_, hot = over && hover(ui_,x+6,row,rail-12,step-4);
        const auto* item = i < 0 ? nullptr : &games_[std::size_t(i)];
        if (current || hot) fill_rect(ren_,x+6,row,rail-12,step-4,current ? Rgba{26,63,67} : Rgba{31,53,66});
        if (current) fill_rect(ren_,x+6,row,3,step-4,mint);
        text_fit(ren_,x+18,row+10,item ? item->name : "Elemental MOBA",rail-35,current ? mint : paper,1.36f);
        const auto sub = item ? trf("Versions · {}",item->versions.size()) : tr("Base game");
        text_fit(ren_,x+18,row+(short_window ? 25 : 34),sub,rail-35,muted);
        if (hot && ui_.clicked) {
            games_index_=i;
            const auto& list=item ? *item : standard_game_;
            const auto found=std::ranges::find(list.versions,list.default_version,&games::Version::id);
            games_version_=found==list.versions.end() ? 0 : int(found-list.versions.begin());
            games_form_=0; ui_.clicked=false; ui_.focus=-1; games_note_.clear();
        }
    }
    SDL_SetRenderClipRect(ren_,nullptr);
    chrome::scroll_mark(ren_,x+rail-5,list_y,list_h,games_scroll_,limit);
    const bool standard=games_index_<0;
    const auto& game=standard ? standard_game_ : games_[std::size_t(games_index_)];
    const auto& v=game.versions[std::size_t(games_version_)];
    if (base_shortcut && button(ren_,ui_,x+12,end-69,rail-24,28,"3v3 · Hollow Altars")) {
        open_build({game.id,v.id,games::Route::Hollow});
        return;
    }
    const float left_button_y = end-(short_window ? 35 : 48);
    if (button(ren_,ui_,x+12,left_button_y,rail-24,short_window ? 28 : 35,tr("+ New game"))) {
        games_form_=1;
        games_edit_={};
        games_edit_.id = games::active().enabled() ? kOfficialVersion : standard ? v.id : set_.version;
        if (standard && !games::active().enabled()) games_edit_.season=v.season;
        games_edit_.packs = games::active().enabled() ? "" : default_lobby_packs();
        games_name_.clear(); games_note_.clear(); ui_.focus=840;
    }
    float yy=y+12;
    const bool compact=end-y<464;
    const auto heading = [&](std::string_view s) {
        display_text(ren_,rx,yy,s,rw,paper,short_window ? 23 : 28);
        yy+=short_window ? 28 : compact ? 34 : 43;
    };
    if (games_form_) {
        const bool patch=games_form_==4 || (games_form_==3 && !v.patch.empty());
        auto& e=games_edit_;
        heading(games_form_==1 ? tr("New game") : games_form_==2 ? tr("New version") :
                games_form_==4 ? tr("New patch") : patch ? tr("Edit patch") : tr("Edit version"));
        const float gap=short_window ? 35 : compact ? 40 : 47;
        const auto base=games_form_==1 ? e.id : games_form_==3 ? v.base : v.id;
        text_fit(ren_,rx,yy,tr("Base version")+"  ·  "+base,rw,muted);
        yy+=short_window ? 18 : compact ? 20 : 29;
        const auto prompt=games_form_==1 ? tr("Game name") : patch ? tr("Patch name") : tr("Version name");
        text_field(ren_,ui_,840,rx,yy,rw*.61f,games_name_,prompt,false,64);
        text_fit(ren_,rx+rw*.63f,yy+11,tr("Season"),rw*.15f,mint);
        text_field(ren_,ui_,843,rx+rw*.79f,yy,rw*.21f,e.season,tr("Season"),false,24);
        yy+=gap;
        if (!standard || games_form_==1) {
            const auto presets=mode_presets();
            const int chosen=std::max(0,mode_preset_index(e.preset));
            const float paired_width = short_window ? (rw-8)/2 : rw;
            const float control_height = short_window ? 29 : 34;
            if (button(ren_,ui_,rx,yy,paired_width,control_height,tr("Mode") + "   ·   " + tr(presets[std::size_t(chosen)].name))) {
                const auto& next=presets[std::size_t(chosen+1)%presets.size()];
                e.preset=next.id;
                if (!next.map.empty()) e.map=next.map;
            }
            if (!short_window) yy+=gap;
            const float adjacent_x = short_window ? rx+paired_width+8 : rx;
            const int mi=map_index(e.map);
            const auto label=mi>=0 ? tr(map_at(mi).name) : e.map;
            if (button(ren_,ui_,adjacent_x,yy,paired_width,control_height,tr("Map")+"   ·   "+label,false,presets[std::size_t(chosen)].map.empty()))
                e.map=map_at((mi+1)%int(maps().size())).id;
            yy+=gap;
            if (button(ren_,ui_,rx,yy,paired_width,control_height,tr("Systems")+"   ·   "+tr(kRuleSetNames[e.systems])))
                e.systems=(e.systems+1)%int(RuleSet::Count);
            if (!short_window) yy+=gap;
            text_field(ren_,ui_,841,adjacent_x,yy,paired_width,e.packs,tr("Resource packs in priority order"),false,230);
            yy+=gap;
        }
        text_field(ren_,ui_,842,rx,yy,rw,e.description,tr("Description"),false,210);
        yy+=gap;
        if (yy<end-72) text_fit(ren_,rx,yy,patch ? tr("Only changes are saved. Unchanged settings follow the base version.") :
            tr("Each version has its own rules. Maps and packs are shared within a game."),rw,muted);
        const float save_y = end-(short_window ? 34 : 53), save_height = short_window ? 29 : 36;
        if (button(ren_,ui_,rx,save_y,rw*.49f,save_height,tr("Cancel"))) { games_form_=0; ui_.focus=-1; }
        if (button(ren_,ui_,rx+rw*.51f,save_y,rw*.49f,save_height,tr("Save"),true,!games_name_.empty() && !e.season.empty())) {
            std::string id,error,gid=game.id;
            e.name=games_name_;
            if (e.season.find_first_not_of(" \t")==e.season.npos || e.season.contains('#') ||
                (patch && games_name_.contains('#'))) {
                games_note_=tr("Check season and patch names.");
                return;
            }
            if (standard && games_form_!=1 && e.description.contains('#')) {
                games_note_=tr("Check description.");
                return;
            }
            if (games_form_==1) {
                error=games::create(games_name_,e,gid);
                id="v1";
            } else {
                id=e.id;
                if (games_form_==2) error=games::add_version(game,v,games_name_,id);
                if (games_form_==4) error=games::add_patch(game,v,games_name_,id);
                if (error.empty()) {
                    e.id=id;
                    e.patch=patch ? games_name_ : "";
                    error=games::configure(game,e);
                }
            }
            if (error.empty()) {
                if (games_form_==3 && gid==games::active().game.id) games_modified_=true;
                refresh_games(gid,id);
                games_note_=tr("Saved");
            } else games_note_=tr(error);
        }
    } else {
        heading(game.name);
        const auto action = [&](games::Route route) { open_build({game.id,v.id,route}); };
        const auto picker=[&](const std::string& label,bool season) {
            const auto prev=games::step_version(game.versions,games_version_,-1,season);
            const auto next=games::step_version(game.versions,games_version_,1,season);
            const bool enabled=prev!=std::size_t(games_version_);
            const float arrow_height = short_window ? 27 : 34;
            const bool left=button(ren_,ui_,rx,yy,40,arrow_height,"<",false,enabled);
            const bool right=button(ren_,ui_,rx+rw-40,yy,40,arrow_height,">",false,enabled);
            text_fit(ren_,rx+52,yy+(short_window ? 6 : 10),label,rw-104,season ? gold : paper,1.22f);
            yy+=short_window ? 31 : compact ? 37 : 43;
            if (!left && !right) return false;
            games_version_=int(left ? prev : next);
            games_note_.clear();
            return true;
        };
        auto version = loc::version_label(v);
        if (!standard && !v.patch.empty())
            version = tr(v.name) + "  ·  " + trf("Patch {}",v.patch);
        if (picker(trf("Season {}",v.season),true) || picker(version,false)) return;
        if (!short_window && (!compact || !standard)) {
            text_fit(ren_,rx,yy,v.description.empty() ? game.description : v.description,rw,muted);
            yy+=compact ? 20 : 33;
        }
        if (!short_window && standard) {
            if (button(ren_,ui_,rx,yy,rw,32,"3v3 · Hollow Altars")) return action(games::Route::Hollow);
            yy+=compact ? 37 : 53;
        } else if (!short_window) {
            const int preset=mode_preset_index(v.preset);
            const auto mode=game.editions ? game.name : preset>=0 ? tr(mode_presets()[std::size_t(preset)].name) : v.preset;
            text_fit(ren_,rx,yy,mode+"   ·   "+tr(kRuleSetNames[v.systems])+"   ·   "+v.map,rw,paper,1.08f);
            yy+=compact ? 22 : 31;
            if (!compact) {
                text_fit(ren_,rx,yy,tr("Resource packs")+"   ·   "+(v.packs.empty() ? tr("Default") : v.packs),rw,muted);
                yy+=38;
            }
        }
        const float half=(rw-8)/2, edit_height = short_window ? 28 : 32;
        const bool primary=game.default_version==v.id;
        if (button(ren_,ui_,rx,yy,half,edit_height,primary ? tr("Default") : tr("Make default"),primary,!primary && (!standard || !games::active().enabled()))) {
            if (standard) {
                games_note_.clear();
                if (auto error=apply_version(v.id); !error.empty()) { games_note_=error; apply_version(set_.version); return; }
                set_.version=v.id;
                set_.save();
            } else games_note_=games::select_default(game,v.id);
            if (games_note_.empty()) refresh_games(game.id,v.id);
            return;
        }
        const bool edit=button(ren_,ui_,rx+half+8,yy,half,edit_height,v.patch.empty() ? tr("Edit version") : tr("Edit patch"),false,v.id!=kOfficialVersion);
        yy+=short_window ? 31 : compact ? 36 : 42;
        const bool copy=button(ren_,ui_,rx,yy,half,edit_height,tr("+ New version"));
        const bool patch=button(ren_,ui_,rx+half+8,yy,half,edit_height,tr("+ New patch"));
        if (edit || copy || patch) {
            games_form_=edit ? 3 : copy ? 2 : 4;
            games_edit_=v;
            if (patch && standard) games_edit_.description.clear();
            games_name_=edit ? (v.patch.empty() ? v.name : v.patch) : "";
            ui_.focus=840;
            games_note_.clear();
        }
        const float bw=(rw-9)/2, action_height = short_window ? 29 : 39;
        const float first_action_y = end-(short_window ? 68 : 109);
        const float second_action_y = end-(short_window ? 34 : 60);
        if (button(ren_,ui_,rx,first_action_y,bw,action_height,tr("Practice"),games_route_==games::Route::Practice || games_route_==games::Route::Menu)) return action(games::Route::Practice);
        if (button(ren_,ui_,rx+bw+9,first_action_y,bw,action_height,tr("Join a server"),games_route_==games::Route::Join)) return action(games::Route::Join);
        if (button(ren_,ui_,rx,second_action_y,bw,action_height,tr("Host a match"),games_route_==games::Route::Host)) return action(games::Route::Host);
        if (button(ren_,ui_,rx+bw+9,second_action_y,bw,action_height,tr("Host a server"),games_route_==games::Route::Server)) return action(games::Route::Server);
    }
    const auto path = standard ? "versions/"+v.id : std::format("versions/own_games/{}/versions/{}",game.id,v.id);
    text_fit(ren_,x,bottom-(short_window ? 21 : 35),games_note_.empty() ? path : games_note_,width-174,games_note_.empty() ? muted : gold);
    if (button(ren_,ui_,x+width-144,bottom-(short_window ? 28 : 48),144,short_window ? 25 : 31,tr("Refresh"))) refresh_games(game.id,v.id);
}

} // namespace em
