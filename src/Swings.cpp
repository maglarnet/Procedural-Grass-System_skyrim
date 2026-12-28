// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Swings.h"
#include "GrassGround.h"
#include "Landings.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
namespace NMN::Grass::Swings {
namespace {
struct Blade {RE::NiPoint3 hand,tip;bool valid{};};
struct Head {RE::NiPoint3 points[Contact::kBluntPoints];int count{};bool valid{};};
enum class Kind {None,Blade,Blunt,Fist};
constexpr float kReach=2048;
constexpr float kCutReach=96;
constexpr int kSamples=6;constexpr float kFirst=0.35f;
struct Track {
    Blade hands[2];Marks::CutRun runs[2][kSamples];std::uint64_t gather{};bool swinging{};float lowest{1e9f},length{},seconds{};std::uint32_t cuts{},capsules{},slow{};std::string weapon;
    Head heads[2];bool cutting{},blunt{},power{},blew{};std::uint32_t pushes{};
    bool handless{};
};
std::unordered_map<std::uint32_t,Track> tracks;Stats stats;std::uint64_t gatherIndex=0;
std::uint32_t runSerial=0;
constexpr float kMaxMove=400;
constexpr float kMinSpeed=150;
int detailLines=20,bluntLines=20;
Kind KindOf(const RE::TESForm* form) {
    if(!form)return Kind::Fist;
    const auto* weapon=form->As<RE::TESObjectWEAP>();
    if(!weapon)return Kind::None;
    if(weapon->IsHandToHandMelee())return Kind::Fist;
    if(weapon->IsOneHandedSword()||weapon->IsOneHandedDagger()||weapon->IsOneHandedAxe()||weapon->IsTwoHandedSword())return Kind::Blade;
    if(weapon->IsOneHandedMace())return Kind::Blunt;
    if(weapon->IsTwoHandedAxe())return weapon->HasKeywordString("WeapTypeWarhammer")?Kind::Blunt:Kind::Blade;
    return Kind::None;
}
bool BladeOf(RE::NiAVObject* root,const RE::BSFixedString& node,Blade& blade) {
    auto* object=root?root->GetObjectByName(node):nullptr;
    if(!object)return false;
    const auto hand=object->world.translate;const auto& bound=object->worldBound;
    const RE::NiPoint3 toCentre=bound.center-hand;const float along=toCentre.Length();
    if(!(bound.radius>4)||!(along>1))return false;
    blade.hand=hand;blade.tip=bound.center+toCentre*(bound.radius/along);
    blade.valid=std::isfinite(blade.tip.x)&&std::isfinite(blade.tip.y)&&std::isfinite(blade.tip.z);
    return blade.valid;
}
bool Ground(RE::TES* tes,const RE::NiPoint3& at,float& height) {
    return tes&&GroundUnder(at.x,at.y,at.z,height);
}
RE::NiPoint3 Along(const Blade& b,float f) {return b.hand+(b.tip-b.hand)*f;}
bool Finite(const RE::NiPoint3& p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
}
void Reset() {tracks.clear();}
const Stats& GetStats() {return stats;}
void Gather(const float (&anchor)[3],const Contact::Settings& settings,float seconds,std::vector<Marks::Cut>& out,std::vector<Contact::Body>& pushBodies,std::vector<Contact::Shape>& pushShapes) {
    const bool blunt=settings.bluntSwings>0;
    if(!settings.cutting&&!blunt) {tracks.clear();return;}
    if(!(seconds>0))return;
    ++gatherIndex;
    auto* tes=RE::TES::GetSingleton();
    static const RE::BSFixedString handNodes[2]{"WEAPON","SHIELD"};
    static const RE::BSFixedString fistNodes[2]{"NPC R Hand [RHnd]","NPC L Hand [LHnd]"};
    auto visit=[&](RE::Actor* actor) {
        if(!actor||actor->IsDead()||!actor->Is3DLoaded())return;
        const auto position=actor->GetPosition();
        if(std::hypot(position.x-anchor[0],position.y-anchor[1])>kReach)return;
        RE::TESForm* equipped[2]{actor->GetEquippedObject(false),actor->GetEquippedObject(true)};
        Kind kinds[2]{KindOf(equipped[0]),KindOf(equipped[1])};
        const bool unarmed=kinds[0]==Kind::Fist&&kinds[1]==Kind::Fist;
        for(auto& kind:kinds) {
            if(kind==Kind::Fist&&!unarmed)kind=Kind::None;
            if((kind==Kind::Blade&&!settings.cutting)||((kind==Kind::Blunt||kind==Kind::Fist)&&!blunt))kind=Kind::None;
        }
        if(kinds[0]==Kind::None&&kinds[1]==Kind::None)return;
        auto* state=actor->AsActorState();
        if(!state)return;
        const auto attack=state->GetAttackState();
        const bool swinging=state->IsWeaponDrawn()&&(attack==RE::ATTACK_STATE_ENUM::kSwing||attack==RE::ATTACK_STATE_ENUM::kHit||attack==RE::ATTACK_STATE_ENUM::kFollowThrough);
        auto& track=tracks[actor->GetFormID()];track.gather=gatherIndex;
        if(!swinging) {
            if(track.swinging&&track.cutting&&detailLines>0) {
                --detailLines;
                SKSE::log::info("NMN cuts: swing by {:08X} '{}' with '{}': {:.2f} s, blade {:.0f} units, {}, {} pieces in {} capsules, {} too slow{}",
                    actor->GetFormID(),actor->GetName(),track.weapon,track.seconds,track.length,
                    track.lowest<1e8f?fmt::format("lowest {:.0f} units over the ground (cutting to {:.0f})",track.lowest,std::max(track.lowest-settings.cutDepth,0.0f)):std::string{"nothing swept fast enough over the ground"},track.cuts,track.capsules,track.slow,
                    track.cuts||!(track.lowest<1e8f)?"":" (over the grass)");
                if(!detailLines)SKSE::log::info("NMN cuts: further swing lines left out until the next game start");
            }
            if(track.swinging&&track.blunt&&bluntLines>0) {
                --bluntLines;
                SKSE::log::info("NMN blunt swings: swing by {:08X} '{}' with {}{}: {:.2f} s, {}, pushing in {} updates{}",
                    actor->GetFormID(),actor->GetName(),track.weapon,track.power?", a power attack":"",track.seconds,
                    track.lowest<1e8f?fmt::format("lowest {:.0f} units over the ground",track.lowest):std::string{"nothing swept fast enough over the ground"},track.pushes,track.blew?", striking the ground":"");
                if(!bluntLines)SKSE::log::info("NMN blunt swings: further swing lines left out until the next game start");
            }
            if(track.swinging&&track.cuts)++stats.cuttingSwings;
            if(track.swinging&&track.pushes)++stats.pushingSwings;
            track.swinging=track.handless=false;track.hands[0].valid=track.hands[1].valid=false;track.heads[0].valid=track.heads[1].valid=false;
            for(auto& hand:track.runs)for(auto& run:hand)run.Break();
            return;
        }
        auto* root=actor->Get3D(false);
        if(!track.swinging&&!track.handless&&unarmed&&!(root&&(root->GetObjectByName(fistNodes[0])||root->GetObjectByName(fistNodes[1]))))track.handless=true;
        if(track.handless)return;
        if(!track.swinging) {
            track.swinging=true;track.lowest=1e9f;track.cuts=track.capsules=track.slow=track.pushes=0;track.length=track.seconds=0;track.weapon.clear();
            if(unarmed)track.weapon="fists";
            track.cutting=kinds[0]==Kind::Blade||kinds[1]==Kind::Blade;track.blunt=!track.cutting;track.power=track.blew=false;
            ++(track.cutting?stats.swings:stats.bluntSwings);
        }
        track.seconds+=seconds;
        const bool power=track.blunt&&actor->IsPowerAttacking();
        track.power=track.power||power;
        for(int hand=0;hand<2;++hand) {
            auto& last=track.hands[hand];auto& head=track.heads[hand];
            const Kind kind=kinds[hand];
            if(kind==Kind::Blunt||kind==Kind::Fist) {
                last.valid=false;for(auto& run:track.runs[hand])run.Break();
                Head now;float radius{};
                if(kind==Kind::Blunt) {
                    Blade b;
                    if(!BladeOf(root,handNodes[hand],b)) {head.valid=false;continue;}
                    const float length=(b.tip-b.hand).Length();
                    radius=Contact::BluntRadius(length);track.length=std::max(track.length,length);
                    for(int i=0;i<Contact::kBluntPoints;++i)now.points[i]=Along(b,Contact::kBluntFirst+(1-Contact::kBluntFirst)*static_cast<float>(i)/(Contact::kBluntPoints-1));
                    now.count=Contact::kBluntPoints;
                } else {
                    auto* node=root?root->GetObjectByName(fistNodes[hand]):nullptr;
                    if(!node||!Finite(node->world.translate)) {head.valid=false;continue;}
                    now.points[0]=node->world.translate;now.count=1;
                    radius=std::clamp(Contact::kFistRadius*node->world.scale,4.0f,32.0f);
                }
                now.valid=true;
                if(track.weapon.empty())track.weapon=kind==Kind::Blunt?fmt::format("'{}'",equipped[hand]->GetName()):std::string{"fists"};
                if(head.valid&&head.count==now.count) {
                    const auto& from=head.points[now.count-1];const auto& to=now.points[now.count-1];
                    const float dx=to.x-from.x,dy=to.y-from.y,dz=to.z-from.z,moved=std::sqrt(dx*dx+dy*dy+dz*dz);
                    float ground{};
                    if(moved<0.01f||std::hypot(dx,dy)>kMaxMove) {}
                    else if(moved<kMinSpeed*seconds)++stats.bluntSlow;
                    else if(Ground(tes,(from+to)*0.5f,ground)) {
                        const float above=std::min(from.z,to.z)-radius-ground;
                        track.lowest=std::min(track.lowest,above+radius);
                        if(above>=Contact::kPushHeight)++stats.bluntHigh;
                        else {
                            Contact::Body body;body.first=static_cast<std::uint32_t>(pushShapes.size());
                            for(int i=0;i<now.count;++i) {
                                const auto& p=now.points[i];const auto mid=(p+head.points[i])*0.5f;
                                pushShapes.push_back({p.x,p.y,p.z,radius});pushShapes.push_back({mid.x,mid.y,mid.z,radius});
                            }
                            body.count=0;body.pushCount=static_cast<std::uint32_t>(2*now.count);body.groundZ=ground;
                            body.widthScale=1;body.footprintCap=Contact::kBluntFootprintCap;body.lay=0;body.living=true;
                            body.velocity[0]=dx/seconds;body.velocity[1]=dy/seconds;
                            body.push=settings.bluntSwings*(power?Contact::kBluntPower:1.0f);
                            pushBodies.push_back(body);++stats.pushes;++track.pushes;
                        }
                        if(!track.blew&&dz<0&&above<Contact::kSlamReach) {
                            track.blew=true;++stats.blows;
                            const auto* weapon=kind==Kind::Blunt?equipped[hand]->As<RE::TESObjectWEAP>():nullptr;
                            const float ringRadius=power?(weapon&&weapon->IsTwoHandedAxe()?Contact::kSlamTwoHandedRadius:Contact::kSlamPowerRadius):Contact::kSlamRadius;
                            const float strength=std::min((power?Contact::kSlamPowerStrength:Contact::kSlamStrength)*settings.bluntSwings,1.0f);
                            Landings::Blow(to.x,to.y,to.z,ringRadius,strength,fmt::format("{:08X} '{}' with {}{}",actor->GetFormID(),actor->GetName(),track.weapon,power?", a power attack":""));
                        }
                    }
                }
                head=now;
                continue;
            }
            head.valid=false;
            Blade now;
            if(kind!=Kind::Blade||!BladeOf(root,handNodes[hand],now)) {last.valid=false;for(auto& run:track.runs[hand])run.Break();continue;}
            auto* weapon=equipped[hand];
            const float length=(now.tip-now.hand).Length();
            track.length=std::max(track.length,length);
            if(track.weapon.empty())track.weapon=weapon->GetName();
            if(last.valid) {
                const float radius=0.5f*length*(1-kFirst)/(kSamples-1)+1.5f;
                for(int i=0;i<kSamples;++i) {
                    const float f=kFirst+(1-kFirst)*static_cast<float>(i)/(kSamples-1);
                    const auto from=Along(last,f),to=Along(now,f);
                    auto& run=track.runs[hand][i];
                    if(std::hypot(to.x-from.x,to.y-from.y)>kMaxMove) {run.Break();continue;}
                    const float moved=(to-from).Length();
                    if(moved<0.01f)continue;
                    if(moved<kMinSpeed*seconds) {++stats.tooSlow;++track.slow;run.Break();continue;}
                    float ground{};
                    if(!Ground(tes,(from+to)*0.5f,ground)) {run.Break();continue;}
                    track.lowest=std::min(track.lowest,std::min(from.z,to.z)-ground);
                    const float h0=from.z-ground-settings.cutDepth,h1=to.z-ground-settings.cutDepth;
                    if(std::min(h0,h1)>kCutReach) {++stats.tooHigh;run.Break();continue;}
                    bool merged{};
                    auto cut=run.Step(from.x,from.y,h0,to.x,to.y,h1,radius,runSerial,merged);
                    cut.vx=(to.x-from.x)/seconds;cut.vy=(to.y-from.y)/seconds;
                    out.push_back(cut);
                    ++stats.cuts;++track.cuts;
                    if(!merged) {++stats.capsules;++track.capsules;}
                }
            }
            last=now;
        }
        const auto summary=fmt::format("{:08X} with {}, {} {:.0f} units, {}",actor->GetFormID(),track.cutting?fmt::format("'{}'",track.weapon):track.weapon,track.cutting?"blade":"reach",track.length,
            track.lowest<1e8f?fmt::format("lowest {:.0f} over the ground so far",track.lowest):std::string{"no point over the ground yet"});
        (track.cutting?stats.lastSwing:stats.lastBlunt)=summary;
    };
    visit(RE::PlayerCharacter::GetSingleton());
    if(auto* lists=RE::ProcessLists::GetSingleton())for(auto& handle:lists->highActorHandles) {const auto actor=handle.get();visit(actor.get());}
    for(auto it=tracks.begin();it!=tracks.end();)it=it->second.gather!=gatherIndex?tracks.erase(it):std::next(it);
}
}
