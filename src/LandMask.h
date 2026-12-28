// SPDX-License-Identifier: GPL-3.0-only
// Landscape layer/grid interpretation adapted from NMN_Particles (NMN, 2026).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace NMN::Grass {
struct LandMaskPoint {int quadrant{},x{},y{};float u{},v{};};
inline LandMaskPoint LocateLandMask(float localX,float localY) {
    const float x=std::clamp(localX,0.0f,4096.0f)/128,y=std::clamp(localY,0.0f,4096.0f)/128;
    const int column=std::min(static_cast<int>(x),31),row=std::min(static_cast<int>(y),31);
    return {(column>=16?1:0)+(row>=16?2:0),column%16,row%16,x-column,y-row};
}
inline float BlendGrassLayer(float covered,bool growsGrass,std::int8_t storedOpacity) {
    const float opacity=static_cast<std::uint8_t>(storedOpacity)/255.0f;
    return covered*(1-opacity)+(growsGrass?opacity:0);
}
inline float BlendGrassValue(float blended,float value,std::int8_t storedOpacity) {
    const float opacity=static_cast<std::uint8_t>(storedOpacity)/255.0f;
    return blended*(1-opacity)+value*opacity;
}
template<class VertexSampler> float InterpolateGrassMask(LandMaskPoint p,const VertexSampler& sample) {
    const float a=sample(p.quadrant,p.y*17+p.x),b=sample(p.quadrant,p.y*17+p.x+1);
    const float c=sample(p.quadrant,(p.y+1)*17+p.x),d=sample(p.quadrant,(p.y+1)*17+p.x+1);
    return std::clamp(std::lerp(std::lerp(a,b,p.u),std::lerp(c,d,p.u),p.v),0.0f,1.0f);
}
}
