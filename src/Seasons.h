// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass {
enum class Season : std::uint8_t {None=0,Winter=1,Spring=2,Summer=3,Autumn=4};
inline constexpr std::array<std::string_view,5> kSeasonNames{"none","winter","spring","summer","autumn"};
inline constexpr std::array<std::string_view,5> kSeasonSections{"","Winter","Spring","Summer","Autumn"};
inline constexpr std::array<std::string_view,5> kSeasonSuffixes{"","_WIN","_SPR","_SUM","_AUT"};
inline constexpr std::array<std::string_view,12> kSeasonMonths{"Morning Star","Sun's Dawn","First Seed","Rain's Hand","Second Seed","Mid Year",
    "Sun's Height","Last Seed","Hearthfire","Frost Fall","Sun's Dusk","Evening Star"};
struct SeasonSection {bool trees=true;std::vector<std::string> worldspaces;};
struct SeasonSettings {
    bool read{};int type=5;
    std::array<Season,12> months{Season::Winter,Season::Winter,Season::Spring,Season::Spring,Season::Spring,Season::Summer,
        Season::Summer,Season::Summer,Season::Autumn,Season::Autumn,Season::Autumn,Season::Winter};
    std::array<SeasonSection,5> sections{};
    bool ignoreAutoWinter{},skipAutoTrees{},skipAutoLand{};
    unsigned badLines{};
};
namespace SeasonText {
inline std::string_view Trim(std::string_view s) {
    while(!s.empty()&&std::isspace(static_cast<unsigned char>(s.front())))s.remove_prefix(1);
    while(!s.empty()&&std::isspace(static_cast<unsigned char>(s.back())))s.remove_suffix(1);
    return s;
}
inline std::string Lower(std::string_view s) {std::string out(s);for(auto& c:out)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return out;}
inline bool Same(std::string_view a,std::string_view b) {
    return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){return std::tolower(static_cast<unsigned char>(x))==std::tolower(static_cast<unsigned char>(y));});
}
inline bool Boolean(std::string_view v,bool fallback) {
    if(Same(v,"true")||v=="1")return true;
    if(Same(v,"false")||v=="0")return false;
    return fallback;
}
inline bool Integer(std::string_view v,int& out) {
    const auto r=std::from_chars(v.data(),v.data()+v.size(),out);return r.ec==std::errc{}&&r.ptr==v.data()+v.size();
}
template<class F> void Lines(std::string_view text,F&& line) {
    if(text.substr(0,3)=="\xEF\xBB\xBF")text.remove_prefix(3);
    while(!text.empty()) {
        const auto end=text.find('\n');
        auto one=text.substr(0,end);if(!one.empty()&&one.back()=='\r')one.remove_suffix(1);
        line(one);
        if(end==std::string_view::npos)break;
        text.remove_prefix(end+1);
    }
}
}
inline SeasonSettings ParseSeasonSettings(std::string_view text) {
    using namespace SeasonText;
    SeasonSettings s;s.read=true;
    int section=-1;
    Lines(text,[&](std::string_view raw) {
        const auto line=Trim(raw);
        if(line.empty()||line.front()==';'||line.front()=='#')return;
        if(line.front()=='[') {
            const auto close=line.find(']');
            if(close==std::string_view::npos) {++s.badLines;return;}
            const auto name=Trim(line.substr(1,close-1));
            section=-1;
            if(Same(name,"Settings"))section=0;
            for(int i=1;i<5;++i)if(Same(name,kSeasonSections[i]))section=i;
            return;
        }
        const auto equals=line.find('=');
        if(equals==std::string_view::npos) {++s.badLines;return;}
        const auto key=Trim(line.substr(0,equals)),value=Trim(line.substr(equals+1));
        if(section==0) {
            int number=0;
            if(Same(key,"Season Type")) {if(Integer(value,number))s.type=number;else ++s.badLines;return;}
            for(std::size_t m=0;m<kSeasonMonths.size();++m)if(Same(key,kSeasonMonths[m])) {
                if(Integer(value,number)&&number>=0&&number<=4)s.months[m]=static_cast<Season>(number);else ++s.badLines;
                return;
            }
        } else if(section>0) {
            auto& here=s.sections[static_cast<std::size_t>(section)];
            if(Same(key,"Trees"))here.trees=Boolean(value,here.trees);
            else if(Same(key,"Worldspaces")) {
                here.worldspaces.clear();
                std::string_view rest=value;
                while(!rest.empty()) {
                    const auto bar=rest.find('|');
                    const auto one=Trim(rest.substr(0,bar));
                    if(!one.empty())here.worldspaces.push_back(Lower(one));
                    if(bar==std::string_view::npos)break;
                    rest.remove_prefix(bar+1);
                }
            } else if(section==1&&Same(key,"Ignore auto generated WIN formswap"))s.ignoreAutoWinter=Boolean(value,s.ignoreAutoWinter);
            else if(section==1&&Same(key,"Skip Tree"))s.skipAutoTrees=Boolean(value,s.skipAutoTrees);
            else if(section==1&&Same(key,"Skip Land Textures"))s.skipAutoLand=Boolean(value,s.skipAutoLand);
        }
    });
    return s;
}
inline Season SeasonOf(std::uint32_t number) {return number>=1&&number<=4?static_cast<Season>(number):Season::None;}
inline Season SeasonFor(const SeasonSettings& s,unsigned month) {
    if(!s.read)return Season::None;
    if(s.type>=1&&s.type<=4)return static_cast<Season>(s.type);
    if(s.type==5)return s.months[month%12];
    return Season::None;
}
inline constexpr int kSeasonAlways=5;
inline Season RulesSeasonFor(int setting,bool seasonsLoaded,Season theirs,const SeasonSettings& s,unsigned month) {
    if(setting>=1&&setting<=4)return static_cast<Season>(setting);
    if(setting!=0)return Season::None;
    return seasonsLoaded?theirs:s.months[month%12];
}
inline constexpr std::string_view kPresetTail="_GrassRules",kGroundRules="GrassRules",kMeshRules="MeshRules";
inline std::string RulesFileName(std::string_view preset,Season season,std::string_view kind=kGroundRules) {
    const auto name=kSeasonSections[static_cast<std::size_t>(season)];
    std::string file=(preset.empty()?std::string{}:std::string(preset)+"_")+std::string(kind);
    if(!name.empty())file+="."+std::string(name);
    return file+".ini";
}
inline std::string RulesPresetOf(std::string_view file) {
    for(std::size_t s=0;s<kSeasonSections.size();++s) {
        std::string tail(kPresetTail);if(!kSeasonSections[s].empty())tail+="."+std::string(kSeasonSections[s]);tail+=".ini";
        if(file.size()>tail.size()&&SeasonText::Same(file.substr(file.size()-tail.size()),tail))return std::string(file.substr(0,file.size()-tail.size()));
    }
    return {};
}
struct RulesChoice {std::string file,text;bool preset{},season{};};
template<class Read> RulesChoice ChooseRules(std::string_view preset,Season season,Read&& read,std::string_view kind=kGroundRules) {
    for(const bool named:{true,false})for(const bool seasonal:{true,false}) {
        if((named&&preset.empty())||(seasonal&&season==Season::None))continue;
        auto file=RulesFileName(named?preset:std::string_view{},seasonal?season:Season::None,kind);auto text=read(file);
        if(!text.empty())return {std::move(file),std::move(text),named,seasonal};
    }
    return {RulesFileName({},Season::None,kind),{},false,false};
}
inline bool SeasonSwapsTrees(const SeasonSettings& s,Season season,std::string_view worldspace) {
    if(season==Season::None)return false;
    const auto& section=s.sections[static_cast<std::size_t>(season)];
    if(!section.trees)return false;
    if(section.worldspaces.empty())return true;
    const auto id=SeasonText::Lower(worldspace);
    return std::find(section.worldspaces.begin(),section.worldspaces.end(),id)!=section.worldspaces.end();
}
inline bool IsSeasonFile(std::string_view name,Season season) {
    if(season==Season::None||SeasonText::Same(name,"MainFormSwap_WIN.ini"))return false;
    const std::string tail=std::string(kSeasonSuffixes[static_cast<std::size_t>(season)])+".ini";
    return name.size()>tail.size()&&SeasonText::Same(name.substr(name.size()-tail.size()),tail);
}
struct SeasonSwap {std::string from,to;};
inline std::vector<SeasonSwap> ParseSeasonSwaps(std::string_view text,std::string_view section,unsigned& bad) {
    using namespace SeasonText;
    std::vector<SeasonSwap> out;bool inside=false;
    Lines(text,[&](std::string_view raw) {
        const auto line=Trim(raw);
        if(line.empty()||line.front()==';'||line.front()=='#')return;
        if(line.front()=='[') {const auto close=line.find(']');inside=close!=std::string_view::npos&&Same(Trim(line.substr(1,close-1)),section);return;}
        if(!inside)return;
        const auto bar=line.find('|');
        if(bar==std::string_view::npos) {++bad;return;}
        const auto from=Trim(line.substr(0,bar));
        auto rest=line.substr(bar+1);
        const auto to=Trim(rest.substr(0,rest.find('|')));
        if(from.empty()||to.empty()) {++bad;return;}
        out.push_back({std::string(from),std::string(to)});
    });
    return out;
}
inline bool SplitFormId(std::string_view text,std::uint32_t& id,std::string& plugin) {
    const auto tilde=text.find('~');
    if(tilde==std::string_view::npos)return false;
    auto number=SeasonText::Trim(text.substr(0,tilde));plugin=std::string(SeasonText::Trim(text.substr(tilde+1)));
    if(number.size()>2&&number[0]=='0'&&(number[1]=='x'||number[1]=='X'))number.remove_prefix(2);
    const auto r=std::from_chars(number.data(),number.data()+number.size(),id,16);
    return r.ec==std::errc{}&&r.ptr==number.data()+number.size()&&!number.empty()&&!plugin.empty();
}
}
