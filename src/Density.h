// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include "PendingCells.h"
#include "GrassSpecies.h"
#include <limits>
#include <unordered_map>
namespace NMN::Grass {
enum class DensityReason :unsigned {None,GrassMask,Water,Reference,HeightMismatch,Slope,NoTerrain,NoCollision,Drawn,RuleDensity,PaintShare,AwaitCapture,CityLand,Count};
struct DensitySample {GroundStatus status=GroundStatus::Unavailable;float height{};DensityReason reason{};float edge=1;unsigned species{};bool passedThrough{};float rayMicroseconds{};bool rayCast{},rayless{},checked{},missed{},proving{},found{},onMesh{};Vec3 normal{0,0,1};};
struct DensityTiming {double setupMs{},retainMs{},trimMs{},maskMs{},walkMs{},reclaimMs{},insertMs{},recheckMs{},totalMs{};InsertTiming insertDetail;};
struct DensityStats {unsigned attempted{},accepted{},edgeFaded{},rejected{},unavailable{},retired{},reclaimed{},scanned{},words{},skipped{},outsideTiles{},maskRows{},maskCells{},retireLimitHits{},trimScanLimitHits{},passedThrough{},deferred{},recalled{},rechecked{},retried{},retrying{},rays{},rayless{},checked{},missed{},proving{},found{},meshProbes{},meshAccepted{};double rayMs{};bool capped{},filling{},fillTimedOut{},catchingUp{},catchUpStarted{};float fillEnded=-1;
    float nearestNew=-1;unsigned newWithin1000{},newWithin2500{},newWithin5000{},newFadingIn{};DensityTiming timing;std::array<unsigned,static_cast<unsigned>(DensityReason::Count)> reasons{};
    unsigned captureWaits{};float captureWaitSeconds{},captureWaitLongest{},captureWaitNearest=-1,captureWaitNearestFrom{},captureWaitNearestSeconds{};
    unsigned newAfterCapture{};};
using DensitySampler=std::function<DensitySample(Vec3)>;
constexpr unsigned kReclaimPerUpdate=1024,kReclaimBatch=64;
constexpr unsigned kRetireBatch=512;
constexpr unsigned kAsideClasses=16;
constexpr float kAsideGrace=0.962f;
constexpr float kRetryFirst=0.5f,kRetryLongest=8;
constexpr unsigned kFillProbeFactor=4;
constexpr float kFillLongest=20;
constexpr float kCatchUpHold=1;
struct DensitySettings {float spacing=16,range=8000,milliseconds=1,edgeWidth=192,edgeMinScale=0.3f,fillMilliseconds=0,catchUpMilliseconds=0,catchUpHold=kCatchUpHold,spread=0;unsigned probes=512,maxGenerated=196608,reclaimPerUpdate=kReclaimPerUpdate,speciesLimit=kMaxSpecies;NearThinning thinning;
    std::array<float,kMaxSpecies> sizeVariation=[]{std::array<float,kMaxSpecies> a{};a.fill(-1);return a;}();
    std::array<TuftShape,kMaxSpecies> tufts{};};
inline float CatchUpReach(const DensitySettings& s) {return s.thinning.Active()?std::min(s.thinning.full*2,s.range*0.75f):s.range*0.5f;}
class Density {
public:
    DensityStats Update(World& world,std::span<const SourceTile> terrainTiles,Vec3 center,float time,const DensitySettings& settings,const DensitySampler& sampler);
    struct Regrown {std::size_t removed{},reopened{};};
    Regrown Regrow(World& world,std::span<const GroundBlocks> changed);
private:
    struct Tile {SourceTile owner;int x{},y{},width{},height{};float retry{};PendingCells cells;
        Vec3 maskCenter{};float maskRange=-1;int maskRow{};std::vector<std::uint64_t> eligible;
        struct AsideCell {unsigned cell;float x,y,reach;};
        struct Aside {Vec3 from;float move{};std::vector<AsideCell> cells;};
        std::array<std::vector<Aside>,kAsideClasses> aside;
        struct Retry {unsigned cell;float due;};
        std::vector<Retry> retries;std::unordered_map<unsigned,float> waits;
        float awaitSince=-1,awaitFrom{};bool released{};};
    static void SetAside(Tile& tile,Tile::AsideCell cell,float margin,Vec3 center);
    std::map<SourceTile,Tile> tiles_;
    std::uint64_t epoch_=~std::uint64_t{};
    float spacing_{},range_=-1,lastTrim_=-1;Vec3 focus_{};
    float reclaimFloor_=std::numeric_limits<float>::infinity();
    bool filling_{};float fillStart_{};
    bool catching_{};float keptUpSince_=-1;
};
}
