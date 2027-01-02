// Shares the setup editor's input clipping, scroll extent and tooltip layer.
void rune_tip(Ctx& c, std::string_view title, const std::string& detail) {
    c.tip = {tr(title)};
    for (const auto& line : wrap_lines(detail, 380.f)) c.tip.push_back(line);
}

float old_page(Ctx& c, float x, float y, float w, LeaguePage& p, bool mastery, int& tree, int& group) {
    const float top = y;
    if (!mastery) {
        constexpr std::string_view names[]{"Marks","Seals","Glyphs","Quintessences"};
        group = std::clamp(group,0,3);
        const float width = (w-12)/4;
        for (int i=0; i<4; ++i) {
            const int n = i == 3 ? 3 : 9;
            const auto first = p.stones.begin()+9*i;
            const auto label = std::format("{} {}/{}", tr(names[i]), n-std::count(first,first+n,0), n);
            if (button(c.r,c.ui,x+i*(width+4),y,width,28,fit_text(label,width-6),group==i)) group=i;
        }
        y+=36;
        const auto first = p.stones.begin()+9*group, last = first + (group==3 ? 3 : 9);
        if (button(c.r,c.ui,x,y,110,24,tr("Clear group"))) std::fill(first,last,0);
        text_fit(c.r,x+119,y+5,tr("Use + or − to mix runes. Fill replaces this group."),w-122,kGrey);
        y+=31;
        for (const auto& stone : classic510::runes) {
            if (stone.section!=group) continue;
            const int id=stone.index+1;
            const int n=int(std::count(first,last,id));
            const auto empty=std::find(first,last,0);
            const float edge=x+w-141;
            fill_rect(c.r,x,y,w,42,n ? chrome::selected : chrome::panel);
            text_fit(c.r,x+7,y+6,tr(stone.name),w-155,kText);
            text_fit(c.r,x+7,y+23,std::string(stone.desc),w-155,kAccent);
            if (button(c.r,c.ui,edge,y+7,27,27,"−",false,n>0) && n) *std::find(first,last,id)=0;
            text_fit(c.r,edge+33,y+14,std::to_string(n),22,kGold);
            if (button(c.r,c.ui,edge+52,y+7,27,27,"+",false,empty!=last) && empty!=last) *empty=std::uint8_t(id);
            if (button(c.r,c.ui,edge+84,y+7,52,27,tr("Fill"))) std::fill(first,last,std::uint8_t(id));
            if (hover(c.ui,x,y,w-146,42)) rune_tip(c,stone.name,std::string(stone.desc));
            y+=46;
        }
        return y-top;
    }

    constexpr std::string_view trees[]{"Offense","Defense","Utility"};
    const auto sum = [&](int start,int count) {
        return std::accumulate(p.ranks.begin()+start,p.ranks.begin()+start+count,0);
    };
    tree=std::clamp(tree,0,2);
    const float tw=(w-8)/3;
    for (int i=0;i<3;++i) {
        const auto label=std::format("{}  {}",tr(trees[i]),sum(i*24,24));
        if (button(c.r,c.ui,x+i*(tw+4),y,tw,28,fit_text(label,tw-6),tree==i)) tree=i;
    }
    y+=35;
    text_fit(c.r,x,y+5,std::format("{}  {}/30",tr("Masteries"),sum(0,72)),w-110,kGold);
    if (button(c.r,c.ui,x+w-105,y,105,24,tr("Reset all"))) p.ranks.fill(0);
    y+=32;
    const int columns = w<450 ? 2 : 4;
    const float width=(w+6)/float(columns)-6;
    for (int tier=0;tier<6;++tier) {
        const bool open=sum(tree*24,tier*4)>=tier*4;
        text_fit(c.r,x,y,std::format("{} {}   ·   {} {}",tr("Tier"),tier+1,tier*4,tr("points required")),w,open?kAccent:kGrey);
        y+=17;
        int offset=0;
        for (int col=0;col<4;++col) {
            const int ix=tree*24+tier*4+col;
            const auto* node=classic510::nodes[ix];
            if (!node) continue;
            auto& rank=p.ranks[ix];
            const bool available=classic510::unlocked(p,*node);
            const float nx=x+float(offset%columns)*(width+6), ny=y+float(offset/columns)*62;
            ++offset;
            fill_rect(c.r,nx,ny,width,57,rank ? chrome::selected : chrome::panel);
            text_fit(c.r,nx+5,ny+6,tr(node->name),width-10,available?kText:kGrey);
            text_fit(c.r,nx+34,ny+32,std::format("{}/{}",rank,node->max_rank),width-68,kGold);
            auto lower=p;
            if (rank) --lower.ranks[ix];
            auto checked=lower;
            classic510::validate(checked);
            const bool removable=rank && checked==lower;
            if (button(c.r,c.ui,nx+4,ny+24,25,26,"−",false,removable) && removable) --rank;
            const bool can=available && rank<node->max_rank && sum(0,72)<30;
            if (button(c.r,c.ui,nx+width-29,ny+24,25,26,"+",false,can) && can) ++rank;
            if (hover(c.ui,nx,ny,width,57)) {
                std::string detail(node->desc);
                if (node->prereq) detail+=std::format("  {} {}",tr("Requires"),tr(classic510::nodes[classic510::position(node->prereq)]->name));
                rune_tip(c,node->name,detail);
            }
        }
        y+=float((offset+columns-1)/columns)*62+4;
    }
    return y-top;
}

