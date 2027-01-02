// SPDX-License-Identifier: GPL-3.0-only
#include "GrassSelection.h"
#include "FarObjects.h"
#include "ContactGpu.h"
#include "MarksGpu.h"
#include "BloodGpu.h"
#include "StateGuard.h"
#include "ContextSpy.h"
#include "GrassWind.h"
#include "GroundPatch.h"
#include "PlantFile.h"
#include "GrassView.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <tuple>
#include <unordered_map>
#include <chrono>
#include <dxgi.h>

using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {Require(SUCCEEDED(hr),"selection test HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
void CheckComputeSlots(ID3D11Device* device,ID3D11DeviceContext* context) {
    constexpr UINT count=28;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=count*4;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Buffer> buffer;HR(device->CreateBuffer(&desc,nullptr,&buffer));
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_UINT;srv.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;srv.Buffer.NumElements=1;
    ComPtr<ID3D11ShaderResourceView> views[count];
    ID3D11ShaderResourceView* before[count]{},*empty[count]{};
    for(UINT i=0;i<count;++i) {
        srv.Buffer.FirstElement=i;HR(device->CreateShaderResourceView(buffer.Get(),&srv,&views[i]));before[i]=views[i].Get();
    }
    const ContextSpy spy(context);
    context->CSSetShaderResources(0,count,before);
    {
        StateGuard guard(context);context->CSSetShaderResources(0,count,empty);
        for(UINT i=0;i<count;++i)Require(spy.HasComputeSrv(i,nullptr),"cleared compute SRV t"+std::to_string(i));
    }
    for(UINT i=0;i<count;++i)Require(spy.HasComputeSrv(i,before[i]),"StateGuard restores compute SRV t"+std::to_string(i));
    context->CSSetShaderResources(0,count,empty);
    std::cout<<"StateGuard: all 28 compute SRVs restored (t0..t27): PASS\n";
}
template<class T> std::vector<T> Read(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11Buffer* source,unsigned count) {
    if(!count)return {};
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=count*sizeof(T);desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;HR(device->CreateBuffer(&desc,nullptr,&staging));
    D3D11_BOX box{0,0,0,desc.ByteWidth,1,1};context->CopySubresourceRegion(staging.Get(),0,0,0,0,source,0,&box);
    D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
    std::vector<T> data(count);std::memcpy(data.data(),mapped.pData,desc.ByteWidth);context->Unmap(staging.Get(),0);return data;
}
auto Identity(const Blade& blade) {return std::tuple(blade.phase,blade.position.x,blade.position.y,blade.position.z);}
void Compare(std::vector<Blade> gpu,std::vector<Blade> cpu,float tolerance=0) {
    Require(gpu.size()==cpu.size(),"GPU/CPU blade count disagreement");
    auto less=[](const Blade& a,const Blade& b){return Identity(a)<Identity(b);};
    std::sort(gpu.begin(),gpu.end(),less);std::sort(cpu.begin(),cpu.end(),less);
    for(std::size_t i=0;i<gpu.size();++i) {
        const auto& a=gpu[i];const auto& b=cpu[i];
        Require(std::abs(a.position.x-b.position.x)<=tolerance&&std::abs(a.position.y-b.position.y)<=tolerance&&std::abs(a.position.z-b.position.z)<=tolerance,"GPU root identity mismatch");
        Require(std::abs(a.anchorDistance-b.anchorDistance)<0.002f,"GPU anchor-based LOD distance mismatch");
        Require(std::abs(a.heading-b.heading)<0.0002f&&std::abs(a.height-b.height)<0.0002f&&std::abs(a.width-b.width)<0.0002f&&std::abs(a.lean-b.lean)<0.0002f&&std::abs(a.phase-b.phase)<0.0002f&&std::abs(a.edge-b.edge)<0.0002f,"GPU blade appearance differs from CPU reference");
    }
}
float ContactHalf(std::uint16_t h) {
    const std::uint32_t sign=(h&0x8000u)<<16,exponent=(h>>10)&0x1F,mantissa=h&0x3FF;
    std::uint32_t bits;
    if(exponent==0)bits=sign|(mantissa?0:0);
    else if(exponent==31)bits=sign|0x7F800000u|(mantissa<<13);
    else bits=sign|((exponent+112)<<23)|(mantissa<<13);
    float value;std::memcpy(&value,&bits,4);return exponent==0&&mantissa?std::ldexp(static_cast<float>(mantissa),-24)*(sign?-1.0f:1.0f):value;
}
float FoldAngle(std::uint32_t packed) {const float x=ContactHalf(static_cast<std::uint16_t>(packed&0xFFFF)),y=ContactHalf(static_cast<std::uint16_t>(packed>>16));return std::sqrt(x*x+y*y);}
void CheckContact(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace C=NMN::Grass::Contact;
    {
        const auto layout=C::LayoutFor(256,4);
        Require(layout.texels==128&&layout.TilesPerSide()==16,"a 256-unit reach at 4-unit cells is 128 cells, 16 tiles a side");
        C::Planner planner(layout);
        auto first=planner.Next(0,0,{},0.016f,150,2);
        Require(first.tiles.size()==256&&first.update.validMargin[0]==128,"a new window lists every tile and rewrites every cell");
        C::Box box;box.minExtent[0]=box.minExtent[1]=-10;box.maxExtent[0]=box.maxExtent[1]=10;
        auto pressed=planner.Next(0,0,{box},0.016f,150,2);
        Require(!pressed.tiles.empty()&&pressed.tiles.size()<=16&&planner.Healing()==pressed.tiles.size(),"a body lists only the tiles under it, and they start healing");
        auto later=planner.Next(0,0,{},1.0f,150,2);
        Require(later.tiles.size()==pressed.tiles.size(),"healing tiles stay listed with nothing on them");
        auto settled=planner.Next(0,0,{},2.0f,150,2);
        Require(settled.tiles.size()==pressed.tiles.size()&&planner.Healing()==0&&std::all_of(settled.tiles.begin(),settled.tiles.end(),[](std::uint32_t t){return (t>>16)&1;}),"healed tiles are settled once, then dropped");
        Require(planner.Next(0,0,{},0.016f,150,2).tiles.empty(),"a still, healed window updates nothing");
        Require(planner.Next(12,0,{},0.016f,150,2).tiles.size()==16,"moving one tile's width lists one new column of tiles");
        const auto waved=planner.Next(12,0,{},0.016f,150,2,{C::Extent{{-10,-10},{10,10},0.5}});
        Require(!waved.tiles.empty()&&waved.tiles.size()<=16,"a wave's square lists the tiles under it");
        const auto waveSettled=planner.Next(12,0,{},1.0f,150,2);
        Require(waveSettled.tiles.size()==waved.tiles.size()&&std::all_of(waveSettled.tiles.begin(),waveSettled.tiles.end(),[](std::uint32_t t){return (t>>16)&1;}),"a wave's tiles settle after its heal time");
    }
    {
        Require(C::BlastStrength(10,1)==0&&std::abs(C::BlastStrength(60,1)-std::sqrt(0.5f))<1e-4f&&C::BlastStrength(240,1)==1,"blast strength: none below force 16, a fireball's 60 at 0.71, a rune's 240 full");
        Require(C::ConeStrength(2,1)==0&&std::abs(C::ConeStrength(50,1)-std::sqrt(50.0f/85))<1e-4f&&C::ConeStrength(85,1)==1,"cone strength: Unrelenting Force's 85 full");
        const auto front=C::FrontFor(320);
        Require(std::abs(front.reach-416)<1e-3f&&std::abs(front.seconds-(0.2f+416.0f/3000))<1e-4f,"a 320-unit blast's front runs to 416 units");
        Require(C::FrontAt(front,0)==0&&std::abs(C::FrontAt(front,front.seconds*0.25f)-208)<1e-2f&&C::FrontAt(front,10)==front.reach,"the front is half way at a quarter of its time");
        Require(C::BlastHeightFade(10,320)==1&&C::BlastHeightFade(32+240,320)==0,"a blast three quarters of its radius up pushes nothing");
        C::Wave cone;cone.axis[0]=1;cone.width=16;cone.spread=0.25f;cone.band[0]=100;cone.band[1]=200;
        float low[2],high[2];C::WaveBounds(cone,low,high);
        Require(std::abs(low[0]-100)<1e-3f&&std::abs(high[0]-200)<1e-3f&&std::abs(high[1]-66)<1e-3f&&std::abs(low[1]+66)<1e-3f,"a cone's band covers its trapezoid");
        Require(C::WakeRadius(true,0.5f)==16&&C::WakeRadius(false,10)==25&&C::WakeRadius(false,1)==16,"wake widths: arrows 16, a bolt 2.5 x its radius, at least 16");
        Require(std::abs(C::WakeStrength(false,0,1)-0.85f)<1e-5f&&C::WakeStrength(false,C::kWakeReach,1)==0&&std::abs(C::WakeStrength(true,32,1)-0.35f)<1e-5f,"a wake pushes hardest on the grass and nothing 64 units over it");
        const auto capsule=C::Capsule(0,0,0,100,12,0.5f);
        Require(capsule.Cone()&&capsule.axis[1]==1&&capsule.band[1]==106&&capsule.width==12&&capsule.spread==0,"a wake is a band from where the bolt was to where it is");
        {
            struct At {bool air;float z;};
            auto land=[](std::initializer_list<At> path,float& drop) {
                C::LandingTrack t;bool landed=false;drop=-1;
                for(const auto& point:path)landed=t.Step(point.air,point.z,0.1f,drop)||landed;
                return landed;
            };
            float drop{};
            Require(land({{false,0},{true,30},{true,60},{true,76},{true,70},{true,50},{true,20},{true,5},{false,0}},drop)&&std::abs(drop-76)<1e-3f,"a jump lands from its top ("+std::to_string(drop)+")");
            Require(std::abs(C::LandingStrength(drop,1)-std::sqrt(76.0f/400))<1e-4f&&C::LandingStrength(drop,0)==0,"a vanilla jump lands at 0.44, none at strength 0");
            Require(!land({{false,0},{true,-20},{false,-40}},drop),"a moment in the air (running down a slope) is no landing");
            Require(land({{false,0},{true,-5},{true,-8},{true,-12},{true,-15},{false,-20}},drop)&&C::LandingStrength(drop,1)==0,"a step down is too short a drop");
            Require(land({{false,600},{true,500},{true,400},{true,300},{true,100},{false,0}},drop)&&C::LandingStrength(drop,1)==1,"a fall of 600 units lands in full");
            Require(std::abs(C::LandingRadius(80,0.5f)-56)<1e-3f&&std::abs(C::LandingRadius(150,0.41f)-97.44f)<0.01f&&C::LandingRadius(0,1)==C::kLandMinRadius&&C::LandingRadius(1000,1)==C::kLandMaxRadius,"the ring by the body's size and the drop, 48 to 512 units");
            Require(std::abs(C::BluntRadius(60)-7.2f)<1e-4f&&C::BluntRadius(10)==6&&C::BluntRadius(200)==16,"a weapon's head is 12% of its length, 6 to 16 units");
        }
        Require(C::ImpactRadius(C::Shot::Arrow,0.5f)==40&&C::ImpactRadius(C::Shot::Other,50)==300&&C::ImpactStrength(C::Shot::Arrow,1)==0.5f,"strikes: an arrow 40 units at 0.5, a rune six times its radius");
        Require(C::DownwashStrength(false,0,1)==1&&std::abs(C::DownwashStrength(true,768,1)-0.25f)<1e-5f&&C::DownwashStrength(false,C::kDownwashHeight,1)==0,"downwash: full below a hovering dragon, half gliding, none from 1,536 up");
    }
    std::string error;
    NMN::Grass::ContactGpu field;C::Settings settings;settings.trailHeight=1;settings.splay=0;
    Require(field.Create(device,C::LayoutFor(settings.range,settings.cellSize),error),error);
    auto snapshot=[&](std::uint64_t id,bool body,float dt) {
        C::Snapshot s;s.id=id;s.deltaSeconds=dt;
        if(body) {s.shapes.push_back({100,0,20,20});C::Body b;b.first=0;b.count=1;b.groundZ=0;b.widthScale=settings.widthScale;b.footprintCap=settings.footprintCap;s.bodies.push_back(b);}
        return s;
    };
    {NMN::Grass::StateGuard guard(context);Require(field.Update(context,snapshot(1,true,0.016f),settings,error),error);}
    Require(field.Frame().valid&&field.Cells()&&field.Active(),"the field is ready after its first update");
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;
    World world(limits);world.Reset(1);
    Root roots[]{{{100,0,0},11},{{400,0,0},12}};
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    View view;
    auto run=[&](bool on) {
        const auto& f=field.Frame();
        const float a[4]{f.posOffset[0],f.posOffset[1],f.world,static_cast<float>(f.texels)},b[4]{f.eye[0],f.eye[1],f.eye[2],on?1.0f:0.0f};
        const float c[4]{settings.depth,settings.recovery,settings.lay,0.016f},d[4]{settings.sway,settings.swayCycles,settings.swaySeconds,0.85f};
        const std::uint32_t origin[4]{f.arrayOrigin[0],f.arrayOrigin[1],f.texels,0};
        const float e[4]{settings.trailSeconds,settings.trailHeight,settings.splay,settings.fatigueSeconds};
        selection.SetContact(field.Cells(),field.Active(),field.Movers(),a,b,c,d,origin,e);
        Require(selection.Run(context,view,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        return std::pair{stats,blades};
    };
    auto worst=[](const std::vector<Blade>& blades,float x) {float angle=0;for(const auto& b:blades)if(std::abs(b.position.x-x)<1)angle=std::max(angle,FoldAngle(b.press));return angle;};
    const auto [off,still]=run(false);
    Require(off.pressedBlades==0&&worst(still,100)==0,"with contact off nothing is pressed");
    const auto [onStats,pressed]=run(true);
    Require(onStats.pressedBlades>0&&worst(pressed,100)>1.3f,"the blade under the body lies down (fold "+std::to_string(worst(pressed,100))+")");
    Require(worst(pressed,400)==0,"a blade 300 units off stands");
    for(std::uint64_t id=2;id<7;++id) {NMN::Grass::StateGuard guard(context);Require(field.Update(context,snapshot(id,false,0.1f),settings,error),error);}
    const auto [healedStats,healed]=run(true);
    Require(worst(healed,100)<0.2f,"half a second after the body has gone the blade stands again (fold "+std::to_string(worst(healed,100))+")");
    settings.trailHeight=0.5f;settings.trailSeconds=2;
    const auto [trailStats,trailing]=run(true);
    Require(std::abs(worst(trailing,100)-1.0472f)<0.05f,"a trail holds trampled grass at half its height (fold "+std::to_string(worst(trailing,100))+")");
    for(std::uint64_t id=7;id<20;++id) {NMN::Grass::StateGuard guard(context);Require(field.Update(context,snapshot(id,false,0.5f),settings,error),error);}
    const auto [fadedStats,faded]=run(true);
    Require(worst(faded,100)<0.05f,"the trail has faded after the trail's time (fold "+std::to_string(worst(faded,100))+")");
    settings.trailHeight=1;settings.splay=16;
    {NMN::Grass::StateGuard guard(context);Require(field.Update(context,snapshot(30,true,0.016f),settings,error),error);}
    World edge(limits);edge.Reset(1);Root edgeRoot[]{{{110,0,0},21}};edge.Insert(1,edgeRoot,{});
    Require(selection.Upload(context,edge.Capture(),error),error);
    const auto [edgeStats,parted]=run(true);
    float outward=0,moved=0;
    for(const auto& b:parted) {
        moved=std::max(moved,std::abs(b.position.x-110));
        const float x=ContactHalf(static_cast<std::uint16_t>(b.press&0xFFFF));outward=std::max(outward,x);
    }
    Require(moved<0.01f&&outward>0.1f,"a blade on the edge of a press leans out of it and stays rooted (lean "+std::to_string(outward)+", moved "+std::to_string(moved)+")");
    settings.trailHeight=0.5f;settings.trailSeconds=20;settings.splay=0;
    auto update=[&](C::Snapshot s) {NMN::Grass::StateGuard guard(context);Require(field.Update(context,s,settings,error),error);};
    auto waveSnapshot=[&](std::uint64_t id,float dt,std::vector<C::Wave> waves) {C::Snapshot s;s.id=id;s.deltaSeconds=dt;s.waves=std::move(waves);return s;};
    auto fresh=[&](std::uint64_t id) {field.Reset();update(waveSnapshot(id,0.016f,{}));};
    fresh(41);
    Require(selection.Upload(context,world.Capture(),error),error);
    C::Wave blast;blast.strength=1;blast.band[1]=150;blast.fade[0]=200;blast.fade[1]=300;
    update(waveSnapshot(42,0.016f,{blast}));
    const auto [blastStats,blasted]=run(true);
    float blastX=0;for(const auto& b:blasted)if(std::abs(b.position.x-100)<1)blastX=std::max(blastX,ContactHalf(static_cast<std::uint16_t>(b.press&0xFFFF)));
    Require(worst(blasted,100)>1.3f&&blastX>1.3f,"a blast's front lays the blade flat, away from it (fold "+std::to_string(worst(blasted,100))+", outward "+std::to_string(blastX)+")");
    Require(worst(blasted,400)==0,"a blade past the front stands");
    for(std::uint64_t id=43;id<49;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [sprungStats,sprung]=run(true);
    Require(worst(sprung,100)<0.2f,"grass a front laid down springs all the way back, with no trail (fold "+std::to_string(worst(sprung,100))+")");
    C::Wave cone;cone.origin[0]=100;cone.origin[1]=-200;cone.strength=1;cone.axis[0]=1;cone.width=16;cone.spread=0.25f;cone.band[1]=300;cone.fade[0]=1000;cone.fade[1]=2000;
    fresh(50);
    update(waveSnapshot(51,0.016f,{cone}));
    const auto [besideStats,beside]=run(true);
    Require(worst(beside,100)==0,"a cone pointing past the blade leaves it standing");
    cone.axis[0]=0;cone.axis[1]=1;
    update(waveSnapshot(52,0.016f,{cone}));
    const auto [coneStats,coned]=run(true);
    float coneY=0;for(const auto& b:coned)if(std::abs(b.position.x-100)<1)coneY=std::max(coneY,ContactHalf(static_cast<std::uint16_t>(b.press>>16)));
    Require(worst(coned,100)>1.3f&&coneY>1.3f,"a cone pointing at the blade lays it down, away from the cone's origin (fold "+std::to_string(worst(coned,100))+", along "+std::to_string(coneY)+")");
    fresh(53);
    blast.strength=0.3f;update(waveSnapshot(54,0.016f,{blast}));
    const auto [weakStats,weak]=run(true);
    Require(worst(weak,100)>0.3f&&worst(weak,100)<0.6f,"a front at strength 0.3 lays the blade 0.3 of the way (fold "+std::to_string(worst(weak,100))+")");
    fresh(55);
    update(waveSnapshot(56,0.016f,{C::Capsule(0,0,200,0,12,0.6f)}));
    const auto [wakeStats,waked]=run(true);
    float wakeX=0;for(const auto& b:waked)if(std::abs(b.position.x-100)<1)wakeX=std::max(wakeX,ContactHalf(static_cast<std::uint16_t>(b.press&0xFFFF)));
    Require(worst(waked,100)>0.6f&&wakeX>0.6f&&worst(waked,400)==0,"a wake parts the blade under the bolt's path, along it (fold "+std::to_string(worst(waked,100))+"), not one past its end");
    Require(settings.WaveHealSeconds(true)==settings.HealSeconds()&&settings.WaveHealSeconds(true)>settings.trailSeconds,"a front's trail keeps its tiles as long as a body's");
    blast.strength=1;blast.trail=1;
    fresh(83);
    update(waveSnapshot(84,0.016f,{blast}));
    for(std::uint64_t id=85;id<91;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [ringStats,ringed]=run(true);
    Require(std::abs(worst(ringed,100)-1.0472f)<0.05f&&worst(ringed,400)==0,"grass a blast laid down stays down as a trail, and none past it (fold "+std::to_string(worst(ringed,100))+")");
    blast.trail=0;
    cone.trail=1;
    fresh(57);
    update(waveSnapshot(58,0.016f,{cone}));
    for(std::uint64_t id=59;id<65;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [shoutStats,shouted]=run(true);
    Require(std::abs(worst(shouted,100)-1.0472f)<0.05f,"grass a shout laid down stays down as a trail (fold "+std::to_string(worst(shouted,100))+")");
    fresh(65);
    cone.strength=0.5f;update(waveSnapshot(66,0.016f,{cone}));
    for(std::uint64_t id=67;id<73;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [halfStats,halfShout]=run(true);
    Require(std::abs(worst(halfShout,100)-0.5236f)<0.05f,"a shout at half strength leaves half the trail (fold "+std::to_string(worst(halfShout,100))+")");
    fresh(73);
    cone.strength=1;update(waveSnapshot(74,0.016f,{cone}));
    blast.strength=0.3f;update(waveSnapshot(75,0.016f,{blast}));
    for(std::uint64_t id=76;id<82;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [crossStats,crossed]=run(true);
    Require(std::abs(worst(crossed,100)-1.0472f)<0.05f,"a weaker blast crossing a trail keeps it (fold "+std::to_string(worst(crossed,100))+")");
    cone.keep=0.1f;
    fresh(91);
    update(waveSnapshot(92,0.016f,{cone}));
    for(std::uint64_t id=93;id<99;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [flatStats,flat]=run(true);
    Require(std::abs(worst(flat,100)-1.45f)<0.02f,"grass a full shout laid down stays down as flat as grass goes (fold "+std::to_string(worst(flat,100))+")");
    fresh(99);
    cone.strength=0.5f;update(waveSnapshot(100,0.016f,{cone}));
    const auto [halfPressStats,halfPressed]=run(true);
    Require(std::abs(worst(halfPressed,100)-1.0472f)<0.05f,"a half-strength shout presses to acos(0.5) as it passes (fold "+std::to_string(worst(halfPressed,100))+")");
    for(std::uint64_t id=101;id<107;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [halfFlatStats,halfFlat]=run(true);
    Require(std::abs(worst(halfFlat,100)-std::acos(0.55f))<0.05f,"a half-strength shout's trail keeps 0.55 of the height (fold "+std::to_string(worst(halfFlat,100))+")");
    fresh(107);
    cone.strength=1;update(waveSnapshot(108,0.016f,{cone}));
    update(waveSnapshot(109,0.016f,{blast}));
    for(std::uint64_t id=110;id<116;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [shoutCrossStats,shoutCrossed]=run(true);
    Require(std::abs(worst(shoutCrossed,100)-1.45f)<0.02f,"a weaker blast crossing a shout's trail keeps the shout's (fold "+std::to_string(worst(shoutCrossed,100))+")");
    cone.keep=1;
    fresh(116);
    update(waveSnapshot(117,0.016f,{cone}));
    for(std::uint64_t id=118;id<124;++id)update(waveSnapshot(id,0.1f,{}));
    const auto [springStats,sprungShout]=run(true);
    Require(worst(sprungShout,100)<0.2f,"a shout keeping all its height springs back (fold "+std::to_string(worst(sprungShout,100))+")");
    cone.keep=-1;
    std::cout<<"Contact: planner, field update, fold under a body, standing beside it, recovery, trail, splay, blast and cone fronts, fronts' trails, landings: PASS\n";
}
void CheckPush(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace C=NMN::Grass::Contact;
    constexpr std::uint32_t n=C::kPushTexels;
    {
        const float omega=6.2831853f*C::kPushFrequency;const auto s=C::SpringFor(1,0.5f),still=C::SpringFor(0,0);
        Require(std::abs(s.stiffness-omega*omega)<1e-2f&&std::abs(s.damping/(2*omega)-1.0f/4.5f)<1e-4f&&std::abs(s.coupling-0.5f*s.stiffness)<1e-3f,"the free spring swings at 1.4 Hz with a damping ratio of 0.22 at wobble 1");
        Require(std::abs(still.damping/(2*omega)-1)<1e-4f&&still.coupling==0&&std::abs(still.holdDamping/(2*std::sqrt(still.holdStiffness))-C::kPushHoldDamping)<1e-4f,"wobble 0 is critically damped and spread 0 pulls on nothing");
        const auto w=C::PushWindowAt(-1000.4,59.0);
        Require(w.windowMin[0]==-339&&w.windowMin[1]==10-172&&std::abs(w.posOffset[0]+1033.6f)<1e-3f&&std::abs(w.posOffset[1]+1031.0f)<1e-3f&&std::abs(w.uvOrigin[0]-0.515310f)<1e-5f,
            "the push window sits on the eye's cell (min "+std::to_string(w.windowMin[0])+", offset "+std::to_string(w.posOffset[0])+", uv "+std::to_string(w.uvOrigin[0])+")");
        Require(C::PushTexel(-1)==n-1&&C::PushTexel(n)==0&&C::PushTexel(-static_cast<std::int64_t>(n)*5-2)==n-2&&C::PushReach()==1020,"world cells wrap onto the texels; grass reads 1,020 units out");
    }
    std::string error;
    ContactGpu field;C::Settings settings;settings.trailHeight=1;settings.splay=0;
    Require(field.Create(device,C::LayoutFor(settings.range,settings.cellSize),error),error);
    std::uint64_t id=1;
    struct Mover2 {float x,y,vx,vy;bool living=true;};
    auto snapshot=[&](float dt,float eyeX,std::vector<Mover2> bodies) {
        C::Snapshot s;s.id=id++;s.deltaSeconds=dt;s.anchor[0]=eyeX;
        for(const auto& b:bodies) {
            C::Body body;body.first=static_cast<std::uint32_t>(s.shapes.size());body.count=1;body.groundZ=0;body.widthScale=settings.widthScale;body.footprintCap=settings.footprintCap;
            body.living=b.living;body.velocity[0]=b.vx;body.velocity[1]=b.vy;
            s.shapes.push_back({b.x,b.y,20,20});s.bodies.push_back(body);
        }
        return s;
    };
    auto step=[&](C::Snapshot s) {NMN::Grass::StateGuard guard(context);Require(field.Update(context,s,settings,error),error);};
    using Cells=std::vector<std::array<float,4>>;
    auto readPush=[&]() {
        auto* texture=field.PushTexture();Require(texture!=nullptr,"the push field is ready after an update");
        D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;
        ComPtr<ID3D11Texture2D> staging;HR(device->CreateTexture2D(&desc,nullptr,&staging));
        context->CopyResource(staging.Get(),texture);
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        Cells cells(static_cast<std::size_t>(n)*n);
        for(std::uint32_t y=0;y<n;++y) {
            const auto* row=reinterpret_cast<const std::uint16_t*>(static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(y)*mapped.RowPitch);
            for(std::uint32_t x=0;x<n;++x)for(int c=0;c<4;++c)cells[static_cast<std::size_t>(y)*n+x][c]=ContactHalf(row[x*4+c]);
        }
        context->Unmap(staging.Get(),0);return cells;
    };
    auto at=[&](const Cells& cells,double x,double y) {
        const auto tx=C::PushTexel(static_cast<std::int64_t>(std::floor(x/C::kPushCellSize))),ty=C::PushTexel(static_cast<std::int64_t>(std::floor(y/C::kPushCellSize)));
        return cells[static_cast<std::size_t>(ty)*n+tx];
    };
    auto str=[](float v){return std::to_string(v);};
    const std::vector<Mover2> walker{{100,0,200,0}};
    for(int i=0;i<30;++i)step(snapshot(1.0f/60,0,walker));
    const auto pushed=readPush();
    const auto ahead=at(pushed,128,0),beside=at(pushed,100,30),behind=at(pushed,64,0),distant=at(pushed,400,0);
    Require(ahead[0]>0.3f&&std::abs(ahead[1])<0.5f*ahead[0],"the grass ahead of a walking body leans forward ("+str(ahead[0])+", "+str(ahead[1])+")");
    Require(beside[1]>0.15f&&beside[0]>0.03f,"the grass beside it leans out and forward ("+str(beside[0])+", "+str(beside[1])+")");
    Require(behind[0]<-0.05f,"the grass behind it leans back out of its way ("+str(behind[0])+")");
    Require(distant[0]==0&&distant[1]==0&&distant[2]==0&&distant[3]==0,"the grass 300 units off is at rest");
    auto release=[&](float wobble) {
        settings.pushWobble=wobble;field.Reset();
        for(int i=0;i<30;++i)step(snapshot(1.0f/60,0,walker));
        const float start=at(readPush(),100,30)[1];float least=start;
        for(int i=0;i<90;++i) {step(snapshot(1.0f/30,0,{}));least=std::min(least,at(readPush(),100,30)[1]);}
        const auto end=at(readPush(),100,30);
        return std::tuple{start,least,std::sqrt(end[0]*end[0]+end[1]*end[1])};
    };
    {
        const auto [start,least,left]=release(1);
        Require(start>0.15f&&least<-0.1f*start&&left<0.02f,"released grass swings back past upright and settles in 3 s (from "+str(start)+" to "+str(least)+", "+str(left)+" left)");
        const auto [calmStart,calmLeast,calmLeft]=release(0);
        Require(calmLeast>-0.05f*calmStart&&calmLeft<0.02f,"at wobble 0 it settles without swinging back (least "+str(calmLeast)+")");
        settings.pushWobble=1;
    }
    auto spreadCount=[&](float spread,float& farthest) {
        settings.pushSpread=spread;field.Reset();
        for(int i=0;i<30;++i)step(snapshot(1.0f/60,0,{{100,0,0,0}}));
        const auto cells=readPush();const auto window=C::PushWindowAt(0,0);
        unsigned count=0;farthest=0;
        for(std::uint32_t ty=0;ty<n;++ty)for(std::uint32_t tx=0;tx<n;++tx) {
            const auto& c=cells[static_cast<std::size_t>(ty)*n+tx];
            if(c[0]*c[0]+c[1]*c[1]<=1e-6f)continue;
            ++count;
            const auto cx=window.windowMin[0]+static_cast<std::int64_t>((tx+n-C::PushTexel(window.windowMin[0]))%n),cy=window.windowMin[1]+static_cast<std::int64_t>((ty+n-C::PushTexel(window.windowMin[1]))%n);
            farthest=std::max(farthest,static_cast<float>(std::hypot((cx+0.5)*C::kPushCellSize-100,(cy+0.5)*C::kPushCellSize)));
        }
        return count;
    };
    {
        float tight=0,loose=0;
        const unsigned alone=spreadCount(0,tight),spread=spreadCount(2,loose);
        const float reach=C::FootprintRadius(20,settings.widthScale,settings.footprintCap,settings.minFootprint)+settings.pushReach;
        Require(tight<=reach+5&&spread>alone&&loose>tight,"the neighbours' pull carries the push past its reach ("+std::to_string(alone)+" cells out to "+str(tight)+" alone, "+std::to_string(spread)+" out to "+str(loose)+" spread)");
        settings.pushSpread=0.5f;
    }
    {
        field.Reset();
        const std::vector<Mover2> two{{100,0,0,0},{-1000,0,0,0}};
        for(int i=0;i<30;++i)step(snapshot(1.0f/60,0,two));
        const auto before=readPush();
        const float kept=at(before,100,30)[1],left=at(before,-1000,30)[1];
        step(snapshot(1.0f/60,60,two));
        const auto after=readPush();
        Require(left>0.1f&&std::abs(at(after,100,30)[1]-kept)<0.05f,"a cell keeps its push as the window scrolls ("+str(kept)+" to "+str(at(after,100,30)[1])+")");
        const auto fresh=at(after,-1000+static_cast<double>(n)*C::kPushCellSize,30);
        Require(fresh[0]==0&&fresh[1]==0&&fresh[2]==0&&fresh[3]==0,"a cell the window scrolls onto starts at rest, not with the push of the one that left");
        step(snapshot(1.0f/60,50000,{}));
        const auto jumped=readPush();
        Require(std::all_of(jumped.begin(),jumped.end(),[](const std::array<float,4>& c){return c[0]==0&&c[1]==0&&c[2]==0&&c[3]==0;}),"a jump past the window starts every cell at rest");
    }
    {
        auto head=[&](float push) {
            C::Snapshot s;s.id=id++;s.deltaSeconds=1.0f/60;
            C::Body body;body.first=0;body.count=0;body.pushCount=2;body.groundZ=0;body.widthScale=1;body.footprintCap=C::kBluntFootprintCap;
            body.living=true;body.velocity[1]=800;body.push=push;
            s.shapes.push_back({300,0,20,8});s.shapes.push_back({300,-10,20,8});s.bodies.push_back(body);
            return s;
        };
        field.Reset();
        const auto boxes=field.Stats().boxes,pushBoxes=field.Stats().pushBoxes;
        for(int i=0;i<8;++i)step(head(1));
        const auto swung=readPush();
        const auto lead=at(swung,300,24),side=at(swung,324,0);
        Require(lead[1]>0.2f,"the grass ahead of a swung mace's head leans along its swing ("+str(lead[0])+", "+str(lead[1])+")");
        Require(side[0]>0.05f,"the grass beside it leans out of its way ("+str(side[0])+", "+str(side[1])+")");
        Require(field.Stats().boxes==boxes&&field.Stats().pushBoxes==pushBoxes+8,"the head pushes and presses nothing");
        field.Reset();
        for(int i=0;i<8;++i)step(head(0));
        const auto still=readPush();
        Require(at(still,300,24)[1]==0&&at(still,324,0)[0]==0,"at strength 0 the head moves nothing");
    }
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;
    Selection selection;Require(selection.Create(device,limits,error),error);
    View view;
    auto run=[&](bool pushOn,float mess) {
        const auto& f=field.Frame();
        const float a[4]{f.posOffset[0],f.posOffset[1],f.world,static_cast<float>(f.texels)},b[4]{f.eye[0],f.eye[1],f.eye[2],1};
        const float c[4]{settings.depth,settings.recovery,settings.lay,1.0f/60},d[4]{settings.sway,settings.swayCycles,settings.swaySeconds,0.85f};
        const std::uint32_t origin[4]{f.arrayOrigin[0],f.arrayOrigin[1],f.texels,0};
        const float e[4]{settings.trailSeconds,settings.trailHeight,settings.splay,settings.fatigueSeconds};
        selection.SetContact(field.Cells(),field.Active(),field.Movers(),a,b,c,d,origin,e);
        const auto& p=field.Push();
        const float pa[4]{p.uvOrigin[0],p.uvOrigin[1],1.0f/p.world,1},pb[4]{p.reach,C::kPlantPushShare,mess,0};
        selection.SetPush(pushOn?field.PushNow():nullptr,pushOn?field.PushPrev():nullptr,pa,pb);
        Require(selection.Run(context,view,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        return Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
    };
    auto half2=[](std::uint32_t packed){return std::array<float,2>{ContactHalf(static_cast<std::uint16_t>(packed&0xFFFF)),ContactHalf(static_cast<std::uint16_t>(packed>>16))};};
    {
        field.Reset();
        for(int i=0;i<30;++i)step(snapshot(1.0f/60,0,walker));
        World world(limits);world.Reset(1);Root roots[]{{{100,36,0},31}};world.Insert(1,roots,{});
        Require(selection.Upload(context,world.Capture(),error),error);
        const auto off=run(false,0),on=run(true,0);
        Require(!on.empty()&&on.size()==off.size(),"the blades beside the walker are drawn");
        float least=1e9f,most=0;
        for(std::size_t i=0;i<on.size();++i) {
            const float gain=half2(on[i].press)[1]-half2(off[i].press)[1];least=std::min(least,gain);most=std::max(most,std::abs(half2(off[i].press)[1]));
        }
        Require(least>0.08f&&most<1e-3f,"grass beside a walking body tips out of its way with the push and stands without it (least "+str(least)+", without "+str(most)+")");
    }
    {
        field.Reset();
        step(snapshot(1.0f/60,0,{{100,0,0,0,false}}));
        World world(limits);world.Reset(1);
        std::vector<Root> roots;
        for(int y=-3;y<=3;++y)for(int x=-3;x<=3;++x)roots.push_back(Root{{100.0f+x*4.0f,y*4.0f,0},static_cast<std::uint32_t>(1000+roots.size()*7)});
        world.Insert(1,roots,{});
        Require(selection.Upload(context,world.Capture(),error),error);
        const auto plain=run(false,0),messy=run(false,1);
        Require(plain.size()==messy.size()&&plain.size()>=150,"the trampled patch is drawn");
        unsigned counted=0,halved=0;float turned=0,widest=0,lowest=1e9f,highest=0;
        for(std::size_t i=0;i<plain.size();++i) {
            const auto a=half2(plain[i].press),b=half2(messy[i].press);
            const float la=std::hypot(a[0],a[1]),lb=std::hypot(b[0],b[1]);
            if(la<0.5f)continue;
            ++counted;
            const float turn=std::abs(std::atan2(a[0]*b[1]-a[1]*b[0],a[0]*b[0]+a[1]*b[1]));turned+=turn;widest=std::max(widest,turn);
            const float ratio=lb/la;lowest=std::min(lowest,ratio);highest=std::max(highest,ratio);
            if(ratio<0.7f)++halved;
        }
        Require(counted>=100,"most of the patch is trampled ("+std::to_string(counted)+")");
        const float share=static_cast<float>(halved)/static_cast<float>(counted),mean=turned/static_cast<float>(counted);
        Require(widest<0.62f&&mean>0.15f&&mean<0.45f,"trampled blades lie up to 35 degrees off the plain fold (mean "+str(mean)+", widest "+str(widest)+")");
        Require(share>0.04f&&share<0.35f&&lowest>0.53f&&highest<1.001f,"about 15% of them lie only half down ("+str(share)+", ratios "+str(lowest)+" to "+str(highest)+")");
    }
    std::cout<<"Push: springs, window, a walker's push ahead, beside and behind, swing back and settle, spread, scrolling, a blunt swing's head, grass reads it, messier trampling: PASS\n";
}
void CheckMarks(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace M=NMN::Grass::Marks;
    {
        const auto t=M::UnpackTint(M::PackTint(-0.5f,0.25f,0.6f,1.0f,true));
        Require(std::abs(t.patchX+0.5f)<0.01f&&std::abs(t.patchY-0.25f)<0.01f&&std::abs(t.burn-0.6f)<0.005f&&t.ember==1&&t.marked,"the tint packs the patches, the burn, the embers and the mark");
        Require(!M::UnpackTint(M::PackTint(1,1,1,1,false)).marked,"an unmarked tint keeps its top bit clear");
        const auto regrow=M::RegrowTicks(100);
        Require(M::BurnLeft(M::BurnEnd(16,1,regrow),16,regrow)==1&&std::abs(M::BurnLeft(M::BurnEnd(16,1,regrow),16+regrow/2,regrow)-0.5f)<1e-3f&&M::BurnLeft(M::BurnEnd(16,0.5f,regrow),16+regrow/2,regrow)==0,
            "a burn grows back evenly: a full one half way after half the time, a half one by then");
        Require(M::Char(0.5f)==1&&M::Char(0)==0&&std::abs(M::Char(0.25f)-0.5f)<1e-6f,"grass stays charred until half the burn has grown back");
        double corner[2];M::WindowFor(10000,-3000,corner);
        Require(std::abs(10000-corner[0]-0.5*M::kSpan)<=0.5*M::kSnap&&std::abs(-3000-corner[1]-0.5*M::kSpan)<=0.5*M::kSnap&&std::fmod(corner[0],M::kSnap)==0,"the window's corner is snapped, the player within half a step of its middle");
        M::Store store;
        store.Add({0,0,100,0.3f},16,regrow);store.Add({20,0,100,0.3f},18,regrow);
        Require(store.All().size()==1&&std::abs(store.All()[0].strength-0.6f)<0.01f,"a burn next to a fresh one deepens it");
        store.Add({1000,0,100,0.5f},20,regrow);
        Require(store.All().size()==2,"a burn far off is its own");
        bool rebuild=false;auto fresh=store.TakeFresh(rebuild);
        Require(rebuild&&fresh.size()==2,"the first take draws every burn");
        store.Add({1000,0,100,0.2f},22,regrow);rebuild=false;fresh=store.TakeFresh(rebuild);
        Require(!rebuild&&fresh.size()==1&&std::abs(fresh[0].strength-0.7f)<0.01f,"later takes hand over only the new and deepened burns");
        store.Prune(22+regrow,regrow);
        Require(store.All().empty(),"burns grown back are forgotten");
        store.Add({0,0,100,0.8f,0,1,1},100,regrow);store.Add({10,0,100,0.5f,0,2,2},100,regrow);
        Require(store.All().size()==2,"a burn in another worldspace never deepens one here");
        store.Age(regrow/2,100,regrow);
        Require(store.All().size()==1&&store.All()[0].space==1,"half the regrowth gone by: the half burn has grown back, the other has 0.3 left");
        const auto saved=store.Save(100,regrow);
        Require(saved.size()==1&&std::abs(saved[0].left-0.3f)<0.01f,"the co-save keeps what is left (0.3)");
        M::Store loaded;loaded.Restore(saved,5000,regrow);
        Require(loaded.All().size()==1&&std::abs(M::BurnLeft(M::BurnEnd(loaded.All()[0].start,loaded.All()[0].strength,regrow),5000,regrow)-0.3f)<0.01f&&5000-loaded.All()[0].start>=M::kEmberSeconds*M::kTicksPerSecond,
            "a load restores it with as much left, from the new clock, its embers out");
    }
    std::string error;
    MarksGpu marks;Require(marks.Create(device,error),error);
    M::Store store;const auto regrow=M::RegrowTicks(300);const auto now=M::Ticks(10);
    M::Burn burn;burn.x=100;burn.y=0;burn.radius=64;burn.strength=1;burn.seed=7;store.Add(burn,now,regrow);
    M::Burn elsewhere=burn;elsewhere.x=400;elsewhere.space=99;store.Add(elsewhere,now,regrow);
    {NMN::Grass::StateGuard guard(context);Require(marks.Update(context,store,0,0,0,regrow,error),error);}
    Require(marks.Frame().valid&&marks.End()&&marks.Start(),"the layer is ready after its first update");
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=8;limits.farBlades=8;
    World world(limits);world.Reset(1);
    Root roots[]{{{100,0,0},11},{{400,0,0},12}};
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    View view;
    struct At {unsigned count{};float tallest{},burn{1},ember{1},unburnt{};};
    auto run=[&](bool on,std::uint32_t at) {
        float a[4];std::uint32_t t[4];marks.Constants(at,regrow,a,t);
        selection.SetMarks(on?marks.End():nullptr,on?marks.Start():nullptr,a,t);
        Require(selection.Run(context,view,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        At inside,beside;
        for(const auto& b:blades) {
            auto& r=std::abs(b.position.x-100)<40?inside:beside;const auto tint=Marks::UnpackTint(b.tint);
            ++r.count;r.tallest=std::max(r.tallest,b.height);r.burn=std::min(r.burn,tint.burn);r.ember=std::min(r.ember,tint.ember);r.unburnt=std::max(r.unburnt,tint.burn);
        }
        return std::pair{inside,beside};
    };
    const auto [plainNear,plainBeside]=run(false,now);
    const auto [burntNear,burntBeside]=run(true,now);
    Require(plainNear.count>0&&burntNear.count>0&&burntNear.count<plainNear.count&&burntBeside.count==plainBeside.count,
        "burnt grass keeps fewer blades ("+std::to_string(burntNear.count)+" of "+std::to_string(plainNear.count)+"), grass 300 units off all of them");
    Require(burntNear.tallest<=0.46f*plainNear.tallest&&std::abs(burntBeside.tallest-plainBeside.tallest)<1e-4f,"burnt grass stands at 45% of its height, grass beside it as tall as before");
    Require(burntNear.burn>0.7f&&burntNear.ember>0.95f&&burntBeside.unburnt==0,"the blades under the burn carry it and its embers, the ones beside it none");
    const auto [cooledNear,cooledBeside]=run(true,now+static_cast<std::uint32_t>(M::kEmberSeconds*M::kTicksPerSecond)+1);
    Require(cooledNear.ember==0&&cooledNear.burn>0.7f,"the embers are out after their seconds; the char stays");
    const auto [grownNear,grownBeside]=run(true,now+regrow+1);
    Require(grownNear.count==plainNear.count&&std::abs(grownNear.tallest-plainNear.tallest)<1e-4f&&grownNear.unburnt==0,"after the regrowth time the grass is as it was");
    const float rate=M::CutRate(900);
    Require(std::abs(M::CapAt(M::CutZero(1000,10,rate),1000,rate)-10)<0.05f&&std::abs(M::CapAt(M::CutZero(1000,10,rate),1000+900,rate)-20)<0.05f&&M::CapAt(0,5,rate)>1e8f,
        "a cut's cap starts at its height and grows back at the rate; an uncut texel has none");
    {
        M::CutStore cuts;M::Cut a;a.x1=10;a.h0=a.h1=40;a.radius=8;cuts.Add(a,100);
        cuts.Age(static_cast<std::uint32_t>(60/rate),100,rate);
        Require(cuts.All().size()==1&&std::abs(cuts.All()[0].h0-100)<0.1f,"time gone by off the clock grows a cut back (40 to 100)");
        const auto saved=cuts.Save(100,rate);M::CutStore loaded;loaded.Restore(saved,9000);
        Require(saved.size()==1&&loaded.All().size()==1&&std::abs(loaded.All()[0].h0-100)<0.1f&&loaded.All()[0].start==9000,"the co-save keeps a cut's cap; a load restores it from the new clock");
        cuts.Age(static_cast<std::uint32_t>(61/rate),100,rate);
        Require(cuts.All().empty(),"a cut grown back past the tallest grass is forgotten");
    }
    {
        struct Piece {float x0,y0,h0,x1,y1,h1;std::uint32_t run;};
        std::vector<Piece> pieces;std::vector<M::Cut> made;M::CutRun run;std::uint32_t serial=0;unsigned fresh=0;
        auto at=[](int k,float& x,float& y,float& h){const float a=0.1f*static_cast<float>(k);x=100*std::cos(a);y=100*std::sin(a);h=30+10*std::sin(0.3f*static_cast<float>(k));};
        M::CutStore store;
        for(int k=0;k<30;++k) {
            float x0,y0,h0,x1,y1,h1;at(k,x0,y0,h0);at(k+1,x1,y1,h1);
            bool merged{};auto c=run.Step(x0,y0,h0,x1,y1,h1,6.8f,serial,merged);
            fresh+=merged?0:1;pieces.push_back({x0,y0,h0,x1,y1,h1,c.run});made.push_back(c);store.Add(c,1000+static_cast<std::uint32_t>(k));
        }
        std::unordered_map<std::uint32_t,M::Cut> last;for(const auto& c:made)last[c.run]=c;
        bool covered=true;float worstHeight=0;
        for(const auto& p:pieces) {
            const auto& c=last[p.run];
            for(int s=0;s<=10;++s) {
                const float f=static_cast<float>(s)/10;const float px=p.x0+(p.x1-p.x0)*f,py=p.y0+(p.y1-p.y0)*f,ph=p.h0+(p.h1-p.h0)*f;
                const double ax=c.x0,ay=c.y0,dx=c.x1-c.x0,dy=c.y1-c.y0,len2=dx*dx+dy*dy;
                const double t=len2>1e-9?std::clamp(((px-ax)*dx+(py-ay)*dy)/len2,0.0,1.0):0.0;
                const double off=std::hypot(px-(ax+dx*t),py-(ay+dy*t));
                const float hc=c.h0+(c.h1-c.h0)*static_cast<float>(t);
                covered=covered&&off<=c.radius+1e-3;worstHeight=std::max(worstHeight,std::abs(hc-ph));
            }
        }
        Require(fresh==serial&&last.size()==fresh&&fresh<=12&&covered&&worstHeight<=M::kRunHeight+1e-3f,
            "a swing's 30 pieces merge into "+std::to_string(fresh)+" capsules that cover every piece, heights within "+std::to_string(worstHeight));
        bool starts=store.All().size()==fresh;
        for(const auto& c:store.All()) {
            std::uint32_t first=0;for(std::size_t k=0;k<made.size();++k)if(made[k].run==c.run) {first=1000+static_cast<std::uint32_t>(k);break;}
            starts=starts&&c.start==first&&c.x1==last[c.run].x1;
        }
        Require(starts&&store.Extended()==30-fresh,"the store holds one cut a run, the run's newest, from its first start");
        M::CutStore full;
        for(unsigned k=0;k<M::kMaxCuts+5;++k) {M::Cut c;c.x0=static_cast<double>(k);c.x1=c.x0+1;c.h0=c.h1=10;c.radius=4;full.Add(c,static_cast<std::uint32_t>(k));}
        Require(full.All().size()==M::kMaxCuts&&full.All().front().x0==5,"a full store lets its oldest cuts go");
    }
    M::CutStore cuts;M::Cut cut;cut.x0=60;cut.y0=0;cut.x1=140;cut.y1=0;cut.h0=cut.h1=10;cut.radius=40;cuts.Add(cut,now);
    {NMN::Grass::StateGuard guard(context);Require(marks.UpdateCuts(context,cuts,0,0,0,rate,error),error);}
    Require(marks.CutZero()!=nullptr,"the cut layer is ready after its first update");
    struct Whole {float tallest{},lowestEdge{1e9f};};
    auto runCuts=[&](bool on,std::uint32_t at) {
        const float none[4]{};const std::uint32_t off[4]{};selection.SetMarks(nullptr,nullptr,none,off);
        float c[4],d[4];std::uint32_t u[4];marks.CutConstants(at,rate,c,d,u);
        selection.SetCuts(on?marks.CutZero():nullptr,c,d,u);
        Require(selection.Run(context,view,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        Whole inside,beside;
        for(const auto& b:blades) {auto& r=std::abs(b.position.x-100)<40?inside:beside;r.tallest=std::max(r.tallest,b.height);r.lowestEdge=std::min(r.lowestEdge,b.edge);}
        return std::pair{inside,beside};
    };
    const auto [wholeIn,wholeBeside]=runCuts(false,now);
    const auto [cutIn,cutBeside]=runCuts(true,now);
    Require(wholeIn.tallest>20&&cutIn.tallest<=10*1.15f+0.5f&&cutIn.lowestEdge>=Marks::kCutEdgeStep&&std::abs(cutBeside.tallest-wholeBeside.tallest)<1e-4f&&cutBeside.lowestEdge<Marks::kCutEdgeStep,
        "a blade swept 10 units up cuts the grass under it to that height (tallest "+std::to_string(cutIn.tallest)+" of "+std::to_string(wholeIn.tallest)+") and marks it cut; grass 300 units off stays whole");
    const auto [grownIn,regrownBeside]=runCuts(true,now+static_cast<std::uint32_t>(M::kCutFullHeight/rate)+2);
    Require(std::abs(grownIn.tallest-wholeIn.tallest)<1e-4f&&grownIn.lowestEdge<Marks::kCutEdgeStep,"after the regrowth time the grass is whole again");
    {
        selection.WantEvents(true);
        auto events=[&](bool freshBurns,bool freshCuts,std::uint32_t at) {
            float a[4];std::uint32_t t[4];marks.Constants(at,regrow,a,t);selection.SetMarks(marks.End(),marks.Start(),a,t);
            float c[4],d[4];std::uint32_t u[4];marks.CutConstants(at,rate,c,d,u);selection.SetCuts(marks.CutZero(),c,d,u);
            selection.SetEventInputs(marks.EndBefore(),freshBurns,marks.CutBefore(),marks.CutVelocity(),freshCuts);
            Require(selection.Run(context,view,error),error);
            Require(selection.EventsOn(),"the near pool writes grass events once asked");
            const auto count=Read<std::uint32_t>(device,context,selection.EventCountBuffer(),8);
            const auto list=Read<NMN_Grass_Event>(device,context,selection.EventBuffer(),std::min<std::uint32_t>(count[0],Selection::kEventCapacity));
            return std::pair{count,list};
        };
        const auto [quiet,none]=events(false,false,now+1);
        Require(quiet[0]==0,"no fresh marks, no events");
        M::Cut fresh;fresh.x0=360;fresh.y0=0;fresh.x1=440;fresh.y1=0;fresh.h0=fresh.h1=10;fresh.radius=40;fresh.vx=300;fresh.vy=-50;cuts.Add(fresh,now+2);
        {NMN::Grass::StateGuard guard(context);Require(marks.UpdateCuts(context,cuts,0,0,0,rate,error),error);}
        Require(marks.FreshCuts(),"a cut stamped into the layer as it stands is fresh");
        const auto [cutCount,cutList]=events(false,true,now+2);
        bool where=!cutList.empty(),what=true;float longest=0;
        for(const auto& e:cutList) {
            where=where&&e.kind==1&&std::abs(e.position[0]-400)<60&&std::abs(e.position[1])<60;
            what=what&&e.size[0]>0.5f&&e.position[2]<=10*1.15f+1&&std::abs(e.velocity[0]-300)<1&&std::abs(e.velocity[1]+50)<1&&std::isfinite(e.colour[0]);
            longest=std::max(longest,e.size[0]);
        }
        Require(cutCount[0]==cutList.size()&&cutCount[1]==cutList.size()&&where&&what&&longest>10,
            "a fresh cut makes an event for each blade it shortens ("+std::to_string(cutList.size())+", the longest piece "+std::to_string(longest)+" units), at its stub, with the blade's velocity");
        {NMN::Grass::StateGuard guard(context);Require(marks.UpdateCuts(context,cuts,0,0,0,rate,error),error);}
        const auto [againCount,againList]=events(false,marks.FreshCuts(),now+3);
        Require(againCount[0]==0,"the next frame, with no fresh cut, makes none");
        M::Burn fire;fire.x=400;fire.y=0;fire.radius=40;fire.strength=1;fire.seed=3;store.Add(fire,now+4,regrow);
        {NMN::Grass::StateGuard guard(context);Require(marks.Update(context,store,0,0,0,regrow,error),error);}
        Require(marks.FreshBurns(),"a burn stamped into the layer as it stands is fresh");
        const auto [burnCount,burnList]=events(true,false,now+4);
        bool caught=!burnList.empty();
        for(const auto& e:burnList)caught=caught&&e.kind==2&&std::abs(e.position[0]-400)<2&&e.size[3]>0.1f&&e.size[2]>0;
        Require(burnCount[2]==burnList.size()&&caught,"a fresh burn over a clump makes its clump event");
        selection.WantEvents(false);
    }
    Require(sizeof(NMN_Grass_View)==728&&kGrassViewV1Size==184&&kGrassViewV2Size==296&&kGrassViewVersion==3,"the grass view is v3, its first 296 bytes v2's and 184 v1's");
    std::cout<<"Marks: tint packing, burn arithmetic, store merging, a stamped burn charring, shortening and thinning grass, embers, regrowth; spaces, ageing and the co-save; cuts and their runs: PASS\n";
}
void CheckBlood(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace M=NMN::Grass::Marks;
    {
        const auto tint=M::PackTint(-0.5f,0.25f,0,1,false);
        Require(M::UnpackTint(tint).ember==0&&M::UnpackTint(tint).blood==0,"grass that isn't burnt has no embers to be taken for blood");
        const auto red=M::UnpackTint(tint|(M::BloodField(15,0)<<24)),brown=M::UnpackTint(tint|(M::BloodField(5,7)<<24));
        Require(red.blood==1&&red.dried==0&&red.ember==0&&!red.marked&&std::abs(red.patchX+0.5f)<0.01f&&std::abs(brown.blood-1.0f/3)<1e-5f&&brown.dried==1,"a blade's blood and how dry it is ride in the embers' bits");
        const auto burnt=M::UnpackTint(M::PackTint(0,0,0.5f,0.8f,true));
        Require(burnt.blood==0&&std::abs(burnt.ember-0.8f)<0.01f&&burnt.marked&&M::BloodField(0,7)==0,"burnt grass keeps its embers and shows no blood");
        Require(M::BloodWash(0,900)==1&&std::abs(M::BloodWash(1,900)-12)<1e-4f&&M::BloodWash(1,30)==1,"heavy rain washes blood off in 75 s, and never slower than it fades dry");
        double corner[2];M::BloodWindowFor(10000,-3000,corner);
        Require(std::abs(10000-corner[0]-0.5*M::kBloodSpan)<=0.5*M::kBloodSnap&&std::abs(-3000-corner[1]-0.5*M::kBloodSpan)<=0.5*M::kBloodSnap&&std::fmod(corner[1],M::kBloodSnap)==0,"the layer's corner is snapped, the player near its middle");
        const auto life=M::RegrowTicks(100);const auto t=M::BloodTicks(50);
        M::BloodStore store;M::Spatter s;s.reach=80;s.strength=1;s.dx=1;s.space=1;store.Add(s,t,t);s.strength=0.5f;s.space=2;store.Add(s,t,t);s.strength=0.01f;store.Add(s,t,t);
        bool rebuild=false;
        Require(store.All().size()==2&&store.TakeFresh(rebuild).size()==2&&rebuild,"the store keeps what is enough to see, and draws all of it first");
        store.Age(life/4,t,life);
        Require(store.All().size()==2&&std::abs(M::BloodLeft(store.All()[0],t,life)-0.75f)<0.01f,"time gone by off the clock fades it");
        const auto saved=store.Save(t,t,life);M::BloodStore loaded;const auto later=M::BloodTicks(3);loaded.Restore(saved,later,later);
        Require(saved.size()==2&&loaded.All().size()==2&&std::abs(M::BloodLeft(loaded.All()[0],later,life)-0.75f)<0.01f&&later-loaded.All()[0].made==life/4,"a load restores it as old as it was, even older than the session");
        store.Prune(t+life/2,life);
        Require(store.All().size()==1&&store.All()[0].space==1,"the weaker spatter is gone first");
        store.Prune(t+life,life);Require(store.All().empty(),"and then the other");
        for(unsigned i=0;i<M::kMaxSpatters+3;++i) {s.strength=1;s.x=i;store.Add(s,t,t);}
        Require(store.All().size()==M::kMaxSpatters&&store.All().front().x==3,"a full store lets its oldest go");
    }
    std::string error;
    BloodGpu blood;Require(blood.Create(device,error),error);
    M::BloodStore store;const auto life=M::RegrowTicks(900);const auto now=M::BloodTicks(10);
    M::Spatter blow;blow.reach=90;blow.strength=1;blow.dx=1;blow.seed=12345;store.Add(blow,now,now);
    M::Spatter pool;pool.x=600;pool.reach=42;pool.strength=1;pool.seed=77;store.Add(pool,now,now);
    M::Spatter elsewhere=pool;elsewhere.x=-400;elsewhere.space=9;store.Add(elsewhere,now,now);
    {NMN::Grass::StateGuard guard(context);Require(blood.Update(context,store,0,0,0,life,error),error);}
    Require(blood.Frame().valid&&blood.End()&&blood.Made()&&blood.Stats().stamped==2,"the layer takes this worldspace's two spatters");
    Limits limits;limits.maxRoots=4096;limits.maxBlades=65536;limits.nearBlades=8;limits.farBlades=8;
    World world(limits);world.Reset(1);
    std::vector<Root> roots;std::uint32_t seed=1;
    for(int y=-60;y<=60;y+=6)for(int x=-60;x<=150;x+=6)roots.push_back({{static_cast<float>(x),static_cast<float>(y),0},seed++});
    for(int y=-48;y<=48;y+=6)for(int x=552;x<=648;x+=6)roots.push_back({{static_cast<float>(x),static_cast<float>(y),0},seed++});
    for(int x=-420;x<=-380;x+=6)roots.push_back({{static_cast<float>(x),0,0},seed++});
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    View view;
    struct At {unsigned count{},red{};double amount{},dried{};void Add(const M::Tint& t){++count;if(t.blood>0) {++red;amount+=t.blood;dried+=t.dried;}}double Share() const {return count?static_cast<double>(red)/count:0;}double Dry() const {return red?dried/red:0;}double Mean() const {return count?amount/count:0;}};
    struct Seen {At gout,down,up,pool,away;};
    auto run=[&](bool on,std::uint32_t wash,std::uint32_t dry) {
        float a[4];std::uint32_t t[4];blood.Constants(wash,life,dry,a,t);
        selection.SetBlood(on?blood.End():nullptr,on?blood.Made():nullptr,a,t);
        Require(selection.Run(context,view,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        Seen seen;
        for(const auto& b:blades) {
            const auto tint=M::UnpackTint(b.tint);const float x=b.position.x,y=b.position.y;
            if(x>400)(std::hypot(x-600,y)<22?seen.pool:seen.away).Add(std::hypot(x-600,y)<22||std::hypot(x-600,y)>60?tint:M::Tint{});
            else if(x<-300)seen.away.Add(tint);
            else if(std::hypot(x-14,y)<10)seen.gout.Add(tint);
            else if(x>35&&x<90&&std::abs(y)<45)seen.down.Add(tint);
            else if(x<-25)seen.up.Add(tint);
        }
        return seen;
    };
    const auto clean=run(false,now,now);
    Require(clean.gout.count>0&&clean.pool.count>0&&clean.gout.red+clean.pool.red+clean.down.red==0,"no layer, no blood");
    const auto wet=run(true,now,now);
    auto shares=[](const Seen& s){return "gout "+std::to_string(s.gout.Share())+", down the blow "+std::to_string(s.down.Share())+", behind it "+std::to_string(s.up.Share())+", pool "+std::to_string(s.pool.Share());};
    Require(wet.gout.Share()>0.8&&wet.pool.Share()>0.8&&wet.away.red==0,"blood lies thick at the wound and in the pool, none elsewhere ("+shares(wet)+")");
    Require(wet.down.Share()>0.04&&wet.down.Share()<0.6&&wet.up.Share()<0.01,"drops fly the way the blow went, a few of the blades there, none behind ("+shares(wet)+")");
    Require(wet.gout.Dry()<0.15,"fresh blood is wet");
    const auto brown=run(true,now+M::BloodDryTicks(),now+M::BloodDryTicks());
    Require(brown.gout.Dry()>0.95&&brown.gout.Share()>0.75,"two minutes on it is dry, and all there");
    const auto faded=run(true,now+life*3/4,now+life*3/4);
    Require(faded.gout.Mean()<0.6*wet.gout.Mean()&&faded.gout.red>0,"late in its life it thins ("+std::to_string(faded.gout.Mean())+" of "+std::to_string(wet.gout.Mean())+")");
    const auto gone=run(true,now+life+1,now+life+1);
    Require(gone.gout.red+gone.pool.red+gone.down.red==0,"after its life it is gone");
    {NMN::Grass::StateGuard guard(context);Require(blood.Update(context,store,0,900,0,life,error),error);}
    const auto moved=run(true,now,now);
    Require(blood.Stats().redraws==2&&std::abs(moved.pool.Share()-wet.pool.Share())<0.05&&std::abs(moved.down.Share()-wet.down.Share())<0.05,"the layer redrawn as the player moves shows the same blood");
    {
        MarksGpu marks;Require(marks.Create(device,error),error);M::Store burns;const auto regrow=M::RegrowTicks(300);const auto at=M::Ticks(10);
        M::Burn burn;burn.x=600;burn.radius=64;burn.strength=1;burns.Add(burn,at,regrow);
        {NMN::Grass::StateGuard guard(context);Require(marks.Update(context,burns,0,0,0,regrow,error),error);}
        float a[4];std::uint32_t t[4];marks.Constants(at,regrow,a,t);selection.SetMarks(marks.End(),marks.Start(),a,t);
        const auto charred=run(true,now,now);
        Require(charred.pool.red==0&&charred.gout.Share()>0.8,"burnt grass in the pool shows no blood, the rest does");
    }
    std::cout<<"Blood: its bits, clocks, store and co-save; a blow's fan ("<<shares(wet)<<"), drying, fading, a redraw, none on burnt grass: PASS\n";
}
void CheckShadows(ID3D11Device* device,ID3D11DeviceContext* context) {
    std::string error;
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=8;limits.farBlades=8;
    World world(limits);world.Reset(1);
    Root roots[]{{{100,0,0},11},{{400,0,0},12}};world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    constexpr unsigned kSide=64;std::vector<float> depth(kSide*kSide,1.0f);
    for(unsigned y=0;y<kSide;++y)for(unsigned x=0;x<kSide;++x) {
        const float wx=(static_cast<float>(x)+0.5f)/kSide*1024-512,wy=(static_cast<float>(y)+0.5f)/kSide*1024-512;
        if(wx>20&&wx<180&&std::abs(wy)<80)depth[y*kSide+x]=0.4f;
    }
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSide;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA initial{depth.data(),kSide*4,0};
    ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&desc,&initial,&texture));
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_FLOAT;view.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;view.Texture2DArray.MipLevels=1;view.Texture2DArray.ArraySize=1;
    ComPtr<ID3D11ShaderResourceView> map;HR(device->CreateShaderResourceView(texture.Get(),&view,&map));
    ShadowFrame frame;
    const float m[16]{1.0f/1024,0,0,0, 0,1.0f/1024,0,0, 0,0,-1.0f/2000,0, 0.5f,0.5f,0.5f,1};std::copy_n(m,16,frame.proj[0]);
    frame.texel[0]=16;frame.light[2]=1;frame.light[3]=1;frame.reach=5000;frame.ends[0]=5000;
    View camera;
    struct Shade {unsigned count{},darkest{255},brightest{0};};
    auto run=[&](ID3D11ShaderResourceView* on,float strength) {
        frame.texel[3]=strength;selection.SetShadow(on,frame);
        Require(selection.Run(context,camera,error),error);
        const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
        const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        Shade under,open;
        for(const auto& b:blades) {
            auto& s=std::abs(b.position.x-100)<60?under:open;++s.count;
            for(const unsigned v:{(b.gustShade>>16)&255u,b.gustShade>>24}) {s.darkest=std::min(s.darkest,v);s.brightest=std::max(s.brightest,v);}
        }
        return std::pair{under,open};
    };
    const auto [under,open]=run(map.Get(),1);
    Require(under.count>0&&open.count>0&&under.brightest<=8&&open.darkest==255,
        "blades under the occluder are in shade (brightest "+std::to_string(under.brightest)+" of 255), those under open sky in the sun (darkest "+std::to_string(open.darkest)+")");
    const auto [halfUnder,halfOpen]=run(map.Get(),0.5f);
    Require(halfUnder.darkest>=120&&halfUnder.brightest<=136&&halfOpen.darkest==255,"at half strength the shade is half ("+std::to_string(halfUnder.darkest)+")");
    const auto [noneUnder,noneOpen]=run(nullptr,1);
    Require(noneUnder.darkest==255&&noneOpen.darkest==255,"with no map every blade is in the sun");
    std::cout<<"Shadows: blades shaded at root and tip from the sun's map, by strength, none without a map: PASS\n";
}
void CheckSpeciesTable(ID3D11Device* device,ID3D11DeviceContext* context) {
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;
    World world(limits);world.Reset(1);
    Root roots[]{{{100,0,0},21},{{-100,0,0},22},{{0,300,0},23}};roots[1].species=1;roots[2].species=255;
    world.Insert(1,roots,{});
    std::string error;Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    std::array<SpeciesRow,kMaxSpecies> rows{};
    for(auto& row:rows) {row.dims[0]=limits.heightMin;row.dims[1]=limits.heightMax;row.dims[2]=limits.widthMin;row.dims[3]=limits.widthMax;row.style[0]=limits.clumpCoherence;row.extra[1]=1;}
    rows[1].dims[0]=100;rows[1].dims[1]=110;rows[1].dims[2]=3;rows[1].dims[3]=3.5f;
    rows[255].dims[0]=70;rows[255].dims[1]=75;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(rows);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(SpeciesRow);
    const D3D11_SUBRESOURCE_DATA initial{rows.data(),0,0};
    ComPtr<ID3D11Buffer> buffer;ComPtr<ID3D11ShaderResourceView> srv;HR(device->CreateBuffer(&desc,&initial,&buffer));HR(device->CreateShaderResourceView(buffer.Get(),nullptr,&srv));
    selection.SetSpecies(srv.Get(),110,3.5f);
    View view;Require(selection.Run(context,view,error),error);
    const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
    const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
    unsigned tall=0,plain=0,last=0;
    for(const auto& b:blades) {
        if(b.position.y>200) {Require(b.height>=70&&b.height<=75&&b.edge>510.5f&&b.edge<=511.0f,"a species-255 blade has its row's height and carries it in its edge");++last;continue;}
        if(b.position.x<0) {Require(b.height>=100&&b.height<=110&&b.edge>2.5f&&b.edge<=3.0f,"a species-1 blade has species 1's height and carries it in its edge");++tall;}
        else {Require(b.height>=limits.heightMin&&b.height<=limits.heightMax&&b.edge<=1.0f,"a species-0 blade keeps the limits' height");++plain;}
    }
    Require(tall>0&&plain>0&&last>0,"every root grows blades");
    Require(selection.Grows(0)&&selection.Grows(1)&&selection.Grows(255)&&!selection.Grows(2),"an upload's species are counted");
    const auto placed=world.Capture();std::vector<RootUpdate> updates;
    for(unsigned i=0;i<placed.roots.size();++i)if(OwnSpecies(placed.roots[i].root.species)==1) {auto value=placed.roots[i];value.root.species=2;updates.push_back({i,value});value.root.species=3;updates.push_back({i,value});}
    Require(selection.UpdatePlacement(context,updates,{},static_cast<unsigned>(placed.roots.size()),static_cast<unsigned>(placed.tiles.size()),error)&&!selection.Grows(1)&&!selection.Grows(2)&&selection.Grows(3)&&selection.Grows(255),"a patch moves the count, its last record deciding");
    for(auto& u:updates)u.value={Root{},~0u};
    Require(selection.UpdatePlacement(context,updates,{},static_cast<unsigned>(placed.roots.size()),static_cast<unsigned>(placed.tiles.size()),error)&&!selection.Grows(3)&&selection.Grows(0),"a freed root leaves its count");
    bool swapped=false;Require(selection.Stage(device,world.Capture(),false,error)&&selection.ContinueStage(context,1u<<20,swapped,error)&&swapped&&selection.Grows(1)&&!selection.Grows(3),"a staged placement brings its own counts");
    Require(selection.UpdatePlacement(context,updates,{},static_cast<unsigned>(placed.roots.size()),static_cast<unsigned>(placed.tiles.size()),error)&&selection.Grows(7),"a patch over a staged placement: not known, so every species counts");
    std::cout<<"Species table: species-1 blades sized by their row, species-0 by the limits: PASS\n";
}
void CheckPlantSelection(ID3D11Device* device,ID3D11DeviceContext* context) {
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;limits.farEnd=24000;limits.fourthStart=16000;
    World world(limits);world.Reset(1);
    Root roots[]{{{100,0,0},31},{{-100,0,0},32},{{0,100,0},33},{{3000,0,0},34},{{0,-2400,0},35},{{17000,0,0},36}};
    for(unsigned r=1;r<6;++r)roots[r].species=1;
    world.Insert(1,roots,{});
    std::string error;Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    auto structured=[&](const void* data,UINT bytes,UINT stride,ComPtr<ID3D11Buffer>& buffer,ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=stride;
        const D3D11_SUBRESOURCE_DATA initial{data,0,0};HR(device->CreateBuffer(&desc,&initial,&buffer));HR(device->CreateShaderResourceView(buffer.Get(),nullptr,&srv));
    };
    std::array<SpeciesRow,kMaxSpecies> rows{};
    for(auto& row:rows) {row.dims[0]=limits.heightMin;row.dims[1]=limits.heightMax;row.dims[2]=limits.widthMin;row.dims[3]=limits.widthMax;row.style[0]=limits.clumpCoherence;row.extra[1]=1;}
    rows[1].extra[2]=1;
    PlantRow plant;plant.shape[0]=40;plant.shape[1]=10;plant.shape[2]=1;plant.shape[3]=1.2f;plant.motion[0]=1;plant.instance[0]=plant.instance[1]=1;plant.bloom[0]=0.3f;
    plant.ranges[0]=0;plant.ranges[1]=30;plant.ranges[2]=30;plant.ranges[3]=9;plant.ranges[4]=39;plant.ranges[5]=3;
    ComPtr<ID3D11Buffer> rowBuffer,plantBuffer;ComPtr<ID3D11ShaderResourceView> rowSrv,plantSrv;
    structured(rows.data(),sizeof(rows),sizeof(SpeciesRow),rowBuffer,rowSrv);structured(&plant,sizeof(plant),sizeof(PlantRow),plantBuffer,plantSrv);
    selection.SetSpecies(rowSrv.Get(),limits.heightMax,limits.widthMax);selection.SetPlants(plantSrv.Get(),1);
    View view;Require(selection.Run(context,view,error),error);
    const auto stats=Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
    const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
    Require(!blades.empty()&&std::all_of(blades.begin(),blades.end(),[](const Blade& b){return (b.position.x>50&&b.position.x<150&&std::abs(b.position.y)<50)||b.position.x>16900;}),"only the blade root and the plant root past 16,000 grow blades");
    Require(std::any_of(blades.begin(),blades.end(),[](const Blade& b){return b.position.x>16900;}),"a plant root past 16,000 grows blades");
    Require(stats.plants[0]==3&&stats.plants[1]==2&&stats.plants[2]==0&&stats.plantsDropped==0,"three copies near, two at the middle distance, one of each blending ("+std::to_string(stats.plants[0])+", "+std::to_string(stats.plants[1])+")");
    const auto arguments=Read<std::uint32_t>(device,context,selection.PlantArguments(),12*4);
    Require(arguments[0]==30&&arguments[1]==3&&arguments[4]==9&&arguments[5]==2&&arguments[8]==3&&arguments[9]==0,"each level's bin draws its vertex count for its copies");
    ComPtr<ID3D11Resource> instancesResource;selection.PlantInstances()->GetResource(&instancesResource);
    ComPtr<ID3D11Buffer> instances;HR(instancesResource.As(&instances));
    struct Copy {float x,y,z;std::uint32_t seed;std::uint32_t wind[4];float scale;std::uint32_t dither,tint;float gust;std::uint32_t shade;};
    static_assert(sizeof(Copy)==52);
    const auto copies=Read<Copy>(device,context,instances.Get(),5);
    Require(std::all_of(copies.begin(),copies.end(),[](const Copy& c){return c.shade==255;}),"with no shadow every plant copy is in the sun");
    std::vector<std::uint32_t> nearSeeds{copies[0].seed,copies[1].seed,copies[2].seed},middleSeeds{copies[3].seed,copies[4].seed};
    std::sort(nearSeeds.begin(),nearSeeds.end());std::sort(middleSeeds.begin(),middleSeeds.end());
    Require(nearSeeds==std::vector<std::uint32_t>{32,33,35}&&middleSeeds==std::vector<std::uint32_t>{34,35},"the copies hold their roots, near ones first, the blending root in both");
    auto range=[](std::uint32_t packed){return std::pair{HalfToFloat(static_cast<std::uint16_t>(packed&0xffff)),HalfToFloat(static_cast<std::uint16_t>(packed>>16))};};
    for(const auto& copy:copies) {
        const auto [lo,hi]=range(copy.dither);
        if(copy.seed!=35)Require(lo==0&&hi==1,"a copy away from a boundary draws all of the dither");
    }
    const auto& nearBlend=*std::find_if(copies.begin(),copies.begin()+3,[](const Copy& c){return c.seed==35;});
    const auto& middleBlend=*std::find_if(copies.begin()+3,copies.end(),[](const Copy& c){return c.seed==35;});
    const auto [nearLo,nearHi]=range(nearBlend.dither);const auto [middleLo,middleHi]=range(middleBlend.dither);
    Require(nearLo==0&&std::abs(nearHi-(1-(2400-2125)/375.0f))<0.002f&&std::abs(middleLo-nearHi)<0.002f&&middleHi>1,"the blending root's two copies split the dither between them");
    {
        namespace C=NMN::Grass::Contact;
        NMN::Grass::ContactGpu field;C::Settings settings;
        Require(field.Create(device,C::LayoutFor(settings.range,settings.cellSize),error),error);
        auto update=[&](std::uint64_t id,bool living) {
            C::Snapshot s;s.id=id;s.deltaSeconds=0.016f;s.shapes.push_back({-100,0,20,20});
            C::Body b;b.first=0;b.count=1;b.groundZ=0;b.widthScale=settings.widthScale;b.footprintCap=settings.footprintCap;
            b.living=living;b.velocity[0]=300;b.velocity[1]=-40;s.bodies.push_back(b);
            NMN::Grass::StateGuard guard(context);Require(field.Update(context,s,settings,error),error);
        };
        auto brushed=[&]() {
            const auto& f=field.Frame();
            const float a[4]{f.posOffset[0],f.posOffset[1],f.world,static_cast<float>(f.texels)},b[4]{f.eye[0],f.eye[1],f.eye[2],1.0f};
            const float c[4]{settings.depth,settings.recovery,settings.lay,0.016f},d[4]{settings.sway,settings.swayCycles,settings.swaySeconds,0.85f};
            const std::uint32_t origin[4]{f.arrayOrigin[0],f.arrayOrigin[1],f.texels,field.MoverCount()};
            const float e[4]{settings.trailSeconds,settings.trailHeight,settings.splay,settings.fatigueSeconds};
            selection.SetContact(field.Cells(),field.Active(),field.Movers(),a,b,c,d,origin,e);
            Require(selection.Run(context,view,error),error);
            const auto count=Read<std::uint32_t>(device,context,selection.EventCountBuffer(),8);
            return std::pair{count,Read<NMN_Grass_Event>(device,context,selection.EventBuffer(),std::min<std::uint32_t>(count[0],Selection::kEventCapacity))};
        };
        selection.WantEvents(true);
        update(1,true);
        Require(field.MoverCount()==1,"a living body is a mover");
        const auto [firstCount,first]=brushed();
        Require(firstCount[0]==1&&firstCount[5]==1&&first.size()==1,"a body's first press on a plant makes one event ("+std::to_string(firstCount[0])+")");
        const auto& ev=first[0];
        Require(ev.kind==5&&std::abs(ev.position[0]+100)<0.5f&&std::abs(ev.position[1])<0.5f&&ev.velocity[0]==300&&ev.velocity[1]==-40&&ev.velocity[2]==0&&
                std::abs(ev.size[2]-std::sqrt(300.0f*300.0f+40.0f*40.0f))<0.01f&&ev.size[0]==40&&ev.size[1]==10&&std::abs(ev.size[3]-0.3f)<1e-6f,
            "the event is the plant's, at its root, with the body's velocity and speed ("+std::to_string(ev.size[2])+") and the plant's height, radius and bloom");
        update(1,true);
        Require(field.MoverCount()==0&&brushed().first[0]==0,"a frame the field is not updated makes none");
        update(2,true);
        Require(brushed().first[0]==0,"the next update, the body still on the plant, makes none");
        field.Reset();update(3,false);
        Require(field.MoverCount()==0&&brushed().first[0]==0,"a body that is not living makes none");
        selection.WantEvents(false);
    }
    std::cout<<"Plant selection: plant roots take no blades, binned by level, arguments and copies written; a living body's first press on one makes one event, with its velocity: PASS\n";
}
void CheckPlantEase(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace C=NMN::Grass::Contact;
    std::string error;
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;limits.farEnd=24000;limits.fourthStart=16000;
    World world(limits);world.Reset(1);
    constexpr std::uint32_t seed=41;
    Root roots[]{{{100,0,0},seed}};roots[0].species=1;
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    auto structured=[&](const void* data,UINT bytes,UINT stride,ComPtr<ID3D11Buffer>& buffer,ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=stride;
        const D3D11_SUBRESOURCE_DATA initial{data,0,0};HR(device->CreateBuffer(&desc,&initial,&buffer));HR(device->CreateShaderResourceView(buffer.Get(),nullptr,&srv));
    };
    std::array<SpeciesRow,kMaxSpecies> rows{};
    for(auto& row:rows) {row.dims[0]=limits.heightMin;row.dims[1]=limits.heightMax;row.dims[2]=limits.widthMin;row.dims[3]=limits.widthMax;row.style[0]=limits.clumpCoherence;row.extra[1]=1;}
    rows[1].extra[2]=1;
    PlantRow plant;plant.shape[0]=40;plant.shape[1]=30;plant.shape[2]=1;plant.shape[3]=1.2f;plant.motion[0]=1;plant.instance[0]=plant.instance[1]=1;
    plant.ranges[0]=0;plant.ranges[1]=30;plant.ranges[2]=30;plant.ranges[3]=9;plant.ranges[4]=39;plant.ranges[5]=3;
    ComPtr<ID3D11Buffer> rowBuffer,plantBuffer;ComPtr<ID3D11ShaderResourceView> rowSrv,plantSrv;
    structured(rows.data(),sizeof(rows),sizeof(SpeciesRow),rowBuffer,rowSrv);structured(&plant,sizeof(plant),sizeof(PlantRow),plantBuffer,plantSrv);
    selection.SetSpecies(rowSrv.Get(),limits.heightMax,limits.widthMax);selection.SetPlants(plantSrv.Get(),1);
    ContactGpu field;C::Settings settings;settings.trailHeight=1;settings.splay=0;
    Require(field.Create(device,C::LayoutFor(settings.range,settings.cellSize),error),error);
    std::uint64_t id=1;
    auto step=[&](std::vector<std::array<float,3>> bodies) {
        C::Snapshot s;s.id=id++;s.deltaSeconds=1.0f/60;
        for(const auto& [x,y,radius]:bodies) {
            C::Body b;b.first=static_cast<std::uint32_t>(s.shapes.size());b.count=1;b.groundZ=0;b.widthScale=settings.widthScale;b.footprintCap=settings.footprintCap;b.living=false;
            s.shapes.push_back({x,y,radius,radius});s.bodies.push_back(b);
        }
        NMN::Grass::StateGuard guard(context);Require(field.Update(context,s,settings,error),error);
    };
    ComPtr<ID3D11Resource> instancesResource;
    View view;
    struct Copy {float x,y,z;std::uint32_t seed;std::uint32_t wind[4];float scale;std::uint32_t dither,tint;float gust;std::uint32_t shade;};
    static_assert(sizeof(Copy)==52);
    auto fold=[&](float ease) {
        const auto& f=field.Frame();
        const float a[4]{f.posOffset[0],f.posOffset[1],f.world,static_cast<float>(f.texels)},b[4]{f.eye[0],f.eye[1],f.eye[2],1};
        const float c[4]{settings.depth,settings.recovery,settings.lay,1.0f/60},d[4]{settings.sway,settings.swayCycles,settings.swaySeconds,0.85f};
        const std::uint32_t origin[4]{f.arrayOrigin[0],f.arrayOrigin[1],f.texels,0};
        const float e[4]{settings.trailSeconds,settings.trailHeight,settings.splay,settings.fatigueSeconds};
        selection.SetContact(field.Cells(),field.Active(),field.Movers(),a,b,c,d,origin,e);
        const float pa[4]{},pb[4]{0,C::kPlantPushShare,0,ease};
        selection.SetPush(nullptr,nullptr,pa,pb);
        Require(selection.Run(context,view,error),error);
        if(!instancesResource)selection.PlantInstances()->GetResource(&instancesResource);
        ComPtr<ID3D11Buffer> instances;HR(instancesResource.As(&instances));
        const auto copy=Read<Copy>(device,context,instances.Get(),1)[0];
        Require(copy.seed==seed,"the plant's copy is drawn");
        return std::array<float,2>{ContactHalf(static_cast<std::uint16_t>(copy.wind[2]&0xFFFF)),ContactHalf(static_cast<std::uint16_t>(copy.wind[2]>>16))};
    };
    auto length=[](std::array<float,2> v){return std::hypot(v[0],v[1]);};
    auto str=[](float v){return std::to_string(v);};
    constexpr float frame=1.0f/60;
    for(int i=0;i<3;++i) {step({});view.time+=frame;Require(length(fold(1))<1e-4f,"a plant nothing presses stands");}
    step({{100,0,20}});view.time+=frame;
    const auto instant=fold(0);const auto first=fold(1);
    const float press=length(instant);
    Require(press>1.3f&&length(first)>0.02f&&length(first)<0.4f*press,"stood on, a plant starts folding over in its first frame, not all the way ("+str(length(first))+" of "+str(press)+")");
    float most=length(first);int reached=-1;
    for(int i=1;i<30;++i) {
        step({{100,0,20}});view.time+=frame;
        const float now=length(fold(1));most=std::max(most,now);
        if(reached<0&&now>=0.8f*press)reached=i;
    }
    Require(reached>=3&&reached<=12&&most<=press*1.02f,"it reaches 80% of the press in 4 to 13 frames without passing it ("+std::to_string(reached+1)+" frames, most "+str(most)+")");
    const auto pressed=fold(1);const float pl=length(pressed);
    float least=1e9f;std::array<float,2> last{};
    for(int i=0;i<180;++i) {
        step({});view.time+=frame;last=fold(1);
        least=std::min(least,(last[0]*pressed[0]+last[1]*pressed[1])/pl);
    }
    Require(least<-0.05f&&least>-0.4f&&length(last)<0.02f,"released, it swings back past upright and settles in 3 s (least "+str(least)+", "+str(length(last))+" left)");
    {
        field.Reset();
        const float heading=static_cast<float>(GrassHash(seed+21u)>>8)/16777216.0f*6.2831853f;
        const std::array<float,3> edge{100+17*std::cos(heading),17*std::sin(heading),8};
        for(int i=0;i<40;++i) {step({edge});view.time+=frame;fold(1);}
        const float rootOnly=length(fold(0)),part=length(fold(1));
        Require(rootOnly<1e-4f&&part>0.15f&&part<0.45f,"a body on a plant's edge folds it part of the way through the tap under it ("+str(part)+"), its root alone not at all ("+str(rootOnly)+")");
    }
    std::cout<<"Plant contact: a stood-on plant folds over several frames, reaches the press, swings back past upright and settles; an edge press folds it part way: PASS\n";
}
void CheckPlantBrush(ID3D11Device* device,ID3D11DeviceContext* context) {
    namespace C=NMN::Grass::Contact;
    std::string error;
    Limits limits;limits.maxRoots=64;limits.maxBlades=4096;limits.nearBlades=4;limits.farBlades=4;limits.farEnd=24000;limits.fourthStart=16000;
    World world(limits);world.Reset(1);
    constexpr std::uint32_t wideSeed=51,narrowSeed=52;
    Root roots[]{{{100,45,0},wideSeed},{{100,-45,0},narrowSeed}};roots[0].species=1;roots[1].species=2;
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,limits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    auto structured=[&](const void* data,UINT bytes,UINT stride,ComPtr<ID3D11Buffer>& buffer,ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=stride;
        const D3D11_SUBRESOURCE_DATA initial{data,0,0};HR(device->CreateBuffer(&desc,&initial,&buffer));HR(device->CreateShaderResourceView(buffer.Get(),nullptr,&srv));
    };
    std::array<SpeciesRow,kMaxSpecies> rows{};
    for(auto& row:rows) {row.dims[0]=limits.heightMin;row.dims[1]=limits.heightMax;row.dims[2]=limits.widthMin;row.dims[3]=limits.widthMax;row.style[0]=limits.clumpCoherence;row.extra[1]=1;}
    rows[1].extra[2]=1;rows[2].extra[2]=2;
    std::array<PlantRow,2> plants{};
    for(auto& plant:plants) {
        plant.shape[0]=40;plant.shape[2]=1;plant.shape[3]=1.2f;plant.motion[0]=1;plant.instance[0]=plant.instance[1]=1;
        plant.ranges[0]=0;plant.ranges[1]=30;plant.ranges[2]=30;plant.ranges[3]=9;plant.ranges[4]=39;plant.ranges[5]=3;
    }
    plants[0].shape[1]=30;plants[1].shape[1]=2;
    ComPtr<ID3D11Buffer> rowBuffer,plantBuffer;ComPtr<ID3D11ShaderResourceView> rowSrv,plantSrv;
    structured(rows.data(),sizeof(rows),sizeof(SpeciesRow),rowBuffer,rowSrv);structured(plants.data(),sizeof(plants),sizeof(PlantRow),plantBuffer,plantSrv);
    selection.SetSpecies(rowSrv.Get(),limits.heightMax,limits.widthMax);selection.SetPlants(plantSrv.Get(),2);
    ContactGpu field;C::Settings settings;settings.trailHeight=1;settings.splay=0;
    Require(field.Create(device,C::LayoutFor(settings.range,settings.cellSize),error),error);
    std::uint64_t id=1;
    auto step=[&]() {
        C::Snapshot s;s.id=id++;s.deltaSeconds=1.0f/60;
        C::Body body;body.first=0;body.count=1;body.groundZ=0;body.widthScale=settings.widthScale;body.footprintCap=settings.footprintCap;
        body.living=true;body.velocity[0]=200;body.velocity[1]=0;
        s.shapes.push_back({100,0,20,20});s.bodies.push_back(body);
        NMN::Grass::StateGuard guard(context);Require(field.Update(context,s,settings,error),error);
    };
    struct Copy {float x,y,z;std::uint32_t seed;std::uint32_t wind[4];float scale;std::uint32_t dither,tint;float gust;std::uint32_t shade;};
    static_assert(sizeof(Copy)==52);
    View view;ComPtr<ID3D11Resource> instancesResource;
    auto run=[&]() {
        const auto& f=field.Frame();
        const float a[4]{f.posOffset[0],f.posOffset[1],f.world,static_cast<float>(f.texels)},b[4]{f.eye[0],f.eye[1],f.eye[2],1};
        const float c[4]{settings.depth,settings.recovery,settings.lay,1.0f/60},d[4]{settings.sway,settings.swayCycles,settings.swaySeconds,0.85f};
        const std::uint32_t origin[4]{f.arrayOrigin[0],f.arrayOrigin[1],f.texels,0};
        const float e[4]{settings.trailSeconds,settings.trailHeight,settings.splay,settings.fatigueSeconds};
        selection.SetContact(field.Cells(),field.Active(),field.Movers(),a,b,c,d,origin,e);
        const auto& p=field.Push();
        const float pa[4]{p.uvOrigin[0],p.uvOrigin[1],1.0f/p.world,1},pb[4]{p.reach,C::kPlantPushShare,0,1};
        selection.SetPush(field.PushNow(),field.PushPrev(),pa,pb);
        Require(selection.Run(context,view,error),error);
        if(!instancesResource)selection.PlantInstances()->GetResource(&instancesResource);
        ComPtr<ID3D11Buffer> instances;HR(instancesResource.As(&instances));
        const auto copies=Read<Copy>(device,context,instances.Get(),2);
        std::array<std::array<float,3>,2> out{};
        for(const auto& copy:copies) {
            Require(copy.seed==wideSeed||copy.seed==narrowSeed,"both plants are drawn");
            out[copy.seed==wideSeed?0:1]={ContactHalf(static_cast<std::uint16_t>(copy.wind[0]&0xFFFF)),ContactHalf(static_cast<std::uint16_t>(copy.wind[0]>>16)),copy.gust};
        }
        return out;
    };
    auto str=[](float v){return std::to_string(v);};
    float building=0;
    for(int i=0;i<10;++i) {step();view.time+=1.0f/60;building=std::max(building,run()[0][2]);}
    for(int i=0;i<50;++i) {step();view.time+=1.0f/60;run();}
    const auto settled=run();
    const float wide=std::hypot(settled[0][0],settled[0][1]),narrow=std::hypot(settled[1][0],settled[1][1]);
    Require(settled[0][1]>0&&settled[1][1]<0,"each plant leans away from the walker (wide "+str(settled[0][1])+", narrow "+str(settled[1][1])+")");
    Require(narrow>0.005f&&wide>1.5f*narrow,"the wide plant's canopy leans it further than the narrow one's root ("+str(wide)+" against "+str(narrow)+")");
    Require(building>0.1f&&settled[0][2]<0.05f,"it rustles while the push builds and not once it has settled ("+str(building)+", then "+str(settled[0][2])+")");
    std::cout<<"Plant brush: a wide plant's canopy leans it further than a narrow one's root, and it rustles while the push changes: PASS\n";
}
void CheckFarObjects(ID3D11Device* device,ID3D11DeviceContext* context) {
    std::string error;FarObjectMap map;Require(map.Create(device,error),error);
    constexpr float x0=-8*SceneTops::kCell,y0=-8*SceneTops::kCell,base=0;
    const std::uint16_t quad[6]{0,1,2,0,2,3};
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(quad);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA init{quad,0,0};ComPtr<ID3D11Buffer> indices;HR(device->CreateBuffer(&desc,&init,&indices));
    auto quadAt=[&](float xa,float xb,float z) {
        struct Vertex {float p[4];std::uint8_t rest[16];};static_assert(sizeof(Vertex)==32);
        const float corners[4][2]{{xa,-100},{xb,-100},{xb,100},{xa,100}};
        Vertex v[4]{};for(int i=0;i<4;++i) {v[i].p[0]=corners[i][0];v[i].p[1]=corners[i][1];v[i].p[2]=z;v[i].p[3]=1;}
        D3D11_BUFFER_DESC vd{};vd.ByteWidth=sizeof(v);vd.Usage=D3D11_USAGE_IMMUTABLE;vd.BindFlags=D3D11_BIND_VERTEX_BUFFER;D3D11_SUBRESOURCE_DATA vi{v,0,0};
        CaptureMesh mesh;HR(device->CreateBuffer(&vd,&vi,&mesh.vertices));mesh.indices=indices;mesh.stride=32;mesh.indexCount=6;
        mesh.rows={1,0,0,-x0, 0,1,0,-y0, 0,0,1,-base};return mesh;
    };
    const std::vector<CaptureMesh> meshes{quadAt(7100,7300,40),quadAt(9100,9300,300),quadAt(10100,10300,1)};
    Require(map.Draw(context,meshes)==3,"the far object map draws every mesh");
    map.ClearNear(context);
    std::vector<float> cell(static_cast<std::size_t>(FarObjectMap::kCellTexels)*FarObjectMap::kCellTexels,SceneTops::kEmpty);cell[0]=20;
    map.UploadNear(context,(2+8)*FarObjectMap::kCellTexels,(0+8)*FarObjectMap::kCellTexels,cell);
    Limits farLimits;farLimits.maxRoots=1024;farLimits.maxBlades=4096;farLimits.minDrawRange=6400;farLimits.fadeInRange=0;farLimits.nearBlades=8;farLimits.farBlades=3;
    farLimits.widthMin=1.8f;farLimits.widthMax=3.25f;farLimits.farEnd=24000;farLimits.fourthStart=16000;
    World world(farLimits);world.Reset(1);
    Root roots[]{{{7200,0,0},1},{{8200,10,0},2},{{9200,0,0},3},{{10200,0,0},4},{{11200,0,0},5}};
    world.Insert(1,roots,{});
    Selection selection;Require(selection.Create(device,farLimits,error),error);Require(selection.Upload(context,world.Capture(),error),error);
    View view;
    auto run=[&](float mode,bool bound) {
        const float a[4]{x0,y0,1/FarObjectMap::kTexel,mode},b[4]{base,2,128,static_cast<float>(FarObjectMap::kSize)};
        selection.SetObjects(bound?map.Depth():nullptr,bound?map.Near():nullptr,a,b);
        Require(selection.Run(context,view,error),error);
        return Read<SelectionStats>(device,context,selection.Statistics(),1)[0];
    };
    const auto off=run(0,true);Require(off.roots==5&&off.objectRoots==0,"objects off: every far root draws");
    const auto dropped=run(1,true);
    Require(dropped.objectRoots==2&&dropped.roots==3,"a root under the object LOD (40 up) and one under a loaded cell's capture (20 up) are dropped; one under an overhang (300 up) and one within the tolerance (1 up) stay");
    const auto marked=run(2,true);Require(marked.objectRoots==2&&marked.roots==5,"marking keeps every root");
    const auto blades=Read<Blade>(device,context,selection.BladeBuffer(),marked.blades[0]+marked.blades[1]+marked.blades[2]+marked.blades[3]);
    unsigned red=0,plain=0;
    for(const auto& blade:blades) {
        const bool under=blade.position.x<8500;
        if(Marks::UnpackTint(blade.tint).marked) {Require(under,"only blades of roots under an object are marked");++red;}
        else {Require(!under,"every blade of a root under an object is marked");++plain;}
    }
    Require(red>0&&plain>0,"marked and plain blades are both drawn");
    const auto unbound=run(1,false);Require(unbound.roots==5&&unbound.objectRoots==0,"without the map bound every root stays");
    std::cout<<"Far grass off objects: object LOD depth map, loaded cells' layer, band 2..128 units, drop and mark: PASS\n";
}
}
void CheckSelection(D3D_DRIVER_TYPE driver) {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    CheckComputeSlots(device.Get(),context.Get());
    Selection selection;Limits limits;limits.maxRoots=100000;limits.maxBlades=1048576;std::string error;
    Require(selection.Create(device.Get(),limits,error),error);
    {
        Limits config;config.heightMin=config.heightMax=128;config.widthMin=config.widthMax=4;config.maxBlades=32768;
        const Vec3 positions[]{{0,0,0},{-280,0,0},{-900,0,0},{900,0,0},{0,-1000,0},{0,0,5000}};
        for(const float tuft:{0.0f,kTuftMost})for(bool reversed:{false,true})for(unsigned count:{1u,255u,256u,257u,1001u}) {
            config.tuftHeight=tuft;World world(config);world.Reset(1);std::vector<Root> roots;
            for(unsigned i=0;i<count;++i) {auto p=positions[i%6];p.y+=(i/6)*0.25f;Root root{p,i};if(i==0){root.edge=0.1f;root.scale=0.4f;}else if(tuft>0&&i%4==1)root.scale=1.25f*(1+tuft);roots.push_back(root);}world.Insert(1,roots,{});
            Selection culled;Require(culled.Create(device.Get(),config,error),error);Require(culled.Upload(context.Get(),world.Capture(),error),error);
            View v;v.cull=true;v.position={0,-320,45};v.view={1,0,0,0,0,0,1,0,0,1,0,0,0,-45,320,1};
            const float n=1,f=2000;v.projection={1.2f,0,0,0,0,1.8f,0,0,0,0,reversed?n/(n-f):f/(f-n),1,0,0,reversed?-n*f/(n-f):-n*f/(f-n),0};
            Require(culled.Run(context.Get(),v,error),error);const auto cpu=world.Build(v);const auto stats=Read<SelectionStats>(device.Get(),context.Get(),culled.Statistics(),1)[0];
            Require(stats.roots==cpu.roots&&stats.culledRoots==cpu.culledRoots,"CPU/GPU per-clump frustum parity including partial thread groups");
            if(count>6)Require(stats.culledRoots>0,"reject off-screen clumps within still-visible tiles");
            const auto blades=Read<Blade>(device.Get(),context.Get(),culled.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);unsigned offset=0;
            for(unsigned lod=0;lod<4;++lod) {Require(stats.blades[lod]==cpu.lod[lod].size(),"fine-cull LOD blade counts");Compare({blades.begin()+offset,blades.begin()+offset+stats.blades[lod]},cpu.lod[lod],0.002f);offset+=stats.blades[lod];}
        }
        {
            Limits plain=config;plain.tuftHeight=0;World world(plain);world.Reset(1);Root tall{{0,0,0},1};tall.scale=1.9f;world.Insert(1,std::span<const Root>(&tall,1),{});
            Selection strict;Require(strict.Create(device.Get(),plain,error),error);std::string refused;
            Require(!strict.Upload(context.Get(),world.Capture(),refused)&&!refused.empty(),"without tufts a root past 1.25 is refused, as before");
            Limits beyond=plain;beyond.tuftHeight=kTuftMost+0.1f;Selection none;Require(!none.Create(device.Get(),beyond,refused),"tufts past the most are refused");
        }
        std::cout<<"GPU clump culling: visible-tile rejection, CPU parity, forward/reversed depth, partial groups 1/255/256/257/1001: PASS\n";
    }
    {
        Limits config;config.heightMin=config.heightMax=40;config.maxBlades=32768;
        World world(config);world.Reset(1);std::vector<Root> roots;
        for(unsigned i=0;i<64;++i)roots.push_back(Root{{static_cast<float>(i%8)*16-64,static_cast<float>(i/8)*16+200,0},i*7919u+1});
        world.Insert(1,roots,{});
        Selection windy;Require(windy.Create(device.Get(),config,error),error);Require(windy.Upload(context.Get(),world.Capture(),error),error);
        View v;v.cull=true;v.position={0,-320,45};v.view={1,0,0,0,0,0,1,0,0,1,0,0,0,-45,320,1};
        const float n=1,f=2000;v.projection={1.2f,0,0,0,0,1.8f,0,0,0,0,f/(f-n),1,0,0,-n*f/(f-n),0};
        auto run=[&](const WindFrame& wind) {
            windy.SetWind(wind);Require(windy.Run(context.Get(),v,error),error);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),windy.Statistics(),1)[0];
            return Read<Blade>(device.Get(),context.Get(),windy.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        };
        auto unpack=[](std::uint32_t v){return std::pair{HalfToFloat(static_cast<std::uint16_t>(v&0xffff)),HalfToFloat(static_cast<std::uint16_t>(v>>16))};};
        const auto calm=run({});Require(!calm.empty(),"wind fixture draws blades");
        for(const auto& blade:calm)Require(blade.windNow==0&&blade.windPrev==0,"still air leaves no wind bend");
        WindFrame storm;storm.nowA[1]=storm.prevA[1]=300;
        storm.shape[0]=1;storm.shape[1]=1.0f/(150*150);storm.shape[2]=1.3f;storm.shape[3]=1;storm.scale[0]=1.0f/2500;storm.scale[1]=1.0f/600;
        const auto bent=run(storm);Require(bent.size()==calm.size(),"wind never changes which blades are drawn");
        for(const auto& blade:bent) {
            const auto [x,y]=unpack(blade.windNow);
            Require(x>0.3f&&std::abs(y)<0.05f*x,"wind bends grass the way the air goes");
            Require(x<=1.3f*1.3f*1.15f+0.01f,"wind bend stays bounded");
            Require(blade.windPrev==blade.windNow,"unchanged air carries no motion");
        }
        {
            std::array<SpeciesRow,kMaxSpecies> rows{};
            for(auto& row:rows) {row.dims[0]=config.heightMin;row.dims[1]=config.heightMax;row.dims[2]=config.widthMin;row.dims[3]=config.widthMax;row.style[0]=config.clumpCoherence;row.extra[1]=2;}
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(rows);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(SpeciesRow);
            const D3D11_SUBRESOURCE_DATA initial{rows.data(),0,0};
            ComPtr<ID3D11Buffer> buffer;ComPtr<ID3D11ShaderResourceView> srv;HR(device->CreateBuffer(&desc,&initial,&buffer));HR(device->CreateShaderResourceView(buffer.Get(),nullptr,&srv));
            windy.SetSpecies(srv.Get(),config.heightMax,config.widthMax);
            const auto stiff=run(storm);windy.SetSpecies(nullptr,0,0);
            Require(stiff.size()==bent.size(),"stiffness never changes which blades are drawn");
            for(std::size_t i=0;i<stiff.size();++i) {
                const float soft=unpack(bent[i].windNow).first,hard=unpack(stiff[i].windNow).first;
                Require(std::abs(hard-soft*0.5f)<0.01f+0.01f*soft,"a stiffness of 2 halves the wind's bend");
            }
        }
        storm.prevA[1]=150;const auto rising=run(storm);unsigned stronger=0;
        for(const auto& blade:rising)stronger+=unpack(blade.windNow).first>unpack(blade.windPrev).first;
        Require(stronger==rising.size(),"last frame's wind is carried beside this frame's for motion vectors");
        {
            WindFrame fronted=storm;fronted.prevA[1]=300;fronted.shape[2]=1.6f;
            const float a[4]{1,0,1,0},b[4]{0,1.0f,1.0f/520,1.0f/3200};
            windy.SetFronts(a,b);
            const auto gusty=run(fronted);
            float least=10,most=0;
            for(const auto& blade:gusty) {
                const float x=unpack(blade.windNow).first;least=std::min(least,x);most=std::max(most,x);
                Require(x<=1.6f*1.3f*1.15f*1.5f+0.01f,"a gust front's bend stays bounded (the largest bend, a blade's give, and a crest's push)");
                Require(blade.windPrev==blade.windNow,"steady air with fronts carries no motion");
            }
            Require(gusty.size()==calm.size()&&most>least+0.02f,"gust fronts vary the bend from place to place (from "+std::to_string(least)+" to "+std::to_string(most)+")");
            const float off[4]{};windy.SetFronts(a,off);
            Require(run(fronted).size()==calm.size(),"fronts off draws the same blades");
            const auto plain=run(fronted);
            const float still[4]{0,0,0,0},bandsB[4]{1.0f/40,1.0f/40,1,1};
            windy.SetBursts(still,bandsB);
            const auto burst=run(fronted);
            Require(burst.size()==plain.size(),"bursts never change which blades are drawn");
            float pushed=0,sprung=10;bool gusted=false;
            for(std::size_t i=0;i<burst.size();++i) {
                const float x=unpack(burst[i].windNow).first,base=unpack(plain[i].windNow).first;
                Require(x<=1.6f*1.3f*1.15f*(1+0.35f*1.25f)+0.01f,"a burst's bend stays bounded (the largest bend, a blade's give, a burst's push)");
                Require(burst[i].windPrev==burst[i].windNow,"steady bursts carry no motion");
                pushed=std::max(pushed,x/std::max(base,1e-3f));sprung=std::min(sprung,x/std::max(base,1e-3f));
                gusted=gusted||HalfToFloat(static_cast<std::uint16_t>(burst[i].gustShade&0xffff))>0.05f;
            }
            Require(pushed>1.1f&&sprung<0.98f&&gusted,"bursts push some clumps past the air's bend and spring others back (from "+std::to_string(sprung)+" to "+std::to_string(pushed)+" of it), and shake them");
            const float moved[4]{0,0,13,0};windy.SetBursts(moved,bandsB);
            unsigned changed=0;for(const auto& blade:run(fronted))changed+=blade.windPrev!=blade.windNow;
            Require(changed>0,"a burst's last frame is carried beside this frame's for motion vectors");
            const float noneB[4]{1.0f/40,1.0f/40,0,1};windy.SetBursts(moved,noneB);
            const auto none=run(fronted);bool same=none.size()==plain.size();
            for(std::size_t i=0;same&&i<none.size();++i)same=none[i].windNow==plain[i].windNow&&none[i].windPrev==plain[i].windPrev;
            Require(same,"bursts off leave the air's bend alone");
            windy.SetBursts(still,still);
            {
                std::vector<Blade> waved;float clock=-1;
                for(int k=0;k<32&&clock<0;++k) {
                    const float b[4]{1.0f/40,1.0f/100000,1,k*0.5f};windy.SetHonami(still,b);
                    auto r=run(fronted);bool differs=false;
                    for(std::size_t i=0;i<r.size()&&i<plain.size()&&!differs;++i)differs=r[i].windNow!=plain[i].windNow;
                    if(differs) {waved=std::move(r);clock=k*0.5f;}
                }
                Require(clock>=0,"the honami's packets cover the fixture at some clock");
                Require(waved.size()==plain.size(),"honami never changes which blades are drawn");
                float most=0,least=10;bool shaken=false;
                for(std::size_t i=0;i<waved.size();++i) {
                    const float x=unpack(waved[i].windNow).first,base=unpack(plain[i].windNow).first;
                    Require(x<=1.6f*1.3f*1.15f*1.35f+0.01f,"a honami crest's bend stays bounded (the largest bend, a blade's give, a crest's push)");
                    Require(waved[i].windPrev==waved[i].windNow,"steady honami carries no motion");
                    most=std::max(most,x/std::max(base,1e-3f));least=std::min(least,x/std::max(base,1e-3f));
                    shaken=shaken||HalfToFloat(static_cast<std::uint16_t>(waved[i].gustShade&0xffff))>0.05f;
                }
                Require(most>1.05f&&least>0.999f&&shaken,"honami pushes some clumps past the air's bend and none short of it (from "+std::to_string(least)+" to "+std::to_string(most)+" of it), and shakes them");
                const float rolled[4]{0,0,13,0},rolling[4]{1.0f/40,1.0f/100000,1,clock};windy.SetHonami(rolled,rolling);
                unsigned changed=0;for(const auto& blade:run(fronted))changed+=blade.windPrev!=blade.windNow;
                Require(changed>0,"the honami's last frame is carried beside this frame's for motion vectors");
                const float honamiOff[4]{1.0f/40,1.0f/100000,0,clock};windy.SetHonami(rolled,honamiOff);
                const auto calmed=run(fronted);bool alone=calmed.size()==plain.size();
                for(std::size_t i=0;alone&&i<calmed.size();++i)alone=calmed[i].windNow==plain[i].windNow&&calmed[i].windPrev==plain[i].windPrev;
                Require(alone,"honami off leaves the air's bend alone");
                windy.SetHonami(still,still);
            }
            {
                std::vector<Blade> buffeted;float clock=-1;
                for(int k=0;k<48&&clock<0;++k) {
                    const float b[4]{1.0f/700,1,k*0.37f,k*0.37f};windy.SetBuffet(still,b);
                    auto r=run(fronted);bool differs=false;
                    for(std::size_t i=0;i<r.size()&&i<plain.size()&&!differs;++i)differs=r[i].windNow!=plain[i].windNow;
                    if(differs) {buffeted=std::move(r);clock=k*0.37f;}
                }
                Require(clock>=0,"a buffeting cell covers the fixture at some clock");
                Require(buffeted.size()==plain.size(),"buffeting never changes which blades are drawn");
                float most=0,least=10;bool shaken=false;
                for(std::size_t i=0;i<buffeted.size();++i) {
                    const float x=unpack(buffeted[i].windNow).first,base=unpack(plain[i].windNow).first;
                    Require(x<=1.6f*1.3f*1.15f*1.35f+0.01f,"a buffeting cell's bend stays bounded (the largest bend, a blade's give, a cell's push)");
                    Require(buffeted[i].windPrev==buffeted[i].windNow,"a steady cell carries no motion");
                    most=std::max(most,x/std::max(base,1e-3f));least=std::min(least,x/std::max(base,1e-3f));
                    shaken=shaken||HalfToFloat(static_cast<std::uint16_t>(buffeted[i].gustShade&0xffff))>0.02f;
                }
                Require(most>1.01f&&least>0.999f&&shaken,"buffeting pushes clumps past the air's bend and none short of it (from "+std::to_string(least)+" to "+std::to_string(most)+" of it), and shakes them");
                const float flaring[4]{1.0f/700,1,clock,clock-0.3f};windy.SetBuffet(still,flaring);
                unsigned changed=0;for(const auto& blade:run(fronted))changed+=blade.windPrev!=blade.windNow;
                Require(changed>0,"a cell's last frame is carried beside this frame's for motion vectors");
                const float buffetOff[4]{1.0f/700,0,clock,clock-0.3f};windy.SetBuffet(still,buffetOff);
                const auto calmed=run(fronted);bool alone=calmed.size()==plain.size();
                for(std::size_t i=0;alone&&i<calmed.size();++i)alone=calmed[i].windNow==plain[i].windNow&&calmed[i].windPrev==plain[i].windPrev;
                Require(alone,"buffeting off leaves the air's bend alone");
                windy.SetBuffet(still,still);
            }
        }
        {
            GrassWind w;WindConstants c;
            w.Update(0.016f,0,true,0.1f,0,c);
            const float calmFronts=w.State().frontAmplitude;
            Require(w.State().frontMix==0&&std::abs(w.State().fronts[1]+1)<1e-3f,"the first set lies along the wind (from north, so towards south)");
            for(int i=0;i<200;++i)w.Update(0.05f,i*0.05,true,1.0f,1.5708f,c);
            bool faded=false;
            for(int i=0;i<400&&!faded;++i) {w.Update(0.05f,10+i*0.05,true,1.0f,1.5708f,c);faded=w.State().frontMix==0&&std::abs(w.State().fronts[0]+1)<0.05f&&w.State().frontPresence>=1;}
            Require(faded,"once the wind has turned, a set along it has faded in");
            Require(w.State().frontAmplitude>calmFronts*3,"fronts are much stronger in a storm than in calm air");
            GrassWind s;
            s.Update(0.016f,0,true,0.14f,0.1f,c);
            int comebacks=0;bool wasOut=false,mixed=false;float leastMidTurn=1;
            for(int i=0;i<1600;++i) {
                const float t=i*0.05f,from=0.1f+3.1416f*std::min(t/40.0f,1.0f);
                s.Update(0.05f,t,true,0.14f,from,c);
                const auto& st=s.State();
                mixed=mixed||st.frontMix!=0||st.fronts[0]!=st.fronts[2]||st.fronts[1]!=st.fronts[3];
                if(st.frontPresence<=0)wasOut=true;
                if(wasOut&&st.frontPresence>=1) {++comebacks;wasOut=false;}
                if(t>12&&t<38)leastMidTurn=std::min(leastMidTurn,st.frontPresence);
            }
            const auto& settled=s.State();
            const float towards=0.1f+3.1416f+3.1416f;
            Require(!mixed,"one set at a time: no crossfade between two sets");
            Require(leastMidTurn<0.05f&&comebacks==1,"a long turn fades the fronts out and brings them back once ("+std::to_string(comebacks)+" times)");
            Require(settled.frontPresence>=1&&settled.fronts[0]*std::sin(towards)+settled.fronts[1]*std::cos(towards)>0.99f,"after the turn the set lies along the settled wind");
            GrassWind wobble;float least=1;
            for(int i=0;i<1200;++i) {wobble.Update(0.05f,i*0.05,true,0.14f,3.1416f+0.12f*std::sin(i*0.05f*1.2566f),c);if(i>100)least=std::min(least,wobble.State().frontPresence);}
            Require(least>=1,"a wind wobbling within the turn limit keeps its fronts");
            {
                WindConstants bc;GrassWind calmBursts,stormBursts;
                for(int i=0;i<100;++i) {calmBursts.Update(0.05f,i*0.05,true,0.0f,0,bc);stormBursts.Update(0.05f,i*0.05,true,1.0f,0,bc);}
                const auto& cb=calmBursts.State();const auto& sb=stormBursts.State();
                Require(std::abs(cb.bursts[3]-400)<0.01f&&std::abs(cb.bursts[1]+2000)<1&&std::abs(cb.bursts[0])<1,"bursts travel downwind at their least speed in calm air ("+std::to_string(cb.bursts[1])+" in 5 s)");
                Require(std::abs(sb.bursts[3]-3*bc.stormSpeed)<0.01f&&sb.bursts[2]<cb.bursts[2]&&cb.bursts[2]>1,"bursts travel at three times a storm's air, and hit harder in calm air");
                WindConstants offC;offC.burstAmplitude=0;GrassWind offW;offW.Update(0.05f,0,true,0.5f,0,offC);
                Require(offW.State().bursts[2]==0,"NMN_WindBursts=0: no bursts");
                GrassWind turning;bool outWithFronts=false;
                for(int i=0;i<600;++i) {
                    turning.Update(0.05f,i*0.05,true,0.14f,0.1f+3.1416f*std::min(i*0.05f/20.0f,1.0f),bc);
                    if(turning.State().frontPresence<=0)outWithFronts=turning.State().bursts[2]==0;
                }
                Require(outWithFronts,"bursts go out with the fronts while the wind turns");
            }
            {
                for(float s:{0.0f,0.2f,0.5f,1.0f}) {
                    float share[kWindMoods],total=0;
                    for(int m=0;m<kWindMoods;++m) {share[m]=WindMoodWeight(m,s)*WindMoodMeanSeconds(m);total+=share[m];}
                    for(int i:{0,1,2,3,5}) {
                        float mean=0;
                        for(int m=0;m<kWindMoods;++m) {float f[6],veer=0;GrassWind::MoodFactors(m,s,1,f,veer);mean+=share[m]/total*f[i];}
                        Require(std::abs(mean-1)<1e-3f,"a mood factor averages 1 over the moods' time ("+std::to_string(mean)+")");
                    }
                    for(int m=0;m<kWindMoods;++m) {
                        float f[6],veer=1;GrassWind::MoodFactors(m,s,0,f,veer);
                        Require(f[0]==1&&f[1]==1&&f[2]==1&&f[3]==1&&f[4]==1&&f[5]==1&&veer==0,"NMN_WindMoods=0: one mood");
                    }
                }
                WindConstants mc;mc.moods=1;GrassWind g;
                bool seen[kWindMoods]{};double speedSum=0;float worstStep=0,lastSpeed=-1,lullRate=0,squallVeer=0;unsigned settledLull=0,settledSquall=0;
                const float sky=mc.calmSpeed+(mc.stormSpeed-mc.calmSpeed)*0.5f;const int steps=3*3600*10;
                for(int i=0;i<steps;++i) {
                    g.Update(0.1f,i*0.1,true,0.5f,0,mc);const auto& st=g.State();
                    seen[st.mood]=true;
                    const float speed=std::hypot(st.a[1],st.a[2]);speedSum+=speed;
                    if(lastSpeed>=0)worstStep=std::max(worstStep,std::abs(speed-lastSpeed));
                    lastSpeed=speed;
                    const float into=st.moodSeconds-st.moodLeft;
                    if(st.mood==kWindLull&&into>16) {++settledLull;lullRate=std::max(lullRate,st.burstRate);}
                    if(st.mood==kWindSquall&&into>4) {++settledSquall;squallVeer=std::max(squallVeer,st.veer);}
                }
                const float mean=static_cast<float>(speedSum/steps);
                Require(seen[kWindLull]&&seen[kWindBreeze]&&seen[kWindGusty]&&seen[kWindSquall],"every mood comes in three hours of a half-storm sky");
                Require(std::abs(mean/sky-1)<0.08f,"the air's mean speed over the moods is the sky's ("+std::to_string(mean)+" against "+std::to_string(sky)+")");
                Require(worstStep<0.12f*sky,"a mood blends in rather than jumping ("+std::to_string(worstStep)+" u/s in a tenth of a second)");
                Require(settledLull>0&&lullRate<0.03f,"a settled lull holds no bursts ("+std::to_string(lullRate)+" of the bands)");
                Require(settledSquall>0&&squallVeer>18,"a squall veers the air ("+std::to_string(squallVeer)+" degrees)");
                WindConstants wc;wc.wander=10;GrassWind wg;float right=0,left=0,leastPresence=1;bool along=true;
                for(int i=0;i<6000;++i) {
                    wg.Update(0.1f,i*0.1,true,0.5f,0,wc);const auto& st=wg.State();
                    right=std::max(right,st.wander);left=std::min(left,st.wander);leastPresence=std::min(leastPresence,st.frontPresence);
                    const float r=(180+st.wander)*0.0174532925f;
                    along=along&&st.towardsX*std::sin(r)+st.towardsY*std::cos(r)>0.9999f&&st.veer==0;
                }
                Require(right<=10.01f&&left>=-10.01f&&right-left>8&&along,"the air wanders within its degrees ("+std::to_string(left)+" to "+std::to_string(right)+")");
                Require(leastPresence>=1,"wandering never fades the fronts");
                WindConstants hc;hc.honami=1;GrassWind hg;
                for(int i=0;i<50;++i)hg.Update(0.1f,i*0.1,true,0.5f,0,hc);
                const auto& hs=hg.State();const float roll=1.6f*sky*5;
                Require(std::abs(hs.honami[2]-kHonamiCrest)<1e-3f&&std::abs(hs.honami[1]+roll)<1&&std::abs(hs.honami[0])<1,"honami rolls downwind at 1.6 times the air ("+std::to_string(hs.honami[1])+" in 5 s)");
                GrassWind stillAir;stillAir.Update(0.1f,0,true,0,0,hc);
                WindConstants hOff;GrassWind offH;offH.Update(0.1f,0,true,0.5f,0,hOff);
                Require(stillAir.State().honami[2]==0&&offH.State().honami[2]==0,"no honami in still air or at NMN_WindHonami=0");
                WindConstants sc;sc.storm=1;sc.moods=1;WindConstants noStorm=sc;noStorm.storm=0;
                auto levelAt=[](float sky,float wet,const WindConstants& k){GrassWind lg;lg.Update(0.1f,0,true,sky,0,k,wet);return lg.State().storm;};
                Require(levelAt(0.1f,0,sc)==0&&levelAt(0.9f,1,noStorm)==0&&std::abs(levelAt(0,1,sc)-0.6f)<1e-4f&&levelAt(0.7f,0,sc)==1,"the storm level: none in calm dry air or off, 0.6 in rain, full in a storm");
                GrassWind sg;double lullSeconds=0,busySeconds=0,spellSum=0;unsigned spellCount=0;float lastSpell=-1,swingMost=0,swingLeast=0,rateLeast=1,slowest=1e9f;bool buffeting=false;
                for(int i=0;i<3600*10;++i) {
                    sg.Update(0.1f,i*0.1,true,0.8f,0,sc);const auto& st=sg.State();
                    if(st.mood==kWindLull)lullSeconds+=0.1;else if(st.mood>=kWindGusty)busySeconds+=0.1;
                    if(st.moodSeconds!=lastSpell) {lastSpell=st.moodSeconds;spellSum+=st.moodSeconds;++spellCount;}
                    swingMost=std::max(swingMost,st.swing);swingLeast=std::min(swingLeast,st.swing);
                    buffeting=buffeting||st.buffet[2]>0.5f;slowest=std::min(slowest,st.bursts[3]);
                    if(st.mood!=kWindLull&&st.moodSeconds-st.moodLeft>8)rateLeast=std::min(rateLeast,st.burstRate);
                }
                const double meanSpell=spellCount?spellSum/spellCount:0;
                Require(lullSeconds<360&&busySeconds>2160,"a storm is gusty or squalling most of the time (lulls "+std::to_string(lullSeconds)+" s, gusty or squalls "+std::to_string(busySeconds)+" s of an hour)");
                Require(meanSpell>0&&meanSpell<16,"a storm's spells are short ("+std::to_string(meanSpell)+" s on average)");
                Require(rateLeast>0.55f&&slowest>=sc.burstSpeed*1.75f-0.01f,"a storm fills more bands with bursts ("+std::to_string(rateLeast)+" at least, out of a lull) and sends them faster");
                Require(buffeting&&swingMost<=8.01f&&swingLeast>=-8.01f&&swingMost-swingLeast>8,"a storm buffets and swings the air within 8 degrees ("+std::to_string(swingLeast)+" to "+std::to_string(swingMost)+")");
                GrassWind calmDry;for(int i=0;i<100;++i)calmDry.Update(0.1f,i*0.1,true,0.1f,0,sc);
                Require(calmDry.State().buffet[2]==0&&calmDry.State().swing==0,"calm dry air: no buffeting, no swing");
            }
            WindConstants floored;floored.least=0.5f;
            auto speedAt=[&](bool valid,float sky){GrassWind g;g.Update(0.016f,0,valid,sky,0,floored);return std::hypot(g.State().a[1],g.State().a[2]);};
            const float halfway=floored.calmSpeed+(floored.stormSpeed-floored.calmSpeed)*0.5f,strong=floored.calmSpeed+(floored.stormSpeed-floored.calmSpeed)*0.8f;
            GrassWind calmSky;calmSky.Update(0.016f,0,true,0.04f,0,c);
            Require(std::abs(speedAt(true,0.04f)-halfway)<0.01f&&std::abs(speedAt(false,0)-halfway)<0.01f&&std::abs(speedAt(true,0.8f)-strong)<0.01f&&
                std::abs(std::hypot(calmSky.State().a[1],calmSky.State().a[2])-(c.calmSpeed+(c.stormSpeed-c.calmSpeed)*0.04f))<0.01f,"the least wind lifts a calm sky, not a windy one; 0 keeps the sky's");
        }
        std::cout<<"GPU wind: still air, storm bend along the air, bounded, previous frame carried, gust fronts, gust bursts, honami, buffeting, moods, wander, storms, the least wind: PASS\n";
        auto widths=[&](float full,float keepScale,bool on) {
            windy.SetWind({});windy.SetThinning(full,keepScale,on);
            Require(windy.Run(context.Get(),v,error),error);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),windy.Statistics(),1)[0];
            auto blades=Read<Blade>(device.Get(),context.Get(),windy.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
            std::sort(blades.begin(),blades.end(),[](const Blade& a,const Blade& b){return Identity(a)<Identity(b);});
            return blades;
        };
        const auto plain=widths(0,0,false),inside=widths(100000,0.5f,true),thinned=widths(100,0.5f,true),capped=widths(100,0.01f,true);
        Require(plain.size()==thinned.size()&&plain.size()==capped.size(),"thinning compensation never changes which blades are drawn");
        for(std::size_t i=0;i<plain.size();++i) {
            const float distance=std::hypot(plain[i].position.x-v.position.x,plain[i].position.y-v.position.y);
            const float p=std::min(1.0f,0.5f*(100/distance)*(100/distance));
            Require(std::abs(inside[i].width/plain[i].width-std::min(2.5f,1/0.5f))<0.01f,"inside full density, a keep scale under 1 still compensates its own rate");
            Require(std::abs(thinned[i].width/plain[i].width-std::min(2.5f,1/p))<0.01f,"kept blades widen by 1/p");
            Require(std::abs(capped[i].width/plain[i].width-2.5f)<0.01f,"width compensation is capped at 2.5");
        }
        windy.SetThinning(0,0,false);
        std::cout<<"GPU far thinning: widths compensate the keep rate, capped: PASS\n";
        {
            float closest=1e30f,farthest=0;
            for(const auto& b:plain) {const float d=std::hypot(b.position.x-v.position.x,b.position.y-v.position.y);closest=std::min(closest,d);farthest=std::max(farthest,d);}
            FarHandover h;h.start=closest;h.end=(closest+farthest)*0.5f;h.taperEnd=farthest;h.atStart=3;h.atEnd=2;h.active=true;
            windy.SetHandover(h);const auto widened=widths(0,0,false);
            windy.SetHandover({});const auto again=widths(0,0,false);
            Require(widened.size()==plain.size()&&again.size()==plain.size(),"the handover's widening never changes which blades are drawn");
            unsigned inBand=0,inTaper=0;
            for(std::size_t i=0;i<plain.size();++i) {
                const float d=std::hypot(plain[i].position.x-v.position.x,plain[i].position.y-v.position.y),expected=HandoverWidth(h,d);
                Require(std::abs(widened[i].width/plain[i].width-expected)<0.01f*expected,"far blades widen by HandoverWidth at their distance");
                Require(std::abs(again[i].width-plain[i].width)<1e-5f,"and are their own width with it off");
                inBand+=d<=h.end?1u:0u;inTaper+=d>h.end?1u:0u;
            }
            Require(inBand>0&&inTaper>0,"the fixture spans the band and the taper");
        }
        std::cout<<"GPU far handover: far blades widen to the near grass's cover across the band, back to their own beyond: PASS\n";
        Limits nearConfig=config;nearConfig.nearBlades=nearConfig.farBlades=6;
        World field(nearConfig);field.Reset(1);std::vector<Root> generated;
        for(unsigned i=0;i<400;++i) {Root r{{static_cast<float>(i%20)*12-120,static_cast<float>(i/20)*12+200,0},i*2654435761u+977u};r.spawnTime=0;generated.push_back(r);}
        generated.push_back(Root{{4,206,0},12345u});
        field.Insert(1,generated,{});
        Selection nearSelection;Require(nearSelection.Create(device.Get(),nearConfig,error)&&nearSelection.Upload(context.Get(),field.Capture(),error),error);
        View grown=v;grown.time=10;const Vec3 player{0,-320,0};
        auto byRoot=[&](const NearThinning& thinning) {
            nearSelection.SetNearThinning(player,thinning);Require(nearSelection.Run(context.Get(),grown,error),error);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),nearSelection.Statistics(),1)[0];
            std::map<std::pair<float,float>,std::vector<Blade>> out;
            for(const auto& b:Read<Blade>(device.Get(),context.Get(),nearSelection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]))out[{b.position.x,b.position.y}].push_back(b);
            for(auto& [key,list]:out)std::sort(list.begin(),list.end(),[](const Blade& a,const Blade& b){return a.phase<b.phase;});
            return out;
        };
        NearThinning thinning;thinning.full=400;
        const auto full=byRoot({}),thin=byRoot(thinning);
        unsigned dropped=0,faded=0;
        for(const auto& root:generated) {
            const std::pair key{root.position.x,root.position.y};
            Require(full.contains(key)&&full.at(key).size()==6,"near thinning fixture draws every root");
            const float d=std::hypot(root.position.x-player.x,root.position.y-player.y),s=thinning.Scale(d);
            const float fade=root.spawnTime<0?1.0f:std::clamp((s-RootRank(root.seed))/(thinning.band*s),0.0f,1.0f);
            if(fade<=0) {Require(!thin.contains(key)&&!thinning.Wanted(root.seed,d),"a root the CPU would not want draws nothing");++dropped;continue;}
            Require(thin.contains(key)&&thin.at(key).size()==6&&thinning.Wanted(root.seed,d),"a wanted root draws all its blades");
            const float expected=root.spawnTime<0?1.0f:fade*std::min(thinning.widthCap,1/NearCoverage(s,thinning.band));
            for(std::size_t b=0;b<6;++b)Require(std::abs(thin.at(key)[b].width/full.at(key)[b].width-expected)<0.01f*expected+1e-4f,"kept blades fade and widen by the CPU's rule");
            faded+=fade<1?1u:0u;
        }
        Require(dropped>0&&dropped<400&&faded>0,"the fixture spans dropped, faded and whole roots");
        std::cout<<"GPU near thinning: "<<dropped<<" of 400 roots dropped, "<<faded<<" faded, widths as the CPU rule, native root whole: PASS\n";
    }
    {
        Limits config;config.heightMin=config.heightMax=40;config.maxBlades=65536;config.maxRoots=4096;config.maxTiles=64;
        World world(config);world.Reset(1);std::vector<Root> roots;
        for(unsigned i=0;i<900;++i)roots.push_back(Root{{static_cast<float>(i%30)*16-240,static_cast<float>(i/30)*16+150,0},i*2654435761u+7u});
        world.Insert(1,roots,{});const auto snapshot=world.Capture();
        View v;v.cull=true;v.position={0,-320,45};v.view={1,0,0,0,0,0,1,0,0,1,0,0,0,-45,320,1};
        const float n=1,f=2000;v.projection={1.2f,0,0,0,0,1.8f,0,0,0,0,f/(f-n),1,0,0,-n*f/(f-n),0};
        auto blades=[&](Selection& s) {
            Require(s.Run(context.Get(),v,error),error);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),s.Statistics(),1)[0];
            auto out=Read<Blade>(device.Get(),context.Get(),s.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
            std::sort(out.begin(),out.end(),[](const Blade& a,const Blade& b){return Identity(a)<Identity(b);});
            return out;
        };
        Selection direct;Require(direct.Create(device.Get(),config,error)&&direct.Upload(context.Get(),snapshot,error),error);
        const auto expected=blades(direct);
        Selection staged;Require(staged.Create(device.Get(),config,error),error);
        auto copy=snapshot;Require(staged.Stage(device.Get(),std::move(copy),false,error),error);
        unsigned calls=0;bool swapped=false;
        while(!swapped) {
            Require(staged.RootCount()==0,"the previous (empty) placement stays until the swap");
            Require(staged.ContinueStage(context.Get(),4096,swapped,error),error);
            Require(++calls<1000,"staging finishes");
        }
        Require(calls>5&&!staged.Staging()&&staged.RootCount()==snapshot.roots.size(),"staging took several slices and swapped in whole");
        const auto got=blades(staged);
        Require(got.size()==expected.size()&&std::memcmp(got.data(),expected.data(),got.size()*sizeof(Blade))==0,"staged placement selects exactly what a direct upload does");
        {
            auto bad=snapshot;bad.roots.front().root.normal={0,0,0};
            Require(ValidSnapshot(snapshot)&&!ValidSnapshot(bad),"the placement check runs on the CPU alone");
            Require(!staged.Stage(device.Get(),std::move(bad),false,error)&&!staged.Staging()&&staged.RootCount()==snapshot.roots.size(),
                "an unchecked invalid placement is refused and the current one keeps drawing");
            error.clear();
        }
        staged.Clear();Require(staged.RootCount()==0&&!staged.Staging(),"clear drops the placement");
        std::cout<<"Staged placement: "<<calls<<" slices of 4 KiB, previous placement kept until the swap, identical selection: PASS\n";
    }
    {
        Limits config;config.tileSize=128;config.maxRoots=1024;config.maxTiles=16;config.maxBlades=16384;
        World resident(config);resident.Reset(1);Selection gpu;Require(gpu.Create(device.Get(),config,error),error);
        Root initial[]{{{10,10,0},1},{{140,10,0},2}};resident.Insert(1,initial,{});
        Require(gpu.Upload(context.Get(),resident.Capture(),error),error);
        auto revision=resident.Revision();const auto layout=resident.Topology();const auto original=resident.Capture();
        auto apply=[&] {
            const auto roots=resident.RootUpdatesSince(revision);const auto tiles=resident.TileUpdatesSince(revision);
            Require(roots.has_value()&&tiles.has_value(),"resident delta history available");
            Require(gpu.UpdatePlacement(context.Get(),*roots,*tiles,resident.RootSlots(),resident.TileSlots(),error),error);revision=resident.Revision();
            View v;v.time=2;Require(gpu.Run(context.Get(),v,error),error);const auto cpu=resident.Build(v);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),gpu.Statistics(),1)[0];
            Require(stats.roots==resident.RootCount()&&stats.tiles==resident.TileCount(),"retired slots must not count as visible roots or tiles");
            const auto blades=Read<Blade>(device.Get(),context.Get(),gpu.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);unsigned offset=0;
            for(unsigned lod=0;lod<4;++lod) {Require(stats.blades[lod]==cpu.lod[lod].size(),"resident incremental LOD counts");Compare({blades.begin()+offset,blades.begin()+offset+stats.blades[lod]},cpu.lod[lod],0.002f);offset+=stats.blades[lod];}
        };
        Root more[]{{{20,20,0},3},{{270,10,0},4}};resident.Insert(1,more,{});apply();
        Require(resident.Topology()==layout&&resident.Capture().roots[0].root.seed==original.roots[0].root.seed,"insertion preserves existing GPU root indices");
        const std::array<SourceTile,1> keep{{{0,0}}};resident.RetainTerrainTiles(keep);apply();
        Require(resident.RootCount()==2&&resident.RootSlots()==4,"retirement leaves bounded inactive reusable slots");
        Selection recovery;Require(recovery.Create(device.Get(),config,error),error);Require(recovery.Upload(context.Get(),resident.Capture(),error),error);
        Require(recovery.Run(context.Get(),View{},error),error);
        Require(Read<SelectionStats>(device.Get(),context.Get(),recovery.Statistics(),1)[0].roots==2,"full snapshot recovery preserves inactive slots without stale roots");
        Root reused[]{{{400,10,0},5},{{450,20,0},6}};resident.Insert(1,reused,{});apply();
        Require(resident.RootSlots()==4&&resident.TileSlots()==3,"retired root and tile slots are reused");
        resident.RetainTerrainTiles(keep);Root replacement{{520,10,0},7};resident.Insert(1,{&replacement,1},{});apply();
        Require(resident.RootCount()==3,"deactivation and replacement within one delta keep only latest slot values");
        resident.RetainTerrainTiles({});apply();Require(resident.RootCount()==0&&resident.RootSlots()==4,"empty resident field safely skips stale root storage");
        resident.Reset(1);Require(gpu.Upload(context.Get(),resident.Capture(),error),error);revision=resident.Revision();
        std::vector<Root> batch;for(unsigned i=0;i<512;++i)batch.push_back({{static_cast<float>(i%100+1),static_cast<float>(i/100+1),0},i});
        resident.Insert(1,batch,{});const auto calls=gpu.UploadCalls(),bytes=gpu.UploadedBytes();apply();
        Require(gpu.UploadCalls()==calls+2&&gpu.UploadedBytes()==bytes+512*sizeof(GpuRoot)+sizeof(GpuTile),"512 adjacent roots and one tile coalesce into exactly two uploads");
        Require(!gpu.UpdatePlacement(context.Get(),{},{},resident.RootSlots()+1,resident.TileSlots(),error),"reject exposing uninitialized appended GPU slots");
        std::cout<<"Resident streaming: append/retire/reuse, stable survivors, no stale blades, merged latest writes, coalesced 512-root upload, invalid-slot rejection: PASS\n";
    }
    ComPtr<ID3D11Buffer> sentinelCb,sentinelBuffer;ComPtr<ID3D11UnorderedAccessView> sentinelUav;
    D3D11_BUFFER_DESC sentinelDesc{};sentinelDesc.ByteWidth=16;sentinelDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    HR(device->CreateBuffer(&sentinelDesc,nullptr,&sentinelCb));
    sentinelDesc.ByteWidth=4;sentinelDesc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;sentinelDesc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;sentinelDesc.StructureByteStride=4;
    HR(device->CreateBuffer(&sentinelDesc,nullptr,&sentinelBuffer));HR(device->CreateUnorderedAccessView(sentinelBuffer.Get(),nullptr,&sentinelUav));
    auto* originalCb=sentinelCb.Get();auto* originalUav=sentinelUav.Get();context->CSSetConstantBuffers(0,1,&originalCb);context->CSSetUnorderedAccessViews(4,1,&originalUav,nullptr);
    std::vector<Root> input;
    for(unsigned i=0;i<66001;++i) {
        Vec3 p{static_cast<float>((i%3)*5000+(i%128)*3),static_cast<float>(i/128)*3,0};input.push_back({p,PositionSeed(p)});
    }
    View view;
    for(unsigned size:{0u,1u,255u,256u,257u,66001u}) {
        World world(limits);world.Reset(1);world.Insert(1,std::span(input.data(),size),{});
        Require(selection.Upload(context.Get(),world.Capture(),error),error);
        Require(selection.Run(context.Get(),view,error),error);
        const auto stats=Read<SelectionStats>(device.Get(),context.Get(),selection.Statistics(),1)[0];
        const auto args=Read<std::array<unsigned,4>>(device.Get(),context.Get(),selection.Arguments(),4);
        auto reference=world.Build(view);unsigned base=0;
        const auto generated=Read<Blade>(device.Get(),context.Get(),selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
        for(unsigned lod=0;lod<4;++lod) {
            Require(stats.blades[lod]==reference.lod[lod].size(),"GPU/CPU LOD count disagreement at "+std::to_string(size));
            Require(args[lod][0]==(lod==0?36u:lod==3?12u:18u)&&args[lod][1]==stats.blades[lod]&&args[lod][2]==0&&args[lod][3]==0,"indirect draw arguments with explicit shader offsets");
            Compare({generated.begin()+base,generated.begin()+base+stats.blades[lod]},reference.lod[lod]);base+=stats.blades[lod];
        }
        Require(stats.dropped==0&&stats.roots==reference.roots&&stats.sourceRoots==world.RootCount(),"GPU statistics / hierarchical prefix scan");
        for(unsigned lod=0;lod<4;++lod)Require(stats.requestedBlades[lod]==stats.blades[lod],"uncapped GPU demand telemetry agrees with selected blades");
    }
    World grounded(limits);grounded.Reset(1);Root source{{0,0,0},123};grounded.Insert(1,{&source,1},{});
    Require(selection.Upload(context.Get(),grounded.Capture(),error),error);const auto groundRevision=grounded.Revision();
    std::array<GroundPoint,5> groundSamples{};groundSamples[1].height=2.7f;groundSamples[2].height=6.3f;groundSamples[3].height=-6.3f;groundSamples[4].height=-2.7f;
    const auto patch=FitGroundPatch(source,18,groundSamples);
    grounded.RefineGround({},1000,1,1,[&](const Root&){return patch;});
    const auto patches=grounded.RootUpdatesSince(groundRevision);Require(patches&&patches->size()==1,"one terrain patch must produce one incremental GPU record");
    Require(selection.UpdateRoots(context.Get(),*patches,error),error);
    for(float time:{1.0f,1.175f,1.5f}) {
        view.time=time;Require(selection.Run(context.Get(),view,error),error);
        const auto cpu=grounded.Build(view);
        const auto gpu=Read<Blade>(device.Get(),context.Get(),selection.BladeBuffer(),static_cast<unsigned>(cpu.lod[0].size()));
        Compare(gpu,cpu.lod[0],0.002f);
    }
    view.time=0;
    for(float coherence:{0.0f,0.30f,0.45f}) {
        Limits style=limits;style.clumpCoherence=coherence;World shaped(style);shaped.Reset(1);
        const Root roots[]{{{0,0,0},123},{{100,0,0},456}};shaped.Insert(1,roots,{});
        Selection gpu;Require(gpu.Create(device.Get(),style,error),error);Require(gpu.Upload(context.Get(),shaped.Capture(),error),error);
        Require(gpu.Run(context.Get(),view,error),error);const auto cpu=shaped.Build(view);
        Compare(Read<Blade>(device.Get(),context.Get(),gpu.BladeBuffer(),static_cast<unsigned>(cpu.lod[0].size())),cpu.lod[0],0.002f);
    }
    {
        World generated(limits);generated.Reset(1);
        std::vector<Root> births{{{0,0,0},1},{{2000,0,0},2},{{7900,0,0},3},{{8100,0,0},4},{{12000,0,0},5}};
        for(auto& root:births)root.spawnTime=1;
        births.back().spawnTime=-1;
        generated.Insert(1,births,{});Require(selection.Upload(context.Get(),generated.Capture(),error),error);
        for(float time:{1.0f,1.175f,1.5f}) {
            view.time=time;Require(selection.Run(context.Get(),view,error),error);
            const auto cpu=generated.Build(view);const auto stats=Read<SelectionStats>(device.Get(),context.Get(),selection.Statistics(),1)[0];
            Require(stats.roots==4,"generated range excludes outer root while retaining distant native root");
            Require(stats.probes[0].time==time&&stats.probes[0].birth==1,"GPU visibility probes report actual simulation/birth clocks");
            if(time==1)Require(stats.probes[0].height==0&&stats.probes[0].width==0,"GPU diagnostic exposes counted zero-size newborn blades");
            if(time>=1.5f)Require(stats.probes[0].height>=limits.heightMin&&stats.probes[0].width>0,"GPU diagnostic confirms mature blades have nonzero dimensions");
            const auto gpu=Read<Blade>(device.Get(),context.Get(),selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);unsigned offset=0;
            for(unsigned lod=0;lod<4;++lod) {Require(stats.blades[lod]==cpu.lod[lod].size(),"generated LOD population");Compare({gpu.begin()+offset,gpu.begin()+offset+stats.blades[lod]},cpu.lod[lod],0.002f);offset+=stats.blades[lod];}
        }
        auto at=[&](float time) {
            view.time=time;Require(selection.Run(context.Get(),view,error),error);
            const auto stats=Read<SelectionStats>(device.Get(),context.Get(),selection.Statistics(),1)[0];
            auto blades=Read<Blade>(device.Get(),context.Get(),selection.BladeBuffer(),stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]);
            const auto cpu=generated.Build(view);std::vector<Blade> all;
            for(const auto& lod:cpu.lod)all.insert(all.end(),lod.begin(),lod.end());
            Compare(blades,all,0.002f);
            std::sort(blades.begin(),blades.end(),[](const Blade& a,const Blade& b){return Identity(a)<Identity(b);});
            return blades;
        };
        const auto young=at(1.75f),grown=at(11.0f);
        Require(!young.empty()&&young.size()==grown.size(),"a new root draws all its blades while it widens");
        unsigned halved=0,whole=0;
        for(std::size_t i=0;i<young.size();++i) {
            Require(std::abs(young[i].height-grown[i].height)<=1e-3f*grown[i].height+1e-4f,"a new root stands full height after 0.35 s");
            const bool native=young[i].position.x>10000;const float expected=native?1.0f:0.5f;
            Require(std::abs(young[i].width-expected*grown[i].width)<=1e-3f*grown[i].width+1e-4f,"at 0.75 s a new root is half its width, a native root whole");
            (native?whole:halved)+=1;
        }
        Require(halved>0&&whole>0,"the birth fade fixture spans generated and native roots");
        Require(std::abs(BirthFade(0.75f)-0.5f)<1e-6f&&BirthFade(0)==0&&BirthFade(kBirthFadeSeconds)==1&&BirthFade(-1)==0,"the CPU birth fade is a smoothstep over kBirthFadeSeconds");
        view.time=0;
    }
    {
        Limits handover=limits;handover.maxRoots=1024;handover.maxBlades=256;
        handover.minDrawRange=6400;handover.fadeInRange=1600;
        handover.nearBlades=8;handover.farBlades=3;handover.widthMin=1.8f;handover.widthMax=3.25f;
        handover.farEnd=24000;handover.fourthStart=16000;
        World distant(handover);distant.Reset(1);
        Root roots[]{{{6200,0,0},1},{{7200,0,0},2},{{8200,0,0},3},{{15500,0,0},4},{{16500,0,0},5},{{21000,0,0},6},{{23900,0,0},7}};
        distant.Insert(1,roots,{});
        Selection farGpu;Require(farGpu.Create(device.Get(),handover,error),error);
        Require(farGpu.Upload(context.Get(),distant.Capture(),error),error);
        Require(farGpu.Run(context.Get(),view,error),error);
        const auto cpu=distant.Build(view);
        const auto gpuStats=Read<SelectionStats>(device.Get(),context.Get(),farGpu.Statistics(),1)[0];
        Require(cpu.roots==6&&gpuStats.roots==6&&gpuStats.blades[3]>0,"far handover and fourth LOD classification");
        const auto args=Read<std::array<unsigned,4>>(device.Get(),context.Get(),farGpu.Arguments(),4);
        Require(args[3][0]==12&&args[3][1]==gpuStats.blades[3],"fourth LOD uses two-segment indirect draw");
        const auto gpuBlades=Read<Blade>(device.Get(),context.Get(),farGpu.BladeBuffer(),gpuStats.blades[0]+gpuStats.blades[1]+gpuStats.blades[2]+gpuStats.blades[3]);
        unsigned offset=0;for(unsigned lod=0;lod<4;++lod) {
            Require(gpuStats.blades[lod]==cpu.lod[lod].size(),"far handover LOD counts");
            Compare({gpuBlades.begin()+offset,gpuBlades.begin()+offset+gpuStats.blades[lod]},cpu.lod[lod],0.002f);
            offset+=gpuStats.blades[lod];
        }
        World visibleOuter(handover);visibleOuter.Reset(1);Root outerRoot{{21000,0,0},42};visibleOuter.Insert(1,{&outerRoot,1},{});
        Selection outerGpu;Require(outerGpu.Create(device.Get(),handover,error),error);
        Require(outerGpu.Upload(context.Get(),visibleOuter.Capture(),error),error);
        Require(outerGpu.Run(context.Get(),view,error),error);
        const auto outerStats=Read<SelectionStats>(device.Get(),context.Get(),outerGpu.Statistics(),1)[0];
        Require(outerStats.blades[3]>0&&outerStats.probes[3].width>=24.0f,
            "fourth-tier cards retain a screen-visible world width at 21000 units");
    }
    CheckFarObjects(device.Get(),context.Get());
    CheckContact(device.Get(),context.Get());
    CheckPush(device.Get(),context.Get());
    CheckMarks(device.Get(),context.Get());
    CheckBlood(device.Get(),context.Get());
    CheckShadows(device.Get(),context.Get());
    CheckSpeciesTable(device.Get(),context.Get());
    CheckPlantSelection(device.Get(),context.Get());
    CheckPlantEase(device.Get(),context.Get());
    CheckPlantBrush(device.Get(),context.Get());
    Limits cappedLimits=limits;cappedLimits.maxBlades=5;
    Selection capped;Require(capped.Create(device.Get(),cappedLimits,error),error);
    World cappedWorld(cappedLimits);cappedWorld.Reset(1);cappedWorld.Insert(1,input,{});
    Require(capped.Upload(context.Get(),cappedWorld.Capture(),error),error);
    Require(capped.Run(context.Get(),view,error),error);
    const auto stats=Read<SelectionStats>(device.Get(),context.Get(),capped.Statistics(),1)[0];
    Require(stats.blades[0]==4&&stats.blades[1]==1&&stats.blades[2]==0&&stats.blades[3]==0&&stats.dropped>0,"small draw cap reserves a middle-tier blade");
    Require(stats.requestedBlades[0]>=stats.blades[0]&&stats.requestedBlades[1]>=stats.blades[1]&&stats.requestedBlades[2]>=stats.blades[2]&&stats.requestedBlades[3]>=stats.blades[3]&&
        stats.requestedBlades[0]+stats.requestedBlades[1]+stats.requestedBlades[2]+stats.requestedBlades[3]==stats.dropped+5,"per-LOD demand telemetry accounts for every blade dropped at the cap");
    const auto first=Read<Blade>(device.Get(),context.Get(),capped.BladeBuffer(),5);
    Require(capped.Run(context.Get(),view,error),error);
    const auto second=Read<Blade>(device.Get(),context.Get(),capped.BladeBuffer(),5);
    Require(std::memcmp(first.data(),second.data(),5*sizeof(Blade))==0,"capped selection must be deterministic");
    {
        Limits tierLimits=limits;tierLimits.maxBlades=64;tierLimits.fourthStart=12000;tierLimits.nearBlades=22;tierLimits.farBlades=5;
        World tiers(tierLimits);tiers.Reset(1);std::vector<Root> tierRoots;
        for(float x:{100.0f,4000.0f,9000.0f,14000.0f})for(unsigned i=0;i<50;++i)
            tierRoots.push_back({{x,static_cast<float>(i)*2,0},static_cast<unsigned>(x)+i});
        Require(tiers.Insert(1,tierRoots,{})==tierRoots.size(),"capped tier fixture insertion");
        Selection distributed;Require(distributed.Create(device.Get(),tierLimits,error),error);
        Require(distributed.Upload(context.Get(),tiers.Capture(),error),error);
        Require(distributed.Run(context.Get(),view,error),error);
        const auto budget=Read<SelectionStats>(device.Get(),context.Get(),distributed.Statistics(),1)[0];
        Require(budget.blades[0]+budget.blades[1]+budget.blades[2]+budget.blades[3]==64&&
            budget.blades[0]>0&&budget.blades[1]>=16&&budget.blades[2]>=8&&budget.blades[3]>=4,
            "capped selection reserves all visible LOD tiers");
        const auto blades=Read<Blade>(device.Get(),context.Get(),distributed.BladeBuffer(),64);
        unsigned base=0;
        for(unsigned lod=0;lod<4;++lod) {
            float firstY=10000,lastY=-1;
            for(unsigned i=0;i<budget.blades[lod];++i) {firstY=std::min(firstY,blades[base+i].position.y);lastY=std::max(lastY,blades[base+i].position.y);}
            std::cout<<"Capped LOD "<<lod<<": "<<budget.blades[lod]<<" blades, root Y "<<firstY<<".."<<lastY<<"\n";
            Require(firstY<=30&&lastY>=70,"quota thinning spans each LOD instead of truncating its first roots");
            base+=budget.blades[lod];
        }
    }
    view.cull=true;view.adjust={0,0,0};view.view={1,0,0,0,0,0,-1,0,0,1,0,0,0,0,-1000,1};
    view.projection={1,0,0,0,0,1,0,0,0,0,1.001f,1,0,0,-1.001f,0};
    Require(capped.Run(context.Get(),view,error),error);
    const auto hidden=Read<SelectionStats>(device.Get(),context.Get(),capped.Statistics(),1)[0];
    Require(hidden.blades[0]+hidden.blades[1]+hidden.blades[2]+hidden.blades[3]==0&&hidden.roots==0,"GPU frustum rejection resets indirect counts");
    ComPtr<ID3D11Buffer> restoredCb;ComPtr<ID3D11UnorderedAccessView> restoredUav;
    context->CSGetConstantBuffers(0,1,&restoredCb);context->CSGetUnorderedAccessViews(4,1,&restoredUav);
    Require(restoredCb.Get()==sentinelCb.Get()&&restoredUav.Get()==sentinelUav.Get(),"compute constant / UAV state restoration");
    std::cout<<"GPU selection: CPU parity through 66001 roots, hierarchical scan tails, LODs, indirect offsets, deterministic cap, empty/frustum reset: PASS\n";
    if(driver==D3D_DRIVER_TYPE_HARDWARE) {
        ComPtr<IDXGIDevice> dxgiDevice;HR(device.As(&dxgiDevice));ComPtr<IDXGIAdapter> adapter;HR(dxgiDevice->GetAdapter(&adapter));DXGI_ADAPTER_DESC desc{};HR(adapter->GetDesc(&desc));
        char adapterName[256]{};WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,adapterName,sizeof(adapterName),nullptr,nullptr);
        Limits wideLimits;World wide(wideLimits);wide.Reset(1);std::vector<Root> wideInput;
        for(int x=-240;x<240;++x)for(int y=-240;y<240;++y) {Vec3 p{x*64.0f,y*64.0f,0};wideInput.push_back({p,PositionSeed(p)});}
        wide.Insert(1,wideInput,{});
        Selection wideSelection;Require(wideSelection.Create(device.Get(),wideLimits,error),error);Require(wideSelection.Upload(context.Get(),wide.Capture(),error),error);
        view=View{};
        ComPtr<ID3D11Query> disjoint,start,end;D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT,0};HR(device->CreateQuery(&query,&disjoint));query.Query=D3D11_QUERY_TIMESTAMP;
        HR(device->CreateQuery(&query,&start));HR(device->CreateQuery(&query,&end));
        Require(wideSelection.Run(context.Get(),view,error),error);
        context->Begin(disjoint.Get());context->End(start.Get());
        const auto cpuStart=std::chrono::steady_clock::now();
        constexpr unsigned iterations=32;
        for(unsigned frame=0;frame<iterations;++frame)Require(wideSelection.Run(context.Get(),view,error),error);
        const double submitMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-cpuStart).count()/iterations;
        context->End(end.Get());context->End(disjoint.Get());
        const auto wideStats=Read<SelectionStats>(device.Get(),context.Get(),wideSelection.Statistics(),1)[0];
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT timing{};UINT64 a{},b{};
        HR(context->GetData(disjoint.Get(),&timing,sizeof(timing),0));HR(context->GetData(start.Get(),&a,sizeof(a),0));HR(context->GetData(end.Get(),&b,sizeof(b),0));
        Require(!timing.Disjoint&&timing.Frequency,"hardware benchmark timestamp interval");
        const double gpuMs=1000.0*static_cast<double>(b-a)/timing.Frequency/iterations;
        std::cout<<"Hardware selection microbenchmark on "<<adapterName<<": "<<wide.RootCount()<<" roots / "<<wide.TileCount()<<" tiles, "<<wideStats.blades[0]+wideStats.blades[1]+wideStats.blades[2]+wideStats.blades[3]<<" blades; "<<gpuMs<<" ms GPU, "<<submitMs<<" ms CPU dispatch per iteration (32 iterations, no raster, no frustum, placement already uploaded)\n";
        const auto revision=wide.Revision();std::vector<Root> additions;
        for(unsigned i=0;i<512;++i)additions.push_back({{3.0f+(i%64)*17,3.0f+(i/64)*17,1},i});
        Require(wide.Insert(1,additions,{})==512,"hardware streaming append batch");
        const auto changes=wide.RootUpdatesSince(revision);const auto tiles=wide.TileUpdatesSince(revision);Require(changes&&tiles,"hardware append history");
        const auto calls=wideSelection.UploadCalls(),bytes=wideSelection.UploadedBytes();const auto updateStart=std::chrono::steady_clock::now();
        Require(wideSelection.UpdatePlacement(context.Get(),*changes,*tiles,wide.RootSlots(),wide.TileSlots(),error),error);
        const auto updateMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-updateStart).count();
        Require(wideSelection.Run(context.Get(),view,error),error);
        Require(Read<SelectionStats>(device.Get(),context.Get(),wideSelection.Statistics(),1)[0].sourceRoots==wide.RootSlots(),"hardware append publishes new resident root span");
        std::cout<<"Resident append: 512 roots into "<<wide.RootCount()<<"-root world, "<<wideSelection.UploadCalls()-calls<<" upload calls / "<<wideSelection.UploadedBytes()-bytes<<" bytes vs "<<wide.RootSlots()*sizeof(GpuRoot)+wide.TileSlots()*sizeof(GpuTile)<<" full snapshot bytes; "<<updateMs<<" ms coalescing+update submission (no terrain, snapshot extraction or raster)\n";
        Limits coarseLimits=wideLimits;coarseLimits.clumpCulling=false;Selection coarse;
        Require(coarse.Create(device.Get(),coarseLimits,error),error);Require(coarse.Upload(context.Get(),wide.Capture(),error),error);
        View camera;camera.cull=true;camera.position={0,-2000,96};camera.view={1,0,0,0,0,0,1,0,0,1,0,0,0,-96,2000,1};
        camera.projection={1.2f,0,0,0,0,1.8f,0,0,0,0,20000.0f/19999,1,0,0,-20000.0f/19999,0};
        auto measure=[&](Selection& renderer,const char* name) {
            Require(renderer.Run(context.Get(),camera,error),error);context->Begin(disjoint.Get());context->End(start.Get());
            for(unsigned frame=0;frame<iterations;++frame)Require(renderer.Run(context.Get(),camera,error),error);
            context->End(end.Get());context->End(disjoint.Get());const auto stats=Read<SelectionStats>(device.Get(),context.Get(),renderer.Statistics(),1)[0];
            HR(context->GetData(disjoint.Get(),&timing,sizeof(timing),0));HR(context->GetData(start.Get(),&a,sizeof(a),0));HR(context->GetData(end.Get(),&b,sizeof(b),0));
            Require(!timing.Disjoint&&timing.Frequency,"frustum benchmark timestamps");
            std::cout<<name<<": "<<stats.roots<<" selected clumps, "<<stats.culledRoots<<" fine rejects, "<<stats.blades[0]+stats.blades[1]+stats.blades[2]+stats.blades[3]<<" blades, "<<1000.0*static_cast<double>(b-a)/timing.Frequency/iterations<<" ms selection (no raster)\n";
            return stats;
        };
        const auto before=measure(coarse,"Tile-only culling"),after=measure(wideSelection,"Tile+clump culling");
        Require(after.culledRoots>0&&after.roots<before.roots,"hardware finer visibility removes unneeded clumps before blade allocation");
    }
}
