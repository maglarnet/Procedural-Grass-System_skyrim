// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassEnvironment.h"
#include <cmath>
#include <cstdint>
#include <d3d11.h>
namespace NMN::Grass {
struct CompositeConstants {float param[4]{},nearColor[4]{},farColor[4]{},cameraNearFar[4]{};};
inline bool FogFromComposite(const CompositeConstants& c,FogValues& out) {
    out={};
    auto finite=[](const float* v,unsigned n){for(unsigned i=0;i<n;++i)if(!std::isfinite(v[i]))return false;return true;};
    if(!finite(c.param,4)||!finite(c.nearColor,4)||!finite(c.farColor,3))return false;
    if(!(c.param[1]>1e-9f)||!(c.param[2]>0&&c.param[2]<100)||!(c.param[3]>0&&c.param[3]<=1.001f))return false;
    for(unsigned i=0;i<3;++i)if(c.nearColor[i]<0||c.farColor[i]<0||c.nearColor[i]>30||c.farColor[i]>30)return false;
    if(!(c.nearColor[3]>0&&c.nearColor[3]<=10))return false;
    out.nearDistance=c.param[0]/c.param[1];out.farDistance=out.nearDistance+1/c.param[1];
    out.power=c.param[2];out.clamp=c.param[3];
    for(unsigned i=0;i<3;++i) {out.nearColor[i]=c.nearColor[i];out.farColor[i]=c.farColor[i];}
    out.fade=c.nearColor[3];out.valid=true;
    return true;
}
struct CompositeCounts {std::uint64_t fog{},plain{},copied{},read{},rejected{},missing{},bytes{};};
void OnCompositePass(ID3D11DeviceContext* context,bool fogged,std::uint32_t frame);
bool LatestComposite(CompositeConstants& constants,std::uint32_t& frame);
CompositeCounts CompositePassCounts();
}
