// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>
namespace NMN::Grass::Marks {
inline constexpr unsigned kTexels=1024;
inline constexpr float kTexel=16,kSpan=kTexels*kTexel,kSnap=2048;
inline constexpr float kTicksPerSecond=16;
inline constexpr unsigned kMaxBurns=1024,kStampBatch=256;
inline constexpr float kMinBurnRadius=24,kMaxBurnRadius=768;
inline constexpr float kEmberSeconds=6;
struct Burn {double x{},y{};float radius{},strength{};std::uint32_t start{},seed{},space{};};
struct Saved {std::uint32_t space,seed;double x,y;float radius,left;};
static_assert(sizeof(Saved)==32);
inline std::uint32_t Ticks(double seconds) {return static_cast<std::uint32_t>(std::max(seconds,0.0)*kTicksPerSecond)+1;}
inline std::uint32_t RegrowTicks(float seconds) {return std::max<std::uint32_t>(16,static_cast<std::uint32_t>(std::lround(seconds*kTicksPerSecond)));}
inline std::uint32_t BurnEnd(std::uint32_t start,float strength,std::uint32_t regrow) {return start+static_cast<std::uint32_t>(std::lround(std::clamp(strength,0.0f,1.0f)*static_cast<float>(regrow)));}
inline float BurnLeft(std::uint32_t end,std::uint32_t now,std::uint32_t regrow) {return end>now?std::min(1.0f,static_cast<float>(end-now)/static_cast<float>(regrow)):0.0f;}
inline float Char(float left) {const float t=std::clamp(left/0.5f,0.0f,1.0f);return t*t*(3-2*t);}
inline void WindowFor(double x,double y,double (&corner)[2]) {
    const double p[2]{x,y};
    for(int a=0;a<2;++a)corner[a]=std::floor((p[a]-0.5*kSpan)/kSnap+0.5)*kSnap;
}
class Store {
public:
    void Add(Burn burn,std::uint32_t now,std::uint32_t regrow) {
        burn.radius=std::clamp(burn.radius,kMinBurnRadius,kMaxBurnRadius);burn.strength=std::clamp(burn.strength,0.0f,1.0f);burn.start=now;
        if(burn.strength<=0.01f)return;
        for(std::size_t i=0;i<burns_.size();++i) {
            auto& b=burns_[i];
            const double reach=0.5*std::max(b.radius,burn.radius);
            if(b.space!=burn.space||now-b.start>static_cast<std::uint32_t>(10*kTicksPerSecond)||std::hypot(b.x-burn.x,b.y-burn.y)>reach)continue;
            const float left=BurnLeft(BurnEnd(b.start,b.strength,regrow),now,regrow);
            b.strength=std::min(1.0f,left+burn.strength);b.start=now;
            b.radius=std::max(b.radius,burn.radius);
            b.x+=0.25*(burn.x-b.x);b.y+=0.25*(burn.y-b.y);
            fresh_.push_back(b);return;
        }
        if(burns_.size()>=kMaxBurns) {
            std::size_t oldest=0;std::uint32_t soonest=~0u;
            for(std::size_t i=0;i<burns_.size();++i)if(const auto end=BurnEnd(burns_[i].start,burns_[i].strength,regrow);end<soonest) {soonest=end;oldest=i;}
            burns_.erase(burns_.begin()+static_cast<std::ptrdiff_t>(oldest));
        }
        burns_.push_back(burn);fresh_.push_back(burn);
    }
    void Prune(std::uint32_t now,std::uint32_t regrow) {std::erase_if(burns_,[&](const Burn& b){return BurnEnd(b.start,b.strength,regrow)<=now;});}
    std::vector<Burn> TakeFresh(bool& rebuild) {
        if(rebuild_)rebuild=true;
        std::vector<Burn> out=rebuild?burns_:fresh_;
        fresh_.clear();rebuild_=false;return out;
    }
    void Clear() {burns_.clear();fresh_.clear();rebuild_=true;}
    void Age(std::uint32_t ticks,std::uint32_t now,std::uint32_t regrow) {
        if(!ticks)return;
        const float gone=static_cast<float>(ticks)/static_cast<float>(regrow);
        const auto ember=static_cast<std::uint32_t>(kEmberSeconds*kTicksPerSecond);
        std::erase_if(burns_,[&](Burn& b) {
            const float left=BurnLeft(BurnEnd(b.start,b.strength,regrow),now,regrow)-gone;
            if(left<=0.01f)return true;
            b.start=now>ember?now-ember:1;
            b.strength=std::min(1.0f,left+static_cast<float>(now-b.start)/static_cast<float>(regrow));
            return false;
        });
        fresh_.clear();rebuild_=true;
    }
    std::vector<Saved> Save(std::uint32_t now,std::uint32_t regrow) const {
        std::vector<Saved> out;
        for(const auto& b:burns_) {
            const float left=BurnLeft(BurnEnd(b.start,b.strength,regrow),now,regrow);
            if(left>0.01f)out.push_back({b.space,b.seed,b.x,b.y,b.radius,left});
        }
        return out;
    }
    void Restore(const std::vector<Saved>& saved,std::uint32_t now,std::uint32_t regrow) {
        Clear();
        const auto ember=static_cast<std::uint32_t>(kEmberSeconds*kTicksPerSecond);
        for(const auto& s:saved) {
            if(burns_.size()>=kMaxBurns)break;
            if(!(s.left>0.01f)||!std::isfinite(s.left)||!std::isfinite(s.x)||!std::isfinite(s.y)||!(s.radius>0))continue;
            Burn b;b.x=s.x;b.y=s.y;b.radius=std::clamp(s.radius,kMinBurnRadius,kMaxBurnRadius);b.seed=s.seed;b.space=s.space;
            b.start=now>ember?now-ember:1;
            b.strength=std::min(1.0f,s.left+static_cast<float>(now-b.start)/static_cast<float>(regrow));
            burns_.push_back(b);
        }
        rebuild_=true;
    }
    const std::vector<Burn>& All() const {return burns_;}
    std::size_t Pending() const {return fresh_.size();}
private:
    std::vector<Burn> burns_,fresh_;bool rebuild_{true};
};
inline constexpr unsigned kCutTexels=1024;
inline constexpr float kCutTexel=4,kCutSpan=kCutTexels*kCutTexel,kCutSnap=512;
inline constexpr float kCutFullHeight=160;
inline constexpr unsigned kMaxCuts=16384,kCutBatch=256;
struct Cut {double x0{},y0{},x1{},y1{};float h0{},h1{},radius{};std::uint32_t start{},space{},run{};float vx{},vy{};};
struct SavedCut {std::uint32_t space;float radius;double x0,y0,x1,y1;float cap0,cap1;};
static_assert(sizeof(SavedCut)==48);
inline float CutRate(float regrowSeconds) {return kCutFullHeight/(std::max(regrowSeconds,1.0f)*kTicksPerSecond);}
inline std::uint32_t CutZero(std::uint32_t start,float height,float rate) {
    const double z=static_cast<double>(start)-std::max(height,0.0f)/std::max(rate,1e-9f);
    return z<1?1u:static_cast<std::uint32_t>(z);
}
inline float CapAt(std::uint32_t zero,std::uint32_t now,float rate) {return zero==0?1e9f:rate*static_cast<float>(now>zero?now-zero:0);}
inline void CutWindowFor(double x,double y,double (&corner)[2]) {
    const double p[2]{x,y};
    for(int a=0;a<2;++a)corner[a]=std::floor((p[a]-0.5*kCutSpan)/kCutSnap+0.5)*kCutSnap;
}
inline constexpr int kRunPoints=16;
inline constexpr float kRunLength=160,kRunHeight=2;
class CutRun {
public:
    void Break() {n_=0;}
    Cut Step(float fx,float fy,float fh,float tx,float ty,float th,float radius,std::uint32_t& serial,bool& merged) {
        merged=false;float worst=0;
        if(n_>=2&&n_<kRunPoints) {
            const float ax=x_[0],ay=y_[0],ah=h_[0],dx=tx-ax,dy=ty-ay,len2=dx*dx+dy*dy;
            if(len2<=kRunLength*kRunLength) {
                const float tolerance=std::min(2.5f,0.4f*radius);
                merged=true;
                for(int k=1;k<n_&&merged;++k) {
                    const float t=len2>1e-6f?std::clamp(((x_[k]-ax)*dx+(y_[k]-ay)*dy)/len2,0.0f,1.0f):0.0f;
                    const float off=std::hypot(x_[k]-(ax+dx*t),y_[k]-(ay+dy*t));
                    merged=off<=tolerance&&std::abs(h_[k]-(ah+(th-ah)*t))<=kRunHeight;
                    worst=std::max(worst,off);
                }
            }
        }
        if(!merged) {
            id_=++serial;if(!id_)id_=++serial;
            x_[0]=fx;y_[0]=fy;h_[0]=fh;n_=1;worst=0;
        }
        x_[n_]=tx;y_[n_]=ty;h_[n_]=th;++n_;
        Cut cut;cut.x0=x_[0];cut.y0=y_[0];cut.x1=tx;cut.y1=ty;cut.h0=std::max(h_[0],0.0f);cut.h1=std::max(th,0.0f);cut.radius=radius+worst;cut.run=id_;
        return cut;
    }
private:
    std::uint32_t id_{};int n_{};float x_[kRunPoints]{},y_[kRunPoints]{},h_[kRunPoints]{};
};
class CutStore {
public:
    static constexpr std::size_t kRunSearch=256;
    void Add(Cut cut,std::uint32_t now) {
        cut.radius=std::clamp(cut.radius,2.0f,64.0f);
        if(cut.run) {
            const std::size_t back=std::min(cuts_.size(),kRunSearch);
            for(std::size_t i=0;i<back;++i) {
                auto& held=cuts_[cuts_.size()-1-i];
                if(held.run!=cut.run||held.space!=cut.space)continue;
                cut.start=held.start;held=cut;fresh_.push_back(cut);++extended_;return;
            }
        }
        cut.start=now;
        if(cuts_.size()>=kMaxCuts)cuts_.pop_front();
        cuts_.push_back(cut);fresh_.push_back(cut);
    }
    std::uint64_t Extended() const {return extended_;}
    void Prune(std::uint32_t now,float rate) {
        std::erase_if(cuts_,[&](const Cut& c){return std::min(c.h0,c.h1)+rate*static_cast<float>(now-c.start)>=kCutFullHeight;});
    }
    std::vector<Cut> TakeFresh(bool& rebuild) {
        if(rebuild_)rebuild=true;
        std::vector<Cut> out=rebuild?std::vector<Cut>(cuts_.begin(),cuts_.end()):fresh_;
        fresh_.clear();rebuild_=false;return out;
    }
    void Clear() {cuts_.clear();fresh_.clear();rebuild_=true;}
    void Age(std::uint32_t ticks,std::uint32_t now,float rate) {
        if(!ticks)return;
        const float grown=rate*static_cast<float>(ticks);
        for(auto& c:cuts_) {c.h0+=grown;c.h1+=grown;}
        Prune(now,rate);fresh_.clear();rebuild_=true;
    }
    std::vector<SavedCut> Save(std::uint32_t now,float rate) const {
        std::vector<SavedCut> out;
        for(const auto& c:cuts_) {
            const float grown=rate*static_cast<float>(now-c.start);
            if(std::min(c.h0,c.h1)+grown<kCutFullHeight)out.push_back({c.space,c.radius,c.x0,c.y0,c.x1,c.y1,c.h0+grown,c.h1+grown});
        }
        return out;
    }
    void Restore(const std::vector<SavedCut>& saved,std::uint32_t now) {
        Clear();
        for(const auto& s:saved) {
            if(cuts_.size()>=kMaxCuts)break;
            if(!std::isfinite(s.x0)||!std::isfinite(s.y0)||!std::isfinite(s.x1)||!std::isfinite(s.y1)||!std::isfinite(s.cap0)||!std::isfinite(s.cap1)||!(s.radius>0))continue;
            Cut c;c.x0=s.x0;c.y0=s.y0;c.x1=s.x1;c.y1=s.y1;c.h0=std::max(s.cap0,0.0f);c.h1=std::max(s.cap1,0.0f);c.radius=std::clamp(s.radius,2.0f,64.0f);c.start=now;c.space=s.space;
            cuts_.push_back(c);
        }
        rebuild_=true;
    }
    const std::deque<Cut>& All() const {return cuts_;}
private:
    std::deque<Cut> cuts_;std::vector<Cut> fresh_;bool rebuild_{true};std::uint64_t extended_{};
};
inline constexpr float kCutEdgeStep=512;
inline std::uint32_t PackTint(float patchX,float patchY,float burn,float ember,bool marked) {
    auto byte=[](float v,float scale){return static_cast<std::uint32_t>(std::lround(std::clamp(v,0.0f,1.0f)*scale));};
    const auto left=byte(burn,255);
    return byte(patchX*0.5f+0.5f,255)|(byte(patchY*0.5f+0.5f,255)<<8)|(left<<16)|(left?byte(ember,127)<<24:0u)|(marked?0x80000000u:0u);
}
struct Tint {float patchX,patchY,burn,ember;bool marked;float blood{},dried{};};
inline Tint UnpackTint(std::uint32_t t) {
    const std::uint32_t burn=(t>>16)&255u,field=(t>>24)&127u;
    Tint out{static_cast<float>(t&255u)/127.5f-1,static_cast<float>((t>>8)&255u)/127.5f-1,static_cast<float>(burn)/255.0f,burn?static_cast<float>(field)/127.0f:0.0f,(t>>31)!=0};
    if(!burn&&field>=8) {out.blood=static_cast<float>(field/8)/15.0f;out.dried=static_cast<float>(field%8)/7.0f;}
    return out;
}
}
