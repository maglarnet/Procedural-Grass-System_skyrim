// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
struct GroundPoint {float height{};bool sameSurface=true,submerged=false;};
inline GroundPatch FitGroundPatch(const Root& root,float radius,const std::array<GroundPoint,5>& points,float leastUp=0.70710678f) {
    if(!Valid(root.position)||!std::isfinite(radius)||radius<=0||radius>32)return {GroundStatus::Rejected};
    for(const auto& p:points)if(!std::isfinite(p.height)||std::abs(p.height)>4000000||!p.sameSurface||p.submerged)return {GroundStatus::Rejected};
    if(std::abs(points[0].height-root.position.z)>4)return {GroundStatus::Rejected};
    const float dx=(points[1].height+points[2].height-points[3].height-points[4].height)/(4*radius);
    const float dy=(points[1].height-points[2].height+points[3].height-points[4].height)/(4*radius);
    const float length=std::sqrt(1+dx*dx+dy*dy);
    if(!std::isfinite(length)||1/length<std::max(leastUp,kLeastUp))return {GroundStatus::Rejected};
    constexpr int signs[4][2]{{1,1},{1,-1},{-1,1},{-1,-1}};
    for(unsigned i=0;i<4;++i)if(std::abs(points[i+1].height-(points[0].height+radius*(dx*signs[i][0]+dy*signs[i][1])))>1.5f)return {GroundStatus::Rejected};
    return {GroundStatus::Valid,{-dx/length,-dy/length,1/length},radius};
}
}
