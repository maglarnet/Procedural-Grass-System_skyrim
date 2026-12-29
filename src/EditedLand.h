// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "LandSurface.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <vector>
namespace NMN::Grass {
struct GroundBlocks {
    static constexpr int kSide=32;static constexpr float kCell=4096,kUnits=kCell/kSide;
    int cellX{},cellY{};std::bitset<static_cast<std::size_t>(kSide)*kSide> changed;
    bool Holds(float x,float y) const {
        const int bx=static_cast<int>(std::floor((x-static_cast<float>(cellX)*kCell)/kUnits)),by=static_cast<int>(std::floor((y-static_cast<float>(cellY)*kCell)/kUnits));
        return bx>=0&&by>=0&&bx<kSide&&by<kSide&&changed[static_cast<std::size_t>(by)*kSide+static_cast<std::size_t>(bx)];
    }
};
constexpr int kGroundSamples=128;constexpr float kGroundSampleUnits=GroundBlocks::kCell/kGroundSamples,kGroundSampleFirst=4;
struct LandRecord {
    std::vector<float> heights;float base{};
    bool Empty() const {return heights.size()!=4*289;}
    std::vector<float> Samples() const {
        std::vector<float> out;if(Empty())return out;
        const auto& table=*reinterpret_cast<const float(*)[4][289]>(heights.data());
        out.reserve(static_cast<std::size_t>(kGroundSamples)*kGroundSamples);
        for(int y=0;y<kGroundSamples;++y)for(int x=0;x<kGroundSamples;++x)
            out.push_back(base+LandHeight(table,static_cast<float>(x)*kGroundSampleUnits+kGroundSampleFirst,static_cast<float>(y)*kGroundSampleUnits+kGroundSampleFirst));
        return out;
    }
};
constexpr float kGroundGuess=16;
inline GroundBlocks CompareGround(int cellX,int cellY,const std::vector<float>& before,const std::vector<float>& now,float tolerance,const std::vector<bool>* covered=nullptr) {
    GroundBlocks blocks{cellX,cellY,{}};
    constexpr std::size_t count=static_cast<std::size_t>(kGroundSamples)*kGroundSamples;constexpr int perBlock=kGroundSamples/GroundBlocks::kSide;
    if(before.size()!=count||now.size()!=count) {blocks.changed.set();return blocks;}
    for(int y=0;y<kGroundSamples;++y)for(int x=0;x<kGroundSamples;++x) {
        const auto i=static_cast<std::size_t>(y)*kGroundSamples+static_cast<std::size_t>(x);
        const bool guess=covered&&i<covered->size()&&(*covered)[i];
        if(!(std::abs(now[i]-before[i])<=(guess?std::max(tolerance,kGroundGuess):tolerance)))blocks.changed.set(static_cast<std::size_t>(y/perBlock)*GroundBlocks::kSide+static_cast<std::size_t>(x/perBlock));
    }
    return blocks;
}
inline void TakeGround(const GroundBlocks& blocks,const std::vector<float>& now,std::vector<float>& kept) {
    if(now.size()!=kept.size()||now.size()!=static_cast<std::size_t>(kGroundSamples)*kGroundSamples) {kept=now;return;}
    constexpr int perBlock=kGroundSamples/GroundBlocks::kSide;
    for(int y=0;y<kGroundSamples;++y)for(int x=0;x<kGroundSamples;++x)
        if(blocks.changed[static_cast<std::size_t>(y/perBlock)*GroundBlocks::kSide+static_cast<std::size_t>(x/perBlock)]) {
            const auto i=static_cast<std::size_t>(y)*kGroundSamples+static_cast<std::size_t>(x);kept[i]=now[i];
        }
}
inline bool FillLand(std::vector<float>& land,unsigned size,float empty) {
    if(!size||land.size()!=static_cast<std::size_t>(size)*size)return false;
    auto hole=[empty](float h){return !(h>empty);};
    if(std::none_of(land.begin(),land.end(),hole))return true;
    std::vector<std::vector<float>> coarser;
    for(unsigned n=size/2;n>=1;n/=2) {
        const auto& fine=coarser.empty()?land:coarser.back();const unsigned wide=n*2;
        std::vector<float> level(static_cast<std::size_t>(n)*n,empty);
        for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x) {
            float sum=0;unsigned known=0;
            for(unsigned k=0;k<4;++k)if(const float h=fine[static_cast<std::size_t>(y*2+(k>>1))*wide+x*2+(k&1)];!hole(h)) {sum+=h;++known;}
            if(known)level[static_cast<std::size_t>(y)*n+x]=sum/static_cast<float>(known);
        }
        coarser.push_back(std::move(level));
    }
    if(coarser.empty()||hole(coarser.back()[0]))return false;
    for(std::size_t l=coarser.size();l-->0;) {
        const auto& from=coarser[l];auto& to=l?coarser[l-1]:land;
        const int n=static_cast<int>(size>>(l+1)),wide=n*2;
        for(int y=0;y<wide;++y)for(int x=0;x<wide;++x) {
            auto& h=to[static_cast<std::size_t>(y)*static_cast<std::size_t>(wide)+static_cast<std::size_t>(x)];if(!hole(h))continue;
            const float u=(static_cast<float>(x)+0.5f)*0.5f-0.5f,v=(static_cast<float>(y)+0.5f)*0.5f-0.5f;
            const float fx=std::floor(u),fy=std::floor(v),ax=u-fx,ay=v-fy;
            auto at=[&](int px,int py){return from[static_cast<std::size_t>(std::clamp(py,0,n-1))*static_cast<std::size_t>(n)+static_cast<std::size_t>(std::clamp(px,0,n-1))];};
            const int ix=static_cast<int>(fx),iy=static_cast<int>(fy);
            h=(at(ix,iy)*(1-ax)+at(ix+1,iy)*ax)*(1-ay)+(at(ix,iy+1)*(1-ax)+at(ix+1,iy+1)*ax)*ay;
        }
    }
    return true;
}
}
