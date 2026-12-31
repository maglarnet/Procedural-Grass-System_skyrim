// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassAreas.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass {
struct GroundTexture {std::string editorId,path,plugin;std::uint32_t local{};bool grassList{};};
struct MixEntry {std::string look;float weight{};};
struct GrassRule {std::string pattern;float density{};unsigned line{};std::vector<MixEntry> mix;std::string from;};
struct AreaSection {std::string title;std::vector<std::string> regions;unsigned line{};std::vector<GrassRule> rules;std::string from;};
struct BlacklistEntry {std::string pattern;unsigned line{};std::string from;};
template<class T> std::string LineOf(const T& entry) {return "line "+std::to_string(entry.line)+(entry.from.empty()?std::string{}:" of "+entry.from);}
struct FormName {std::string_view plugin;std::uint32_t local{};};
inline std::string LowerText(std::string_view text) {
    std::string out(text);for(auto& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);return out;
}
inline std::string NormalizeGamePath(std::string_view path,std::string_view folder) {
    auto out=LowerText(path);
    for(auto& c:out)if(c=='/')c='\\';
    while(!out.empty()&&out.front()=='\\')out.erase(out.begin());
    if(out.starts_with("data\\"))out.erase(0,5);
    if(out.starts_with(folder))out.erase(0,folder.size());
    return out;
}
inline std::string NormalizeTexturePath(std::string_view path) {return NormalizeGamePath(path,"textures\\");}
inline std::string NormalizeModelPath(std::string_view path) {return NormalizeGamePath(path,"meshes\\");}
inline bool Glob(std::string_view pattern,std::string_view text) {
    auto lower=[](char c){return c>='A'&&c<='Z'?static_cast<char>(c+32):c;};
    std::size_t p=0,t=0,star=std::string_view::npos,mark=0;
    while(t<text.size()) {
        if(p<pattern.size()&&(pattern[p]=='?'||lower(pattern[p])==lower(text[t]))) {++p;++t;}
        else if(p<pattern.size()&&pattern[p]=='*') {star=p++;mark=t;}
        else if(star!=std::string_view::npos) {p=star+1;t=++mark;}
        else return false;
    }
    while(p<pattern.size()&&pattern[p]=='*')++p;
    return p==pattern.size();
}
class GrassRules {
public:
    bool grassListsGrow=true;
    bool logTextures=false;
    bool logMeshTextures=false;
    bool meshesFollowGround=true;
    float meshEdgeUnits=48;
    float meshMaxSlope=45;
    bool cityMeshesOnly=true;
    bool grassUnderPlants=true;
    float patchUnits=600;
    float scatter=0.15f;
    float areaBlend=4096;
    std::vector<GrassRule> rules;
    std::vector<AreaSection> areas;
    std::vector<GrassRule> meshRules;
    static constexpr std::size_t kMaxMeshRules=254;
    std::vector<BlacklistEntry> meshBlacklist;
    std::vector<std::string> problems;
    std::vector<std::string> styleProblems;
    std::vector<std::string> meshProblems;
    bool meshSections{},groundSections{};
    GrassRules()=default;
    explicit GrassRules(std::string_view text,bool style=false) {
        if(text.starts_with("\xEF\xBB\xBF"))text.remove_prefix(3);
        enum class Section {Other,Ground,Mesh,Area,Blacklist} section=Section::Other;unsigned number=0;
        while(!text.empty()) {
            const auto end=text.find('\n');auto line=Trim(text.substr(0,end));++number;
            if(end==text.npos)text={};else text.remove_prefix(end+1);
            if(line.starts_with('#'))continue;
            line=Trim(line.substr(0,line.find(';')));
            if(line.empty())continue;
            if(line.front()=='[') {
                const auto name=LowerText(line);
                section=name=="[nmn_grassrules]"?Section::Ground:name=="[nmn_meshrules]"?Section::Mesh:name=="[nmn_meshblacklist]"?Section::Blacklist:Section::Other;
                if(name.starts_with("[nmn_area")&&ReadArea(line,number))section=Section::Area;
                meshSections|=section==Section::Mesh||section==Section::Blacklist;groundSections|=section==Section::Ground||section==Section::Area;
                continue;
            }
            if(section==Section::Other)continue;
            const bool mesh=section==Section::Mesh;
            if(section==Section::Area) {AreaLine(line,number);continue;}
            if(section==Section::Blacklist) {BlacklistLine(line,number);continue;}
            const auto equals=line.find('=');
            if(equals==line.npos) {problems.push_back("line "+std::to_string(number)+": no '=' in \""+std::string(line)+"\"");continue;}
            const auto key=Trim(line.substr(0,equals));const auto value=Trim(line.substr(equals+1));
            const auto lowerKey=key.find('|')==key.npos?LowerText(key):std::string{};
            if(style&&lowerKey.starts_with("nmn_")) {problems.push_back("line "+std::to_string(number)+": "+std::string(key)+" is a setting for the whole world; it belongs in the grass mod's rules file, and an area's style leaves it out");continue;}
            if(mesh&&lowerKey=="nmn_meshruleslog") {logMeshTextures=Flag(value,logMeshTextures,number);continue;}
            if(mesh&&lowerKey=="nmn_meshesfollowground") {meshesFollowGround=Flag(value,meshesFollowGround,number);continue;}
            if(mesh&&lowerKey=="nmn_citymeshesonly") {cityMeshesOnly=Flag(value,cityMeshesOnly,number);continue;}
            if(mesh&&lowerKey=="nmn_meshedgefalloffunits") {meshEdgeUnits=Number(value,meshEdgeUnits,0,512,number,key);continue;}
            if(mesh&&lowerKey=="nmn_meshmaxslope") {meshMaxSlope=Number(value,meshMaxSlope,0,80,number,key);continue;}
            if(mesh&&lowerKey.starts_with("nmn_")) {problems.push_back("line "+std::to_string(number)+": unknown mesh setting "+std::string(key));continue;}
            if(lowerKey=="nmn_grasslistsgrow") {grassListsGrow=Flag(value,grassListsGrow,number);continue;}
            if(lowerKey=="nmn_grassruleslog") {logTextures=Flag(value,logTextures,number);continue;}
            if(lowerKey=="nmn_mixpatchunits") {patchUnits=Number(value,patchUnits,64,8192,number,key);continue;}
            if(lowerKey=="nmn_mixscatter") {scatter=Number(value,scatter,0,1,number,key);continue;}
            if(lowerKey=="nmn_grassunderplants") {grassUnderPlants=Flag(value,grassUnderPlants,number);continue;}
            if(lowerKey=="nmn_areablendunits") {areaBlend=Number(value,areaBlend,0,65536,number,key);continue;}
            if(lowerKey.starts_with("nmn_")) {problems.push_back("line "+std::to_string(number)+": unknown setting "+std::string(key));continue;}
            GrassRule rule;
            if(!ReadRule(line,key,value,mesh,number,rule))continue;
            if(mesh&&key.find('|')!=key.npos) {problems.push_back("line "+std::to_string(number)+": a mesh rule names a texture by its path or file name, not Plugin|FormID");continue;}
            if(mesh&&meshRules.size()>=kMaxMeshRules) {problems.push_back("line "+std::to_string(number)+": more than "+std::to_string(kMaxMeshRules)+" mesh rules; this one is left out");continue;}
            (mesh?meshRules:rules).push_back(std::move(rule));
        }
    }
    void TakeMeshes(GrassRules own,const std::string& file) {
        for(const auto& problem:own.problems)meshProblems.push_back(file+", "+problem);
        if(own.groundSections)meshProblems.push_back(file+": [NMN_GrassRules] and [NMN_Area:...] belong in the grass mod's rules file; here they are left out");
        if(!own.meshSections)meshProblems.push_back(file+": there is no [NMN_MeshRules] line above its rules, so it holds none");
        meshRules=std::move(own.meshRules);meshBlacklist=std::move(own.meshBlacklist);
        for(auto& rule:meshRules)rule.from=file;
        for(auto& entry:meshBlacklist)entry.from=file;
        logMeshTextures=own.logMeshTextures;meshesFollowGround=own.meshesFollowGround;cityMeshesOnly=own.cityMeshesOnly;meshEdgeUnits=own.meshEdgeUnits;meshMaxSlope=own.meshMaxSlope;
    }
    std::string Lay(GrassRules style,const std::string& file) {
        auto same=[](const std::string& a,const std::string& b){return LowerText(a)==LowerText(b);};
        for(const auto& problem:style.problems)styleProblems.push_back(file+", "+problem);
        unsigned twice=0,areaRules=0;std::string twiceFirst;
        auto lay=[&](std::vector<GrassRule>& own,std::size_t& laid,std::vector<GrassRule>& added) {
            const auto before=laid;std::vector<GrassRule> kept;
            for(auto& rule:added) {
                rule.from=file;
                const auto first=std::find_if(own.begin(),own.begin()+static_cast<std::ptrdiff_t>(before),[&](const GrassRule& r){return same(r.pattern,rule.pattern);});
                if(first!=own.begin()+static_cast<std::ptrdiff_t>(before)) {if(!twice++)twiceFirst=rule.pattern+" ("+LineOf(*first)+")";continue;}
                kept.push_back(std::move(rule));
            }
            own.erase(std::remove_if(own.begin()+static_cast<std::ptrdiff_t>(before),own.end(),[&](const GrassRule& r){return std::any_of(kept.begin(),kept.end(),[&](const GrassRule& k){return same(r.pattern,k.pattern);});}),own.end());
            laid+=kept.size();
            own.insert(own.begin()+static_cast<std::ptrdiff_t>(before),std::make_move_iterator(kept.begin()),std::make_move_iterator(kept.end()));
            return kept.size();
        };
        const auto ground=lay(rules,laidRules_,style.rules),mesh=lay(meshRules,laidMeshRules_,style.meshRules);
        if(twice)styleProblems.push_back(file+": "+std::to_string(twice)+" of its rules name what a style laid before it names already, the first "+twiceFirst+"; the earlier style's are used");
        if(meshRules.size()>kMaxMeshRules) {
            styleProblems.push_back(file+": more than "+std::to_string(kMaxMeshRules)+" mesh rules with the rules file's own, whose last "+std::to_string(meshRules.size()-kMaxMeshRules)+" are left out");
            meshRules.resize(kMaxMeshRules);laidMeshRules_=std::min(laidMeshRules_,kMaxMeshRules);
        }
        std::string replaced;
        for(auto& section:areas) {
            if(!section.from.empty())continue;
            const auto gone=std::erase_if(section.regions,[&](const std::string& name){return std::any_of(style.areas.begin(),style.areas.end(),
                [&](const AreaSection& s){return std::any_of(s.regions.begin(),s.regions.end(),[&](const std::string& by){return Covers(by,name);});});});
            if(!gone)continue;
            replaced+=(replaced.empty()?"":", ")+std::string("[NMN_Area:")+section.title+"] ("+LineOf(section)+")";
            section.title.clear();for(const auto& name:section.regions)section.title+=(section.title.empty()?"":", ")+name;
        }
        std::erase_if(areas,[](const AreaSection& section){return section.regions.empty();});
        for(auto& section:style.areas) {
            if(areas.size()>=kMaxAreas) {styleProblems.push_back(file+", line "+std::to_string(section.line)+": more than "+std::to_string(kMaxAreas)+" area sections with the rules file's own; its rules are left out");continue;}
            section.from=file;for(auto& rule:section.rules)rule.from=file;
            areaRules+=static_cast<unsigned>(section.rules.size());areas.push_back(std::move(section));
        }
        for(auto& entry:style.meshBlacklist) {entry.from=file;meshBlacklist.push_back(std::move(entry));}
        return std::to_string(ground)+" ground rules, "+std::to_string(areaRules)+" in its area"+(mesh?", "+std::to_string(mesh)+" mesh rules":std::string{})+(replaced.empty()?std::string{}:", in place of "+replaced);
    }
    template<class Size> void OrderAreas(Size&& size) {
        struct Sized {AreaSection section;double size{};};
        std::vector<Sized> own,laid;
        for(auto& section:areas) {const double s=size(section);(section.from.empty()?own:laid).push_back({std::move(section),s});}
        std::stable_sort(laid.begin(),laid.end(),[](const Sized& a,const Sized& b){return a.size<b.size;});
        areas.clear();std::size_t at=0;
        for(auto& style:laid) {
            auto next=at;for(auto i=at;i<own.size();++i)if(own[i].size<style.size)next=i+1;
            while(at<next)areas.push_back(std::move(own[at++].section));
            areas.push_back(std::move(style.section));
        }
        while(at<own.size())areas.push_back(std::move(own[at++].section));
    }
    static bool Covers(std::string_view by,std::string_view name) {
        auto bare=[](std::string_view text){auto out=LowerText(text);if(out.starts_with("weather"))out.erase(0,7);return out;};
        return Glob(bare(by),bare(name));
    }
    static bool AreaNames(std::string_view name,std::string_view editorId) {
        if(name.empty()||editorId.empty())return false;
        return Glob(name,editorId)||Glob("weather"+std::string(name),editorId);
    }
    int DecideIn(std::size_t s,const GroundTexture& texture) const {
        if(s>=areas.size())return -1;
        const auto& list=areas[s].rules;
        for(std::size_t i=0;i<list.size();++i)if(Matches(list[i],texture))return static_cast<int>(i);
        return -1;
    }
    std::string Canonical() const {
        std::string out=std::string(grassListsGrow?"lists 1":"lists 0")+(logTextures?" log 1":" log 0")+" patches "+std::to_string(patchUnits)+" scatter "+std::to_string(scatter)+(grassUnderPlants?" under 1":" under 0")+'\n';
        auto add=[&](const GrassRule& rule,const char* prefix) {
            out+=prefix+LowerText(rule.pattern)+'='+std::to_string(rule.density);
            for(const auto& entry:rule.mix)out+=" "+LowerText(entry.look)+":"+std::to_string(entry.weight);
            out+='\n';
        };
        for(const auto& rule:rules)add(rule,"");
        out+=logMeshTextures?"meshes log 1":"meshes log 0";out+=meshesFollowGround?" follow 1":" follow 0";out+=" edge "+std::to_string(meshEdgeUnits)+(cityMeshesOnly?" city 1":" city 0")+" slope "+std::to_string(meshMaxSlope)+'\n';
        for(const auto& rule:meshRules)add(rule,"mesh ");
        for(const auto& entry:meshBlacklist)out+="skip "+LowerText(entry.pattern)+'\n';
        if(!areas.empty())out+="area blend "+std::to_string(areaBlend)+'\n';
        for(const auto& area:areas) {
            out+=area.from.empty()?"area":"style area";for(const auto& region:area.regions)out+=" "+LowerText(region);out+='\n';
            for(const auto& rule:area.rules)add(rule,"  ");
        }
        return out;
    }
    std::vector<std::string> NamedLooks() const {
        std::vector<std::string> out,seen;
        auto take=[&](const std::vector<GrassRule>& list) {
            for(const auto& rule:list)for(const auto& entry:rule.mix) {
                auto lower=LowerText(entry.look);
                if(std::find(seen.begin(),seen.end(),lower)!=seen.end())continue;
                seen.push_back(std::move(lower));out.push_back(entry.look);
            }
        };
        take(rules);take(meshRules);for(const auto& area:areas)take(area.rules);
        return out;
    }
    int DecideMesh(std::string_view path) const {
        if(path.empty())return -1;
        const auto normalized=NormalizeTexturePath(path);
        for(std::size_t i=0;i<meshRules.size();++i)if(MatchesPath(meshRules[i].pattern,normalized))return static_cast<int>(i);
        return -1;
    }
    int Decide(const GroundTexture& texture) const {
        for(std::size_t i=0;i<rules.size();++i)if(Matches(rules[i],texture))return static_cast<int>(i);
        return -1;
    }
    static bool Matches(const GrassRule& rule,const GroundTexture& texture) {
        if(rule.pattern.find('|')!=std::string::npos)return NamesForm(rule.pattern,{texture.plugin,texture.local});
        if(!texture.editorId.empty()&&Glob(rule.pattern,texture.editorId))return true;
        if(texture.path.empty())return false;
        return MatchesPath(rule.pattern,NormalizeTexturePath(texture.path));
    }
    static bool NamesForm(std::string_view pattern,const FormName& form) {
        const auto bar=pattern.find('|');if(bar==pattern.npos)return false;
        const auto local=FormIdOf(pattern.substr(bar+1));
        return local&&Glob(Trim(pattern.substr(0,bar)),form.plugin)&&(*local&0x00FFFFFF)==(form.local&0x00FFFFFF);
    }
    bool Blacklists(std::string_view model,const FormName& object,const FormName& base) const {return Blacklists(meshBlacklist,model,object,base);}
    static bool Blacklists(const std::vector<BlacklistEntry>& list,std::string_view model,const FormName& object,const FormName& base) {
        for(const auto& entry:list) {
            const std::string_view pattern=entry.pattern;
            if(pattern.find('|')!=pattern.npos) {
                if((!object.plugin.empty()&&NamesForm(pattern,object))||(!base.plugin.empty()&&NamesForm(pattern,base)))return true;
                continue;
            }
            if(model.empty())continue;
            if(Glob(NormalizeModelPath(pattern),model))return true;
            if(const auto slash=model.find_last_of('\\');slash!=model.npos&&Glob(pattern,model.substr(slash+1)))return true;
        }
        return false;
    }
    static bool MatchesPath(std::string_view pattern,std::string_view path) {
        if(Glob(NormalizeTexturePath(pattern),path))return true;
        const auto slash=path.find_last_of('\\');
        return slash!=std::string_view::npos&&Glob(pattern,path.substr(slash+1));
    }
    float Density(const GroundTexture& texture,int* decided=nullptr) const {
        for(std::size_t i=0;i<rules.size();++i)if(Matches(rules[i],texture)) {if(decided)*decided=static_cast<int>(i);return rules[i].density;}
        if(decided)*decided=-1;
        return texture.grassList&&grassListsGrow?1.0f:0.0f;
    }
private:
    std::size_t laidRules_{},laidMeshRules_{};
    bool ReadRule(std::string_view line,std::string_view key,std::string_view value,bool mesh,unsigned number,GrassRule& rule) {
        const auto colon=value.find(':');
        const std::string copy(Trim(value.substr(0,colon)));char* stop{};const double density=std::strtod(copy.c_str(),&stop);
        if(key.empty()||copy.empty()||stop!=copy.c_str()+copy.size()||!(density>=0&&density<=1)) {
            problems.push_back("line "+std::to_string(number)+": \""+std::string(line)+"\" is not "+(mesh?"<texture>":"<ground>")+" = <density from 0 to 1>");return false;
        }
        rule={std::string(key),static_cast<float>(density),number,{},{}};
        if(colon!=value.npos)ReadMix(value.substr(colon+1),rule.mix,number);
        return true;
    }
    bool ReadArea(std::string_view header,unsigned number) {
        auto fail=[&](const std::string& why){problems.push_back("line "+std::to_string(number)+": "+why+"; its rules are left out");return false;};
        const auto lower=LowerText(header);
        if(!lower.starts_with("[nmn_area:")||!lower.ends_with("]"))return fail("\""+std::string(header)+"\" is not [NMN_Area:<region>, <region>, ...]");
        AreaSection area{std::string(Trim(header.substr(10,header.size()-11))),{},number,{},{}};
        std::string_view names=area.title;
        while(true) {
            const auto comma=names.find(',');const auto name=Trim(names.substr(0,comma));
            if(!name.empty())area.regions.emplace_back(name);
            if(comma==names.npos)break;
            names.remove_prefix(comma+1);
        }
        if(area.regions.empty())return fail("[NMN_Area:] names no region");
        if(areas.size()>=kMaxAreas)return fail("more than "+std::to_string(kMaxAreas)+" area sections");
        areas.push_back(std::move(area));
        return true;
    }
    void AreaLine(std::string_view line,unsigned number) {
        const auto equals=line.find('=');
        if(equals==line.npos) {problems.push_back("line "+std::to_string(number)+": no '=' in \""+std::string(line)+"\"");return;}
        const auto key=Trim(line.substr(0,equals));const auto value=Trim(line.substr(equals+1));
        if(key.find('|')==key.npos&&LowerText(key).starts_with("nmn_")) {problems.push_back("line "+std::to_string(number)+": "+std::string(key)+" belongs in [NMN_GrassRules], not an area's section");return;}
        GrassRule rule;
        if(ReadRule(line,key,value,false,number,rule))areas.back().rules.push_back(std::move(rule));
    }
    void BlacklistLine(std::string_view line,unsigned number) {
        auto fail=[&](const std::string& why){problems.push_back("line "+std::to_string(number)+": "+why+"; it is left out");};
        if(line.find('=')!=line.npos)return fail("\""+std::string(line)+"\" in [NMN_MeshBlacklist]: a line there is a model path or Plugin.esp|FormID alone, without '='");
        if(const auto bar=line.find('|');bar!=line.npos&&(Trim(line.substr(0,bar)).empty()||!FormIdOf(line.substr(bar+1))))
            return fail("\""+std::string(line)+"\" is not Plugin.esp|FormID (the form ID in hex)");
        meshBlacklist.push_back({std::string(line),number,{}});
    }
    static std::optional<std::uint32_t> FormIdOf(std::string_view text) {
        auto id=Trim(text);
        if(id.starts_with("0x")||id.starts_with("0X"))id.remove_prefix(2);
        const std::string digits(id);char* stop{};const auto value=std::strtoul(digits.c_str(),&stop,16);
        if(digits.empty()||stop!=digits.c_str()+digits.size())return std::nullopt;
        return static_cast<std::uint32_t>(value);
    }
    static std::string_view Trim(std::string_view value) {
        const auto begin=value.find_first_not_of(" \t\r");
        return begin==value.npos?std::string_view{}:value.substr(begin,value.find_last_not_of(" \t\r")-begin+1);
    }
    bool Flag(std::string_view value,bool fallback,unsigned number) {
        if(value=="1")return true;
        if(value=="0")return false;
        problems.push_back("line "+std::to_string(number)+": expected 0 or 1, found \""+std::string(value)+"\"");
        return fallback;
    }
    float Number(std::string_view value,float fallback,float lo,float hi,unsigned number,std::string_view key) {
        const std::string copy(value);char* stop{};const double read=std::strtod(copy.c_str(),&stop);
        if(copy.empty()||stop!=copy.c_str()+copy.size()||!(read>=lo&&read<=hi)) {
            problems.push_back("line "+std::to_string(number)+": "+std::string(key)+" expects a number from "+std::to_string(static_cast<int>(lo))+" to "+std::to_string(static_cast<int>(hi))+", found \""+copy+"\"");
            return fallback;
        }
        return static_cast<float>(read);
    }
    bool ReadMix(std::string_view text,std::vector<MixEntry>& mix,unsigned number) {
        auto fail=[&](const std::string& why){problems.push_back("line "+std::to_string(number)+": "+why+"; the rule grows the main look");mix.clear();return false;};
        while(true) {
            const auto comma=text.find(',');
            const auto entry=Trim(text.substr(0,comma));
            if(entry.empty())return fail("an empty entry in the mix after ':'");
            MixEntry item{std::string(entry),1};
            if(const auto space=entry.find_last_of(" \t");space!=entry.npos) {
                const std::string tail(entry.substr(space+1));char* stop{};const double weight=std::strtod(tail.c_str(),&stop);
                if(stop==tail.c_str()+tail.size()) {
                    if(!(weight>0&&weight<=1000000))return fail("weight "+tail+" for '"+std::string(Trim(entry.substr(0,space)))+"' must be above 0");
                    item={std::string(Trim(entry.substr(0,space))),static_cast<float>(weight)};
                }
            }
            mix.push_back(std::move(item));
            if(comma==text.npos)return true;
            text.remove_prefix(comma+1);
        }
    }
};
}
