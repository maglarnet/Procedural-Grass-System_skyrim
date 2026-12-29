// SPDX-License-Identifier: GPL-3.0-only
#include "GroundPatch.h"
#include "Density.h"
#include "LandSurface.h"
#include "EditedLand.h"
#include "SceneTops.h"
#include "LandMask.h"
#include "MaskEdge.h"
#include "Ini.h"
#include "TerrainDomain.h"
#include "SimulationClock.h"
#include "GrassCulling.h"
#include "PendingCells.h"
#include "CircleRows.h"
#include "FarHandover.h"
#include "MeshPlantCover.h"
#include <algorithm>
#include <chrono>
#include <numeric>
#include <optional>
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace NMN::Grass;
namespace {
void Require(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
}
void CheckGround() {
    {
        for(unsigned count:{1u,63u,65u,257u,16384u}) {
            unsigned step=count/2+1;while(std::gcd(step,count)!=1)++step;
            PendingCells cells(count,count/3,step);auto mask=cells.EmptyMask();
            for(unsigned cell=0;cell<count;++cell)if(cell%7==0)cells.Include(mask,cell);
            PendingScan scan;
            for(unsigned k=0;k<count;++k) {
                const auto cell=static_cast<unsigned>((count/3+static_cast<std::uint64_t>(k)*step)%count);
                if(cell%7==0) {Require(cells.Next(scan,mask)==cell,"temporary masks preserve permutation order");cells.Resolve(cell);}
            }
            Require(!cells.Next(scan,mask)&&cells.Pending()==count-(count+6)/7,"ineligible cells remain pending after masked exhaustion");
            cells.Wake();unsigned restored=0;while(auto next=cells.Next(scan)) {cells.Resolve(*next);++restored;}
            Require(restored==count-(count+6)/7,"removing temporary eligibility restores every deferred cell");
        }
        unsigned state=17,checked=0;
        for(float spacing:{16.0f,48.0f,256.0f})for(float origin:{-2000000.0f,-2048.0f,0.0f,2048.0f}) {
            const int x=static_cast<int>(std::floor(origin/spacing));
            for(int row=0;row<128;++row) {
                const float cx=origin+1024,cy=origin+1024,range=900;
                const auto [lo,hi]=CircleRow(x,x+row,128,spacing,cx,cy,range,256);
                for(int column=0;column<128;++column)for(unsigned sample=0;sample<4;++sample) {
                    auto random=[&]{state=state*1664525u+1013904223u;return (state>>8)/16777216.0f;};
                    const float angle=random()*6.2831853f,movement=sample?random()*256:256;
                    const float px=(x+column+0.5f+(random()-0.5f)*0.8f)*spacing;
                    const float py=(x+row+0.5f+(random()-0.5f)*0.8f)*spacing;
                    const float dx=px-(cx+std::cos(angle)*movement),dy=py-(cy+std::sin(angle)*movement);
                    if(dx*dx+dy*dy<=range*range)Require(column>=lo&&column<hi,"row envelope cannot drop an in-range jittered cell after cached-focus movement");
                    ++checked;
                }
            }
        }
        std::cout<<"Circle masks: permutation/tails, reversible eligibility, "<<checked<<" jitter/movement/negative-coordinate reference checks: PASS\n";
    }
    for(float curve:{0.0f,0.85f,1.0f})for(float height:{8.0f,56.0f,128.0f})for(float width:{0.1f,2.0f,4.0f})for(float scale:{1.0f,4.0f}) {
        for(unsigned vertex=0;vertex<=100;++vertex) {
            const float t=vertex/100.0f,t2=t*t,t3=t2*t;
            const float along=std::lerp(t2,0.12f*t+3.51f*t2-2.63f*t3,curve);
            const float up=std::lerp(t-0.15f*t2,1.62f*t-0.876f*t3,curve);
            const float halfWidth=(1-t)*std::lerp(0.55f+1.1f*t,0.85f+1.45f*t,curve)*width*2*scale;
            Require(std::abs(height*1.1f*along)+halfWidth+32<=height*1.25f+width*8+32+0.001f,"culling horizontal bound contains full curve, wind, width compensation and debug scale");
            Require(height*up*scale+33<=height*4+40&&height*up*scale-33>=-36,"culling vertical bound contains full curve and maximum terrain spread");
        }
    }
    {
        for(unsigned count:{1u,6u,10u,63u,64u,65u,97u,110u,255u,256u,257u,16384u}) {
            unsigned step=count/2+1;while(std::gcd(step,count)!=1)++step;
            const unsigned start=count/3;PendingCells cells(count,start,step);PendingScan scan;
            std::vector<unsigned> expected;
            for(unsigned k=0;k<count;++k)expected.push_back(static_cast<unsigned>((start+static_cast<std::uint64_t>(k)*step)%count));
            for(auto index:expected) {const auto next=cells.Next(scan);Require(next&&*next==index,"bitset traversal preserves the original coprime placement permutation");cells.Resolve(*next);}
            Require(cells.Pending()==0&&!cells.Ready()&&!cells.Next(scan),"all resolved bits sleep, including partial final words");
            cells.Wake();Require(!cells.Ready(),"focus movement cannot wake completed bitsets");
            cells.Reopen(expected.back());cells.Reopen(expected.back());Require(cells.Pending()==1,"reopening a retired cell is idempotent");
            PendingScan sparse;const auto reopened=cells.Next(sparse);
            Require(reopened&&*reopened==expected.back()&&sparse.candidates==1&&sparse.skipped==count-1&&sparse.words==(count+63)/64,"sparse recovery skips resolved cells a word at a time");
            cells.Resolve(*reopened);Require(cells.Pending()==0,"inverse permutation resolves the correct reopened bit");
        }
        PendingCells retry(3,1,2);PendingScan scans;std::vector<unsigned> first;
        for(unsigned i=0;i<3;++i)first.push_back(*retry.Next(scans));Require(!retry.Next(scans)&&retry.Pending()==3,"unresolved cells survive an exhausted cycle");
        retry.Wake();for(auto value:first)Require(retry.Next(scans)==value,"retry cycles preserve unresolved candidate order across wraparound");
        {
            PendingCells aside(70,3,11);PendingScan s;
            for(unsigned i=0;i<70;++i) {const auto c=*aside.Next(s);if(c%2)aside.Defer(c);else aside.Resolve(c);}
            Require(aside.Pending()==0&&aside.Deferred()==35&&!aside.Ready(),"deferred cells are neither pending nor resolved");
            aside.Reopen(3);Require(aside.Pending()==1&&aside.Deferred()==34&&aside.Next(s)==3,"reopening a deferred cell returns it to the walk once");
            aside.Resolve(3);aside.Recall();
            unsigned back=0;while(auto c=aside.Next(s)) {Require(*c%2==1&&*c!=3,"recall returns exactly the deferred cells");++back;aside.Resolve(*c);}
            Require(back==34&&aside.Deferred()==0&&aside.Pending()==0,"every recalled cell comes back");
        }
        PendingCells empty(0,0,1),invalid(10,0,2);Require(!empty.Ready()&&!invalid.Ready(),"invalid permutations do not expose a broken iterator");
        PendingCells wrapped(65,0,1);PendingScan wrapStats;
        for(unsigned i=0;i<6;++i)wrapped.Resolve(*wrapped.Next(wrapStats));for(unsigned i=6;i<65;++i)wrapped.Resolve(i);
        wrapped.Reopen(2);PendingScan tail;
        Require(wrapped.Next(tail)==2&&tail.words==3&&tail.skipped==61,"sparse search wraps across a partial final word without losing a reopened earlier cell");
        constexpr unsigned count=257,start=85,step=130;PendingCells random(count,start,step);
        std::vector<bool> unresolved(count,true);unsigned cursor=0,remaining=count,state=42;
        for(unsigned action=0;action<5000;++action) {
            state=state*1664525u+1013904223u;const auto cell=(state>>8)%count;
            switch(state%4) {
            case 0: {
                std::optional<unsigned> expected;
                while(remaining&&std::count(unresolved.begin(),unresolved.end(),true)) {
                    const unsigned index=(start+cursor*step)%count;cursor=(cursor+1)%count;--remaining;
                    if(unresolved[index]) {expected=index;break;}
                }
                PendingScan work;Require(random.Next(work)==expected,"bitset iteration matches scalar flags under mixed resolve/reopen/retry operations");break;
            }
            case 1: random.Resolve(cell);unresolved[cell]=false;break;
            case 2: random.Reopen(cell);unresolved[cell]=true;remaining=count;break;
            case 3: random.Wake();if(std::count(unresolved.begin(),unresolved.end(),true))remaining=count;break;
            }
            Require(random.Pending()==std::count(unresolved.begin(),unresolved.end(),true),"pending counts match scalar reference after every mixed operation");
        }
        std::cout<<"Pending bitsets: original permutation, modulo inverse, word tails, sparse reopen, retry/wraparound, 16384-cell skip: PASS\n";
    }
    {
        Limits config;config.heightMax=128;config.widthMax=4;
        for(bool reversed:{false,true}) {
            View view;view.cull=true;view.view={1,0,0,0,0,0,1,0,0,1,0,0,0,-45,320,1};
            const float n=1,f=20000;
            view.projection={1.2f,0,0,0,0,1.8f,0,0,0,0,reversed?n/(n-f):f/(f-n),1,0,0,reversed?-n*f/(n-f):-n*f/(f-n),0};
            const auto planes=BuildClipPlanes(view);unsigned state=123,kept=0,rejected=0;
            for(unsigned i=0;i<1000;++i) {
                auto coordinate=[&]{state=state*1664525u+1013904223u;return static_cast<float>(static_cast<int>(state%10000)-5000);};
                Root root{{coordinate(),coordinate(),0},i};
                const float horizontal=config.heightMax*1.25f+config.widthMax*8+32;
                const bool corners=TileVisible({root.position.x-horizontal,root.position.y-horizontal,root.position.z-36},{root.position.x+horizontal,root.position.y+horizontal,root.position.z+config.heightMax*4+40},view);
                const bool visible=ClumpVisible(root,config,view,planes);Require(!corners||visible,"clump planes must retain every box accepted by independent eight-corner clipping");
                kept+=visible;rejected+=!visible;
                const Vec3 shift{131072,-98304,4096};view.adjust=shift;
                Root shifted=root;shifted.position={root.position.x+shift.x,root.position.y+shift.y,root.position.z+shift.z};
                Require(ClumpVisible(shifted,config,view,planes)==visible,"clump visibility is invariant under floating-origin adjustment");view.adjust={};
            }
            Require(kept&&rejected,"clump-frustum regression exercises both sides of the view");
        }
        std::cout<<"Clump culling: conservative corner-reference parity, forward/reversed clip depth, floating-origin invariance: PASS\n";
    }
    {
        float time=0;for(unsigned frame=0;frame<32;++frame)time=AdvanceSimulation(time,1.0f/60,false);
        Require(time>0.5f,"verified engine frame time advances past the generated-blade growth interval");
        Require(AdvanceSimulation(time,1.0f/60,true)==time&&AdvanceSimulation(time,-1,false)==time&&AdvanceSimulation(time,std::nanf(""),false)==time,"pause and invalid frame deltas freeze animation");
        Require(AdvanceSimulation(0,10,false)<=0.0333f,"large frame gaps stay bounded");
    }
    {
        const std::string first="\xEF\xBB\xBF[NMN_GrassSystem]\r\nNMN_DensitySpacingUnits=16 ; more anchors\r\nNMN_MaxBlades=999999999999999\r\nNMN_Brightness=nan\r\nNMN_Enabled=0\r\n[Other]\r\nNMN_DensitySpacingUnits=256\r\n";
        const Ini ini(first);
        Require(ini.HasSection()&&ini.Scalar("nmn_densityspacingunits",32,16,256)==16,"INI BOM, section, case and trailing comments");
        Require(ini.Integer("NMN_MaxBlades",1,1024,1048576)==1048576&&ini.Scalar("NMN_Brightness",1,0,4)==1&&!ini.Boolean("NMN_Enabled",true),"INI finite validation and clamping before integer conversion");
        IniReload reload;reload.Loaded(first);const std::string changed="[NMN_GrassSystem]\nNMN_DensitySpacingUnits=32\n";
        Require(!reload.Observe(first)&&!reload.Observe("")&&!reload.Observe("[Other]\nx=1"),"INI ignores unchanged, empty and wrong-section saves");
        Require(!reload.Observe(changed)&&reload.Observe(changed)&&!reload.Observe(changed),"live INI requires stable contents and applies once");
        Require(BlendGrassLayer(0,true,static_cast<std::int8_t>(255))==1&&BlendGrassLayer(1,false,static_cast<std::int8_t>(255))==0,"land signed opacity and painted grass/no-grass layers");
        const auto point=LocateLandMask(2112,64);Require(point.quadrant==1&&point.x==0&&point.y==0&&point.u==0.5f&&point.v==0.5f,"land quadrant addressing");
        Require(std::abs(InterpolateGrassMask(point,[](int,int vertex){return vertex==0?1.0f:0.0f;})-0.25f)<1e-6f,"grass mask blends surrounding painted vertices");
        const auto edge=LocateLandMask(4096,4096);Require(edge.quadrant==3&&edge.x==15&&edge.y==15&&edge.u==1&&edge.v==1,"land cell maximum remains within final quadrant vertices");
        const auto square=[](float x,float)->std::optional<float>{return x<4096?1.0f:0.0f;};
        Require(MaskEdgeFactor(3800,2048,0.25f,192,square)==1,"grass well inside a painted square remains full size");
        const float middle=MaskEdgeFactor(4000,2048,0.25f,192,square),border=MaskEdgeFactor(4080,2048,0.25f,192,square);
        Require(middle>0.4f&&middle<0.6f&&border<0.2f,"mask edge distance tapers toward a square boundary");
        const auto continuous=[](float x,float)->std::optional<float>{return x<4500?1.0f:0.0f;};
        Require(MaskEdgeFactor(4080,2048,0.25f,192,continuous)==1,"grass painted across a LAND cell seam has no false edge");
        const auto unavailable=[](float x,float)->std::optional<float>{if(x>=4096)return {};return 1.0f;};
        Require(MaskEdgeFactor(4080,2048,0.25f,192,unavailable)==1,"unloaded neighboring LAND is not treated as bare terrain");
        std::cout<<"Live settings/mask: stable content polling, parsing/clamping, painted grass layers and interpolation: PASS\n";
    }
    {
        Limits config;config.tileSize=128;config.maxRoots=10000;
        const std::array<SourceTile,1> domain{{{-1,-1}}};
        World generated(config);generated.Reset(7);Root source{{-64,-64,0},1};generated.Insert(7,{&source,1},{});
        Density generator;DensitySettings settings;settings.range=1000;settings.spacing=32;settings.probes=3;settings.milliseconds=100;
        auto valid=[](Vec3 p){return DensitySample{GroundStatus::Valid,p.x*0.1f};};
        auto stats=generator.Update(generated,domain,{},1,settings,valid);
        Require(stats.attempted==3&&stats.accepted==3,"density probe budget creates independent roots");
        for(unsigned i=0;i<20;++i)generator.Update(generated,domain,{},1,settings,valid);
        Require(generated.RootCount()==17&&generated.NativeCount()==1&&generated.TileCount()==1,"density fills the supplied terrain domain without recursively expanding it");
        stats=generator.Update(generated,domain,{80,0,0},1.1f,settings,valid);
        Require(stats.scanned==0&&stats.attempted==0,"moving the player must not rescan completely processed tiles");
        const auto snapshot=generated.Capture();
        for(auto r:snapshot.roots)if(r.root.spawnTime>=0)Require(r.root.position.x<0&&r.root.position.y<0&&std::abs(r.root.position.z-r.root.position.x*0.1f)<0.001f,"negative grid coordinates and sampled height");
        World repeat(config);repeat.Reset(7);repeat.Insert(7,{&source,1},{});Density second;settings.probes=100;
        second.Update(repeat,domain,{},1,settings,valid);const auto other=repeat.Capture();
        Require(snapshot.roots.size()==other.roots.size(),"density independent of per-frame budget");
        for(unsigned i=0;i<snapshot.roots.size();++i)Require(snapshot.roots[i].root.seed==other.roots[i].root.seed&&snapshot.roots[i].root.position.x==other.roots[i].root.position.x,"stable grid identity");
        View view;view.time=1;const auto young=generated.Build(view);view.time=2;const auto grown=generated.Build(view);
        unsigned collapsed=0;for(auto b:young.lod[0])collapsed+=b.height==0;Require(collapsed==256&&grown.lod[0].size()==young.lod[0].size(),"new density grows in without changing blade identity");
        settings.range=50;stats=generator.Update(generated,domain,{2000,2000,0},2,settings,valid);Require(stats.retired==16&&generated.RootCount()==1,"generated retirement preserves native anchors");
        settings.range=1000;for(unsigned i=0;i<20;++i)generator.Update(generated,domain,{},3,settings,valid);Require(generated.RootCount()==17,"retired grid cells regenerate on return");
        World limited(config);limited.Reset(7);limited.Insert(7,{&source,1},{});Density capped;settings.maxGenerated=2;
        stats=capped.Update(limited,domain,{},1,settings,valid);Require(stats.accepted==2&&stats.capped&&limited.RootCount()==3,"generated root cap");
        World retries(config);retries.Reset(7);retries.Insert(7,{&source,1},{});Density retryDensity;settings.maxGenerated=100;
        stats=retryDensity.Update(retries,domain,{},0,settings,[](Vec3){return DensitySample{};});Require(stats.unavailable==1,"unloaded density tile deferred");
        stats=retryDensity.Update(retries,domain,{},0.1f,settings,valid);Require(stats.attempted==0,"density retry cooldown");
        stats=retryDensity.Update(retries,domain,{},0.6f,settings,[](Vec3){return DensitySample{GroundStatus::Rejected};});Require(stats.rejected==16&&retries.RootCount()==1,"rejected surfaces create no roots");
        retries.Reset(7);retries.Insert(7,{&source,1},{});stats=retryDensity.Update(retries,domain,{},1,settings,valid);Require(stats.accepted==16,"same-world reset clears density state");
        const auto originalEpoch=generated.Epoch();config.widthMin=2;config.widthMax=3;
        generated.Reconfigure(config,{},false,false);Require(generated.RootCount()==17&&generated.NativeCount()==1&&generated.Epoch()!=originalEpoch&&generated.Configuration().widthMin==2,"live appearance reconfiguration retains placements");
        generated.Reconfigure(config,{},true,true);Require(generated.RootCount()==1&&generated.NativeCount()==1&&generated.Worldspace()==7,"live spacing rebuild preserves native placement and world");
        settings.spacing=16;for(unsigned i=0;i<100;++i)generator.Update(generated,domain,{},4,settings,valid);
        Require(generated.RootCount()==65,"halving spacing produces four times the candidate anchors after live rebuild");
        config.maxRoots=2;generated.Reconfigure(config,{},false,false);Require(generated.RootCount()==2&&generated.NativeCount()==1,"live capacity reduction retains native priority and respects GPU root limit");
        std::cout<<"Density: independent anchors, stable negative grid, bounded source domain, budgets/caps, retry/reset, retire/regenerate, growth: PASS\n";
    }
    {
        Limits config;const Vec3 center{-2048,-2048,0};const std::array<SourceTile,2> cells{{{-1,-1},{-1,-1}}};
        const auto domain=TerrainTiles(cells,center,4000,config.tileSize,config.maxTiles);
        Require(domain.size()==4&&domain.front()==SourceTile{-2,-2}&&domain.back()==SourceTile{-1,-1},"loaded landscape domain independent of grass callbacks, including negative cells and duplicates");
        Require(TerrainTiles(cells,center,4000,config.tileSize,2).size()==2,"terrain domain tile cap");
        World independent(config);independent.Reset(7);Density generator;DensitySettings settings;
        settings.spacing=256;settings.range=4000;settings.probes=2048;settings.milliseconds=100;
        auto valid=[](Vec3 p){return DensitySample{GroundStatus::Valid,p.x*0.1f};};
        auto stats=generator.Update(independent,domain,center,1,settings,valid);
        Require(stats.accepted==256&&independent.NativeCount()==0&&independent.RootCount()==256,"terrain-only generation starts with zero native anchors and zero native grass callbacks");
        const auto coarse=independent.Capture();World repeat(config);repeat.Reset(7);Density other;
        other.Update(repeat,domain,center,1,settings,valid);const auto again=repeat.Capture();
        for(unsigned i=0;i<coarse.roots.size();++i)Require(coarse.roots[i].root.position.x==again.roots[i].root.position.x&&coarse.roots[i].root.seed==again.roots[i].root.seed,"terrain-only positions reproduce without native placements");
        independent.Reconfigure(config,center,true,false);settings.spacing=128;
        stats=generator.Update(independent,domain,center,2,settings,valid);
        Require(stats.accepted==1024&&independent.NativeCount()==0,"plugin spacing alone controls fourfold density on the same loaded landscape");
        stats=generator.Update(independent,{},center,3,settings,valid);Require(stats.retired==1024&&independent.RootCount()==0,"landscape unload removes grass and generation state");
        stats=generator.Update(independent,domain,center,4,settings,valid);Require(stats.accepted==1024,"landscape reload regenerates without native recapture");
        std::cout<<"Terrain-only population: zero native inputs, loaded-cell domain, independent density ratio, unload/reload, deterministic identity: PASS\n";
    }
    {
        Limits config;config.tileSize=128;World world(config);world.Reset(1);Density density;DensitySettings settings;
        settings.range=1000;settings.spacing=32;settings.probes=16;settings.milliseconds=100;
        const std::array<SourceTile,2> domain{{{0,0},{1,0}}};
        auto valid=[](Vec3){return DensitySample{GroundStatus::Valid,0};};
        auto stats=density.Update(world,domain,{},1,settings,valid);Require(stats.accepted==16,"first nearby tile completes within query budget");
        stats=density.Update(world,domain,{80,0,0},2,settings,valid);
        Require(stats.scanned==16&&stats.accepted==16&&world.RootCount()==32,"completed tiles cannot consume the scan budget ahead of unfinished neighbours");
        stats=density.Update(world,domain,{},3,settings,valid);Require(stats.scanned==0,"returning focus skips completed terrain");
        for(SourceTile owner:std::array<SourceTile,2>{{{0,0},{-1,-1}}}) {
            World boundary(config);boundary.Reset(1);Density generator;settings.spacing=48;settings.probes=100;
            const std::array<SourceTile,1> one{{owner}};
            generator.Update(boundary,one,{},1,settings,valid);const auto count=boundary.RootCount();
            Require(count==9&&boundary.TileCount()==1,"non-divisor jitter stays within its source tile");
            stats=generator.Update(boundary,one,{80,0,0},2,settings,valid);
            Require(boundary.RootCount()==count&&stats.retired==0&&stats.scanned==0,"owner-tile agreement prevents disappearing roots and stranded visited cells");
        }
        std::cout<<"Density scheduling: completed-tile sleep, unfinished-neighbour progress, non-divisor positive/negative tile ownership: PASS\n";
        {
            World holes(config);holes.Reset(1);Density walk;DensitySettings retry;retry.range=1000;retry.spacing=16;retry.probes=512;retry.milliseconds=100;
            const std::array<SourceTile,1> one{{{0,0}}};
            std::optional<Vec3> hole;bool open=true;
            auto sampler=[&](Vec3 p) {
                if(!hole)hole=p;
                if(open&&p.x==hole->x&&p.y==hole->y)return DensitySample{GroundStatus::Unavailable,0,DensityReason::NoCollision};
                return DensitySample{GroundStatus::Valid,0};
            };
            stats=walk.Update(holes,one,{},0,retry,sampler);
            Require(stats.unavailable==1&&stats.accepted==63&&stats.retrying==1,"a spot without collision leaves the rest of its tile to the walk");
            stats=walk.Update(holes,one,{},0.4f,retry,sampler);Require(stats.attempted==0&&stats.retrying==1,"the spot waits half a second");
            stats=walk.Update(holes,one,{},0.5f,retry,sampler);Require(stats.retried==1&&stats.attempted==1&&stats.unavailable==1,"then it is probed again");
            stats=walk.Update(holes,one,{},1.4f,retry,sampler);Require(stats.attempted==0&&stats.retrying==1,"and backs off to a second");
            open=false;
            stats=walk.Update(holes,one,{},1.5f,retry,sampler);Require(stats.attempted==1&&stats.accepted==1&&stats.retrying==0&&holes.RootCount()==64,"once its collision is there it grows like any other");
            World held(config);held.Reset(1);Density holding;std::optional<Vec3> gap;
            auto noTerrain=[&](Vec3 p) {
                if(!gap)gap=p;
                if(p.x==gap->x&&p.y==gap->y)return DensitySample{GroundStatus::Unavailable,0,DensityReason::NoTerrain};
                return DensitySample{GroundStatus::Valid,0};
            };
            stats=holding.Update(held,one,{},0,retry,noTerrain);Require(stats.attempted==1&&stats.accepted==0,"missing terrain holds its tile");
            stats=holding.Update(held,one,{},0.25f,retry,noTerrain);Require(stats.attempted==0,"for half a second");
            std::cout<<"Spots without collision: retried alone at 0.5 s then 1 s, the tile goes on; missing terrain holds the tile: PASS\n";
        }
        {
            World fresh(config);fresh.Reset(1);Density walk;DensitySettings fill;fill.range=1000;fill.spacing=16;fill.probes=16;fill.milliseconds=100;fill.fillMilliseconds=100;
            const std::array<SourceTile,4> four{{{0,0},{1,0},{0,1},{1,1}}};
            const std::array<SourceTile,6> six{{{0,0},{1,0},{0,1},{1,1},{2,0},{2,1}}};
            auto valid=[](Vec3){return DensitySample{GroundStatus::Valid,0};};
            stats=walk.Update(fresh,four,{},0,fill,valid);
            Require(stats.filling&&stats.attempted==64&&stats.fillEnded<0,"the fill after a reset probes four times the spots");
            for(int i=1;i<4;++i)stats=walk.Update(fresh,four,{},0.1f*static_cast<float>(i),fill,valid);
            Require(fresh.RootCount()==256&&stats.filling&&stats.fillEnded<0,"it lasts while the walk has work");
            stats=walk.Update(fresh,four,{},0.4f,fill,valid);
            Require(stats.filling&&stats.attempted==0&&std::abs(stats.fillEnded-0.4f)<1e-4f&&!stats.fillTimedOut,"and ends once the walk runs dry");
            stats=walk.Update(fresh,six,{},0.5f,fill,valid);
            Require(!stats.filling&&stats.attempted==16&&stats.fillEnded<0,"then new ground gets the normal budget");
            fresh.Reset(1);stats=walk.Update(fresh,four,{},0,fill,valid);
            Require(stats.filling&&stats.attempted==64,"a reset fills again");
            World bare(config);bare.Reset(1);Density stuck;
            auto noTerrain=[](Vec3){return DensitySample{GroundStatus::Unavailable,0,DensityReason::NoTerrain};};
            for(float t:{0.0f,5.0f,10.0f,19.9f}) {stats=stuck.Update(bare,four,{},t,fill,noTerrain);Require(stats.filling&&stats.fillEnded<0,"ground waiting for its land keeps the fill on");}
            stats=stuck.Update(bare,four,{},20,fill,noTerrain);
            Require(stats.filling&&stats.fillTimedOut&&std::abs(stats.fillEnded-20)<1e-4f,"for at most kFillLongest seconds");
            World plain(config);plain.Reset(1);Density off;fill.fillMilliseconds=0;
            stats=off.Update(plain,four,{},0,fill,valid);Require(!stats.filling&&stats.attempted==16,"no fill budget, no fill");
            std::cout<<"Fill after a reset: four times the probes until grown once, then normal; again after a reset; gives up at 20 s: PASS\n";
        }
        {
            World fresh(config);fresh.Reset(1);Density walk;DensitySettings run;run.range=1000;run.spacing=16;run.probes=16;run.milliseconds=100;run.catchUpMilliseconds=100;
            const std::array<SourceTile,4> four{{{0,0},{1,0},{0,1},{1,1}}};
            const std::array<SourceTile,6> six{{{0,0},{1,0},{0,1},{1,1},{2,0},{2,1}}};
            auto valid=[](Vec3){return DensitySample{GroundStatus::Valid,0};};
            Require(std::abs(CatchUpReach(run)-500)<1e-3f,"without thinning the catch-up reach is half the range");
            stats=walk.Update(fresh,four,{},0,run,valid);
            Require(!stats.catchingUp&&stats.attempted==16&&stats.catchUpStarted,"grass at full fade near the player starts catch-up");
            stats=walk.Update(fresh,four,{},0.1f,run,valid);
            Require(stats.catchingUp&&stats.attempted==64&&!stats.catchUpStarted,"the next update probes four times the spots");
            for(int i=2;i<5;++i)stats=walk.Update(fresh,four,{},0.1f*static_cast<float>(i),run,valid);
            Require(fresh.RootCount()==256&&stats.catchingUp&&stats.attempted==48,"it lasts while the work is more than the normal budget");
            stats=walk.Update(fresh,four,{},0.5f,run,valid);
            Require(stats.catchingUp&&stats.attempted==0,"until updates run dry inside the normal limits");
            stats=walk.Update(fresh,four,{},1.0f,run,valid);
            Require(stats.catchingUp&&stats.attempted==0,"and hold on while they have for less than kCatchUpHold");
            stats=walk.Update(fresh,four,{},1.5f,run,valid);Require(stats.catchingUp,"the update that completes the hold still catches up");
            stats=walk.Update(fresh,six,{},1.6f,run,valid);
            Require(!stats.catchingUp&&stats.attempted==16&&stats.catchUpStarted,"then the normal budget, until grass pops in near the player again");
            World again(config);again.Reset(1);Density busy;DensitySettings brief=run;brief.catchUpHold=0;
            for(int i=0;i<5;++i)stats=busy.Update(again,four,{},0.1f*static_cast<float>(i),brief,valid);
            stats=busy.Update(again,four,{},0.5f,brief,valid);Require(stats.catchingUp&&stats.attempted==0,"with no hold");
            stats=busy.Update(again,six,{},0.6f,brief,valid);Require(!stats.catchingUp&&stats.attempted==16,"it ends at the first update that keeps up");
            World distant(config);distant.Reset(1);Density edge;
            const std::array<SourceTile,1> beyond{{{5,0}}};
            stats=edge.Update(distant,beyond,{},0,run,valid);
            Require(stats.accepted==16&&!stats.catchUpStarted,"grass at full fade past the reach (the range edge) does not");
            stats=edge.Update(distant,beyond,{},0.1f,run,valid);Require(!stats.catchingUp&&stats.attempted==16,"and the budget stays normal");
            World loaded(config);loaded.Reset(1);Density filling;DensitySettings both=run;both.fillMilliseconds=100;
            stats=filling.Update(loaded,four,{},0,both,valid);
            Require(stats.filling&&stats.attempted==64&&!stats.catchUpStarted,"the fill's own grass does not start catch-up");
            World plain(config);plain.Reset(1);Density off;DensitySettings none=run;none.catchUpMilliseconds=0;
            off.Update(plain,four,{},0,none,valid);stats=off.Update(plain,four,{},0.1f,none,valid);
            Require(!stats.catchingUp&&stats.attempted==16,"no catch-up budget, no catch-up");
            std::cout<<"Catch-up: four times the probes after grass pops in within reach, until the walk keeps up; not past the reach, not in the fill: PASS\n";
        }
        {
            World fresh(config);fresh.Reset(1);Density walk;DensitySettings run;run.range=1000;run.spacing=16;run.probes=16;run.milliseconds=100;
            const std::array<SourceTile,1> one{{{5,0}}};bool captured=false;
            auto sampler=[&](Vec3){return captured?DensitySample{GroundStatus::Valid,0}:DensitySample{GroundStatus::Unavailable,0,DensityReason::AwaitCapture};};
            stats=walk.Update(fresh,one,{},0,run,sampler);
            Require(stats.attempted==1&&stats.unavailable==1&&stats.captureWaits==0&&stats.captureWaitNearest<0,"a probe in an uncaptured cell starts the tile's wait");
            stats=walk.Update(fresh,one,{},0.6f,run,sampler);
            Require(stats.attempted==1&&stats.captureWaits==0,"the wait goes on while the cell is uncaptured");
            captured=true;
            stats=walk.Update(fresh,one,{200,0,0},1.2f,run,sampler);
            Require(stats.captureWaits==1&&std::abs(stats.captureWaitSeconds-1.2f)<1e-4f&&std::abs(stats.captureWaitLongest-1.2f)<1e-4f,"the first answered probe ends it, timed from its start");
            Require(std::abs(stats.captureWaitNearest-440)<1e-3f&&std::abs(stats.captureWaitNearestFrom-640)<1e-3f&&std::abs(stats.captureWaitNearestSeconds-1.2f)<1e-4f,"with the tile's distance when it ended and when it began");
            Require(stats.accepted==16,"and the tile's walk goes on");
            stats=walk.Update(fresh,one,{200,0,0},1.3f,run,sampler);Require(stats.captureWaits==0&&stats.accepted==16,"one wait is counted once");
            World held(config);held.Reset(1);Density late;DensitySettings quick=run;quick.catchUpMilliseconds=100;
            const std::array<SourceTile,1> close{{{1,0}}};captured=false;
            stats=late.Update(held,close,{},0,quick,sampler);Require(stats.unavailable==1,"the close tile waits for its capture");
            captured=true;
            for(float when:{0.6f,0.7f,0.8f,0.9f}) {
                stats=late.Update(held,close,{},when,quick,sampler);
                Require(stats.accepted==16&&stats.newWithin1000==16&&stats.newAfterCapture==16&&!stats.catchUpStarted&&!stats.catchingUp,"grass a capture wait held back is late but starts no catch-up");
            }
            const std::array<SourceTile,2> both{{{1,0},{2,0}}};
            stats=late.Update(held,both,{},1.0f,quick,sampler);
            Require(stats.accepted==16&&stats.newAfterCapture==0&&stats.catchUpStarted,"grass from a tile that never waited still starts it");
            std::cout<<"Capture waits: timed from the first probe in an uncaptured cell to the first answered one, with the tile's distance at both: PASS\n";
        }
        {
            const Vec3 tilt{0.28734789f,-0.47891315f,0.82946231f};
            auto tilted=[&](Vec3 p){DensitySample s{GroundStatus::Valid,0};s.normal=p.x<64?tilt:Vec3{0.9f,0,0.1f};return s;};
            auto patches=[](const Root&){return GroundPatch{GroundStatus::Valid,{0,0,1},18};};
            const std::array<SourceTile,1> one{{{0,0}}};
            World born(config);born.Reset(1);Density walk;DensitySettings run;run.range=1000;run.spacing=16;run.probes=64;run.milliseconds=100;run.spread=20;
            stats=walk.Update(born,one,{},2,run,tilted);
            Require(stats.accepted==64,"the fixture grows a whole tile");
            unsigned tiltedRoots=0,upright=0;
            for(const auto& r:born.Capture().roots) {
                if(r.root.spawnTime<0)continue;
                Require(r.root.spread==20&&r.root.groundTime==2,"a new root is born with the spread, from its birth");
                if(r.root.position.x<64) {Require(std::abs(r.root.normal.x-tilt.x)<1e-6f&&std::abs(r.root.normal.y-tilt.y)<1e-6f&&std::abs(r.root.normal.z-tilt.z)<1e-6f,"lying along its surface");++tiltedRoots;}
                else {Require(r.root.normal.x==0&&r.root.normal.y==0&&r.root.normal.z==1,"a surface too steep to use leaves it upright");++upright;}
            }
            Require(tiltedRoots>0&&upright>0,"the fixture spans usable and unusable normals");
            Require(born.RefineGround({},1000,64,3,patches).attempted==0,"and the ground pass has nothing to fit");
            for(const std::uint32_t code:{2u,7u|(3u<<kUnderShift),7u}) {
                DensitySettings tufted=run;tufted.tufts[2]={0.6f,90};
                auto grows=[&](Vec3 p){auto s=tilted(p);s.species=code;return s;};
                World with(config),without(config);with.Reset(1);without.Reset(1);Density a,b;
                a.Update(with,one,{},2,tufted,grows);b.Update(without,one,{},2,run,grows);
                const auto grown=with.Capture().roots,before=without.Capture().roots;Require(grown.size()==before.size(),"tufts move no root");
                unsigned sized=0,changed=0;
                for(std::size_t i=0;i<grown.size();++i) {
                    const auto &g=grown[i].root,&w=before[i].root;if(g.spawnTime<0)continue;
                    const float factor=code==7u?1:TuftFactor(g.position.x,g.position.y,tufted.tufts[2]);
                    Require(g.seed==w.seed&&std::abs(g.scale-std::max(w.scale*factor,0.05f))<1e-5f,"a root's size takes its tuft");++sized;changed+=g.scale!=w.scale;
                }
                Require(sized==64&&(code==7u?changed==0:changed>32),"a grass, and the grass under a plant, stand in tufts; a plant alone does not");
            }
            World stem(config);stem.Reset(1);Density plain;DensitySettings none=run;none.spread=0;
            stats=plain.Update(stem,one,{},2,none,tilted);
            for(const auto& r:stem.Capture().roots)if(r.root.spawnTime>=0)Require(r.root.spread==0&&r.root.normal.z==1,"with no spread a root is born as one stem");
            Require(stem.RefineGround({},1000,64,3,patches).refined==64,"and waits for the ground pass");
            std::cout<<"Born spread: new roots take the spread along their surface at birth, the ground pass idle; without it one stem, as before: PASS\n";
        }
        {
            Limits plain;World history(plain);history.Reset(1);
            const auto start=history.Revision();
            std::vector<Root> two{Root{{10,10,0},1},Root{{20,10,0},2}};for(auto& r:two)r.spawnTime=0;
            history.Insert(1,two,{});
            const auto since=history.RootUpdatesSince(start);
            Require(since&&since->size()==2&&since->at(0).value.root.seed==1&&since->at(1).value.root.seed==2,"a reader gets the changes since its revision, oldest first");
            for(unsigned i=0;i<5000;++i) {Root r{{static_cast<float>(i%70)*16+4,static_cast<float>(i/70)*16+300,0},i+10};r.spawnTime=0;history.Insert(1,std::span<const Root>(&r,1),{});}
            Require(history.RootCount()==5002,"every root is kept");
            Require(!history.RootUpdatesSince(start),"a reader behind the kept changes takes a snapshot");
            const auto tail=history.RootUpdatesSince(history.Revision()-10);
            Require(tail&&tail->size()==10&&tail->back().value.root.seed==5009,"a recent reader still gets its changes, the newest last");
            World moved(std::move(history));
            Root more{{900,900,0},90001};more.spawnTime=0;
            Require(moved.RootCount()==5002&&moved.Insert(1,std::span<const Root>(&more,1),{})==1&&moved.RootCount()==5003,"a world moved keeps its tiles and grows on");
            World target(plain);target.Reset(1);
            std::vector<Root> old{Root{{40,40,0},70001},Root{{56,40,0},70002}};for(auto& r:old)r.spawnTime=0;target.Insert(1,old,{});
            target=std::move(moved);
            Root last{{916,900,0},90002};last.spawnTime=0;
            Require(target.RootCount()==5003&&target.Insert(1,std::span<const Root>(&last,1),{})==1&&target.RootCount()==5004,"one moved over a world holding tiles too");
            World loaded;loaded=World{plain};loaded.Reset(1);
            Require(loaded.Insert(1,std::span<const Root>(&last,1),{})==1,"and a fresh world moved in, as the plugin does at load");
            std::cout<<"World storage: the change ring keeps the last changes in order, a reader behind it takes a snapshot; tiles from the world's pool survive moves: PASS\n";
        }
        {
            Limits nearPool;nearPool.heightMin=34;nearPool.heightMax=72;nearPool.widthMin=1;nearPool.widthMax=1.6f;nearPool.nearBlades=22;nearPool.farBlades=5;
            nearPool.nearEnd=2500;nearPool.middleEnd=6500;nearPool.farEnd=16000;nearPool.fourthStart=16000;nearPool.generatedRange=8000;
            Limits farPool=nearPool;farPool.nearBlades=8;farPool.farBlades=3;farPool.farEnd=24000;farPool.fourthStart=16000;
            farPool.heightMin=34*1.15f;farPool.heightMax=72*1.2f;farPool.widthMin=1.8f;farPool.widthMax=1.6f*1.625f;farPool.minDrawRange=6400;farPool.fadeInRange=1600;
            NearThinning thinning;thinning.full=4500;
            const auto h=ComputeFarHandover(nearPool,farPool,thinning,24,40,1,1,2.5f);
            Require(h.active&&h.start==6400&&h.end==8000&&h.taperEnd==11200,"the band is the far pool's fade-in, the taper twice its width beyond");
            const std::string widest="far blades widen most where the near grass is fullest, less at its end ("+std::to_string(h.atStart)+", "+std::to_string(h.atEnd)+")";
            Require(h.atStart>h.atEnd&&h.atEnd>1&&h.atStart<kHandoverWidestRatio,widest.c_str());
            for(float d:{6400.0f,8000.0f})
                Require(std::abs(FarCover(farPool,40,1,2.5f,d)*HandoverWidth(h,d)-NearCover(nearPool,thinning,24,d))<1e-3f*NearCover(nearPool,thinning,24,d),"widened, the far pool covers what the near grass does");
            Require(std::abs(HandoverWidth(h,5000)-h.atStart)<1e-6f&&std::abs(HandoverWidth(h,11200)-1)<1e-6f&&std::abs(HandoverWidth(h,20000)-1)<1e-6f&&HandoverWidth(h,9600)>1&&HandoverWidth(h,9600)<h.atEnd,"before the band its start, beyond the taper its own width");
            Limits wide=farPool;wide.widthMin=wide.widthMax=40;
            Require(!ComputeFarHandover(nearPool,wide,thinning,24,40,1,1,2.5f).active,"a far pool that already covers more is left alone");
            nearPool.generatedRange=0;Require(!ComputeFarHandover(nearPool,farPool,thinning,24,40,1,1,2.5f).active,"no near grass, no widening");
            std::cout<<"Far handover: far blades widen x"<<h.atStart<<" to x"<<h.atEnd<<" across 6,400-8,000 to the near grass's cover, back by 11,200: PASS\n";
        }
        {
            Require(std::abs(GrassCover(40,1,60)-0.4f)<1e-6f&&GrassCover(160,1,60)==1&&GrassCover(255,30,60)==1,"density / 100 a point, every point past 100");
            Require(std::abs(GrassCover(100,120,60)-0.25f)<1e-6f&&std::abs(GrassCover(50,90,60)-0.5f*(60.0f/90)*(60.0f/90))<1e-6f,"a position range past the grid widens the type's own grid");
            Require(GrassListLimit(15)==16&&GrassListLimit(7)==8&&GrassListLimit(40)==16&&GrassListLimit(-1)==16,"the game draws iMaxGrassTypesPerTexure + 1 types a list, at most 16");
            const float step=AutoMeshPlantSpacing(5,1,60);
            Require(std::abs(step-60/std::sqrt(5.0f))<1e-4f&&std::abs(5*(step/60)*(step/60)-1)<1e-4f,"auto spacing: the densest list fills one plant a spot");
            Require(AutoMeshPlantSpacing(0,1,60)==60&&AutoMeshPlantSpacing(1000,1,60)==8&&AutoMeshPlantSpacing(0.01f,1,60)==240&&std::abs(AutoMeshPlantSpacing(5,2,60)-60/std::sqrt(10.0f))<1e-4f,"auto spacing within 8 units and four grid steps, finer for more density");
            std::cout<<"Mesh plant cover: density / 100 a point of each type's grid, the list cut as the game draws it, auto spacing "<<step<<" for five plants a square: PASS\n";
        }
        {
            static float plane[4][289]{};const float a=0.3f,b=-0.5f;
            for(int q=0;q<4;++q)for(int y=0;y<17;++y)for(int x=0;x<17;++x)
                plane[q][y*17+x]=a*static_cast<float>(((q&1)*16+x)*128)+b*static_cast<float>(((q>>1)*16+y)*128);
            const float expected=1/std::sqrt(1+a*a+b*b);
            for(float px:{10.0f,700.0f,2047.0f,2100.0f,4000.0f})for(float py:{5.0f,1500.0f,3000.0f}) {
                Require(std::abs(LandNormalZ(plane,px,py)-expected)<1e-4f,"a plane's slope reads the same everywhere on the drawn ground");
                float gx{},gy{};LandGradient(plane,px,py,gx,gy);
                Require(std::abs(gx-a)<1e-4f&&std::abs(gy-b)<1e-4f,"and its gradient is the plane's, along x and y (v0.1.118, the clump's tilt)");
            }
            static float rising[4][289]{};rising[0][1*17+1]=128;
            Require(std::abs(LandNormalZ(rising,96,32)-0.70710678f)<1e-4f&&std::abs(LandNormalZ(rising,32,96)-0.70710678f)<1e-4f,"square (0,0) splits from corner (0,0) to (1,1)");
            static float falling[4][289]{};falling[0][1*17+2]=128;
            Require(std::abs(LandNormalZ(falling,160,32)-1)<1e-4f&&std::abs(LandNormalZ(falling,224,96)-1/std::sqrt(3.0f))<1e-4f,"square (1,0) splits from corner (1,0) to (0,1)");
            std::cout<<"Drawn ground slope (plane, checkerboard): PASS\n";
            for(float px:{0.0f,10.0f,700.0f,2047.0f,2048.0f,2100.0f,4096.0f})for(float py:{0.0f,5.0f,1500.0f,3000.0f,4096.0f})
                Require(std::abs(LandHeight(plane,px,py)-(a*px+b*py))<0.01f,"a plane's height everywhere on the drawn ground");
            Require(std::abs(LandHeight(rising,96,32)-32)<1e-3f&&std::abs(LandHeight(rising,32,96)-32)<1e-3f&&std::abs(LandHeight(rising,64,64)-64)<1e-3f,"a square split from its corner (0,0)");
            Require(std::abs(LandHeight(falling,160,32))<1e-3f&&std::abs(LandHeight(falling,224,96)-64)<1e-3f&&std::abs(LandHeight(falling,192,64))<1e-3f&&std::abs(LandHeight(falling,255.99f,127.99f)-128)<0.05f,"a square split from its corner (1,0)");
            static float rough[4][289]{};
            for(int q=0;q<4;++q)for(int y=0;y<17;++y)for(int x=0;x<17;++x) {
                const unsigned vx=static_cast<unsigned>((q&1)*16+x),vy=static_cast<unsigned>((q>>1)*16+y);
                rough[q][y*17+x]=static_cast<float>((vx*7919u+vy*104729u)%97u)*2;
            }
            float worst=0;
            for(int i=0;i<20000;++i) {
                const float px=std::fmod(static_cast<float>(i)*37.7f,4090.0f)+2,py=std::fmod(static_cast<float>(i)*91.3f,4090.0f)+2;
                float gx{},gy{};LandGradient(rough,px,py,gx,gy);const float d=0.01f;
                worst=std::max(worst,std::abs(LandHeight(rough,px+d,py+d)-LandHeight(rough,px,py)));
                Require(std::abs(gx)<=194.0f/128+1e-3f&&std::abs(gy)<=194.0f/128+1e-3f,"no slope past the table's own steps");
            }
            Require(worst<0.05f,"rough ground's height has no step at any triangle's edge");
            std::cout<<"Drawn ground height (plane, both splits, no steps on rough ground): PASS\n";
        }
        {
            constexpr unsigned n=SceneTops::kSize;const float t=SceneTops::kTexel,a=0.3f,b=-0.2f;
            auto plane=[&](float x,float y){return 500+a*x+b*y;};
            std::vector<float> heights(static_cast<std::size_t>(n)*n);std::vector<std::uint8_t> rules(heights.size(),SceneTops::kLandRule);
            auto in=[](unsigned v,unsigned lo,unsigned hi){return v>=lo&&v<=hi;};
            for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x) {
                const auto i=static_cast<std::size_t>(y)*n+x;const float h=plane((static_cast<float>(x)+0.5f)*t,(static_cast<float>(y)+0.5f)*t);
                const float over=in(x,100,110)&&in(y,100,110)?60.0f:in(x,200,203)&&in(y,200,203)?1.0f:in(x,300,340)&&in(y,300,340)?900.0f:0.0f;
                heights[i]=h+over;if(over>0)rules[i]=over==60?3:0;
            }
            SceneTops tops;tops.SetTile({0,0},heights,rules,1);
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx||dy)tops.SetTile({dx,dy},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),1);
            Require(tops.HasLand({0,0})&&!tops.HasLand({1,0})&&tops.LandTiles()==1,"only the redrawn cell's tile holds land");
            Require(tops.Top(1500,3000)==SceneTops::kEmpty&&tops.SurfaceAt(1500,3000)->rule==0,"the land is no object and carries no mesh rule");
            Require(tops.SurfaceAt(105*t,105*t)->rule==3&&tops.HeightOn(105*t,105*t,3),"a rock on it keeps its height and rule");
            Require(!tops.LandAt(4096+100,100)&&!tops.LandAt(100,-9000),"elsewhere the ground is the game's own");
            float worst=0;
            for(float px:{0.0f,1.0f,77.7f,1500.0f,2900.0f,4095.9f})for(float py:{0.0f,3.0f,1900.0f,3500.0f,4095.9f}) {
                const auto land=tops.LandAt(px,py);Require(land&&!land->covered,"open ground is seen");
                worst=std::max(worst,std::abs(land->height-plane(px,py)));
                Require(std::abs(land->gx-a)<1e-2f&&std::abs(land->gy-b)<1e-2f,"its slope is the drawn one's");
            }
            Require(worst<0.02f,"its height is the drawn one's, to the cell's edges");
            using Verdict=SceneTops::Verdict;
            Require(tops.Query(1500,3000,plane(1500,3000),128)==Verdict::Clear,"open redrawn ground is clear");
            Require(tops.Query(105*t,105*t,tops.LandAt(105*t,105*t)->height,128)==Verdict::Object,"the rock stands on it");
            Require(tops.Query(320*t,320*t,tops.LandAt(320*t,320*t)->height,128)==Verdict::Overhang,"the roof hangs over it");
            const auto rock=*tops.LandAt(105*t,105*t),slab=*tops.LandAt(202*t,202*t),roof=*tops.LandAt(320*t,320*t);
            Require(rock.covered&&slab.covered&&roof.covered,"what covers the ground is known");
            Require(std::abs(rock.height-plane(105*t,105*t))<8&&std::abs(roof.height-plane(320*t,320*t))<30,"under a cover the ground is filled from round it");
            Require(slab.height<=plane(202*t,202*t)+1.01f,"and lies no higher than its cover");
            std::vector<bool> covered;const auto samples=tops.LandSamples({0,0},&covered);
            Require(samples.size()==static_cast<std::size_t>(kGroundSamples)*kGroundSamples&&covered.size()==samples.size()&&tops.LandSamples({1,0}).empty(),"samples of the redrawn cell alone");
            Require(std::abs(samples[50*kGroundSamples+3]-plane(3*32+4,50*32+4))<0.02f&&!covered[50*kGroundSamples+3]&&covered[26*kGroundSamples+26],"at (4, 4) and every 32 units on");
            LandRecord record;record.base=500;record.heights.resize(4*289);
            for(int q=0;q<4;++q)for(int y=0;y<17;++y)for(int x=0;x<17;++x)record.heights[static_cast<std::size_t>(q)*289+static_cast<std::size_t>(y*17+x)]=a*static_cast<float>(((q&1)*16+x)*128)+b*static_cast<float>(((q>>1)*16+y)*128);
            const auto own=record.Samples();
            Require(LandRecord{}.Samples().empty()&&CompareGround(0,0,own,samples,3,&covered).changed.none(),"a cell redrawn as it was changes nothing, under covers either");
            Require(CompareGround(0,0,{},samples,3).changed.all()&&CompareGround(0,0,own,{},3).changed.all(),"unknown ground counts as changed");
            auto now=samples;for(auto& h:now)h+=0.2f;for(int y=80;y<84;++y)for(int x=60;x<64;++x)now[static_cast<std::size_t>(y)*kGroundSamples+static_cast<std::size_t>(x)]+=40;
            auto blocks=CompareGround(0,0,samples,now,0.25f,&covered);
            Require(blocks.changed.count()==1&&blocks.changed[20*GroundBlocks::kSide+15]&&blocks.Holds(15*128+1,20*128+127)&&!blocks.Holds(15*128-1,20*128+1)&&!blocks.Holds(15*128+4096,20*128),"only the mound's block changed");
            auto kept=samples;TakeGround(blocks,now,kept);
            Require(kept[80*kGroundSamples+60]==now[80*kGroundSamples+60]&&kept[0]==samples[0],"what stood still keeps the ground its grass was grown on");
            for(auto& h:now)h+=0.2f;
            Require(CompareGround(0,0,kept,now,0.25f).changed.count()==GroundBlocks::kSide*GroundBlocks::kSide-1u,"so small changes add up until they count");
            auto guess=samples;std::vector<bool> hidden(samples.size(),false);
            for(int i=0;i<200;++i) {guess[static_cast<std::size_t>(i)]+=9;hidden[static_cast<std::size_t>(i)]=true;}
            Require(CompareGround(0,0,samples,guess,0.25f,&hidden).changed.none()&&CompareGround(0,0,samples,guess,0.25f).changed.any(),"a guess under a cover is no change");
            tops.SetTile({0,0},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),std::vector<std::uint8_t>(static_cast<std::size_t>(n)*n,0),2);
            Require(!tops.HasLand({0,0})&&!tops.LandAt(1500,3000),"a tile without land gives the ground back to the game's");
            std::vector<float> holes(16,-1);Require(!FillLand(holes,4,0),"no height at all fills nothing");
            holes[5]=7;Require(FillLand(holes,4,0)&&std::all_of(holes.begin(),holes.end(),[](float h){return h==7;}),"one height fills the rest");
            std::cout<<"Redrawn ground: heights, slope, covers, filling, samples, changed blocks, undone: PASS\n";
        }
        {
            for(float spacing:{32.0f,48.0f,30.0f}) {
                Limits grid;grid.maxRoots=200000;World field(grid);field.Reset(9);Density walk;DensitySettings s;s.spacing=spacing;s.range=6000;s.probes=100000;s.milliseconds=1000;s.maxGenerated=200000;
                const std::array<SourceTile,2> cells{{{-1,0},{0,0}}};const Vec3 center{0,2048,0};
                const auto domain=TerrainTiles(cells,center,6000,grid.tileSize,grid.maxTiles);
                GroundBlocks left{-1,0,{}},right{0,0,{}};left.changed.set(5*32+31);right.changed.set(5*32);right.changed.set(9*32+20);right.changed.set(31*32+31);
                const std::array<GroundBlocks,2> moved{left,right};
                float raised=0;auto changed=[&](float x,float y){return left.Holds(x,y)||right.Holds(x,y);};
                auto wet=[](float x,float y){return PositionSeed({x,y,0})%9==0;};
                auto ground=[&](Vec3 p){
                    const bool up=raised>0&&changed(p.x,p.y);
                    if(wet(p.x,p.y)&&!up)return DensitySample{GroundStatus::Rejected,0,DensityReason::Water};
                    return DensitySample{GroundStatus::Valid,p.x*0.1f+(up?raised:0)};
                };
                for(int i=0;i<200;++i)walk.Update(field,domain,center,1+static_cast<float>(i)*0.01f,s,ground);
                std::map<std::pair<float,float>,std::pair<unsigned,float>> before,after;
                for(const auto& r:field.Capture().roots)before[{r.root.position.x,r.root.position.y}]={r.root.seed,r.root.position.z};
                const auto count=field.RootCount();Require(before.size()==count&&count>1000,"the field is grown, a root a spot");
                unsigned inside=0;for(const auto& [at,root]:before)inside+=changed(at.first,at.second)?1u:0u;
                Require(walk.Update(field,domain,center,4,s,ground).attempted==0,"every spot has its answer");
                Require(walk.Regrow(field,{}).removed==0&&walk.Regrow(field,{}).reopened==0&&field.RootCount()==count,"no change, nothing taken up");
                raised=100;const auto regrown=walk.Regrow(field,moved);
                Require(regrown.removed==inside&&inside>0&&regrown.reopened>regrown.removed&&field.RootCount()==count-inside,"the grass of the changed blocks is taken up, and the refused spots there asked again too");
                std::size_t asked=0;for(int i=0;i<200;++i)asked+=walk.Update(field,domain,center,5+static_cast<float>(i)*0.01f,s,ground).attempted;
                Require(asked==regrown.reopened,"only those spots are asked again");
                for(const auto& r:field.Capture().roots)after[{r.root.position.x,r.root.position.y}]={r.root.seed,r.root.position.z};
                Require(after.size()==field.RootCount()&&field.RootCount()==count-inside+regrown.reopened,"every one of them grows, and no spot twice");
                for(const auto& [at,root]:after) {
                    const auto was=before.find(at);const bool up=changed(at.first,at.second);
                    Require(std::abs(root.second-(at.first*0.1f+(up?100.0f:0.0f)))<0.01f,"on the new ground inside, on the old one outside");
                    Require(was!=before.end()?was->second.first==root.first:up&&wet(at.first,at.second),"the same clumps at the same spots");
                }
            }
            PendingCells cells(65,3,2);PendingScan scan;const auto first=*cells.Next(scan);
            Require(!cells.Decided(first),"a waiting cell has no answer");cells.Resolve(first);Require(cells.Decided(first)&&!cells.Decided(65),"a resolved one has");
            cells.Reopen(first);Require(!cells.Decided(first),"until it is asked again");
            std::cout<<"Grass on changed ground: taken up and grown again in the changed blocks alone, no twins, refused spots asked again: PASS\n";
        }
        {
            SceneTops tops;using Verdict=SceneTops::Verdict;constexpr unsigned n=SceneTops::kSize;const float t=SceneTops::kTexel;
            Require(tops.Query(100,100,0,128)==Verdict::Unknown,"a cell not captured is unknown");
            std::vector<float> first(static_cast<std::size_t>(n)*n,SceneTops::kEmpty);
            for(unsigned y=10;y<=12;++y)for(unsigned x=10;x<=12;++x)first[y*n+x]=120;
            for(unsigned y=0;y<n;++y)first[y*n+n-1]=900;
            tops.SetTile({0,0},first,1);
            float top=0;
            Require(tops.Query(11*t+4,11*t+4,100,128,&top)==Verdict::Object&&top==120,"a surface within reach of the ground is an object on it");
            Require(tops.Query(11*t+4,11*t+4,119.5f,128)==Verdict::Clear,"a surface within a unit of the ground is the ground");
            Require(tops.Query(14*t-1,11*t+4,100,128)==Verdict::Object,"a texel next to the object still counts it");
            Require(tops.Query(15*t+4,11*t+4,100,128,&top)==Verdict::Clear&&top==SceneTops::kEmpty,"two texels away nothing stands");
            Require(tops.Query(11*t+4,11*t+4,-100,128)==Verdict::Overhang,"a surface far above the ground may hide what is under it");
            Require(tops.Query(4096-t/2,2000,100,128)==Verdict::Unknown,"next to a cell not captured, the edge is unknown");
            tops.SetTile({1,0},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),2);
            Require(tops.Query(4096+t/2,2000,100,128)==Verdict::Overhang,"a surface across the cell's edge counts");
            Require(tops.Query(4096+3*t,2000,100,128)==Verdict::Clear,"past it the next cell is clear");
            {
                const auto given=tops.SetTile({1,0},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),2);
                Require(given.size()==static_cast<std::size_t>(n)*n,"a replaced tile hands its storage back");
            }
            tops.SetTile({2,0},std::vector<float>(7,0),3);
            Require(tops.Tiles()==2&&!tops.Has({2,0}),"a tile of the wrong size is dropped");
            tops.SetTile({5,5},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),4,false);
            tops.SetTile({4,4},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),4,true);
            Require(tops.Query(5*4096+2000,5*4096+2000,0,128,nullptr,true)==Verdict::Unknown&&tops.Query(5*4096+2000,5*4096+2000,0,128)==Verdict::Clear,"a tile not settled answers only when settled ones are not required");
            Require(tops.Query(5*4096-t/2,5*4096-t/2,0,128,nullptr,true)==Verdict::Unknown,"a settled tile's edge next to an unsettled one is unknown");
            Require(tops.Query(4*4096+2000,4*4096+2000,0,128,nullptr,true)==Verdict::Clear&&tops.SettledTiles()==3,"a settled tile answers");
            tops.SetTile({5,5},std::vector<float>(static_cast<std::size_t>(n)*n,SceneTops::kEmpty),5,true);
            Require(tops.Query(5*4096+2000,5*4096+2000,0,128,nullptr,true)==Verdict::Clear,"a tile drawn again once settled answers");
            tops.Retain(std::array<SceneTops::CellKey,1>{{{1,0}}});
            Require(tops.Tiles()==1&&tops.Query(100,100,0,128)==Verdict::Unknown,"an unloaded cell's tile is dropped");
            std::cout<<"Scene tops: object, ground, neighbour texels, overhang, unknown and cross-cell edges, settled tiles: PASS\n";
        }
        {
            SceneTops tops;constexpr unsigned n=SceneTops::kSize;const float t=SceneTops::kTexel;
            std::vector<float> heights(static_cast<std::size_t>(n)*n,SceneTops::kEmpty);std::vector<std::uint8_t> rules(heights.size(),0);
            for(unsigned y=0;y<n;++y)for(unsigned x=0;x<200;++x) {
                const float cx=(static_cast<float>(x)+0.5f)*t;
                heights[y*n+x]=x<100?100+0.5f*cx:500;rules[y*n+x]=x<100?3:4;
            }
            tops.SetTile({0,0},heights,rules,1);
            tops.SetTile({-1,0},std::vector<float>(static_cast<std::size_t>(n)*n,50),1);
            const auto s=tops.SurfaceAt(40*t+1,30*t+5);
            Require(s&&s->rule==3&&std::abs(s->height-(100+0.5f*40.5f*t))<1e-3f,"a texel's own surface: its height at the centre and its rule");
            const auto between=tops.HeightOn(40*t+3,30*t+5,3);
            Require(between&&std::abs(*between-(100+0.5f*(40*t+3)))<1e-3f,"between texel centres the height follows the plane");
            Require(!tops.HeightOn(40*t+3,30*t+5,4)&&!tops.HeightOn(40*t+3,30*t+5,0),"another rule, or none, has no height there");
            Require(!tops.HeightOn(100*t-1,30*t,3)&&tops.HeightOn(100*t+t,30*t,4),"at a rule's border the height is left out, past it the next rule has its own");
            Require(!tops.HeightOn(300*t,30*t,3)&&tops.SurfaceAt(300*t,30*t)->rule==0,"nothing drawn: no rule, no height");
            const auto old=tops.SurfaceAt(-100,30*t);
            Require(old&&old->rule==0&&old->height==50&&!tops.HeightOn(-100,30*t,3),"a tile with no rules reads rule 0");
            Require(!tops.HeightOn(t*0.25f,30*t,3),"next to a tile without rules, no rule's height");
            Require(tops.Covers(100,100)&&tops.Covers(-1,100)&&!tops.Covers(100,-1)&&!tops.SurfaceAt(100,-1),"a cell's tile covers it; a missing one gives nothing");
            tops.SetTile({1,0},std::vector<float>(static_cast<std::size_t>(n)*n,7),std::vector<std::uint8_t>(5,9),1);
            Require(tops.SurfaceAt(4096+100,100)->rule==0,"rules of the wrong size count as none");
            std::cout<<"Scene tops' mesh rules: texel surfaces, heights between centres, borders, tiles without rules: PASS\n";
        }
        World outside(config);outside.Reset(1);Density deferred;settings.range=100;settings.spacing=32;
        const std::array<SourceTile,1> distant{{{1,0}}};
        stats=deferred.Update(outside,distant,{},1,settings,valid);
        Require(stats.outsideTiles==1&&stats.scanned==0&&stats.attempted==0,"wholly outside tiles cost no grid walks or engine probes");
        stats=deferred.Update(outside,distant,{80,0,0},2,settings,valid);
        Require(stats.accepted>0,"outside tile becomes eligible without losing its unresolved cells");
    }
    {
        Limits config;config.tileSize=128;config.maxRoots=32;
        World world(config);world.Reset(1);Density density;DensitySettings settings;
        settings.spacing=16;settings.range=400;settings.maxGenerated=32;settings.probes=512;settings.milliseconds=100;
        const std::array<SourceTile,5> domain{{{0,0},{1,0},{2,0},{3,0},{4,0}}};
        auto valid=[](Vec3){return DensitySample{GroundStatus::Valid,0};};
        auto first=density.Update(world,domain,{0,0,0},0,settings,valid);
        Require(first.accepted==32&&first.timing.totalMs>=first.timing.setupMs&&first.timing.totalMs>=first.timing.insertMs&&first.timing.insertDetail.newTiles>0&&first.timing.insertDetail.loopMs>=first.timing.insertDetail.mapMs,"cap baseline and insertion phase counters");
        const auto moved=density.Update(world,domain,{512,0,0},1,settings,valid);
        unsigned near=0;for(const auto& root:world.Capture().roots)if(root.tile!=~0u) {
            const float dx=root.root.position.x-512,dy=root.root.position.y;
            near+=dx*dx+dy*dy<128*128;
        }
        Require(world.RootCount()==32&&near>0&&moved.reclaimed>0&&moved.accepted>0&&moved.timing.totalMs>=moved.timing.setupMs,"cap-pressure route replaces distant roots with nearby terrain roots within storage limit");
        const auto back=density.Update(world,domain,{0,0,0},2,settings,valid);
        unsigned returned=0;for(const auto& root:world.Capture().roots)if(root.tile!=~0u) {
            const auto& p=root.root.position;returned+=p.x*p.x+p.y*p.y<128*128;
        }
        Require(world.RootCount()==32&&returned>0&&back.reclaimed>0,"reclaimed cells can regenerate after returning to the original focus");
        World rejectedWorld(config);rejectedWorld.Reset(1);Density rejectedDensity;
        rejectedDensity.Update(rejectedWorld,domain,{0,0,0},0,settings,valid);
        const auto beforeReject=rejectedWorld.Capture();
        const auto rejected=rejectedDensity.Update(rejectedWorld,domain,{512,0,0},1,settings,[](Vec3){return DensitySample{GroundStatus::Rejected,0};});
        Require(rejected.reclaimed==0&&rejectedWorld.RootCount()==32&&rejected.rejected>0,"rejected ground cannot evict existing grass at the cap");
        const auto afterReject=rejectedWorld.Capture();
        Require(beforeReject.roots.size()==afterReject.roots.size(),"rejected cap route retains root storage");
        std::cout<<"Root cap priority: move 512 units with "<<near<<" nearby roots, return with "<<returned<<" nearby roots, cap maintained: PASS\n";
        Limits larger=config;larger.maxRoots=320;World bounded(larger);bounded.Reset(1);Density boundedDensity;
        DensitySettings boundedSettings=settings;boundedSettings.maxGenerated=320;boundedSettings.range=1000;
        const std::array<SourceTile,6> wider{{{0,0},{1,0},{2,0},{3,0},{4,0},{5,0}}};
        boundedDensity.Update(bounded,wider,{},0,boundedSettings,valid);
        Require(bounded.RootCount()==320,"larger priority fixture reaches its root cap");
        const auto boundedMove=boundedDensity.Update(bounded,wider,{512,0,0},1,boundedSettings,valid);
        Require(boundedMove.reclaimed>32&&boundedMove.reclaimed<=kReclaimPerUpdate&&bounded.RootCount()==320,"full-cap replacement keeps pace with nearby ground, within its update limit");
        unsigned underPlayer=0;for(const auto& root:bounded.Capture().roots)if(root.tile!=~0u&&root.root.position.x>=640)++underPlayer;
        Require(underPlayer==64,"ground nearest the moved player is complete after one capped update");
        DensityStats rest;unsigned idle=0;
        for(unsigned i=0;i<64&&idle<3;++i) {rest=boundedDensity.Update(bounded,wider,{512,0,0},2+i*0.01f,boundedSettings,valid);idle=rest.attempted==0&&rest.capped?idle+1:0;}
        Require(idle==3&&bounded.RootCount()==320,"a settled capped pool costs no probes at rest");
        const auto walked=boundedDensity.Update(bounded,wider,{448,0,0},3,boundedSettings,valid);
        Require(walked.attempted>0,"moving on reopens probing after rest");
    }
    {
        Limits config;config.tileSize=256;config.maxRoots=1u<<20;config.maxTiles=4096;
        std::vector<SourceTile> domain;for(int x=-12;x<12;++x)for(int y=-12;y<12;++y)domain.push_back({x,y});
        DensitySettings settings;settings.spacing=32;settings.range=1600;settings.probes=1u<<16;settings.milliseconds=10000;settings.maxGenerated=1u<<20;
        unsigned probes=0;
        auto valid=[&probes](Vec3){++probes;return DensitySample{GroundStatus::Valid,0};};
        auto fill=[&](World& w,Density& d,Vec3 c,float& time,DensityStats* total) {
            for(unsigned i=0;i<40;++i) {
                const auto st=d.Update(w,domain,c,time,settings,valid);time+=0.6f;
                if(total) {total->deferred+=st.deferred;total->recalled+=st.recalled;total->retired+=st.retired;}
            }
        };
        auto present=[](const World& w) {std::map<std::uint32_t,Vec3> m;for(const auto& r:w.Capture().roots)if(r.tile!=~0u)m[r.root.seed]=r.root.position;return m;};
        DensitySettings wide=settings;wide.range=2600;
        World fullWorld(config);fullWorld.Reset(1);Density fullDensity;float t0=0;
        std::swap(settings,wide);fill(fullWorld,fullDensity,{300,0,0},t0,nullptr);std::swap(settings,wide);
        const auto all=present(fullWorld);
        settings.thinning.full=400;
        World thin(config);thin.Reset(1);Density thinDensity;float t1=0;probes=0;DensityStats first;
        fill(thin,thinDensity,{0,0,0},t1,&first);
        auto kept=present(thin);unsigned wanted=0,inRange=0;
        for(const auto& [seed,p]:all) {
            const float d=std::hypot(p.x,p.y);if(d>settings.range)continue;
            const bool want=settings.thinning.Wanted(seed,d);wanted+=want?1u:0u;++inRange;
            Require(want==kept.contains(seed),"the thinned field is exactly the wanted subset of the full one");
        }
        Require(wanted>0&&wanted<inRange&&kept.size()==wanted,"thinning keeps a proper subset");
        Require(first.deferred>0&&probes==wanted,"set-aside cells take no probe");
        const auto before=kept;DensityStats moved;
        fill(thin,thinDensity,{600,0,0},t1,&moved);
        kept=present(thin);unsigned added=0,stayed=0;
        for(const auto& [seed,p]:kept) {
            const float d=std::hypot(p.x-600,p.y);
            Require(d<=settings.range+512&&!settings.thinning.Unwanted(seed,d),"after moving no root is past its rank's hysteresis");
            added+=before.contains(seed)?0u:1u;
        }
        for(const auto& [seed,p]:all) {
            const float d=std::hypot(p.x-600,p.y);if(d>settings.range)continue;
            if(RootRank(seed)<settings.thinning.Scale(d)/1.08f)Require(kept.contains(seed),"what became wanted is generated, within the recall tolerance");
            if(before.contains(seed)&&!settings.thinning.Unwanted(seed,d)&&d<=settings.range) {Require(kept.contains(seed),"what is still wanted stays: no churn");++stayed;}
        }
        Require(added>0&&stayed>0&&moved.recalled>0&&moved.retired>0,"moving recalls set-aside cells, adds and retires");
        std::cout<<"Near thinning: "<<wanted<<" of the full field's roots wanted, "<<first.deferred<<" cells set aside unprobed; moving 600 units recalled "<<moved.recalled
            <<", added "<<added<<", retired "<<moved.retired<<", kept "<<stayed<<": PASS\n";
    }
    {
        Limits limits;limits.tileSize=128;limits.maxRoots=3;World world(limits);world.Reset(1);
        Root native{{512,0,0},1},far{{512,32,0},2},near{{0,0,0},3};far.spawnTime=near.spawnTime=0;
        const std::array<Root,3> roots{{native,far,near}};
        Require(world.Insert(1,roots,{})==3,"priority fixture fills the root pool with native and generated roots");
        Require(world.ReclaimDistantGenerated({},500,32,2).empty()&&world.RootCount()==3,"priority margin prevents replacements without a sufficient distance gain");
        Require(world.ReclaimDistantGenerated({},100,512,2).empty()&&world.RootCount()==3,"wide hysteresis preserves resident roots under small focus changes");
        const auto removed=world.ReclaimDistantGenerated({},100,32,1);
        Require(removed.size()==1&&world.RootCount()==2&&world.NativeCount()==1,"priority reclaim removes only one generated root and preserves native input");
        const auto snapshot=world.Capture();bool nativePresent=false;for(const auto& root:snapshot.roots)if(root.tile!=~0u&&root.root.spawnTime<0)nativePresent=true;
        Require(nativePresent,"native root remains resident after priority reclaim");
        std::cout<<"Root cap reclaim: distance margin, per-call budget, and native preservation: PASS\n";
    }
    {
        Limits limits;World world(limits);world.Reset(1);std::vector<Root> roots;
        for(unsigned y=0;y<100;++y)for(unsigned x=0;x<100;++x) {
            Root root{{600.0f+8*x,600.0f+8*y,0},x+y*100+1};root.spawnTime=0;roots.push_back(root);
        }
        const Vec3 focus{1024,1024,0};
        Require(world.Insert(1,roots,focus)==roots.size(),"reclaim spatial-skip fixture insertion");
        const auto started=std::chrono::steady_clock::now();
        for(unsigned i=0;i<100;++i)Require(world.ReclaimDistantGenerated(focus,500,500,16).empty(),"interior root groups cannot be reclaimed");
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        const auto removed=world.ReclaimDistantGenerated(focus,250,250,16);
        Require(removed.size()==16&&world.RootCount()==roots.size()-16,"spatial skip still finds eligible fringe roots");
        for(const auto p:removed) {const float dx=p.x-focus.x,dy=p.y-focus.y;Require(dx*dx+dy*dy>500*500,"reclaimed roots satisfy the distance threshold");}
        std::cout<<"Reclaim spatial skip: 100 empty 10000-root scans in "<<elapsed<<" ms; fringe removal: PASS\n";
    }
    {
        Limits limits;limits.tileSize=128;
        for(float threshold:{0.0f,32.0f,64.0f,120.0f,180.0f,300.0f}) {
            World world(limits);world.Reset(1);std::vector<Root> roots;unsigned expected=0;
            for(int y=-16;y<=16;++y)for(int x=-16;x<=16;++x) {
                Root root{{static_cast<float>(x*16),static_cast<float>(y*16),0},static_cast<unsigned>((x+16)+(y+16)*33+1)};
                if((x+y+64)%11)root.spawnTime=0;
                if(root.spawnTime>=0&&root.position.x*root.position.x+root.position.y*root.position.y>threshold*threshold)++expected;
                roots.push_back(root);
            }
            Require(world.Insert(1,roots,{})==roots.size(),"reclaim parity fixture insertion");
            const auto removed=world.ReclaimDistantGenerated({},0,threshold,static_cast<unsigned>(roots.size()));
            Require(removed.size()==expected,"reclaim spatial skips agree with brute-force threshold across negative tiles");
        }
    }
    {
        Limits limits;limits.tileSize=128;limits.maxRoots=4096;
        World world(limits);world.Reset(7);std::vector<Root> roots;
        for(unsigned i=0;i<2050;++i) {Root root{{static_cast<float>(i%128)*16,static_cast<float>(i/128)*16,0},i+1};root.spawnTime=0;roots.push_back(root);}
        Root survivor{{10000,0,0},2051};survivor.spawnTime=0;roots.push_back(survivor);
        roots.push_back(Root{{10032,0,0},2052});
        Require(world.Insert(7,roots,{})==roots.size(),"retirement fixture inserts generated and native roots");
        const auto topology=world.Topology();unsigned retired=0,calls=0;
        for(;;) {
            const auto removed=world.TrimGenerated({10000,0,0},100,64);
            Require(removed.size()<=64,"retirement never exceeds the per-update removal budget");
            retired+=static_cast<unsigned>(removed.size());++calls;
            if(removed.size()<64)break;
            Require(calls<40,"retirement completes over a bounded number of updates");
        }
        Require(retired==2050&&world.RootCount()==2&&world.NativeCount()==1&&world.Topology()==topology,"batched retirement preserves near generated/native roots and resident layout");
        std::cout<<"Retirement batches: "<<retired<<" far roots removed in "<<calls<<" calls with 64-root cap: PASS\n";
    }
    {
        Limits limits;limits.tileSize=128;limits.maxRoots=1024;
        std::vector<Root> roots;unsigned seed=1;
        for(int tx=-1;tx<=1;++tx)for(int ty=-1;ty<=1;++ty)for(int x=0;x<8;++x)for(int y=0;y<8;++y) {
            Root root{{tx*128+x*16+0.11f,ty*128+y*16+0.12f,0},seed++};
            root.spawnTime=seed%13==0?-1.0f:0.0f;roots.push_back(root);
        }
        for(const auto center:std::array<Vec3,4>{{{}, {41,-33,0}, {-187,97,0}, {201,211,0}}})for(float range:{50.0f,125.0f,220.0f}) {
            World world(limits);world.Reset(1);Require(world.Insert(1,roots,center)==roots.size(),"trim parity fixture inserts every grid root");
            unsigned removed=0,calls=0;
            for(;;) {
                const auto batch=world.TrimGenerated(center,range,17);removed+=static_cast<unsigned>(batch.size());++calls;
                if(batch.size()<17)break;
                Require(calls<40,"trim parity fixture finishes its bounded passes");
            }
            std::vector<unsigned> expected,actual;
            for(const auto& root:roots) {
                const float dx=root.position.x-center.x,dy=root.position.y-center.y;
                if(root.spawnTime<0||dx*dx+dy*dy<=range*range)expected.push_back(root.seed);
            }
            for(const auto& resident:world.Capture().roots)if(resident.tile!=~0u)actual.push_back(resident.root.seed);
            std::sort(expected.begin(),expected.end());std::sort(actual.begin(),actual.end());
            Require(actual==expected&&removed+actual.size()==roots.size(),"skipped X/Y interior groups match the full root-distance test");
        }
        std::cout<<"Trim spatial skipping: 12 mixed native/generated, negative-coordinate circle cases match brute force: PASS\n";
        Limits large;large.tileSize=2048;large.maxRoots=16384;
        World interior(large);interior.Reset(1);std::vector<Root> dense;
        for(unsigned x=0;x<96;++x)for(unsigned y=0;y<96;++y) {
            Root root{{x*16.0f+0.1f,y*16.0f+0.1f,0},static_cast<unsigned>(dense.size()+1)};
            root.spawnTime=0;dense.push_back(root);
        }
        Require(interior.Insert(1,dense,{})==dense.size(),"interior-skip benchmark inserts dense boundary-tile roots");
        const auto started=std::chrono::steady_clock::now();
        for(unsigned n=0;n<100;++n)Require(interior.TrimGenerated({},2500,64).empty(),"interior-skip scan preserves every in-range root");
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        std::cout<<"Trim interior-skip fixture: "<<dense.size()<<" roots, 100 empty boundary scans in "<<elapsed<<" ms: PASS\n";
        World partial(large);partial.Reset(1);std::vector<Root> ring;
        for(unsigned i=0;i<kTrimScanLimit+1000;++i) {
            Root root{{1500,1999.9f,i*0.25f},i+1};root.spawnTime=0;ring.push_back(root);
        }
        Root distant{{1500,2000.2f,0},kTrimScanLimit+1001};distant.spawnTime=0;ring.push_back(distant);
        Require(partial.Insert(1,ring,{})==ring.size(),"partial-scan fixture inserts a dense in-range boundary group");
        bool incomplete=false;
        Require(partial.TrimGenerated({},2500,64,&incomplete).empty()&&incomplete,"empty trim pauses after the scan limit without losing its position");
        unsigned passes=1,retired=0;
        do {retired+=static_cast<unsigned>(partial.TrimGenerated({},2500,64,&incomplete).size());++passes;}while(incomplete&&passes<10);
        Require(!incomplete&&passes>1&&retired==1&&partial.RootCount()==ring.size()-1,"partial trim resumes and reaches an out-of-range root after an empty scan");
        std::cout<<"Trim scan cursor: "<<ring.size()-1<<" in-range roots and one distant root checked over "<<passes<<" bounded calls: PASS\n";
    }
    {
        Limits limits;limits.tileSize=128;World world(limits);world.Reset(1);
        Root retired{{100,0,0},1},near{{0,0,0},2};retired.spawnTime=near.spawnTime=0;
        const std::array<Root,2> roots{{retired,near}};
        Require(world.Insert(1,roots,{})==2,"ground-queue fixture inserts both roots");
        Require(world.TrimGenerated({},20,1).size()==1&&world.RootCount()==1,"partial-tile retirement leaves its nearby root");
        const GroundPatch flat{GroundStatus::Valid,{0,0,1},18};
        auto stats=world.RefineGround({},1000,1,1,[&](const Root&){return flat;});
        Require(stats.refined==1&&stats.attempted==1,"ground refinement skips a retired queue key and reaches its surviving root");
        Require(world.Insert(1,std::span<const Root>{&retired,1},{})==1,"retired root can regenerate into the same tile");
        stats=world.RefineGround({},1000,1,2,[&](const Root&){return flat;});
        Require(stats.refined==1&&world.RootCount()==2,"regenerated root is refined once after lazy queue cleanup");
        std::cout<<"Ground queue: stale retired key skipped; survivor and regenerated root refined: PASS\n";
    }
    {
        for(float spacing:{16.0f,48.0f})for(SourceTile owner:std::array<SourceTile,2>{{{0,0},{-1,-1}}}) {
            Limits limits;World reference(limits),masked(limits);reference.Reset(7);masked.Reset(7);
            Density full,edge;DensitySettings settings;settings.spacing=spacing;settings.range=10000;settings.probes=2048;settings.milliseconds=100;
            const std::array<SourceTile,1> domain{{owner}};const Vec3 center{owner.x*limits.tileSize,owner.y*limits.tileSize,0};
            auto valid=[](Vec3){return DensitySample{GroundStatus::Valid,0};};
            for(unsigned i=0;i<20;++i)full.Update(reference,domain,center,0,settings,valid);
            const auto baseline=reference.Capture();settings.range=900;unsigned scans=0,rows=0;
            settings.milliseconds=1e-20f;
            const auto expired=edge.Update(masked,domain,center,0,settings,valid);
            Require(expired.maskRows==0&&expired.attempted==0&&expired.scanned==0,"expired generation budget defers eligibility construction and sampling");
            settings.milliseconds=100;
            for(unsigned i=0;i<20;++i) {const auto stats=edge.Update(masked,domain,center,0,settings,valid);scans+=stats.scanned;rows+=stats.maskRows;}
            const auto actual=masked.Capture();std::vector<Root> expected;
            for(auto r:baseline.roots) {const auto p=r.root.position;const float dx=p.x-center.x,dy=p.y-center.y;if(dx*dx+dy*dy<=900*900)expected.push_back(r.root);}
            Require(actual.roots.size()==expected.size(),"masked population exactly matches brute-force circle filtering");
            for(unsigned i=0;i<expected.size();++i)Require(actual.roots[i].root.seed==expected[i].seed&&actual.roots[i].root.position.x==expected[i].position.x&&actual.roots[i].root.position.y==expected[i].position.y,"circle masking preserves accepted root identity and permutation order, including owner clamping");
            Require(scans<baseline.roots.size()&&rows>0,"edge masks reduce visits and account for construction work");
            for(Vec3 focus:std::array<Vec3,4>{{{center.x+250,center.y,0},{center.x+600,center.y+300,0},center,center}}) {
                if(focus.x==center.x&&focus.y==center.y)settings.range=1400;
                for(unsigned i=0;i<20;++i)edge.Update(masked,domain,focus,1,settings,valid);
                const auto snapshot=masked.Capture();
                for(auto root:baseline.roots) {
                    const auto p=root.root.position;const float dx=p.x-focus.x,dy=p.y-focus.y;
                    if(dx*dx+dy*dy>settings.range*settings.range)continue;
                    Require(std::any_of(snapshot.roots.begin(),snapshot.roots.end(),[&](auto present){return present.tile!=~0u&&present.root.seed==root.root.seed&&present.root.position.x==p.x&&present.root.position.y==p.y;}),"movement, mask rebuild, retirement/return and stationary range increase preserve all eligible placements");
                }
            }
            std::cout<<"Circle population spacing "<<spacing<<" owner "<<owner.x<<": "<<scans<<" visits versus "<<baseline.roots.size()<<" scalar cells; "<<rows<<" constructed rows: PASS\n";
        }
    }
    Root anchor{{0,0,0},123};
    std::array<GroundPoint,5> samples{};
    const auto flat=FitGroundPatch(anchor,18,samples);
    Require(flat.status==GroundStatus::Valid&&flat.normal.z==1,"flat terrain fit");
    samples[1].height=2.7f;samples[2].height=6.3f;samples[3].height=-6.3f;samples[4].height=-2.7f;
    const auto slope=FitGroundPatch(anchor,18,samples);
    Require(slope.status==GroundStatus::Valid&&std::abs(slope.normal.x/slope.normal.z+0.25f)<1e-5f&&std::abs(slope.normal.y/slope.normal.z-0.1f)<1e-5f,"sloped terrain fit");
    auto bad=samples;bad[2].sameSurface=false;Require(FitGroundPatch(anchor,18,bad).status==GroundStatus::Rejected,"surface boundary exclusion");
    bad=samples;bad[3].submerged=true;Require(FitGroundPatch(anchor,18,bad).status==GroundStatus::Rejected,"water exclusion");
    bad=samples;bad[1].height+=8;Require(FitGroundPatch(anchor,18,bad).status==GroundStatus::Rejected,"nonplanar patch exclusion");
    Root above=anchor;above.position.z=10;Require(FitGroundPatch(above,18,samples).status==GroundStatus::Rejected,"preserve elevated native anchors");
    {
        std::array<GroundPoint,5> steep{};const float rise=18*std::tan(60*0.017453293f);
        steep[1].height=steep[2].height=rise;steep[3].height=steep[4].height=-rise;
        Require(FitGroundPatch(anchor,18,steep).status==GroundStatus::Rejected,"a 60-degree patch is too steep for the land's 45");
        const auto fitted=FitGroundPatch(anchor,18,steep,std::cos(65*0.017453293f));
        Require(fitted.status==GroundStatus::Valid&&std::abs(fitted.normal.z-0.5f)<1e-4f,"and fits under a mesh limit of 65");
        std::array<GroundPoint,5> cliff{};const float wall=18*std::tan(85*0.017453293f);
        cliff[1].height=cliff[2].height=wall;cliff[3].height=cliff[4].height=-wall;
        Require(FitGroundPatch(anchor,18,cliff,0).status==GroundStatus::Rejected,"an 85-degree patch is refused whatever the limit asks: 80 at most");
        Require(SteepBlades(1)==1&&SteepBlades(0.70710678f)==1&&std::abs(SteepBlades(0.5f)-1.41421356f)<1e-4f&&std::abs(SteepBlades(0.01f)-0.70710678f/kLeastUp)<1e-4f,
            "steep clumps grow more blades past 45 degrees, at most as at 80");
    }
    World world;world.Reset(1);Root anchors[]{anchor,{{64,0,0},456},{{128,0,0},789}};world.Insert(1,anchors,{});
    const auto snapshot=world.Capture();const auto revision=world.Revision(),topology=world.Topology();
    auto stats=world.RefineGround({},1000,2,1,[&](const Root&){return slope;});
    Require(stats.attempted==2&&stats.refined==2,"per-update terrain budget");
    stats=world.RefineGround({},1000,2,1,[&](const Root&){return slope;});Require(stats.attempted==1&&stats.refined==1,"each accepted root sampled once");
    const auto changes=world.RootUpdatesSince(revision);Require(changes&&changes->size()==3&&world.Topology()==topology,"refinement produces incremental records without changing topology");
    for(const auto& change:*changes)Require(change.index<snapshot.roots.size()&&change.value.root.seed==snapshot.roots[change.index].root.seed,"incremental GPU root indices remain stable");
    View view;view.time=1;const auto start=world.Build(view);view.time=1.175f;const auto half=world.Build(view);view.time=2;const auto end=world.Build(view);
    for(std::size_t i=0;i<start.lod[0].size();++i) {
        const auto a=start.lod[0][i].position,b=half.lod[0][i].position,c=end.lod[0][i].position;
        Require(std::abs(b.x-(a.x+c.x)*0.5f)<0.001f&&std::abs(b.y-(a.y+c.y)*0.5f)<0.001f,"spread must ease in without reseeding");
        const float x=c.x-a.x,y=c.y-a.y,z=c.z-a.z;
        Require(x*x+y*y<=18*18+0.01f&&std::abs(z-0.25f*x+0.1f*y)<0.001f,"distributed roots remain on validated local plane");
        Require(start.lod[0][i].phase==end.lod[0][i].phase&&start.lod[0][i].anchorDistance==end.lod[0][i].anchorDistance,"spread keeps blade identity and anchor-based LOD distance");
    }
    World retry;retry.Reset(1);retry.Insert(1,{&anchor,1},{});
    stats=retry.RefineGround({},1000,1,0,[](const Root&){return GroundPatch{};});Require(stats.unavailable==1,"unloaded terrain remains retryable");
    stats=retry.RefineGround({},1000,1,0.1f,[&](const Root&){return flat;});Require(stats.attempted==0,"unloaded tile retry cooldown");
    stats=retry.RefineGround({},1000,1,0.6f,[&](const Root&){return flat;});Require(stats.refined==1,"retry after terrain becomes available");
    World history;history.Reset(1);std::vector<Root> many;
    for(unsigned i=0;i<5000;++i)many.push_back({{static_cast<float>(i%100),static_cast<float>(i/100),0},i});
    history.Insert(1,many,{});history.Capture();const auto oldRevision=history.Revision();
    history.RefineGround({},1000,5000,1,[&](const Root&){return flat;});
    Require(!history.RootUpdatesSince(oldRevision).has_value(),"bounded update history must request a full upload when records were lost");
    std::cout<<"Ground spread: plane fitting, surface/water/curvature rejection, budgets, retry cooldown, stable identity, eased placement: PASS\n";
}
