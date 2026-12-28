// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
namespace NMN::Grass {
struct FarHandover {float start{},end{},taperEnd{},atStart=1,atEnd=1;bool active{};};
inline constexpr float kHandoverWidestRatio=5;
inline float HandoverBlades(const Limits& limits,bool nearThinning,float distance) {
    const float end=nearThinning?limits.generatedRange:limits.farEnd;
    const float t=std::clamp((std::min(distance,limits.fourthStart)-limits.nearEnd)/std::max(end-limits.nearEnd,1.0f),0.0f,1.0f);
    return limits.nearBlades+(limits.farBlades-limits.nearBlades)*t;
}
inline float HandoverClump(const Limits& limits,float blades) {
    const float widths=std::min(limits.nearBlades/std::max(blades,1.0f),2.0f);
    return blades*widths*(limits.widthMin+limits.widthMax)*0.5f*(limits.heightMin+limits.heightMax)*0.5f;
}
inline float NearCover(const Limits& nearLimits,const NearThinning& thinning,float spacing,float distance) {
    float presence=1;
    if(thinning.Active()) {const float covered=NearCoverage(thinning.Scale(distance),thinning.band);presence=std::min(thinning.widthCap*covered,1.0f);}
    return presence*HandoverClump(nearLimits,HandoverBlades(nearLimits,thinning.Active(),distance))/(spacing*spacing);
}
inline float FarCover(const Limits& farLimits,float spacing,float keep,float widest,float distance) {
    const float presence=std::min(std::max(keep,1e-3f)*widest,1.0f);
    return presence*HandoverClump(farLimits,HandoverBlades(farLimits,false,distance))/(spacing*spacing);
}
inline FarHandover ComputeFarHandover(const Limits& nearLimits,const Limits& farLimits,const NearThinning& thinning,float nearSpacing,float farSpacing,float keepStart,float keepEnd,float widest) {
    FarHandover h;
    if(!(farLimits.fadeInRange>0)||!(nearLimits.generatedRange>0)||!(nearSpacing>0)||!(farSpacing>0))return h;
    h.start=farLimits.minDrawRange;h.end=farLimits.minDrawRange+farLimits.fadeInRange;h.taperEnd=h.end+2*farLimits.fadeInRange;
    auto ratio=[&](float d,float keep) {
        const float farCover=FarCover(farLimits,farSpacing,keep,widest,d);
        return farCover>0?std::clamp(NearCover(nearLimits,thinning,nearSpacing,d)/farCover,1.0f,kHandoverWidestRatio):1.0f;
    };
    h.atStart=ratio(h.start,keepStart);h.atEnd=ratio(h.end,keepEnd);
    h.active=h.atStart>1.001f||h.atEnd>1.001f;
    return h;
}
inline float HandoverWidth(const FarHandover& h,float distance) {
    if(!h.active)return 1;
    if(distance<=h.end)return h.atStart+(h.atEnd-h.atStart)*std::clamp((distance-h.start)/std::max(h.end-h.start,1.0f),0.0f,1.0f);
    return h.atEnd+(1-h.atEnd)*std::clamp((distance-h.end)/std::max(h.taperEnd-h.end,1.0f),0.0f,1.0f);
}
}
