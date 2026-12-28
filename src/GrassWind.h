// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace NMN::Grass {
struct WindConstants {
    float calmSpeed=12,stormSpeed=260;
    float calmGust=0.25f,stormGust=0.75f;
    float response=4;
    float gustFrequency=0.12f,gustScale=2500;
    float turbulence=18,turbulenceScale=600,turbulenceFrequency=0.08f,turbulencePerSpeed=0.2f;
    float frontLength=520,frontWidth=3200,frontAmplitude=1.0f,frontTurn=12,frontFade=3,frontSettle=2;
    float least=0;
    float burstAmplitude=1,burstRate=0.6f,burstSpeed=400,burstPerAir=3,burstSpacing=1800,burstWidth=2200;
    float moods=0,wander=0;
    float honami=0,honamiSpacing=320,honamiPerAir=1.6f,honamiLeast=100,honamiPatch=1600,honamiChurn=0.12f,honamiFrom=20,honamiRamp=60;
    float storm=0;
    float buffet=1,buffetScale=700,buffetPerAir=1.3f,buffetLeast=60,buffetChurn=0.7f;
};
enum WindMood:int {kWindLull,kWindBreeze,kWindGusty,kWindSquall,kWindMoods};
struct WindMoodShape {const char* name;float speed,gust,fronts,bursts,rate,honami,veer,shortest,longest,onset;};
inline constexpr WindMoodShape kWindMoodShapes[kWindMoods]{
    {"lull",0.45f,0.4f,0.2f,0.0f,0.0f,0.3f,0,12,45,4},
    {"breeze",0.95f,0.8f,0.75f,0.6f,0.7f,1.0f,0,25,80,4},
    {"gusty",1.15f,1.3f,1.4f,1.3f,1.5f,1.0f,5,20,60,3},
    {"squall",1.6f,1.5f,1.8f,1.6f,1.8f,0.6f,20,8,22,1.2f},
};
inline float WindMoodWeight(int mood,float s) {
    switch(mood) {case kWindLull:return 0.05f+0.4f*(1-s)*(1-s);case kWindBreeze:return 0.35f*(1-0.6f*s);case kWindGusty:return 0.15f+0.5f*s;default:return 0.02f+0.3f*s*s;}
}
inline float WindStormSpell(float storm) {return 1-0.6f*std::clamp(storm,0.0f,1.0f);}
inline constexpr float kBuffetPeak=0.9f;
inline float WindMoodMeanSeconds(int mood) {const auto& m=kWindMoodShapes[mood];return m.shortest+(m.longest-m.shortest)/3;}
inline constexpr float kHonamiCrest=0.6f;
struct WindState {
    float a[4]{},b[4]{};float gust{};float speed01{};float towardsX{},towardsY{1};float fronts[4]{0,1,0,1};float frontMix{},frontAmplitude{};float frontPresence{1};bool frontTurning{};float bursts[4]{};
    float burstRate{};float honami[4]{};int mood{kWindBreeze};float moodSeconds{},moodLeft{};float factors[6]{1,1,1,1,1,1};float wander{},veer{};float sky01{};
    float storm{},moodWind{},swing{};float buffet[4]{};
};
class GrassWind {
public:
    void Reset() {initialised_=false;driftX_=driftY_=0;burstX_=burstY_=0;honamiX_=honamiY_=0;buffetX_=buffetY_=0;frontsReady_=false;}
    void Seed(std::uint32_t seed) {random_=seed?seed:0x9E3779B9u;}
    void Update(float dt,double time,bool valid,float speed01,float fromRadians,const WindConstants& c,float rain=0) {
        float s=0,targetDir=dir_;
        if(valid&&std::isfinite(speed01)&&std::isfinite(fromRadians)) {
            s=std::clamp(speed01,0.0f,1.0f);
            targetDir=Wrap(fromRadians*57.2957795f+180.0f);
        }
        s=std::max(s,std::isfinite(c.least)?std::clamp(c.least,0.0f,1.0f):0.0f);
        const float targetSpeed=c.calmSpeed+(c.stormSpeed-c.calmSpeed)*s,targetGust=c.calmGust+(c.stormGust-c.calmGust)*s;
        const bool stepping=dt>0&&std::isfinite(dt);
        if(!initialised_) {initialised_=true;dir_=targetDir;speed_=targetSpeed;gust_=targetGust;mood_=kWindBreeze;moodSeconds_=moodLeft_=Spell(kWindBreeze);moodsSnapped_=false;}
        else if(stepping) {
            const float k=c.response>0?1-std::exp(-dt/c.response):1.0f;
            dir_=Wrap(dir_+Delta(dir_,targetDir)*k);speed_+=(targetSpeed-speed_)*k;gust_+=(targetGust-gust_)*k;
        }
        const float range=std::max(c.stormSpeed-c.calmSpeed,1.0f);
        const float sky01=std::clamp((speed_-c.calmSpeed)/range,0.0f,1.0f);
        const float stormStrength=std::isfinite(c.storm)?std::max(c.storm,0.0f):0.0f;
        const float wet=std::isfinite(rain)?std::clamp(rain,0.0f,1.0f):0.0f;
        const float storm=std::clamp(std::max(std::clamp((sky01-0.15f)/0.5f,0.0f,1.0f),0.6f*wet)*stormStrength,0.0f,1.0f);
        const float moodWind=std::max(sky01,storm);
        const float moods=std::isfinite(c.moods)?std::max(c.moods,0.0f):0.0f;
        if(moods>0&&stepping) {
            moodLeft_-=dt;
            if(moodLeft_<=0) {mood_=NextMood(moodWind);moodSeconds_=Spell(mood_)*WindStormSpell(storm);moodLeft_=moodSeconds_;}
        }
        float target[6],targetVeer=0;MoodFactors(moods>0?mood_:kWindBreeze,moodWind,moods,target,targetVeer);
        if(!moodsSnapped_) {moodsSnapped_=true;std::copy_n(target,6,factors_);veer_=targetVeer;}
        else if(stepping) {
            const float k=1-std::exp(-dt/std::max(kWindMoodShapes[moods>0?mood_:kWindBreeze].onset,0.05f));
            for(int i=0;i<6;++i)factors_[i]+=(target[i]-factors_[i])*k;
            veer_+=(targetVeer-veer_)*k;
        }
        const float wanderDegrees=std::isfinite(c.wander)?std::max(c.wander,0.0f):0.0f;
        const float w=std::clamp(1.6f*(0.7f*Noise1(time/70.0,0x51EDu)+0.3f*Noise1(time/23.0,0xA11Cu)),-1.0f,1.0f);
        const float wander=wanderDegrees*(1.4f-0.8f*sky01)*w;
        const float swing=8.0f*storm*std::clamp(1.6f*Noise1(time/4.5,0x5717u),-1.0f,1.0f);
        const float radians=dir_*0.0174532925f;dirX_=std::sin(radians);dirY_=std::cos(radians);
        const float flowRadians=Wrap(dir_+wander+veer_+swing)*0.0174532925f;
        const float flowX=std::sin(flowRadians),flowY=std::cos(flowRadians);
        const float flowSpeed=speed_*factors_[0];
        if(stepping) {
            driftX_=std::fmod(driftX_+static_cast<double>(flowX*flowSpeed)*dt,1.0e6);
            driftY_=std::fmod(driftY_+static_cast<double>(flowY*flowSpeed)*dt,1.0e6);
        }
        state_.a[0]=0;state_.a[1]=flowX*flowSpeed;state_.a[2]=flowY*flowSpeed;
        state_.a[3]=static_cast<float>(std::fmod(time*c.turbulenceFrequency,65536.0));
        state_.b[0]=static_cast<float>(driftX_);state_.b[1]=static_cast<float>(driftY_);
        state_.b[2]=static_cast<float>(std::fmod(time*c.gustFrequency,65536.0));
        state_.b[3]=std::max(c.turbulence+c.turbulencePerSpeed*flowSpeed,0.0f);
        state_.gust=std::clamp(gust_*factors_[1],0.0f,1.0f);
        state_.speed01=std::clamp((flowSpeed-c.calmSpeed)/range,0.0f,1.0f);
        state_.towardsX=flowX;state_.towardsY=flowY;
        if(!frontsReady_) {frontsReady_=true;frontA_[0]=held_[0]=dirX_;frontA_[1]=held_[1]=dirY_;presence_=1;settled_=c.frontSettle;turning_=false;}
        if(frontA_[0]*dirX_+frontA_[1]*dirY_<std::cos(c.frontTurn*0.0174532925f))turning_=true;
        if(stepping) {
            const float rate=dt/std::max(c.frontFade,0.01f);
            if(held_[0]*dirX_+held_[1]*dirY_<std::cos(c.frontTurn/3*0.0174532925f)) {held_[0]=dirX_;held_[1]=dirY_;settled_=0;}
            else settled_+=dt;
            if(turning_) {
                presence_=std::max(presence_-rate,0.0f);
                if(presence_<=0)turning_=false;
            }
            if(!turning_) {
                if(presence_<=0) {frontA_[0]=dirX_;frontA_[1]=dirY_;}
                if(settled_>=c.frontSettle)presence_=std::min(presence_+rate,1.0f);
            }
        }
        state_.fronts[0]=state_.fronts[2]=frontA_[0];state_.fronts[1]=state_.fronts[3]=frontA_[1];
        state_.frontMix=0;
        state_.frontPresence=presence_;state_.frontTurning=turning_;
        state_.frontAmplitude=c.frontAmplitude*(0.2f+0.8f*sky01)*presence_*factors_[2];
        const float travel=std::max(std::max(c.burstSpeed,0.0f)*(1+0.75f*storm),c.burstPerAir*flowSpeed);
        if(stepping) {
            burstX_=std::fmod(burstX_+static_cast<double>(flowX*travel)*dt,4.0e6);
            burstY_=std::fmod(burstY_+static_cast<double>(flowY*travel)*dt,4.0e6);
        }
        state_.bursts[0]=static_cast<float>(burstX_);state_.bursts[1]=static_cast<float>(burstY_);
        state_.bursts[2]=std::max(c.burstAmplitude,0.0f)*(1.2f-0.5f*sky01)*presence_*factors_[3];
        state_.bursts[3]=travel;
        const float baseRate=std::isfinite(c.burstRate)?std::clamp(c.burstRate,0.0f,1.0f):0.0f;
        state_.burstRate=std::clamp((baseRate+(1-baseRate)*0.85f*storm)*factors_[4],0.0f,1.0f);
        const float roll=std::max(std::max(c.honamiLeast,0.0f),c.honamiPerAir*flowSpeed);
        if(stepping) {
            honamiX_=std::fmod(honamiX_+static_cast<double>(flowX*roll)*dt,4.0e6);
            honamiY_=std::fmod(honamiY_+static_cast<double>(flowY*roll)*dt,4.0e6);
        }
        const float shows=std::clamp((flowSpeed-c.honamiFrom)/std::max(c.honamiRamp,1.0f),0.0f,1.0f);
        state_.honami[0]=static_cast<float>(honamiX_);state_.honami[1]=static_cast<float>(honamiY_);
        state_.honami[2]=(std::isfinite(c.honami)?std::max(c.honami,0.0f):0.0f)*kHonamiCrest*factors_[5]*shows*presence_;
        state_.honami[3]=static_cast<float>(std::fmod(time*c.honamiChurn,65536.0));
        const float ride=std::max(std::max(c.buffetLeast,0.0f),c.buffetPerAir*flowSpeed);
        if(stepping) {
            buffetX_=std::fmod(buffetX_+static_cast<double>(flowX*ride)*dt,4.0e6);
            buffetY_=std::fmod(buffetY_+static_cast<double>(flowY*ride)*dt,4.0e6);
        }
        state_.buffet[0]=static_cast<float>(buffetX_);state_.buffet[1]=static_cast<float>(buffetY_);
        state_.buffet[2]=(std::isfinite(c.buffet)?std::max(c.buffet,0.0f):0.0f)*kBuffetPeak*storm*factors_[3];
        state_.buffet[3]=static_cast<float>(std::fmod(time*c.buffetChurn,65536.0));
        state_.mood=moods>0?mood_:kWindBreeze;state_.moodSeconds=moodSeconds_;state_.moodLeft=std::max(moodLeft_,0.0f);
        std::copy_n(factors_,6,state_.factors);state_.wander=wander;state_.veer=veer_;state_.sky01=sky01;
        state_.storm=storm;state_.moodWind=moodWind;state_.swing=swing;
    }
    const WindState& State() const {return state_;}
    static void MoodFactors(int mood,float s,float strength,float out[6],float& veer) {
        float share[kWindMoods],total=0;
        for(int m=0;m<kWindMoods;++m) {share[m]=WindMoodWeight(m,s)*WindMoodMeanSeconds(m);total+=share[m];}
        const auto& shape=kWindMoodShapes[mood];
        const float own[6]{shape.speed,shape.gust,shape.fronts,shape.bursts,shape.rate,shape.honami};
        for(int i=0;i<6;++i) {
            float mean=0;
            if(i!=4)for(int m=0;m<kWindMoods;++m) {const auto& o=kWindMoodShapes[m];const float f[6]{o.speed,o.gust,o.fronts,o.bursts,o.rate,o.honami};mean+=share[m]/total*f[i];}
            const float f=i==4?own[i]:own[i]/std::max(mean,0.01f);
            out[i]=std::max(1+(f-1)*strength,0.0f);
        }
        veer=shape.veer*strength;
    }
private:
    static float Wrap(float d) {const float r=std::fmod(d,360.0f);return r<0?r+360:r;}
    static float Delta(float a,float b) {float d=Wrap(b-a+180)-180;return d<=-180?d+360:d;}
    static float Lattice1(std::int64_t i,std::uint32_t seed) {
        std::uint32_t n=static_cast<std::uint32_t>(i)*0x8da6b343u^seed;
        n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;
        return static_cast<float>(n>>8)*(2.0f/16777216.0f)-1.0f;
    }
    static float Noise1(double t,std::uint32_t seed) {
        if(!std::isfinite(t))return 0;
        const double f=std::floor(t);const float u=static_cast<float>(t-f),k=u*u*u*(u*(u*6-15)+10);
        const auto i=static_cast<std::int64_t>(f);const float a=Lattice1(i,seed);
        return a+(Lattice1(i+1,seed)-a)*k;
    }
    float Next01() {random_^=random_<<13;random_^=random_>>17;random_^=random_<<5;return static_cast<float>(random_>>8)*(1.0f/16777216.0f);}
    float Spell(int mood) {const auto& m=kWindMoodShapes[mood];const float u=Next01();return m.shortest+(m.longest-m.shortest)*u*u;}
    int NextMood(float s) {
        float total=0;for(int m=0;m<kWindMoods;++m)total+=WindMoodWeight(m,s);
        float pick=Next01()*total;
        for(int m=0;m<kWindMoods;++m) {pick-=WindMoodWeight(m,s);if(pick<0)return m;}
        return kWindBreeze;
    }
    bool initialised_{};
    float dir_{},speed_{},gust_{},dirX_{},dirY_{1};
    double driftX_{},driftY_{},burstX_{},burstY_{},honamiX_{},honamiY_{},buffetX_{},buffetY_{};
    bool frontsReady_{},turning_{};float frontA_[2]{0,1},held_[2]{0,1},presence_{1},settled_{};
    std::uint32_t random_{0x9E3779B9u};int mood_{kWindBreeze};float moodSeconds_{},moodLeft_{};
    bool moodsSnapped_{};float factors_[6]{1,1,1,1,1,1},veer_{};
    WindState state_{};
};
}
