#pragma once
#include "client/locale.hpp"
#include "client/presentation.hpp"
#include "client/tool_shell.hpp"
#include "game/creator_sets.hpp"

#include <algorithm>
#include <format>

namespace em::makers {
class SetDialog {
    creator::Kind kind_{};
    std::vector<creator::Entry> entries_;
    std::string name_, status_, version_;
    int page_ = 0;
    bool active_ = false;
public:
    bool active() const { return active_; }
    void open(tool::Window& win, creator::Kind kind, const std::string& version = {}) {
        kind_ = kind;
        version_ = version;
        entries_ = creator::sources(kind,version);
        name_.clear();
        status_.clear();
        page_ = 0;
        active_ = true;
        win.ui.focus = 843;
    }
    void draw(tool::Window& win) {
        using namespace gfx;
        auto& ui = win.ui;
        auto* r = win.ren();
        const float width = std::min(win.w - 48, 780.f), height = std::min(win.h - 80, 614.f);
        const float x = (win.w - width) / 2, y = (win.h - height) / 2, bottom = y + height;
        const int rows = std::max(1,int((height - 238) / 40)), pages = std::max(1,(int(entries_.size()) + rows - 1) / rows);
        chrome::sheet(r,x,y,width,height);
        display_text(r,x+18,y+13,tr("Create set"),width*.49f,chrome::paper,26);
        text_fit(r,x+width*.52f,y+21,tr(creator::labels[int(kind_)]) + (version_.empty() ? "" : "  ·  " + version_),width*.45f,chrome::jade);
        text_field(r,ui,843,x+18,y+78,width-36,name_,tr("Set name"),false,64);
        text_fit(r,x+18,y+117,entries_.empty() ? tr("Save content in this maker first. Private files are excluded.")
                                             : tr("Choose saved entries. Unsaved changes stay in the editor."),width-36,chrome::soft);
        page_ = std::clamp(page_ - int(ui.wheel),0,pages-1);
        for (int i = 0; i < rows && page_*rows+i < int(entries_.size()); ++i) {
            auto& e = entries_[std::size_t(page_*rows+i)];
            if (button(r,ui,x+18,y+143+i*40,width-36,34,(e.selected ? "[x]  " : "[ ]  ") + e.name,e.selected))
                e.selected = !e.selected;
        }
        const int count = int(std::ranges::count(entries_,true,&creator::Entry::selected));
        if (button(r,ui,x+18,bottom-89,42,30,"<",false,page_>0)) --page_;
        if (button(r,ui,x+64,bottom-89,42,30,">",false,page_+1<pages)) ++page_;
        text_fit(r,x+120,bottom-79,std::format("{} / {}   ·   {}",page_+1,pages,trf("Selected · {}",count)),width-144,chrome::soft);
        const float bw = std::min(154.f,width*.27f);
        if (button(r,ui,x+width-18-bw,bottom-48,bw,34,tr("Save set"),true,count && !name_.empty())) {
            status_ = creator::save(kind_,name_,entries_);
            if (status_.empty()) {
                status_ = "Saved. Combine sets in Game Creators.";
                name_.clear();
            }
        }
        if (button(r,ui,x+width-26-2*bw,bottom-48,bw,34,tr("Close")) || win.escape) {
            active_ = false;
            ui.focus = -1;
        }
        text_fit(r,x+18,bottom-36,tr(status_),width-56-2*bw,chrome::brass);
    }
};
}  // namespace em::makers
