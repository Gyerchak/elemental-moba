#include "client/app.hpp"
#include "client/locale.hpp"
#include "client/presentation.hpp"
#include "game/match/maps.hpp"
#include "game/match/modes.hpp"
#include "game/packs.hpp"
#include "game/versions.hpp"

#include <algorithm>
#include <format>

namespace em {
using namespace gfx;
using loc::tr;
using loc::trf;

void App::refresh_games(std::string_view game, std::string_view version) {
    // IDs may come from the old list.
    const std::string id(game), v(version);
    games_ = games::list();
    const auto it = std::ranges::find(games_, id, &games::Game::id);
    games_index_ = it == games_.end() ? -1 : int(it - games_.begin());
    games_version_ = 0;
    if (it != games_.end()) {
        const auto desired = std::ranges::find(it->versions, v.empty() ? it->default_version : v, &games::Version::id);
        if (desired != it->versions.end()) games_version_ = int(desired - it->versions.begin());
    }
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
    if (launch.game != active.game.id || (active.enabled() && launch.version != active.version.id)) {
        next_game_ = launch;
        quit_ = true;
        return;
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
    const float top = std::max(16.f,(h-684.f)/2), bottom = std::min(float(h)-20, top+655);
    const float rail = std::clamp(width * .29f, 230.f, 326.f), y = top + 74, end = bottom - 59;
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
    const float step = 60, list_y = y+42, list_h = end-list_y-61;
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
        text_fit(ren_,x+18,row+34,sub,rail-35,muted);
        if (hot && ui_.clicked) {
            games_index_=i;
            games_version_=item ? int(std::ranges::find(item->versions,item->default_version,&games::Version::id)-item->versions.begin()) : 0;
            games_form_=0; ui_.clicked=false; ui_.focus=-1; games_note_.clear();
        }
    }
    SDL_SetRenderClipRect(ren_,nullptr);
    chrome::scroll_mark(ren_,x+rail-5,list_y,list_h,games_scroll_,limit);
    if (button(ren_,ui_,x+12,end-48,rail-24,35,tr("+ New game"))) {
        games_form_=1;
        games_edit_={};
        games_edit_.id = games::active().enabled() ? kOfficialVersion : set_.version;
        games_edit_.packs = games::active().enabled() ? "" : default_lobby_packs();
        games_name_.clear(); games_note_.clear(); ui_.focus=840;
    }
    const auto* game = games_index_<0 ? nullptr : &games_[std::size_t(games_index_)];
    const auto* v = game ? &game->versions[std::size_t(games_version_)] : nullptr;
    float yy=y+18;
    const auto heading = [&](std::string_view s) { display_text(ren_,rx,yy,s,rw,paper,28);yy+=46; };
    const auto field = [&](std::string_view key, std::string_view value) {
        text_fit(ren_,rx,yy+7,key,rw*.27f,muted,1.02f);
        text_fit(ren_,rx+rw*.28f,yy+6,value,rw*.71f,paper,1.12f);
        yy+=33;
    };
    if (games_form_) {
        heading(games_form_==1 ? tr("New game") : games_form_==2 ? tr("New version") : tr("Edit version"));
        yy+=19;
        text_field(ren_,ui_,840,rx,yy,rw,games_name_,games_form_==1 ? tr("Game name") : tr("Version name"));
        yy+=55;
        auto& e=games_edit_;
        const auto presets=mode_presets();
        const int chosen=std::max(0,mode_preset_index(e.preset));
        if (button(ren_,ui_,rx,yy,rw,34,tr("Mode") + "   ·   " + tr(presets[std::size_t(chosen)].name))) {
            const auto& next=presets[std::size_t(chosen+1)%presets.size()];
            e.preset=next.id;
            if (!next.map.empty()) e.map=next.map;
        }
        yy+=42;
        const int mi=map_index(e.map);
        const auto label=mi>=0 ? tr(map_at(mi).name) : e.map;
        if (button(ren_,ui_,rx,yy,rw,34,tr("Map")+"   ·   "+label,false,presets[std::size_t(chosen)].map.empty()))
            e.map=map_at((mi+1)%int(maps().size())).id;
        yy+=42;
        if (button(ren_,ui_,rx,yy,rw,34,tr("Systems")+"   ·   "+tr(kRuleSetNames[e.systems])))
            e.systems=(e.systems+1)%int(RuleSet::Count);
        yy+=60;
        text_field(ren_,ui_,841,rx,yy,rw,e.packs,tr("Resource packs in priority order"),false,230);
        yy+=50;
        text_field(ren_,ui_,842,rx,yy,rw,e.description,tr("Description"),false,210);
        yy+=50;
        text_fit(ren_,rx,yy,tr("Each version has its own rules. Maps and packs are shared within a game."),rw,muted);
        if (button(ren_,ui_,rx,end-53,rw*.49f,36,tr("Cancel"))) { games_form_=0; ui_.focus=-1; }
        if (button(ren_,ui_,rx+rw*.51f,end-53,rw*.49f,36,tr("Save"),true,!games_name_.empty())) {
            std::string id, error, gid;
            e.name=games_name_;
            if (games_form_==1) {
                error=games::create(games_name_,e,gid);
                id="v1";
            } else if (game && v) {
                gid=game->id;
                if (games_form_==2) {
                    error=games::add_version(*game,*v,games_name_,id);
                    if (error.empty()) { e.id=id; error=games::configure(*game,e); }
                } else { id=e.id; error=games::configure(*game,e); }
            } else return;
            if (error.empty()) { refresh_games(gid,id); games_note_=tr("Saved"); }
            else games_note_=tr(error);
        }
    } else {
        heading(game ? game->name : "Elemental MOBA");
        text_fit(ren_,rx,yy,game ? game->description : tr("Standard game modes, local champions and installed packs."),rw,muted,1.12f);
        yy+=47;
        const auto action = [&](games::Route route) {
            games::Launch launch;
            if (game) launch.game=game->id, launch.version=v->id;
            launch.route=route;
            open_build(launch);
        };
        if (game) {
            text_fit(ren_,rx,yy,tr("Game version"),rw,gold,1.2f);
            yy+=24;
            const auto label=std::format("{} / {}    ·    {}",games_version_+1,game->versions.size(),v->name);
            const int count=int(game->versions.size());
            const bool prev=button(ren_,ui_,rx,yy,40,36,"<",false,count>1);
            const bool next=button(ren_,ui_,rx+rw-40,yy,40,36,">",false,count>1);
            text_fit(ren_,rx+54,yy+11,label,rw-108,paper,1.26f);
            if (prev||next) { games_version_=(games_version_+(next ? 1 : count-1))%count; games_note_.clear(); return; }
            yy+=44;
            text_fit(ren_,rx,yy,v->description,rw,muted);
            yy+=30;
            const int preset=mode_preset_index(v->preset);
            field(tr("Mode"),game->editions ? game->name : preset>=0 ? tr(mode_presets()[std::size_t(preset)].name) : v->preset);
            field(tr("Systems"),tr(kRuleSetNames[v->systems]));
            field(tr("Resource packs"),v->packs.empty() ? tr("Default") : v->packs);
            const bool primary=game->default_version==v->id;
            const float bw=(rw-16)/3;
            if (button(ren_,ui_,rx,yy,bw,32,primary ? tr("Default") : tr("Make default"),primary,!primary)) {
                games_note_=games::select_default(*game,v->id);
                if (games_note_.empty()) refresh_games(game->id,v->id);
                return;
            }
            if (button(ren_,ui_,rx+bw+8,yy,bw,32,tr("Edit version")) || button(ren_,ui_,rx+2*(bw+8),yy,bw,32,tr("+ New version"))) {
                games_form_=ui_.mx<rx+2*(bw+8) ? 3 : 2;
                games_edit_=*v;
                games_name_=games_form_==3 ? v->name : "";
                ui_.focus=840;
                games_note_.clear();
            }
        } else {
            field(tr("Game version"),games::active().enabled() ? tr("Saved settings") : set_.version);
            if (button(ren_,ui_,rx,yy+12,rw,43,"3v3 · Hollow Altars")) {
                if (games::active().enabled()) { next_game_=games::Launch{"","",games::Route::Hollow}; quit_=true; }
                else start_practice(false,false,"hollow_altars");
                return;
            }
        }
        const float bw=(rw-9)/2;
        if (button(ren_,ui_,rx,end-109,bw,39,tr("Practice"),games_route_==games::Route::Practice || games_route_==games::Route::Menu)) return action(games::Route::Practice);
        if (button(ren_,ui_,rx+bw+9,end-109,bw,39,tr("Join a server"),games_route_==games::Route::Join)) return action(games::Route::Join);
        if (button(ren_,ui_,rx,end-60,bw,39,tr("Host a match"),games_route_==games::Route::Host)) return action(games::Route::Host);
        if (button(ren_,ui_,rx+bw+9,end-60,bw,39,tr("Host a server"),games_route_==games::Route::Server)) return action(games::Route::Server);
    }
    const auto path = game ? std::format("versions/own_games/{}/versions/{}",game->id,v->id) : std::string("versions/own_games");
    text_fit(ren_,x,bottom-35,games_note_.empty() ? path : games_note_,width-174,games_note_.empty() ? muted : gold);
    if (button(ren_,ui_,x+width-144,bottom-48,144,31,tr("Refresh"))) refresh_games(game ? game->id : "");
}

} // namespace em
