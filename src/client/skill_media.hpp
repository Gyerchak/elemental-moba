#pragma once
#include "client/resources.hpp"
#include "render3d/effects.hpp"
#include <algorithm>
#include <bit>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace em {
// Pack-owned media for each visible event. The content never selects a program or script.
class SkillMedia {
    struct Entry {
        std::string texture, mesh;
        r3d::FxLayer layer;
        std::vector<std::string> pose_ids;
        std::vector<std::span<const r3d::FxMeshPoint>> poses;
    };
    using Table = std::unordered_map<std::string,std::vector<Entry>>;
    std::unordered_map<std::string,Table> books_;
    struct Mesh {
        std::vector<r3d::FxMeshPoint> vertices;
        float below = 0;
    };
    std::unordered_map<std::string,Mesh> shapes_;
    std::string order_;

    static bool asset(std::string_view s) {
        return s.size()==16 && s.find_first_not_of("0123456789abcdef")==s.npos;
    }
    static std::string key(std::string_view skin, char slot, int stage, std::string_view phase) {
        std::string k(skin);
        k += '/'; k += slot; k+=char('0'+stage); k += phase;
        return k;
    }
    static Table read(const std::string& path) {
        Table book;
        if (path.empty()) return book;
        std::ifstream in(path);
        std::string line,skin,phase;
        for (int i=0; i<4096 && std::getline(in,line); ++i) {
            if(line.size()>220)continue;
            std::istringstream row(line);
            int stage,frames,fps,ms,r,g,b,a,add;
            char slot;
            Entry e;
            if (!(row>>skin>>slot>>stage>>phase>>e.texture>>e.mesh>>frames>>fps>>ms>>r>>g>>b>>a>>add))continue;
            if (!asset(e.texture) || (e.mesh!="-" && !asset(e.mesh)) || stage<0 || stage>9 ||
                frames<1 || frames>64 || fps<0 || fps>240 || ms<1 || ms>10000 ||
                std::min({r,g,b,a})<0 || std::max({r,g,b,a})>255)continue;
            e.layer.frames=frames; e.layer.fps=std::max(1,fps); e.layer.duration=.001f*float(ms);
            e.layer.tint={std::uint8_t(r),std::uint8_t(g),std::uint8_t(b),std::uint8_t(a)};
            e.layer.blend=add ? r3d::FxBlend::Add : r3d::FxBlend::Alpha;
            std::string motion;
            if(row >> motion) {
                if (motion=="poses") {
                    std::string id;
                    while (row >> id && e.pose_ids.size() < 7 && asset(id)) e.pose_ids.push_back(id);
                    if (e.mesh=="-" || e.pose_ids.empty()) continue;
                    e.layer.motion=r3d::LayerMotion::Poses;
                }
                else if(motion=="star")e.layer.motion=r3d::LayerMotion::Star;
                else if(motion=="blast")e.layer.motion=r3d::LayerMotion::Blast;
                else if(motion=="bullet")e.layer.motion=r3d::LayerMotion::Bullet;
                else if(motion=="spin")e.layer.motion=r3d::LayerMotion::Spin;
                else if(motion=="circuit")e.layer.motion=r3d::LayerMotion::Circuit;
                else if(motion=="pulse")e.layer.motion=r3d::LayerMotion::Pulse;
                else if(motion=="mist")e.layer.motion=r3d::LayerMotion::Mist;
                else if(motion=="arcs")e.layer.motion=r3d::LayerMotion::Arcs;
                else if(motion=="strike")e.layer.motion=r3d::LayerMotion::Strike;
                else if(motion=="surge")e.layer.motion=r3d::LayerMotion::Surge;
            }
            auto& dst=book[key(skin,slot,stage,phase)];
            if(dst.size()<2)dst.push_back(std::move(e));
        }
        return book;
    }
    std::span<const r3d::FxMeshPoint> shape(Resources& res,const std::string& id, float& below) {
        if(id=="-" || std::endian::native!=std::endian::little)return {};
        auto [it,joined]=shapes_.try_emplace(id);
        auto& dst=it->second.vertices;
        if(joined){
            std::ifstream in(res.file("skillfx/"+id+".mesh"),std::ios::binary|std::ios::ate);
            auto bytes=std::streamoff(in.tellg());
            constexpr auto step=std::streamoff(sizeof(r3d::FxMeshPoint));
            if(!in || bytes<=0 || bytes>10500*step || bytes%(step*3))return {};
            dst.resize(std::size_t(bytes/step));
            if(!in.seekg(0).read(reinterpret_cast<char*>(dst.data()),bytes))dst.clear();
            for(auto& v:dst)
                for(float f:v)if(!std::isfinite(f)||std::abs(f)>64.f){dst.clear();return {};}
            for (const auto& point : dst) it->second.below = std::max(it->second.below, -point[1]);
        }
        below = it->second.below;
        return dst;
    }
public:
    void select(const std::string& order) {
        if(order!=order_){books_.clear();shapes_.clear();order_=order;}
    }
    r3d::FxLayers get(Resources& res, int champion, std::string_view skin, char slot, int stage,
                      std::string_view phase, const auto& picture) {
        r3d::FxLayers out{};
        if(!slot || champion<0)return out;
        const auto id=Resources::champion_id(champion);
        auto [it,joined]=books_.try_emplace(id);
        if(joined)it->second=read(res.file("skillfx/"+id+".tsv"));
        auto& book=it->second;
        if(book.empty())return out;
        auto fill=[&](std::string_view look,int number) {
            auto pos=book.find(key(look,slot,number,phase));
            if(pos==book.end())return false;
            int n=0;
            for (Entry& e:pos->second) {
                auto layer=e.layer;
                layer.picture=picture("skillfx/"+e.texture+".png");
                if(layer.picture<0)continue;
                layer.mesh=shape(res,e.mesh,layer.below);
                if(e.mesh!="-"&&layer.mesh.empty())continue;
                if (!e.pose_ids.empty()) {
                    if (e.poses.empty()) {
                        e.poses.push_back(layer.mesh);
                        for (const auto& id : e.pose_ids) {
                            float below = 0;
                            auto next = shape(res,id,below);
                            if (next.size()!=layer.mesh.size()) {
                                e.poses.resize(1);  // Missing frame: keep the valid initial pose.
                                break;
                            }
                            e.poses.push_back(next);
                        }
                    }
                    layer.poses = e.poses;
                }
                out[std::size_t(n++)]=layer;
            }
            return n>0;
        };
        // A stage-specific appearance takes precedence over a generic one.
        if(stage>0 && stage<10 && ((!skin.empty()&&fill(skin,stage)) || fill("base",stage)))return out;
        if(skin.empty()||!fill(skin,0))fill("base",0);
        return out;
    }
};
} // namespace em
