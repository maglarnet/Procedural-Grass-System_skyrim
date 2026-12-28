// SPDX-License-Identifier: GPL-3.0-only
#include "SceneTops.h"
#include <algorithm>
#include <cmath>
#include <limits>
namespace NMN::Grass {
std::vector<float> SceneTops::SetTile(CellKey key,std::vector<float> tops,float time,bool settled) {
    return SetTile(key,std::move(tops),{},time,settled);
}
std::vector<float> SceneTops::SetTile(CellKey key,std::vector<float> tops,std::vector<std::uint8_t> rules,float time,bool settled) {
    if(tops.size()!=static_cast<std::size_t>(kSize)*kSize)return {};
    if(rules.size()!=tops.size())rules.clear();
    auto& tile=tiles_[key];std::swap(tile.tops,tops);tile.rules=std::move(rules);tile.time=time;tile.settled=settled;
    return tops;
}
const SceneTops::Tile* SceneTops::TexelAt(long long gx,long long gy,std::size_t& index) const {
    const long long size=kSize;
    auto floorDiv=[](long long a,long long b){return a>=0?a/b:-((-a+b-1)/b);};
    const CellKey key{static_cast<int>(floorDiv(gx,size)),static_cast<int>(floorDiv(gy,size))};
    const auto it=tiles_.find(key);if(it==tiles_.end())return nullptr;
    index=static_cast<std::size_t>(gy-static_cast<long long>(key.y)*size)*kSize+static_cast<std::size_t>(gx-static_cast<long long>(key.x)*size);
    return &it->second;
}
std::optional<SceneTops::Surface> SceneTops::SurfaceAt(float x,float y) const {
    if(!std::isfinite(x)||!std::isfinite(y))return {};
    std::size_t index{};
    const auto* tile=TexelAt(static_cast<long long>(std::floor(x/kTexel)),static_cast<long long>(std::floor(y/kTexel)),index);
    if(!tile)return {};
    return Surface{tile->tops[index],tile->rules.empty()?std::uint8_t{}:tile->rules[index]};
}
std::optional<float> SceneTops::HeightOn(float x,float y,std::uint8_t rule) const {
    if(!rule||!std::isfinite(x)||!std::isfinite(y))return {};
    const float u=x/kTexel-0.5f,v=y/kTexel-0.5f;
    const float fx=std::floor(u),fy=std::floor(v);const float ax=u-fx,ay=v-fy;
    const auto gx=static_cast<long long>(fx),gy=static_cast<long long>(fy);
    float h[4]{};
    for(int k=0;k<4;++k) {
        std::size_t index{};const auto* tile=TexelAt(gx+(k&1),gy+(k>>1),index);
        if(!tile||tile->rules.empty()||tile->rules[index]!=rule||tile->tops[index]<=kEmpty*0.5f)return {};
        h[k]=tile->tops[index];
    }
    return (h[0]*(1-ax)+h[1]*ax)*(1-ay)+(h[2]*(1-ax)+h[3]*ax)*ay;
}
bool SceneTops::Covers(float x,float y) const {
    if(!std::isfinite(x)||!std::isfinite(y))return false;
    return tiles_.contains({static_cast<int>(std::floor(x/kCell)),static_cast<int>(std::floor(y/kCell))});
}
void SceneTops::Retain(std::span<const CellKey> loaded) {
    for(auto it=tiles_.begin();it!=tiles_.end();)
        if(std::find(loaded.begin(),loaded.end(),it->first)==loaded.end())it=tiles_.erase(it);else ++it;
}
unsigned SceneTops::SettledTiles() const {
    return static_cast<unsigned>(std::count_if(tiles_.begin(),tiles_.end(),[](const auto& entry){return entry.second.settled;}));
}
float SceneTops::Top(float x,float y,bool settledOnly) const {
    if(!std::isfinite(x)||!std::isfinite(y))return std::numeric_limits<float>::quiet_NaN();
    const auto gx=static_cast<long long>(std::floor(x/kTexel)),gy=static_cast<long long>(std::floor(y/kTexel));
    const long long size=kSize;
    auto floorDiv=[](long long a,long long b){return a>=0?a/b:-((-a+b-1)/b);};
    float top=kEmpty;const Tile* cached=nullptr;CellKey cachedKey{};
    for(long long dy=-1;dy<=1;++dy)for(long long dx=-1;dx<=1;++dx) {
        const long long tx=gx+dx,ty=gy+dy;
        const CellKey key{static_cast<int>(floorDiv(tx,size)),static_cast<int>(floorDiv(ty,size))};
        if(!cached||key!=cachedKey) {
            const auto it=tiles_.find(key);
            if(it==tiles_.end()||(settledOnly&&!it->second.settled))return std::numeric_limits<float>::quiet_NaN();
            cached=&it->second;cachedKey=key;
        }
        const auto column=static_cast<std::size_t>(tx-static_cast<long long>(key.x)*size),row=static_cast<std::size_t>(ty-static_cast<long long>(key.y)*size);
        top=std::max(top,cached->tops[row*kSize+column]);
    }
    return top;
}
SceneTops::Verdict SceneTops::Query(float x,float y,float ground,float above,float* top,bool settledOnly) const {
    const float found=Top(x,y,settledOnly);
    if(top)*top=std::isnan(found)?kEmpty:found;
    if(std::isnan(found)||!std::isfinite(ground))return Verdict::Unknown;
    if(found<=ground+kTolerance)return Verdict::Clear;
    return found<=ground+above?Verdict::Object:Verdict::Overhang;
}
}
