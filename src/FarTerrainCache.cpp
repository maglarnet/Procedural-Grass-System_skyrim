// SPDX-License-Identifier: GPL-3.0-only
#include "FarTerrainCache.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace NMN::Grass {
namespace {
constexpr std::uint8_t magic[8]{'N','M','N','G','F','A','R','2'};
constexpr std::uint32_t version=2,spacing=128,maxCells=16384;
std::uint32_t U32(std::span<const std::uint8_t> bytes,std::size_t at) {
    return std::uint32_t(bytes[at])|(std::uint32_t(bytes[at+1])<<8)|(std::uint32_t(bytes[at+2])<<16)|(std::uint32_t(bytes[at+3])<<24);
}
float F32(std::span<const std::uint8_t> bytes,std::size_t at) {return std::bit_cast<float>(U32(bytes,at));}
unsigned Index(unsigned x,unsigned y) {return y*FarLatticeSide+x;}
unsigned GrassIndex(unsigned quadrant,unsigned x,unsigned y) {return quadrant*FarGrassQuadrantSide*FarGrassQuadrantSide+y*FarGrassQuadrantSide+x;}
}
const FarTerrainCell* FarTerrainCache::Find(std::int32_t x,std::int32_t y) const {
    auto key=std::pair{x,y};
    const auto it=std::lower_bound(cells.begin(),cells.end(),key,[](const FarTerrainCell& cell,const auto& value){return std::pair{cell.x,cell.y}<value;});
    return it!=cells.end()&&std::pair{it->x,it->y}==key?&*it:nullptr;
}
std::optional<FarTerrainSample> FarTerrainCache::Sample(float worldX,float worldY) const {
    if(!std::isfinite(worldX)||!std::isfinite(worldY)||std::abs(worldX)>=4000000||std::abs(worldY)>=4000000)return {};
    const auto cellX=static_cast<std::int32_t>(std::floor(worldX/4096));
    const auto cellY=static_cast<std::int32_t>(std::floor(worldY/4096));
    const auto* cell=Find(cellX,cellY);if(!cell)return {};
    const float x=(worldX-cellX*4096)/spacing,y=(worldY-cellY*4096)/spacing;
    const auto ix=std::clamp(static_cast<int>(std::floor(x)),0,31),iy=std::clamp(static_cast<int>(std::floor(y)),0,31);
    const float tx=std::clamp(x-ix,0.0f,1.0f),ty=std::clamp(y-iy,0.0f,1.0f);
    auto blend=[&](auto getter) {
        const float a=getter(Index(ix,iy))*(1-tx)+getter(Index(ix+1,iy))*tx;
        const float b=getter(Index(ix,iy+1))*(1-tx)+getter(Index(ix+1,iy+1))*tx;
        return a*(1-ty)+b*ty;
    };
    const auto quadrant=(ix>=16?1u:0u)+(iy>=16?2u:0u);
    const auto localX=static_cast<unsigned>(ix%16),localY=static_cast<unsigned>(iy%16);
    auto grass=[&](unsigned ox,unsigned oy){return cell->grassWeight[GrassIndex(quadrant,localX+ox,localY+oy)]/255.0f;};
    const float grassA=std::lerp(grass(0,0),grass(1,0),tx),grassB=std::lerp(grass(0,1),grass(1,1),tx);
    auto dense=[&](unsigned ox,unsigned oy){return cell->grassDensity[GrassIndex(quadrant,localX+ox,localY+oy)]/255.0f;};
    const float denseA=std::lerp(dense(0,0),dense(1,0),tx),denseB=std::lerp(dense(0,1),dense(1,1),tx);
    const std::uint8_t mix=cell->mix.empty()?0:cell->mix[GrassIndex(quadrant,localX+(tx>=0.5f?1:0),localY+(ty>=0.5f?1:0))];
    return FarTerrainSample{blend([&](unsigned i){return cell->heights[i];}),
        std::lerp(grassA,grassB,ty),cell->waterHeight,cell->hasWater,std::lerp(denseA,denseB,ty),mix};
}
bool DecodeFarTerrainCache(std::span<const std::uint8_t> bytes,std::uint32_t expectedWorldspace,
    const std::array<std::uint8_t,32>& expectedFingerprint,FarTerrainCache& output,std::string& error) {
    auto fail=[&](const char* why){error=why;return false;};
    if(bytes.size()<FarCacheHeaderBytes)return fail("NMN far cache: short header");
    if(std::memcmp(bytes.data(),magic,sizeof(magic))!=0)return fail("NMN far cache: bad magic");
    if(U32(bytes,8)!=version||U32(bytes,20)!=spacing||U32(bytes,24)!=FarCacheCellBytes||U32(bytes,28)!=0)return fail("NMN far cache: unsupported format");
    if(U32(bytes,12)!=expectedWorldspace)return fail("NMN far cache: wrong worldspace");
    const auto count=U32(bytes,16);
    if(count>maxCells||bytes.size()!=FarCacheHeaderBytes+std::size_t(count)*FarCacheCellBytes)return fail("NMN far cache: invalid cell count or size");
    if(!std::equal(expectedFingerprint.begin(),expectedFingerprint.end(),bytes.begin()+32))return fail("NMN far cache: stale load order");
    FarTerrainCache result;result.worldspace=expectedWorldspace;result.fingerprint=expectedFingerprint;result.cells.reserve(count);
    for(unsigned n=0;n<count;++n) {
        const auto at=FarCacheHeaderBytes+std::size_t(n)*FarCacheCellBytes;
        FarTerrainCell cell;
        cell.x=static_cast<std::int32_t>(U32(bytes,at));cell.y=static_cast<std::int32_t>(U32(bytes,at+4));
        cell.waterHeight=F32(bytes,at+8);const auto flags=U32(bytes,at+12);
        if(flags>1||std::abs(static_cast<std::int64_t>(cell.x))>1024||std::abs(static_cast<std::int64_t>(cell.y))>1024)return fail("NMN far cache: invalid cell metadata");
        cell.hasWater=flags==1;
        if(cell.hasWater&&(!std::isfinite(cell.waterHeight)||std::abs(cell.waterHeight)>=4000000))return fail("NMN far cache: invalid water height");
        if(!result.cells.empty()&&std::pair{result.cells.back().x,result.cells.back().y}>=std::pair{cell.x,cell.y})return fail("NMN far cache: unsorted or repeated cell");
        for(unsigned i=0;i<FarLatticeSamples;++i) {
            const float h=F32(bytes,at+16+i*4);
            if(!std::isfinite(h)||std::abs(h)>=4000000)return fail("NMN far cache: invalid land height");
            cell.heights[i]=h;
        }
        std::memcpy(cell.grassWeight.data(),bytes.data()+at+16+FarLatticeSamples*4,FarGrassSamples);
        result.cells.push_back(std::move(cell));
    }
    output=std::move(result);error.clear();return true;
}
}
