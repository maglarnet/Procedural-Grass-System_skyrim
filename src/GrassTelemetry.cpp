// SPDX-License-Identifier: GPL-3.0-only
#include "GrassTelemetry.h"
#include <algorithm>
#include <cstring>
#include <string>
namespace NMN::Grass {
namespace {
void Name(ID3D11DeviceChild* object,const std::string& name) {object->SetPrivateData(WKPDID_D3DDebugObjectName,static_cast<UINT>(name.size()),name.data());}
}
void Telemetry::Create(ID3D11Device* device,bool occlusion) {
    *this=Telemetry{};occlusion_=occlusion;
    for(unsigned i=0;i<slots_.size();++i) {
        auto& slot=slots_[i];
        auto query=[&](D3D11_QUERY kind,Microsoft::WRL::ComPtr<ID3D11Query>& output,const char* label) {
            D3D11_QUERY_DESC desc{kind,0};if(FAILED(device->CreateQuery(&desc,&output)))return false;
            Name(output.Get(),"NMN_Grass.Telemetry."+std::to_string(i)+label);return true;
        };
        if(!query(D3D11_QUERY_TIMESTAMP_DISJOINT,slot.disjoint,".Disjoint")||!query(D3D11_QUERY_TIMESTAMP,slot.start,".Start")||
           !query(D3D11_QUERY_TIMESTAMP,slot.selection,".Selection")||!query(D3D11_QUERY_TIMESTAMP,slot.end,".End")||!query(D3D11_QUERY_EVENT,slot.ready,".Ready")||!query(D3D11_QUERY_OCCLUSION,slot.occlusion,".Occlusion"))return;
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(SelectionStats);desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&desc,nullptr,&slot.staging)))return;
        Name(slot.staging.Get(),"NMN_Grass.Telemetry."+std::to_string(i)+".Staging");
    }
    enabled_=true;
}
void Telemetry::Poll(ID3D11DeviceContext* context) {
    if(!enabled_)return;
    for(auto& slot:slots_) {
        if(!slot.pending)continue;
        BOOL ready=FALSE;
        const auto result=context->GetData(slot.ready.Get(),&ready,sizeof(ready),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(FAILED(result)){slot.pending=false;continue;}
        if(result!=S_OK||!ready)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};UINT64 start{},selection{},end{},passed{};
        if(context->GetData(slot.disjoint.Get(),&disjoint,sizeof(disjoint),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(slot.start.Get(),&start,sizeof(start),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(slot.selection.Get(),&selection,sizeof(selection),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(slot.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           (occlusion_&&context->GetData(slot.occlusion.Get(),&passed,sizeof(passed),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK))continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const auto mappedResult=context->Map(slot.staging.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
        if(mappedResult==DXGI_ERROR_WAS_STILL_DRAWING)continue;
        if(SUCCEEDED(mappedResult)) {
            if(!disjoint.Disjoint&&disjoint.Frequency&&start<=selection&&selection<=end) {
                times_.Answered(slot.frame,1000.0*static_cast<double>(end-start)/static_cast<double>(disjoint.Frequency));
                if(slot.serial>latest_.serial) {
                    std::memcpy(&latest_.stats,mapped.pData,sizeof(SelectionStats));latest_.serial=slot.serial;
                    latest_.passedSamples=passed;
                    latest_.selectionMs=1000.0*static_cast<double>(selection-start)/static_cast<double>(disjoint.Frequency);
                    latest_.drawMs=1000.0*static_cast<double>(end-selection)/static_cast<double>(disjoint.Frequency);
                }
            }
            context->Unmap(slot.staging.Get(),0);
        }
        slot.pending=false;
    }
}
void Telemetry::Begin(ID3D11DeviceContext* context) {
    active_=-1;if(frame_%every_)return;
    times_.Asked(frame_);if(!enabled_)return; // a frame that cannot be timed stays without an answer, and is not taken for one the pass did not run in
    for(unsigned i=0;i<slots_.size();++i)if(!slots_[i].pending) {
        active_=static_cast<int>(i);auto& slot=slots_[i];slot.serial=++serial_;slot.frame=frame_;
        context->Begin(slot.disjoint.Get());context->End(slot.start.Get());break;
    }
}
void Telemetry::SelectionDone(ID3D11DeviceContext* context) {if(active_>=0) {context->End(slots_[active_].selection.Get());if(occlusion_)context->Begin(slots_[active_].occlusion.Get());}}
void Telemetry::End(ID3D11DeviceContext* context,ID3D11Buffer* stats) {
    if(active_<0)return;
    auto& slot=slots_[active_];if(occlusion_)context->End(slot.occlusion.Get());context->End(slot.end.Get());context->CopyResource(slot.staging.Get(),stats);
    context->End(slot.ready.Get());context->End(slot.disjoint.Get());slot.pending=true;active_=-1;
}
void GpuTimer::Create(ID3D11Device* device,const char* name) {
    *this=GpuTimer{};
    for(auto& slot:slots_) {
        const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0},stamp{D3D11_QUERY_TIMESTAMP,0};
        if(FAILED(device->CreateQuery(&disjoint,&slot.disjoint))||FAILED(device->CreateQuery(&stamp,&slot.begin))||FAILED(device->CreateQuery(&stamp,&slot.end)))return;
        Name(slot.disjoint.Get(),name+std::string(".Disjoint"));Name(slot.begin.Get(),name+std::string(".Begin"));Name(slot.end.Get(),name+std::string(".End"));
    }
    enabled_=true;
}
void GpuTimer::Begin(ID3D11DeviceContext* context) {
    active_=-1;
    for(auto& slot:slots_) {
        if(!slot.pending)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};UINT64 begin{},end{};
        if(context->GetData(slot.disjoint.Get(),&clock,sizeof(clock),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||context->GetData(slot.begin.Get(),&begin,sizeof(begin),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(slot.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
        slot.pending=false;
        if(clock.Disjoint||!clock.Frequency||end<begin)continue;
        timing_.latest=static_cast<double>(end-begin)*1000.0/static_cast<double>(clock.Frequency);
        timing_.ms+=timing_.latest;timing_.worst=std::max(timing_.worst,timing_.latest);++timing_.samples;times_.Answered(slot.frame,timing_.latest);
    }
    if(frame_%every_)return;
    times_.Asked(frame_);if(!enabled_)return;
    for(std::size_t i=0;i<slots_.size();++i)if(!slots_[i].pending) {
        active_=static_cast<int>(i);slots_[i].frame=frame_;context->Begin(slots_[i].disjoint.Get());context->End(slots_[i].begin.Get());break;
    }
}
void GpuTimer::End(ID3D11DeviceContext* context) {
    if(active_<0)return;
    auto& slot=slots_[static_cast<std::size_t>(active_)];context->End(slot.end.Get());context->End(slot.disjoint.Get());slot.pending=true;active_=-1;
}
}
