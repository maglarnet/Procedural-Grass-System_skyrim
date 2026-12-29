// SPDX-License-Identifier: GPL-3.0-only
#include "Density.h"
#include "CircleRows.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <numeric>
namespace NMN::Grass {
namespace {
unsigned Hash(unsigned n) {n^=n>>16;n*=0x7feb352d;n^=n>>15;n*=0x846ca68b;return n^(n>>16);}
float Distance(Vec3 a,Vec3 b) {return (a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y);}
using Clock=std::chrono::steady_clock;
double Milliseconds(Clock::time_point start) {return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
struct PhaseTimer {
    double& output;Clock::time_point start=Clock::now();
    ~PhaseTimer() {output+=Milliseconds(start);}
};
}
namespace {
struct Spot {unsigned seed{};float x{},y{};};
Spot SpotOf(SourceTile owner,int x,int y,float spacing,float size,std::uint64_t worldspace) {
    const auto seed=Hash(static_cast<unsigned>(x)^Hash(static_cast<unsigned>(y)+17)^Hash(static_cast<unsigned>(worldspace)));
    auto jitter=[](unsigned value){return (static_cast<float>(Hash(value)>>8)/16777216.0f-0.5f)*0.8f;};
    Spot spot{seed,(x+0.5f+jitter(seed))*spacing,(y+0.5f+jitter(seed+1))*spacing};
    const float loX=owner.x*size,hiX=(owner.x+1)*size,loY=owner.y*size,hiY=(owner.y+1)*size;
    spot.x=std::clamp(spot.x,std::nextafter(loX,hiX),std::nextafter(hiX,loX));
    spot.y=std::clamp(spot.y,std::nextafter(loY,hiY),std::nextafter(hiY,loY));
    return spot;
}
}
Density::Regrown Density::Regrow(World& world,std::span<const GroundBlocks> changed) {
    Regrown out;out.removed=world.RemoveGenerated(changed);
    if(epoch_!=world.Epoch()||spacing_<=0)return out;
    const float size=world.Configuration().tileSize;
    for(const auto& blocks:changed)for(int by=0;by<GroundBlocks::kSide;++by)for(int bx=0;bx<GroundBlocks::kSide;++bx) {
        if(!blocks.changed[static_cast<std::size_t>(by)*GroundBlocks::kSide+static_cast<std::size_t>(bx)])continue;
        const float x0=static_cast<float>(blocks.cellX)*GroundBlocks::kCell+static_cast<float>(bx)*GroundBlocks::kUnits,y0=static_cast<float>(blocks.cellY)*GroundBlocks::kCell+static_cast<float>(by)*GroundBlocks::kUnits;
        const int firstX=static_cast<int>(std::floor(x0/spacing_))-1,lastX=static_cast<int>(std::floor((x0+GroundBlocks::kUnits)/spacing_))+1;
        const int firstY=static_cast<int>(std::floor(y0/spacing_))-1,lastY=static_cast<int>(std::floor((y0+GroundBlocks::kUnits)/spacing_))+1;
        for(int y=firstY;y<=lastY;++y)for(int x=firstX;x<=lastX;++x) {
            const SourceTile key{static_cast<int>(std::floor((x+0.5f)*spacing_/size)),static_cast<int>(std::floor((y+0.5f)*spacing_/size))};
            const auto it=tiles_.find(key);if(it==tiles_.end())continue;auto& t=it->second;
            const int dx=x-t.x,dy=y-t.y;if(dx<0||dy<0||dx>=t.width||dy>=t.height)continue;
            const auto spot=SpotOf(key,x,y,spacing_,size,world.Worldspace());
            const auto index=static_cast<unsigned>(dy*t.width+dx);
            const int ownX=static_cast<int>(std::floor((spot.x-static_cast<float>(blocks.cellX)*GroundBlocks::kCell)/GroundBlocks::kUnits)),ownY=static_cast<int>(std::floor((spot.y-static_cast<float>(blocks.cellY)*GroundBlocks::kCell)/GroundBlocks::kUnits));
            if(ownX!=bx||ownY!=by||!t.cells.Decided(index))continue;
            t.cells.Reopen(index);++out.reopened;
        }
    }
    return out;
}
void Density::SetAside(Tile& tile,Tile::AsideCell cell,float margin,Vec3 center) {
    const auto whole=static_cast<unsigned>(std::clamp(margin,0.0f,static_cast<float>(1u<<kAsideClasses)));
    const int k=whole?static_cast<int>(std::bit_width(whole))-1:0;
    const int j=std::min(std::max(k-1,0),static_cast<int>(kAsideClasses)-1);const float move=static_cast<float>(1u<<j);
    auto& list=tile.aside[static_cast<std::size_t>(j)];
    const float allowed=k>0?move:0.0f;
    if(list.empty()||Distance(center,list.back().from)>allowed*allowed)list.push_back({center,move,{}});
    list.back().cells.push_back(cell);
}
DensityStats Density::Update(World& world,std::span<const SourceTile> terrainTiles,Vec3 center,float time,const DensitySettings& s,const DensitySampler& sampler) {
    DensityStats stats;
    if(!sampler||!Valid(center)||!std::isfinite(time)||!std::isfinite(s.spacing)||s.spacing<16||!std::isfinite(s.range)||s.range<=0||!std::isfinite(s.milliseconds)||s.milliseconds<=0||!std::isfinite(s.edgeWidth)||s.edgeWidth<0||s.edgeWidth>512||!std::isfinite(s.edgeMinScale)||s.edgeMinScale<0.1f||s.edgeMinScale>1)return stats;
    const auto started=Clock::now();
    if(epoch_!=world.Epoch()||spacing_!=s.spacing) {tiles_.clear();epoch_=world.Epoch();spacing_=s.spacing;lastTrim_=-1;focus_=center;reclaimFloor_=std::numeric_limits<float>::infinity();filling_=true;fillStart_=time;catching_=false;keptUpSince_=-1;}
    if(!(s.fillMilliseconds>0))filling_=false;
    if(!(s.catchUpMilliseconds>0))catching_=false;
    if(time<fillStart_)fillStart_=time;
    const bool filling=filling_,catchUp=catching_&&!filling,burst=filling||catchUp;
    const unsigned probes=burst?s.probes*kFillProbeFactor:s.probes;
    const float budget=filling?std::max(s.milliseconds,s.fillMilliseconds):catchUp?std::max(s.milliseconds,s.catchUpMilliseconds):s.milliseconds;
    const auto size=world.Configuration().tileSize;
    std::vector<SourceTile> sources(terrainTiles.begin(),terrainTiles.end());
    std::sort(sources.begin(),sources.end());sources.erase(std::unique(sources.begin(),sources.end()),sources.end());
    {PhaseTimer timer{stats.timing.retainMs};stats.retired=static_cast<unsigned>(world.RetainTerrainTiles(sources));}
    for(auto it=tiles_.begin();it!=tiles_.end();)if(!std::binary_search(sources.begin(),sources.end(),it->first))it=tiles_.erase(it);else ++it;
    for(auto key:sources)if(!tiles_.contains(key)) {
        Tile t;t.owner=key;t.x=static_cast<int>(std::ceil(key.x*size/s.spacing-0.5f));t.y=static_cast<int>(std::ceil(key.y*size/s.spacing-0.5f));
        t.width=static_cast<int>(std::ceil((key.x+1)*size/s.spacing-0.5f))-t.x;t.height=static_cast<int>(std::ceil((key.y+1)*size/s.spacing-0.5f))-t.y;
        const auto count=static_cast<unsigned>(t.width*t.height);if(!count)continue;
        unsigned step=count/2+1;while(std::gcd(step,count)!=1)++step;
        t.cells=PendingCells{count,Hash(static_cast<unsigned>(key.x)^Hash(static_cast<unsigned>(key.y)))%count,step};
        tiles_.emplace(key,std::move(t));
    }
    auto reopen=[&](Vec3 p) {
        const int x=static_cast<int>(std::floor(p.x/s.spacing)),y=static_cast<int>(std::floor(p.y/s.spacing));
        const SourceTile key{static_cast<int>(std::floor((x+0.5f)*s.spacing/size)),static_cast<int>(std::floor((y+0.5f)*s.spacing/size))};
        auto it=tiles_.find(key);if(it==tiles_.end())return;auto& t=it->second;
        const int dx=x-t.x,dy=y-t.y;if(dx>=0&&dy>=0&&dx<t.width&&dy<t.height)t.cells.Reopen(dy*t.width+dx);
    };
    if(range_!=s.range||Distance(center,focus_)>s.spacing*s.spacing*4) {for(auto& [key,t]:tiles_)t.cells.Wake();focus_=center;range_=s.range;reclaimFloor_=std::numeric_limits<float>::infinity();}
    if(lastTrim_<0||time-lastTrim_>=0.5f) {
        const auto trimStart=Clock::now();
        bool trimIncomplete=false;
        const auto removed=world.TrimGenerated(center,s.range+512,kRetireBatch,&trimIncomplete,&s.thinning);stats.retired+=static_cast<unsigned>(removed.size());
        stats.retireLimitHits=removed.size()==kRetireBatch?1u:0u;
        stats.trimScanLimitHits=trimIncomplete&&removed.size()<kRetireBatch?1u:0u;
        lastTrim_=trimIncomplete?time-0.5f:time;
        for(auto p:removed)reopen(p);
        stats.timing.trimMs=Milliseconds(trimStart);
    }
    {
        PhaseTimer timer{stats.timing.recheckMs};
        std::vector<Tile::AsideCell> due;
        for(auto& [key,t]:tiles_) {
            due.clear();
            for(auto& list:t.aside)for(std::size_t i=0;i<list.size();) {
                if(Distance(center,list[i].from)<list[i].move*list[i].move) {++i;continue;}
                due.insert(due.end(),list[i].cells.begin(),list[i].cells.end());
                list.erase(list.begin()+static_cast<std::ptrdiff_t>(i));
            }
            for(const auto& cell:due) {
                const float d=std::sqrt(Distance({cell.x,cell.y,0},center));
                if(d<cell.reach) {t.cells.Reopen(cell.cell);++stats.recalled;}
                else {SetAside(t,cell,d-kAsideGrace*cell.reach,center);++stats.rechecked;}
            }
        }
    }
    for(auto& [key,t]:tiles_)for(std::size_t i=0;i<t.retries.size();) {
        if(t.retries[i].due>time) {++i;continue;}
        t.cells.Reopen(t.retries[i].cell);++stats.retried;t.retries[i]=t.retries.back();t.retries.pop_back();
    }
    for(auto& [key,t]:tiles_)if(t.released&&t.awaitSince<0&&!t.cells.Ready())t.released=false;
    std::vector<std::pair<float,Tile*>> order;
    for(auto& [key,t]:tiles_)if(t.cells.Ready()&&time>=t.retry) {
        const float dx=std::max({key.x*size-center.x,0.0f,center.x-(key.x+1)*size});
        const float dy=std::max({key.y*size-center.y,0.0f,center.y-(key.y+1)*size});
        if(dx*dx+dy*dy>s.range*s.range) {++stats.outsideTiles;continue;}
        order.emplace_back(Distance(center,{(key.x+0.5f)*size,(key.y+0.5f)*size,0}),&t);
    }
    std::sort(order.begin(),order.end(),[](auto a,auto b){return a.first<b.first;});
    stats.timing.setupMs=Milliseconds(started);
    std::vector<Root> accepted;
    std::vector<std::uint8_t> afterCapture;
    const auto maxRoots=world.Configuration().maxRoots;
    bool dry=false,keptUp=false;
    auto tileDistance=[&](const Tile& tile) {
        const float dx=std::max({tile.owner.x*size-center.x,0.0f,center.x-(tile.owner.x+1)*size});
        const float dy=std::max({tile.owner.y*size-center.y,0.0f,center.y-(tile.owner.y+1)*size});
        return std::sqrt(dx*dx+dy*dy);
    };
    for(auto [distance,t]:order) {
        const float farX=std::max(std::abs(t->owner.x*size-center.x),std::abs((t->owner.x+1)*size-center.x));
        const float farY=std::max(std::abs(t->owner.y*size-center.y),std::abs((t->owner.y+1)*size-center.y));
        const bool interior=farX*farX+farY*farY<=s.range*s.range;
        constexpr float margin=256;
        if(!interior) {
            PhaseTimer timer{stats.timing.maskMs};
            if(t->maskRange!=s.range||Distance(t->maskCenter,center)>margin*margin) {
                t->maskCenter=center;t->maskRange=s.range;t->maskRow=0;t->eligible=t->cells.EmptyMask();t->cells.Wake();
            }
            while(t->maskRow<t->height) {
                if(std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-started).count()>=budget)goto finished;
                const auto [lo,hi]=CircleRow(t->x,t->y+t->maskRow,t->width,s.spacing,t->maskCenter.x,t->maskCenter.y,s.range,margin);
                for(int column=lo;column<hi;++column)t->cells.Include(t->eligible,t->maskRow*t->width+column);
                ++stats.maskRows;stats.maskCells+=hi-lo;++t->maskRow;
            }
        }
        PhaseTimer walkTimer{stats.timing.walkMs};
        while(t->cells.Ready()&&stats.attempted<probes&&stats.scanned<probes*16) {
            if(std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-started).count()>=budget)goto finished;
            PendingScan scan;const auto next=t->cells.Next(scan,interior?std::span<const std::uint64_t>{}:t->eligible);stats.scanned+=scan.candidates;stats.words+=scan.words;stats.skipped+=scan.skipped;
            if(!next)break;const unsigned index=*next;
            const int x=t->x+static_cast<int>(index%t->width),y=t->y+static_cast<int>(index/t->width);
            const auto spot=SpotOf(t->owner,x,y,s.spacing,size,world.Worldspace());const auto seed=spot.seed;
            Vec3 p{spot.x,spot.y,center.z};
            if(Distance(p,center)>s.range*s.range)continue;
            auto atCapacity=[&] {return world.RootCount()+accepted.size()>=maxRoots||world.RootCount()-world.NativeCount()+accepted.size()>=s.maxGenerated;};
            const float away=std::sqrt(Distance(p,center)),gain=std::max(4*s.spacing,size*0.5f);
            if(!s.thinning.Wanted(seed,away)) {
                const float reach=s.thinning.full/std::sqrt(std::max(RootRank(seed),1e-6f));
                t->cells.Defer(index);SetAside(*t,{index,p.x,p.y,reach},away-kAsideGrace*reach,center);++stats.deferred;
                continue;
            }
            if(atCapacity()&&(away+gain>=reclaimFloor_||stats.reclaimed>=s.reclaimPerUpdate)) {stats.capped=true;t->cells.Wake();goto finished;}
            ++stats.attempted;const auto sample=sampler(p);stats.passedThrough+=sample.passedThrough?1u:0u;stats.rayMs+=sample.rayMicroseconds*0.001;
            stats.rays+=sample.rayCast?1u:0u;stats.rayless+=sample.rayless?1u:0u;stats.checked+=sample.checked?1u:0u;stats.missed+=sample.missed?1u:0u;
            stats.proving+=sample.proving?1u:0u;stats.found+=sample.found?1u:0u;stats.meshProbes+=sample.onMesh?1u:0u;
            const auto reason=static_cast<unsigned>(sample.reason);if(reason<stats.reasons.size())++stats.reasons[reason];
            if(sample.reason==DensityReason::AwaitCapture) {if(t->awaitSince<0) {t->awaitSince=time;t->awaitFrom=tileDistance(*t);}}
            else if(t->awaitSince>=0) {
                const float waited=std::max(time-t->awaitSince,0.0f),now=tileDistance(*t);
                ++stats.captureWaits;stats.captureWaitSeconds+=waited;stats.captureWaitLongest=std::max(stats.captureWaitLongest,waited);
                if(stats.captureWaitNearest<0||now<stats.captureWaitNearest) {stats.captureWaitNearest=now;stats.captureWaitNearestFrom=t->awaitFrom;stats.captureWaitNearestSeconds=waited;}
                t->awaitSince=-1;t->released=true;
            }
            if(sample.status==GroundStatus::Unavailable) {
                ++stats.unavailable;
                if(sample.reason!=DensityReason::NoCollision) {t->cells.Wake();t->retry=time+0.5f;break;}
                auto& wait=t->waits[index];wait=wait>0?std::min(wait*2,kRetryLongest):kRetryFirst;
                t->cells.Defer(index);t->retries.push_back({index,time+wait});continue;
            }
            if(!t->waits.empty())t->waits.erase(index);
            if(sample.status!=GroundStatus::Valid||!std::isfinite(sample.height)||std::abs(sample.height)>=4000000) {t->cells.Resolve(index);++stats.rejected;continue;}
            if(atCapacity()) {
                std::vector<Vec3> victims;
                {PhaseTimer timer{stats.timing.reclaimMs};victims=world.ReclaimDistantGenerated(center,away,gain,std::min(s.reclaimPerUpdate-stats.reclaimed,kReclaimBatch));}
                for(auto victim:victims)reopen(victim);
                stats.reclaimed+=static_cast<unsigned>(victims.size());stats.retired+=static_cast<unsigned>(victims.size());
                if(victims.empty())reclaimFloor_=away+gain;
                if(victims.empty()||atCapacity()) {stats.capped=true;t->cells.Wake();goto finished;}
            }
            t->cells.Resolve(index);
            p.z=sample.height;Root root{p,seed};root.spawnTime=time;
            if(s.spread>0) {
                const auto n=sample.normal;const float length=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
                if(Valid(n)&&length>0.99f&&length<1.01f&&n.z>=kLeastUp)root.normal=n;
                root.spread=s.spread;root.groundTime=time;
            }
            root.edge=std::clamp(std::isfinite(sample.edge)?sample.edge:1.0f,0.0f,1.0f);
            const float edgeScale=s.edgeMinScale+(1-s.edgeMinScale)*root.edge*root.edge;
            const float random=static_cast<float>(Hash(seed+11)>>8)/16777216.0f;
            const unsigned speciesLimit=std::max(s.speciesLimit,1u),own=std::min(OwnSpecies(sample.species),speciesLimit-1),under=UnderSpecies(sample.species);
            root.species=own|((under<=speciesLimit?under:0u)<<kUnderShift);
            const float variation=own<kMaxSpecies&&s.sizeVariation[own]>=0?s.sizeVariation[own]:world.Configuration().edgeVariation;
            const unsigned tufted=under>0&&under<=speciesLimit?under-1:own;
            const float tuft=tufted<kMaxSpecies?TuftFactor(p.x,p.y,s.tufts[tufted]):1;
            root.scale=std::max(edgeScale*(1+variation*(2*random-1))*tuft,0.05f);
            stats.meshAccepted+=sample.onMesh?1u:0u;
            accepted.push_back(root);afterCapture.push_back(t->released?1:0);
        }
        if(stats.attempted>=probes||stats.scanned>=probes*16)break;
    }
    dry=stats.attempted<probes&&stats.scanned<probes*16;
    keptUp=dry&&stats.attempted<s.probes&&stats.scanned<s.probes*16&&Milliseconds(started)<s.milliseconds;
finished:
    for(const auto& [key,t]:tiles_)stats.retrying+=static_cast<unsigned>(t.retries.size());
    stats.filling=filling;stats.catchingUp=catchUp;
    if(catchUp) {
        if(stats.capped)catching_=false;
        else if(!keptUp)keptUpSince_=-1;
        else {if(keptUpSince_<0||time<keptUpSince_)keptUpSince_=time;if(time-keptUpSince_>=s.catchUpHold)catching_=false;}
    }
    if(filling) {
        const float reach=s.thinning.Active()?std::min(s.thinning.full,s.range):s.range;
        bool waiting=!tiles_.contains(SourceTile{static_cast<int>(std::floor(center.x/size)),static_cast<int>(std::floor(center.y/size))});
        for(const auto& [key,t]:tiles_) {
            if(waiting)break;
            if(time>=t.retry||!t.cells.Pending())continue;
            const float dx=std::max({key.x*size-center.x,0.0f,center.x-(key.x+1)*size});
            const float dy=std::max({key.y*size-center.y,0.0f,center.y-(key.y+1)*size});
            waiting=dx*dx+dy*dy<=reach*reach;
        }
        const bool grown=(dry||stats.capped)&&!waiting;
        if(grown||time-fillStart_>=kFillLongest) {filling_=false;stats.fillEnded=time-fillStart_;stats.fillTimedOut=!grown;}
    }
    {PhaseTimer timer{stats.timing.insertMs};stats.accepted=static_cast<unsigned>(world.Insert(world.Worldspace(),accepted,center,&stats.timing.insertDetail));}
    const float catchReach=CatchUpReach(s);
    bool popped=false;
    for(unsigned i=0;i<stats.accepted&&i<accepted.size();++i) {
        if(accepted[i].edge<0.99f)++stats.edgeFaded;
        const float d=std::sqrt(Distance(accepted[i].position,center));
        if(s.thinning.Active()) {
            const float scale=s.thinning.Scale(d);
            if((scale-RootRank(accepted[i].seed))/(s.thinning.band*scale)<0.5f) {++stats.newFadingIn;continue;}
        }
        if(stats.nearestNew<0||d<stats.nearestNew)stats.nearestNew=d;
        stats.newWithin1000+=d<1000?1u:0u;stats.newWithin2500+=d<2500?1u:0u;stats.newWithin5000+=d<5000?1u:0u;
        const bool held=i<afterCapture.size()&&afterCapture[i];
        stats.newAfterCapture+=held&&d<5000?1u:0u;
        popped=popped||(d<catchReach&&!held);
    }
    if(popped&&!filling&&s.catchUpMilliseconds>0) {stats.catchUpStarted=!catchUp;catching_=true;keptUpSince_=-1;}
    stats.timing.totalMs=Milliseconds(started);return stats;
}
}
