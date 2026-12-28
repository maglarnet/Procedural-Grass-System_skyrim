// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
inline std::vector<SourceTile> TerrainTiles(std::span<const SourceTile> cells,Vec3 center,float range,float tileSize,unsigned capacity) {
    std::vector<SourceTile> tiles;
    if(!Valid(center)||!std::isfinite(range)||range<=0||!std::isfinite(tileSize)||tileSize<128||!capacity)return tiles;
    for(auto cell:cells) {
        const double x=static_cast<double>(cell.x)*4096,y=static_cast<double>(cell.y)*4096;
        if(std::abs(x)>4000000||std::abs(y)>4000000)continue;
        const int beginX=static_cast<int>(std::floor(x/tileSize)),beginY=static_cast<int>(std::floor(y/tileSize));
        const int endX=static_cast<int>(std::ceil((x+4096)/tileSize)),endY=static_cast<int>(std::ceil((y+4096)/tileSize));
        for(int tx=beginX;tx<endX;++tx)for(int ty=beginY;ty<endY;++ty) {
            const float dx=std::max({tx*tileSize-center.x,0.0f,center.x-(tx+1)*tileSize});
            const float dy=std::max({ty*tileSize-center.y,0.0f,center.y-(ty+1)*tileSize});
            if(dx*dx+dy*dy<=(range+512)*(range+512))tiles.push_back({tx,ty});
        }
    }
    std::sort(tiles.begin(),tiles.end());tiles.erase(std::unique(tiles.begin(),tiles.end()),tiles.end());
    if(tiles.size()>capacity) {
        auto distance=[&](SourceTile t){const float x=(t.x+0.5f)*tileSize-center.x,y=(t.y+0.5f)*tileSize-center.y;return x*x+y*y;};
        std::stable_sort(tiles.begin(),tiles.end(),[&](auto a,auto b){return distance(a)<distance(b);});
        tiles.resize(capacity);std::sort(tiles.begin(),tiles.end());
    }
    return tiles;
}
}
