// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include "GrassSpecies.h"
#include "FarHandover.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <string>

namespace NMN::Grass {
struct SelectionStats {
    std::uint32_t blades[4]{}, roots{}, tiles{}, sourceRoots{}, sourceTiles{};
    struct Probe {float height{},width{},time{},birth{};Vec3 root;float distance{};};
    Probe probes[4]{};
    std::uint32_t culledRoots{},requestedBlades[4]{},dropped{};
    std::uint32_t objectRoots{};
    std::uint32_t pressedBlades{};
    std::uint32_t plants[3]{},plantsDropped{};
};
static_assert(sizeof(SelectionStats)==208&&offsetof(SelectionStats,plants)==192&&offsetof(SelectionStats,plantsDropped)==204&&offsetof(SelectionStats,probes)==32&&offsetof(SelectionStats,culledRoots)==160&&offsetof(SelectionStats,dropped)==180&&offsetof(SelectionStats,objectRoots)==184&&offsetof(SelectionStats,pressedBlades)==188);
struct WindFrame {
    float nowA[4]{},nowB[4]{},prevA[4]{},prevB[4]{};
    float shape[4]{};
    float scale[4]{};
};
inline constexpr unsigned kShadowCascades=3;
struct ShadowFrame {float proj[kShadowCascades][16]{};float texel[4]{};float light[4]{};float reach{};float ends[kShadowCascades]{};};
struct alignas(16) SelectionConstants {
    float view[16],projection[16],adjust[4],camera[4],distances[4];
    std::uint32_t roots{},tiles{},groups{},capacity{};
    float dimensions[4],density[4];
    float planes[6][4];
    float style[4];
    WindFrame wind;
    float thinning[4];
    float nearThin[4],nearThinOn[4];
    float objects[4],objectBand[4];
    float contactA[4],contactB[4],contactC[4],contactD[4];std::uint32_t contactOrigin[4];
    float contactE[4];
    float frontsA[4],frontsB[4];
    std::uint32_t plantSetup[4];
    float marksA[4];std::uint32_t marksT[4];
    float marksC[4],marksD[4];std::uint32_t marksU[4];
    std::uint32_t eventsSetup[4];
    float shadowProj[kShadowCascades][16];float shadowTexel[4],shadowLight[4],shadowExtra[4];
    float handover[4],handoverWidth[4];
    std::uint32_t meshSetup[4];float meshRange[4];
    float bloodA[4];std::uint32_t bloodT[4];
    float burstA[4],burstB[4];
    float honamiA[4],honamiB[4];
    float buffetA[4],buffetB[4];
    float pushA[4],pushB[4];
};
static_assert(sizeof(SelectionConstants)==1216&&offsetof(SelectionConstants,pushA)==1184&&offsetof(SelectionConstants,buffetA)==1152&&offsetof(SelectionConstants,honamiA)==1120&&offsetof(SelectionConstants,burstA)==1088&&offsetof(SelectionConstants,bloodA)==1056&&offsetof(SelectionConstants,handover)==992&&offsetof(SelectionConstants,handoverWidth)==1008&&offsetof(SelectionConstants,meshSetup)==1024&&offsetof(SelectionConstants,meshRange)==1040);
static_assert(offsetof(SelectionConstants,shadowProj)==752&&offsetof(SelectionConstants,shadowExtra)==976&&offsetof(SelectionConstants,eventsSetup)==736&&offsetof(SelectionConstants,marksC)==688&&offsetof(SelectionConstants,marksU)==720&&offsetof(SelectionConstants,marksA)==656&&offsetof(SelectionConstants,marksT)==672&&offsetof(SelectionConstants,plantSetup)==640&&offsetof(SelectionConstants,style)==320&&offsetof(SelectionConstants,wind)==336&&offsetof(SelectionConstants,thinning)==432&&offsetof(SelectionConstants,nearThin)==448&&offsetof(SelectionConstants,objects)==480&&offsetof(SelectionConstants,contactA)==512&&offsetof(SelectionConstants,contactOrigin)==576);
static_assert(offsetof(SelectionConstants,roots)==176);
static_assert(offsetof(SelectionConstants,planes)==224);
bool ValidSnapshot(const Snapshot& snapshot);
void CountSpecies(Snapshot& snapshot);
enum class SelectionKind {Grass,MeshPlants};
class Selection {
public:
    bool Create(ID3D11Device* device,const Limits& limits,std::string& error,SelectionKind kind=SelectionKind::Grass);
    static constexpr unsigned kMeshArgumentBytes=20,kMeshInstanceBytes=64;
    void SetMeshTypes(ID3D11ShaderResourceView* types,unsigned count,float range) {meshTypes_=types;meshTypeCount_=types?count:0;meshRange_=range;}
    ID3D11Buffer* MeshArguments() const {return meshArgs_.buffer.Get();}
    ID3D11Buffer* MeshInstances() const {return meshInstances_.buffer.Get();}
    SelectionKind Kind() const {return kind_;}
    bool Upload(ID3D11DeviceContext* context,const Snapshot& snapshot,std::string& error);
    bool UpdateRoots(ID3D11DeviceContext* context,std::span<const RootUpdate> updates,std::string& error);
    bool UpdatePlacement(ID3D11DeviceContext* context,std::span<const RootUpdate> roots,std::span<const TileUpdate> tiles,unsigned rootSlots,unsigned tileSlots,std::string& error);
    bool Run(ID3D11DeviceContext* context,const View& view,std::string& error);
    void SetWind(const WindFrame& wind) {wind_=wind;}
    void SetFronts(const float a[4],const float b[4]) {std::copy_n(a,4,frontsA_);std::copy_n(b,4,frontsB_);}
    void SetBursts(const float a[4],const float b[4]) {std::copy_n(a,4,burstA_);std::copy_n(b,4,burstB_);}
    void SetHonami(const float a[4],const float b[4]) {std::copy_n(a,4,honamiA_);std::copy_n(b,4,honamiB_);}
    void SetBuffet(const float a[4],const float b[4]) {std::copy_n(a,4,buffetA_);std::copy_n(b,4,buffetB_);}
    void SetPush(ID3D11ShaderResourceView* now,ID3D11ShaderResourceView* prev,const float a[4],const float b[4]) {
        pushNow_=now;pushPrev_=prev?prev:now;std::copy_n(a,4,pushA_);std::copy_n(b,4,pushB_);
        if(!now)pushA_[3]=0;
    }
    static constexpr float kFarWidest=2.5f;
    void SetThinning(float fullDistance,float keepScale,bool active) {thinning_[0]=fullDistance;thinning_[1]=keepScale;thinning_[2]=kFarWidest;thinning_[3]=active?1.0f:0.0f;}
    void SetHandover(const FarHandover& h) {
        handover_[0]=h.start;handover_[1]=h.end;handover_[2]=h.taperEnd;handover_[3]=h.active?1.0f:0.0f;
        handoverWidth_[0]=h.atStart;handoverWidth_[1]=h.atEnd;handoverWidth_[2]=handoverWidth_[3]=0;
    }
    void SetNearThinning(Vec3 center,const NearThinning& thinning) {
        nearThin_[0]=center.x;nearThin_[1]=center.y;nearThin_[2]=thinning.full;nearThin_[3]=thinning.band;
        nearThinOn_[0]=thinning.widthCap;nearThinOn_[1]=thinning.Active()?1.0f:0.0f;
    }
    void SetObjects(ID3D11ShaderResourceView* depth,ID3D11ShaderResourceView* nearTops,const float a[4],const float b[4]) {
        objectDepth_=depth;objectTops_=nearTops;std::copy_n(a,4,objects_);std::copy_n(b,4,objectBand_);
        if(!depth||!nearTops)objects_[3]=0;
    }
    void SetContact(ID3D11ShaderResourceView* cells,ID3D11ShaderResourceView* active,ID3D11ShaderResourceView* movers,const float a[4],const float b[4],const float c[4],const float d[4],const std::uint32_t origin[4],const float e[4]) {
        contactCells_=cells;contactActive_=active;contactMovers_=movers;std::copy_n(a,4,contactA_);std::copy_n(b,4,contactB_);std::copy_n(c,4,contactC_);std::copy_n(d,4,contactD_);std::copy_n(origin,4,contactOrigin_);std::copy_n(e,4,contactE_);
        if(!cells||!active)contactB_[3]=0;
        if(!movers)contactOrigin_[3]=0;
    }
    void SetSpecies(ID3D11ShaderResourceView* rows,float maxHeight,float maxWidth) {species_=rows;speciesMax_[0]=maxHeight;speciesMax_[1]=maxWidth;}
    static constexpr unsigned kPlantBinsPerPlant=12,kPlantCapacity=65536;
    void SetMarks(ID3D11ShaderResourceView* end,ID3D11ShaderResourceView* start,const float a[4],const std::uint32_t t[4]) {
        marksEnd_=end;marksStart_=start;std::copy_n(a,4,marksA_);std::copy_n(t,4,marksT_);
        if(!end||!start)marksT_[3]=0;
    }
    void SetCuts(ID3D11ShaderResourceView* zero,const float c[4],const float d[4],const std::uint32_t u[4]) {
        cutZero_=zero;std::copy_n(c,4,marksC_);std::copy_n(d,4,marksD_);std::copy_n(u,4,marksU_);
        if(!zero)marksU_[1]=0;
    }
    void SetBlood(ID3D11ShaderResourceView* end,ID3D11ShaderResourceView* made,const float a[4],const std::uint32_t t[4]) {
        bloodEnd_=end;bloodMade_=made;std::copy_n(a,4,bloodA_);std::copy_n(t,4,bloodT_);
        if(!end||!made)bloodT_[3]=0;
    }
    void SetPlants(ID3D11ShaderResourceView* table,unsigned plants) {plantTable_=table;plantCount_=table?plants:0;}
    static constexpr unsigned kEventCapacity=16384,kEventStride=64,kEventCountBytes=32;
    void WantEvents(bool on) {eventsWanted_=on;}
    void SetEventInputs(ID3D11ShaderResourceView* burnBefore,bool freshBurns,ID3D11ShaderResourceView* cutBefore,ID3D11ShaderResourceView* cutVelocity,bool freshCuts) {
        burnBefore_=burnBefore;cutBefore_=cutBefore;cutVelocity_=cutVelocity;freshBurns_=freshBurns&&burnBefore;freshCuts_=freshCuts&&cutBefore&&cutVelocity;
    }
    bool EventsOn() const {return eventsWanted_&&events_.buffer;}
    // `rest` holds the cascades after the first when `map` does not.
    void SetShadow(ID3D11ShaderResourceView* map,const ShadowFrame& frame,ID3D11ShaderResourceView* rest=nullptr) {shadowMap_=map;shadowRest_=rest?rest:map;shadow_=frame;if(!map)shadow_.light[3]=0;}
    ID3D11ShaderResourceView* Events() const {return events_.srv.Get();}
    ID3D11ShaderResourceView* EventCount() const {return eventCount_.srv.Get();}
    ID3D11Buffer* EventBuffer() const {return events_.buffer.Get();}
    ID3D11Buffer* EventCountBuffer() const {return eventCount_.buffer.Get();}
    std::uint32_t EventSerial() const {return eventSerial_;}
    struct EventTotals {std::uint64_t all{},kinds[5]{},frames{},dropped{};};
    const EventTotals& Totals() const {return eventTotals_;}
    ID3D11Buffer* PlantArguments() const {return plantArgs_.buffer.Get();}
    ID3D11ShaderResourceView* PlantInstances() const {return plantInstances_.srv.Get();}
    ID3D11ShaderResourceView* PlantOffsets() const {return plantOffsets_.srv.Get();}
    bool PlantsOn() const {return plantCount_>0&&plantArgs_.buffer;}
    bool Grows(unsigned species) const {return speciesRoots_.empty()||(species<speciesRoots_.size()&&speciesRoots_[species]>0);}
    bool Stage(ID3D11Device* device,Snapshot&& snapshot,bool validated,std::string& error);
    bool ContinueStage(ID3D11DeviceContext* context,std::size_t budget,bool& swapped,std::string& error);
    bool Staging() const {return staging_;}
    void Clear() {rootCount_=tileCount_=0;staging_=false;staged_={};slotSpecies_.clear();speciesRoots_.clear();}
    ID3D11ShaderResourceView* Blades() const { return blades_.srv.Get(); }
    ID3D11Buffer* BladeBuffer() const { return blades_.buffer.Get(); }
    ID3D11Buffer* Arguments() const { return arguments_.buffer.Get(); }
    ID3D11Buffer* Statistics() const { return stats_.buffer.Get(); }
    ID3D11ShaderResourceView* StatisticsSRV() const { return stats_.srv.Get(); }
    std::uint32_t RootCount() const { return rootCount_; }
    std::uint64_t UploadCalls() const {return uploadCalls_;}
    std::uint64_t UploadedBytes() const {return uploadedBytes_;}
private:
    struct Buffer {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav;
    };
    static bool Structured(ID3D11Device* device,unsigned count,unsigned stride,bool writable,const char* name,Buffer& buffer,std::string& error);
    static bool Raw(ID3D11Device* device,unsigned bytes,bool indirect,const char* name,Buffer& buffer,std::string& error,bool vertices=false);
    Limits limits_;
    SelectionKind kind_{SelectionKind::Grass};
    unsigned RootSpecies() const {return kind_==SelectionKind::MeshPlants?meshTypeCount_:kMaxSpecies;}
    float RootLeastUp() const {return kind_==SelectionKind::MeshPlants?0.0f:kLeastUp;}
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> meshTypes_;unsigned meshTypeCount_{},meshBins_{};float meshRange_{};
    Buffer meshCounts_,meshSlots_,meshArgs_,meshOffsets_,meshInstances_;
    Buffer plantMotion_;bool motionCleared_{};
    bool CreateMeshBins(ID3D11Device* device,unsigned types,std::string& error);
    bool RunMeshPasses(ID3D11DeviceContext* context,SelectionConstants& cb,std::string& error);
    WindFrame wind_{};
    float thinning_[4]{},nearThin_[4]{},nearThinOn_[4]{},objects_[4]{},objectBand_[4]{};
    float handover_[4]{},handoverWidth_[4]{1,1,0,0};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> objectDepth_,objectTops_;
    float contactA_[4]{},contactB_[4]{},contactC_[4]{},contactD_[4]{},contactE_[4]{};std::uint32_t contactOrigin_[4]{};
    float frontsA_[4]{0,1,0,1},frontsB_[4]{};
    float burstA_[4]{},burstB_[4]{};
    float honamiA_[4]{},honamiB_[4]{};
    float buffetA_[4]{},buffetB_[4]{};
    float pushA_[4]{},pushB_[4]{};Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> pushNow_,pushPrev_;Microsoft::WRL::ComPtr<ID3D11SamplerState> pushSampler_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> contactCells_,contactActive_,contactMovers_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> species_;float speciesMax_[2]{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> plantTable_;unsigned plantCount_{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> marksEnd_,marksStart_;float marksA_[4]{};std::uint32_t marksT_[4]{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> bloodEnd_,bloodMade_;float bloodA_[4]{};std::uint32_t bloodT_[4]{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cutZero_;float marksC_[4]{},marksD_[4]{};std::uint32_t marksU_[4]{};
    Buffer plantCounts_,plantSlots_,plantArgs_,plantOffsets_,plantInstances_;
    bool CreatePlantBuffers(ID3D11Device* device,std::string& error);
    Buffer events_,eventCount_;bool eventsWanted_{},freshBurns_{},freshCuts_{};std::uint32_t eventSerial_{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowMap_,shadowRest_;ShadowFrame shadow_{};Microsoft::WRL::ComPtr<ID3D11SamplerState> shadowCompare_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> burnBefore_,cutBefore_,cutVelocity_;
    struct EventReadback {Microsoft::WRL::ComPtr<ID3D11Buffer> staging;bool pending{};};
    EventReadback eventReadbacks_[4];unsigned nextReadback_{};EventTotals eventTotals_{};
    void CollectEventCounts(ID3D11DeviceContext* context);
    Buffer stageRoots_,stageTiles_;
    Snapshot staged_;
    std::size_t stagedRootBytes_{},stagedTileBytes_{};
    bool staging_{};
    std::uint32_t rootCount_{},tileCount_{};
    static constexpr std::uint16_t kNoSpecies=0xFFFF;
    std::vector<std::uint16_t> slotSpecies_;std::vector<std::uint32_t> speciesRoots_;
    std::uint64_t uploadCalls_{},uploadedBytes_{};
    Buffer roots_,tiles_,visibility_,counts_,prefix_,sums_,offsets_,blades_,arguments_,stats_,defaultSpecies_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    std::array<Microsoft::WRL::ComPtr<ID3D11ComputeShader>,12> shaders_;
};
}
