// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
namespace NMN::Grass {
template<class Sample> float MaskEdgeFactor(float x,float y,float threshold,float width,const Sample& sample) {
    if(width<=0)return 1;
    constexpr float diagonal=0.70710678f;
    constexpr float directions[8][2]{{1,0},{-1,0},{0,1},{0,-1},{diagonal,diagonal},{diagonal,-diagonal},{-diagonal,diagonal},{-diagonal,-diagonal}};
    float nearest=width;
    for(const auto& direction:directions) {
        const auto distant=sample(x+direction[0]*width,y+direction[1]*width);
        if(!distant||*distant>=threshold)continue;
        float inside=0,outside=width;
        bool complete=true;
        for(unsigned step=0;step<4;++step) {
            const float middle=(inside+outside)*0.5f;
            const auto weight=sample(x+direction[0]*middle,y+direction[1]*middle);
            if(!weight) {complete=false;break;}
            if(*weight<threshold)outside=middle;else inside=middle;
        }
        if(complete)nearest=std::min(nearest,outside);
    }
    return std::clamp(nearest/width,0.0f,1.0f);
}
}
