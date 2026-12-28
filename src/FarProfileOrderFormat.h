// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <istream>
#include <string>

namespace NMN::Grass {
inline bool ReadFarProfileLine(std::istream& input,std::string& line) {
    if(!std::getline(input,line))return false;
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    return true;
}
}
