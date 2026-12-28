// SPDX-License-Identifier: GPL-3.0-only
#include "MarksGpu.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
namespace NMN::Grass {
bool MarksGpu::Create(ID3D11Device* device,std::string& error) {
    *this=MarksGpu{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN marks: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    auto texture=[&](Microsoft::WRL::ComPtr<ID3D11Texture2D>& tex,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& srv,Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>& uav,const char* what,UINT side=Marks::kTexels) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=side;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_UINT;desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        return !failed(device->CreateTexture2D(&desc,nullptr,&tex),what)&&!failed(device->CreateShaderResourceView(tex.Get(),nullptr,&srv),what)&&
               !failed(device->CreateUnorderedAccessView(tex.Get(),nullptr,&uav),what);
    };
    if(!texture(end_,endSrv_,endUav_,"burn end layer")||!texture(start_,startSrv_,startUav_,"burn start layer")||!texture(cut_,cutSrv_,cutUav_,"cut layer",Marks::kCutTexels))return false;
    if(!texture(endBefore_,endBeforeSrv_,endBeforeUav_,"burn layer copy")||!texture(cutBefore_,cutBeforeSrv_,cutBeforeUav_,"cut layer copy",Marks::kCutTexels)||
       !texture(velocity_,velocitySrv_,velocityUav_,"cut velocity layer",Marks::kCutTexels))return false;
    D3D11_BUFFER_DESC burns{};burns.ByteWidth=sizeof(GpuBurn)*Marks::kStampBatch;burns.StructureByteStride=sizeof(GpuBurn);burns.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    burns.BindFlags=D3D11_BIND_SHADER_RESOURCE;burns.Usage=D3D11_USAGE_DYNAMIC;burns.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&burns,nullptr,&burns_),"burn buffer")||failed(device->CreateShaderResourceView(burns_.Get(),nullptr,&burnsSrv_),"burn buffer view"))return false;
    D3D11_BUFFER_DESC cuts=burns;cuts.ByteWidth=sizeof(GpuCut)*Marks::kCutBatch;cuts.StructureByteStride=sizeof(GpuCut);
    if(failed(device->CreateBuffer(&cuts,nullptr,&cuts_),"cut buffer")||failed(device->CreateShaderResourceView(cuts_.Get(),nullptr,&cutsSrv_),"cut buffer view"))return false;
    D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(StampConstants);cb.Usage=D3D11_USAGE_DYNAMIC;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&cb,nullptr,&constants_),"constants"))return false;
    auto* code=programs->marksStamp.Get();
    if(failed(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader_),"stamp shader"))return false;
    auto* cutCode=programs->marksCut.Get();
    if(failed(device->CreateComputeShader(cutCode->GetBufferPointer(),cutCode->GetBufferSize(),nullptr,&cutShader_),"cut stamp shader"))return false;
    for(auto& t:timers_) {
        D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0},stamp{D3D11_QUERY_TIMESTAMP,0};
        if(FAILED(device->CreateQuery(&disjoint,&t.disjoint))||FAILED(device->CreateQuery(&stamp,&t.begin))||FAILED(device->CreateQuery(&stamp,&t.end)))t={};
    }
    created_=true;return true;
}
void MarksGpu::CollectTimers(ID3D11DeviceContext* context) {
    for(auto& t:timers_) {
        if(!t.pending)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};UINT64 begin{},end{};
        if(context->GetData(t.disjoint.Get(),&clock,sizeof(clock),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.begin.Get(),&begin,sizeof(begin),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
        t.pending=false;
        if(!clock.Disjoint&&clock.Frequency&&end>=begin) {
            const double ms=static_cast<double>(end-begin)*1000.0/static_cast<double>(clock.Frequency);
            stats_.cutGpuMs+=ms;++stats_.cutTimed;stats_.cutGpuWorst=std::max(stats_.cutGpuWorst,ms);
            if(t.redraw)stats_.redrawGpuWorst=std::max(stats_.redrawGpuWorst,ms);
        }
    }
}
bool MarksGpu::Stamp(ID3D11DeviceContext* context,const std::vector<Marks::Burn>& burns,std::uint32_t regrowTicks,std::string& error) {
    auto upload=[&](ID3D11Buffer* buffer,const void* data,std::size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return false;
        std::memcpy(mapped.pData,data,bytes);context->Unmap(buffer,0);return true;
    };
    ID3D11ShaderResourceView* srv=burnsSrv_.Get();ID3D11UnorderedAccessView* uavs[2]{endUav_.Get(),startUav_.Get()};ID3D11Buffer* cb=constants_.Get();
    context->CSSetShader(shader_.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);context->CSSetUnorderedAccessViews(0,2,uavs,nullptr);
    bool ok=true;
    for(std::size_t first=0;first<burns.size()&&ok;first+=Marks::kStampBatch) {
        const auto count=std::min<std::size_t>(Marks::kStampBatch,burns.size()-first);
        GpuBurn batch[Marks::kStampBatch]{};unsigned span=1;
        for(std::size_t i=0;i<count;++i) {
            const auto& b=burns[first+i];
            batch[i]={static_cast<float>(b.x-frame_.corner[0]),static_cast<float>(b.y-frame_.corner[1]),b.radius,b.strength,b.start,b.seed,{}};
            span=std::max(span,static_cast<unsigned>(std::ceil(2*(b.radius*1.15f+Marks::kTexel)/Marks::kTexel))+1);
        }
        const StampConstants constants{static_cast<std::uint32_t>(count),Marks::kTexels,Marks::kTexel,static_cast<float>(regrowTicks)};
        if(!upload(burns_.Get(),batch,count*sizeof(GpuBurn))||!upload(constants_.Get(),&constants,sizeof(constants))) {error="NMN marks: an upload failed";ok=false;break;}
        context->CSSetShaderResources(0,1,&srv);
        const UINT groups=(span+7)/8;
        context->Dispatch(groups,groups,static_cast<UINT>(count));
        stats_.stamped+=count;++stats_.dispatches;
    }
    ID3D11ShaderResourceView* noSrv=nullptr;ID3D11UnorderedAccessView* noUav[2]{};
    context->CSSetUnorderedAccessViews(0,2,noUav,nullptr);context->CSSetShaderResources(0,1,&noSrv);
    return ok;
}
bool MarksGpu::Update(ID3D11DeviceContext* context,Marks::Store& store,std::uint32_t space,double playerX,double playerY,std::uint32_t regrowTicks,std::string& error) {
    freshBurns_=false;
    if(!created_||!context)return true;
    double corner[2];Marks::WindowFor(playerX,playerY,corner);
    bool rebuild=!frame_.valid||frame_.space!=space||corner[0]!=frame_.corner[0]||corner[1]!=frame_.corner[1];
    auto burns=store.TakeFresh(rebuild);
    std::erase_if(burns,[&](const Marks::Burn& b){return b.space!=space;});
    if(rebuild) {
        const UINT zero[4]{};
        context->ClearUnorderedAccessViewUint(endUav_.Get(),zero);context->ClearUnorderedAccessViewUint(startUav_.Get(),zero);
        frame_.corner[0]=corner[0];frame_.corner[1]=corner[1];frame_.space=space;frame_.valid=true;++stats_.redraws;
    }
    if(burns.empty())return true;
    if(!rebuild) {context->CopyResource(endBefore_.Get(),end_.Get());freshBurns_=true;}
    if(!Stamp(context,burns,regrowTicks,error)) {frame_={};freshBurns_=false;return false;}
    return true;
}
bool MarksGpu::UpdateCuts(ID3D11DeviceContext* context,Marks::CutStore& store,std::uint32_t space,double playerX,double playerY,float rate,std::string& error) {
    freshCuts_=false;
    if(!created_||!context)return true;
    const auto started=std::chrono::steady_clock::now();
    CollectTimers(context);
    double corner[2];Marks::CutWindowFor(playerX,playerY,corner);
    bool rebuild=!cutFrame_.valid||cutFrame_.space!=space||corner[0]!=cutFrame_.corner[0]||corner[1]!=cutFrame_.corner[1];
    auto cuts=store.TakeFresh(rebuild);
    std::erase_if(cuts,[&](const Marks::Cut& c){return c.space!=space;});
    const auto before=cuts.size();
    std::erase_if(cuts,[&](const Marks::Cut& c){
        const double r=c.radius+Marks::kCutTexel;
        return std::max(c.x0,c.x1)+r<corner[0]||std::min(c.x0,c.x1)-r>corner[0]+Marks::kCutSpan||std::max(c.y0,c.y1)+r<corner[1]||std::min(c.y0,c.y1)-r>corner[1]+Marks::kCutSpan;
    });
    stats_.cutsOutside+=before-cuts.size();
    if(rebuild) {
        const UINT zero[4]{};context->ClearUnorderedAccessViewUint(cutUav_.Get(),zero);
        cutFrame_.corner[0]=corner[0];cutFrame_.corner[1]=corner[1];cutFrame_.space=space;cutFrame_.valid=true;++stats_.cutRedraws;
    }
    if(cuts.empty())return true;
    if(!rebuild) {context->CopyResource(cutBefore_.Get(),cut_.Get());freshCuts_=true;}
    ID3D11ShaderResourceView* srv=cutsSrv_.Get();ID3D11UnorderedAccessView* uavs[2]{cutUav_.Get(),velocityUav_.Get()};ID3D11Buffer* cb=constants_.Get();
    context->CSSetShader(cutShader_.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);context->CSSetUnorderedAccessViews(0,2,uavs,nullptr);
    auto& timer=timers_[nextTimer_];const bool timed=timer.disjoint&&!timer.pending;
    if(timed) {context->Begin(timer.disjoint.Get());context->End(timer.begin.Get());}
    bool ok=true;
    for(std::size_t first=0;first<cuts.size();first+=Marks::kCutBatch) {
        const auto count=std::min<std::size_t>(Marks::kCutBatch,cuts.size()-first);
        GpuCut batch[Marks::kCutBatch]{};unsigned span=1;
        for(std::size_t i=0;i<count;++i) {
            const auto& c=cuts[first+i];
            batch[i]={static_cast<float>(c.x0-corner[0]),static_cast<float>(c.y0-corner[1]),static_cast<float>(c.x1-corner[0]),static_cast<float>(c.y1-corner[1]),c.h0,c.h1,c.radius,c.start,c.vx,c.vy};
            const double reach=std::max(std::abs(c.x1-c.x0),std::abs(c.y1-c.y0))+2*(c.radius+Marks::kCutTexel);
            span=std::max(span,static_cast<unsigned>(std::ceil(reach/Marks::kCutTexel))+2);
        }
        const StampConstants constants{static_cast<std::uint32_t>(count),Marks::kCutTexels,Marks::kCutTexel,rate};
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(cuts_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN marks: a cut upload failed";ok=false;break;}
        std::memcpy(mapped.pData,batch,count*sizeof(GpuCut));context->Unmap(cuts_.Get(),0);
        if(FAILED(context->Map(constants_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN marks: a cut upload failed";ok=false;break;}
        std::memcpy(mapped.pData,&constants,sizeof(constants));context->Unmap(constants_.Get(),0);
        context->CSSetShaderResources(0,1,&srv);
        const UINT groups=(std::min(span,256u)+7)/8;
        context->Dispatch(groups,groups,static_cast<UINT>(count));
        stats_.cutsStamped+=count;++stats_.cutDispatches;
    }
    if(timed) {
        context->End(timer.end.Get());context->End(timer.disjoint.Get());timer.pending=true;timer.redraw=rebuild;
        nextTimer_=(nextTimer_+1)%static_cast<unsigned>(std::size(timers_));
    }
    ID3D11ShaderResourceView* noSrv=nullptr;ID3D11UnorderedAccessView* noUav[2]{};
    context->CSSetUnorderedAccessViews(0,2,noUav,nullptr);context->CSSetShaderResources(0,1,&noSrv);
    if(!ok) {cutFrame_={};freshCuts_=false;}
    stats_.cutCpuWorst=std::max(stats_.cutCpuWorst,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    return ok;
}
void MarksGpu::CutConstants(std::uint32_t now,float rate,float (&c)[4],float (&d)[4],std::uint32_t (&u)[4]) const {
    std::fill(std::begin(c),std::end(c),0.0f);std::fill(std::begin(d),std::end(d),0.0f);std::fill(std::begin(u),std::end(u),0u);
    if(!cutFrame_.valid)return;
    c[0]=static_cast<float>(cutFrame_.corner[0]);c[1]=static_cast<float>(cutFrame_.corner[1]);c[2]=1/Marks::kCutTexel;c[3]=static_cast<float>(Marks::kCutTexels);
    d[0]=rate;u[0]=now;u[1]=1;
}
void MarksGpu::Constants(std::uint32_t now,std::uint32_t regrowTicks,float (&a)[4],std::uint32_t (&t)[4]) const {
    if(!frame_.valid) {std::fill(std::begin(a),std::end(a),0.0f);std::fill(std::begin(t),std::end(t),0u);return;}
    a[0]=static_cast<float>(frame_.corner[0]);a[1]=static_cast<float>(frame_.corner[1]);a[2]=1/Marks::kTexel;a[3]=static_cast<float>(Marks::kTexels);
    t[0]=now;t[1]=std::max<std::uint32_t>(regrowTicks,1);t[2]=static_cast<std::uint32_t>(Marks::kEmberSeconds*Marks::kTicksPerSecond);t[3]=1;
}
}
