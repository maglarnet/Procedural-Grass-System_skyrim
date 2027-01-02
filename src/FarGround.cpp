// SPDX-License-Identifier: GPL-3.0-only
#include "FarGround.h"
#include "GrassPrograms.h"
#include "StateGuard.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>
namespace NMN::Grass {
namespace {
struct alignas(16) GroundConstants {float inverse[16],map[4],range[4],screen[4],grass[4],windA[4],windB[4],frontsA[4],frontsB[4],paint[4],port[4],tufts[4],tuftSize[4];};
static_assert(sizeof(GroundConstants)==256);
constexpr unsigned kMaxMixes=256;
constexpr unsigned kMixRows=kMaxMixes*(1+kMaxSpecies);
}
bool InvertMatrix(const float m[16],float out[16]) {
    double a[16],inv[16];for(int i=0;i<16;++i)a[i]=m[i];
    inv[0]=a[5]*a[10]*a[15]-a[5]*a[11]*a[14]-a[9]*a[6]*a[15]+a[9]*a[7]*a[14]+a[13]*a[6]*a[11]-a[13]*a[7]*a[10];
    inv[4]=-a[4]*a[10]*a[15]+a[4]*a[11]*a[14]+a[8]*a[6]*a[15]-a[8]*a[7]*a[14]-a[12]*a[6]*a[11]+a[12]*a[7]*a[10];
    inv[8]=a[4]*a[9]*a[15]-a[4]*a[11]*a[13]-a[8]*a[5]*a[15]+a[8]*a[7]*a[13]+a[12]*a[5]*a[11]-a[12]*a[7]*a[9];
    inv[12]=-a[4]*a[9]*a[14]+a[4]*a[10]*a[13]+a[8]*a[5]*a[14]-a[8]*a[6]*a[13]-a[12]*a[5]*a[10]+a[12]*a[6]*a[9];
    inv[1]=-a[1]*a[10]*a[15]+a[1]*a[11]*a[14]+a[9]*a[2]*a[15]-a[9]*a[3]*a[14]-a[13]*a[2]*a[11]+a[13]*a[3]*a[10];
    inv[5]=a[0]*a[10]*a[15]-a[0]*a[11]*a[14]-a[8]*a[2]*a[15]+a[8]*a[3]*a[14]+a[12]*a[2]*a[11]-a[12]*a[3]*a[10];
    inv[9]=-a[0]*a[9]*a[15]+a[0]*a[11]*a[13]+a[8]*a[1]*a[15]-a[8]*a[3]*a[13]-a[12]*a[1]*a[11]+a[12]*a[3]*a[9];
    inv[13]=a[0]*a[9]*a[14]-a[0]*a[10]*a[13]-a[8]*a[1]*a[14]+a[8]*a[2]*a[13]+a[12]*a[1]*a[10]-a[12]*a[2]*a[9];
    inv[2]=a[1]*a[6]*a[15]-a[1]*a[7]*a[14]-a[5]*a[2]*a[15]+a[5]*a[3]*a[14]+a[13]*a[2]*a[7]-a[13]*a[3]*a[6];
    inv[6]=-a[0]*a[6]*a[15]+a[0]*a[7]*a[14]+a[4]*a[2]*a[15]-a[4]*a[3]*a[14]-a[12]*a[2]*a[7]+a[12]*a[3]*a[6];
    inv[10]=a[0]*a[5]*a[15]-a[0]*a[7]*a[13]-a[4]*a[1]*a[15]+a[4]*a[3]*a[13]+a[12]*a[1]*a[7]-a[12]*a[3]*a[5];
    inv[14]=-a[0]*a[5]*a[14]+a[0]*a[6]*a[13]+a[4]*a[1]*a[14]-a[4]*a[2]*a[13]-a[12]*a[1]*a[6]+a[12]*a[2]*a[5];
    inv[3]=-a[1]*a[6]*a[11]+a[1]*a[7]*a[10]+a[5]*a[2]*a[11]-a[5]*a[3]*a[10]-a[9]*a[2]*a[7]+a[9]*a[3]*a[6];
    inv[7]=a[0]*a[6]*a[11]-a[0]*a[7]*a[10]-a[4]*a[2]*a[11]+a[4]*a[3]*a[10]+a[8]*a[2]*a[7]-a[8]*a[3]*a[6];
    inv[11]=-a[0]*a[5]*a[11]+a[0]*a[7]*a[9]+a[4]*a[1]*a[11]-a[4]*a[3]*a[9]-a[8]*a[1]*a[7]+a[8]*a[3]*a[5];
    inv[15]=a[0]*a[5]*a[10]-a[0]*a[6]*a[9]-a[4]*a[1]*a[10]+a[4]*a[2]*a[9]+a[8]*a[1]*a[6]-a[8]*a[2]*a[5];
    const double det=a[0]*inv[0]+a[1]*inv[4]+a[2]*inv[8]+a[3]*inv[12];
    if(!std::isfinite(det)||std::abs(det)<1e-30)return false;
    for(int i=0;i<16;++i)out[i]=static_cast<float>(inv[i]/det);
    return true;
}
bool FarGround::Create(ID3D11Device* device,std::string& error) {
    *this=FarGround{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN far ground: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=GroundMap::kSize;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R16G16_UNORM;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    for(int i=0;i<2;++i)if(failed(device->CreateTexture2D(&desc,nullptr,&maps_[i]),"grass map")||failed(device->CreateShaderResourceView(maps_[i].Get(),nullptr,&views_[i]),"grass map view"))return false;
    desc.Format=DXGI_FORMAT_R8_UINT;
    for(int i=0;i<2;++i)if(failed(device->CreateTexture2D(&desc,nullptr,&mixMaps_[i]),"mix map")||failed(device->CreateShaderResourceView(mixMaps_[i].Get(),nullptr,&mixViews_[i]),"mix map view"))return false;
    auto structured=[&](unsigned count,unsigned stride,const char* what,Microsoft::WRL::ComPtr<ID3D11Buffer>& buffer,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view) {
        D3D11_BUFFER_DESC b{};b.ByteWidth=count*stride;b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=stride;
        return !failed(device->CreateBuffer(&b,nullptr,&buffer),what)&&!failed(device->CreateShaderResourceView(buffer.Get(),nullptr,&view),what);
    };
    if(!structured(kMixRows,sizeof(MixRow),"mix rows",mixRows_,mixRowsView_)||!structured(kMaxSpecies,sizeof(GroundSpeciesPaint),"species paint",speciesRows_,speciesRowsView_))return false;
    auto* vs=programs->groundVertex.Get();auto* ps=programs->groundPixel.Get();
    if(failed(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&vs_),"vertex shader")||
       failed(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&ps_),"pixel shader"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    buffer.ByteWidth=sizeof(Constants);if(failed(device->CreateBuffer(&buffer,nullptr,&frame_),"frame constants"))return false;
    buffer.ByteWidth=sizeof(GroundConstants);if(failed(device->CreateBuffer(&buffer,nullptr,&ground_),"ground constants"))return false;
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;
    if(failed(device->CreateSamplerState(&sampler,&sampler_),"sampler"))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(failed(device->CreateRasterizerState(&raster,&raster_),"rasterizer state"))return false;
    D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=FALSE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;depth.DepthFunc=D3D11_COMPARISON_ALWAYS;
    if(failed(device->CreateDepthStencilState(&depth,&depthState_),"depth state"))return false;
    D3D11_BLEND_DESC blend{};auto& target=blend.RenderTarget[0];
    target.BlendEnable=TRUE;target.SrcBlend=D3D11_BLEND_SRC_ALPHA;target.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOp=D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha=D3D11_BLEND_ZERO;target.DestBlendAlpha=D3D11_BLEND_ONE;target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
    if(failed(device->CreateBlendState(&blend,&blend_),"blend state"))return false;
    auto* tuftVs=programs->tuftVertex.Get();auto* tuftPs=programs->tuftPixel.Get();auto* tuftCs=programs->tuftPlace.Get();
    if(failed(device->CreateComputeShader(tuftCs->GetBufferPointer(),tuftCs->GetBufferSize(),nullptr,&tuftCs_),"tuft compute shader")||
       failed(device->CreateVertexShader(tuftVs->GetBufferPointer(),tuftVs->GetBufferSize(),nullptr,&tuftVs_),"tuft vertex shader")||
       failed(device->CreatePixelShader(tuftPs->GetBufferPointer(),tuftPs->GetBufferSize(),nullptr,&tuftPs_),"tuft pixel shader"))return false;
    buffer.ByteWidth=16;if(failed(device->CreateBuffer(&buffer,nullptr,&batch_),"tuft batch"))return false;
    {
        D3D11_BUFFER_DESC b{};b.ByteWidth=kMostTiles*8;b.Usage=D3D11_USAGE_DYNAMIC;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=8;
        if(failed(device->CreateBuffer(&b,nullptr,&tiles_),"tuft tiles")||failed(device->CreateShaderResourceView(tiles_.Get(),nullptr,&tilesView_),"tuft tiles view"))return false;
    }
    depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=D3D11_COMPARISON_LESS;
    if(failed(device->CreateDepthStencilState(&depth,&tuftDepthState_),"tuft depth state"))return false;
    groundTimer_.Create(device,"NMN_Grass.FarGround");tuftTimer_.Create(device,"NMN_Grass.FarTufts");
    created_=true;return true;
}
bool FarGround::DrawTufts(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11ShaderResourceView* depth,const D3D11_TEXTURE2D_DESC& target,const View& view,const float m[16],std::string& error) {
    tuftTiles_=tuftsDrawn_=0;
    if(tufts_<=0||tuftEnd_<=kTuftStart)return true;
    Microsoft::WRL::ComPtr<ID3D11Device> device;context->GetDevice(&device);
    if(!tuftDepth_||depthWidth_!=target.Width||depthHeight_!=target.Height) {
        tuftDepth_.Reset();depthWidth_=target.Width;depthHeight_=target.Height;
        D3D11_TEXTURE2D_DESC d{};d.Width=target.Width;d.Height=target.Height;d.MipLevels=d.ArraySize=1;d.SampleDesc.Count=1;d.Format=DXGI_FORMAT_D16_UNORM;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        if(FAILED(device->CreateTexture2D(&d,nullptr,&texture))||FAILED(device->CreateDepthStencilView(texture.Get(),nullptr,&tuftDepth_))) {error="NMN far tufts: their depth target failed";return false;}
    }
    if(!tuftDepth_)return true;
    const float ex=view.position.x,ey=view.position.y,ez=view.position.z;
    auto inView=[&](float x,float y) {
        unsigned outside=15;
        for(int corner=0;corner<8;++corner) {
            const float p[4]{x+(corner&1?kTile:0)-view.adjust.x,y+(corner&2?kTile:0)-view.adjust.y,(corner&4?ez+25000:ez-25000)-view.adjust.z,1};
            float q[4]{};for(int col=0;col<4;++col)for(int row=0;row<4;++row)q[col]+=p[row]*m[row*4+col];
            unsigned out=0;out|=q[0]<-q[3]?1u:0u;out|=q[0]>q[3]?2u:0u;out|=q[1]<-q[3]?4u:0u;out|=q[1]>q[3]?8u:0u;outside&=out;
        }
        return outside==0;
    };
    constexpr unsigned kShares=8;std::vector<std::array<float,2>> batches[kShares];
    auto smooth=[](float lo,float hi,float x){const float t=std::clamp((x-lo)/(hi-lo),0.0f,1.0f);return t*t*(3-2*t);};
    const int reach=static_cast<int>(std::ceil(tuftEnd_/kTile))+1,cx=static_cast<int>(std::floor(ex/kTile)),cy=static_cast<int>(std::floor(ey/kTile));
    for(int j=-reach;j<=reach;++j)for(int i=-reach;i<=reach;++i) {
        const float x=(cx+i)*kTile,y=(cy+j)*kTile;
        const float nx=std::max({x-ex,ex-x-kTile,0.0f}),ny=std::max({y-ey,ey-y-kTile,0.0f}),nearest=std::sqrt(nx*nx+ny*ny);
        const float fx=std::max(std::abs(x-ex),std::abs(x+kTile-ex)),fy=std::max(std::abs(y-ey),std::abs(y+kTile-ey));
        const float furthest=std::sqrt(fx*fx+fy*fy);
        if(nearest>=tuftEnd_||furthest<=kTuftStart||!inView(x,y))continue;
        const float thin=24000/std::max(nearest,24000.0f);
        const float share=thin*thin*smooth(kTuftStart,kTuftFull,furthest)*(1-smooth(kTuftStart+(tuftEnd_-kTuftStart)*0.7f,tuftEnd_,nearest));
        batches[std::min(kShares-1,static_cast<unsigned>(share*kShares))].push_back({x,y});
    }
    std::vector<std::array<float,2>> list;for(const auto& b:batches)list.insert(list.end(),b.begin(),b.end());
    if(list.empty())return true;
    if(list.size()>kMostTiles)list.resize(kMostTiles);
    auto put=[&](ID3D11Buffer* buffer,const void* data,std::size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN far tufts: Map failed";return false;}
        std::memcpy(mapped.pData,data,bytes);context->Unmap(buffer,0);return true;
    };
    if(!put(tiles_.Get(),list.data(),list.size()*8))return false;
    struct Batch {unsigned tile{},each{},row{},rows{};};std::vector<Batch> draws;
    unsigned starts[kShares]{},counts[kShares]{},first=0,rows=0;
    for(unsigned b=0;b<kShares;++b) {starts[b]=first;counts[b]=std::min<unsigned>(static_cast<unsigned>(batches[b].size()),static_cast<unsigned>(list.size())-first);first+=counts[b];}
    for(unsigned b=kShares;b-->0;) {
        if(!counts[b])continue;
        const unsigned each=std::clamp(static_cast<unsigned>(std::ceil(kTuftsPerTile*tufts_*(b+1)/kShares)),1u,kMostPerTile);
        const unsigned tiles=std::min(counts[b],(kMostTufts-rows)/each);if(!tiles)break;
        draws.push_back({starts[b],each,rows,tiles*each});rows+=tiles*each;tuftTiles_+=tiles;
    }
    if(!tuftRows_||tuftCapacity_<rows) {
        tuftRows_.Reset();tuftRowsView_.Reset();tuftRowsWrite_.Reset();
        tuftCapacity_=std::min(kMostTufts,std::max(65536u,rows+rows/4));
        D3D11_BUFFER_DESC b{};b.ByteWidth=tuftCapacity_*64;b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=64;
        if(FAILED(device->CreateBuffer(&b,nullptr,&tuftRows_))||FAILED(device->CreateShaderResourceView(tuftRows_.Get(),nullptr,&tuftRowsView_))||FAILED(device->CreateUnorderedAccessView(tuftRows_.Get(),nullptr,&tuftRowsWrite_))) {error="NMN far tufts: their rows failed";return false;}
    }
    ID3D11Buffer* buffers[3]{frame_.Get(),ground_.Get(),batch_.Get()};
    ID3D11ShaderResourceView* placed[7]{depth,views_[current_].Get(),mixViews_[current_].Get(),mixRowsView_.Get(),speciesRowsView_.Get(),nullptr,tilesView_.Get()};
    context->CSSetShader(tuftCs_.Get(),nullptr,0);context->CSSetShaderResources(0,7,placed);
    context->CSSetUnorderedAccessViews(0,1,tuftRowsWrite_.GetAddressOf(),nullptr);
    for(const auto& d:draws) {
        if(!put(batch_.Get(),&d,sizeof(d)))return false;
        context->CSSetConstantBuffers(0,3,buffers);context->Dispatch((d.rows+63)/64,1,1);
    }
    ID3D11UnorderedAccessView* noWrite[1]{};context->CSSetUnorderedAccessViews(0,1,noWrite,nullptr);
    ID3D11ShaderResourceView* noRead[7]{};context->CSSetShaderResources(0,7,noRead);
    context->ClearDepthStencilView(tuftDepth_.Get(),D3D11_CLEAR_DEPTH,1,0);
    context->OMSetRenderTargets(1,&color,tuftDepth_.Get());context->OMSetDepthStencilState(tuftDepthState_.Get(),0);
    context->VSSetShader(tuftVs_.Get(),nullptr,0);context->PSSetShader(tuftPs_.Get(),nullptr,0);
    context->VSSetConstantBuffers(0,3,buffers);context->VSSetShaderResources(5,1,tuftRowsView_.GetAddressOf());
    context->DrawInstanced(9,rows,0,0);tuftsDrawn_=rows;
    ID3D11ShaderResourceView* none[1]{};context->VSSetShaderResources(5,1,none);
    return true;
}
void FarGround::SetPaint(std::shared_ptr<const MixTable> mixes,std::span<const GroundSpeciesPaint> species,float patchUnits) {
    if(mixes!=mixes_) {
        mixes_=std::move(mixes);mixData_.clear();mixesChanged_=true;
        const auto count=mixes_?std::min<std::size_t>(mixes_->size(),kMaxMixes):0;
        mixData_.resize(count);
        for(std::size_t m=0;m<count;++m) {
            const auto& mix=(*mixes_)[m];const auto first=static_cast<std::uint32_t>(mixData_.size());float sum=0;
            for(unsigned s=0;s<mix.top;++s)if(mix.weight[s]>0) {sum+=mix.weight[s];mixData_.push_back({s,std::bit_cast<std::uint32_t>(sum)});}
            if(mixData_.size()==first)mixData_.push_back({0,std::bit_cast<std::uint32_t>(1.0f)});
            mixData_[m]={first,static_cast<std::uint32_t>(mixData_.size())-first};
        }
    }
    species_.assign(species.begin(),species.begin()+std::min<std::size_t>(species.size(),kMaxSpecies));
    patchUnits_=std::max(patchUnits,1.0f);
}
void FarGround::Stage(GroundMap&& map) {
    if(!created_||map.texels.size()!=static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize)return;
    pending_=std::move(map);pendingRows_=0;staging_=true;upload_={};
}
void FarGround::Continue(ID3D11DeviceContext* context,bool& swapped) {
    swapped=false;if(!staging_)return;
    const auto started=std::chrono::steady_clock::now();
    constexpr unsigned rowBytes=GroundMap::kSize*4;
    const unsigned rows=std::max(1u,static_cast<unsigned>(kBytesPerFrame/rowBytes));
    const unsigned end=std::min(GroundMap::kSize,pendingRows_+rows);
    const D3D11_BOX box{0,pendingRows_,0,GroundMap::kSize,end,1};
    context->UpdateSubresource(maps_[1-current_].Get(),0,&box,pending_.texels.data()+static_cast<std::size_t>(pendingRows_)*GroundMap::kSize,rowBytes,0);
    if(!pending_.mixes.empty())context->UpdateSubresource(mixMaps_[1-current_].Get(),0,&box,pending_.mixes.data()+static_cast<std::size_t>(pendingRows_)*GroundMap::kSize,GroundMap::kSize,0);
    pendingRows_=end;
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    ++upload_.frames;upload_.totalMs+=ms;upload_.worstMs=std::max(upload_.worstMs,ms);
    if(pendingRows_<GroundMap::kSize)return;
    current_=1-current_;originX_=pending_.originX;originY_=pending_.originY;hasMap_=true;hasMixes_=!pending_.mixes.empty();
    pending_={};staging_=false;upload_.completed=true;swapped=true;
}
bool FarGround::Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11ShaderResourceView* depth,const View& view,const Constants& constants,int mode,bool reversed,std::string& error,const D3D11_VIEWPORT* port) {
    if(!created_||!hasMap_||!color||!depth||mode<1)return true;
    D3D11_SHADER_RESOURCE_VIEW_DESC depthView{};depth->GetDesc(&depthView);
    if(depthView.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D)return true;
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;color->GetResource(&resource);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;if(FAILED(resource.As(&texture)))return true;
    D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
    GroundConstants g{};
    float viewProjection[16];
    for(int r=0;r<4;++r)for(int c=0;c<4;++c) {
        float sum=0;for(int k=0;k<4;++k)sum+=view.view[r*4+k]*view.projection[k*4+c];
        viewProjection[r*4+c]=sum;
    }
    if(!InvertMatrix(viewProjection,g.inverse))return true;
    g.map[0]=static_cast<float>(originX_)*4096;g.map[1]=static_cast<float>(originY_)*4096;g.map[2]=1/GroundMap::kTexel;g.map[3]=static_cast<float>(GroundMap::kSize);
    g.range[0]=kStart;g.range[1]=kFull;g.range[2]=kTolerance;g.range[3]=kTolerancePerUnit;
    const D3D11_VIEWPORT viewport=port&&port->Width>=1&&port->Height>=1?*port:D3D11_VIEWPORT{0,0,static_cast<float>(desc.Width),static_cast<float>(desc.Height),0,1};
    g.screen[0]=1.0f/viewport.Width;g.screen[1]=1.0f/viewport.Height;g.screen[2]=reversed?0.0f:1.0f;g.screen[3]=static_cast<float>(mode);
    g.port[0]=viewport.TopLeftX;g.port[1]=viewport.TopLeftY;g.port[2]=bump_;
    g.tufts[0]=kTuftStart;g.tufts[1]=kTuftFull;g.tufts[2]=kTuftStart+(tuftEnd_-kTuftStart)*0.7f;g.tufts[3]=tuftEnd_;
    g.tuftSize[0]=tufts_;g.tuftSize[1]=2/(viewport.Width*std::max(std::abs(view.projection[0]),1e-6f));
    g.grass[0]=kWeightLow;g.grass[1]=kWeightFull;g.grass[2]=breakup_;
    for(int i=0;i<4;++i) {g.windA[i]=windA_[i];g.windB[i]=windB_[i];g.frontsA[i]=frontsA_[i];g.frontsB[i]=frontsB_[i];}
    if(mixesChanged_&&!mixData_.empty()) {
        const D3D11_BOX box{0,0,0,static_cast<UINT>(mixData_.size()*sizeof(MixRow)),1,1};
        context->UpdateSubresource(mixRows_.Get(),0,&box,mixData_.data(),0,0);
    }
    mixesChanged_=false;
    if(!species_.empty()&&(species_.size()!=uploadedSpecies_.size()||std::memcmp(species_.data(),uploadedSpecies_.data(),species_.size()*sizeof(GroundSpeciesPaint))!=0)) {
        const D3D11_BOX box{0,0,0,static_cast<UINT>(species_.size()*sizeof(GroundSpeciesPaint)),1,1};
        context->UpdateSubresource(speciesRows_.Get(),0,&box,species_.data(),0,0);uploadedSpecies_=species_;
    }
    g.paint[0]=1.0f/patchUnits_;g.paint[1]=hasMixes_&&!mixData_.empty()?1.0f:0.0f;g.paint[2]=static_cast<float>(uploadedSpecies_.size());
    StateGuard restore(context);
    auto upload=[&](ID3D11Buffer* buffer,const void* data,std::size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN far ground: Map constants failed";return false;}
        std::memcpy(mapped.pData,data,bytes);context->Unmap(buffer,0);return true;
    };
    if(!upload(frame_.Get(),&constants,sizeof(constants))||!upload(ground_.Get(),&g,sizeof(g)))return false;
    context->OMSetRenderTargets(1,&color,nullptr);
    context->RSSetViewports(1,&viewport);
    context->RSSetState(raster_.Get());context->OMSetDepthStencilState(depthState_.Get(),0);
    const float factor[4]{};context->OMSetBlendState(blend_.Get(),factor,0xFFFFFFFF);
    context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    ID3D11Buffer* buffers[2]{frame_.Get(),ground_.Get()};context->PSSetConstantBuffers(0,2,buffers);
    ID3D11ShaderResourceView* views[5]{depth,views_[current_].Get(),mixViews_[current_].Get(),mixRowsView_.Get(),speciesRowsView_.Get()};context->PSSetShaderResources(0,5,views);
    ID3D11SamplerState* samplers[1]{sampler_.Get()};context->PSSetSamplers(0,1,samplers);
    groundTimer_.Begin(context);context->Draw(3,0);groundTimer_.End(context);
    if(mode==1&&!tuftsFailed_) {
        tuftTimer_.Begin(context);
        if(!DrawTufts(context,color,depth,desc,view,viewProjection,tuftError_))tuftsFailed_=true;
        tuftTimer_.End(context);
    }
    ID3D11ShaderResourceView* none[5]{};context->PSSetShaderResources(0,5,none);
    return true;
}
}
