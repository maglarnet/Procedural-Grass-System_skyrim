// SPDX-License-Identifier: GPL-3.0-only
#include "GrassPipeline.h"
#include "GrassPrograms.h"
#include "StateGuard.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace NMN::Grass {
using Microsoft::WRL::ComPtr;
#ifdef NMN_TEST_OUTPUT
void DrawIndirect(ID3D11DeviceContext* context,ID3D11Buffer* args,UINT offset);
#else
static void DrawIndirect(ID3D11DeviceContext* context,ID3D11Buffer* args,UINT offset) {
    context->DrawInstancedIndirect(args,offset);
}
#endif
namespace {
void Name(ID3D11DeviceChild* object,const char* name) { if(object) object->SetPrivateData(WKPDID_D3DDebugObjectName,static_cast<UINT>(std::strlen(name)),name); }
bool Check(HRESULT hr,const char* step,std::string& error) {
    if(SUCCEEDED(hr)) return true;
    error=std::string(step)+" failed (HRESULT "+std::to_string(static_cast<unsigned>(hr))+")";return false;
}
}
bool Pipeline::Create(ID3D11Device* device,unsigned capacity,std::string& error) {
    *this=Pipeline{};
    if(!device || capacity==0 || capacity>1048576 || device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0) {error="NMN: invalid device, feature level, or capacity";return false;}
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    const auto& vertex=programs->vertex;const auto& pixel=programs->pixel;
    if(!Check(device->CreateVertexShader(vertex->GetBufferPointer(),vertex->GetBufferSize(),nullptr,&vs_),"CreateVertexShader",error)||
       !Check(device->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps_),"CreatePixelShader",error)) return false;
    {
        const auto& surface=programs->pixelSurface;
        if(!Check(device->CreatePixelShader(surface->GetBufferPointer(),surface->GetBufferSize(),nullptr,&psSurface_),"Create surface PS",error))return false;
        std::uint32_t flat[16];std::fill_n(flat,16,0xFF808080u);
        D3D11_TEXTURE2D_DESC texture{};texture.Width=texture.Height=4;texture.MipLevels=texture.ArraySize=1;texture.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.SampleDesc.Count=1;texture.Usage=D3D11_USAGE_IMMUTABLE;texture.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA initial{flat,16,0};
        if(!Check(device->CreateTexture2D(&texture,&initial,&flatSurface_),"Create flat surface",error)||!Check(device->CreateShaderResourceView(flatSurface_.Get(),nullptr,&flatSurfaceSrv_),"Create flat surface SRV",error))return false;
        D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_ANISOTROPIC;sampler.MaxAnisotropy=4;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if(!Check(device->CreateSamplerState(&sampler,&surfaceSampler_),"Create surface sampler",error))return false;
        Name(psSurface_.Get(),"NMN_Grass.SurfacePS");Name(flatSurface_.Get(),"NMN_Grass.FlatSurface");Name(surfaceSampler_.Get(),"NMN_Grass.SurfaceSampler");
    }
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(Constants);desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!Check(device->CreateBuffer(&desc,nullptr,&constants_),"Create constants",error)) return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(!Check(device->CreateRasterizerState(&raster,&raster_),"Create raster",error)) return false;
    D3D11_BLEND_DESC blend{};blend.IndependentBlendEnable=TRUE;blend.RenderTarget[0].RenderTargetWriteMask=7;blend.RenderTarget[1].RenderTargetWriteMask=3;
    if(!Check(device->CreateBlendState(&blend,&blend_),"Create blend",error)) return false;
    auto farBlend=blend;
    auto& farTarget=farBlend.RenderTarget[0];
    farTarget.BlendEnable=TRUE;
    farTarget.SrcBlend=D3D11_BLEND_SRC_ALPHA;farTarget.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;farTarget.BlendOp=D3D11_BLEND_OP_ADD;
    farTarget.SrcBlendAlpha=D3D11_BLEND_ONE;farTarget.DestBlendAlpha=D3D11_BLEND_ZERO;farTarget.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    farBlend.RenderTarget[1].RenderTargetWriteMask=0;
    if(!Check(device->CreateBlendState(&farBlend,&farBlend_),"Create far blend",error)) return false;
    for(unsigned r=0;r<2;++r) {
        D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=r?D3D11_COMPARISON_GREATER_EQUAL:D3D11_COMPARISON_LESS_EQUAL;
        if(!Check(device->CreateDepthStencilState(&depth,&depth_[r]),"Create depth",error)) return false;
        Name(depth_[r].Get(),r?"NMN_Grass.DepthReversed":"NMN_Grass.DepthForward");
    }
    {
        D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;depth.DepthFunc=D3D11_COMPARISON_EQUAL;
        if(!Check(device->CreateDepthStencilState(&depth,&depthEqual_),"Create equal depth",error))return false;
        Name(depthEqual_.Get(),"NMN_Grass.DepthEqual");
    }
    Name(vs_.Get(),"NMN_Grass.VS");Name(ps_.Get(),"NMN_Grass.PS");Name(instances_.Get(),"NMN_Grass.Instances");Name(srv_.Get(),"NMN_Grass.InstancesSRV");
    Name(constants_.Get(),"NMN_Grass.FrameCB");Name(raster_.Get(),"NMN_Grass.Raster");Name(blend_.Get(),"NMN_Grass.Blend");Name(farBlend_.Get(),"NMN_Grass.FarBlend");
    const auto& plantVertex=programs->plantVertex;const auto& plantPixel=programs->plantPixel;
    if(!Check(device->CreateVertexShader(plantVertex->GetBufferPointer(),plantVertex->GetBufferSize(),nullptr,&plantVs_),"Create plant VS",error)||
       !Check(device->CreatePixelShader(plantPixel->GetBufferPointer(),plantPixel->GetBufferSize(),nullptr,&plantPs_),"Create plant PS",error))return false;
    {
        const auto& bare=programs->plantPixelDepth;const auto& cut=programs->plantPixelDepthTextured;
        if(!Check(device->CreatePixelShader(bare->GetBufferPointer(),bare->GetBufferSize(),nullptr,&plantPsDepth_),"Create plant depth PS",error)||
           !Check(device->CreatePixelShader(cut->GetBufferPointer(),cut->GetBufferSize(),nullptr,&plantPsDepthTextured_),"Create textured plant depth PS",error))return false;
        Name(plantPsDepth_.Get(),"NMN_Grass.PlantDepthPS");Name(plantPsDepthTextured_.Get(),"NMN_Grass.PlantDepthTexturedPS");
        const auto& textured=programs->plantPixelTextured;
        if(!Check(device->CreatePixelShader(textured->GetBufferPointer(),textured->GetBufferSize(),nullptr,&plantPsTextured_),"Create textured plant PS",error))return false;
        D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_ANISOTROPIC;sampler.MaxAnisotropy=8;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if(!Check(device->CreateSamplerState(&sampler,&plantSampler_),"Create plant texture sampler",error))return false;
        Name(plantPsTextured_.Get(),"NMN_Grass.PlantTexturedPS");Name(plantSampler_.Get(),"NMN_Grass.PlantTextureSampler");
    }
    D3D11_BUFFER_DESC draw{};draw.ByteWidth=32;draw.Usage=D3D11_USAGE_DYNAMIC;draw.BindFlags=D3D11_BIND_CONSTANT_BUFFER;draw.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!Check(device->CreateBuffer(&draw,nullptr,&plantDraw_),"Create plant draw constants",error))return false;
    {
        D3D11_BUFFER_DESC shadow{};shadow.ByteWidth=256;shadow.Usage=D3D11_USAGE_DYNAMIC;shadow.BindFlags=D3D11_BIND_CONSTANT_BUFFER;shadow.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(!Check(device->CreateBuffer(&shadow,nullptr,&plantShadowCb_),"Create plant shadow constants",error))return false;
        D3D11_SAMPLER_DESC compare{};compare.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        compare.AddressU=compare.AddressV=compare.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;compare.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;compare.MaxLOD=D3D11_FLOAT32_MAX;
        if(!Check(device->CreateSamplerState(&compare,&plantShadowCompare_),"Create plant shadow sampler",error))return false;
        Name(plantShadowCb_.Get(),"NMN_Grass.PlantShadowCB");Name(plantShadowCompare_.Get(),"NMN_Grass.PlantShadowCompare");
    }
    Name(plantVs_.Get(),"NMN_Grass.PlantVS");Name(plantPs_.Get(),"NMN_Grass.PlantPS");Name(plantDraw_.Get(),"NMN_Grass.PlantDrawCB");
    D3D11_BUFFER_DESC species{};species.ByteWidth=sizeof(speciesRows_);species.Usage=D3D11_USAGE_DEFAULT;species.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    species.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;species.StructureByteStride=sizeof(SpeciesRow);
    if(!Check(device->CreateBuffer(&species,nullptr,&species_),"Create species",error)||!Check(device->CreateShaderResourceView(species_.Get(),nullptr,&speciesSrv_),"Create species SRV",error))return false;
    Name(species_.Get(),"NMN_Grass.Species");Name(speciesSrv_.Get(),"NMN_Grass.Species SRV");
    capacity_=capacity;telemetry_.Create(device);meshTelemetry_.Create(device,false);return true;
}
bool Pipeline::CreateCasterResources(ID3D11Device* device,std::string& error) {
    D3D11_BUFFER_DESC args{};args.ByteWidth=16;args.Usage=D3D11_USAGE_DEFAULT;args.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    args.MiscFlags=D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS|D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    if(!Check(device->CreateBuffer(&args,nullptr,&casterArgs_),"Create caster arguments",error))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;raster.SlopeScaledDepthBias=1.0f;
    if(!Check(device->CreateRasterizerState(&raster,&casterRaster_),"Create caster raster",error))return false;
    for(auto& t:casterTimers_) {
        D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0},stamp{D3D11_QUERY_TIMESTAMP,0};
        if(FAILED(device->CreateQuery(&disjoint,&t.disjoint))||FAILED(device->CreateQuery(&stamp,&t.begin))||FAILED(device->CreateQuery(&stamp,&t.end)))t={};
    }
    Name(casterArgs_.Get(),"NMN_Grass.CasterArgs");Name(casterRaster_.Get(),"NMN_Grass.CasterRaster");
    return true;
}
bool Pipeline::DrawShadowCasters(ID3D11DeviceContext* context,ID3D11DepthStencilView* depth,const D3D11_VIEWPORT& viewport,const float worldToMap[16],std::string& error) {
    if(!context||!depth||!vs_||!lastNearValid_||!selection_.Arguments()||!selection_.Blades())return true;
    if(!casterArgs_) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);
        if(!CreateCasterResources(device.Get(),error))return false;
    }
    for(auto& t:casterTimers_) {
        if(!t.pending)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};UINT64 begin{},end{};
        if(context->GetData(t.disjoint.Get(),&clock,sizeof(clock),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||context->GetData(t.begin.Get(),&begin,sizeof(begin),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
        t.pending=false;
        if(!clock.Disjoint&&clock.Frequency&&end>=begin) {const double ms=static_cast<double>(end-begin)*1000.0/static_cast<double>(clock.Frequency);casterTiming_.ms+=ms;++casterTiming_.samples;casterTiming_.worst=std::max(casterTiming_.worst,ms);}
    }
    StateGuard restore(context);
    context->SetPredication(nullptr,FALSE);
    const D3D11_BOX all{0,0,0,16,1,1};context->CopySubresourceRegion(casterArgs_.Get(),0,0,0,0,selection_.Arguments(),0,&all);
    const UINT vertices=18;const D3D11_BOX first{0,0,0,4,1,1};context->UpdateSubresource(casterArgs_.Get(),0,&first,&vertices,0,0);
    auto constants=lastNear_;
    double m[16];for(int i=0;i<16;++i)m[i]=worldToMap[i];
    for(int k=0;k<4;++k)m[12+k]+=constants.adjust[0]*m[k]+constants.adjust[1]*m[4+k]+constants.adjust[2]*m[8+k];
    float clip[16];
    for(int r=0;r<4;++r) {
        const double u=m[r*4],v=m[r*4+1],d=m[r*4+2],w=m[r*4+3];
        clip[r*4]=static_cast<float>(2*u-w);clip[r*4+1]=static_cast<float>(w-2*v);clip[r*4+2]=static_cast<float>(d);clip[r*4+3]=static_cast<float>(w);
    }
    const float identity[16]{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    std::memcpy(constants.view,identity,64);std::memcpy(constants.projection,clip,64);
    constants.lod=0;constants.debugLod=0;constants.motion[0]=0;constants.motion[1]=0;constants.motion[3]=1;
    {
        const double perUnit=std::sqrt(m[0]*m[0]+m[4]*m[4]+m[8]*m[8]);
        constants.surface[3]=perUnit>1e-9&&viewport.Width>0?static_cast<float>(1.2/(perUnit*viewport.Width)):0.0f;
    }
    if(!BindConstants(context,constants,error))return false;
    context->OMSetRenderTargets(0,nullptr,depth);
    context->OMSetDepthStencilState(depth_[0].Get(),0);
    const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
    context->RSSetState(casterRaster_.Get());context->RSSetViewports(1,&viewport);
    context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(nullptr,nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    auto* cb=constants_.Get();context->VSSetConstantBuffers(0,1,&cb);
    ID3D11ShaderResourceView* srvs[]{selection_.Blades(),selection_.StatisticsSRV(),speciesSrv_.Get()};context->VSSetShaderResources(0,3,srvs);
    auto& timer=casterTimers_[nextCasterTimer_];const bool timed=timer.disjoint&&!timer.pending;
    if(timed) {context->Begin(timer.disjoint.Get());context->End(timer.begin.Get());}
    context->DrawInstancedIndirect(casterArgs_.Get(),0);
    if(timed) {context->End(timer.end.Get());context->End(timer.disjoint.Get());timer.pending=true;nextCasterTimer_=(nextCasterTimer_+1)%4;}
    ID3D11ShaderResourceView* none[3]{};context->VSSetShaderResources(0,3,none);
    ++casterTiming_.draws;
    return true;
}
void SkyShape(Constants& c,float strength) {
    const float k=std::clamp(strength,0.0f,2.0f);
    const float x=c.lightDirection[0],y=c.lightDirection[1],across=std::sqrt(x*x+y*y);
    const auto luminance=[](const float* rgb){return 0.2126f*rgb[0]+0.7152f*rgb[1]+0.0722f*rgb[2];};
    const float sun=std::max(luminance(c.sunlight),0.0f),sky=std::max(luminance(c.ambient),0.0f);
    const float side=across>1e-3f?0.15f*k*sun/(sun+sky+1e-4f)/across:0.0f;
    c.sky[0]=x*side;c.sky[1]=y*side;c.sky[2]=0.2f*k;c.sky[3]=1-0.2f*k;
    c.canopy[1]=0.25f*k;
    AmbientFromSky(c);
}
void AmbientFromSky(Constants& c) {
    for(unsigned channel=0;channel<3;++channel)for(unsigned i=0;i<4;++i)c.ambientLight[channel][i]=c.ambient[channel]*c.sky[i];
}
SpeciesRow MakeSpeciesRow(const Constants& c,const Limits& l) {
    SpeciesRow row;
    row.dims[0]=l.heightMin;row.dims[1]=l.heightMax;row.dims[2]=l.widthMin;row.dims[3]=l.widthMax;
    row.style[0]=l.clumpCoherence;row.style[1]=c.shape[0];row.style[2]=c.variation[0];row.style[3]=c.variation[1];
    std::copy_n(c.form,4,row.form);
    row.appearance[0]=c.appearance[0];row.appearance[1]=c.appearance[2];row.appearance[2]=c.appearance[3];row.appearance[3]=c.surface[0];
    row.extra[0]=c.surface[1];row.extra[1]=c.stiffness[0];
    std::copy_n(c.head,4,row.head);std::copy_n(c.headGreen,4,row.headGreen);std::copy_n(c.headDry,4,row.headDry);
    std::copy_n(c.rootGreen,4,row.rootGreen);std::copy_n(c.tipGreen,4,row.tipGreen);std::copy_n(c.rootDry,4,row.rootDry);std::copy_n(c.tipDry,4,row.tipDry);
    return row;
}
bool Pipeline::UpdatePlants(ID3D11DeviceContext* context,std::string& error) {
    if(plants_==uploadedPlants_)return true;
    uploadedPlants_=plants_;plantVertices_.Reset();plantTable_.Reset();plantVerticesSrv_.Reset();plantTableSrv_.Reset();
    selection_.SetPlants(nullptr,0);
    if(!plants_||plants_->Empty()||plants_->vertices.empty())return true;
    ComPtr<ID3D11Device> device;context->GetDevice(&device);
    auto structured=[&](const void* data,std::size_t count,std::size_t stride,const char* name,ComPtr<ID3D11Buffer>& buffer,ComPtr<ID3D11ShaderResourceView>& view) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(count*stride);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=static_cast<UINT>(stride);
        const D3D11_SUBRESOURCE_DATA initial{data,0,0};
        if(!Check(device->CreateBuffer(&desc,&initial,&buffer),name,error)||!Check(device->CreateShaderResourceView(buffer.Get(),nullptr,&view),name,error))return false;
        Name(buffer.Get(),name);return true;
    };
    const auto plants=std::min<std::size_t>(plants_->rows.size(),kMaxSpecies);
    if(!structured(plants_->vertices.data(),plants_->vertices.size(),sizeof(PlantVertex),"NMN_Grass.PlantVertices",plantVertices_,plantVerticesSrv_)||
       !structured(plants_->rows.data(),plants,sizeof(PlantRow),"NMN_Grass.PlantTable",plantTable_,plantTableSrv_))return false;
    selection_.SetPlants(plantTableSrv_.Get(),static_cast<unsigned>(plants));
    return true;
}
bool Pipeline::DrawPlants(ID3D11DeviceContext* context,const View& view,const Constants& input,bool depthOnly,std::string& error) {
    if(!selection_.PlantsOn()||!uploadedPlants_||!plantVerticesSrv_)return true;
    auto constants=input;constants.lod=0;
    if(depthOnly)constants.motion[1]=0;
    constants.lodDistances[0]=limits_.nearEnd;constants.lodDistances[1]=limits_.middleEnd;constants.lodDistances[2]=limits_.farEnd;
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    if(!BindConstants(context,constants,error))return false;
    const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
    auto* bare=depthOnly?plantPsDepth_.Get():plantPs_.Get();auto* cut=depthOnly?plantPsDepthTextured_.Get():plantPsTextured_.Get();
    context->VSSetShader(plantVs_.Get(),nullptr,0);context->PSSetShader(bare,nullptr,0);
    ID3D11ShaderResourceView* srvs[]{plantVerticesSrv_.Get(),selection_.PlantInstances(),selection_.PlantOffsets(),plantTableSrv_.Get()};
    context->VSSetShaderResources(0,4,srvs);
    auto* cb=plantDraw_.Get();context->VSSetConstantBuffers(1,1,&cb);context->PSSetConstantBuffers(1,1,&cb);
    const auto& rows=uploadedPlants_->rows;
    {auto* sampler=plantSampler_.Get();context->PSSetSamplers(1,1,&sampler);}
    bool texturedBound=false;
    std::array<bool,kMaxSpecies> grown{};
    for(unsigned s=0;s<kMaxSpecies;++s)if(const auto p=static_cast<unsigned>(speciesRows_[s].extra[2]+0.5f);p>0&&p<=kMaxSpecies&&selection_.Grows(s))grown[p-1]=true;
    const unsigned firstLevel=limits_.minDrawRange<limits_.nearEnd?0u:limits_.minDrawRange<limits_.middleEnd?1u:2u;
    plantDraws_=0;
    for(std::size_t p=0;p<rows.size()&&p<kMaxSpecies;++p) {
        if(!grown[p])continue;
        const bool textured=p<uploadedPlants_->plants.size()&&uploadedPlants_->plants[p].Textured();
        ID3D11ShaderResourceView* texture=textured&&p<plantTextures_.size()?plantTextures_[p]:nullptr;
        if(textured&&!texture)continue;
        if(textured!=texturedBound||textured) {
            context->PSSetShader(textured?cut:bare,nullptr,0);
            context->PSSetShaderResources(5,1,&texture);texturedBound=textured;
        }
        float alpha=textured?uploadedPlants_->plants[p].alpha:0.0f;std::uint32_t alphaBits;std::memcpy(&alphaBits,&alpha,4);
        const float isTextured=textured?1.0f:0.0f;std::uint32_t texturedBits;std::memcpy(&texturedBits,&isTextured,4);
        const auto variants=std::min<unsigned>(static_cast<unsigned>(rows[p].shape[2]+0.5f),kMaxPlantVariants);
        for(unsigned v=0;v<variants;++v)for(unsigned l=firstLevel;l<3;++l) {
            const unsigned k=v*3+l,count=rows[p].ranges[k*2+1];if(!count)continue;
            const std::uint32_t draw[8]{static_cast<std::uint32_t>(p*Selection::kPlantBinsPerPlant+k),rows[p].ranges[k*2],static_cast<std::uint32_t>(p),l,alphaBits,texturedBits,0,0};
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(context->Map(plantDraw_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN: Map plant draw constants failed";return false;}
            std::memcpy(mapped.pData,draw,sizeof(draw));context->Unmap(plantDraw_.Get(),0);
            DrawIndirect(context,selection_.PlantArguments(),(draw[0])*16);++plantDraws_;
        }
    }
    ID3D11ShaderResourceView* none[4]{};context->VSSetShaderResources(0,4,none);context->PSSetShaderResources(5,1,none);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    return true;
}
bool Pipeline::UpdateSpecies(ID3D11DeviceContext* context,const Constants& constants,const Limits& limits,std::string& error) {
    if(!species_) {error="NMN: species table unavailable";return false;}
    speciesRows_[0]=MakeSpeciesRow(constants,limits);
    for(std::size_t s=extraSpecies_+1;s<kMaxSpecies;++s)speciesRows_[s]=speciesRows_[0];
    if(!speciesUploaded_||std::memcmp(speciesRows_.data(),uploadedSpecies_.data(),sizeof(speciesRows_))!=0) {
        context->UpdateSubresource(species_.Get(),0,nullptr,speciesRows_.data(),0,0);
        uploadedSpecies_=speciesRows_;speciesUploaded_=true;
    }
    float tallest=0,widest=0;
    for(const auto& row:speciesRows_) {tallest=std::max(tallest,row.dims[1]);widest=std::max(widest,row.dims[3]);}
    selection_.SetSpecies(speciesSrv_.Get(),tallest,widest);
    return true;
}
bool Pipeline::CreateReferenceBuffer(ID3D11Device* device,std::string& error) {
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=capacity_*sizeof(Blade);desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(Blade);
    if(!Check(device->CreateBuffer(&desc,nullptr,&instances_),"Create reference instances",error)||!Check(device->CreateShaderResourceView(instances_.Get(),nullptr,&srv_),"Create reference SRV",error))return false;
    Name(instances_.Get(),"NMN_Grass.ReferenceBlades");Name(srv_.Get(),"NMN_Grass.ReferenceBlades SRV");
    const unsigned zeros[8]{};D3D11_SUBRESOURCE_DATA initial{zeros,0,0};
    desc={};desc.ByteWidth=sizeof(zeros);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    if(!Check(device->CreateBuffer(&desc,&initial,&referenceStats_),"Create reference draw offsets",error))return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_TYPELESS;view.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;view.BufferEx.NumElements=8;view.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;
    if(!Check(device->CreateShaderResourceView(referenceStats_.Get(),&view,&referenceStatsSRV_),"Create reference draw offsets SRV",error))return false;
    Name(referenceStats_.Get(),"NMN_Grass.ReferenceStats");Name(referenceStatsSRV_.Get(),"NMN_Grass.ReferenceStats SRV");return true;
}
void Pipeline::Bind(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,bool reversed) {
    context->SetPredication(nullptr,FALSE);
    ID3D11RenderTargetView* targets[2]{color,motion_};
    if(!color)context->OMSetRenderTargets(0,nullptr,depth);
    else context->OMSetRenderTargets(motion_?2:1,targets,depth);
    context->OMSetDepthStencilState(depth_[reversed?1:0].Get(),0);
    const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
    context->RSSetState(raster_.Get());context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    auto* cb=constants_.Get();context->VSSetConstantBuffers(0,1,&cb);context->PSSetConstantBuffers(0,1,&cb);
}
void Pipeline::BindSurface(ID3D11DeviceContext* context) {
    ID3D11ShaderResourceView* atlas=surface_?surface_:flatSurfaceSrv_.Get();context->PSSetShaderResources(4,1,&atlas);
    auto* sampler=surfaceSampler_.Get();context->PSSetSamplers(0,1,&sampler);
}
void Pipeline::UnbindSurface(ID3D11DeviceContext* context) {ID3D11ShaderResourceView* none=nullptr;context->PSSetShaderResources(4,1,&none);}
void Pipeline::BindPlantShadow(ID3D11DeviceContext* context,bool on) {
    struct Block {float proj[kShadowCascades][16];float texel[4],light[4],extra[4],pad[4];};
    static_assert(sizeof(Block)==256);
    Block block{};
    const bool shadows=on&&plantShadowMap_&&plantShadow_.light[3]>0.5f&&plantShadow_.texel[3]>0;
    if(shadows) {
        std::memcpy(block.proj,plantShadow_.proj,sizeof(block.proj));std::copy_n(plantShadow_.texel,4,block.texel);std::copy_n(plantShadow_.light,4,block.light);
        block.extra[0]=plantShadow_.reach;std::copy_n(plantShadow_.ends,kShadowCascades,block.extra+1);
    }
    ID3D11Buffer* cb=nullptr;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(plantShadowCb_&&SUCCEEDED(context->Map(plantShadowCb_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {
        std::memcpy(mapped.pData,&block,sizeof(block));context->Unmap(plantShadowCb_.Get(),0);cb=plantShadowCb_.Get();
    }
    context->PSSetConstantBuffers(2,1,&cb);
    auto* sampler=plantShadowCompare_.Get();context->PSSetSamplers(2,1,&sampler);
    ID3D11ShaderResourceView* map=shadows&&cb?plantShadowMap_.Get():nullptr;context->PSSetShaderResources(6,1,&map);
}
void Pipeline::UnbindPlantShadow(ID3D11DeviceContext* context) {ID3D11ShaderResourceView* none=nullptr;context->PSSetShaderResources(6,1,&none);}
bool Pipeline::BindConstants(ID3D11DeviceContext* context,const Constants& constants,std::string& error) {
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(!Check(context->Map(constants_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Map grass constants",error))return false;
    std::memcpy(mapped.pData,&constants,sizeof(constants));context->Unmap(constants_.Get(),0);return true;
}
bool Pipeline::Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,const Frame& frame,const Constants& input,bool reversed,std::string& error) {
    if(!context||!color||!depth||!vs_) {error="NMN: pipeline or draw targets unavailable";return false;}
    for(const auto& batch:frame.lod) if(batch.size()>capacity_) {error="NMN: instance capacity exceeded";return false;}
    if(!instances_) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);
        if(!CreateReferenceBuffer(device.Get(),error))return false;
    }
    ID3D11Buffer* stream[4]{};context->SOGetTargets(4,stream);bool hasStream=false;
    for(auto* p:stream) if(p) {hasStream=true;p->Release();}
    if(hasStream) {error="NMN: stream output is active";return false;}
    StateGuard restore(context);
    if(!UpdateSpecies(context,input,limits_,error))return false;
    Bind(context,color,depth,reversed);BindSurface(context);
    {auto* species=speciesSrv_.Get();context->VSSetShaderResources(2,1,&species);context->PSSetShaderResources(2,1,&species);}
    for(unsigned lod=0;lod<4;++lod) {
        const auto& batch=frame.lod[lod];if(batch.empty())continue;
        context->PSSetShader(lod<2&&input.detail[0]>0?psSurface_.Get():ps_.Get(),nullptr,0);
        ID3D11ShaderResourceView* nullSrv=nullptr;context->VSSetShaderResources(0,1,&nullSrv);
        D3D11_BOX box{0,0,0,static_cast<UINT>(batch.size()*sizeof(Blade)),1,1};
        context->UpdateSubresource(instances_.Get(),0,&box,batch.data(),0,0);
        auto constants=input;constants.lod=static_cast<float>(lod);if(!BindConstants(context,constants,error))return false;
        if(lod==3&&input.wind[3]>0) {const float factors[4]{};context->OMSetBlendState(farBlend_.Get(),factors,~0u);}
        ID3D11ShaderResourceView* srvs[]{srv_.Get(),referenceStatsSRV_.Get()};context->VSSetShaderResources(0,2,srvs);
        context->DrawInstanced((lod==0?6:lod==3?2:3)*6,static_cast<UINT>(batch.size()),0,0);
    }
    ID3D11ShaderResourceView* nullSrv=nullptr;context->VSSetShaderResources(0,1,&nullSrv);UnbindSurface(context);
    return true;
}
bool Pipeline::Ready(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,const Limits& limits,std::string& error) {
    if(!context||!color||!depth||!vs_||limits.maxBlades!=capacity_) {error="NMN: generated grass pipeline, targets, or capacity invalid";return false;}
    ID3D11Buffer* stream[4]{};context->SOGetTargets(4,stream);bool hasStream=false;
    for(auto* p:stream)if(p) {hasStream=true;p->Release();}
    if(hasStream) {error="NMN: stream output is active";return false;}
    if(!selectionReady_) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);
        if(!selection_.Create(device.Get(),limits,error))return false;
        selectionReady_=true;limits_=limits;
    }
    return true;
}
bool Pipeline::DrawSelected(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
    const View& view,const Constants& input,bool reversed,std::string& error,const D3D11_VIEWPORT* viewport,bool secondEye) {
    if(!context||!color||!depth||!selectionReady_)return true;
    if(selection_.RootCount()==0)return true;
    return RunAndDraw(context,color,depth,view,input,reversed,error,DrawPass::ColourOnly,viewport,secondEye);
}
bool Pipeline::DrawGenerated(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
    const World& world,const View& view,const Constants& input,bool reversed,std::string& error,DrawPass pass,const D3D11_VIEWPORT* viewport) {
    if(!Ready(context,color,depth,world.Configuration(),error))return false;
    if(uploadedWorld_!=&world||uploadedRevision_!=world.Revision()) {
        bool full=uploadedWorld_!=&world||uploadedTopology_!=world.Topology();
        if(!full) {
            const auto changes=world.RootUpdatesSince(uploadedRevision_);
            const auto tiles=world.TileUpdatesSince(uploadedRevision_);
            full=!changes.has_value()||!tiles.has_value();
            if(!full) {
                if(!selection_.UpdatePlacement(context,*changes,*tiles,world.RootSlots(),world.TileSlots(),error))return false;
                rootPatches_+=changes->size();tilePatches_+=tiles->size();
            }
        }
        if(full) {const auto snapshot=world.Capture();if(!selection_.Upload(context,snapshot,error))return false;++uploads_;}
        uploadedWorld_=&world;uploadedTopology_=world.Topology();uploadedRevision_=world.Revision();
    }
    return RunAndDraw(context,color,depth,view,input,reversed,error,pass,viewport);
}
bool Pipeline::DrawAgain(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
    const View& view,const Constants& input,bool reversed,std::string& error,DrawPass pass,const D3D11_VIEWPORT* viewport) {
    if(!context||!depth||!selectionReady_||selection_.RootCount()==0)return true;
    return RunAndDraw(context,color,depth,view,input,reversed,error,pass,viewport,true);
}
void Pipeline::StagePlacement(const Limits& limits,Snapshot&& snapshot,bool validated) {stagedLimits_=limits;pending_=std::move(snapshot);hasPending_=true;pendingValidated_=validated;}
void Pipeline::ClearPlacement() {pending_={};hasPending_=false;selection_.Clear();staging_={};}
bool Pipeline::DrawStaged(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
    const View& view,const Constants& input,bool reversed,std::string& error,DrawPass pass,const D3D11_VIEWPORT* viewport) {
    if(!Ready(context,color,depth,stagedLimits_,error))return false;
    if(hasPending_) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);
        staging_={};staging_.bytes=pending_.roots.size()*sizeof(GpuRoot)+pending_.tiles.size()*sizeof(GpuTile);
        if(!selection_.Stage(device.Get(),std::move(pending_),pendingValidated_,error))return false;
        pending_={};hasPending_=false;
    }
    if(selection_.Staging()) {
        const auto started=std::chrono::steady_clock::now();bool swapped=false;
        if(!selection_.ContinueStage(context,kStageBytesPerFrame,swapped,error))return false;
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        ++staging_.frames;staging_.totalMs+=ms;staging_.worstMs=std::max(staging_.worstMs,ms);
        if(swapped) {staging_.completed=true;++uploads_;}
    }
    if(selection_.RootCount()==0)return true;
    return RunAndDraw(context,color,depth,view,input,reversed,error,pass,viewport);
}
bool Pipeline::RunAndDraw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,
    const View& view,const Constants& input,bool reversed,std::string& error,DrawPass pass,const D3D11_VIEWPORT* viewport,bool again) {
    const bool select=pass!=DrawPass::ColourOnly&&!again;
    if(select) {
        earlyDepth_[0].tiers=earlyDepth_[1].tiers=0;
        telemetry_.Poll(context);
    }
    StateGuard restore(context);
    context->SetPredication(nullptr,FALSE);
    if(viewport)context->RSSetViewports(1,viewport);
    if(select) {
        telemetry_.Begin(context);
        if(!UpdateSpecies(context,input,limits_,error)||!UpdatePlants(context,error)) {telemetry_.SelectionDone(context);telemetry_.End(context,selection_.Statistics());return false;}
        if(!selection_.Run(context,view,error)) {telemetry_.SelectionDone(context);telemetry_.End(context,selection_.Statistics());return false;}
        telemetry_.SelectionDone(context);
    }
    const bool depthOnly=pass==DrawPass::DepthOnly;
    const unsigned tiers=depthOnly?EarlyTiers(limits_,depthTiers_):4;
    auto constants=input;
    constants.lodDistances[0]=limits_.nearEnd;constants.lodDistances[1]=limits_.middleEnd;constants.lodDistances[2]=limits_.farEnd;
    constants.shape[2]=limits_.fourthStart;
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    auto& early=earlyDepth_[again?1:0];
    unsigned equal=0;
    if(pass!=DrawPass::Full) {
        D3D11_VIEWPORT port{};UINT count=1;
        if(viewport)port=*viewport;else context->RSGetViewports(&count,&port);
        if(depthOnly) {
            early={0,depth,port,reversed,constants};
            constants.motion[1]=0;
        } else {
            const unsigned written=std::exchange(early.tiers,0u);
            if(written&&early.target==depth&&early.reversed==reversed&&std::memcmp(&early.viewport,&port,sizeof(port))==0&&
               std::memcmp(&early.constants,&constants,sizeof(constants))==0)equal=written;
        }
    }
    Bind(context,depthOnly?nullptr:color,depth,reversed);BindSurface(context);
    if(depthOnly)context->PSSetShader(nullptr,nullptr,0);
    ID3D11ShaderResourceView* srvs[]{selection_.Blades(),selection_.StatisticsSRV(),speciesSrv_.Get()};context->VSSetShaderResources(0,3,srvs);
    context->PSSetShaderResources(2,1,&srvs[2]);
    bool success=true;
    // Use the same vertex shader in both passes so the depth agrees down to the last bit.
    if(equal)context->OMSetDepthStencilState(depthEqual_.Get(),0);
    for(unsigned lod=0;lod<tiers;++lod) {
        if(equal&&lod==equal)context->OMSetDepthStencilState(depth_[reversed?1:0].Get(),0);
        constants.lod=static_cast<float>(lod);
        if(!BindConstants(context,constants,error)){success=false;break;}
        if(lod==0) {lastNear_=constants;lastNearValid_=true;}
        if(lod==3&&input.wind[3]>0) {const float factors[4]{};context->OMSetBlendState(farBlend_.Get(),factors,~0u);}
        if(!depthOnly)context->PSSetShader(lod<2&&input.detail[0]>0?psSurface_.Get():ps_.Get(),nullptr,0);
        DrawIndirect(context,selection_.Arguments(),lod*16);
    }
    ID3D11ShaderResourceView* nullSrvs[3]{};context->VSSetShaderResources(0,3,nullSrvs);context->PSSetShaderResources(2,1,nullSrvs);
    BindPlantShadow(context,!depthOnly);
    if(success&&tiers&&!DrawPlants(context,view,input,depthOnly,error))success=false;
    if(success&&!meshFailed_&&meshWorld_&&meshFrame_&&!meshFrame_->rows.empty()) {
        const bool timed=select&&meshReady_;std::string meshError;
        if(select) {
            meshTelemetry_.Poll(context);if(timed)meshTelemetry_.Begin(context);
            meshSelected_=false;
            if(!RunMeshPlants(context,view,meshError))meshFailed_=true;
            if(timed)meshTelemetry_.SelectionDone(context);
        }
        if(tiers&&!meshFailed_&&meshSelected_) {
            const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
            if(!meshPlants_.Draw(context,*meshFrame_,meshSelection_.MeshArguments(),meshSelection_.MeshInstances(),meshError))meshFailed_=true;
        }
        if(timed)meshTelemetry_.End(context,meshSelection_.Statistics());
        if(meshFailed_) {meshError_=meshError.empty()?std::string("NMN mesh plants: unknown failure"):meshError;meshSelected_=false;}
    }
    UnbindPlantShadow(context);
    UnbindSurface(context);
    if(success&&depthOnly)early.tiers=tiers;
    if(select)telemetry_.End(context,selection_.Statistics());
    return success;
}
bool Pipeline::RunMeshPlants(ID3D11DeviceContext* context,const View& view,std::string& error) {
    ComPtr<ID3D11Device> device;context->GetDevice(&device);
    if(!meshReady_) {
        if(!meshSelection_.Create(device.Get(),meshWorld_->Configuration(),error,SelectionKind::MeshPlants))return false;
        meshReady_=true;meshUploadedWorld_=nullptr;
    }
    const auto& rows=meshFrame_->rows;
    bool write=false;
    if(!meshTypes_||meshRows_.size()!=rows.size()) {
        meshTypes_.Reset();meshTypesSrv_.Reset();meshRows_.clear();
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(rows.size()*sizeof(MeshTypeRow));desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(MeshTypeRow);
        if(!Check(device->CreateBuffer(&desc,nullptr,&meshTypes_),"Create mesh plant types",error)||
           !Check(device->CreateShaderResourceView(meshTypes_.Get(),nullptr,&meshTypesSrv_),"Create mesh plant types SRV",error)) {meshTypes_.Reset();meshTypesSrv_.Reset();return false;}
        Name(meshTypes_.Get(),"NMN_Grass.MeshTypes");write=true;
    }
    if(write||meshRows_!=rows) {context->UpdateSubresource(meshTypes_.Get(),0,nullptr,rows.data(),0,0);meshRows_=rows;}
    meshSelection_.SetMeshTypes(meshTypesSrv_.Get(),static_cast<unsigned>(rows.size()),meshFrame_->range);
    if(meshUploadedWorld_!=meshWorld_||meshRevision_!=meshWorld_->Revision()) {
        bool full=meshUploadedWorld_!=meshWorld_||meshTopology_!=meshWorld_->Topology();
        if(!full) {
            const auto changes=meshWorld_->RootUpdatesSince(meshRevision_);
            const auto tiles=meshWorld_->TileUpdatesSince(meshRevision_);
            full=!changes.has_value()||!tiles.has_value();
            if(!full&&!meshSelection_.UpdatePlacement(context,*changes,*tiles,meshWorld_->RootSlots(),meshWorld_->TileSlots(),error))return false;
        }
        if(full&&!meshSelection_.Upload(context,meshWorld_->Capture(),error))return false;
        meshUploadedWorld_=meshWorld_;meshTopology_=meshWorld_->Topology();meshRevision_=meshWorld_->Revision();
    }
    if(meshSelection_.RootCount()==0)return true;
    if(!meshSelection_.Run(context,view,error))return false;
    meshSelected_=true;return true;
}
}
