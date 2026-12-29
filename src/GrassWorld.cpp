// SPDX-License-Identifier: GPL-3.0-only
#include "GrassWorld.h"
#include "GrassCulling.h"
#include "GrassSpecies.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>

namespace NMN::Grass
{
namespace {
std::uint32_t Hash(std::uint32_t n) { n ^= n >> 16; n *= 0x7feb352du; n ^= n >> 15; n *= 0x846ca68bu; return n ^ (n >> 16); }
float Random(std::uint32_t n) { return static_cast<float>(Hash(n) >> 8) / 16777216.0f; }
float Heading(std::uint32_t seed,std::uint32_t clump,float coherence) {
    const auto phase=Hash(seed)>>8;
    auto delta=static_cast<std::int32_t>(Hash(clump+7)>>8)-static_cast<std::int32_t>(phase);
    if(delta>8388608)delta-=16777216;if(delta < -8388608)delta+=16777216;
    return (static_cast<float>(phase)+static_cast<float>(delta)*coherence)*(6.2831853f/16777216.0f);
}
float Distance2(Vec3 a, Vec3 b) { return (a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y); }
auto Quantize(float n) { return static_cast<std::int32_t>(std::round(n*4.0f)); }
}
bool Valid(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && std::abs(p.x)<4000000 && std::abs(p.y)<4000000 && std::abs(p.z)<4000000; }
float HalfToFloat(std::uint16_t value) {
    const float sign = (value & 0x8000) ? -1.0f : 1.0f;
    const auto exponent = (value >> 10) & 31;
    const auto mantissa = value & 1023;
    if (exponent == 31) return mantissa ? std::numeric_limits<float>::quiet_NaN() : sign*std::numeric_limits<float>::infinity();
    return sign * (exponent ? std::ldexp(1.0f + mantissa/1024.0f, exponent-15) : std::ldexp(static_cast<float>(mantissa),-24));
}
std::uint32_t PositionSeed(Vec3 p) { return Hash(static_cast<std::uint32_t>(Quantize(p.x))) ^ Hash(static_cast<std::uint32_t>(Quantize(p.y))+17u) ^ Hash(static_cast<std::uint32_t>(Quantize(p.z))+31u); }
bool TileVisible(Vec3 lo, Vec3 hi, const View& v) {
    if (!v.cull) return true;
    unsigned outside = 63;
    for (unsigned corner=0;corner<8;++corner) {
        const float p[4]{(corner&1?hi.x:lo.x)-v.adjust.x,(corner&2?hi.y:lo.y)-v.adjust.y,(corner&4?hi.z:lo.z)-v.adjust.z,1};
        float eye[4]{}, clip[4]{};
        for(unsigned j=0;j<4;++j) for(unsigned k=0;k<4;++k) eye[j]+=p[k]*v.view[k*4+j];
        for(unsigned j=0;j<4;++j) for(unsigned k=0;k<4;++k) clip[j]+=eye[k]*v.projection[k*4+j];
        unsigned bits=0;
        if(clip[0]<-clip[3]) bits|=1; if(clip[0]>clip[3]) bits|=2;
        if(clip[1]<-clip[3]) bits|=4; if(clip[1]>clip[3]) bits|=8;
        if(clip[2]<0) bits|=16; if(clip[2]>clip[3]) bits|=32;
        outside &= bits;
    }
    return outside==0;
}
World::TileKey World::Key(Vec3 p) const { return {static_cast<std::int32_t>(std::floor(p.x/limits_.tileSize)),static_cast<std::int32_t>(std::floor(p.y/limits_.tileSize))}; }
void World::ChangedTopology() {++revision_;++topology_;updates_.Clear();tileUpdates_.Clear();lostUpdatesThrough_=revision_;}
void World::WriteRoot(unsigned index,GpuRoot root) {
    gpuRoots_[index]=root;
    if(updates_.Full())lostUpdatesThrough_=std::max(lostUpdatesThrough_,updates_.Oldest().revision);
    updates_.Push({revision_+1,{index,root}});
}
void World::WriteTile(unsigned index,GpuTile tile) {
    gpuTiles_[index]=tile;
    if(tileUpdates_.Full())lostUpdatesThrough_=std::max(lostUpdatesThrough_,tileUpdates_.Oldest().revision);
    tileUpdates_.Push({revision_+1,{index,tile}});
}
void World::FreeRoot(unsigned index) {WriteRoot(index,{Root{},~0u});freeRoots_.push_back(index);}
void World::FreeTile(const Tile& tile) {
    for(const auto& [key,root]:tile.roots)FreeRoot(root.gpuIndex);
    WriteTile(tile.gpuIndex,{});freeTiles_.push_back(tile.gpuIndex);
}
void World::Reset(std::uint64_t id) {
    tiles_.clear();gpuRoots_.clear();gpuTiles_.clear();freeRoots_.clear();freeTiles_.clear();
    trimCursor_.reset();
    gpuRoots_.reserve(limits_.maxRoots);gpuTiles_.reserve(limits_.maxTiles);freeRoots_.reserve(limits_.maxRoots);freeTiles_.reserve(limits_.maxTiles);
    roots_=nativeRoots_=0;worldspace_=id;++epoch_;ChangedTopology();
}
void World::Reconfigure(Limits limits,Vec3 center,bool clearGenerated,bool reprobe) {
    std::vector<Root> retained;retained.reserve(roots_);
    for(const auto& [key,tile]:tiles_)for(const auto& [position,stored]:tile.roots) {
        auto root=stored.value;if(clearGenerated&&root.spawnTime>=0)continue;
        if(reprobe) {root.normal={0,0,1};root.spread=0;root.groundTime=0;}
        retained.push_back(root);
    }
    std::stable_sort(retained.begin(),retained.end(),[&](const Root& a,const Root& b){
        if((a.spawnTime<0)!=(b.spawnTime<0))return a.spawnTime<0;
        return Distance2(a.position,center)<Distance2(b.position,center);
    });
    limits_=limits;Reset(worldspace_);Insert(worldspace_,retained,center);
}
void World::Evict(Vec3 center) {
    const float range=limits_.farEnd+limits_.tileSize*2;
    bool changed=false;
    for(auto i=tiles_.begin();i!=tiles_.end();) {
        Vec3 middle{(i->first.x+0.5f)*limits_.tileSize,(i->first.y+0.5f)*limits_.tileSize,0};
        if(Distance2(center,middle)>range*range) {FreeTile(i->second);roots_-=i->second.roots.size();nativeRoots_-=i->second.nativeCount;i=tiles_.erase(i);changed=true;} else ++i;
    }
    if(changed)++revision_;
}
std::size_t World::Insert(std::uint64_t id,std::span<const Root> points,Vec3 center,InsertTiming* timing) {
    if(timing)*timing={};
    if(id!=worldspace_ || !Valid(center)) return 0;
    using Clock=std::chrono::steady_clock;
    auto elapsed=[](Clock::time_point start) {return std::chrono::duration<double,std::milli>(Clock::now()-start).count();};
    const auto evictStart=Clock::now();
    Evict(center);
    if(timing)timing->evictMs=elapsed(evictStart);
    std::size_t added=0;
    std::vector<TileKey> changedTiles;
    const float range=limits_.farEnd+limits_.tileSize;
    const auto loopStart=Clock::now();
    for(const auto& root:points) {
        if(!Valid(root.position) || Distance2(root.position,center)>range*range) continue;
        const auto lookupStart=Clock::now();
        const auto key=Key(root.position);
        auto tile=tiles_.find(key);
        if(tile==tiles_.end()) {
            if(tiles_.size()>=limits_.maxTiles || roots_>=limits_.maxRoots) continue;
            tile=tiles_.try_emplace(key,Pool(),root.position.z).first;
            if(timing)++timing->newTiles;
            if(freeTiles_.empty()) {tile->second.gpuIndex=static_cast<unsigned>(gpuTiles_.size());gpuTiles_.push_back({});}
            else {tile->second.gpuIndex=freeTiles_.back();freeTiles_.pop_back();}
        }
        if(timing)timing->lookupMs+=elapsed(lookupStart);
        if(roots_>=limits_.maxRoots) continue;
        const auto p=root.position;
        const RootKey rootKey{Quantize(p.x),Quantize(p.y),Quantize(p.z)};
        const auto mapStart=Clock::now();
        auto [stored,inserted]=tile->second.roots.emplace(rootKey,StoredRoot{root});
        if(timing)timing->mapMs+=elapsed(mapStart);
        if(inserted) {
            const auto recordStart=Clock::now();
            unsigned index;
            if(freeRoots_.empty()) {index=static_cast<unsigned>(gpuRoots_.size());gpuRoots_.push_back({});}
            else {index=freeRoots_.back();freeRoots_.pop_back();}
            stored->second.gpuIndex=index;WriteRoot(index,{root,tile->second.gpuIndex});
            ++roots_; ++added;
            if(root.spawnTime<0) {++nativeRoots_;++tile->second.nativeCount;}
            if(root.spread==0)tile->second.groundPending.push_back(rootKey);
            tile->second.minZ=std::min(tile->second.minZ,p.z);
            tile->second.maxZ=std::max(tile->second.maxZ,p.z);
            changedTiles.push_back(key);
            if(timing)timing->recordMs+=elapsed(recordStart);
        }
    }
    if(timing)timing->loopMs=elapsed(loopStart);
    const auto finalizeStart=Clock::now();
    if(added) {
        std::sort(changedTiles.begin(),changedTiles.end());changedTiles.erase(std::unique(changedTiles.begin(),changedTiles.end()),changedTiles.end());
        for(auto key:changedTiles) {const auto& tile=tiles_.at(key);WriteTile(tile.gpuIndex,Bounds(key,tile));}
        ++revision_;
    }
    if(timing)timing->finalizeMs=elapsed(finalizeStart);
    return added;
}
std::size_t World::RetainTerrainTiles(std::span<const SourceTile> allowed) {
    std::size_t removed=0;
    for(auto it=tiles_.begin();it!=tiles_.end();) {
        if(std::binary_search(allowed.begin(),allowed.end(),SourceTile{it->first.x,it->first.y})) {++it;continue;}
        FreeTile(it->second);removed+=it->second.roots.size();roots_-=it->second.roots.size();nativeRoots_-=it->second.nativeCount;it=tiles_.erase(it);
    }
    if(removed)++revision_;return removed;
}
std::size_t World::RemoveGenerated(std::span<const GroundBlocks> changed) {
    std::size_t removed=0;
    for(auto it=tiles_.begin();it!=tiles_.end();) {
        auto& tile=it->second;const float x0=static_cast<float>(it->first.x)*limits_.tileSize,y0=static_cast<float>(it->first.y)*limits_.tileSize;
        bool cleared=false;
        for(const auto& blocks:changed) {
            const float cellX=static_cast<float>(blocks.cellX)*GroundBlocks::kCell,cellY=static_cast<float>(blocks.cellY)*GroundBlocks::kCell;
            if(x0>=cellX+GroundBlocks::kCell||y0>=cellY+GroundBlocks::kCell||x0+limits_.tileSize<=cellX||y0+limits_.tileSize<=cellY||blocks.changed.none())continue;
            for(auto root=tile.roots.begin();root!=tile.roots.end();) {
                const auto& value=root->second.value;
                if(value.spawnTime<0||!blocks.Holds(value.position.x,value.position.y)) {++root;continue;}
                FreeRoot(root->second.gpuIndex);root=tile.roots.erase(root);--roots_;++removed;cleared=true;
            }
        }
        if(tile.roots.empty()&&cleared) {WriteTile(tile.gpuIndex,{});freeTiles_.push_back(tile.gpuIndex);it=tiles_.erase(it);}
        else {if(cleared)WriteTile(tile.gpuIndex,Bounds(it->first,tile));++it;}
    }
    if(removed)++revision_;return removed;
}
std::vector<Vec3> World::TrimGenerated(Vec3 center,float range,unsigned budget,bool* incomplete,const NearThinning* thinning) {
    std::vector<Vec3> removed;
    if(incomplete)*incomplete=false;
    if(!budget||!Valid(center)||!std::isfinite(range)||range<=0||range>=4000000)return removed;
    const float range2=range*range;
    const bool thin=thinning&&thinning->Active();
    const float keep=thin?std::min(range,thinning->full*std::sqrt(1+thinning->hysteresis)):range,keep2=keep*keep;
    constexpr unsigned scanLimit=kTrimScanLimit;
    unsigned scanned=0;
    bool paused=false;
    const auto saved=trimCursor_;
    auto it=saved?tiles_.lower_bound(saved->first):tiles_.begin();
    bool resume=saved&&it!=tiles_.end()&&it->first==saved->first;
    trimCursor_.reset();
    for(;it!=tiles_.end()&&removed.size()<budget;) {
        auto& tile=it->second;
        const float x=std::max(std::abs(center.x-it->first.x*limits_.tileSize),std::abs(center.x-(it->first.x+1)*limits_.tileSize));
        const float y=std::max(std::abs(center.y-it->first.y*limits_.tileSize),std::abs(center.y-(it->first.y+1)*limits_.tileSize));
        if(tile.nativeCount==tile.roots.size()||x*x+y*y<=keep2) {++it;resume=false;continue;}
        bool changed=false;
        auto root=resume?tile.roots.lower_bound(saved->second):tile.roots.begin();
        resume=false;
        for(;root!=tile.roots.end()&&removed.size()<budget;) {
            if(scanned>=scanLimit) {paused=true;trimCursor_=std::pair{it->first,root->first};break;}
            ++scanned;
            const auto& value=root->second.value;
            const float d2=Distance2(center,value.position);
            if(value.spawnTime>=0&&(d2>range2||(thin&&d2>keep2&&thinning->Unwanted(value.seed,std::sqrt(d2))))) {
                removed.push_back(root->second.value.position);FreeRoot(root->second.gpuIndex);root=tile.roots.erase(root);--roots_;changed=true;
            }else ++root;
        }
        if(!paused&&removed.size()==budget&&root!=tile.roots.end())trimCursor_=std::pair{it->first,root->first};
        if(tile.roots.empty()) {WriteTile(tile.gpuIndex,{});freeTiles_.push_back(tile.gpuIndex);it=tiles_.erase(it);}
        else {if(changed)WriteTile(tile.gpuIndex,Bounds(it->first,tile));++it;}
        if(paused||removed.size()==budget)break;
    }
    if(!trimCursor_&&it!=tiles_.end())trimCursor_=std::pair{it->first,RootKey{std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::min(),std::numeric_limits<std::int32_t>::min()}};
    if(incomplete)*incomplete=trimCursor_.has_value();
    if(!removed.empty())++revision_;return removed;
}
std::vector<Vec3> World::ReclaimDistantGenerated(Vec3 center,float candidateDistance,float margin,unsigned budget) {
    std::vector<Vec3> removed;
    if(!budget||!Valid(center)||!std::isfinite(candidateDistance)||candidateDistance<0||!std::isfinite(margin)||margin<0)return removed;
    const float threshold=candidateDistance+margin,threshold2=threshold*threshold;
    std::vector<std::pair<float,TileKey>> farTiles;
    for(const auto& [key,tile]:tiles_)if(tile.nativeCount<tile.roots.size()) {
        const float farX=std::max(std::abs(center.x-key.x*limits_.tileSize),std::abs(center.x-(key.x+1)*limits_.tileSize));
        const float farY=std::max(std::abs(center.y-key.y*limits_.tileSize),std::abs(center.y-(key.y+1)*limits_.tileSize));
        if(farX*farX+farY*farY<=threshold2)continue;
        const Vec3 middle{(key.x+0.5f)*limits_.tileSize,(key.y+0.5f)*limits_.tileSize,0};
        farTiles.emplace_back(Distance2(center,middle),key);
    }
    std::sort(farTiles.begin(),farTiles.end(),[](const auto& a,const auto& b){return a.first!=b.first?a.first>b.first:a.second<b.second;});
    for(const auto& [distance,key]:farTiles) {
        auto tileIt=tiles_.find(key);if(tileIt==tiles_.end())continue;
        auto& tile=tileIt->second;bool changed=false;
        const float nearX=std::max({key.x*limits_.tileSize-center.x,0.0f,center.x-(key.x+1)*limits_.tileSize});
        const float nearY=std::max({key.y*limits_.tileSize-center.y,0.0f,center.y-(key.y+1)*limits_.tileSize});
        const bool whole=nearX*nearX+nearY*nearY>threshold2;
        for(auto it=tile.roots.begin();it!=tile.roots.end()&&removed.size()<budget;) {
            const auto& root=it->second.value;
            if(root.spawnTime>=0&&(whole||Distance2(root.position,center)>threshold2)) {
                removed.push_back(root.position);FreeRoot(it->second.gpuIndex);it=tile.roots.erase(it);--roots_;changed=true;
            }else ++it;
        }
        if(changed) {
            if(tile.roots.empty()) {WriteTile(tile.gpuIndex,{});freeTiles_.push_back(tile.gpuIndex);tiles_.erase(tileIt);}
            else WriteTile(tile.gpuIndex,Bounds(key,tile));
        }
        if(removed.size()>=budget)break;
    }
    if(!removed.empty())++revision_;return removed;
}
GroundStats World::RefineGround(Vec3 center,float range,unsigned budget,float time,const GroundSampler& sampler) {
    GroundStats stats;
    if(!budget||!sampler||!Valid(center)||!std::isfinite(range)||range<=0||!std::isfinite(time))return stats;
    std::vector<std::pair<float,Tile*>> candidates;
    for(auto& [key,tile]:tiles_) {
        Vec3 middle{(key.x+0.5f)*limits_.tileSize,(key.y+0.5f)*limits_.tileSize,0};
        const float d=Distance2(center,middle),margin=range+limits_.tileSize;
        if(!tile.groundPending.empty()&&time>=tile.groundRetryTime&&d<margin*margin)candidates.emplace_back(d,&tile);
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.first<b.first;});
    unsigned scanned=0;
    for(auto [distance,tile]:candidates) {
        const auto unavailableBefore=stats.unavailable;
        auto remaining=tile->groundPending.size();
        while(remaining--&&stats.attempted<budget&&scanned<budget*16) {
            ++scanned;const auto key=tile->groundPending.front();tile->groundPending.pop_front();
            auto storedIt=tile->roots.find(key);if(storedIt==tile->roots.end())continue;
            auto& stored=storedIt->second;auto& root=stored.value;
            if(root.spread>0)continue;
            if(Distance2(root.position,center)>range*range) {tile->groundPending.push_back(key);continue;}
            ++stats.attempted;const auto patch=sampler(root);
            if(patch.status==GroundStatus::Unavailable) {++stats.unavailable;tile->groundPending.push_back(key);continue;}
            const float length=std::sqrt(patch.normal.x*patch.normal.x+patch.normal.y*patch.normal.y+patch.normal.z*patch.normal.z);
            if(patch.status!=GroundStatus::Valid||!Valid(patch.normal)||!(length>0.99f&&length<1.01f)||patch.normal.z<kLeastUp||!std::isfinite(patch.radius)||patch.radius<=0||patch.radius>32) {++stats.rejected;continue;}
            root.normal=patch.normal;root.spread=patch.radius;root.groundTime=time;++stats.refined;
            WriteRoot(stored.gpuIndex,{root,tile->gpuIndex});
        }
        if(stats.unavailable>unavailableBefore)tile->groundRetryTime=time+0.5f;
        if(stats.attempted>=budget||scanned>=budget*16)break;
    }
    if(stats.refined)++revision_;
    return stats;
}
GpuTile World::Bounds(TileKey key,const Tile& tile) const {
    const float tuft=1+limits_.tuftHeight;
    const float horizontal=(limits_.heightMax*1.75f+limits_.widthMax*45)*tuft+32;
    const float vertical=limits_.heightMax*tuft*4+8;
    return {{key.x*limits_.tileSize-horizontal,key.y*limits_.tileSize-horizontal,tile.minZ-36},0,
        {(key.x+1)*limits_.tileSize+horizontal,(key.y+1)*limits_.tileSize+horizontal,tile.maxZ+vertical+32},static_cast<std::uint32_t>(tile.roots.size())};
}
Snapshot World::Capture() const {
    return {gpuRoots_,gpuTiles_};
}
std::optional<std::vector<RootUpdate>> World::RootUpdatesSince(std::uint64_t revision) const {
    if(revision>revision_||revision<lostUpdatesThrough_)return std::nullopt;
    std::vector<RootUpdate> changes;
    updates_.NewestFirst([&](const Change& change){if(change.revision<=revision)return false;changes.push_back(change.update);return true;});
    std::reverse(changes.begin(),changes.end());
    return changes;
}
std::optional<std::vector<TileUpdate>> World::TileUpdatesSince(std::uint64_t revision) const {
    if(revision>revision_||revision<lostUpdatesThrough_)return std::nullopt;
    std::vector<TileUpdate> changes;
    tileUpdates_.NewestFirst([&](const TileChange& change){if(change.revision<=revision)return false;changes.push_back(change.update);return true;});
    std::reverse(changes.begin(),changes.end());return changes;
}
Frame World::Build(const View& view) const {
    Frame frame;
    const auto planes=BuildClipPlanes(view);
    std::vector<std::pair<float,const Tile*>> visible;
    for(const auto& [key,tile]:tiles_) {
        const auto bounds=Bounds(key,tile);const auto lo=bounds.minimum,hi=bounds.maximum;
        if(!TileVisible(lo,hi,view)) {++frame.culledTiles;continue;}
        visible.emplace_back(Distance2({(lo.x+hi.x)*0.5f,(lo.y+hi.y)*0.5f,0},view.position),&tile);
    }
    std::stable_sort(visible.begin(),visible.end(),[](auto a,auto b){return a.first<b.first;});
    std::uint32_t count=0;
    for(const auto& [distance,tile]:visible) {
        ++frame.tiles;
        for(const auto& [key,stored]:tile->roots) {
            const auto& root=stored.value;
            const float d=std::sqrt(Distance2(root.position,view.position));
            if(d<limits_.minDrawRange||d>=limits_.farEnd||(root.spawnTime>=0&&d>=limits_.generatedRange)) continue;
            if(!ClumpVisible(root,limits_,view,planes)) {++frame.culledRoots;continue;}
            ++frame.roots;
            const unsigned lod=d<limits_.nearEnd?0:d<limits_.middleEnd?1:d<limits_.fourthStart?2:3;
            const float baseDistance=std::min(d,limits_.fourthStart);
            const float t=std::clamp((baseDistance-limits_.nearEnd)/(limits_.farEnd-limits_.nearEnd),0.0f,1.0f);
            float blades=limits_.nearBlades+(limits_.farBlades-limits_.nearBlades)*t;
            if(d>=limits_.fourthStart&&limits_.fourthStart<limits_.farEnd)
                blades=blades+(2.0f-blades)*std::clamp((d-limits_.fourthStart)/(limits_.farEnd-limits_.fourthStart),0.0f,1.0f);
            float farFade=std::clamp((limits_.farEnd-d)/(limits_.farEnd*(lod==3?0.05f:0.15f)),0.0f,1.0f);
            if(limits_.fadeInRange>0)farFade*=std::clamp((d-limits_.minDrawRange)/limits_.fadeInRange,0.0f,1.0f);
            float growth=1,birthWidth=1;
            if(root.spawnTime>=0) {
                const float age=std::clamp((view.time-root.spawnTime)/0.35f,0.0f,1.0f);growth=age*age*(3-2*age);
                farFade*=std::clamp((limits_.generatedRange-d)/(limits_.generatedRange*0.2f),0.0f,1.0f);
                birthWidth=BirthFade(view.time-root.spawnTime);
            }
            const float age=std::clamp((view.time-root.groundTime)/0.35f,0.0f,1.0f);
            const float radius=root.spread*age*age*(3-2*age)*0.70710678f;
            const float clumpBlades=blades*SteepBlades(root.normal.z);
            for(unsigned b=0;b<static_cast<unsigned>(std::ceil(clumpBlades));++b) {
                const float fade=std::clamp(clumpBlades-static_cast<float>(b),0.0f,1.0f)*farFade;
                if(fade<=0) continue;
                if(count>=limits_.maxBlades) {++frame.droppedBlades;continue;}
                const auto seed=root.seed+b*0x9e3779b9u;
                const float angle=Heading(seed,root.seed,limits_.clumpCoherence);
                Vec3 position=root.position;
                if(radius>0) {
                    const float x=(Random(seed+5)*2-1)*radius,y=(Random(seed+6)*2-1)*radius;
                    position={position.x+x,position.y+y,position.z-(root.normal.x*x+root.normal.y*y)/std::max(root.normal.z,kLeastUp)};
                }
                const float height=(limits_.heightMin+Random(seed+1)*(limits_.heightMax-limits_.heightMin))*growth*root.scale;
                const float width=(limits_.widthMin+Random(seed+2)*(limits_.widthMax-limits_.widthMin))*growth*root.scale*birthWidth;
                const float outerWidth=limits_.fourthStart<limits_.farEnd&&d>=limits_.fourthStart?
                    3.0f+9.0f*std::clamp((d-limits_.fourthStart)/(limits_.farEnd-limits_.fourthStart),0.0f,1.0f):1.0f;
                frame.lod[lod].push_back({position,angle,height,width*std::min(limits_.nearBlades/blades,2.0f)*outerWidth*fade,height*(0.3f+Random(seed+3)*0.55f)*(1+0.6f*(1-root.edge)),Random(seed+4)*6.2831853f,d,root.edge+2.0f*static_cast<float>(std::min(OwnSpecies(root.species),kMaxSpecies-1))});
                ++count;
            }
        }
    }
    return frame;
}
}
