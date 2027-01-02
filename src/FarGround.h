// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarGroundMap.h"
#include "GrassPipeline.h"
#include "GrassSpecies.h"
#include "GrassTelemetry.h"
#include <span>
#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <utility>
namespace NMN::Grass {
struct alignas(16) GroundSpeciesPaint {float rootGreen[4]{},tipGreen[4]{},rootDry[4]{},tipDry[4]{};};
static_assert(sizeof(GroundSpeciesPaint)==64);
class FarGround {
public:
    static constexpr float kStart=16000,kFull=20000,kTolerance=96,kTolerancePerUnit=0.004f,kWeightLow=0.3f,kWeightFull=0.6f;
    static constexpr std::size_t kBytesPerFrame=2u<<20;
    bool Create(ID3D11Device* device,std::string& error);
    bool Created() const {return created_;}
    void Clear() {hasMap_=staging_=false;pending_={};}
    void Stage(GroundMap&& map);
    void Continue(ID3D11DeviceContext* context,bool& swapped);
    bool Ready() const {return hasMap_;}
    void SetBreakup(float breakup) {breakup_=breakup;}
    static constexpr float kTuftStart=15000,kTuftFull=21000,kTile=4096;
    static constexpr unsigned kTuftsPerTile=1024,kMostPerTile=4096,kMostTiles=4096,kMostTufts=524288;
    void SetRelief(float bump,float tufts,float end) {bump_=bump;tufts_=tufts;tuftEnd_=end;}
    std::string TakeTuftError() {return std::exchange(tuftError_,{});}
    unsigned TuftTiles() const {return tuftTiles_;}
    unsigned TuftsDrawn() const {return tuftsDrawn_;}
    void SetWind(const float a[4],const float b[4],const float frontsA[4],const float frontsB[4]) {
        for(int i=0;i<4;++i) {windA_[i]=a[i];windB_[i]=b[i];frontsA_[i]=frontsA[i];frontsB_[i]=frontsB[i];}
    }
    void SetPaint(std::shared_ptr<const MixTable> mixes,std::span<const GroundSpeciesPaint> species,float patchUnits);
    bool Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11ShaderResourceView* depth,const View& view,const Constants& constants,int mode,bool reversed,std::string& error,const D3D11_VIEWPORT* viewport=nullptr);
    ID3D11ShaderResourceView* MapView() const {return hasMap_?views_[current_].Get():nullptr;}
    int OriginX() const {return originX_;}
    int OriginY() const {return originY_;}
    struct Upload {unsigned frames{};double totalMs{},worstMs{};bool completed{};};
    const Upload& LastUpload() const {return upload_;}
    void TakeUpload() {upload_.completed=false;}
    void SetTelemetryInterval(unsigned frames) {groundTimer_.SetInterval(frames);tuftTimer_.SetInterval(frames);}
    void SetFrame(std::uint32_t frame) {groundTimer_.SetFrame(frame);tuftTimer_.SetFrame(frame);}
    const FrameTimes& GroundTimes() const {return groundTimer_.Times();}
    const FrameTimes& TuftTimes() const {return tuftTimer_.Times();}
    const GpuTiming& GroundTiming() const {return groundTimer_.Timing();}
    const GpuTiming& TuftTiming() const {return tuftTimer_.Timing();}
private:
    bool DrawTufts(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11ShaderResourceView* depth,const D3D11_TEXTURE2D_DESC& target,const View& view,const float viewProjection[16],std::string& error);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> maps_[2],mixMaps_[2];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> views_[2],mixViews_[2];
    Microsoft::WRL::ComPtr<ID3D11Buffer> mixRows_,speciesRows_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> mixRowsView_,speciesRowsView_;
    struct MixRow {std::uint32_t first{},second{};};
    std::shared_ptr<const MixTable> mixes_;std::vector<MixRow> mixData_;bool mixesChanged_{};
    std::vector<GroundSpeciesPaint> species_,uploadedSpecies_;
    float patchUnits_=600;bool hasMixes_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> frame_,ground_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    unsigned current_{};bool created_{},hasMap_{},staging_{};
    GroundMap pending_;unsigned pendingRows_{};
    int originX_{},originY_{};
    float breakup_=0.5f,bump_=1,tufts_=1,tuftEnd_=60000;bool tuftsFailed_{};std::string tuftError_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> tuftCs_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> tuftRows_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> tuftRowsView_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> tuftRowsWrite_;
    unsigned tuftCapacity_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> tuftVs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> tuftPs_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> batch_,tiles_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> tilesView_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> tuftDepth_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> tuftDepthState_;
    unsigned depthWidth_{},depthHeight_{},tuftTiles_{},tuftsDrawn_{};
    float windA_[4]{},windB_[4]{},frontsA_[4]{0,1,0,1},frontsB_[4]{};
    Upload upload_;
    GpuTimer groundTimer_,tuftTimer_;
};
bool InvertMatrix(const float m[16],float out[16]);
}
