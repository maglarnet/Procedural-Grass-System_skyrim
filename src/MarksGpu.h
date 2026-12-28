// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Marks.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <string>
namespace NMN::Grass {
struct MarksFrame {double corner[2]{};std::uint32_t space{};bool valid{};};
struct MarksGpuStats {
    std::uint64_t redraws{},stamped{},dispatches{},cutRedraws{},cutsStamped{},cutDispatches{},cutsOutside{},cutTimed{};
    double cutGpuMs{},cutGpuWorst{},redrawGpuWorst{},cutCpuWorst{};
};
class MarksGpu {
public:
    bool Create(ID3D11Device* device,std::string& error);
    bool Created() const {return created_;}
    bool Update(ID3D11DeviceContext* context,Marks::Store& store,std::uint32_t space,double playerX,double playerY,std::uint32_t regrowTicks,std::string& error);
    void Reset() {frame_={};}
    const MarksFrame& Frame() const {return frame_;}
    ID3D11ShaderResourceView* End() const {return frame_.valid?endSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* Start() const {return frame_.valid?startSrv_.Get():nullptr;}
    const MarksGpuStats& Stats() const {return stats_;}
    void Constants(std::uint32_t now,std::uint32_t regrowTicks,float (&a)[4],std::uint32_t (&t)[4]) const;
    bool UpdateCuts(ID3D11DeviceContext* context,Marks::CutStore& store,std::uint32_t space,double playerX,double playerY,float rate,std::string& error);
    void ResetCuts() {cutFrame_={};}
    ID3D11ShaderResourceView* CutZero() const {return cutFrame_.valid?cutSrv_.Get():nullptr;}
    const MarksFrame& CutFrame() const {return cutFrame_;}
    bool FreshBurns() const {return freshBurns_;}
    bool FreshCuts() const {return freshCuts_;}
    ID3D11ShaderResourceView* EndBefore() const {return frame_.valid?endBeforeSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* CutBefore() const {return cutFrame_.valid?cutBeforeSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* CutVelocity() const {return cutFrame_.valid?velocitySrv_.Get():nullptr;}
    void CutConstants(std::uint32_t now,float rate,float (&c)[4],float (&d)[4],std::uint32_t (&u)[4]) const;
private:
    struct GpuBurn {float x,y,radius,strength;std::uint32_t start,seed;float pad[2];};
    struct StampConstants {std::uint32_t count,texels;float texel,regrowTicks;};
    struct GpuCut {float x0,y0,x1,y1,h0,h1,radius;std::uint32_t start;float vx,vy;};
    static_assert(sizeof(GpuBurn)==32&&sizeof(StampConstants)==16&&sizeof(GpuCut)==40);
    bool Stamp(ID3D11DeviceContext* context,const std::vector<Marks::Burn>& burns,std::uint32_t regrowTicks,std::string& error);
    struct Timer {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end;bool pending{},redraw{};};
    void CollectTimers(ID3D11DeviceContext* context);
    Timer timers_[4]{};unsigned nextTimer_{};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> end_,start_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> endSrv_,startSrv_,burnsSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> endUav_,startUav_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> burns_,constants_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> cut_;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cutSrv_,cutsSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> cutUav_;Microsoft::WRL::ComPtr<ID3D11Buffer> cuts_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> cutShader_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> endBefore_,cutBefore_,velocity_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> endBeforeSrv_,cutBeforeSrv_,velocitySrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> endBeforeUav_,cutBeforeUav_,velocityUav_;
    bool freshBurns_{},freshCuts_{};
    MarksFrame frame_{},cutFrame_{};MarksGpuStats stats_{};bool created_{};
};
}
