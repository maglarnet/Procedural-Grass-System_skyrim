// SPDX-License-Identifier: GPL-3.0-only
#include "GameFog.h"
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
#include <mutex>
namespace NMN::Grass {
namespace {
using Microsoft::WRL::ComPtr;
struct Slot {ComPtr<ID3D11Buffer> buffer;UINT size{},offset{};bool pending{};std::uint32_t frame{};};
// Keep the fallback on the D3D device itself, so switching devices neither loses it nor passes it on.
constexpr GUID kWholeFogCopy{0x8bd87f97,0x3567,0x4d21,{0xac,0x37,0x5e,0x49,0xfa,0x73,0x11,0x5d}};
constexpr unsigned kPartTries=120;
std::mutex lock;
std::array<Slot,4> slots;
unsigned nextSlot=0;
struct DeviceMode {ID3D11Device* device{};unsigned refused{};bool whole{};};
DeviceMode mode;
CompositeConstants latest;std::uint32_t latestFrame{};bool haveLatest{};
CompositeCounts counts;
void Refuse() {
    ++counts.rejected;
    if(!mode.whole&&++mode.refused>=kPartTries) {
        mode.whole=true;
        mode.device->SetPrivateData(kWholeFogCopy,sizeof(mode.whole),&mode.whole);
    }
}
void ReadBack(ID3D11DeviceContext* context) {
    for(auto& slot:slots) {
        if(!slot.pending||!slot.buffer)continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT result=context->Map(slot.buffer.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
        if(result==DXGI_ERROR_WAS_STILL_DRAWING)continue;
        slot.pending=false;
        if(FAILED(result)||!mapped.pData) {Refuse();continue;}
        CompositeConstants read;
        std::memcpy(&read,static_cast<const std::uint8_t*>(mapped.pData)+slot.offset,sizeof(read));
        context->Unmap(slot.buffer.Get(),0);
        FogValues check;
        if(!FogFromComposite(read,check)) {Refuse();continue;}
        ++counts.read;mode.refused=0;
        if(!haveLatest||static_cast<std::int32_t>(slot.frame-latestFrame)>=0) {latest=read;latestFrame=slot.frame;haveLatest=true;}
    }
}
}
static_assert(sizeof(CompositeConstants)==64);
void OnCompositePass(ID3D11DeviceContext* context,bool fogged,std::uint32_t frame) {
    std::scoped_lock guard(lock);
    if(!fogged) {++counts.plain;return;}
    ++counts.fog;
    if(!context)return;
    ComPtr<ID3D11Device> device;context->GetDevice(device.GetAddressOf());
    if(!device)return;
    if(device.Get()!=mode.device) {
        for(auto& slot:slots)slot={};
        nextSlot=0;haveLatest=false;mode={};mode.device=device.Get();
        UINT size=sizeof(mode.whole);device->GetPrivateData(kWholeFogCopy,&size,&mode.whole);
    }
    ReadBack(context);
    ComPtr<ID3D11Buffer> source;UINT first=0,count=0;
    ComPtr<ID3D11DeviceContext1> context1;
    if(SUCCEEDED(context->QueryInterface(IID_PPV_ARGS(&context1))))context1->PSGetConstantBuffers1(2,1,source.GetAddressOf(),&first,&count);
    else context->PSGetConstantBuffers(2,1,source.GetAddressOf());
    if(!source) {++counts.missing;return;}
    D3D11_BUFFER_DESC desc{};source->GetDesc(&desc);
    const UINT offset=first*16;
    if(desc.ByteWidth<offset+sizeof(CompositeConstants)||(count&&count*16<sizeof(CompositeConstants))) {++counts.missing;return;}
    Slot& slot=slots[nextSlot];
    if(slot.pending)return;
    const bool whole=mode.whole;
    const UINT size=whole?desc.ByteWidth:static_cast<UINT>(sizeof(CompositeConstants));
    if(!slot.buffer||slot.size!=size) {
        slot.buffer.Reset();
        D3D11_BUFFER_DESC staging{};staging.ByteWidth=size;staging.Usage=D3D11_USAGE_STAGING;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&staging,nullptr,slot.buffer.GetAddressOf()))) {slot.size=0;return;}
        slot.size=size;
    }
    counts.bytes+=size;
    if(whole) {context->CopyResource(slot.buffer.Get(),source.Get());slot.offset=offset;}
    else {
        const D3D11_BOX box{offset,0,0,offset+static_cast<UINT>(sizeof(CompositeConstants)),1,1};
        context->CopySubresourceRegion(slot.buffer.Get(),0,0,0,0,source.Get(),0,&box);slot.offset=0;
    }
    slot.pending=true;slot.frame=frame;nextSlot=(nextSlot+1)%slots.size();++counts.copied;
}
bool LatestComposite(CompositeConstants& constants,std::uint32_t& frame) {
    std::scoped_lock guard(lock);
    if(!haveLatest)return false;
    constants=latest;frame=latestFrame;return true;
}
CompositeCounts CompositePassCounts() {std::scoped_lock guard(lock);return counts;}
}
