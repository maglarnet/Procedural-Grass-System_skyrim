// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
inline void LandGradient(const float (&heights)[4][289],float localX,float localY,float& gx,float& gy) {
    constexpr float square=128;
    const float x=std::clamp(localX,0.0f,4096.0f)/square,y=std::clamp(localY,0.0f,4096.0f)/square;
    const int column=std::min(static_cast<int>(x),31),row=std::min(static_cast<int>(y),31);
    const int quad=(column>=16?1:0)+(row>=16?2:0),sx=column%16,sy=row%16;
    const float u=x-static_cast<float>(column),v=y-static_cast<float>(row);
    const float* h=heights[quad];
    const float h00=h[sy*17+sx],h10=h[sy*17+sx+1],h01=h[(sy+1)*17+sx],h11=h[(sy+1)*17+sx+1];
    float dzdu,dzdv;
    if(((sx+sy)&1)==0) {
        if(u>=v) {dzdu=h10-h00;dzdv=h11-h10;}
        else {dzdu=h11-h01;dzdv=h01-h00;}
    } else {
        if(u+v<=1) {dzdu=h10-h00;dzdv=h01-h00;}
        else {dzdu=h11-h01;dzdv=h11-h10;}
    }
    gx=dzdu/square;gy=dzdv/square;
}
inline float LandHeight(const float (&heights)[4][289],float localX,float localY) {
    constexpr float square=128;
    const float x=std::clamp(localX,0.0f,4096.0f)/square,y=std::clamp(localY,0.0f,4096.0f)/square;
    const int column=std::min(static_cast<int>(x),31),row=std::min(static_cast<int>(y),31);
    const int quad=(column>=16?1:0)+(row>=16?2:0),sx=column%16,sy=row%16;
    const float u=x-static_cast<float>(column),v=y-static_cast<float>(row);
    float gx,gy;LandGradient(heights,localX,localY,gx,gy);
    const bool upper=((sx+sy)&1)!=0&&u+v>1;
    const float* h=heights[quad];
    return upper?h[(sy+1)*17+sx+1]-((1-u)*gx+(1-v)*gy)*square:h[sy*17+sx]+(u*gx+v*gy)*square;
}
inline float LandNormalZ(const float (&heights)[4][289],float localX,float localY) {
    float gx,gy;LandGradient(heights,localX,localY,gx,gy);
    return 1/std::sqrt(1+gx*gx+gy*gy);
}
}
