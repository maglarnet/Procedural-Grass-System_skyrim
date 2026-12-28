// SPDX-License-Identifier: GPL-3.0-only
#include "MeshPlantDraw.h"
#include "GrassPrograms.h"
#include "GrassSelection.h"
#include <algorithm>
#include <cstring>
namespace NMN::Grass {
namespace {
float Unit(std::uint32_t n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;return static_cast<float>(n>>8)/16777216.0f;}
}
MeshPlantInstance MeshPlantCopy(const Root& root,const MeshTypeRow& row,float distance,float range,float now) {
    MeshPlantInstance copy;copy.position[0]=root.position.x;copy.position[1]=root.position.y;copy.position[2]=root.position.z;
    copy.yaw=Unit(root.seed+101u)*6.2831853f;
    copy.scale=root.scale*(1+row.shape[2]*(Unit(root.seed+102u)*2-1));
    copy.tint=1+row.shape[3]*(Unit(root.seed+103u)-0.5f)*0.6f;
    copy.phase=Unit(root.seed+104u);
    const float t=std::clamp((range-distance)/std::max(range*0.2f,1.0f),0.0f,1.0f);
    copy.fade=t*t*(3-2*t)*(root.spawnTime<0?1.0f:BirthFade(now-root.spawnTime));
    return copy;
}
bool MeshPlantRenderer::Create(ID3D11Device* device,std::string& error) {
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN mesh plants: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(failed(device->CreateVertexShader(programs->meshVertex->GetBufferPointer(),programs->meshVertex->GetBufferSize(),nullptr,&vs_),"vertex shader")||
       failed(device->CreatePixelShader(programs->meshPixel->GetBufferPointer(),programs->meshPixel->GetBufferSize(),nullptr,&ps_),"pixel shader"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=80;buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&draw_),"draw constants"))return false;
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_ANISOTROPIC;sampler.MaxAnisotropy=8;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
    if(failed(device->CreateSamplerState(&sampler,&sampler_),"sampler"))return false;
    device_=device;layouts_.clear();return true;
}
ID3D11InputLayout* MeshPlantRenderer::Layout(ID3D11Device* device,const MeshPlantModel& model,std::string& error) {
    const unsigned normalAt=model.normal?model.normalOffset:0,colorAt=model.color?model.colorOffset:0;
    const std::uint64_t key=(model.fullPrecision?1ull:0ull)|(std::uint64_t(model.uvOffset)<<8)|(std::uint64_t(normalAt)<<24)|(std::uint64_t(colorAt)<<40);
    if(const auto it=layouts_.find(key);it!=layouts_.end())return it->second.Get();
    const D3D11_INPUT_ELEMENT_DESC elements[8]{
        {"POSITION",0,model.fullPrecision?DXGI_FORMAT_R32G32B32_FLOAT:DXGI_FORMAT_R16G16B16A16_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R16G16_FLOAT,0,model.uvOffset,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,normalAt,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,colorAt,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"INSTANCE",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"INSTANCE",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"INSTANCE",2,DXGI_FORMAT_R32G32B32A32_UINT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"INSTANCE",3,DXGI_FORMAT_R32G32B32A32_UINT,1,48,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    const auto* programs=PreparePrograms(error);if(!programs)return nullptr;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    if(FAILED(device->CreateInputLayout(elements,8,programs->meshVertex->GetBufferPointer(),programs->meshVertex->GetBufferSize(),&layout))) {
        error="NMN mesh plants: an input layout failed (uv "+std::to_string(model.uvOffset)+", normal "+std::to_string(normalAt)+", colour "+std::to_string(colorAt)+")";
        return nullptr;
    }
    return (layouts_[key]=layout).Get();
}
bool MeshPlantRenderer::Draw(ID3D11DeviceContext* context,const MeshPlantFrame& frame,ID3D11Buffer* arguments,ID3D11Buffer* instances,std::string& error) {
    lastDraws_=0;
    if(!context||!arguments||!instances||frame.types.empty())return true;
    Microsoft::WRL::ComPtr<ID3D11Device> device;context->GetDevice(&device);
    if(device.Get()!=device_&&!Create(device.Get(),error))return false;
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    auto* cb=draw_.Get();context->VSSetConstantBuffers(1,1,&cb);context->PSSetConstantBuffers(1,1,&cb);
    auto* sampler=sampler_.Get();context->PSSetSamplers(1,1,&sampler);
    for(std::size_t m=0;m<frame.types.size()&&m<frame.models.size();++m) {
        const auto& model=frame.models[m];const std::uint32_t type=frame.types[m];
        if(type>=frame.rows.size()||!model.vertices||!model.indices||!model.diffuse||!model.indexCount||!model.stride)continue;
        auto* layout=Layout(device.Get(),model,error);if(!layout)return false;
        const float constants[20]{model.rows[0],model.rows[1],model.rows[2],model.rows[3],model.rows[4],model.rows[5],model.rows[6],model.rows[7],model.rows[8],model.rows[9],model.rows[10],model.rows[11],
            model.height,model.alpha,model.normal?1.0f:0.0f,model.color?1.0f:0.0f, model.wavePeriod,model.twoSided?1.0f:0.0f,frame.stiffness,0};
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(draw_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN mesh plants: Map draw constants failed";return false;}
        std::memcpy(mapped.pData,constants,sizeof(constants));context->Unmap(draw_.Get(),0);
        context->IASetInputLayout(layout);
        ID3D11Buffer* buffers[2]{model.vertices,instances};const UINT strides[2]{model.stride,sizeof(MeshPlantInstance)};const UINT offsets[2]{};
        context->IASetVertexBuffers(0,2,buffers,strides,offsets);
        context->IASetIndexBuffer(model.indices,DXGI_FORMAT_R16_UINT,0);
        auto* diffuse=model.diffuse;context->PSSetShaderResources(5,1,&diffuse);
        context->DrawIndexedInstancedIndirect(arguments,type*Selection::kMeshArgumentBytes);
        ++lastDraws_;
    }
    ID3D11Buffer* none[2]{};const UINT zero[2]{};context->IASetVertexBuffers(0,2,none,zero,zero);
    context->IASetIndexBuffer(nullptr,DXGI_FORMAT_R16_UINT,0);context->IASetInputLayout(nullptr);
    ID3D11ShaderResourceView* noTexture=nullptr;context->PSSetShaderResources(5,1,&noTexture);
    return true;
}
}
