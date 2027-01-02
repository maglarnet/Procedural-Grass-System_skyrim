// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "HeightCapture.h"
#include "SceneTops.h"
#include <map>
#include <span>
#include <string>
#include <vector>
namespace RE {class BSGeometry;}
namespace NMN::Grass {
std::vector<float> CoarsenTops(std::span<const float> tops,unsigned size,unsigned factor);
class FarObjectMap {
public:
    static constexpr unsigned kSize=2048,kBatch=512;
    static constexpr float kTexel=32,kExtent=kSize*kTexel,kDepthRange=HeightCapture::kDepthRange;
    static constexpr unsigned kCellTexels=static_cast<unsigned>(SceneTops::kCell/kTexel);
    bool Create(ID3D11Device* device,std::string& error);
    bool Ready() const {return ready_;}
    unsigned Draw(ID3D11DeviceContext* context,std::span<const CaptureMesh> meshes);
    void ClearNear(ID3D11DeviceContext* context);
    void UploadNear(ID3D11DeviceContext* context,unsigned column,unsigned row,std::span<const float> coarse);
    ID3D11ShaderResourceView* Depth() const {return depthSrv_.Get();}
    ID3D11ShaderResourceView* Near() const {return nearSrv_.Get();}
private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depth_,near_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> nearRtv_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> depthSrv_,nearSrv_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> fullLayout_,halfLayout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> rows_,constants_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;
    bool ready_{};
};
struct FarObjectStats {
    unsigned draws{},recentred{},lodChanged{};
    unsigned shapes{},triangles{},treeLod{},grassLod{},terrain{},otherKinds{},outside{},badLayouts{},hidden{};
    std::string names,hiddenNames;
    unsigned nearCells{};std::uint64_t nearUploads{};
    int originX{},originY{};
    double walkMs{},worstWalkMs{},drawMs{},worstDrawMs{},nearMs{},worstNearMs{};
};
class FarObjects {
public:
    static constexpr int kHalfCells=8;
    static constexpr float kTolerance=2,kCeiling=128,kCheckSeconds=1;
    static constexpr unsigned kCoarsenPerFrame=4,kUploadsPerFrame=8;
    static_assert(FarObjectMap::kSize==2*kHalfCells*FarObjectMap::kCellTexels);
    void Reset() {gpu_=FarObjectMap{};device_=nullptr;failed_=drawn_=false;nextCheck_=0;lodHash_=0;near_.clear();stats_={};namesWanted_=true;}
    void Update(ID3D11Device* device,ID3D11DeviceContext* context,float time,float centerX,float centerY,float centerZ,const SceneTops& tops,std::string& error);
    bool Failed() const {return failed_;}
    void Constants(int mode,float a[4],float b[4]) const;
    ID3D11ShaderResourceView* Depth() const {return drawn_?gpu_.Depth():nullptr;}
    ID3D11ShaderResourceView* Near() const {return drawn_?gpu_.Near():nullptr;}
    const FarObjectStats& Stats() const {return stats_;}
    // The next walk counts the shapes by name as well, for the log.
    void WantNames() {namesWanted_=true;}
private:
    struct NearCell {std::vector<float> coarse;float time{};bool uploaded{};};
    FarObjectMap gpu_;ID3D11Device* device_{};bool failed_{},drawn_{};
    int originX_{},originY_{};float baseZ_{};
    float nextCheck_{};std::uint64_t lodHash_{};bool namesWanted_=true;
    std::vector<RE::BSGeometry*> shapes_;
    std::map<SceneTops::CellKey,NearCell> near_;
    std::vector<float> empty_;
    FarObjectStats stats_;
};
}
