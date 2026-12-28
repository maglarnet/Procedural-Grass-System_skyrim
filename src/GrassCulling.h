// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
using ClipPlanes=std::array<std::array<float,4>,6>;
inline ClipPlanes BuildClipPlanes(const float* viewMatrix,const float* projection) {
    float matrix[16]{};
    for(unsigned row=0;row<4;++row)for(unsigned column=0;column<4;++column)
        for(unsigned k=0;k<4;++k)matrix[row*4+column]+=viewMatrix[row*4+k]*projection[k*4+column];
    ClipPlanes planes{};
    for(unsigned row=0;row<4;++row) {
        planes[0][row]=matrix[row*4+3]+matrix[row*4];planes[1][row]=matrix[row*4+3]-matrix[row*4];
        planes[2][row]=matrix[row*4+3]+matrix[row*4+1];planes[3][row]=matrix[row*4+3]-matrix[row*4+1];
        planes[4][row]=matrix[row*4+2];planes[5][row]=matrix[row*4+3]-matrix[row*4+2];
    }
    return planes;
}
inline ClipPlanes BuildClipPlanes(const View& view) {return BuildClipPlanes(view.view.data(),view.projection.data());}
inline bool ClumpVisible(const Root& root,const Limits& limits,const View& view,const ClipPlanes& planes) {
    if(!view.cull||!limits.clumpCulling)return true;
    const float tuft=1+limits.tuftHeight,height=limits.heightMax*tuft;
    const float horizontal=height*1.75f+limits.widthMax*tuft*45+32;
    const Vec3 center{root.position.x-view.adjust.x,root.position.y-view.adjust.y,root.position.z-view.adjust.z+height*2+2};
    const Vec3 extent{horizontal,horizontal,height*2.5f+38};
    for(const auto& p:planes) {
        const float distance=p[0]*center.x+p[1]*center.y+p[2]*center.z+p[3];
        const float radius=std::abs(p[0])*extent.x+std::abs(p[1])*extent.y+std::abs(p[2])*extent.z;
        if(distance < -radius-0.0001f*(1+radius))return false;
    }
    return true;
}
}
