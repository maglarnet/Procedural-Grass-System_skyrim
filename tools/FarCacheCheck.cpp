// SPDX-License-Identifier: GPL-3.0-only
#include "FarTerrainCache.h"
#include "FarPlacement.h"
#include "FarProfileOrderFormat.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <sstream>
#include <string>
#include <vector>

using namespace NMN::Grass;
namespace {
constexpr std::uint32_t worldspace=0x3c;
void Require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
void PutU32(std::vector<std::uint8_t>& bytes,std::size_t offset,std::uint32_t value) {
    for(unsigned i=0;i<4;++i)bytes.at(offset+i)=static_cast<std::uint8_t>(value>>(i*8));
}
void PutF32(std::vector<std::uint8_t>& bytes,std::size_t offset,float value) {PutU32(bytes,offset,std::bit_cast<std::uint32_t>(value));}
std::vector<std::uint8_t> Fixture(std::array<std::uint8_t,32>& fingerprint) {
    std::vector<std::uint8_t> bytes(FarCacheHeaderBytes+2*FarCacheCellBytes);
    for(unsigned i=0;i<8;++i)bytes[i]=static_cast<std::uint8_t>("NMNGFAR2"[i]);
    PutU32(bytes,8,2);PutU32(bytes,12,worldspace);PutU32(bytes,16,2);
    PutU32(bytes,20,128);PutU32(bytes,24,FarCacheCellBytes);
    for(unsigned i=0;i<fingerprint.size();++i)bytes[32+i]=fingerprint[i]=static_cast<std::uint8_t>(i*7+3);
    for(unsigned cellIndex=0;cellIndex<2;++cellIndex) {
        const auto offset=FarCacheHeaderBytes+cellIndex*FarCacheCellBytes;
        PutU32(bytes,offset,cellIndex==0?static_cast<std::uint32_t>(-1):0);
        PutU32(bytes,offset+4,0);PutF32(bytes,offset+8,10.0f+cellIndex);
        PutU32(bytes,offset+12,cellIndex==0?1:0);
        for(unsigned y=0;y<FarLatticeSide;++y)for(unsigned x=0;x<FarLatticeSide;++x) {
            const unsigned i=y*FarLatticeSide+x;
            PutF32(bytes,offset+16+i*4,100.0f*cellIndex+x+2.0f*y);
        }
        for(unsigned q=0;q<4;++q)for(unsigned y=0;y<FarGrassQuadrantSide;++y)
            for(unsigned x=0;x<FarGrassQuadrantSide;++x) {
                const unsigned i=q*FarGrassQuadrantSide*FarGrassQuadrantSide+y*FarGrassQuadrantSide+x;
                bytes[offset+16+FarLatticeSamples*4+i]=static_cast<std::uint8_t>(q*20+x*7);
            }
    }
    return bytes;
}
}
void CheckFarCache() {
    std::istringstream lines{"NMN-PROFILE-ORDER-1\r\nfingerprint\n"};
    std::string line;
    Require(ReadFarProfileLine(lines,line)&&line=="NMN-PROFILE-ORDER-1","Windows manifest line ending");
    Require(ReadFarProfileLine(lines,line)&&line=="fingerprint","Unix manifest line ending");
    Require(!ReadFarProfileLine(lines,line),"manifest end of file");
    std::array<std::uint8_t,32> fingerprint{};
    const auto source=Fixture(fingerprint);
    FarTerrainCache cache;std::string error;
    Require(DecodeFarTerrainCache(source,worldspace,fingerprint,cache,error)&&error.empty(),"decode valid far cache");
    Require(cache.cells.size()==2&&cache.Find(-1,0)&&cache.Find(0,0)&&!cache.Find(1,0),"sorted cell lookup");
    const auto sample=cache.Sample(-4096+64,192);
    Require(sample&&std::abs(sample->height-3.5f)<0.0001f&&std::abs(sample->grassWeight-3.5f/255.0f)<0.0001f,
        "negative cell bilinear height and grass mask");
    Require(sample->hasWater&&sample->waterHeight==10.0f,"cell water metadata");
    const auto seamLeft=cache.Sample(-4096.0f+2047.875f,0.0f);
    const auto seamRight=cache.Sample(-4096.0f+2048.0f,0.0f);
    Require(seamLeft&&seamRight&&seamLeft->grassWeight>0.43f&&seamRight->grassWeight<0.08f,
        "retain distinct painted masks on both sides of quadrant seam");
    const auto nextCell=cache.Sample(0.0f,0.0f);
    Require(nextCell&&nextCell->height==100.0f,"exact cell boundary selects adjacent cell");
    const auto boundary=cache.Sample(4095.0f,4095.0f);
    Require(boundary&&boundary->height>195.0f&&!boundary->hasWater,"last lattice interval and dry cell");
    Require(!cache.Sample(4096.0f,0.0f)&&!cache.Sample(std::numeric_limits<float>::quiet_NaN(),0.0f),
        "missing cell and nonfinite coordinate");
    auto Reject=[&](std::vector<std::uint8_t> bytes,std::uint32_t expectedWorldspace=worldspace,
                    const std::array<std::uint8_t,32>* expectedFingerprint=nullptr) {
        const auto before=cache.cells.size();
        Require(!DecodeFarTerrainCache(bytes,expectedWorldspace,expectedFingerprint?*expectedFingerprint:fingerprint,cache,error)
            &&!error.empty()&&cache.cells.size()==before,"reject invalid far cache without changing active data");
    };
    auto changed=source;changed[0]='X';Reject(changed);
    changed=source;PutU32(changed,8,1);Reject(changed);
    changed=source;PutU32(changed,16,4097);Reject(changed);
    changed=source;PutU32(changed,20,64);Reject(changed);
    changed=source;PutU32(changed,24,FarCacheCellBytes-1);Reject(changed);
    changed=source;PutU32(changed,28,1);Reject(changed);
    changed=source;changed.pop_back();Reject(changed);
    Reject(source,worldspace+1);
    auto stale=fingerprint;stale[0]^=1;Reject(source,worldspace,&stale);
    changed=source;PutU32(changed,FarCacheHeaderBytes+FarCacheCellBytes,static_cast<std::uint32_t>(-1));Reject(changed);
    changed=source;PutU32(changed,FarCacheHeaderBytes+FarCacheCellBytes,static_cast<std::uint32_t>(-2));Reject(changed);
    changed=source;PutU32(changed,FarCacheHeaderBytes+12,2);Reject(changed);
    changed=source;PutF32(changed,FarCacheHeaderBytes+8,std::numeric_limits<float>::quiet_NaN());Reject(changed);
    changed=source;PutF32(changed,FarCacheHeaderBytes+16,std::numeric_limits<float>::quiet_NaN());Reject(changed);
    auto flat=cache;
    auto& flatCell=flat.cells.front();
    flatCell.heights.fill(100);flatCell.grassWeight.fill(255);
    flatCell.waterHeight=0;flatCell.hasWater=true;
    const FarPlacementSettings settings{0,1000,64,1000};
    const Vec3 center{-2048,2048,0};
    const auto first=BuildFarCandidates(flat,center,settings),second=BuildFarCandidates(flat,center,settings);
    Require(first.stats.accepted>0&&first.stats.accepted==second.stats.accepted&&
        first.roots.front().position.x==second.roots.front().position.x&&
        first.roots.front().seed==second.roots.front().seed,"stable far root candidates on negative cell");
    {
        auto painted=flat;auto& cell=painted.cells.front();const double full=first.stats.accepted;
        cell.grassWeight.fill(128);const auto half=BuildFarCandidates(painted,center,settings);
        cell.grassWeight.fill(26);const auto thin=BuildFarCandidates(painted,center,settings);
        Require(first.stats.paintShare==0&&half.stats.paintShare>0&&std::abs(half.stats.accepted/full-0.5)<0.12,"a half-painted grass texture keeps about half the far roots");
        Require(thin.stats.grassMask==0&&thin.stats.accepted>0&&std::abs(thin.stats.accepted/full-0.1)<0.07,"a 10% layer keeps about a tenth of them, none cut off");
    }
    {
        auto mixed=flat;auto& cell=mixed.cells.front();cell.mix.assign(FarGrassSamples,1);
        auto table=std::make_shared<MixTable>();table->push_back(MainLookOnly());
        SpeciesMix reeds;reeds.weight[3]=1;table->push_back(reeds);
        SpeciesMix half;half.weight[0]=0.5f;half.weight[2]=0.5f;table->push_back(half);
        mixed.mixes=table;
        const auto all=BuildFarCandidates(mixed,center,settings);
        Require(all.stats.accepted==first.stats.accepted&&std::all_of(all.roots.begin(),all.roots.end(),[](const Root& r){return r.species==3;}),"ground growing one species gives every far root that species");
        cell.mix.assign(FarGrassSamples,2);mixed.patches.units=64;
        const auto split=BuildFarCandidates(mixed,center,settings);
        unsigned two=0,zero=0,agree=0;
        for(const auto& r:split.roots) {two+=r.species==2;zero+=r.species==0;agree+=r.species==PickSpecies(half,r.position.x,r.position.y,mixed.patches);}
        Require(two>0&&zero>0&&two+zero==split.roots.size()&&agree==split.roots.size(),"a half-and-half mix grows both, as PickSpecies picks them");
        Require(std::all_of(first.roots.begin(),first.roots.end(),[](const Root& r){return r.species==0;}),"without mixes every far root is the main look");
    }
    const auto moved=BuildFarCandidates(flat,{-1984,2048,0},settings);
    unsigned shared{};
    for(const auto& root:first.roots)for(const auto& shifted:moved.roots)
        if(root.seed==shifted.seed&&root.position.x==shifted.position.x&&
            root.position.y==shifted.position.y&&root.position.z==shifted.position.z) {++shared;break;}
    Require(shared>0&&shared<first.roots.size(),"far roots retain identity across moving annulus");
    auto capped=first.roots,reversed=first.roots;
    std::reverse(reversed.begin(),reversed.end());
    const auto keep=std::min<std::size_t>(10,capped.size()/2);
    Require(keep>0&&ThinFarCandidates(capped,keep,center,1).removed==first.roots.size()-keep&&
        ThinFarCandidates(reversed,keep,center,1).removed==first.roots.size()-keep&&capped.size()==keep&&reversed.size()==keep,
        "bounded far resident selection");
    for(std::size_t i=0;i<keep;++i)
        Require(capped[i].seed==reversed[i].seed&&capped[i].position.x==reversed[i].position.x&&
            capped[i].position.y==reversed[i].position.y,"far root thinning independent of source order");
    {
        std::vector<Root> ring;
        for(unsigned i=0;i<20000;++i) {
            const float angle=static_cast<float>(i)*2.39996f,distance=1000+static_cast<float>(i%1000)*9.0f;
            ring.push_back(Root{{std::cos(angle)*distance,std::sin(angle)*distance,0},static_cast<std::uint32_t>(i)*2654435761u+1u});
        }
        auto thinned=ring;const auto thinning=ThinFarCandidates(thinned,9500,{0,0,0},3000);
        Require(thinning.active&&thinning.removed==10500&&thinned.size()==9500,"weighted thinning fits the limit");
        unsigned nearTotal=0,nearKept=0,farTotal=0,farKept=0;
        for(const auto& r:ring)if(std::hypot(r.position.x,r.position.y)<=3000)++nearTotal;else if(std::hypot(r.position.x,r.position.y)>8000)++farTotal;
        for(const auto& r:thinned)if(std::hypot(r.position.x,r.position.y)<=3000)++nearKept;else if(std::hypot(r.position.x,r.position.y)>8000)++farKept;
        Require(FarKeepProbability(thinning,2000)==1.0f&&nearKept==nearTotal,"the near edge keeps full density when it fits");
        Require(farKept*2<farTotal&&FarKeepProbability(thinning,9500)<0.5f,"the outer ring thins");
        const float expected=FarKeepProbability(thinning,9500)*static_cast<float>(farTotal);
        Require(std::abs(static_cast<float>(farKept)-expected)<expected*0.35f+50,"keep probability matches what was kept");
        Require(FarKeepProbability(FarThinning{},9500)==1.0f,"nothing thinned keeps everything");
    }
    flatCell.hasWater=false;
    const auto noWater=BuildFarCandidates(flat,center,settings);
    Require(noWater.stats.accepted==first.stats.accepted&&noWater.stats.waterUnknown==0,"a cell without water is dry land and grows far roots");
    flatCell.hasWater=true;flatCell.waterHeight=150;
    const auto flooded=BuildFarCandidates(flat,center,settings);
    Require(flooded.stats.accepted==0&&flooded.stats.submerged>0,"submerged cached terrain blocks far roots");
    flatCell.waterHeight=0;
    flatCell.hasWater=true;
    for(unsigned y=0;y<FarLatticeSide;++y)for(unsigned x=0;x<FarLatticeSide;++x)
        flatCell.heights[y*FarLatticeSide+x]=100+256.0f*x;
    const auto steep=BuildFarCandidates(flat,center,settings);
    Require(steep.stats.accepted==0&&steep.stats.slope>0,"steep cached terrain blocks far roots");
    std::cout<<"Far cache: bounds, load-order identity, cell order, terrain samples and rejection: PASS\n";
}
