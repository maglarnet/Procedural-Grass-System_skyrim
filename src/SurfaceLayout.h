// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
namespace NMN::Grass {
inline constexpr unsigned kSurfaceTiles=16;
inline constexpr float kSurfaceBorder=1.0f/32.0f;
enum SurfaceTile : unsigned {kSurfaceFlat=0,kSurfaceGrass=1,kSurfaceGrain=2,kSurfaceStem=3,kSurfaceLeafNet=4,kSurfaceLeafParallel=5,kSurfacePetal=6};
inline void SurfaceUV(unsigned tile,float u,float v,float out[2]) {
    tile=std::min(tile,kSurfaceTiles-1);
    const float column=static_cast<float>(tile%4),row=static_cast<float>(tile/4),span=1-2*kSurfaceBorder;
    out[0]=(column+kSurfaceBorder+std::clamp(u,0.0f,1.0f)*span)*0.25f;
    out[1]=(row+kSurfaceBorder+std::clamp(v,0.0f,1.0f)*span)*0.25f;
}
}
