// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass {
class Ini {
public:
    explicit Ini(std::string_view text,std::string_view section="[nmn_grasssystem]") {
        if(text.starts_with("\xEF\xBB\xBF"))text.remove_prefix(3);
        bool selected=false;
        while(!text.empty()) {
            const auto end=text.find('\n');auto line=Trim(text.substr(0,end));
            if(end==text.npos)text={};else text.remove_prefix(end+1);
            if(line.starts_with('#'))continue;
            line=line.substr(0,line.find(';'));line=Trim(line);
            if(line.empty())continue;
            if(line.front()=='[') {selected=Lower(line)==section;section_|=selected;continue;}
            const auto equals=line.find('=');if(!selected||equals==line.npos)continue;
            values_[Lower(Trim(line.substr(0,equals)))]=std::string(Trim(line.substr(equals+1)));
        }
    }
    bool HasSection() const {return section_;}
    bool Boolean(std::string_view key,bool fallback) const {return Number(key).value_or(fallback?1:0)!=0;}
    int Integer(std::string_view key,int fallback,int lo,int hi) const {return static_cast<int>(Clamp(key,fallback,lo,hi));}
    float Scalar(std::string_view key,float fallback,float lo,float hi) const {return static_cast<float>(Clamp(key,fallback,lo,hi));}
    std::string Text(std::string_view key) const {auto it=values_.find(Lower(key));return it==values_.end()?std::string{}:it->second;}
    template<class Keys> unsigned Overlay(const Ini& other,const Keys& keys) {
        unsigned copied=0;
        for(const auto& key:keys)if(auto it=other.values_.find(Lower(key));it!=other.values_.end()&&!it->second.empty()){values_[it->first]=it->second;++copied;}
        return copied;
    }
    template<class Keys> std::string Fingerprint(const Keys& skip) const {
        std::string result;
        for(const auto& [key,value]:values_) {
            bool skipped=false;for(const auto& s:skip)if(Lower(s)==key){skipped=true;break;}
            if(!skipped)result+=key+'='+value+'\n';
        }
        return result;
    }
    const std::vector<std::string>& Clamped() const {return clamped_;}
    void NoteClamped(std::string note) const {clamped_.push_back(std::move(note));}
private:
    static std::string_view Trim(std::string_view value) {const auto begin=value.find_first_not_of(" \t\r");return begin==value.npos?std::string_view{}:value.substr(begin,value.find_last_not_of(" \t\r")-begin+1);}
    static std::string Lower(std::string_view value) {std::string result(value);for(auto& c:result)if(c>='A'&&c<='Z')c+=('a'-'A');return result;}
    std::optional<double> Number(std::string_view key) const {
        auto it=values_.find(Lower(key));if(it==values_.end()||it->second.empty())return {};
        char* end{};const auto value=std::strtod(it->second.c_str(),&end);
        if(end!=it->second.c_str()+it->second.size()||!std::isfinite(value))return {};return value;
    }
    double Clamp(std::string_view key,double fallback,double lo,double hi) const {
        const auto value=Number(key);if(!value)return std::clamp(fallback,lo,hi);
        const double used=std::clamp(*value,lo,hi);
        if(std::abs(used-*value)>1e-6*std::max(1.0,std::abs(*value)))clamped_.push_back(std::string(key)+" = "+Format(*value)+" (used "+Format(used)+", range "+Format(lo)+".."+Format(hi)+")");
        return used;
    }
    static std::string Format(double value) {char text[32];std::snprintf(text,sizeof(text),"%g",value);return text;}
    bool section_{};std::map<std::string,std::string> values_;mutable std::vector<std::string> clamped_;
};
inline std::optional<std::string> SetIniValue(std::string_view text,std::string_view section,std::string_view key,std::string_view value) {
    auto trim=[](std::string_view v){const auto begin=v.find_first_not_of(" \t\r");return begin==v.npos?std::string_view{}:v.substr(begin,v.find_last_not_of(" \t\r")-begin+1);};
    auto lower=[](std::string_view v){std::string out(v);for(auto& c:out)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);return out;};
    const auto wanted=lower(key);
    constexpr auto none=std::string_view::npos;
    std::size_t at=text.starts_with("\xEF\xBB\xBF")?3:0,insert=none,begin=none,end=none;bool selected=false;
    while(at<text.size()) {
        const auto stop=std::min(text.find('\n',at),text.size());const auto line=text.substr(at,stop-at);const auto next=std::min(stop+1,text.size());
        const auto code=line.substr(0,line.find(';'));const auto trimmed=trim(code);
        if(!trimmed.empty()&&trimmed.front()!='#') {
            if(trimmed.front()=='[') {selected=lower(trimmed)==section;if(selected)insert=next;}
            else if(const auto equals=code.find('=');selected&&equals!=none) {
                insert=next;
                if(lower(trim(code.substr(0,equals)))==wanted) {
                    const auto old=trim(code.substr(equals+1));
                    begin=old.empty()?at+equals+1:static_cast<std::size_t>(old.data()-text.data());end=begin+old.size();
                }
            }
        }
        at=next;
    }
    if(insert==none)return {};
    std::string out(text);
    if(begin!=none) {out.replace(begin,end-begin,value);return out;}
    const std::string eol=text.find("\r\n")!=none?"\r\n":"\n";
    std::string added=std::string(key)+"="+std::string(value)+eol;
    if(insert>0&&out[insert-1]!='\n')added=eol+added;
    out.insert(insert,added);return out;
}
class IniReload {
public:
    static constexpr std::size_t kLongest=4u<<20;
    void Loaded(std::string text) {applied_=std::move(text);pending_.clear();}
    bool Observe(const std::string& text,bool now=false) {
        if(text==applied_||text.empty()||text.size()>kLongest||!Ini(text).HasSection()) {pending_.clear();return false;}
        if(!now&&text!=pending_) {pending_=text;return false;}
        Loaded(text);return true;
    }
private:
    std::string applied_,pending_;
};
}
