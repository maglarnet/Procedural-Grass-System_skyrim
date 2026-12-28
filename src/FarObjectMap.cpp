// SPDX-License-Identifier: GPL-3.0-only
#include "FarObjects.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <cstring>
namespace NMN::Grass {
std::vector<float> CoarsenTops(std::span<const float> tops,unsigned size,unsigned factor) {
    if(!factor||!size||size%factor||tops.size()!=static_cast<std::size_t>(size)*size)return {};
    const unsigned coarse=size/factor;
    std::vector<float> out(static_cast<std::size_t>(coarse)*coarse,SceneTops::kEmpty);
    for(unsigned row=0;row<size;++row) {
        const float* source=tops.data()+static_cast<std::size_t>(row)*size;
        float* target=out.data()+static_cast<std::size_t>(row/factor)*coarse;
        for(unsigned o=0;o<coarse;++o,source+=factor) {
            float m=source[0];for(unsigned k=1;k<factor;++k)m=std::max(m,source[k]);
            target[o]=std::max(target[o],m);
        }
    }
    return out;
}
bool FarObjectMap::Create(ID3D11Device* device,std::string& error) {
    *this=FarObjectMap{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN far objects: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSize;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
    if(failed(device->CreateTexture2D(&desc,nullptr,&depth_),"depth map"))return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DXGI_FORMAT_D32_FLOAT;dsv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
    if(failed(device->CreateDepthStencilView(depth_.Get(),&dsv,&dsv_),"depth map target"))return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;srv.Texture2D.MipLevels=1;
    if(failed(device->CreateShaderResourceView(depth_.Get(),&srv,&depthSrv_),"depth map view"))return false;
    desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    if(failed(device->CreateTexture2D(&desc,nullptr,&near_),"near layer")||failed(device->CreateRenderTargetView(near_.Get(),nullptr,&nearRtv_),"near layer target")||
       failed(device->CreateShaderResourceView(near_.Get(),nullptr,&nearSrv_),"near layer view"))return false;
    auto* vs=programs->captureVertex.Get();
    if(failed(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vs_),"vertex shader"))return false;
    D3D11_INPUT_ELEMENT_DESC elements[4]{
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"ROW",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",2,DXGI_FORMAT_R32G32B32A32_FLOAT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    if(failed(device->CreateInputLayout(elements,4,vs->GetBufferPointer(),vs->GetBufferSize(),&fullLayout_),"input layout"))return false;
    elements[0].Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    if(failed(device->CreateInputLayout(elements,4,vs->GetBufferPointer(),vs->GetBufferSize(),&halfLayout_),"half input layout"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=kBatch*48;buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&rows_),"row buffer"))return false;
    const float scale[4]{1/kExtent,1/kDepthRange,0,0};D3D11_SUBRESOURCE_DATA init{scale,0,0};
    buffer.ByteWidth=16;buffer.Usage=D3D11_USAGE_IMMUTABLE;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=0;
    if(failed(device->CreateBuffer(&buffer,&init,&constants_),"constant buffer"))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(failed(device->CreateRasterizerState(&raster,&raster_),"rasterizer state"))return false;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=D3D11_COMPARISON_LESS;
    if(failed(device->CreateDepthStencilState(&depth,&depthState_),"depth state"))return false;
    ready_=true;return true;
}
unsigned FarObjectMap::Draw(ID3D11DeviceContext* context,std::span<const CaptureMesh> meshes) {
    if(!ready_)return 0;
    context->ClearDepthStencilView(dsv_.Get(),D3D11_CLEAR_DEPTH,1,0);
    context->OMSetRenderTargets(0,nullptr,dsv_.Get());
    const D3D11_VIEWPORT viewport{0,0,static_cast<float>(kSize),static_cast<float>(kSize),0,1};context->RSSetViewports(1,&viewport);
    context->RSSetState(raster_.Get());context->OMSetDepthStencilState(depthState_.Get(),0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(nullptr,nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    ID3D11Buffer* constants[1]{constants_.Get()};context->VSSetConstantBuffers(0,1,constants);
    unsigned drawn=0;ID3D11InputLayout* layout=nullptr;
    for(std::size_t first=0;first<meshes.size();first+=kBatch) {
        const auto end=std::min(meshes.size(),first+kBatch);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(rows_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))break;
        auto* rows=static_cast<float*>(mapped.pData);
        for(std::size_t i=first;i<end;++i)std::memcpy(rows+(i-first)*12,meshes[i].rows.data(),48);
        context->Unmap(rows_.Get(),0);
        for(std::size_t i=first;i<end;++i) {
            const auto& mesh=meshes[i];
            if(!mesh.vertices||!mesh.indices||!mesh.indexCount||!mesh.stride)continue;
            auto* wanted=mesh.halfPositions?halfLayout_.Get():fullLayout_.Get();
            if(wanted!=layout) {context->IASetInputLayout(wanted);layout=wanted;}
            ID3D11Buffer* buffers[2]{mesh.vertices.Get(),rows_.Get()};const UINT strides[2]{mesh.stride,48};const UINT offsets[2]{mesh.positionOffset,0};
            context->IASetVertexBuffers(0,2,buffers,strides,offsets);
            context->IASetIndexBuffer(mesh.indices.Get(),DXGI_FORMAT_R16_UINT,0);
            context->DrawIndexedInstanced(mesh.indexCount,1,0,0,static_cast<UINT>(i-first));
            ++drawn;
        }
    }
    ID3D11Buffer* none[2]{};const UINT zero[2]{};context->IASetVertexBuffers(0,2,none,zero,zero);
    context->OMSetRenderTargets(0,nullptr,nullptr);
    return drawn;
}
void FarObjectMap::ClearNear(ID3D11DeviceContext* context) {
    if(!ready_)return;
    const float empty[4]{SceneTops::kEmpty,SceneTops::kEmpty,SceneTops::kEmpty,SceneTops::kEmpty};
    context->ClearRenderTargetView(nearRtv_.Get(),empty);
}
void FarObjectMap::UploadNear(ID3D11DeviceContext* context,unsigned column,unsigned row,std::span<const float> coarse) {
    if(!ready_||coarse.size()!=static_cast<std::size_t>(kCellTexels)*kCellTexels||column+kCellTexels>kSize||row+kCellTexels>kSize)return;
    const D3D11_BOX box{column,row,0,column+kCellTexels,row+kCellTexels,1};
    context->UpdateSubresource(near_.Get(),0,&box,coarse.data(),kCellTexels*sizeof(float),0);
}
}
