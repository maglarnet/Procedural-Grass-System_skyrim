// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SceneTops.h"
#include <d3d11.h>
#include <d3dcommon.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace NMN::Grass {
struct CaptureMesh {
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices,indices;
    unsigned stride{},positionOffset{},indexCount{};
    bool halfPositions{};
    std::array<float,12> rows{};
    std::uint8_t rule{};
    bool plant{};
    bool land{};
    bool cutout{};
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;
    unsigned uvOffset{},colorOffset=~0u;float threshold{};
};
struct CaptureResult {int cellX{},cellY{};std::vector<float> tops;std::vector<std::uint8_t> rules;};
struct VertexLayout {unsigned stride{},expected{};bool fullPrecision{},valid{};unsigned uvOffset=~0u,colorOffset=~0u;};
VertexLayout DecodeVertexDesc(std::uint64_t desc);
class HeightCapture {
public:
    static constexpr unsigned kSize=SceneTops::kSize,kDrawsPerStep=512,kStaging=2;
    static constexpr unsigned kRowBytes=64,kRuleAt=48,kWhiteAt=52,kThresholdAt=56;
    static constexpr float kCell=SceneTops::kCell,kDepthRange=65536;
    bool Create(ID3D11Device* device,std::string& error);
    bool Busy() const {return busy_;}
    bool CanBegin() const;
    void Begin(int cellX,int cellY,float baseZ,std::vector<CaptureMesh> meshes,int shareSlice=-1);
    bool CreateShared(ID3D11Device* device,unsigned slices,std::string& error);
    void ReleaseShared() {sharedView_.Reset();sharedTexture_.Reset();sharedSlices_=0;shareSlice_=-1;}
    ID3D11ShaderResourceView* SharedView() const {return sharedView_.Get();}
    ID3D11Texture2D* SharedTexture() const {return sharedTexture_.Get();}
    unsigned SharedSlices() const {return sharedSlices_;}
    int TakeSharedSlice() {const int s=written_;written_=-1;return s;}
    unsigned Step(ID3D11DeviceContext* context);
    void Collect(ID3D11DeviceContext* context,std::vector<CaptureResult>& out);
    unsigned InFlight() const;
    long LastMapResult() const {return lastMap_;}
    unsigned FailedMaps() const {return failedMaps_;}
    long LastFailure() const {return lastFailure_;}
    double WorstMapMs() const {return worstMapMs_;}
    double WorstReadMs() const {return worstReadMs_;}
    double WorstConvertMs() const {return worstConvertMs_;}
    void Recycle(std::vector<float> storage);
    static constexpr std::size_t kSpare=4;
    static constexpr unsigned kReadbackDelay=3;
private:
    struct Staging {Microsoft::WRL::ComPtr<ID3D11Texture2D> texture,rules;bool reserved{},copied{};int cellX{},cellY{};float baseZ{};unsigned copiedAt{};};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> target_,ruleTarget_,depth_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_,ruleRtv_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> fullLayout_,halfLayout_;
    ID3D11Device* device_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> cutoutVs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> cutoutPs_;
    Microsoft::WRL::ComPtr<ID3DBlob> cutoutCode_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    std::map<std::uint32_t,Microsoft::WRL::ComPtr<ID3D11InputLayout>> cutoutLayouts_;
    ID3D11InputLayout* CutoutLayout(const CaptureMesh& mesh);
    Microsoft::WRL::ComPtr<ID3D11Buffer> rows_,constants_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    std::array<Staging,kStaging> staging_{};
    std::vector<CaptureMesh> meshes_;
    std::size_t next_{};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> sharedTexture_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sharedView_;
    unsigned sharedSlices_{};
    int shareSlice_=-1,written_=-1;std::size_t shareAt_{};bool shared_{};
    unsigned slot_{};
    bool busy_{},started_{},ready_{};
    long lastMap_{},lastFailure_{};unsigned failedMaps_{},collects_{};double worstMapMs_{},worstReadMs_{},worstConvertMs_{};
    std::vector<std::vector<float>> spare_;
};
}
