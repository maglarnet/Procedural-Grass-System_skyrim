// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
namespace NMN::Grass {
inline constexpr double kSoakHours=0.25;
class Wetness {
public:
    float Update(float rain,double hours,float most,float dryHours) {
        const double target=static_cast<double>(std::clamp(rain,0.0f,1.0f))*std::clamp(most,0.0f,1.0f);
        if(at_<0||hours<at_) {wet_=target;at_=hours;return static_cast<float>(wet_);}
        const double step=hours-at_;at_=hours;
        if(target>wet_)wet_=std::min(target,wet_+step/kSoakHours);
        else wet_=std::max(target,wet_-step/std::max(static_cast<double>(dryHours),1e-3));
        return static_cast<float>(wet_);
    }
    void Reset() {at_=-1;}
    float Now() const {return static_cast<float>(wet_);}
private:
    double wet_=0,at_=-1;
};
}
