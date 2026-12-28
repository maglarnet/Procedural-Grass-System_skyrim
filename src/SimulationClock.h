// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
inline float AdvanceSimulation(float time,float engineFrameSeconds,bool paused) {
    if(paused||!std::isfinite(engineFrameSeconds)||engineFrameSeconds<=0)return time;
    return time+std::min(engineFrameSeconds,0.0333f);
}
}
