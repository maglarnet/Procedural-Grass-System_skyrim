// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Landings.h"
#include "Blasts.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>
namespace NMN::Grass::Landings {
namespace {
using Clock=std::chrono::steady_clock;
struct Front {float x{},y{},groundZ{},slope[2]{},strength{},radius{};Contact::BlastFront front;float age{},swept{};};
struct Track {Contact::LandingTrack air;std::uint64_t gather{};};
struct Pending {float x{},y{},z{},radius{},strength{};std::string what;};
std::vector<Front> fronts;std::vector<Pending> blows;std::unordered_map<std::uint32_t,Track> tracks;
Stats stats;std::uint64_t gatherIndex=0;
constexpr std::size_t kMaxFronts=32;
constexpr float kProbeAbove=16;
int landingLines=20,blowLines=20;
void Start(float x,float y,float ground,const float (&slope)[2],float radius,float strength) {
    if(fronts.size()>=kMaxFronts)fronts.erase(fronts.begin());
    Front f;f.x=x;f.y=y;f.groundZ=ground;f.slope[0]=slope[0];f.slope[1]=slope[1];f.strength=strength;f.radius=radius;f.front=Contact::FrontFor(radius);
    fronts.push_back(f);
}
}
void Blow(float x,float y,float z,float radius,float strength,std::string what) {
    if(blows.size()<16)blows.push_back({x,y,z,radius,strength,std::move(what)});
}
void Reset() {fronts.clear();blows.clear();tracks.clear();}
const Stats& GetStats() {return stats;}
void Gather(float deltaSeconds,const float (&anchor)[3],float reach,const Contact::Settings& settings,std::vector<Contact::Wave>& out) {
    const auto started=Clock::now();
    if(settings.landings<=0)tracks.clear();
    if(settings.bluntSwings<=0)blows.clear();
    if(settings.landings<=0&&settings.bluntSwings<=0) {fronts.clear();return;}
    const float dt=std::max(deltaSeconds,0.0f);
    auto inField=[&](float x,float y,float extra){return std::hypot(x-anchor[0],y-anchor[1])<=reach+extra;};
    for(const auto& b:blows) {
        ++stats.blows;
        if(!(b.strength>0.02f)||!inField(b.x,b.y,b.radius))continue;
        float ground{},slope[2]{};
        if(!Blasts::GroundPlane(b.x,b.y,b.z+kProbeAbove,0.5f*b.radius,ground,slope))continue;
        if(Blasts::UnderWaterAt(b.x,b.y,ground+8))continue;
        Start(b.x,b.y,ground,slope,b.radius,b.strength);++stats.blowsPressed;
        stats.lastBlow=fmt::format("{}: a ring of {:.0f} units at strength {:.2f}, struck {:.0f} units over the ground",b.what,b.radius,b.strength,b.z-ground);
        if(blowLines>0) {
            --blowLines;SKSE::log::info("NMN blows: {}",stats.lastBlow);
            if(!blowLines)SKSE::log::info("NMN blows: further blow lines left out until the next game start");
        }
    }
    blows.clear();
    if(settings.landings>0&&dt>0) {
        ++gatherIndex;
        auto visit=[&](RE::Actor* actor) {
            if(!actor||actor->IsDead()||!actor->Is3DLoaded()||actor->IsOnMount())return;
            const auto position=actor->GetPosition();
            if(!inField(position.x,position.y,Contact::kLandMaxRadius))return;
            auto* state=actor->AsActorState();
            if(!state||state->IsFlying())return;
            auto& track=tracks[actor->GetFormID()];track.gather=gatherIndex;
            float drop{};
            if(!track.air.Step(actor->IsInMidair(),position.z,dt,drop))return;
            ++stats.landings;
            const float strength=Contact::LandingStrength(drop,settings.landings);
            std::string outcome;
            if(strength<=0) {++stats.low;outcome="too short a drop";}
            else if(state->IsSwimming()||Blasts::UnderWaterAt(position.x,position.y,position.z+8)) {++stats.water;outcome="in water";}
            else {
                auto* root=actor->Get3D(false);
                const float body=root&&std::isfinite(root->worldBound.radius)?root->worldBound.radius:0.0f;
                const float radius=Contact::LandingRadius(body,strength);
                float ground{},slope[2]{};
                if(!Blasts::GroundPlane(position.x,position.y,position.z+kProbeAbove,0.5f*radius,ground,slope)) {++stats.aloft;outcome="no ground loaded there";}
                else {
                    const float above=position.z-ground,fade=Contact::BlastHeightFade(above,radius);
                    if(fade<=0) {++stats.aloft;outcome=fmt::format("on something {:.0f} units above the ground",above);}
                    else {
                        Start(position.x,position.y,ground,slope,radius,strength*fade);++stats.pressed;
                        outcome=fmt::format("a ring of {:.0f} units at strength {:.2f} (its bound {:.0f} units)",radius,strength*fade,body);
                    }
                }
            }
            stats.lastLanding=fmt::format("{:08X} '{}': {:.0f} units down after {:.2f} s in the air, {}",actor->GetFormID(),actor->GetName(),drop,track.air.seconds,outcome);
            if(landingLines>0) {
                --landingLines;SKSE::log::info("NMN landings: {}",stats.lastLanding);
                if(!landingLines)SKSE::log::info("NMN landings: further landing lines left out until the next game start");
            }
        };
        visit(RE::PlayerCharacter::GetSingleton());
        if(auto* lists=RE::ProcessLists::GetSingleton())for(auto& handle:lists->highActorHandles) {const auto actor=handle.get();visit(actor.get());}
        for(auto it=tracks.begin();it!=tracks.end();)it=it->second.gather!=gatherIndex?tracks.erase(it):std::next(it);
    }
    const float pad=1.5f*settings.cellSize;std::uint32_t sent=0;
    for(auto it=fronts.begin();it!=fronts.end();) {
        auto& f=*it;
        f.age+=dt;
        const float to=Contact::FrontAt(f.front,f.age);
        Contact::Wave w;w.origin[0]=f.x;w.origin[1]=f.y;w.groundZ=f.groundZ;w.strength=f.strength;w.slope[0]=f.slope[0];w.slope[1]=f.slope[1];
        w.band[0]=std::max(f.swept-pad,0.0f);w.band[1]=to;w.fade[0]=0.5f*f.radius;w.fade[1]=f.front.reach;
        w.trail=settings.blastTrails?1.0f:0.0f;
        if(sent<Contact::kMaxLandingWaves&&out.size()<Contact::kMaxWaves) {out.push_back(w);++sent;++stats.waves;} else ++stats.dropped;
        f.swept=to;
        it=f.swept>=f.front.reach-1e-3f?fronts.erase(it):std::next(it);
    }
    const double ms=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
    stats.gatherMs+=ms;stats.worstMs=std::max(stats.worstMs,ms);++stats.gathers;
}
}
