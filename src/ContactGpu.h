// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ContactField.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <string>
namespace NMN::Grass {
struct ContactFrame {float posOffset[2]{};std::uint32_t arrayOrigin[2]{};float eye[3]{};float world{};std::uint32_t texels{};bool valid{};};
struct PushFrame {float uvOrigin[2]{};float world{},reach{};std::int32_t windowMin[2]{};bool valid{};};
struct ContactGpuStats {std::uint64_t updates{},tiles{},boxes{},shapes{},waves{},gpuSamples{},pushUpdates{},pushBoxes{};double gpuMs{},worstGpuMs{};};
class ContactGpu {
public:
    bool Create(ID3D11Device* device,const Contact::Layout& layout,std::string& error);
    bool Created() const {return created_;}
    const Contact::Layout& LayoutInUse() const {return layout_;}
    bool Update(ID3D11DeviceContext* context,const Contact::Snapshot& snapshot,const Contact::Settings& settings,std::string& error);
    void Reset() {planner_.Reset();frame_={};consumed_=0;moverCount_=0;pushFrame_={};pushPrevUsable_=false;}
    const ContactFrame& Frame() const {return frame_;}
    ID3D11ShaderResourceView* Cells() const {return frame_.valid?cellsSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* Active() const {return frame_.valid?activeSrv_.Get():nullptr;}
    ID3D11ShaderResourceView* Movers() const {return frame_.valid?moversSrv_.Get():nullptr;}
    std::uint32_t MoverCount() const {return frame_.valid?moverCount_:0;}
    const PushFrame& Push() const {return pushFrame_;}
    ID3D11ShaderResourceView* PushNow() const {return pushFrame_.valid?pushSrv_[pushCurrent_].Get():nullptr;}
    ID3D11ShaderResourceView* PushPrev() const {return pushFrame_.valid?pushSrv_[pushPrevUsable_?1-pushCurrent_:pushCurrent_].Get():nullptr;}
    ID3D11Texture2D* PushTexture() const {return pushFrame_.valid?push_[pushCurrent_].Get():nullptr;}
    const ContactGpuStats& Stats() const {return stats_;}
    std::size_t CellBytes() const {return static_cast<std::size_t>(layout_.texels)*layout_.texels*sizeof(Contact::Cell);}
private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> cells_,tiles_,boxes_,shapes_,waves_,movers_,constants_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> cellsSrv_,activeSrv_,tilesSrv_,boxesSrv_,shapesSrv_,wavesSrv_,moversSrv_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> cellsUav_,activeUav_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> active_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;
    std::array<Microsoft::WRL::ComPtr<ID3D11Texture2D>,2> push_;std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>,2> pushSrv_;
    std::array<Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>,2> pushUav_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> pushBoxes_,pushConstants_;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> pushBoxesSrv_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> pushShader_;
    PushFrame pushFrame_{};unsigned pushCurrent_{};bool pushPrevUsable_{};
    struct Timer {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end;bool pending{};};
    std::array<Timer,4> timers_{};unsigned nextTimer_{};
    void CollectTimers(ID3D11DeviceContext* context);
    Contact::Layout layout_{};Contact::Planner planner_;
    ContactFrame frame_{};std::uint64_t consumed_{};bool created_{};std::uint32_t moverCount_{};
    ContactGpuStats stats_{};
};
}
