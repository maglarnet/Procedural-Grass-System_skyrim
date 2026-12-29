// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "EditedLand.h"
#include <array>
#include <cstddef>
#include <compare>
#include <cstdint>
#include <map>
#include <deque>
#include <memory>
#include <memory_resource>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace NMN::Grass
{
struct Vec3 { float x{}, y{}, z{}; };
struct Root { Vec3 position; std::uint32_t seed{}; Vec3 normal{0,0,1}; float spread{},groundTime{},spawnTime=-1; float edge=1,scale=1; std::uint32_t species{}; };
constexpr float kBirthFadeSeconds=1.5f;
inline float BirthFade(float age) {float f=age/kBirthFadeSeconds;f=f<0?0.0f:f>1?1.0f:f;return f*f*(3-2*f);}
constexpr float kLeastUp=0.17364818f;
inline float SteepBlades(float up) {return up<0.70710678f?0.70710678f/(up>kLeastUp?up:kLeastUp):1.0f;}
struct GpuRoot { Root root; std::uint32_t tile{}; };
struct GpuTile { Vec3 minimum; std::uint32_t reserved{}; Vec3 maximum; std::uint32_t count{}; };
static_assert(sizeof(Root)==52 && sizeof(GpuRoot)==56 && sizeof(GpuTile)==32);
static_assert(offsetof(Root,normal)==16 && offsetof(Root,groundTime)==32);
static_assert(offsetof(Root,species)==48 && offsetof(GpuRoot,tile)==52 && offsetof(GpuTile,maximum)==16);
struct SourceTile {std::int32_t x{},y{};auto operator<=>(const SourceTile&) const=default;};
struct Snapshot { std::vector<GpuRoot> roots; std::vector<GpuTile> tiles; std::vector<std::uint32_t> speciesRoots; };
struct InsertTiming {double evictMs{},loopMs{},lookupMs{},mapMs{},recordMs{},finalizeMs{};unsigned newTiles{};};
struct RootUpdate {std::uint32_t index{};GpuRoot value;};
struct TileUpdate {std::uint32_t index{};GpuTile value;};
struct Blade { Vec3 position; float heading; float height, width, lean, phase; float anchorDistance=-1,edge=1; std::uint32_t windNow{},windPrev{},tint{},press{},pressPrev{}; std::uint32_t gustShade{0xFFFF0000u}; };
static_assert(sizeof(Blade) == 64);
static_assert(offsetof(Blade,anchorDistance)==32&&offsetof(Blade,windNow)==40&&offsetof(Blade,tint)==48&&offsetof(Blade,press)==52);
struct Limits {
    float tileSize = 2048, nearEnd = 2500, middleEnd = 6500, farEnd = 16000, fourthStart = 16000;
    std::uint32_t maxTiles = 512, maxRoots = 262144, maxBlades = 524288;
    float heightMin=24,heightMax=56,widthMin=0.7f,widthMax=1.5f;
    float nearBlades=16,farBlades=4;
    float generatedRange=8000;
    float edgeVariation=0.25f;
    float tuftHeight=0;
    float minDrawRange=0,fadeInRange=0;
    bool clumpCulling=true;
    float clumpCoherence=0.30f;
};
struct View {
    Vec3 position;
    std::array<float,16> view{}, projection{};
    Vec3 adjust;
    bool cull = false;
    float time{};
    std::array<float,16> viewProjNow{}, viewProjPrev{};
    Vec3 previousAdjust;
};
inline std::uint32_t GrassHash(std::uint32_t n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
inline float RootRank(std::uint32_t seed) {return static_cast<float>(GrassHash(seed^0xA511E9B3u)>>8)/16777216.0f;}
struct NearThinning {
    float full=0,band=0.25f,hysteresis=0.15f,widthCap=8;
    bool Active() const {return full>0;}
    float Scale(float distance) const {const float r=full/(distance>1?distance:1);return r*r;}
    bool Wanted(std::uint32_t seed,float distance) const {return !Active()||RootRank(seed)<Scale(distance);}
    bool Unwanted(std::uint32_t seed,float distance) const {return Active()&&RootRank(seed)>=Scale(distance)*(1+hysteresis);}
};
inline float NearCoverage(float s,float band) {
    const float whole=s*(1-band);if(whole>=1)return 1;
    const float top=s<1?s:1;
    return whole+(top-whole)*(s-(whole+top)*0.5f)/(band*s);
}
constexpr unsigned kTrimScanLimit=8192;
enum class GroundStatus {Unavailable,Rejected,Valid};
struct GroundPatch {GroundStatus status=GroundStatus::Unavailable;Vec3 normal{0,0,1};float radius{};};
struct GroundStats {std::uint32_t attempted{},refined{},rejected{},unavailable{};};
using GroundSampler=std::function<GroundPatch(const Root&)>;
struct Frame {
    std::array<std::vector<Blade>,4> lod;
    std::uint32_t tiles{}, roots{}, culledTiles{}, droppedBlades{},culledRoots{};
};
float HalfToFloat(std::uint16_t value);
std::uint32_t PositionSeed(Vec3 position);
bool Valid(Vec3 position);
bool TileVisible(Vec3 minimum, Vec3 maximum, const View& view);
template<class T,std::size_t N> class ChangeRing {
public:
    std::size_t Size() const {return count_;}
    bool Full() const {return count_==N;}
    const T& Oldest() const {return items_[head_];}
    void Push(const T& value) {items_[(head_+count_)%N]=value;if(count_<N)++count_;else head_=(head_+1)%N;}
    void Clear() {head_=count_=0;}
    template<class F> void NewestFirst(F&& visit) const {for(std::size_t i=count_;i-->0;)if(!visit(items_[(head_+i)%N]))break;}
private:
    std::vector<T> items_=std::vector<T>(N);
    std::size_t head_{},count_{};
};
class World {
public:
    explicit World(Limits limits = {}) : limits_(limits),pool_(std::make_unique<std::pmr::unsynchronized_pool_resource>()) {}
    ~World() {tiles_.clear();}
    World(World&&) noexcept=default;
    World& operator=(World&&) noexcept=default;
    World(const World&)=delete;
    World& operator=(const World&)=delete;
    void Reset(std::uint64_t worldspace);
    void Reconfigure(Limits limits,Vec3 center,bool clearGenerated,bool reprobe);
    std::size_t Insert(std::uint64_t worldspace, std::span<const Root> roots, Vec3 center, InsertTiming* timing=nullptr);
    void Evict(Vec3 center);
    std::vector<Vec3> TrimGenerated(Vec3 center,float range,unsigned budget,bool* incomplete=nullptr,const NearThinning* thinning=nullptr);
    std::vector<Vec3> ReclaimDistantGenerated(Vec3 center,float candidateDistance,float margin,unsigned budget);
    std::size_t RetainTerrainTiles(std::span<const SourceTile> sortedTiles);
    std::size_t RemoveGenerated(std::span<const GroundBlocks> changed);
    Frame Build(const View& view) const;
    template<class F> void ForEachRoot(Vec3 center,float radius,F&& visit) const {
        for(const auto& [key,tile]:tiles_) {
            const float lx=static_cast<float>(key.x)*limits_.tileSize,ly=static_cast<float>(key.y)*limits_.tileSize;
            const float dx=center.x<lx?lx-center.x:center.x>lx+limits_.tileSize?center.x-lx-limits_.tileSize:0.0f;
            const float dy=center.y<ly?ly-center.y:center.y>ly+limits_.tileSize?center.y-ly-limits_.tileSize:0.0f;
            if(dx*dx+dy*dy>radius*radius)continue;
            for(const auto& [rootKey,stored]:tile.roots)visit(stored.value);
        }
    }
    GroundStats RefineGround(Vec3 center,float range,unsigned budget,float time,const GroundSampler& sampler);
    Snapshot Capture() const;
    std::optional<std::vector<RootUpdate>> RootUpdatesSince(std::uint64_t revision) const;
    std::optional<std::vector<TileUpdate>> TileUpdatesSince(std::uint64_t revision) const;
    unsigned RootSlots() const {return static_cast<unsigned>(gpuRoots_.size());}
    unsigned TileSlots() const {return static_cast<unsigned>(gpuTiles_.size());}
    std::uint64_t Revision() const { return revision_; }
    std::uint64_t Topology() const { return topology_; }
    const Limits& Configuration() const { return limits_; }
    std::size_t RootCount() const { return roots_; }
    std::size_t TileCount() const { return tiles_.size(); }
    std::uint64_t Worldspace() const { return worldspace_; }
    std::uint64_t Epoch() const {return epoch_;}
    std::size_t NativeCount() const {return nativeRoots_;}
private:
    struct TileKey { std::int32_t x,y; auto operator<=>(const TileKey&) const = default; };
    struct RootKey { std::int32_t x,y,z; auto operator<=>(const RootKey&) const = default; };
    struct StoredRoot {Root value;std::uint32_t gpuIndex{};};
    struct Tile {
        Tile(std::pmr::memory_resource* pool,float z) : roots(pool),minZ(z),maxZ(z),groundPending(pool) {}
        std::pmr::map<RootKey,StoredRoot> roots; float minZ{},maxZ{}; std::pmr::deque<RootKey> groundPending; float groundRetryTime{};std::uint32_t gpuIndex{};std::uint32_t nativeCount{};
    };
    struct Change {std::uint64_t revision;RootUpdate update;};
    struct TileChange {std::uint64_t revision;TileUpdate update;};
    void ChangedTopology();
    void WriteRoot(unsigned index,GpuRoot root);
    void WriteTile(unsigned index,GpuTile tile);
    void FreeRoot(unsigned index);
    void FreeTile(const Tile& tile);
    GpuTile Bounds(TileKey key,const Tile& tile) const;
    TileKey Key(Vec3 p) const;
    Limits limits_;
    std::uint64_t worldspace_{};
    std::uint64_t revision_{};
    std::uint64_t topology_{},lostUpdatesThrough_{};
    static constexpr std::size_t kChangesKept=4096;
    ChangeRing<Change,kChangesKept> updates_;
    ChangeRing<TileChange,kChangesKept> tileUpdates_;
    std::vector<GpuRoot> gpuRoots_;
    std::vector<GpuTile> gpuTiles_;
    std::vector<unsigned> freeRoots_,freeTiles_;
    std::size_t roots_{},nativeRoots_{};
    std::uint64_t epoch_{};
    std::map<TileKey,Tile> tiles_;
    std::optional<std::pair<TileKey,RootKey>> trimCursor_;
    std::unique_ptr<std::pmr::unsynchronized_pool_resource> pool_;
    std::pmr::memory_resource* Pool() {if(!pool_)pool_=std::make_unique<std::pmr::unsynchronized_pool_resource>();return pool_.get();}
};
}
