// SPDX-License-Identifier: GPL-3.0-only
#include "PlantMarks.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <cstring>
namespace NMN::Grass {
bool PlantMarks::Create(ID3D11Device* device,std::string& error) {
    *this=PlantMarks{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=16;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    D3D11_UNORDERED_ACCESS_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_TYPELESS;view.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;view.Buffer.NumElements=4;view.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_RAW;
    if(FAILED(device->CreateComputeShader(programs->plantMark->GetBufferPointer(),programs->plantMark->GetBufferSize(),nullptr,&shader_))||
       FAILED(device->CreateBuffer(&desc,nullptr,&written_))||FAILED(device->CreateUnorderedAccessView(written_.Get(),&view,&view_))) {error="NMN: plant texture marks unavailable";return false;}
    constexpr char name[]="NMN_Grass.PlantMark";written_->SetPrivateData(WKPDID_D3DDebugObjectName,sizeof(name)-1,name);
    return true;
}
void PlantMarks::Update(ID3D11DeviceContext* context,std::span<ID3D11ShaderResourceView* const> textures) {
    // The short plant list takes quadratic scans. Index by view if the species limit grows.
    std::erase_if(asked_,[&](const Asked& a){return std::ranges::find(textures,a.texture.Get())==textures.end();});
    for(auto& a:asked_) {
        if(!a.answer)continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};const auto hr=context->Map(a.answer.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)continue;
        if(SUCCEEDED(hr)) {
            float answer[4];std::memcpy(answer,mapped.pData,sizeof(answer));context->Unmap(a.answer.Get(),0);
            if(answer[3]==1&&answer[0]>=1&&answer[1]>=1)a.mark={true,answer[2]>0.5f,answer[0],answer[1]};
        }
        a.answer.Reset();
    }
    if(!shader_)return;
    for(auto* texture:textures) {
        if(!texture||std::ranges::any_of(asked_,[&](const Asked& a){return a.texture.Get()==texture;}))continue;
        Asked a;a.texture=texture;
        Microsoft::WRL::ComPtr<ID3D11Device> device;context->GetDevice(&device);
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=16;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(SUCCEEDED(device->CreateBuffer(&desc,nullptr,&a.answer))) {
            ID3D11UnorderedAccessView* none=nullptr;ID3D11ShaderResourceView* empty=nullptr;auto* to=view_.Get();
            context->CSSetShader(shader_.Get(),nullptr,0);context->CSSetShaderResources(0,1,&texture);context->CSSetUnorderedAccessViews(0,1,&to,nullptr);
            context->Dispatch(1,1,1);
            context->CSSetUnorderedAccessViews(0,1,&none,nullptr);context->CSSetShaderResources(0,1,&empty);
            context->CopyResource(a.answer.Get(),written_.Get());
        }
        asked_.push_back(std::move(a));
    }
}
PlantMarks::Mark PlantMarks::Of(ID3D11ShaderResourceView* texture) const {
    if(!texture)return {};
    const auto it=std::ranges::find_if(asked_,[&](const Asked& a){return a.texture.Get()==texture;});return it==asked_.end()?Mark{}:it->mark;
}
}
