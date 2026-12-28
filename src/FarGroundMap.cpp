// SPDX-License-Identifier: GPL-3.0-only
#include "FarGroundMap.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
std::uint32_t GroundMap::Pack(float height,float weight) {
    const auto h=static_cast<std::uint32_t>(std::lround(std::clamp((height+kHeightRange)/(2*kHeightRange),0.0f,1.0f)*65535.0f));
    const auto w=static_cast<std::uint32_t>(std::lround(std::clamp(weight,0.0f,1.0f)*65535.0f));
    return h|(w<<16);
}
float GroundMap::Height(std::uint32_t texel) {return static_cast<float>(texel&0xFFFF)/65535.0f*2*kHeightRange-kHeightRange;}
float GroundMap::Weight(std::uint32_t texel) {return static_cast<float>(texel>>16)/65535.0f;}
GroundMap BuildGroundMap(const FarSource& source,int originX,int originY) {
    GroundMap map;map.originX=originX;map.originY=originY;
    map.texels.assign(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize,GroundMap::Pack(0,0));
    constexpr float cell=4096;
    const float half=GroundMap::kCells*cell*0.5f;
    const float centerX=static_cast<float>(originX)*cell+half,centerY=static_cast<float>(originY)*cell+half;
    const auto region=source.Region(centerX,centerY,half*1.4143f);
    if(std::any_of(region.cells.begin(),region.cells.end(),[](const FarTerrainCell& c){return !c.mix.empty();}))
        map.mixes.assign(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize,0);
    for(const auto& c:region.cells) {
        const int cx=c.x-originX,cy=c.y-originY;
        if(cx<0||cy<0||cx>=static_cast<int>(GroundMap::kCells)||cy>=static_cast<int>(GroundMap::kCells))continue;
        ++map.cells;
        const bool grass=std::any_of(c.grassWeight.begin(),c.grassWeight.end(),[](std::uint8_t w){return w!=0;});
        if(grass)++map.grassCells;
        for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x) {
            const float height=c.heights[y*FarLatticeSide+x];
            float weight=0;
            if(grass) {
                const unsigned quadrant=(x>=16?1u:0u)+(y>=16?2u:0u),lx=x%16,ly=y%16;
                const unsigned at=quadrant*FarGrassQuadrantSide*FarGrassQuadrantSide+ly*FarGrassQuadrantSide+lx;
                weight=c.grassWeight[at]/255.0f*std::sqrt(c.grassDensity[at]/255.0f);
            }
            if(c.hasWater&&c.waterHeight>height-2)weight=0;
            const auto texel=static_cast<std::size_t>(cy*32+static_cast<int>(y))*GroundMap::kSize+static_cast<std::size_t>(cx*32+static_cast<int>(x));
            map.texels[texel]=GroundMap::Pack(height,weight);
            if(!c.mix.empty()) {
                const unsigned quadrant=(x>=16?1u:0u)+(y>=16?2u:0u);
                map.mixes[texel]=c.mix[quadrant*FarGrassQuadrantSide*FarGrassQuadrantSide+(y%16)*FarGrassQuadrantSide+x%16];
            }
        }
    }
    return map;
}
}
