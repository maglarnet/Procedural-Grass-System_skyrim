// SPDX-License-Identifier: GPL-3.0-only
#include "EarlyGrass.h"
#include "GrassPrograms.h"
#include "StateGuard.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
namespace {
bool SizeOf(ID3D11RenderTargetView* view,D3D11_TEXTURE2D_DESC& desc) {
    if(!view)return false;
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(&resource);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;if(!resource||FAILED(resource.As(&texture)))return false;
    texture->GetDesc(&desc);return true;
}
}
void EncodeGameNormal(const float normal[3],float encoded[2]) {
    const float scale=std::max(0.001f,std::sqrt(std::max(0.0f,8.0f-8.0f*normal[2])));
    encoded[0]=normal[0]/scale+0.5f;encoded[1]=normal[1]/scale+0.5f;
}
void GrassFieldNormal(const float view[16],float normal[3]) {
    float n[3]{view[8]*0.6f,view[9]*0.6f,view[10]*0.6f-1.0f};
    const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if(!(length>0.1f)||!std::isfinite(length)) {normal[0]=normal[1]=0;normal[2]=-1;return;}
    for(unsigned i=0;i<3;++i)normal[i]=n[i]/length;
}
bool EarlyGrass::Create(ID3D11Device* device,std::string& error) {
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT result,const char* what){if(SUCCEEDED(result))return false;error=std::string("early grass: ")+what;ps_.Reset();return true;};
    if(failed(device->CreateVertexShader(programs->earlyVertex->GetBufferPointer(),programs->earlyVertex->GetBufferSize(),nullptr,&vs_),"vertex shader"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=16;buffer.Usage=D3D11_USAGE_DEFAULT;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(failed(device->CreateBuffer(&buffer,nullptr,&constants_),"constants"))return false;
    D3D11_BLEND_DESC blend{};
    auto& t=blend.RenderTarget[0];t.BlendEnable=TRUE;t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    t.SrcBlend=D3D11_BLEND_SRC_ALPHA;t.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;t.BlendOp=D3D11_BLEND_OP_ADD;
    t.SrcBlendAlpha=D3D11_BLEND_ZERO;t.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;t.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    if(failed(device->CreateBlendState(&blend,&blend_),"blend state"))return false;
    t.SrcBlendAlpha=D3D11_BLEND_ONE;
    if(failed(device->CreateBlendState(&blend,&blendOwn_),"blend state of ENB's targets"))return false;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthFunc=D3D11_COMPARISON_ALWAYS;
    if(failed(device->CreateDepthStencilState(&depth,&depthState_),"depth state"))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(failed(device->CreateRasterizerState(&raster,&raster_),"raster state"))return false;
    return !failed(device->CreatePixelShader(programs->earlyPixel->GetBufferPointer(),programs->earlyPixel->GetBufferSize(),nullptr,&ps_),"pixel shader");
}
bool EarlyGrass::Fits(const EarlyTargets& targets) {
    if(!targets.depth||!targets.copy||targets.depth==targets.copy||!targets.depthView||!targets.copyView)return false;
    D3D11_TEXTURE2D_DESC a{},b{};targets.depth->GetDesc(&a);targets.copy->GetDesc(&b);
    return a.Width==b.Width&&a.Height==b.Height&&a.Format==b.Format&&a.MipLevels==b.MipLevels&&a.ArraySize==b.ArraySize&&
        a.SampleDesc.Count==1&&b.SampleDesc.Count==1;
}
void EarlyGrass::FindOwn(ID3D11DeviceContext* context,ID3D11RenderTargetView* colour,ID3D11RenderTargetView* own[2]) {
    auto read=[&] {
        ID3D11RenderTargetView* bound[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,bound,nullptr);
        own[0]=bound[5];own[1]=bound[6];
        for(auto* view:bound)if(view)view->Release();
        return own[0]||own[1];
    };
    if(read()||!colour)return;
    StateGuard restore(context);
    ID3D11RenderTargetView* views[2]{colour,nullptr};context->OMSetRenderTargets(2,views,nullptr);read();
}
void EarlyGrass::Before(ID3D11DeviceContext* context,const EarlyTargets& targets) const {context->CopyResource(targets.copy,targets.depth);}
EarlyWritten EarlyGrass::After(ID3D11DeviceContext* context,const EarlyTargets& targets,const float normal[3]) {
    D3D11_TEXTURE2D_DESC depth{},normals{},snow{},other{};targets.depth->GetDesc(&depth);
    auto fits=[&](ID3D11RenderTargetView* view,D3D11_TEXTURE2D_DESC& desc) {
        return SizeOf(view,desc)&&desc.Width==depth.Width&&desc.Height==depth.Height&&desc.SampleDesc.Count==1;
    };
    EarlyWritten written;written.normals=ps_&&fits(targets.normals,normals);
    ID3D11RenderTargetView* own[2]{};
    for(unsigned i=0;i<2;++i)if(ps_&&fits(targets.own[i],other)) {own[i]=targets.own[i];++written.own;}
    if(written.normals||written.own) {
        StateGuard restore(context);
        context->SetPredication(nullptr,FALSE);context->OMSetDepthStencilState(depthState_.Get(),0);const float factors[4]{};
        const D3D11_VIEWPORT viewport{0,0,static_cast<float>(depth.Width),static_cast<float>(depth.Height),0,1};
        context->RSSetViewports(1,&viewport);context->RSSetState(raster_.Get());
        context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
        context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
        ID3D11ShaderResourceView* inputs[2]{targets.copyView,targets.depthView};
        auto* constants=constants_.Get();context->PSSetConstantBuffers(0,1,&constants);
        auto draw=[&](ID3D11RenderTargetView* first,ID3D11RenderTargetView* second,ID3D11BlendState* blend,const float (&values)[4]) {
            ID3D11RenderTargetView* views[2]{first,second};context->OMSetRenderTargets(2,views,nullptr);
            context->PSSetShaderResources(0,2,inputs);context->OMSetBlendState(blend,factors,~0u);context->UpdateSubresource(constants,0,nullptr,values,0,0);context->Draw(3,0);
        };
        if(written.normals) {
            float values[4]{};EncodeGameNormal(normal,values);
            draw(targets.normals,fits(targets.snow,snow)?targets.snow:nullptr,blend_.Get(),values);
        }
        if(written.own)draw(own[0],own[1],blendOwn_.Get(),{0,0,0,0});
        ID3D11ShaderResourceView* none[2]{};context->PSSetShaderResources(0,2,none);
    }
    context->CopyResource(targets.copy,targets.depth);
    return written;
}
}
