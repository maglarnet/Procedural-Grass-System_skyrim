// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
namespace NMN::Grass {
inline std::pair<int,int> CircleRow(int x,int y,int width,float spacing,float cx,float cy,float range,float movementMargin) {
    const double radius=static_cast<double>(range)+movementMargin+spacing*0.5656854249492381+1.0+(std::abs(cx)+std::abs(cy))*0.0000005;
    const double dy=(static_cast<double>(y)+0.5)*spacing-cy;
    if(std::abs(dy)>radius)return {0,0};
    const double extent=std::sqrt(std::max(0.0,radius*radius-dy*dy));
    const auto lo=static_cast<int>(std::ceil((cx-extent)/spacing-0.5))-x;
    const auto hi=static_cast<int>(std::floor((cx+extent)/spacing-0.5))+1-x;
    return {std::clamp(lo,0,width),std::clamp(hi,0,width)};
}
}
