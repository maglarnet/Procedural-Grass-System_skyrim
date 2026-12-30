// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassLook.h"
#include "Seasons.h"
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass {
inline constexpr std::string_view kAreasFolder="Areas";
struct AreaChoice {std::string area,style;bool operator==(const AreaChoice&) const=default;};
struct AreaStyles {std::string area;std::vector<std::string> styles;};
inline std::vector<AreaChoice> ReadAreaChoices(std::string_view text,std::vector<std::string>& problems) {
    auto trim=[](std::string_view v){const auto begin=v.find_first_not_of(" \t\r");return begin==v.npos?std::string_view{}:v.substr(begin,v.find_last_not_of(" \t\r")-begin+1);};
    std::vector<AreaChoice> out;
    if(trim(text).empty())return out;
    while(true) {
        const auto comma=text.find(',');const auto part=trim(text.substr(0,comma));const auto colon=part.find(':');
        const auto area=trim(part.substr(0,colon)),style=colon==part.npos?std::string_view{}:trim(part.substr(colon+1));
        if(!ValidFileName(area)||!ValidFileName(style))problems.push_back("\""+std::string(part)+"\" is not <area>: <style>");
        else if(std::any_of(out.begin(),out.end(),[&](const AreaChoice& c){return SeasonText::Same(c.area,area);}))problems.push_back("\""+std::string(part)+"\" names "+std::string(area)+" again; the first style given for it is used");
        else out.push_back({std::string(area),std::string(style)});
        if(comma==text.npos)return out;
        text.remove_prefix(comma+1);
    }
}
inline std::string AreaChoicesText(const std::vector<AreaChoice>& choices) {
    std::string out;for(const auto& c:choices)out+=(out.empty()?"":", ")+c.area+": "+c.style;return out;
}
inline std::string StyleFileName(std::string_view style,Season season) {
    const auto name=kSeasonSections[static_cast<std::size_t>(season)];
    return std::string(style)+(name.empty()?std::string{}:"."+std::string(name))+".ini";
}
inline std::string StyleOf(std::string_view file) {
    for(std::size_t s=kSeasonSections.size();s-->0;) {
        const auto tail=StyleFileName({},static_cast<Season>(s));
        if(file.size()>tail.size()&&SeasonText::Same(file.substr(file.size()-tail.size()),tail))return std::string(file.substr(0,file.size()-tail.size()));
    }
    return {};
}
struct StyleFileChoice {std::string file,text;bool season{};};
template<class Read> StyleFileChoice ChooseStyleFile(std::string_view style,Season season,Read&& read) {
    if(season!=Season::None) {
        auto file=StyleFileName(style,season);auto text=read(file);
        if(!text.empty())return {std::move(file),std::move(text),true};
    }
    auto file=StyleFileName(style,Season::None);auto text=read(file);
    return {std::move(file),std::move(text),false};
}
inline std::string StyleIn(const std::vector<AreaChoice>& choices,std::string_view area) {
    for(const auto& c:choices)if(SeasonText::Same(c.area,area))return c.style;
    return {};
}
inline std::vector<AreaChoice> WithStyle(std::vector<AreaChoice> choices,std::string_view area,std::string_view style) {
    const auto it=std::find_if(choices.begin(),choices.end(),[&](const AreaChoice& c){return SeasonText::Same(c.area,area);});
    if(it==choices.end()) {if(!style.empty())choices.push_back({std::string(area),std::string(style)});}
    else if(style.empty())choices.erase(it);
    else it->style=std::string(style);
    return choices;
}
inline std::vector<std::string> EveryStyle(const std::vector<AreaStyles>& areas) {
    std::vector<std::string> out;
    for(const auto& a:areas)for(const auto& s:a.styles)if(std::none_of(out.begin(),out.end(),[&](const std::string& o){return SeasonText::Same(o,s);}))out.push_back(s);
    std::sort(out.begin(),out.end(),[](const std::string& a,const std::string& b){return std::lexicographical_compare(a.begin(),a.end(),b.begin(),b.end(),
        [](char x,char y){auto low=[](char c){return c>='A'&&c<='Z'?static_cast<char>(c+32):c;};return low(x)<low(y);});});
    return out;
}
inline std::vector<AreaChoice> ChooseEverywhere(const std::vector<AreaStyles>& areas,std::string_view style) {
    std::vector<AreaChoice> out;
    if(!style.empty())for(const auto& a:areas)for(const auto& s:a.styles)if(SeasonText::Same(s,style)) {out.push_back({a.area,s});break;}
    return out;
}
inline std::optional<std::string> ChosenEverywhere(const std::vector<AreaChoice>& choices,const std::vector<AreaStyles>& areas) {
    if(choices.empty())return std::string{};
    const auto all=ChooseEverywhere(areas,choices.front().style);
    if(all.size()!=choices.size()||std::any_of(all.begin(),all.end(),[&](const AreaChoice& c){return !SeasonText::Same(StyleIn(choices,c.area),c.style);}))return {};
    return all.front().style;
}
}
