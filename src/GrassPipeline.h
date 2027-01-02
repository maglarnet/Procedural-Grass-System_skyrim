// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include "GrassSelection.h"
#include "GrassTelemetry.h"
#include "PlantFile.h"
#include "MeshPlantDraw.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace NMN::Grass {
struct alignas(16) Constants {
    float view[16]{},projection[16]{};
    float adjust[4]{};
    float time{},lod{},debugLod{},debugScale=1;
    float lodDistances[4]{2500,6500,16000,0.2f};
    float camera[4]{};
    float lightDirection[4]{0.4f,0.3f,0.8660254f,0};
    float sunlight[4]{0.7f,0.65f,0.5f,0};
    float ambient[4]{0.3f,0.35f,0.4f,0};
    float fog[4]{0,100000,1,0};
    float fogNear[4]{},fogFar[4]{0,0,0,1};
    float appearance[4]{0.55f,1,0.5f,0.3f};
    float wind[4]{0.8944272f,0.4472136f,0.07f,0};
    float shape[4]{0.85f,0,0,0};
    float viewProjNow[16]{},viewProjPrev[16]{};
    float prevAdjust[4]{};
    float motion[4]{0.12f,0,0,0};
    float surface[4]{1,0.15f,0,0};
    float form[4]{0.65f,2,0,0};
    float variation[4]{0.5f,1,0,0};
    float rootGreen[4]{0.035f,0.07f,0.012f,0},tipGreen[4]{0.18f,0.27f,0.05f,0};
    float rootDry[4]{0.16f,0.11f,0.028f,0},tipDry[4]{0.42f,0.32f,0.13f,0};
    float head[4]{0.78f,2.5f,0.4f,0},headGreen[4]{0.31f,0.27f,0.078f,0},headDry[4]{0.52f,0.36f,0.13f,0},stiffness[4]{1,0,0,0};
    float detail[4]{1,6500,0,0};
    float sky[4]{0,0,0,1};
    float canopy[4]{0,0,0,6500};
    float ambientLight[3][4]{{0,0,0,0.3f},{0,0,0,0.35f},{0,0,0,0.4f}};
    float gloss[4]{1,0.45f,0,0.15f};
    float rounding[4]{1,0,1,1};
};
static_assert(sizeof(Constants)==800&&offsetof(Constants,gloss)==768&&offsetof(Constants,rounding)==784&&offsetof(Constants,shape)==320&&offsetof(Constants,viewProjNow)==336&&offsetof(Constants,prevAdjust)==464&&offsetof(Constants,form)==512&&offsetof(Constants,detail)==672&&offsetof(Constants,sky)==688&&offsetof(Constants,ambientLight)==720);
void SkyShape(Constants& constants,float strength);
void AmbientFromSky(Constants& constants);
SpeciesRow MakeSpeciesRow(const Constants& constants,const Limits& limits);
enum class DrawPass {Full,DepthOnly,ColourOnly};
// Keep the whole prepass unless the pool starts outside the requested tiers.
inline unsigned EarlyTiers(const Limits& limits,unsigned tiers) {
    if(!tiers)return 0;
    return limits.minDrawRange<(tiers==1?limits.nearEnd:tiers==2?limits.middleEnd:limits.farEnd)?std::min(tiers,3u):0;
}
class Pipeline {
public:
    bool Create(ID3D11Device* device, unsigned capacity, std::string& error);
    bool Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* color, ID3D11DepthStencilView* depth,
        const Frame& frame, const Constants& constants, bool reversed, std::string& error);
    bool DrawGenerated(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
        const World& world,const View& view,const Constants& constants,bool reversed,std::string& error,DrawPass pass=DrawPass::Full,const D3D11_VIEWPORT* viewport=nullptr);
    bool DrawSelected(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
        const View& view,const Constants& constants,bool reversed,std::string& error,const D3D11_VIEWPORT* viewport=nullptr,bool secondEye=false);
    void StagePlacement(const Limits& limits,Snapshot&& snapshot,bool validated);
    bool DrawStaged(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
        const View& view,const Constants& constants,bool reversed,std::string& error,DrawPass pass=DrawPass::Full,const D3D11_VIEWPORT* viewport=nullptr);
    bool DrawAgain(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
        const View& view,const Constants& constants,bool reversed,std::string& error,DrawPass pass,const D3D11_VIEWPORT* viewport);
    void ClearPlacement();
    struct StagingReport {std::size_t bytes{};unsigned frames{};double totalMs{},worstMs{};bool completed{};};
    const StagingReport& Staging() const {return staging_;}
    void TakeStagingReport() {staging_.completed=false;}
    static constexpr std::size_t kStageBytesPerFrame=2u<<20;
    const TelemetrySample& Statistics() const {return telemetry_.Latest();}
    void SetWind(const WindFrame& wind) {selection_.SetWind(wind);meshSelection_.SetWind(wind);}
    void SetSpecies(std::span<const SpeciesRow> rows) {extraSpecies_=std::min<std::size_t>(rows.size(),kMaxSpecies-1);std::copy_n(rows.begin(),extraSpecies_,speciesRows_.begin()+1);}
    void SetPlants(std::shared_ptr<const PlantSet> plants) {plants_=std::move(plants);}
    void SetPlantTextures(std::vector<ID3D11ShaderResourceView*> textures) {plantTextures_=std::move(textures);}
    void SetMeshPlants(const World* world,const MeshPlantFrame* frame) {meshWorld_=world;meshFrame_=frame;}
    const MeshPlantRenderer& MeshPlants() const {return meshPlants_;}
    const Selection& MeshSelection() const {return meshSelection_;}
    const TelemetrySample& MeshStatistics() const {return meshTelemetry_.Latest();}
    std::string TakeMeshError() {return std::exchange(meshError_,std::string{});}
    void SetSurface(ID3D11ShaderResourceView* atlas) {surface_=atlas;}
    void SetDepthTiers(unsigned tiers) {depthTiers_=std::min(tiers,3u);}
    void SetFronts(const float a[4],const float b[4]) {selection_.SetFronts(a,b);meshSelection_.SetFronts(a,b);}
    void SetBursts(const float a[4],const float b[4]) {selection_.SetBursts(a,b);meshSelection_.SetBursts(a,b);}
    void SetHonami(const float a[4],const float b[4]) {selection_.SetHonami(a,b);meshSelection_.SetHonami(a,b);}
    void SetBuffet(const float a[4],const float b[4]) {selection_.SetBuffet(a,b);meshSelection_.SetBuffet(a,b);}
    void SetPush(ID3D11ShaderResourceView* now,ID3D11ShaderResourceView* prev,const float a[4],const float b[4]) {selection_.SetPush(now,prev,a,b);meshSelection_.SetPush(now,prev,a,b);}
    void SetThinning(float fullDistance,float keepScale,bool active) {selection_.SetThinning(fullDistance,keepScale,active);}
    void SetHandover(const FarHandover& handover) {selection_.SetHandover(handover);}
    void SetNearThinning(Vec3 center,const NearThinning& thinning) {selection_.SetNearThinning(center,thinning);}
    void SetObjects(ID3D11ShaderResourceView* depth,ID3D11ShaderResourceView* nearTops,const float a[4],const float b[4]) {selection_.SetObjects(depth,nearTops,a,b);}
    void SetContact(ID3D11ShaderResourceView* cells,ID3D11ShaderResourceView* active,ID3D11ShaderResourceView* movers,const float a[4],const float b[4],const float c[4],const float d[4],const std::uint32_t origin[4],const float e[4]) {selection_.SetContact(cells,active,movers,a,b,c,d,origin,e);meshSelection_.SetContact(cells,active,movers,a,b,c,d,origin,e);}
    void SetMarks(ID3D11ShaderResourceView* end,ID3D11ShaderResourceView* start,const float a[4],const std::uint32_t t[4]) {selection_.SetMarks(end,start,a,t);meshSelection_.SetMarks(end,start,a,t);}
    void SetBlood(ID3D11ShaderResourceView* end,ID3D11ShaderResourceView* made,const float a[4],const std::uint32_t t[4]) {selection_.SetBlood(end,made,a,t);meshSelection_.SetBlood(end,made,a,t);}
    void SetCuts(ID3D11ShaderResourceView* zero,const float c[4],const float d[4],const std::uint32_t u[4]) {selection_.SetCuts(zero,c,d,u);meshSelection_.SetCuts(zero,c,d,u);}
    void SetShadow(ID3D11ShaderResourceView* map,const ShadowFrame& frame) {
        selection_.SetShadow(map,frame);meshSelection_.SetShadow(map,frame);plantShadowMap_=map;plantShadow_=frame;if(!map)plantShadow_.light[3]=0;
    }
    void WantEvents(bool on) {selection_.WantEvents(on);}
    void SetEventInputs(ID3D11ShaderResourceView* burnBefore,bool freshBurns,ID3D11ShaderResourceView* cutBefore,ID3D11ShaderResourceView* cutVelocity,bool freshCuts) {selection_.SetEventInputs(burnBefore,freshBurns,cutBefore,cutVelocity,freshCuts);}
    const Selection& GrassSelection() const {return selection_;}
    unsigned PlantDraws() const {return plantDraws_;}
    bool DrawShadowCasters(ID3D11DeviceContext* context,ID3D11DepthStencilView* depth,const D3D11_VIEWPORT& viewport,const float worldToMap[16],std::string& error);
    bool CastersReady() const {return lastNearValid_;}
    struct CasterTiming {double ms{},worst{};std::uint64_t samples{},draws{};};
    const CasterTiming& Casters() const {return casterTiming_;}
    void SetMotionTarget(ID3D11RenderTargetView* target) {motion_=target;}
    void InvalidatePlacement() {uploadedWorld_=nullptr;uploadedRevision_=~std::uint64_t{};uploadedTopology_=~std::uint64_t{};}
    std::uint64_t Uploads() const {return uploads_;}
    std::uint64_t RootPatches() const {return rootPatches_;}
    std::uint64_t TilePatches() const {return tilePatches_;}
    std::uint64_t PlacementCalls() const {return selection_.UploadCalls();}
    std::uint64_t PlacementBytes() const {return selection_.UploadedBytes();}
