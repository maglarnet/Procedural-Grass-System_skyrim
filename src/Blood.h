// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Marks.h"
namespace NMN::Grass::Marks {
inline constexpr unsigned kBloodTexels=1024;
inline constexpr float kBloodTexel=6,kBloodSpan=kBloodTexels*kBloodTexel,kBloodSnap=768;
inline constexpr unsigned kMaxSpatters=512,kSpatterBatch=64;
inline constexpr std::uint32_t kBloodEpoch=1u<<24;
inline constexpr float kBloodDrySeconds=120,kBloodRainSeconds=75;
inline constexpr float kMinSpatter=8,kMaxSpatter=600;
struct Spatter {double x{},y{};float dx{},dy{},reach{},strength{};std::uint32_t shed{},made{},seed{},space{};};
struct SavedSpatter {std::uint32_t space,seed;double x,y;float dx,dy,reach,strength;std::uint32_t shedAge,madeAge;};
static_assert(sizeof(SavedSpatter)==48);
inline std::uint32_t BloodTicks(double seconds) {return kBloodEpoch+Ticks(seconds);}
inline std::uint32_t BloodDryTicks() {return static_cast<std::uint32_t>(kBloodDrySeconds*kTicksPerSecond);}
inline float BloodWash(float rain,float life) {return 1+std::clamp(rain,0.0f,1.0f)*std::max(life/kBloodRainSeconds-1,0.0f);}
inline float BloodLeft(const Spatter& s,std::uint32_t now,std::uint32_t life) {
    return s.strength-static_cast<float>(now>s.shed?now-s.shed:0)/static_cast<float>(std::max<std::uint32_t>(life,1));
}
inline void BloodWindowFor(double x,double y,double (&corner)[2]) {
    const double p[2]{x,y};
    for(int a=0;a<2;++a)corner[a]=std::floor((p[a]-0.5*kBloodSpan)/kBloodSnap+0.5)*kBloodSnap;
}
class BloodStore {
public:
    void Add(Spatter s,std::uint32_t wash,std::uint32_t dry) {
        s.reach=std::clamp(s.reach,kMinSpatter,kMaxSpatter);s.strength=std::clamp(s.strength,0.0f,1.0f);s.shed=wash;s.made=dry;
        if(s.strength<=0.02f||!std::isfinite(s.x)||!std::isfinite(s.y))return;
        if(spatters_.size()>=kMaxSpatters)spatters_.pop_front();
        spatters_.push_back(s);fresh_.push_back(s);
    }
    void Prune(std::uint32_t wash,std::uint32_t life) {std::erase_if(spatters_,[&](const Spatter& s){return BloodLeft(s,wash,life)<=0;});}
    std::vector<Spatter> TakeFresh(bool& rebuild) {
        if(rebuild_)rebuild=true;
        std::vector<Spatter> out=rebuild?std::vector<Spatter>(spatters_.begin(),spatters_.end()):fresh_;
        fresh_.clear();rebuild_=false;return out;
    }
    void Clear() {spatters_.clear();fresh_.clear();rebuild_=true;}
    void Age(std::uint32_t ticks,std::uint32_t wash,std::uint32_t life) {
        if(!ticks||spatters_.empty())return;
        auto back=[&](std::uint32_t& t){t=t>ticks?t-ticks:1;};
        for(auto& s:spatters_) {back(s.shed);back(s.made);}
        Prune(wash,life);fresh_.clear();rebuild_=true;
    }
    std::vector<SavedSpatter> Save(std::uint32_t wash,std::uint32_t dry,std::uint32_t life) const {
        std::vector<SavedSpatter> out;
        for(const auto& s:spatters_)if(BloodLeft(s,wash,life)>0)out.push_back({s.space,s.seed,s.x,s.y,s.dx,s.dy,s.reach,s.strength,wash>s.shed?wash-s.shed:0,dry>s.made?dry-s.made:0});
        return out;
    }
    void Restore(const std::vector<SavedSpatter>& saved,std::uint32_t wash,std::uint32_t dry) {
        Clear();
        for(const auto& s:saved) {
            if(spatters_.size()>=kMaxSpatters)break;
            if(!std::isfinite(s.x)||!std::isfinite(s.y)||!std::isfinite(s.dx)||!std::isfinite(s.dy)||!(s.reach>0)||!(s.strength>0))continue;
            Spatter b;b.x=s.x;b.y=s.y;b.dx=s.dx;b.dy=s.dy;b.reach=std::clamp(s.reach,kMinSpatter,kMaxSpatter);b.strength=std::min(s.strength,1.0f);b.seed=s.seed;b.space=s.space;
            b.shed=wash>s.shedAge?wash-s.shedAge:1;b.made=dry>s.madeAge?dry-s.madeAge:1;
            spatters_.push_back(b);
        }
    }
    const std::deque<Spatter>& All() const {return spatters_;}
private:
    std::deque<Spatter> spatters_;std::vector<Spatter> fresh_;bool rebuild_{true};
};
inline std::uint32_t BloodField(unsigned level,unsigned dry) {return level?std::min(level,15u)*8+std::min(dry,7u):0;}
}
