// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "AreaStyles.h"
#include <string>
#include <vector>
namespace NMN::Grass::SettingsMenu {
struct Values {
    bool grass=true,trees=false;
    float brightness=1,saturation=1,textureSaturation=1,ambient=1,specular=1,roughness=0.45f,wetRoughness=0.15f,leastWind=0.15f,blood=1;
    int season=0;
    std::string rules;
    std::string look,preset;
    std::string work,reloaded;
    std::vector<AreaChoice> areas;
    bool operator==(const Values&) const=default;
};
struct Change {const char* key{};float value{};bool save{};std::string text;};
struct Names {std::vector<std::string> looks,presets;std::vector<AreaStyles> areas;};
bool Register(std::string& why,std::string version);
void Show(const Values& values);
void Offer(Names names);
bool Seen();
std::vector<Change> Take();
}