private:
    bool CreateReferenceBuffer(ID3D11Device* device,std::string& error);
    bool UpdateSpecies(ID3D11DeviceContext* context,const Constants& constants,const Limits& limits,std::string& error);
    bool UpdatePlants(ID3D11DeviceContext* context,std::string& error);
    bool DrawPlants(ID3D11DeviceContext* context,const View& view,const Constants& input,bool depthOnly,std::string& error);
    void Bind(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,bool reversed);
    bool BindConstants(ID3D11DeviceContext* context,const Constants& constants,std::string& error);
    void BindSurface(ID3D11DeviceContext* context);
    void UnbindSurface(ID3D11DeviceContext* context);
    void BindPlantShadow(ID3D11DeviceContext* context,bool on);
    void UnbindPlantShadow(ID3D11DeviceContext* context);
    bool Ready(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,const Limits& limits,std::string& error);
    bool RunAndDraw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
        const View& view,const Constants& input,bool reversed,std::string& error,DrawPass pass=DrawPass::Full,const D3D11_VIEWPORT* viewport=nullptr,bool again=false);
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_,psSurface_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> flatSurface_;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> flatSurfaceSrv_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> surfaceSampler_;ID3D11ShaderResourceView* surface_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> instances_,constants_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> referenceStats_,species_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> speciesSrv_;
    std::array<SpeciesRow,kMaxSpecies> speciesRows_{},uploadedSpecies_{};std::size_t extraSpecies_{};bool speciesUploaded_{};
    std::shared_ptr<const PlantSet> plants_,uploadedPlants_;unsigned plantDraws_{};
    MeshPlantRenderer meshPlants_;const MeshPlantFrame* meshFrame_{};
    bool RunMeshPlants(ID3D11DeviceContext* context,const View& view,std::string& error);
    Selection meshSelection_;Telemetry meshTelemetry_;bool meshReady_{},meshSelected_{},meshFailed_{};std::string meshError_;
    const World* meshWorld_{};const World* meshUploadedWorld_{};std::uint64_t meshRevision_{},meshTopology_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> meshTypes_;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> meshTypesSrv_;std::vector<MeshTypeRow> meshRows_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> plantVs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> plantPs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> plantPsTextured_,plantPsDepth_,plantPsDepthTextured_;Microsoft::WRL::ComPtr<ID3D11SamplerState> plantSampler_;
    std::vector<ID3D11ShaderResourceView*> plantTextures_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> plantVertices_,plantTable_,plantDraw_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> plantVerticesSrv_,plantTableSrv_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> plantShadowMap_;ShadowFrame plantShadow_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> plantShadowCb_;Microsoft::WRL::ComPtr<ID3D11SamplerState> plantShadowCompare_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> referenceStatsSRV_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_,farBlend_;
    unsigned depthTiers_=3;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_[2],depthEqual_;
    // One selection serves both eyes. Each depth pass belongs to just one subsequent colour draw.
    struct EarlyDepth {
        unsigned tiers{};
        ID3D11DepthStencilView* target{};
        D3D11_VIEWPORT viewport{};
        bool reversed{};
        Constants constants{};
    } earlyDepth_[2];
    Constants lastNear_{};bool lastNearValid_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> casterArgs_;Microsoft::WRL::ComPtr<ID3D11RasterizerState> casterRaster_;
    struct CasterTimer {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end;bool pending{};};
    CasterTimer casterTimers_[4]{};unsigned nextCasterTimer_{};CasterTiming casterTiming_{};
    bool CreateCasterResources(ID3D11Device* device,std::string& error);
    unsigned capacity_{};
    ID3D11RenderTargetView* motion_{};
    Selection selection_;
    Telemetry telemetry_;
    bool selectionReady_{};
    std::uint64_t uploadedRevision_=~std::uint64_t{},uploads_{};
    std::uint64_t uploadedTopology_=~std::uint64_t{},rootPatches_{},tilePatches_{};
    const World* uploadedWorld_{};
    Limits limits_{},stagedLimits_{};
    Snapshot pending_;
    bool hasPending_{},pendingValidated_{};
    StagingReport staging_{};
};
}
