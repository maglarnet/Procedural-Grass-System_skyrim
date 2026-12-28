// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <Windows.h>
#include "FarRegion.h"
#include "FarPlacement.h"
#include "GrassSelection.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>

namespace NMN::Grass {
namespace {
constexpr float recenterDistance=2048;
std::jthread worker;
std::atomic<bool> busy{};
std::mutex lock;
struct SourceResult {bool ready{};std::uint64_t worldspace{};std::shared_ptr<const FarSource> source;FarSourceStats stats;std::string error;};
struct PlanResult {bool ready{};std::optional<FarPublication> publication;std::size_t roots{},cells{};FarThinning thinning;FarPlacementStats stats;std::string error;Vec3 center{};unsigned revision{};double milliseconds{};};
struct GroundResult {bool ready{};std::optional<GroundMap> map;double milliseconds{};};
SourceResult sourceResult;
PlanResult planResult;
GroundResult groundResult;
std::uint64_t sourceWorld{};
std::shared_ptr<const FarSource> source;
bool sourceFailed{};
std::optional<FarPublication> pending;
bool planned{};
Vec3 plannedCenter{};
unsigned revision{};
bool groundPlanned{};int groundCenterX{},groundCenterY{};
std::optional<GroundMap> pendingGround;
void Background() {SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);}
void ReadSource(std::stop_token stop,FarSourceRequest request) {
    Background();
    SourceResult result;result.worldspace=request.worldspace;
    auto built=std::make_shared<FarSource>();
    if(BuildFarSource(request,stop,*built,result.stats,result.error))result.source=std::move(built);
    if(stop.stop_requested())return;
    result.ready=true;
    {std::scoped_lock guard(lock);sourceResult=std::move(result);}
    busy.store(false,std::memory_order_release);
}
void Plan(std::stop_token stop,std::shared_ptr<const FarSource> terrain,Vec3 center,unsigned planRevision,Limits farLimits) {
    Background();
    const auto started=std::chrono::steady_clock::now();
    PlanResult result;result.center=center;result.revision=planRevision;
    const float outer=std::min(36000.0f,farLimits.farEnd);
    const auto cache=terrain->Region(center.x,center.y,outer+4096);
    result.cells=cache.cells.size();
    auto built=std::make_unique<World>(farLimits);built->Reset(terrain->worldspace);
    if(!cache.cells.empty()) {
        FarPlacementSettings placement;placement.innerRadius=farLimits.minDrawRange;placement.outerRadius=16000;placement.spacing=kFarInnerSpacing;placement.maxCandidates=524288;
        auto inner=BuildFarCandidates(cache,center,placement);
        placement.innerRadius=16000;placement.outerRadius=std::min(outer,24000.0f);placement.spacing=56;
        auto outerRing=outer>16000?BuildFarCandidates(cache,center,placement):FarPlacementResult{};
        placement.innerRadius=24000;placement.outerRadius=outer;placement.spacing=112;
        auto cardRing=outer>24000?BuildFarCandidates(cache,center,placement):FarPlacementResult{};
        if(inner.stats.invalidSettings||inner.stats.capacityReached||outerRing.stats.invalidSettings||outerRing.stats.capacityReached||cardRing.stats.invalidSettings||cardRing.stats.capacityReached)
            result.error="far candidate planner rejected the region or reached capacity";
        else {
            auto& s=inner.stats;
            for(const auto* ring:{&outerRing,&cardRing}) {
                const auto& o=ring->stats;
                s.grid+=o.grid;s.outsideRing+=o.outsideRing;s.missingTerrain+=o.missingTerrain;s.grassMask+=o.grassMask;s.ruleDensity+=o.ruleDensity;s.paintShare+=o.paintShare;
                s.waterUnknown+=o.waterUnknown;s.submerged+=o.submerged;s.slope+=o.slope;s.accepted+=o.accepted;
                inner.roots.insert(inner.roots.end(),ring->roots.begin(),ring->roots.end());
            }
            result.thinning=ThinFarCandidates(inner.roots,farLimits.maxRoots,center,farLimits.minDrawRange+farLimits.fadeInRange+1024);
            for(auto& root:inner.roots) {root.spread=32;root.groundTime=-1;}
            if(built->Insert(terrain->worldspace,inner.roots,center)!=inner.roots.size())result.error="far resident pool rejected candidate roots";
            result.roots=inner.roots.size();result.stats=s;
        }
    }
    if(stop.stop_requested())return;
    if(result.error.empty()) {
        auto snapshot=built->Capture();
        if(ValidSnapshot(snapshot)) {CountSpecies(snapshot);result.publication=FarPublication{std::move(snapshot),built->RootCount(),built->TileCount(),result.thinning,true};}
        else result.error="far resident pool failed the GPU placement checks";
    }
    built.reset();
    result.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    result.ready=true;
    {std::scoped_lock guard(lock);planResult=std::move(result);}
    busy.store(false,std::memory_order_release);
}
void BuildGround(std::stop_token stop,std::shared_ptr<const FarSource> terrain,int centerX,int centerY) {
    Background();
    const auto started=std::chrono::steady_clock::now();
    GroundResult result;
    constexpr int half=static_cast<int>(GroundMap::kCells/2);
    result.map=BuildGroundMap(*terrain,centerX-half,centerY-half);
    if(stop.stop_requested())return;
    result.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    result.ready=true;
    {std::scoped_lock guard(lock);groundResult=std::move(result);}
    busy.store(false,std::memory_order_release);
}
void Stop() {
    if(worker.joinable()) {worker.request_stop();worker.join();}
    busy.store(false,std::memory_order_release);
}
void Collect() {
    if(busy.load(std::memory_order_acquire))return;
    std::scoped_lock guard(lock);
    if(sourceResult.ready) {
        const auto& s=sourceResult.stats;
        if(sourceResult.source) SKSE::log::info("NMN far source: worldspace {:08X} read from the load order: {} cells ({} with grass) from {} plugins ({} with this worldspace, {} skipped{}), {} LAND ({} overrides), {} LTEX; missing LTEX {}, bad records {}, unresolved water {}; {} MiB of worldspace records in {:.0f} ms; {:.1f} MiB resident",
            sourceResult.worldspace,s.cells,s.grassCells,s.files,s.filesWithWorld,s.skippedFiles,s.firstSkipped.empty()?"":", first "+s.firstSkipped,s.lands,s.landsReplaced,s.ltex,s.missingLtex,s.badRecords,s.unresolvedWater,s.groupBytes/1048576,s.milliseconds,sourceResult.source->Bytes()/1048576.0);
        else SKSE::log::warn("NMN far source: worldspace {:08X}: {}; no far grass here",sourceResult.worldspace,sourceResult.error);
        if(sourceResult.worldspace==sourceWorld) {source=std::move(sourceResult.source);sourceFailed=!source;}
        sourceResult={};
    }
    if(planResult.ready) {
        const auto& s=planResult.stats;
        if(!planResult.error.empty())SKSE::log::warn("NMN far region revision {}: {}; current far pool retained",planResult.revision,planResult.error);
        else {
            const auto& thin=planResult.thinning;
            SKSE::log::info("NMN far region revision {}: {} resident roots from {} cells around {:.1f}/{:.1f} in {:.0f} ms; {}; grid {}, outside ring {}, missing terrain {}, grass mask {}, thin paint {}, rules' density {}, submerged {}, slope {}",
                planResult.revision,planResult.roots,planResult.cells,planResult.center.x,planResult.center.y,planResult.milliseconds,
                thin.active?fmt::format("{} thinned by distance: full density to {:.0f}, kept {:.0f}% at 12000, {:.0f}% at 16000, {:.0f}% at 24000, {:.0f}% at 36000",thin.removed,thin.fullDistance,100*FarKeepProbability(thin,12000),100*FarKeepProbability(thin,16000),100*FarKeepProbability(thin,24000),100*FarKeepProbability(thin,36000)):std::string("none thinned"),
                s.grid,s.outsideRing,s.missingTerrain,s.grassMask,s.paintShare,s.ruleDensity,s.submerged,s.slope);
        }
        if(planResult.publication)pending=std::move(planResult.publication);
        planResult={};
    }
    if(groundResult.ready) {
        if(const auto& m=groundResult.map)
            SKSE::log::info("NMN far ground map: cells {}..{} x {}..{} ({} x {} texels at {:.0f} units), {} source cells ({} with grass), built in {:.0f} ms",
                m->originX,m->originX+static_cast<int>(GroundMap::kCells)-1,m->originY,m->originY+static_cast<int>(GroundMap::kCells)-1,GroundMap::kSize,GroundMap::kSize,GroundMap::kTexel,m->cells,m->grassCells,groundResult.milliseconds);
        pendingGround=std::move(groundResult.map);
        groundResult={};
    }
}
}
void UpdateFarRegion(Vec3 player,std::uint64_t worldspace,const std::function<std::optional<FarSourceRequest>()>& makeRequest,const Limits& farLimits,bool groundMap) {
    Collect();
    if(worldspace!=sourceWorld) {
        Stop();
        {std::scoped_lock guard(lock);sourceResult={};planResult={};groundResult={};}
        source.reset();sourceFailed=false;pending.reset();planned=false;sourceWorld=worldspace;
        groundPlanned=false;pendingGround.reset();
        auto request=makeRequest();
        if(!request) {sourceFailed=true;SKSE::log::info("NMN far source: worldspace {:08X} has no defining plugin in the load order; no far grass here",worldspace);return;}
        request->worldspace=static_cast<std::uint32_t>(worldspace);
        busy.store(true,std::memory_order_release);
        worker=std::jthread([request=std::move(*request)](std::stop_token stop) mutable {ReadSource(stop,std::move(request));});
        return;
    }
    if(!source||busy.load(std::memory_order_acquire))return;
    if(planned&&(player.x-plannedCenter.x)*(player.x-plannedCenter.x)+(player.y-plannedCenter.y)*(player.y-plannedCenter.y)<recenterDistance*recenterDistance) {
        const int cellX=static_cast<int>(std::floor(player.x/4096)),cellY=static_cast<int>(std::floor(player.y/4096));
        if(!groundMap||(groundPlanned&&std::abs(cellX-groundCenterX)<kGroundRecentreCells&&std::abs(cellY-groundCenterY)<kGroundRecentreCells))return;
        groundPlanned=true;groundCenterX=cellX;groundCenterY=cellY;
        busy.store(true,std::memory_order_release);
        worker=std::jthread([terrain=source,cellX,cellY](std::stop_token stop) {BuildGround(stop,terrain,cellX,cellY);});
        return;
    }
    plannedCenter={player.x,player.y,0};planned=true;++revision;
    busy.store(true,std::memory_order_release);
    worker=std::jthread([terrain=source,center=plannedCenter,planRevision=revision,farLimits](std::stop_token stop) {Plan(stop,terrain,center,planRevision,farLimits);});
}
std::optional<FarPublication> TakeFarPublication() {auto out=std::move(pending);pending.reset();return out;}
std::optional<GroundMap> TakeFarGround() {auto out=std::move(pendingGround);pendingGround.reset();return out;}
void ResetFarRegion(bool keepSource) {
    Stop();
    Collect();
    if(!source&&!sourceFailed)sourceWorld=0;
    pending.reset();planned=false;groundPlanned=false;pendingGround.reset();
    if(!keepSource) {source.reset();sourceWorld=0;sourceFailed=false;}
}
}
