// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Wounds.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
namespace NMN::Wounds {
namespace {
using Clock=std::chrono::steady_clock;
constexpr float kPower=1.5f,kSneak=1.8f,kBash=0.35f,kArrow=0.7f,kBlunt=0.75f,kFist=0.3f;
constexpr std::size_t kMostPending=64;
constexpr int kMostLines=12,kMostDryLines=24;
std::mutex lock;std::vector<Wound> wounds_;std::vector<Death> deaths_;std::vector<std::string> lines_;Stats stats_;int lineBudget=kMostLines;std::uint32_t serial=0;
std::vector<RE::FormID> dryTold;
std::atomic<bool> on_{false};
struct Recent {RE::FormID target{},cause{},source{};Clock::time_point time;};
std::array<Recent,16> recent{};std::size_t nextRecent=0;
bool Finite(const RE::NiPoint3& p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
float SizeOf(RE::TESObjectREFR* ref) {
    const float height=ref?ref->GetHeight():128.0f;
    return std::isfinite(height)&&height>1?std::clamp(height/128.0f,0.2f,6.0f):1.0f;
}
struct Record {float position[3],direction[3];std::uint32_t aggressor,target;};
static_assert(offsetof(RE::HitData,hitPosition)==0&&offsetof(RE::HitData,hitDirection)==0x0C&&offsetof(RE::HitData,aggressor)==0x18&&offsetof(RE::HitData,target)==0x1C&&sizeof(Record)==0x20);
bool CopyRecord(const RE::AIProcess* process,Record* out) {
    __try {
        if(!process||!process->middleHigh||!process->middleHigh->lastHitData)return false;
        std::memcpy(out,process->middleHigh->lastHitData,sizeof(Record));return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
constexpr char Lower(char c) {return c>='A'&&c<='Z'?static_cast<char>(c+32):c;}
constexpr bool Has(std::string_view text,std::string_view part) {
    for(std::size_t i=0;i+part.size()<=text.size();++i) {
        std::size_t k=0;while(k<part.size()&&Lower(text[i+k])==Lower(part[k]))++k;
        if(k==part.size())return true;
    }
    return false;
}
enum class Body {kUnknown,kFlesh,kDry};
constexpr Body BodyOf(std::string_view name) {
    if(Has(name,"Metal"))return Body::kDry;
    for(const std::string_view flesh:{"Skin","Insect","Organic","Dragon","Alduin"})if(Has(name,flesh))return Body::kFlesh;
    return Body::kUnknown;
}
static_assert(BodyOf("Skin")==Body::kFlesh&&BodyOf("SKIN")==Body::kFlesh&&BodyOf("skin")==Body::kFlesh&&BodyOf("MaterialSkinSmall")==Body::kFlesh&&BodyOf("organic")==Body::kFlesh);
static_assert(BodyOf("MaterialSkinMetalLarge")==Body::kDry&&BodyOf("materialskinmetalsmall")==Body::kDry&&BodyOf("MaterialMetalLight")==Body::kDry);
static_assert(BodyOf("BoneActor")==Body::kUnknown&&BodyOf("Ghost")==Body::kUnknown&&BodyOf("Ice")==Body::kUnknown&&BodyOf("Heavy Stone")==Body::kUnknown&&BodyOf("")==Body::kUnknown);
std::string_view NameOf(const RE::BGSMaterialType* material) {const char* name=material->materialName.c_str();return name?name:"";}
const char* DryReason(RE::Actor* actor) {
    const auto* race=actor?actor->GetRace():nullptr;
    if(!race)return "no race";
    if(race->data.flags.any(RE::RACE_DATA::Flag::kDontShowBloodSpray))return "its race shows no blood";
    if(const auto* base=actor->GetActorBase()) {
        if(base->actorData.actorBaseFlags.any(RE::ACTOR_BASE_DATA::Flag::kDoesntBleed))return "its actor doesn't bleed";
        if(base->actorData.actorBaseFlags.any(RE::ACTOR_BASE_DATA::Flag::kIsGhost))return "a ghost";
    }
    int depth=0;
    for(const auto* material=race->bloodImpactMaterial;material&&depth<8;material=material->parentType,++depth) {
        using Id=RE::MATERIAL_ID;
        switch(material->materialID) {
            case Id::kSkin:case Id::kSkinSmall:case Id::kSkinLarge:case Id::kInsect:case Id::kOrganic:case Id::kDragon:case Id::kAlduin:return nullptr;
            default:break;
        }
        const auto body=BodyOf(NameOf(material));
        if(body==Body::kFlesh)return nullptr;
        if(body==Body::kDry)return "its body is of metal";
    }
    return "its body is not of flesh";
}
bool HasKeyword(const RE::BGSKeywordForm* form,const char* id) {
    bool found=false;
    if(form)form->ForEachKeyword([&](const RE::BGSKeyword* keyword){
        const char* name=keyword?keyword->formEditorID.c_str():nullptr;
        found=name&&_stricmp(name,id)==0;
        return found?RE::BSContainer::ForEachResult::kStop:RE::BSContainer::ForEachResult::kContinue;
    });
    return found;
}
float ShareOf(const RE::TESHitEvent& hit,RE::Actor* cause) {
    const auto* source=hit.source?RE::TESForm::LookupByID(hit.source):nullptr;
    const auto* weapon=source?source->As<RE::TESObjectWEAP>():nullptr;
    if(source&&!weapon)return 0;
    using Flag=RE::TESHitEvent::Flag;
    float share=1;
    if(hit.flags.any(Flag::kPowerAttack))share*=kPower;
    if(hit.flags.any(Flag::kSneakAttack))share*=kSneak;
    if(hit.flags.any(Flag::kBashAttack))return share*kBash;
    if(hit.projectile)share*=kArrow;
    else if(weapon&&weapon->IsHandToHandMelee()) {if(cause&&HasKeyword(cause->GetRace(),"ActorTypeNPC"))share*=kFist;}
    else if(weapon&&(weapon->IsOneHandedMace()||(weapon->IsTwoHandedAxe()&&HasKeyword(weapon,"WeapTypeWarhammer"))))share*=kBlunt;
    return share;
}
class HitSink final:public RE::BSTEventSink<RE::TESHitEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* hit,RE::BSTEventSource<RE::TESHitEvent>*) override {
        if(hit&&hit->target&&on_.load(std::memory_order_relaxed))Note(*hit);
        return RE::BSEventNotifyControl::kContinue;
    }
private:
    static void Note(const RE::TESHitEvent& hit) {
        auto* target=hit.target->As<RE::Actor>();if(!target)return;
        auto* cause=hit.cause?hit.cause->As<RE::Actor>():nullptr;
        const auto now=Clock::now();
        const float share=ShareOf(hit,cause);
        const bool blocked=hit.flags.any(RE::TESHitEvent::Flag::kHitBlocked);
        const char* dry=DryReason(target);
        {
            std::scoped_lock guard(lock);
            ++stats_.hits;
            if(!(share>0)) {++stats_.notWeapons;return;}
            if(blocked) {++stats_.blocked;return;}
            if(dry) {
                ++stats_.bloodless;
                const auto* race=target->GetRace();const RE::FormID id=race?race->GetFormID():0;
                if(dryTold.size()<kMostDryLines&&std::find(dryTold.begin(),dryTold.end(),id)==dryTold.end()) {
                    dryTold.push_back(id);
                    const auto* material=race?race->bloodImpactMaterial:nullptr;
                    lines_.push_back(fmt::format("'{}' was struck and draws no blood: {} (race '{}' {:08X}, body '{}', number {})",target->GetName(),dry,race?race->GetName():"none",id,
                        material?NameOf(material):std::string_view("none"),material?static_cast<std::uint32_t>(material->materialID):0));
                }
                return;
            }
            const RE::FormID from=hit.cause?hit.cause->GetFormID():0;
            for(const auto& r:recent)if(r.target==target->GetFormID()&&r.cause==from&&r.source==hit.source&&now-r.time<std::chrono::milliseconds(100)) {++stats_.repeats;return;}
            recent[nextRecent++%recent.size()]={target->GetFormID(),from,hit.source,now};
        }
        Wound w;w.share=share;w.size=SizeOf(target);w.time=now;w.arrow=hit.projectile!=0;
        const auto feet=target->GetPosition();w.feet=feet.z;
        RE::NiPoint3 away{0,0,0};
        if(hit.cause) {away=feet-hit.cause->GetPosition();away.z=0;}
        const float gap=std::hypot(away.x,away.y);
        if(gap>1) {away.x/=gap;away.y/=gap;} else away={};
        Record r{};
        if(CopyRecord(target->GetActorRuntimeData().currentProcess,&r)) {
            const RE::NiPoint3 at{r.position[0],r.position[1],r.position[2]};
            const bool ours=r.target==target->GetHandle().native_handle()&&(!hit.cause||r.aggressor==hit.cause->GetHandle().native_handle());
            if(ours&&Finite(at)&&std::hypot(at.x-feet.x,at.y-feet.y)<150*std::max(w.size,1.0f)&&at.z>feet.z-30&&at.z<feet.z+260*std::max(w.size,1.0f)) {
                w.at=at;w.recorded=true;
                const float x=r.direction[0],y=r.direction[1],l=std::sqrt(x*x+y*y+r.direction[2]*r.direction[2]);
                if(std::isfinite(l)&&l>0.01f&&(x*away.x+y*away.y)/l>-0.2f) {away.x+=0.8f*x/l;away.y+=0.8f*y/l;}
            }
        }
        if(!w.recorded)w.at=Torso(target);
        const float l=std::hypot(away.x,away.y);
        std::scoped_lock guard(lock);
        w.seed=(++serial)*0x9e3779b9u^target->GetFormID();
        if(l>0.05f)w.direction={away.x/l,away.y/l,0};
        else {const float a=static_cast<float>(w.seed&1023u)*0.00614f;w.direction={std::cos(a),std::sin(a),0};}
        ++stats_.bled;if(w.recorded)++stats_.recorded;
        if(lineBudget>0) {
            --lineBudget;
            const auto* source=hit.source?RE::TESForm::LookupByID(hit.source):nullptr;
            lines_.push_back(fmt::format("'{}' struck by '{}' with '{}'{}: {:.2f} of a blow, size {:.2f}, at ({:.0f}, {:.0f}) {:.0f} over its feet, by {}; thrown ({:.2f}, {:.2f}); the record's direction ({:.2f}, {:.2f}, {:.2f})",
                target->GetName(),hit.cause?hit.cause->GetName():"nobody",source?source->GetName():"nothing named",w.arrow?" (an arrow)":"",w.share,w.size,w.at.x,w.at.y,w.at.z-feet.z,
                w.recorded?"the game's record of the hit":"its torso",w.direction.x,w.direction.y,r.direction[0],r.direction[1],r.direction[2]));
        }
        if(wounds_.size()<kMostPending)wounds_.push_back(w);else ++stats_.dropped;
    }
};
class DeathSink final:public RE::BSTEventSink<RE::TESDeathEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* death,RE::BSTEventSource<RE::TESDeathEvent>*) override {
        if(!death||!death->dead||!death->actorDying||!on_.load(std::memory_order_relaxed))return RE::BSEventNotifyControl::kContinue;
        auto* actor=death->actorDying->As<RE::Actor>();
        if(!actor||!Bleeds(actor))return RE::BSEventNotifyControl::kContinue;
        const Death d{death->actorDying->GetHandle(),SizeOf(actor),actor->GetFormID()*0x9e3779b9u,Clock::now()};
        std::scoped_lock guard(lock);
        ++stats_.deaths;
        if(deaths_.size()<kMostPending)deaths_.push_back(d);else ++stats_.dropped;
        return RE::BSEventNotifyControl::kContinue;
    }
};
HitSink hitSink;DeathSink deathSink;bool registered=false;
}
bool Bleeds(RE::Actor* actor) {return !DryReason(actor);}
RE::NiPoint3 Torso(RE::TESObjectREFR* body) {
    if(!body)return {};
    auto at=body->GetPosition();
    if(auto* root=body->Get3D()) {
        static const RE::BSFixedString names[]{"NPC Spine1 [Spn1]","NPC Spine [Spn0]","NPC Pelvis [Pelv]"};
        for(const auto& name:names)if(auto* node=root->GetObjectByName(name);node&&Finite(node->world.translate))return node->world.translate;
        if(Finite(root->worldBound.center)&&root->worldBound.radius>1)return root->worldBound.center;
    }
    at.z+=64;return at;
}
bool Register() {
    if(registered)return true;
    auto* events=RE::ScriptEventSourceHolder::GetSingleton();if(!events)return false;
    events->AddEventSink<RE::TESHitEvent>(&hitSink);events->AddEventSink<RE::TESDeathEvent>(&deathSink);
    registered=true;return true;
}
void SetOn(bool on) {on_.store(on,std::memory_order_relaxed);}
void Take(std::vector<Wound>& wounds,std::vector<Death>& deaths) {
    wounds.clear();deaths.clear();
    std::scoped_lock guard(lock);
    wounds.swap(wounds_);deaths.swap(deaths_);
    const auto now=Clock::now();
    auto stale=[&](const auto& e){const bool old=now-e.time>std::chrono::seconds(1);if(old)++stats_.dropped;return old;};
    std::erase_if(wounds,stale);std::erase_if(deaths,stale);
}
void Reset() {std::scoped_lock guard(lock);wounds_.clear();deaths_.clear();}
Stats GetStats() {std::scoped_lock guard(lock);return stats_;}
std::vector<std::string> TakeLines() {std::scoped_lock guard(lock);return std::exchange(lines_,{});}
}
