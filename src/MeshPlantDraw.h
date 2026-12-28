// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace NMN::Grass {
struct MeshPlantModel {
    ID3D11Buffer* vertices{};ID3D11Buffer* indices{};ID3D11ShaderResourceView* diffuse{};
    unsigned stride{},uvOffset{},normalOffset{},colorOffset{},indexCount{};
    bool fullPrecision=true,normal{},color{},twoSided=true;
    float alpha=0.5f;
    float rows[12]{1,0,0,0, 0,1,0,0, 0,0,1,0};
    float height=50,wavePeriod=200;
    float reach=50;
};
struct MeshPlantInstance {float position[3]{};float yaw{};float scale=1,tint=1,phase{},fade=1;
    std::uint32_t windNow{},windPrev{},pressNow{},pressPrev{};std::uint32_t shade=255,reserved[3]{};};
static_assert(sizeof(MeshPlantInstance)==64);
struct MeshTypeRow {float shape[4]{};std::uint32_t draw[4]{};};
static_assert(sizeof(MeshTypeRow)==32);
inline bool operator==(const MeshTypeRow& a,const MeshTypeRow& b) {
    for(int i=0;i<4;++i)if(a.shape[i]!=b.shape[i]||a.draw[i]!=b.draw[i])return false;
    return true;
}
struct MeshPlantFrame {
    std::vector<MeshTypeRow> rows;
    std::vector<std::uint32_t> types;
    std::vector<MeshPlantModel> models;
    float range{},stiffness=2;
    void Clear() {rows.clear();types.clear();models.clear();range=0;}
};
MeshPlantInstance MeshPlantCopy(const Root& root,const MeshTypeRow& row,float distance,float range,float now);
class MeshPlantRenderer {
public:
    bool Draw(ID3D11DeviceContext* context,const MeshPlantFrame& frame,ID3D11Buffer* arguments,ID3D11Buffer* instances,std::string& error);
    unsigned LastDraws() const {return lastDraws_;}
private:
    bool Create(ID3D11Device* device,std::string& error);
    ID3D11InputLayout* Layout(ID3D11Device* device,const MeshPlantModel& model,std::string& error);
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> draw_;Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    std::map<std::uint64_t,Microsoft::WRL::ComPtr<ID3D11InputLayout>> layouts_;
    ID3D11Device* device_{};
    unsigned lastDraws_{};
};
}
