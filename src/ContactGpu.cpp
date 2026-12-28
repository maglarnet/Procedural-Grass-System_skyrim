// SPDX-License-Identifier: GPL-3.0-only
#include "ContactGpu.h"
#include "GrassPrograms.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>
namespace NMN::Grass {
namespace {using ComPtrBuffer=Microsoft::WRL::ComPtr<ID3D11Buffer>;}
bool ContactGpu::Create(ID3D11Device* device,const Contact::Layout& layout,std::string& error) {
    *this=ContactGpu{};
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN contact: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    auto structured=[&](UINT stride,UINT count,bool writable,ComPtrBuffer& buffer,ID3D11ShaderResourceView** srv,ID3D11UnorderedAccessView** uav,const char* what) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=stride*count;desc.StructureByteStride=stride;desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|(writable?D3D11_BIND_UNORDERED_ACCESS:0);
        desc.Usage=writable?D3D11_USAGE_DEFAULT:D3D11_USAGE_DYNAMIC;desc.CPUAccessFlags=writable?0:D3D11_CPU_ACCESS_WRITE;
        if(failed(device->CreateBuffer(&desc,nullptr,&buffer),what)||failed(device->CreateShaderResourceView(buffer.Get(),nullptr,srv),what))return false;
        return !(writable&&failed(device->CreateUnorderedAccessView(buffer.Get(),nullptr,uav),what));
    };
    const UINT cells=layout.texels*layout.texels,side=layout.TilesPerSide();
    if(!structured(sizeof(Contact::Cell),cells,true,cells_,&cellsSrv_,&cellsUav_,"cell buffer")||
       !structured(4,side*side,false,tiles_,&tilesSrv_,nullptr,"tile list")||
       !structured(sizeof(Contact::Box),Contact::kMaxBoxes,false,boxes_,&boxesSrv_,nullptr,"body buffer")||
       !structured(16,Contact::kMaxShapes,false,shapes_,&shapesSrv_,nullptr,"shape buffer")||
       !structured(sizeof(Contact::Wave),Contact::kMaxWaves,false,waves_,&wavesSrv_,nullptr,"wave buffer")||
       !structured(sizeof(Contact::Mover),Contact::kMaxBoxes,false,movers_,&moversSrv_,nullptr,"mover buffer"))return false;
    D3D11_TEXTURE2D_DESC flags{};flags.Width=flags.Height=side;flags.MipLevels=flags.ArraySize=1;flags.Format=DXGI_FORMAT_R32_UINT;flags.SampleDesc.Count=1;
    flags.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    if(failed(device->CreateTexture2D(&flags,nullptr,&active_),"tile flags")||failed(device->CreateShaderResourceView(active_.Get(),nullptr,&activeSrv_),"tile flags view")||
       failed(device->CreateUnorderedAccessView(active_.Get(),nullptr,&activeUav_),"tile flags access"))return false;
    D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(Contact::UpdateConstants);cb.Usage=D3D11_USAGE_DYNAMIC;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&cb,nullptr,&constants_),"constants"))return false;
    auto* code=programs->contactUpdate.Get();
    if(failed(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader_),"update shader"))return false;
    {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=Contact::kPushTexels;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        const std::vector<std::uint16_t> rest(static_cast<std::size_t>(Contact::kPushTexels)*Contact::kPushTexels*4,0);
        const D3D11_SUBRESOURCE_DATA initial{rest.data(),Contact::kPushTexels*8,0};
        for(unsigned i=0;i<2;++i)
            if(failed(device->CreateTexture2D(&desc,&initial,&push_[i]),"push field")||failed(device->CreateShaderResourceView(push_[i].Get(),nullptr,&pushSrv_[i]),"push field view")||
               failed(device->CreateUnorderedAccessView(push_[i].Get(),nullptr,&pushUav_[i]),"push field access"))return false;
        if(!structured(sizeof(Contact::PushBox),Contact::kMaxBoxes,false,pushBoxes_,&pushBoxesSrv_,nullptr,"push bodies"))return false;
        D3D11_BUFFER_DESC pcb{};pcb.ByteWidth=sizeof(Contact::PushConstants);pcb.Usage=D3D11_USAGE_DYNAMIC;pcb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;pcb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(failed(device->CreateBuffer(&pcb,nullptr,&pushConstants_),"push constants"))return false;
        auto* pushCode=programs->pushUpdate.Get();
        if(failed(device->CreateComputeShader(pushCode->GetBufferPointer(),pushCode->GetBufferSize(),nullptr,&pushShader_),"push shader"))return false;
    }
    for(auto& t:timers_) {
        D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0},stamp{D3D11_QUERY_TIMESTAMP,0};
        if(FAILED(device->CreateQuery(&disjoint,&t.disjoint))||FAILED(device->CreateQuery(&stamp,&t.begin))||FAILED(device->CreateQuery(&stamp,&t.end))) {t={};}
    }
    layout_=layout;planner_.Configure(layout);created_=true;return true;
}
void ContactGpu::CollectTimers(ID3D11DeviceContext* context) {
    for(auto& t:timers_) {
        if(!t.pending)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};UINT64 begin{},end{};
        if(context->GetData(t.disjoint.Get(),&clock,sizeof(clock),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.begin.Get(),&begin,sizeof(begin),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
        t.pending=false;
        if(!clock.Disjoint&&clock.Frequency&&end>=begin) {
            const double ms=static_cast<double>(end-begin)*1000.0/static_cast<double>(clock.Frequency);
            stats_.gpuMs+=ms;stats_.worstGpuMs=std::max(stats_.worstGpuMs,ms);++stats_.gpuSamples;
        }
    }
}
bool ContactGpu::Update(ID3D11DeviceContext* context,const Contact::Snapshot& snapshot,const Contact::Settings& settings,std::string& error) {
    if(!created_||!context)return true;
    CollectTimers(context);
    moverCount_=0;pushPrevUsable_=false;
    if(snapshot.id==0) {planner_.Reset();frame_.valid=false;pushFrame_.valid=false;return true;}
    if(snapshot.id==consumed_)return true;
    consumed_=snapshot.id;
    const bool pushOn=settings.push>0;
    const float pushDelta=std::clamp(snapshot.deltaSeconds,0.0f,0.1f);
    const double eyeX=snapshot.anchor[0],eyeY=snapshot.anchor[1];
    std::vector<Contact::Box> boxes;boxes.reserve(snapshot.bodies.size());
    std::vector<float> shapes;shapes.reserve(snapshot.shapes.size()*4);
    std::vector<Contact::Mover> movers;movers.reserve(snapshot.bodies.size());
    std::vector<Contact::PushBox> pushBoxes;
    for(const auto& body:snapshot.bodies) {
        if(boxes.size()>=Contact::kMaxBoxes)break;
        Contact::Box box;box.indexStart=static_cast<std::uint32_t>(shapes.size()/4);
        box.minExtent[0]=box.minExtent[1]=std::numeric_limits<float>::max();box.maxExtent[0]=box.maxExtent[1]=std::numeric_limits<float>::lowest();
        for(std::uint32_t i=0;i<body.count&&shapes.size()/4<Contact::kMaxShapes;++i) {
            const auto& shape=snapshot.shapes[body.first+i];
            const float x=static_cast<float>(shape.x-eyeX),y=static_cast<float>(shape.y-eyeY);
            shapes.insert(shapes.end(),{x,y,shape.z,shape.radius});
            const float reach=Contact::FootprintRadius(shape.radius,body.widthScale,body.footprintCap,settings.minFootprint);
            box.minExtent[0]=std::min(box.minExtent[0],x-reach);box.minExtent[1]=std::min(box.minExtent[1],y-reach);
            box.maxExtent[0]=std::max(box.maxExtent[0],x+reach);box.maxExtent[1]=std::max(box.maxExtent[1],y+reach);
        }
        box.indexEnd=static_cast<std::uint32_t>(shapes.size()/4);
        const bool presses=box.indexEnd>box.indexStart;
        if(!presses&&!(pushOn&&body.living&&body.pushCount))continue;
        if(presses) {
            for(int axis=0;axis<2;++axis) {if(body.motion[axis]>0)box.minExtent[axis]-=body.motion[axis];else box.maxExtent[axis]-=body.motion[axis];}
            box.motion[0]=body.motion[0];box.motion[1]=body.motion[1];box.groundZ=body.groundZ;box.widthScale=body.widthScale;box.footprintCap=body.footprintCap;box.lay=body.lay;
            boxes.push_back(box);
        }
        if(pushOn&&body.living&&pushBoxes.size()<Contact::kMaxBoxes) {
            for(std::uint32_t i=0;i<body.pushCount&&shapes.size()/4<Contact::kMaxShapes;++i) {
                const auto& shape=snapshot.shapes[body.first+body.count+i];
                shapes.insert(shapes.end(),{static_cast<float>(shape.x-eyeX),static_cast<float>(shape.y-eyeY),shape.z,shape.radius});
            }
            Contact::PushBox p;p.indexStart=box.indexStart;p.indexEnd=static_cast<std::uint32_t>(shapes.size()/4);
            float velocity[2]{body.velocity[0],body.velocity[1]};
            if(velocity[0]*velocity[0]+velocity[1]*velocity[1]<1&&snapshot.deltaSeconds>1e-4f) {velocity[0]=body.motion[0]/snapshot.deltaSeconds;velocity[1]=body.motion[1]/snapshot.deltaSeconds;}
            const float speed=std::sqrt(velocity[0]*velocity[0]+velocity[1]*velocity[1]);
            if(speed>3000) {velocity[0]*=3000/speed;velocity[1]*=3000/speed;}
            const float bow=std::min(std::min(speed,3000.0f)*Contact::kPushBowSeconds,Contact::kPushBowMax);
            p.minExtent[0]=p.minExtent[1]=std::numeric_limits<float>::max();p.maxExtent[0]=p.maxExtent[1]=std::numeric_limits<float>::lowest();
            for(std::uint32_t j=p.indexStart;j<p.indexEnd;++j) {
                const float* shape=&shapes[static_cast<std::size_t>(j)*4];
                const float reach=Contact::FootprintRadius(shape[3],body.widthScale,body.footprintCap,settings.minFootprint)+std::max(settings.pushReach,0.0f)+bow;
                p.minExtent[0]=std::min(p.minExtent[0],shape[0]-reach);p.minExtent[1]=std::min(p.minExtent[1],shape[1]-reach);
                p.maxExtent[0]=std::max(p.maxExtent[0],shape[0]+reach);p.maxExtent[1]=std::max(p.maxExtent[1],shape[1]+reach);
            }
            p.velocity[0]=velocity[0];p.velocity[1]=velocity[1];p.groundZ=body.groundZ;p.widthScale=body.widthScale;p.footprintCap=body.footprintCap;p.strength=settings.push*body.push;
            pushBoxes.push_back(p);
        }
        if(body.living&&presses) {
            Contact::Mover m;
            for(int axis=0;axis<2;++axis) {
                const double eye=axis==0?eyeX:eyeY;
                m.minExtent[axis]=static_cast<float>(box.minExtent[axis]+eye);m.maxExtent[axis]=static_cast<float>(box.maxExtent[axis]+eye);
                m.velocity[axis]=body.velocity[axis];
            }
            movers.push_back(m);
        }
    }
    std::vector<Contact::Wave> waves;std::vector<Contact::Extent> extents;
    const double waveHeal=settings.WaveHealSeconds(),trailHeal=settings.WaveHealSeconds(true);
    for(const auto& source:snapshot.waves) {
        if(waves.size()>=Contact::kMaxWaves)break;
        auto wave=source;
        wave.origin[0]=static_cast<float>(source.origin[0]-eyeX);wave.origin[1]=static_cast<float>(source.origin[1]-eyeY);
        float low[2],high[2];Contact::WaveBounds(wave,low,high);
        extents.push_back({{wave.origin[0]+low[0],wave.origin[1]+low[1]},{wave.origin[0]+high[0],wave.origin[1]+high[1]},wave.trail>0.5f?trailHeal:waveHeal});
        waves.push_back(wave);
    }
    const float recovery=std::max(settings.recovery,1.0f);
    const double healSeconds=settings.HealSeconds();
    auto plan=planner_.Next(eyeX,eyeY,boxes,snapshot.deltaSeconds,recovery,healSeconds,extents);
    auto& update=plan.update;update.edgeSoftness=settings.edgeSoftness;update.minFootprint=settings.minFootprint;update.wakeSpread=settings.wakeSpread;
    update.waveCount=static_cast<std::uint32_t>(waves.size());
    const auto window=Contact::PushWindowAt(eyeX,eyeY);
    Contact::PushConstants push;
    if(pushOn) {
        constexpr auto n=static_cast<std::int64_t>(Contact::kPushTexels);
        const std::int64_t moved[2]{static_cast<std::int64_t>(window.windowMin[0])-pushFrame_.windowMin[0],static_cast<std::int64_t>(window.windowMin[1])-pushFrame_.windowMin[1]};
        const bool reset=!pushFrame_.valid||std::abs(moved[0])>=n||std::abs(moved[1])>=n;
        push.posOffset[0]=window.posOffset[0];push.posOffset[1]=window.posOffset[1];
        push.windowTexel[0]=Contact::PushTexel(window.windowMin[0]);push.windowTexel[1]=Contact::PushTexel(window.windowMin[1]);
        push.reset=reset?1:0;push.shift[0]=reset?0:static_cast<std::int32_t>(moved[0]);push.shift[1]=reset?0:static_cast<std::int32_t>(moved[1]);
        push.timeDelta=pushDelta;push.boxCount=static_cast<std::uint32_t>(pushBoxes.size());
        push.steps=std::clamp(static_cast<std::uint32_t>(std::ceil(pushDelta/Contact::kPushStep-1e-3f)),1u,Contact::kPushMaxSteps);
        const auto spring=Contact::SpringFor(settings.pushWobble,settings.pushSpread);
        push.stiffness=spring.stiffness;push.damping=spring.damping;push.holdStiffness=spring.holdStiffness;push.holdDamping=spring.holdDamping;push.coupling=spring.coupling;
        push.reach=std::max(settings.pushReach,0.0f);push.minFootprint=settings.minFootprint;
        pushPrevUsable_=!reset;
    }
    const bool pressing=!plan.tiles.empty();
    if(pressing||pushOn) {
        auto upload=[&](ID3D11Buffer* buffer,const void* data,std::size_t bytes) {
            if(!bytes)return true;
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(context->Map(buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return false;
            std::memcpy(mapped.pData,data,bytes);context->Unmap(buffer,0);return true;
        };
        if(!upload(boxes_.Get(),boxes.data(),boxes.size()*sizeof(Contact::Box))||!upload(shapes_.Get(),shapes.data(),shapes.size()*sizeof(float))||
           !upload(waves_.Get(),waves.data(),waves.size()*sizeof(Contact::Wave))||!upload(movers_.Get(),movers.data(),movers.size()*sizeof(Contact::Mover))||
           !upload(tiles_.Get(),plan.tiles.data(),plan.tiles.size()*4)||!upload(constants_.Get(),&update,sizeof(update))||
           (pushOn&&(!upload(pushBoxes_.Get(),pushBoxes.data(),pushBoxes.size()*sizeof(Contact::PushBox))||!upload(pushConstants_.Get(),&push,sizeof(push))))) {
            error="NMN contact: an upload failed";planner_.Reset();pushFrame_.valid=false;pushPrevUsable_=false;return false;
        }
        auto& timer=timers_[nextTimer_];const bool timed=timer.disjoint&&!timer.pending;
        if(timed) {context->Begin(timer.disjoint.Get());context->End(timer.begin.Get());}
        if(pressing) {
            ID3D11ShaderResourceView* srvs[4]{boxesSrv_.Get(),shapesSrv_.Get(),tilesSrv_.Get(),wavesSrv_.Get()};
            ID3D11UnorderedAccessView* uavs[2]{cellsUav_.Get(),activeUav_.Get()};
            ID3D11Buffer* cb=constants_.Get();
            context->CSSetShader(shader_.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);
            context->CSSetShaderResources(0,4,srvs);context->CSSetUnorderedAccessViews(0,2,uavs,nullptr);
            context->Dispatch(static_cast<UINT>(plan.tiles.size()),1,1);
            ID3D11ShaderResourceView* noSrv[4]{};ID3D11UnorderedAccessView* noUav[2]{};
            context->CSSetUnorderedAccessViews(0,2,noUav,nullptr);context->CSSetShaderResources(0,4,noSrv);
            moverCount_=static_cast<std::uint32_t>(movers.size());
        }
        if(pushOn) {
            ID3D11ShaderResourceView* srvs[3]{pushBoxesSrv_.Get(),shapesSrv_.Get(),pushSrv_[pushCurrent_].Get()};
            ID3D11UnorderedAccessView* uav=pushUav_[1-pushCurrent_].Get();
            ID3D11Buffer* cb=pushConstants_.Get();
            context->CSSetShader(pushShader_.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);
            context->CSSetShaderResources(0,3,srvs);context->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
            context->Dispatch(Contact::kPushTexels/8,Contact::kPushTexels/8,1);
            ID3D11ShaderResourceView* noSrv[3]{};ID3D11UnorderedAccessView* noUav=nullptr;
            context->CSSetUnorderedAccessViews(0,1,&noUav,nullptr);context->CSSetShaderResources(0,3,noSrv);
            pushCurrent_=1-pushCurrent_;
            pushFrame_.uvOrigin[0]=window.uvOrigin[0];pushFrame_.uvOrigin[1]=window.uvOrigin[1];
            pushFrame_.windowMin[0]=window.windowMin[0];pushFrame_.windowMin[1]=window.windowMin[1];
            pushFrame_.world=static_cast<float>(Contact::kPushTexels)*Contact::kPushCellSize;pushFrame_.reach=Contact::PushReach();pushFrame_.valid=true;
            ++stats_.pushUpdates;stats_.pushBoxes+=pushBoxes.size();
        }
        if(timed) {context->End(timer.end.Get());context->End(timer.disjoint.Get());timer.pending=true;nextTimer_=(nextTimer_+1)%static_cast<unsigned>(timers_.size());}
    }
    if(!pushOn) {pushFrame_.valid=false;pushPrevUsable_=false;}
    frame_.posOffset[0]=update.posOffset[0];frame_.posOffset[1]=update.posOffset[1];
    frame_.arrayOrigin[0]=update.arrayOrigin[0];frame_.arrayOrigin[1]=update.arrayOrigin[1];
    frame_.eye[0]=snapshot.anchor[0];frame_.eye[1]=snapshot.anchor[1];frame_.eye[2]=snapshot.anchor[2];
    frame_.world=layout_.WorldSize();frame_.texels=layout_.texels;frame_.valid=true;
    ++stats_.updates;stats_.tiles+=plan.tiles.size();stats_.boxes+=update.boxCount;stats_.shapes+=shapes.size()/4;stats_.waves+=waves.size();
    return true;
}
}
