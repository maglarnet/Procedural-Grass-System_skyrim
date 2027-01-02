// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "SunShadow.h"
#include <d3d11.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
namespace NMN::Grass::SunShadow {
namespace {
std::mutex lock;Status last;std::atomic<bool> hooked{false};
struct Captured {
    bool valid{};std::uint32_t count{},width{},age{};ShadowCopy copied{ShadowCopy::All};
    float world[kShadowCascades][16]{};float ends[kShadowCascades]{};
    std::string off{"the game has drawn no shadow maps yet"};
};
Captured captured;std::uint64_t captures=0,reads=0;
ID3D11ShaderResourceView* gameView=nullptr;
ID3D11Texture2D* copy=nullptr;ID3D11ShaderResourceView* copyView=nullptr;D3D11_TEXTURE2D_DESC copyDesc{};DXGI_FORMAT copyViewFormat=DXGI_FORMAT_UNKNOWN;
ID3D11DepthStencilView* casterView=nullptr;ID3D11Resource* casterMap=nullptr;std::uint32_t casterSlice=~0u;
DXGI_FORMAT DepthFormat(DXGI_FORMAT f) {
    switch(f) {
    case DXGI_FORMAT_R24G8_TYPELESS:case DXGI_FORMAT_R24_UNORM_X8_TYPELESS:case DXGI_FORMAT_D24_UNORM_S8_UINT:return DXGI_FORMAT_D24_UNORM_S8_UINT;
    case DXGI_FORMAT_R32_TYPELESS:case DXGI_FORMAT_R32_FLOAT:case DXGI_FORMAT_D32_FLOAT:return DXGI_FORMAT_D32_FLOAT;
    case DXGI_FORMAT_R16_TYPELESS:case DXGI_FORMAT_R16_UNORM:case DXGI_FORMAT_D16_UNORM:return DXGI_FORMAT_D16_UNORM;
    case DXGI_FORMAT_R32G8X24_TYPELESS:case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    default:return DXGI_FORMAT_UNKNOWN;
    }
}
constexpr std::uint32_t kMaxAge=4;
void ReleaseCopy() {
    if(copyView) {copyView->Release();copyView=nullptr;}
    if(copy) {copy->Release();copy=nullptr;}
}
void Publish(Status&& status) {std::lock_guard guard(lock);last=std::move(status);}
ID3D11ShaderResourceView* Off(ShadowFrame& frame,std::string why) {
    frame=ShadowFrame{};Status status;status.off=std::move(why);status.captures=captures;status.reads=reads;Publish(std::move(status));return nullptr;
}
void FoldAdjust(float (&m)[16],const float adjust[3]) {
    for(int k=0;k<4;++k) {
        const double t=static_cast<double>(m[12+k])+static_cast<double>(adjust[0])*m[k]+static_cast<double>(adjust[1])*m[4+k]+static_cast<double>(adjust[2])*m[8+k];
        m[12+k]=static_cast<float>(t);
    }
}
float TexelUnits(const float (&m)[16],std::uint32_t width) {
    const float perUnit=std::sqrt(m[0]*m[0]+m[4]*m[4]+m[8]*m[8]);
    if(!std::isfinite(perUnit)||perUnit<1e-9f||width==0)return 0;
    const float texel=1.0f/(perUnit*static_cast<float>(width));
    return std::isfinite(texel)?std::min(texel,200.0f):0.0f;
}
}
struct Cascade {const void* transform{};std::uint32_t slice{},target{};};
std::uint32_t CascadeCount(RE::BSShadowDirectionalLight* sun) {
    return REL::Module::IsVR()?sun->GetVRRuntimeData().shadowmapDescriptors.size():sun->GetRuntimeData().shadowmapDescriptors.size();
}
Cascade CascadeAt(RE::BSShadowDirectionalLight* sun,std::uint32_t i) {
    auto read=[](const auto& d) {return Cascade{&d.lightTransform,d.shadowmapIndex,static_cast<std::uint32_t>(d.renderTarget)};};
    return REL::Module::IsVR()?read(sun->GetVRRuntimeData().shadowmapDescriptors[i]):read(sun->GetRuntimeData().shadowmapDescriptors[i]);
}
void NoteHook(bool installed) {hooked.store(installed,std::memory_order_relaxed);}
void Capture(ID3D11Device* device,ID3D11DeviceContext* context,bool casters,bool otherReaders) {
    auto& c=captured;c.valid=false;
    if(gameView) {gameView->Release();gameView=nullptr;}
    if(!device||!context) {c.off="no device";return;}
    auto& state=RE::BSShaderManager::State::GetSingleton();
    auto* scene=state.shadowSceneNode[0];
    auto* sun=scene?scene->GetRuntimeData().sunShadowDirLight:nullptr;
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if(!scene) {c.off="no shadow scene node";return;}
    if(!sun) {c.off="the scene has no sun shadow light";return;}
    if(!renderer) {c.off="no renderer";return;}
    const auto& directional=sun->GetShadowDirectionalLightRuntimeData();
    const std::uint32_t count=std::min<std::uint32_t>(CascadeCount(sun),kShadowCascades);
    if(count==0) {c.off="the sun's light has no shadow map descriptors";return;}
    constexpr auto kTotal=static_cast<std::uint32_t>(RE::RENDER_TARGETS_DEPTHSTENCIL::kTOTAL);
    ID3D11ShaderResourceView* map=nullptr;std::uint32_t slices[kShadowCascades]{};
    for(std::uint32_t i=0;i<count;++i) {
        const auto descriptor=CascadeAt(sun,i);
        std::memcpy(c.world[i],descriptor.transform,sizeof(c.world[i]));
        c.ends[i]=directional.endSplitDistances[i];slices[i]=descriptor.slice;
        auto target=descriptor.target;
        if(target>=kTotal)target=static_cast<std::uint32_t>(RE::RENDER_TARGETS_DEPTHSTENCIL::kSHADOWMAPS);
        auto* view=reinterpret_cast<ID3D11ShaderResourceView*>(renderer->GetDepthStencilData().depthStencils[target].depthSRV);
        if(i==0)map=view;else if(view!=map)map=nullptr;
    }
    if(!map) {c.off=fmt::format("no single map for the {} cascades",count);return;}
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};map->GetDesc(&view);
    if(view.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2DARRAY) {c.off=fmt::format("the map is not an array view (dimension {})",static_cast<int>(view.ViewDimension));return;}
    ID3D11Resource* resource=nullptr;map->GetResource(&resource);
    ID3D11Texture2D* texture=nullptr;
    if(resource) {resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture));resource->Release();}
    if(!texture) {c.off="the map is not a 2D texture";return;}
    D3D11_TEXTURE2D_DESC source{};texture->GetDesc(&source);
    for(std::uint32_t i=0;i<count;++i) {
        const auto slice=view.Texture2DArray.FirstArraySlice+slices[i];
        if(slice>=source.ArraySize) {texture->Release();c.off=fmt::format("cascade {}'s slice {} is past the map's {}",i,slice,source.ArraySize);return;}
    }
    c.copied=PlanShadowCopy({.casters=casters,.otherReaders=otherReaders,.viewSlices=view.Texture2DArray.ArraySize},std::span(slices,count));
    if(c.copied!=ShadowCopy::All) {gameView=map;gameView->AddRef();}
    if(c.copied==ShadowCopy::None) {
        ReleaseCopy();texture->Release();
        c.count=count;c.width=source.Width;c.age=0;c.valid=true;c.off.clear();++captures;return;
    }
    const std::uint32_t kept=c.copied==ShadowCopy::First?1:count;
    D3D11_TEXTURE2D_DESC desc=source;desc.ArraySize=kept;desc.MipLevels=1;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags=0;desc.MiscFlags=0;desc.SampleDesc={1,0};
    const bool same=copy&&copyView&&copyDesc.Width==desc.Width&&copyDesc.Height==desc.Height&&copyDesc.Format==desc.Format&&copyDesc.ArraySize==desc.ArraySize&&copyViewFormat==view.Format;
    if(!same) {
        ReleaseCopy();
        D3D11_SHADER_RESOURCE_VIEW_DESC copyViewDesc{};copyViewDesc.Format=view.Format;copyViewDesc.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        copyViewDesc.Texture2DArray.MipLevels=1;copyViewDesc.Texture2DArray.ArraySize=kept;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,&copy))||!copy||FAILED(device->CreateShaderResourceView(copy,&copyViewDesc,&copyView))||!copyView) {
            ReleaseCopy();texture->Release();
            c.off=fmt::format("no copy of the map could be made (format {}, view {})",static_cast<int>(source.Format),static_cast<int>(view.Format));return;
        }
        copyDesc=desc;copyViewFormat=view.Format;
    }
    for(std::uint32_t i=0;i<kept;++i) {
        const auto slice=view.Texture2DArray.FirstArraySlice+slices[i];
        context->CopySubresourceRegion(copy,D3D11CalcSubresource(0,i,1),0,0,0,texture,D3D11CalcSubresource(view.Texture2DArray.MostDetailedMip,slice,source.MipLevels),nullptr);
    }
    texture->Release();
    c.count=count;c.width=source.Width;c.age=0;c.valid=true;c.off.clear();++captures;
}
bool FirstCascade(ID3D11Device* device,ID3D11DepthStencilView*& depth,D3D11_VIEWPORT& viewport,float worldToMap[16],std::string& why) {
    depth=nullptr;
    if(!device) {why="no device";return false;}
    auto& state=RE::BSShaderManager::State::GetSingleton();
    auto* scene=state.shadowSceneNode[0];
    auto* sun=scene?scene->GetRuntimeData().sunShadowDirLight:nullptr;
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    if(!sun||!renderer) {why="no sun shadow light";return false;}
    if(CascadeCount(sun)==0) {why="the sun's light has no shadow map descriptors";return false;}
    const auto descriptor=CascadeAt(sun,0);
    std::memcpy(worldToMap,descriptor.transform,sizeof(float)*16);
    auto target=descriptor.target;
    if(target>=static_cast<std::uint32_t>(RE::RENDER_TARGETS_DEPTHSTENCIL::kTOTAL))target=static_cast<std::uint32_t>(RE::RENDER_TARGETS_DEPTHSTENCIL::kSHADOWMAPS);
    auto* map=reinterpret_cast<ID3D11ShaderResourceView*>(renderer->GetDepthStencilData().depthStencils[target].depthSRV);
    if(!map) {why="no shadow map";return false;}
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};map->GetDesc(&view);
    if(view.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2DARRAY) {why="the map is not an array view";return false;}
    ID3D11Resource* resource=nullptr;map->GetResource(&resource);
    ID3D11Texture2D* texture=nullptr;
    if(resource) {resource->QueryInterface(__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&texture));resource->Release();}
    if(!texture) {why="the map is not a 2D texture";return false;}
    D3D11_TEXTURE2D_DESC source{};texture->GetDesc(&source);
    const std::uint32_t slice=view.Texture2DArray.FirstArraySlice+descriptor.slice;
    if(slice>=source.ArraySize||!(source.BindFlags&D3D11_BIND_DEPTH_STENCIL)) {texture->Release();why=fmt::format("slice {} of {} not drawable",slice,source.ArraySize);return false;}
    if(casterView&&(casterMap!=texture||casterSlice!=slice)) {casterView->Release();casterView=nullptr;}
    if(!casterView) {
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DepthFormat(source.Format);dsv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
        dsv.Texture2DArray.MipSlice=0;dsv.Texture2DArray.FirstArraySlice=slice;dsv.Texture2DArray.ArraySize=1;
        if(dsv.Format==DXGI_FORMAT_UNKNOWN||FAILED(device->CreateDepthStencilView(texture,&dsv,&casterView))) {
            texture->Release();casterView=nullptr;why=fmt::format("no depth view of the map (format {})",static_cast<int>(source.Format));return false;
        }
        casterMap=texture;casterSlice=slice;
    }
    viewport={0,0,static_cast<float>(source.Width),static_cast<float>(source.Height),0,1};
    texture->Release();
    depth=casterView;return true;
}
namespace {
void Fill(const float adjust[3],const float toSun[3],float strength,ShadowFrame& frame,Status* status) {
    const auto& c=captured;
    frame=ShadowFrame{};
    float reach=0;
    for(std::uint32_t i=0;i<c.count;++i) {
        float m[16];std::memcpy(m,c.world[i],sizeof(m));FoldAdjust(m,adjust);
        std::memcpy(frame.proj[i],m,sizeof(m));
        frame.texel[i]=TexelUnits(m,c.width);reach=std::max(reach,c.ends[i]);
        frame.ends[i]=c.ends[i];
        if(status) {status->texel[i]=frame.texel[i];status->ends[i]=c.ends[i];}
    }
    frame.texel[3]=std::clamp(strength,0.0f,1.0f);
    frame.light[0]=toSun[0];frame.light[1]=toSun[1];frame.light[2]=toSun[2];frame.light[3]=static_cast<float>(c.count);
    frame.reach=reach>0?reach*1.05f:0.0f;
}
}
ID3D11ShaderResourceView* Read(const float adjust[3],const float toSun[3],float strength,ShadowFrame& frame,ID3D11ShaderResourceView*& rest) {
    rest=nullptr;
    if(!(strength>0))return Off(frame,"off (NMN_ShadowStrength 0)");
    if(!hooked.load(std::memory_order_relaxed))return Off(frame,"the hook after the game's shadow maps is not installed (see the log's hook lines)");
    auto& c=captured;
    if(!c.valid)return Off(frame,c.off);
    if(c.age>=kMaxAge)return Off(frame,fmt::format("the game drew no shadow maps for the last {} frames",c.age));
    ++c.age;++reads;
    Status status;status.on=true;status.cascades=c.count;status.mapSize=c.width;status.captures=captures;status.reads=reads;status.copied=c.copied;
    Fill(adjust,toSun,strength,frame,&status);
    Publish(std::move(status));
    if(c.copied==ShadowCopy::None)return gameView;
    if(c.copied==ShadowCopy::First)rest=gameView;
    return copyView;
}
ID3D11ShaderResourceView* Peek(const float adjust[3],const float toSun[3],float strength,ShadowFrame& frame) {
    const auto& c=captured;
    if(!(strength>0)||!hooked.load(std::memory_order_relaxed)||!c.valid||c.age>=kMaxAge||c.copied==ShadowCopy::First) {frame=ShadowFrame{};return nullptr;}
    Fill(adjust,toSun,strength,frame,nullptr);
    return c.copied==ShadowCopy::None?gameView:copyView;
}
Status Last() {std::lock_guard guard(lock);return last;}
}
