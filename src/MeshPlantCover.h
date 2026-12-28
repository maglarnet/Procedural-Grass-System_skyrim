// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace NMN::Grass {
inline float GrassCover(unsigned density,float positionRange,float grid) {
    const float step=std::max(positionRange,grid);
    const float ratio=grid/std::max(step,1e-3f);
    return std::min(1.0f,density/100.0f)*ratio*ratio;
}
inline std::size_t GrassListLimit(int maxTypes) {
    constexpr std::size_t kSlots=16;
    return maxTypes<0?kSlots:std::min(kSlots,static_cast<std::size_t>(maxTypes)+1);
}
inline float AutoMeshPlantSpacing(float densestCover,float density,float grid) {
    const float plants=densestCover*density;
    if(!(plants>0))return grid;
    return std::clamp(grid/std::sqrt(plants),8.0f,4*grid);
}
}