float new_page(Ctx& c, float x, float y, float w, LeaguePage& p, bool secondary, int& replace) {
    const float top=y;
    auto& path=secondary?p.secondary:p.primary;
    const int ncols=w<500?3:5;
    const float tab=(w+4)/ncols-4;
    for (int i=0;i<5;++i) {
        const bool available=!secondary || i!=p.primary;
        const auto& title=tr(rune_page::paths[i]);
        if (button(c.r,c.ui,x+(i%ncols)*(tab+4),y+(i/ncols)*32,tab,28,fit_text(perk_icons::path(p.era,i)+title,tab-6),i==path,available) && available && path!=i) {
            if (secondary) p.minor={0,0,255};
            else {
                if (p.secondary==i) { p.secondary=p.primary; p.minor={0,0,255}; }
                p.major={};
            }
            path=std::uint8_t(i);
            replace=0;
        }
    }
    y+=float((5+ncols-1)/ncols)*32+4;
    y+=draw_wrapped(c,x,y,w,tr(secondary?"Choose two different rows. Selecting a third replaces the oldest.":"Choose a keystone and one rune in each row."),kGrey)+9;
    for (int tier=secondary?1:0;tier<4;++tier) {
        const auto& row=rune_page::row(p.era,path,tier);
        auto& selected=secondary?p.minor[tier-1]:p.major[tier];
        const int n=row[3].id?4:3;
        const int cols=w<435?2:n;
        const float width=(w+6)/float(cols)-6;
        for (int i=0;i<n;++i) {
            const float xx=x+(i%cols)*(width+6), yy=y+float(i/cols)*39;
            const bool picked=selected==i;
            if (button(c.r,c.ui,xx,yy,width,34,fit_text(perk_icons::tag(p.era,row[i].id)+tr(row[i].name),width-10),picked) && !picked) {
                if (secondary) {
                    const int clicked=tier-1;
                    if (selected==255) {
                        if (replace<0 || replace>=3 || p.minor[replace]==255) replace=(clicked+1)%3;
                        p.minor[replace]=255;
                    }
                    for (int t=0;t<3;++t) if (t!=clicked && p.minor[t]!=255) replace=t;
                }
                selected=std::uint8_t(i);
            }
            if (picked) fill_rect(c.r,xx+4,yy+31,width-8,2,kGold);
            if (hover(c.ui,xx,yy,width,34)) rune_tip(c,row[i].name,std::string(rune_page::effect(p.era,row[i].id)));
        }
        y+=float((n+cols-1)/cols)*39;
    }
    if (secondary) {
        text_fit(c.r,x,y+6,tr("Stat shards"),w,kGold);
        y+=27;
        const float width=(w-12)/3;
        for (int tier=0;tier<3;++tier,y+=38)
            for (int i=0;i<3;++i) {
                const float xx=x+i*(width+6);
                const auto& label=tr(rune_page::shard(p.era,tier,i));
                if (button(c.r,c.ui,xx,y,width,33,fit_text(perk_icons::shard(p.era,tier,i)+label,width-9),p.shards[tier]==i)) p.shards[tier]=std::uint8_t(i);
                if (hover(c.ui,xx,y,width,33)) rune_tip(c,label,(tier<2 && i==0) ? tr("Adaptive force grants 5.4 attack damage or 9 ability power.") : tr("Stat shards"));
            }
    }
    return y-top;
}
