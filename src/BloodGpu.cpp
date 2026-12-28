// SPDX-License-Identifier: GPL-3.0-only
#include "BloodGpu.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace NMN::Grass {
bool BloodGpu::Create(ID3D11Device* device,std::string& error) {
    *this=BloodGpu{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN blood: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=Marks::kBloodTexels;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_UINT;desc.SampleDesc.Count=1;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    if(failed(device->CreateTexture2D(&desc,nullptr,&end_),"the layer")||failed(device->CreateShaderResourceView(end_.Get(),nullptr,&endSrv_),"the layer's view")||failed(device->CreateUnorderedAccessView(end_.Get(),nullptr,&endUav_),"the layer's view")||
       failed(device->CreateTexture2D(&desc,nullptr,&made_),"the layer")||failed(device->CreateShaderResourceView(made_.Get(),nullptr,&madeSrv_),"the layer's view")||failed(device->CreateUnorderedAccessView(made_.Get(),nullptr,&madeUav_),"the layer's view"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=sizeof(GpuSpatter)*Marks::kSpatterBatch;buffer.StructureByteStride=sizeof(GpuSpatter);buffer.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    buffer.BindFlags=D3D11_BIND_SHADER_RESOURCE;buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&spatters_),"the spatter buffer")||failed(device->CreateShaderResourceView(spatters_.Get(),nullptr,&spattersSrv_),"the spatter buffer's view"))return false;
    D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(StampConstants);cb.Usage=D3D11_USAGE_DYNAMIC;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&cb,nullptr,&constants_),"the constants"))return false;
    auto* code=programs->bloodStamp.Get();
    if(failed(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader_),"the stamp shader"))return false;
    created_=true;return true;
}
bool BloodGpu::Update(ID3D11DeviceContext* context,Marks::BloodStore& store,std::uint32_t space,double playerX,double playerY,std::uint32_t life,std::string& error) {
    if(!created_||!context)return true;
    double corner[2];Marks::BloodWindowFor(playerX,playerY,corner);
    bool rebuild=!frame_.valid||frame_.space!=space||corner[0]!=frame_.corner[0]||corner[1]!=frame_.corner[1];
    auto spatters=store.TakeFresh(rebuild);
    std::erase_if(spatters,[&](const Marks::Spatter& s){return s.space!=space;});
    const auto before=spatters.size();
    std::erase_if(spatters,[&](const Marks::Spatter& s){
        const double r=s.reach*1.15+2*Marks::kBloodTexel;
        return s.x+r<corner[0]||s.x-r>corner[0]+Marks::kBloodSpan||s.y+r<corner[1]||s.y-r>corner[1]+Marks::kBloodSpan;
    });
    stats_.outside+=before-spatters.size();
    if(rebuild) {
        const UINT zero[4]{};
        context->ClearUnorderedAccessViewUint(endUav_.Get(),zero);context->ClearUnorderedAccessViewUint(madeUav_.Get(),zero);
        frame_.corner[0]=corner[0];frame_.corner[1]=corner[1];frame_.space=space;frame_.valid=true;++stats_.redraws;
    }
    if(spatters.empty())return true;
    auto upload=[&](ID3D11Buffer* target,const void* data,std::size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(target,0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return false;
        std::memcpy(mapped.pData,data,bytes);context->Unmap(target,0);return true;
    };
    ID3D11ShaderResourceView* srv=spattersSrv_.Get();ID3D11UnorderedAccessView* uavs[2]{endUav_.Get(),madeUav_.Get()};ID3D11Buffer* cb=constants_.Get();
    context->CSSetShader(shader_.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);context->CSSetUnorderedAccessViews(0,2,uavs,nullptr);
    bool ok=true;
    for(std::size_t first=0;first<spatters.size();first+=Marks::kSpatterBatch) {
        const auto count=std::min<std::size_t>(Marks::kSpatterBatch,spatters.size()-first);
        GpuSpatter batch[Marks::kSpatterBatch]{};unsigned span=1;
        for(std::size_t i=0;i<count;++i) {
            const auto& s=spatters[first+i];
            batch[i]={static_cast<float>(s.x-frame_.corner[0]),static_cast<float>(s.y-frame_.corner[1]),s.dx,s.dy,s.reach,s.strength,s.shed,s.made,s.seed,{}};
            span=std::max(span,static_cast<unsigned>(std::ceil(2*(s.reach*1.15f+2*Marks::kBloodTexel)/Marks::kBloodTexel))+1);
        }
        const StampConstants constants{static_cast<std::uint32_t>(count),Marks::kBloodTexels,Marks::kBloodTexel,static_cast<float>(life)};
        if(!upload(spatters_.Get(),batch,count*sizeof(GpuSpatter))||!upload(constants_.Get(),&constants,sizeof(constants))) {error="NMN blood: an upload failed";ok=false;break;}
        context->CSSetShaderResources(0,1,&srv);
        const UINT groups=(span+7)/8;
        context->Dispatch(groups,groups,static_cast<UINT>(count));
        stats_.stamped+=count;++stats_.dispatches;
    }
    ID3D11ShaderResourceView* noSrv=nullptr;ID3D11UnorderedAccessView* noUav[2]{};
    context->CSSetUnorderedAccessViews(0,2,noUav,nullptr);context->CSSetShaderResources(0,1,&noSrv);
    if(!ok)frame_={};
    return ok;
}
void BloodGpu::Constants(std::uint32_t wash,std::uint32_t life,std::uint32_t dry,float (&a)[4],std::uint32_t (&t)[4]) const {
    std::fill(std::begin(a),std::end(a),0.0f);std::fill(std::begin(t),std::end(t),0u);
    if(!frame_.valid)return;
    a[0]=static_cast<float>(frame_.corner[0]);a[1]=static_cast<float>(frame_.corner[1]);a[2]=1/Marks::kBloodTexel;a[3]=static_cast<float>(Marks::kBloodTexels);
    t[0]=wash;t[1]=std::max<std::uint32_t>(life,1);t[2]=dry;t[3]=Marks::BloodDryTicks();
}
}
