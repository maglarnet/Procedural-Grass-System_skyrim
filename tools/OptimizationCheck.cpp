// SPDX-License-Identifier: GPL-3.0-only
#include "ContextSpy.h"
#include "GameFog.h"
#include "GrassLook.h"
#include "GrassPipeline.h"
#include "HeightCapture.h"
#include "Ini.h"
#include "SeenTextures.h"
#include "ShadowCopy.h"
#include <d3d11_1.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {Require(SUCCEEDED(hr),"optimization test HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
struct Gpu {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    explicit Gpu(D3D_DRIVER_TYPE driver) {HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));}
};
std::vector<std::uint8_t> Bytes(const Gpu& gpu,ID3D11Buffer* source,std::size_t count) {
    std::vector<std::uint8_t> out(count);if(!count)return out;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(count);desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;HR(gpu.device->CreateBuffer(&desc,nullptr,&staging));
    const D3D11_BOX box{0,0,0,desc.ByteWidth,1,1};gpu.context->CopySubresourceRegion(staging.Get(),0,0,0,0,source,0,&box);
    D3D11_MAPPED_SUBRESOURCE mapped{};HR(gpu.context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
    std::memcpy(out.data(),mapped.pData,count);gpu.context->Unmap(staging.Get(),0);return out;
}
template<class T> std::vector<T> Read(const Gpu& gpu,ID3D11Buffer* source,std::size_t count) {
    const auto bytes=Bytes(gpu,source,count*sizeof(T));std::vector<T> out(count);if(count)std::memcpy(out.data(),bytes.data(),bytes.size());return out;
}
void CheckDrawKeys() {
    const Ini base("[NMN_GrassSystem]\nNMN_Spacing=40\n");const auto before=base.Fingerprint(kLightKeys);
    for(const char* key:{"NMN_DrawStage","NMN_DepthPassTiers","NMN_ColourBeforeEffects","NMN_MotionVectors","NMN_GrassShadows","NMN_Shadows","NMN_ShadowStrength",
        "NMN_UseSkyLighting","NMN_UseSkyFog","NMN_DebugLOD","NMN_BladeRound","NMN_RainWetness","NMN_WetDryHours","NMN_WetnessTest"}) {
        Require(std::ranges::find(kLightKeys,key)!=kLightKeys.end(),std::string(key)+" is listed as a draw-only key");
        Require(Ini("[NMN_GrassSystem]\nNMN_Spacing=40\n"+std::string(key)+"=0\n").Fingerprint(kLightKeys)==before,std::string(key)+" leaves the far pool and the terrain as they are");
    }
    Require(Ini("[NMN_GrassSystem]\nNMN_Spacing=41\n").Fingerprint(kLightKeys)!=before,"a key that moves grass still rebuilds");
    auto sorted=std::vector<std::string_view>(kLightKeys.begin(),kLightKeys.end());std::ranges::sort(sorted);
    Require(std::ranges::adjacent_find(sorted)==sorted.end()&&!sorted.front().empty(),"no draw-only key is listed twice or left empty");
    std::cout<<"Draw-only keys: the draw stage, motion and shadow settings reload without a rebuild: PASS\n";
}
void CheckShadowCopyPlan() {
    using enum ShadowCopy;
    const std::uint32_t plain[]{0,1,2},swapped[]{1,0,2},one[]{0};
    auto plan=[](bool casters,bool readers,std::uint32_t views,std::span<const std::uint32_t> slices) {return PlanShadowCopy({.casters=casters,.otherReaders=readers,.viewSlices=views},slices);};
    Require(plan(false,false,4,plain)==None&&plan(false,true,3,plain)==None,"with no grass shadows nothing is copied, whoever reads");
    Require(plan(true,false,4,plain)==First,"with them only the cascade they are drawn into is");
    Require(plan(true,true,4,plain)==All,"plants and tree cards read every cascade from one map, so all are");
    Require(plan(false,false,4,swapped)==All&&plan(true,false,4,swapped)==All&&plan(false,false,2,plain)==All&&plan(false,false,4,{})==All,"a view the shader cannot read by cascade is copied as before");
    Require(plan(true,false,4,one)==All&&plan(false,false,1,one)==None,"one cascade is the whole map");
    std::cout<<"Shadow map copies: none without grass shadows, one of three with them: PASS\n";
}
void CheckSeenTextures() {
    SeenTextures seen;std::map<std::string,SeenTexture> plain;
    std::vector<std::string> paths{"Textures\\Landscape\\Roads\\Road01.dds","landscape/roads/road01.DDS","textures\\architecture\\whiterun\\wrwood01.dds","data\\textures\\clutter\\common\\rug.dds"};
    unsigned added=0;
    for(int round=0;round<50;++round)for(const auto& path:paths)for(const bool under:{false,true}) {
        const auto [texture,first]=seen.Take(path.c_str(),under);added+=first;
        const auto [it,fresh]=plain.try_emplace(NormalizeTexturePath(path)+(under?" (under Seasons of Skyrim's snow)":""));
        Require(first==fresh&&texture==&seen.All().at(it->first),"a texture is found under its normalized path, as by looking it up each time");
    }
    Require(seen.All().size()==plain.size()&&added==plain.size()&&seen.Hits()==50*paths.size()*2-paths.size()*2,"each path is normalized once ("+std::to_string(seen.Hits())+" found by address)");
    std::string buffer="textures\\a.dds";const char* address=buffer.c_str();
    const auto* first=seen.Take(address,false).first;buffer[9]='b';Require(buffer.c_str()==address,"the address stays");
    const auto* second=seen.Take(address,false).first;
    Require(first!=second&&second==&seen.All().at(NormalizeTexturePath("textures\\b.dds")),"another path at the same address is another texture");
    seen.Clear();Require(seen.All().empty()&&seen.Take(address,false).second,"cleared, every path is new again");
    std::cout<<"Scene textures: found by address, checked by text, "<<plain.size()<<" normalized of "<<50*paths.size()*2<<" asked: PASS\n";
}
Limits TierLimits() {
    Limits limits;limits.nearEnd=420;limits.middleEnd=640;limits.fourthStart=900;limits.farEnd=1500;limits.maxBlades=32768;limits.heightMin=40;limits.heightMax=60;return limits;
}
std::vector<Root> Field() {
    std::vector<Root> roots;
    for(unsigned i=0;i<900;++i)roots.push_back(Root{{static_cast<float>(i%30)*22-320+static_cast<float>(i%7),static_cast<float>(i/30)*40-20+static_cast<float>(i%5)*3,0},i*7919u+1});
    return roots;
}
View FieldView(bool reversed=false) {
    View view;view.position={0,-320,45};view.cull=true;view.view={1,0,0,0, 0,0,1,0, 0,1,0,0, 0,-45,320,1};
    const float n=1,f=4000;view.projection={1.2f,0,0,0, 0,1.8f,0,0, 0,0,reversed?n/(n-f):f/(f-n),1, 0,0,reversed?-n*f/(n-f):-n*f/(f-n),0};return view;
}
struct Target {
    static constexpr unsigned kWidth=384,kHeight=256;
    const Gpu& gpu;
    ComPtr<ID3D11Texture2D> colour,motion,depth;ComPtr<ID3D11RenderTargetView> colourView,motionView;ComPtr<ID3D11DepthStencilView> depthView;
    explicit Target(const Gpu& g,DXGI_FORMAT depthFormat=DXGI_FORMAT_D32_FLOAT):gpu(g) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=kWidth;desc.Height=kHeight;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;HR(g.device->CreateTexture2D(&desc,nullptr,&colour));HR(g.device->CreateRenderTargetView(colour.Get(),nullptr,&colourView));
        desc.Format=DXGI_FORMAT_R16G16_FLOAT;HR(g.device->CreateTexture2D(&desc,nullptr,&motion));HR(g.device->CreateRenderTargetView(motion.Get(),nullptr,&motionView));
        desc.Format=depthFormat;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;HR(g.device->CreateTexture2D(&desc,nullptr,&depth));HR(g.device->CreateDepthStencilView(depth.Get(),nullptr,&depthView));
    }
    void Clear(bool reversed=false) const {
        const float ground[4]{0.2f,0.25f,0.1f,0.5f},still[4]{};gpu.context->ClearRenderTargetView(colourView.Get(),ground);gpu.context->ClearRenderTargetView(motionView.Get(),still);
        gpu.context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,reversed?0.0f:1.0f,0);
        const D3D11_VIEWPORT port{0,0,static_cast<float>(kWidth),static_cast<float>(kHeight),0,1};gpu.context->RSSetViewports(1,&port);
    }
    std::vector<std::uint8_t> Texels(ID3D11Texture2D* texture,unsigned size) const {
        D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> back;HR(gpu.device->CreateTexture2D(&desc,nullptr,&back));gpu.context->CopyResource(back.Get(),texture);
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(gpu.context->Map(back.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(kWidth)*kHeight*size);
        for(unsigned y=0;y<kHeight;++y)std::memcpy(out.data()+static_cast<std::size_t>(y)*kWidth*size,static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(y)*mapped.RowPitch,static_cast<std::size_t>(kWidth)*size);
        gpu.context->Unmap(back.Get(),0);return out;
    }
    struct Picture {std::vector<std::uint8_t> colour,motion,depth;bool operator==(const Picture&) const=default;};
    Picture Take() const {return {Texels(colour.Get(),8),Texels(motion.Get(),4),Texels(depth.Get(),4)};}
};
unsigned Differing(const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b,unsigned size) {
    unsigned n=0;for(std::size_t i=0;i+size<=a.size();i+=size)n+=std::memcmp(a.data()+i,b.data()+i,size)!=0;return n;
}
Constants FieldConstants(const View& view,bool motion) {
    Constants c{};std::memcpy(c.view,view.view.data(),64);std::memcpy(c.projection,view.projection.data(),64);c.time=3.7f;c.prevAdjust[3]=3.68f;
    auto product=[&](float (&out)[16],float shift) {
        for(int i=0;i<4;++i)for(int j=0;j<4;++j) {float s=0;for(int k=0;k<4;++k)s+=(view.view[static_cast<std::size_t>(i*4+k)]+(i==3&&k==0?shift:0))*view.projection[static_cast<std::size_t>(k*4+j)];out[i*4+j]=s;}
    };
    product(c.viewProjNow,0);product(c.viewProjPrev,2.5f);c.motion[1]=motion?1.0f:0.0f;c.motion[2]=0.25f;return c;
}
void CheckQuietEvents(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);std::string error;const auto limits=TierLimits();World world(limits);world.Reset(1);world.Insert(1,Field(),{});
    Selection selection;Require(selection.Create(gpu.device.Get(),limits,error),error);Require(selection.Upload(gpu.context.Get(),world.Capture(),error),error);
    auto count=[&](bool wanted) {
        selection.WantEvents(wanted);Require(selection.Run(gpu.context.Get(),FieldView(),error),error); // makes the buffers
        ContextSpy spy(gpu.context.Get());Require(selection.Run(gpu.context.Get(),FieldView(),error),error);return spy.counts;
    };
    const auto off=count(false);Require(!selection.EventsOn()&&!selection.EventBuffer(),"with no reader the events have no buffers at all");
    const auto on=count(true);Require(selection.EventsOn()&&on.clears==off.clears+1,"a reader costs one more clear a frame ("+std::to_string(off.clears)+" to "+std::to_string(on.clears)+")");
    Require(off.maps==1&&off.copies==0&&off.waitingReads==0,"with no reader nothing is read back");
    std::cout<<"Grass events: no buffers, clears or readbacks until another plugin asks: PASS\n";
}
void CheckShadowRest(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);std::string error;const auto limits=TierLimits();const auto view=FieldView();World world(limits);world.Reset(1);world.Insert(1,Field(),{});
    constexpr unsigned kSide=64,kCascades=3;
    auto map=[&](unsigned salt,unsigned cascades,bool target,ComPtr<ID3D11Texture2D>* out=nullptr) {
        std::vector<std::vector<float>> texels(cascades,std::vector<float>(kSide*kSide));std::vector<D3D11_SUBRESOURCE_DATA> initial;
        for(unsigned c=0;c<cascades;++c) {
            for(unsigned i=0;i<kSide*kSide;++i)texels[c][i]=((i/5+i/kSide/3+c+salt)%3)?0.9f:0.1f;
            initial.push_back({texels[c].data(),kSide*4,0});
        }
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSide;desc.MipLevels=1;desc.ArraySize=cascades;desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|(target?D3D11_BIND_DEPTH_STENCIL:0);
        ComPtr<ID3D11Texture2D> texture;HR(gpu.device->CreateTexture2D(&desc,initial.data(),&texture));if(out)*out=texture;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;srv.Texture2DArray.MipLevels=1;srv.Texture2DArray.ArraySize=cascades;
        ComPtr<ID3D11ShaderResourceView> made;HR(gpu.device->CreateShaderResourceView(texture.Get(),&srv,&made));return made;
    };
    ComPtr<ID3D11Texture2D> gameTexture;
    const auto game=map(0,kCascades,true,&gameTexture),first=map(0,1,false),drawnOver=map(1,kCascades,false);
    ShadowFrame frame;const float ends[3]{500,900,1600},scales[3]{1.0f/900,1.0f/1700,1.0f/3200};
    for(unsigned c=0;c<kCascades;++c) {const float m[16]{scales[c],0,0,0, 0,scales[c],0,0, 0,0,-1.0f/2000,0, 0.5f,0.2f,0.5f,1};std::copy_n(m,16,frame.proj[c]);frame.texel[c]=1/(scales[c]*kSide);frame.ends[c]=ends[c];}
    frame.texel[3]=0.8f;frame.light[2]=1;frame.light[3]=3;frame.reach=1700;
    const Target target(gpu);const auto constants=FieldConstants(view,false);
    auto draw=[&](ID3D11ShaderResourceView* map1,ID3D11ShaderResourceView* rest,ID3D11DepthStencilView* bound=nullptr) {
        Pipeline pipeline;Require(pipeline.Create(gpu.device.Get(),limits.maxBlades,error),error);
        pipeline.SetShadow(map1,frame,rest);if(bound)gpu.context->OMSetRenderTargets(0,nullptr,bound);
        target.Clear();Require(pipeline.DrawGenerated(gpu.context.Get(),target.colourView.Get(),target.depthView.Get(),world,view,constants,false,error),error);
        const auto stats=Read<SelectionStats>(gpu,pipeline.GrassSelection().Statistics(),1)[0];const auto blades=Read<Blade>(gpu,pipeline.GrassSelection().BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        std::array<unsigned,kCascades> dark{};for(const auto& b:blades)if((b.gustShade>>16)!=0xFFFFu) {const float away=b.position.y-view.position.y;++dark[away<=ends[0]?0:away<=ends[1]?1:2];}
        Require(map1?dark[0]>50&&dark[1]>50&&dark[2]>50:!dark[0]&&!dark[1]&&!dark[2],"blades stand in the shadow of every cascade ("+std::to_string(dark[0])+", "+std::to_string(dark[1])+", "+std::to_string(dark[2])+")");
        if(bound) {ComPtr<ID3D11DepthStencilView> after;gpu.context->OMGetRenderTargets(0,nullptr,&after);Require(after.Get()==bound,"what the game had bound is bound again");gpu.context->OMSetRenderTargets(0,nullptr,nullptr);}
        return target.Take();
    };
    const auto none=draw(nullptr,nullptr),all=draw(game.Get(),nullptr),split=draw(first.Get(),game.Get()),over=draw(drawnOver.Get(),game.Get()),wrong=draw(drawnOver.Get(),nullptr);
    Require(Differing(none.colour,all.colour,8)>500,"the map shades the field ("+std::to_string(Differing(none.colour,all.colour,8))+" pixels)");
    Require(split==all,"the first cascade from a copy and the rest from the game's map shade as the whole copy does, bit for bit ("+std::to_string(Differing(split.colour,all.colour,8))+" pixels apart)");
    const auto nearOnly=Differing(over.colour,all.colour,8),everywhere=Differing(wrong.colour,all.colour,8);
    Require(nearOnly>0&&everywhere>nearOnly,"the two maps are told apart by cascade ("+std::to_string(nearOnly)+" pixels from the first, "+std::to_string(everywhere)+" from all)");
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DXGI_FORMAT_D32_FLOAT;dsv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;dsv.Texture2DArray.ArraySize=1;
    ComPtr<ID3D11DepthStencilView> bound;HR(gpu.device->CreateDepthStencilView(gameTexture.Get(),&dsv,&bound));
    Require(draw(game.Get(),nullptr,bound.Get())==all,"the game's map still bound for drawing is let go before it is read");
    std::cout<<"Shadow maps: one copied cascade beside the game's own map shades as the whole copy did, bit for bit: PASS\n";
}
void CheckFogCopy(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);
    struct Block {float before[16];CompositeConstants fog;float after[4000];};
    auto block=std::make_unique<Block>();for(auto& v:block->before)v=7;for(auto& v:block->after)v=9;
    auto& fog=block->fog;const float near_=1000,far_=9000;fog.param[1]=1/(far_-near_);fog.param[0]=near_*fog.param[1];fog.param[2]=0.8f;fog.param[3]=0.9f;
    for(int i=0;i<3;++i) {fog.nearColor[i]=0.1f*static_cast<float>(i+1);fog.farColor[i]=0.2f*static_cast<float>(i+1);}fog.nearColor[3]=1;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=65536;desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> plain;ComPtr<ID3D11Buffer> shared;
    HR(gpu.device->CreateBuffer(&desc,nullptr,&shared));desc.ByteWidth=64;HR(gpu.device->CreateBuffer(&desc,nullptr,&plain));
    ComPtr<ID3D11DeviceContext1> context1;HR(gpu.context.As(&context1));
    auto write=[&](ID3D11Buffer* buffer,const void* data,std::size_t size) {D3D11_MAPPED_SUBRESOURCE mapped{};HR(gpu.context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped));std::memcpy(mapped.pData,data,size);gpu.context->Unmap(buffer,0);};
    auto read=[&](std::uint32_t frame,ID3D11Buffer* buffer,bool offset) {
        const UINT first=16,count=256;
        if(offset)context1->PSSetConstantBuffers1(2,1,&buffer,&first,&count);else gpu.context->PSSetConstantBuffers(2,1,&buffer);
        ContextSpy spy(gpu.context.Get());OnCompositePass(gpu.context.Get(),true,frame);return spy.counts;
    };
    auto settle=[&](std::uint32_t frame,ID3D11Buffer* buffer,bool offset) {
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);CompositeConstants got;std::uint32_t at{};
        const auto asked=frame;
        while(std::chrono::steady_clock::now()<until) {
            const auto counts=read(frame++,buffer,offset);Require(counts.waitingReads==0&&counts.copies==0&&counts.copiedBytes<=sizeof(CompositeConstants),"a pass copies the 64 bytes it reads, and never waits ("+std::to_string(counts.copiedBytes)+")");
            gpu.context->Flush();if(LatestComposite(got,at)&&at>=asked)return got;Sleep(1);
        }
        throw std::runtime_error("the fog is read back");
    };
    // The game binds a 64 KiB ring at an offset; the block starts 256 bytes in.
    std::vector<std::uint8_t> ring(65536,0xCD);std::memcpy(ring.data()+256,&fog,sizeof(fog));write(shared.Get(),ring.data(),ring.size());
    auto got=settle(1,shared.Get(),true);Require(std::memcmp(&got,&fog,sizeof(fog))==0,"the fog out of the middle of a 64 KiB buffer is the one that was written");
    fog.param[2]=1.4f;fog.farColor[1]=0.77f;write(plain.Get(),&fog,sizeof(fog));
    got=settle(1000,plain.Get(),false);Require(std::memcmp(&got,&fog,sizeof(fog))==0,"and so is the one of a buffer of its own");
    const auto counts=CompositePassCounts();Require(counts.rejected==0&&counts.missing==0&&counts.bytes==counts.copied*64,"nothing is refused and every copy is 64 bytes ("+std::to_string(counts.bytes)+" in "+std::to_string(counts.copied)+")");
    std::cout<<"Game fog: 64 of 65536 bytes copied a pass, the values the same: PASS\n";
}
// A device that never hands back a part of a buffer gets whole copies, and keeps them once those can be read.
void CheckFogFallback(D3D_DRIVER_TYPE driver) {
    std::uint32_t frame=1u<<20;
    struct Fogged {
        Gpu gpu;ComPtr<ID3D11Buffer> shared;
        explicit Fogged(D3D_DRIVER_TYPE kind):gpu(kind) {
            std::vector<std::uint8_t> ring(65536,0xCD);CompositeConstants fog;fog.param[1]=1/8000.0f;fog.param[0]=1000*fog.param[1];fog.param[2]=0.8f;fog.param[3]=0.9f;fog.nearColor[3]=1;std::memcpy(ring.data(),&fog,sizeof(fog));
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=65536;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;const D3D11_SUBRESOURCE_DATA initial{ring.data(),0,0};HR(gpu.device->CreateBuffer(&desc,&initial,&shared));
        }
        ContextSpy::Counts Pass(std::uint32_t number,bool partsFail) {
            auto* buffer=shared.Get();gpu.context->PSSetConstantBuffers(2,1,&buffer);ContextSpy spy(gpu.context.Get());
            if(partsFail)spy.onRead=[](ID3D11Resource* resource)->HRESULT {ComPtr<ID3D11Buffer> b;D3D11_BUFFER_DESC desc{};if(SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(&b))))b->GetDesc(&desc);return desc.ByteWidth==sizeof(CompositeConstants)?E_FAIL:S_OK;};
            OnCompositePass(gpu.context.Get(),true,number);gpu.context->Flush();return spy.counts;
        }
    };
    const auto before=CompositePassCounts();Fogged broken(driver);unsigned parts=0,wholes=0;
    for(int i=0;i<1000&&!wholes;++i) {const auto c=broken.Pass(frame++,true);parts+=c.regionCopies;wholes+=c.copies;}
    Require(wholes==1&&parts>=120&&parts<130,"after 120 parts refused and none read a device gets whole copies ("+std::to_string(parts)+")");
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);const auto turned=CompositePassCounts().read;unsigned again=0;
    while(CompositePassCounts().read<turned+200&&std::chrono::steady_clock::now()<until) {const auto c=broken.Pass(frame++,true);again+=c.regionCopies;wholes+=c.copies;if(!c.copies)Sleep(1);}
    CompositeConstants got;std::uint32_t at{};
    Require(CompositePassCounts().read>=turned+200&&!again,"and keeps them once those are read ("+std::to_string(CompositePassCounts().read-turned)+" read, "+std::to_string(again)+" parts tried again)");
    Require(LatestComposite(got,at)&&frame-at<16&&got.param[2]==0.8f,"so the fog goes on being known");
    Fogged sound(driver);const auto first=sound.Pass(frame++,false);Require(first.regionCopies==1&&!first.copies,"another device starts with the 64 bytes again");
    for(int i=0;i<300;++i) {const auto c=sound.Pass(frame++,false);Require(!c.copies,"and stays with them where they can be read");if(!c.regionCopies)Sleep(1);}
    const auto returned=broken.Pass(frame++,true);Require(returned.copies==1&&!returned.regionCopies,"a device keeps whole copies across a switch");
    Require(!LatestComposite(got,at),"the last device's fog does not carry over");
    Require(CompositePassCounts().rejected-before.rejected>=120,"refusals are counted");
    std::cout<<"Game fog: "<<parts<<" parts refused turn a device to whole copies, for good ("<<wholes<<" in a row), and only that device: PASS\n";
}
// What a frame costs is added up from that frame's own passes.
void CheckFrameCost(D3D_DRIVER_TYPE driver) {
    FrameTimes drawn,colour,late;auto cost=[&]{return CostOfFrame(std::array<const FrameTimes*,3>{&drawn,&colour,&late});};
    Require(!cost().known,"no frame, no cost");
    for(auto* pass:{&drawn,&colour,&late})pass->Asked(60);drawn.Answered(60,1);colour.Answered(60,10);Require(!cost().known,"a frame waits for all its passes");
    late.Answered(60,100);auto now=cost();Require(now.known&&now.frame==60&&now.total==111,"then it is the sum of them");
    drawn.Asked(120);colour.Asked(120);drawn.Answered(120,2);now=cost();Require(now.frame==60&&now.total==111,"while a newer one waits the last whole one stands, and the two are not mixed");
    colour.Answered(120,20);now=cost();Require(now.frame==120&&now.total==22&&!now.ran[2]&&now.ms[2]==0,"a pass that did not run in it counts nothing, whatever it took before");
    drawn.Asked(180);colour.Asked(180);colour.Answered(180,30);Require(cost().frame==120,"an answer without the first pass's is none");
    drawn.Asked(240);drawn.Answered(240,4);now=cost();Require(now.frame==240&&now.total==4&&!now.ran[1],"the draw stage changed: the colour pass's old time is left out, its answer still owed for 180 holds nothing up");
    for(std::uint32_t f=300;f<3000;f+=60) {drawn.Asked(f);drawn.Answered(f,5);}Require(cost().frame==2940&&cost().total==5&&drawn.Kept().size()==8,"only the last few frames are kept");
    FrameTimes eyes;eyes.Asked(60);eyes.Asked(60);eyes.Answered(60,3);
    Require(!eyes.At(60)->known,"the second eye has not answered yet");
    eyes.Answered(60,4);Require(eyes.At(60)->known&&eyes.At(60)->ms==7,"both eyes count towards the same frame");
    eyes.Asked(120);eyes.Answered(120,5);eyes.Asked(120);
    Require(!eyes.At(120)->known,"a second draw can start after the first answered");
    eyes.Answered(120,6);Require(eyes.At(120)->known&&eyes.At(120)->ms==11,"the earlier answer still counts");
    FrameTimes wrap;for(const std::uint32_t f:{0xFFFFFFC4u,0u}) {wrap.Asked(f);wrap.Answered(f,f?1:2);}Require(CostOfFrame(std::array<const FrameTimes*,1>{&wrap}).frame==0,"the frame after the count runs over is the newer one");
    // The same with the card's own clocks: both passes, then the first alone.
    const Gpu gpu(driver);GpuTimer first,second;first.Create(gpu.device.Get(),"Check.First");second.Create(gpu.device.Get(),"Check.Second");for(auto* t:{&first,&second})t->SetInterval(4);
    std::uint32_t frame=1;auto run=[&](bool both) {for(auto* t:{&first,&second}) {if(t==&second&&!both)continue;t->SetFrame(frame);t->Begin(gpu.context.Get());t->End(gpu.context.Get());}gpu.context->Flush();++frame;Sleep(1);};
    auto timed=[&]{return CostOfFrame(std::array<const FrameTimes*,2>{&first.Times(),&second.Times()});};const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(!timed().known&&std::chrono::steady_clock::now()<until)run(true);
    Require(timed().known&&timed().ran[1]&&timed().frame%4==0,"two passes are timed in the same frames, those the interval divides");
    const auto changed=frame;while((!timed().known||timed().frame<changed)&&std::chrono::steady_clock::now()<until)run(false);
    Require(timed().frame>=changed&&!timed().ran[1]&&timed().total==timed().ms[0]&&second.Timing().samples>0,"and once the second no longer runs its last time is not added");
    std::cout<<"GPU cost of a frame: added up from one frame's own passes, none from a pass that no longer runs: PASS\n";
}
void CheckTelemetryInterval(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(SelectionStats);ComPtr<ID3D11Buffer> stats;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;HR(gpu.device->CreateBuffer(&desc,nullptr,&stats));
    auto count=[&](unsigned every) {
        Telemetry telemetry;telemetry.Create(gpu.device.Get());telemetry.SetInterval(every);ContextSpy spy(gpu.context.Get());
        for(unsigned frame=0;frame<kTelemetryFrames*2;++frame) {telemetry.SetFrame(frame);telemetry.Poll(gpu.context.Get());telemetry.Begin(gpu.context.Get());telemetry.SelectionDone(gpu.context.Get());telemetry.End(gpu.context.Get(),stats.Get());gpu.context->Flush();if(every==1)Sleep(1);}
        return spy.counts;
    };
    const auto sampled=count(kTelemetryFrames),whole=count(1);
    Require(kTelemetryFrames<=300&&300%kTelemetryFrames==0,"the log's 300 frames hold whole samples");
    Require(sampled.copies==2&&sampled.queries==4&&sampled.waitingReads==0,"one frame in "+std::to_string(kTelemetryFrames)+" is sampled ("+std::to_string(sampled.copies)+" copies, "+std::to_string(sampled.queries)+" queries in two rounds)");
    Require(whole.copies>10*sampled.copies,"where every frame was before ("+std::to_string(whole.copies)+" copies)");
    GpuTimer timer;timer.Create(gpu.device.Get(),"Check");timer.SetInterval(4);const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);unsigned frames=0;
    while(timer.Timing().samples<3&&std::chrono::steady_clock::now()<until) {timer.SetFrame(frames);timer.Begin(gpu.context.Get());timer.End(gpu.context.Get());gpu.context->Flush();++frames;Sleep(1);}
    Require(timer.Timing().samples>=3&&frames>=9&&timer.Timing().worst>=timer.Timing().Average()&&timer.Timing().Average()>=0,"a pass's GPU time comes back without waiting ("+std::to_string(timer.Timing().samples)+" in "+std::to_string(frames)+" frames)");
    std::cout<<"GPU telemetry: "<<sampled.copies<<" readbacks where there were "<<whole.copies<<", and a timer for the passes that had none: PASS\n";
}
void CheckCaptureWait(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);std::string error;HeightCapture capture;Require(capture.Create(gpu.device.Get(),error),error);
    capture.Begin(3,-2,0,{});for(unsigned step=0;capture.Busy()&&step<10;++step)capture.Step(gpu.context.Get());
    Require(!capture.Busy()&&capture.InFlight()==1,"an empty cell is captured");
    unsigned held=0;bool hold=true;std::vector<CaptureResult> results;ContextSpy::Counts seen;
    {
        ContextSpy spy(gpu.context.Get());
        spy.onRead=[&](ID3D11Resource* resource)->HRESULT {
            ComPtr<ID3D11Texture2D> texture;D3D11_TEXTURE2D_DESC desc{};if(SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(&texture))))texture->GetDesc(&desc);
            if(desc.Format!=DXGI_FORMAT_R8_UINT||!hold)return S_OK;
            ++held;return DXGI_ERROR_WAS_STILL_DRAWING;
        };
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
        while(held<3&&std::chrono::steady_clock::now()<until) {gpu.context->Flush();capture.Collect(gpu.context.Get(),results);Require(results.empty()&&capture.InFlight()==1,"while its rules are still being written the cell waits whole, its slot kept");Sleep(1);}
        Require(held==3,"the rules were asked for and not waited for");hold=false;
        while(results.empty()&&std::chrono::steady_clock::now()<until) {gpu.context->Flush();capture.Collect(gpu.context.Get(),results);Sleep(1);}
        seen=spy.counts;
    }
    Require(results.size()==1&&results[0].cellX==3&&results[0].cellY==-2&&capture.InFlight()==0&&results[0].rules.size()==results[0].tops.size()&&!results[0].tops.empty(),"then it arrives once, heights and rules together");
    Require(seen.waitingReads==0,"no read of a capture ever waits for the GPU ("+std::to_string(seen.waitingReads)+")");
    // A rule map that cannot be read at all: the cell is dropped and counted, not handed on as one without rules.
    results.clear();auto again=[&] {capture.Begin(5,7,0,{});for(unsigned step=0;capture.Busy()&&step<10;++step)capture.Step(gpu.context.Get());Require(!capture.Busy()&&capture.InFlight()==1,"the next cell is captured");};again();
    {
        ContextSpy spy(gpu.context.Get());unsigned refused=0;
        spy.onRead=[&](ID3D11Resource* resource)->HRESULT {
            ComPtr<ID3D11Texture2D> texture;D3D11_TEXTURE2D_DESC desc{};if(SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(&texture))))texture->GetDesc(&desc);
            if(desc.Format!=DXGI_FORMAT_R8_UINT)return S_OK;
            ++refused;return DXGI_ERROR_DEVICE_REMOVED;
        };
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(capture.InFlight()&&std::chrono::steady_clock::now()<until) {gpu.context->Flush();capture.Collect(gpu.context.Get(),results);Sleep(1);}
        Require(refused==1&&capture.InFlight()==0&&results.empty(),"a cell whose rules cannot be read is not handed on ("+std::to_string(results.size())+")");
        Require(capture.FailedMaps()==1&&capture.LastFailure()==static_cast<long>(DXGI_ERROR_DEVICE_REMOVED),"but counted, with the reason");
    }
    for(unsigned i=0;i<HeightCapture::kStaging;++i) {
        results.clear();again();const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);while(results.empty()&&std::chrono::steady_clock::now()<until) {gpu.context->Flush();capture.Collect(gpu.context.Get(),results);Sleep(1);}
        Require(results.size()==1&&results[0].cellX==5&&results[0].cellY==7&&capture.FailedMaps()==1,"and can be captured again in its place");
    }
    std::cout<<"Scene capture: heights and rules read without waiting; rules that cannot be read drop the cell: PASS\n";
}
}
void CheckCopies(D3D_DRIVER_TYPE driver) {
    CheckDrawKeys();CheckShadowCopyPlan();CheckSeenTextures();CheckQuietEvents(driver);CheckShadowRest(driver);
    CheckFogCopy(driver);CheckFogFallback(driver);CheckFrameCost(driver);CheckTelemetryInterval(driver);CheckCaptureWait(driver);
}
