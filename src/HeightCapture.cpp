// SPDX-License-Identifier: GPL-3.0-only
#include "HeightCapture.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <chrono>
#include <cstring>
namespace NMN::Grass {
namespace {
constexpr float kCleared=-1e30f;
}
bool HeightCapture::Create(ID3D11Device* device,std::string& error) {
    ready_=false;
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN scene capture: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSize;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    if(failed(device->CreateTexture2D(&desc,nullptr,&target_),"height target")||failed(device->CreateRenderTargetView(target_.Get(),nullptr,&rtv_),"height view"))return false;
    desc.Format=DXGI_FORMAT_R8_UINT;
    if(failed(device->CreateTexture2D(&desc,nullptr,&ruleTarget_),"rule target")||failed(device->CreateRenderTargetView(ruleTarget_.Get(),nullptr,&ruleRtv_),"rule view"))return false;
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    if(failed(device->CreateTexture2D(&desc,nullptr,&depth_),"depth target")||failed(device->CreateDepthStencilView(depth_.Get(),nullptr,&dsv_),"depth view"))return false;
    desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    for(auto& s:staging_) {s={};if(failed(device->CreateTexture2D(&desc,nullptr,&s.texture),"readback texture"))return false;}
    desc.Format=DXGI_FORMAT_R8_UINT;
    for(auto& s:staging_)if(failed(device->CreateTexture2D(&desc,nullptr,&s.rules),"rule readback texture"))return false;
    auto* vs=programs->captureRuleVertex.Get();auto* ps=programs->captureRulePixel.Get();
    if(failed(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vs_),"vertex shader")||
       failed(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&ps_),"pixel shader"))return false;
    D3D11_INPUT_ELEMENT_DESC elements[5]{
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"ROW",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",2,DXGI_FORMAT_R32G32B32A32_FLOAT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"RULE",0,DXGI_FORMAT_R32_UINT,1,48,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    if(failed(device->CreateInputLayout(elements,5,vs->GetBufferPointer(),vs->GetBufferSize(),&fullLayout_),"input layout"))return false;
    elements[0].Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
    if(failed(device->CreateInputLayout(elements,5,vs->GetBufferPointer(),vs->GetBufferSize(),&halfLayout_),"half input layout"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=kDrawsPerStep*kRowBytes;buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&rows_),"row buffer"))return false;
    buffer.ByteWidth=16;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    if(failed(device->CreateBuffer(&buffer,nullptr,&constants_),"constant buffer"))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(failed(device->CreateRasterizerState(&raster,&raster_),"rasterizer state"))return false;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=D3D11_COMPARISON_LESS;
    if(failed(device->CreateDepthStencilState(&depth,&depthState_),"depth state"))return false;
    D3D11_BLEND_DESC blend{};blend.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    if(failed(device->CreateBlendState(&blend,&blend_),"blend state"))return false;
    cutoutCode_=programs->captureCutoutVertex;auto* cutPs=programs->captureCutoutPixel.Get();
    if(failed(device->CreateVertexShader(cutoutCode_->GetBufferPointer(),cutoutCode_->GetBufferSize(),nullptr,&cutoutVs_),"cut-out vertex shader")||
       failed(device->CreatePixelShader(cutPs->GetBufferPointer(),cutPs->GetBufferSize(),nullptr,&cutoutPs_),"cut-out pixel shader"))return false;
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
    if(failed(device->CreateSamplerState(&sampler,&sampler_),"cut-out sampler"))return false;
    device_=device;cutoutLayouts_.clear();
    busy_=false;meshes_.clear();next_=0;ready_=true;return true;
}
ID3D11InputLayout* HeightCapture::CutoutLayout(const CaptureMesh& mesh) {
    if(!device_||!cutoutCode_||mesh.uvOffset>=mesh.stride||(mesh.colorOffset!=~0u&&mesh.colorOffset>=mesh.stride))return nullptr;
    const bool ownColour=mesh.colorOffset!=~0u;
    const std::uint32_t key=(mesh.halfPositions?1u:0u)|(mesh.uvOffset<<1)|((ownColour?mesh.colorOffset:0xFFu)<<9);
    if(const auto it=cutoutLayouts_.find(key);it!=cutoutLayouts_.end())return it->second.Get();
    const D3D11_INPUT_ELEMENT_DESC elements[8]{
        {"POSITION",0,mesh.halfPositions?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R16G16_FLOAT,0,mesh.uvOffset,D3D11_INPUT_PER_VERTEX_DATA,0},
        ownColour?D3D11_INPUT_ELEMENT_DESC{"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,mesh.colorOffset,D3D11_INPUT_PER_VERTEX_DATA,0}:
                  D3D11_INPUT_ELEMENT_DESC{"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,1,kWhiteAt,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",0,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",1,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"ROW",2,DXGI_FORMAT_R32G32B32A32_FLOAT,1,32,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"RULE",0,DXGI_FORMAT_R32_UINT,1,kRuleAt,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"THRESHOLD",0,DXGI_FORMAT_R32_FLOAT,1,kThresholdAt,D3D11_INPUT_PER_INSTANCE_DATA,1}};
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    if(FAILED(device_->CreateInputLayout(elements,8,cutoutCode_->GetBufferPointer(),cutoutCode_->GetBufferSize(),&layout)))layout.Reset();
    return (cutoutLayouts_[key]=layout).Get();
}
bool HeightCapture::CanBegin() const {
    if(!ready_||busy_)return false;
    return std::any_of(staging_.begin(),staging_.end(),[](const Staging& s){return !s.reserved;});
}
unsigned HeightCapture::InFlight() const {
    return static_cast<unsigned>(std::count_if(staging_.begin(),staging_.end(),[](const Staging& s){return s.reserved;}));
}
void HeightCapture::Begin(int cellX,int cellY,float baseZ,std::vector<CaptureMesh> meshes,int shareSlice) {
    if(!CanBegin())return;
    for(unsigned i=0;i<kStaging;++i)if(!staging_[i].reserved) {slot_=i;break;}
    auto& s=staging_[slot_];s.reserved=true;s.copied=false;s.cellX=cellX;s.cellY=cellY;s.baseZ=baseZ;
    meshes_=std::move(meshes);next_=0;started_=false;busy_=true;
    shareAt_=static_cast<std::size_t>(std::stable_partition(meshes_.begin(),meshes_.end(),[](const CaptureMesh& m){return !m.plant&&!m.cutout&&!m.land;})-meshes_.begin());
    shareSlice_=sharedTexture_&&shareSlice>=0&&static_cast<unsigned>(shareSlice)<sharedSlices_?shareSlice:-1;shared_=false;
}
bool HeightCapture::CreateShared(ID3D11Device* device,unsigned slices,std::string& error) {
    ReleaseShared();
    if(!device||!slices)return false;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSize;desc.MipLevels=1;desc.ArraySize=slices;desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    if(const auto hr=device->CreateTexture2D(&desc,nullptr,&sharedTexture_);FAILED(hr)) {error="NMN shared tiles: texture failed ("+std::to_string(static_cast<unsigned>(hr))+")";ReleaseShared();return false;}
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_FLOAT;view.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    view.Texture2DArray.MipLevels=1;view.Texture2DArray.ArraySize=slices;
    if(const auto hr=device->CreateShaderResourceView(sharedTexture_.Get(),&view,&sharedView_);FAILED(hr)) {error="NMN shared tiles: view failed ("+std::to_string(static_cast<unsigned>(hr))+")";ReleaseShared();return false;}
    sharedSlices_=slices;return true;
}
unsigned HeightCapture::Step(ID3D11DeviceContext* context) {
    if(!busy_)return 0;
    if(!started_) {
        const float cleared[4]{kCleared,kCleared,kCleared,kCleared};
        context->ClearRenderTargetView(rtv_.Get(),cleared);context->ClearDepthStencilView(dsv_.Get(),D3D11_CLEAR_DEPTH,1,0);
        const float none[4]{};context->ClearRenderTargetView(ruleRtv_.Get(),none);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(SUCCEEDED(context->Map(constants_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {
            const float tile[4]{1/kCell,1/kDepthRange,staging_[slot_].baseZ,0};std::memcpy(mapped.pData,tile,sizeof(tile));context->Unmap(constants_.Get(),0);
        }
        started_=true;
    }
    auto share=[&] {
        if(shareSlice_<0||shared_||next_<shareAt_||!sharedTexture_)return;
        context->CopySubresourceRegion(sharedTexture_.Get(),D3D11CalcSubresource(0,static_cast<UINT>(shareSlice_),1),0,0,0,target_.Get(),0,nullptr);
        shared_=true;written_=shareSlice_;
    };
    share();
    auto end=std::min(meshes_.size(),next_+kDrawsPerStep);
    if(shareSlice_>=0&&!shared_)end=std::min(end,shareAt_);
    unsigned drawn=0;
    if(end>next_) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(rows_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return 0;
        auto* rows=static_cast<std::uint8_t*>(mapped.pData);
        for(std::size_t i=next_;i<end;++i) {
            auto* row=rows+(i-next_)*kRowBytes;std::memcpy(row,meshes_[i].rows.data(),48);
            const std::uint32_t rule=meshes_[i].rule,white=0xFFFFFFFFu;const float threshold=meshes_[i].threshold;
            std::memset(row+kRuleAt,0,kRowBytes-kRuleAt);
            std::memcpy(row+kRuleAt,&rule,4);std::memcpy(row+kWhiteAt,&white,4);std::memcpy(row+kThresholdAt,&threshold,4);
        }
        context->Unmap(rows_.Get(),0);
        ID3D11RenderTargetView* targets[2]{rtv_.Get(),ruleRtv_.Get()};context->OMSetRenderTargets(2,targets,dsv_.Get());
        const D3D11_VIEWPORT viewport{0,0,static_cast<float>(kSize),static_cast<float>(kSize),0,1};context->RSSetViewports(1,&viewport);
        context->RSSetState(raster_.Get());context->OMSetDepthStencilState(depthState_.Get(),0);
        const float factor[4]{};context->OMSetBlendState(blend_.Get(),factor,0xFFFFFFFF);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
        context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
        ID3D11Buffer* constants[1]{constants_.Get()};context->VSSetConstantBuffers(0,1,constants);
        ID3D11InputLayout* layout=nullptr;bool cutting=false,boundTexture=false;
        for(std::size_t i=next_;i<end;++i) {
            const auto& mesh=meshes_[i];
            if(!mesh.vertices||!mesh.indices||!mesh.indexCount||!mesh.stride)continue;
            const bool cut=mesh.cutout;
            auto* wanted=cut?(mesh.texture?CutoutLayout(mesh):nullptr):mesh.halfPositions?halfLayout_.Get():fullLayout_.Get();
            if(!wanted)continue;
            if(cut!=cutting) {
                context->VSSetShader(cut?cutoutVs_.Get():vs_.Get(),nullptr,0);context->PSSetShader(cut?cutoutPs_.Get():ps_.Get(),nullptr,0);
                if(cut) {ID3D11SamplerState* samplers[1]{sampler_.Get()};context->PSSetSamplers(0,1,samplers);}
                cutting=cut;
            }
            if(cut) {ID3D11ShaderResourceView* views[1]{mesh.texture.Get()};context->PSSetShaderResources(0,1,views);boundTexture=true;}
            if(wanted!=layout) {context->IASetInputLayout(wanted);layout=wanted;}
            ID3D11Buffer* buffers[2]{mesh.vertices.Get(),rows_.Get()};const UINT strides[2]{mesh.stride,kRowBytes};const UINT offsets[2]{mesh.positionOffset,0};
            context->IASetVertexBuffers(0,2,buffers,strides,offsets);
            context->IASetIndexBuffer(mesh.indices.Get(),DXGI_FORMAT_R16_UINT,0);
            context->DrawIndexedInstanced(mesh.indexCount,1,0,0,static_cast<UINT>(i-next_));
            ++drawn;
        }
        ID3D11Buffer* none[2]{};const UINT zero[2]{};context->IASetVertexBuffers(0,2,none,zero,zero);
        if(boundTexture) {ID3D11ShaderResourceView* noView[1]{};context->PSSetShaderResources(0,1,noView);}
    }
    next_=end;
    share();
    if(next_>=meshes_.size()) {
        context->CopyResource(staging_[slot_].texture.Get(),target_.Get());context->CopyResource(staging_[slot_].rules.Get(),ruleTarget_.Get());
        staging_[slot_].copied=true;staging_[slot_].copiedAt=collects_;meshes_.clear();next_=0;busy_=false;
    }
    return drawn;
}
void HeightCapture::Recycle(std::vector<float> storage) {
    if(storage.capacity()>=static_cast<std::size_t>(kSize)*kSize&&spare_.size()<kSpare)spare_.push_back(std::move(storage));
}
VertexLayout DecodeVertexDesc(std::uint64_t desc) {
    enum : unsigned {Vertex=1<<0,UV=1<<1,UV2=1<<2,Normal=1<<3,Tangent=1<<4,Colors=1<<5,Skinned=1<<6,LandData=1<<7,EyeData=1<<8,InstanceData=1<<9,FullPrecision=0x400};
    const auto flags=static_cast<unsigned>((desc>>44)&0xFFF);
    VertexLayout layout;layout.stride=static_cast<unsigned>(desc&0xF)*4;
    if(!(flags&Vertex)||(flags&(Skinned|InstanceData)))return layout;
    unsigned position=layout.stride;
    for(unsigned attribute=1;attribute<9;++attribute)
        if(flags&(1u<<attribute))position=std::min(position,static_cast<unsigned>((desc>>(4*attribute+4))&0xF)*4);
    if(position!=8&&position!=16)return layout;
    if((flags&FullPrecision)&&position!=16)return layout;
    layout.fullPrecision=position==16;
    if(flags&UV)layout.uvOffset=static_cast<unsigned>((desc>>8)&0xF)*4;
    if(flags&Colors)layout.colorOffset=static_cast<unsigned>((desc>>24)&0xF)*4;
    unsigned size=position;
    if(flags&UV)size+=4;
    if(flags&UV2)size+=4;
    if(flags&Normal) {size+=4;if(flags&Tangent)size+=4;}
    if(flags&Colors)size+=4;
    if(flags&LandData)size+=8;
    if(flags&EyeData)size+=4;
    layout.expected=size;layout.valid=layout.stride==size;
    return layout;
}
void HeightCapture::Collect(ID3D11DeviceContext* context,std::vector<CaptureResult>& out) {
    ++collects_;
    for(auto& s:staging_) {
        if(!s.reserved||!s.copied||collects_-s.copiedAt<kReadbackDelay)continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        const auto started=std::chrono::steady_clock::now();
        const auto hr=context->Map(s.texture.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
        worstMapMs_=std::max(worstMapMs_,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
        lastMap_=static_cast<long>(hr);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)continue;
        auto drop=[&](HRESULT why) {++failedMaps_;lastFailure_=static_cast<long>(why);s.reserved=s.copied=false;};
        if(FAILED(hr)) {drop(hr);continue;}
        // Both copies are read together or not at all: a rule map still being written leaves the slot for a later frame instead of making the game wait for the GPU,
        // and one that cannot be read drops the capture. Without its rules a cell would grow grass where they forbid it; it keeps what it had and is captured again.
        D3D11_MAPPED_SUBRESOURCE rules{};const auto rulesHr=context->Map(s.rules.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&rules);
        if(FAILED(rulesHr)) {
            context->Unmap(s.texture.Get(),0);lastMap_=static_cast<long>(rulesHr);
            if(rulesHr!=DXGI_ERROR_WAS_STILL_DRAWING)drop(rulesHr);
            continue;
        }
        const auto reading=std::chrono::steady_clock::now();
        constexpr std::size_t texels=static_cast<std::size_t>(kSize)*kSize;
        CaptureResult result{s.cellX,s.cellY,{}};
        if(!spare_.empty()) {result.tops=std::move(spare_.back());spare_.pop_back();}
        result.tops.resize(texels);
        for(unsigned row=0;row<kSize;++row)
            std::memcpy(result.tops.data()+static_cast<std::size_t>(row)*kSize,static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(row)*mapped.RowPitch,kSize*sizeof(float));
        context->Unmap(s.texture.Get(),0);
        const auto converting=std::chrono::steady_clock::now();
        worstReadMs_=std::max(worstReadMs_,std::chrono::duration<double,std::milli>(converting-reading).count());
        for(auto& v:result.tops)v=v<kCleared*0.5f?SceneTops::kEmpty:v;
        worstConvertMs_=std::max(worstConvertMs_,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-converting).count());
        result.rules.resize(texels);
        for(unsigned row=0;row<kSize;++row)
            std::memcpy(result.rules.data()+static_cast<std::size_t>(row)*kSize,static_cast<const std::uint8_t*>(rules.pData)+static_cast<std::size_t>(row)*rules.RowPitch,kSize);
        context->Unmap(s.rules.Get(),0);
        s.reserved=s.copied=false;out.push_back(std::move(result));
    }
}
}
