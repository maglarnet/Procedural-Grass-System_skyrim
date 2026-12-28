// SPDX-License-Identifier: GPL-3.0-only
#include "FarPlacement.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace NMN::Grass {
namespace {
std::uint32_t Hash(std::uint32_t n) {n^=n>>16;n*=0x7feb352d;n^=n>>15;n*=0x846ca68b;return n^(n>>16);}
float Jitter(std::uint32_t n) {return (static_cast<float>(Hash(n)>>8)/16777216.0f-0.5f)*0.8f;}
}
FarPlacementResult BuildFarCandidates(const FarTerrainCache& cache,Vec3 center,const FarPlacementSettings& s) {
    FarPlacementResult result;auto& stats=result.stats;
    if(!std::isfinite(center.x)||!std::isfinite(center.y)||std::abs(center.x)>3900000||std::abs(center.y)>3900000||!std::isfinite(s.innerRadius)||
        !std::isfinite(s.outerRadius)||!std::isfinite(s.spacing)||
        s.innerRadius<0||s.outerRadius<=s.innerRadius||s.outerRadius>48000||
        s.spacing<32||s.spacing>256||
        s.maxCandidates==0||s.maxCandidates>524288||cache.cells.empty()) {stats.invalidSettings=true;return result;}
    const auto loX=static_cast<int>(std::floor((center.x-s.outerRadius)/s.spacing))-1;
    const auto hiX=static_cast<int>(std::ceil((center.x+s.outerRadius)/s.spacing))+1;
    const auto loY=static_cast<int>(std::floor((center.y-s.outerRadius)/s.spacing))-1;
    const auto hiY=static_cast<int>(std::ceil((center.y+s.outerRadius)/s.spacing))+1;
    if(std::int64_t(hiX-loX+1)*(hiY-loY+1)>2000000) {stats.invalidSettings=true;return result;}
    const float inner2=s.innerRadius*s.innerRadius,outer2=s.outerRadius*s.outerRadius;
    const float slopeStep=std::min(s.spacing,64.0f);
    for(int y=loY;y<=hiY;++y)for(int x=loX;x<=hiX;++x) {
        ++stats.grid;
        const auto seed=Hash(static_cast<std::uint32_t>(x)^Hash(static_cast<std::uint32_t>(y)+17)^Hash(cache.worldspace));
        const float px=(x+0.5f+Jitter(seed))*s.spacing,py=(y+0.5f+Jitter(seed+1))*s.spacing;
        const float dx=px-center.x,dy=py-center.y,d2=dx*dx+dy*dy;
        if(d2<inner2||d2>outer2) {++stats.outsideRing;continue;}
        const auto point=cache.Sample(px,py);
        if(!point) {++stats.missingTerrain;continue;}
        if(point->grassWeight<=0) {++stats.grassMask;continue;}
        if(point->grassWeight<1&&static_cast<float>(Hash(seed^0x2C1B3C6Du)>>8)/16777216.0f>=point->grassWeight) {++stats.paintShare;continue;}
        if(point->grassDensity<1&&static_cast<float>(Hash(seed^0x5BD1E995u)>>8)/16777216.0f>=point->grassDensity) {++stats.ruleDensity;continue;}
        if(point->hasWater&&point->waterHeight>point->height-2) {++stats.submerged;continue;}
        const auto left=cache.Sample(px-slopeStep,py),right=cache.Sample(px+slopeStep,py);
        const auto down=cache.Sample(px,py-slopeStep),up=cache.Sample(px,py+slopeStep);
        if(!left||!right||!down||!up) {++stats.missingTerrain;continue;}
        const float sx=(right->height-left->height)/(2*slopeStep),sy=(up->height-down->height)/(2*slopeStep);
        if(sx*sx+sy*sy>1.0f) {++stats.slope;continue;}
        if(result.roots.size()>=s.maxCandidates) {stats.capacityReached=true;return result;}
        Root root{{px,py,point->height},seed};
        const float normalScale=1.0f/std::sqrt(1+sx*sx+sy*sy);
        root.normal={-sx*normalScale,-sy*normalScale,normalScale};
        if(cache.mixes&&point->mix<cache.mixes->size())root.species=PickClump((*cache.mixes)[point->mix],px,py,cache.patches);
        result.roots.push_back(root);++stats.accepted;
    }
    return result;
}
namespace {
float Weight(float distance,float full) {return distance<=full?1.0f:(full/distance)*(full/distance);}
}
FarThinning ThinFarCandidates(std::vector<Root>& roots,std::size_t limit,Vec3 center,float fullDistance) {
    FarThinning result;result.fullDistance=std::max(fullDistance,1.0f);
    if(roots.size()<=limit)return result;
    result.removed=roots.size()-limit;result.active=true;
    struct Scored {float score;std::uint32_t seed;float x,y;std::size_t index;};
    std::vector<Scored> scored;scored.reserve(roots.size());
    for(std::size_t i=0;i<roots.size();++i) {
        const auto& r=roots[i];
        const float hash=(static_cast<float>(r.seed>>8)+0.5f)/16777216.0f;
        const float distance=std::sqrt((r.position.x-center.x)*(r.position.x-center.x)+(r.position.y-center.y)*(r.position.y-center.y));
        scored.push_back({hash/Weight(distance,result.fullDistance),r.seed,r.position.x,r.position.y,i});
    }
    auto order=[](const Scored& a,const Scored& b) {
        if(a.score!=b.score)return a.score<b.score;
        if(a.seed!=b.seed)return a.seed<b.seed;
        if(a.x!=b.x)return a.x<b.x;
        return a.y<b.y;
    };
    std::nth_element(scored.begin(),scored.begin()+static_cast<std::ptrdiff_t>(limit-1),scored.end(),order);
    result.keepScale=scored[limit-1].score;
    std::sort(scored.begin(),scored.begin()+static_cast<std::ptrdiff_t>(limit),order);
    std::vector<Root> kept;kept.reserve(limit);
    for(std::size_t i=0;i<limit;++i)kept.push_back(roots[scored[i].index]);
    roots=std::move(kept);
    return result;
}
float FarKeepProbability(const FarThinning& thinning,float distance) {
    return thinning.active?std::min(1.0f,thinning.keepScale*Weight(distance,thinning.fullDistance)):1.0f;
}
}
