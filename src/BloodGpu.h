// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Blood.h"
#include "MarksGpu.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <string>
namespace NMN::Grass {
struct BloodGpuStats {std::uint64_t redraws{},stamped{},dispatches{},outside{};};
class BloodGpu {
public:
    bool Create(ID3D11Device* device,std::string& error);
    bool Created() const {return created_;}
    bool Update(ID3D11DeviceContext* context,Marks::BloodStore& store,std::uint32_t space,double playerX,double playerY,std::uint32_t life,std::string& error);
    void Reset() {frame_={};}
    const MarksFrame& Frame() const {return frame_;}
    ID3D11ShaderResourceView* End() const {return frame_.valid?endSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* Made() const {return frame_.valid?madeSrv_.Get():nullptr;}
    const BloodGpuStats& Stats() const {return stats_;}
    void Constants(std::uint32_t wash,std::uint32_t life,std::uint32_t dry,float (&a)[4],std::uint32_t (&t)[4]) const;
private:
    struct GpuSpatter {float x,y,dx,dy,reach,strength;std::uint32_t shed,made,seed,pad[3];};
    struct StampConstants {std::uint32_t count,texels;float texel,lifeTicks;};
    static_assert(sizeof(GpuSpatter)==48&&sizeof(StampConstants)==16);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> end_,made_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> endSrv_,madeSrv_,spattersSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> endUav_,madeUav_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> spatters_,constants_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;
    MarksFrame frame_{};BloodGpuStats stats_{};bool created_{};
};
}
