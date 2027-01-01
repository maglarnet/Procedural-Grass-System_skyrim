// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Blasts.h"
#include "GrassGround.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <intrin.h>
#include <map>
#include <mutex>
#include <type_traits>
#include <unordered_map>
namespace NMN::Grass::Blasts {
namespace {
using Clock=std::chrono::steady_clock;
// Skyrim VR has one more virtual function in TESObjectREFR, so every slot after it is one further.
std::size_t VRSlot() {return REL::Module::IsVR()?1:0;}
struct Seen {float x{},y{},z{},radius{},force{};bool underwater{},chain{};std::uint32_t form{},base{};RE::TESForm* baseForm{};RE::MagicItem* spell{};Clock::time_point when;};
struct Hit {float x{},y{},z{};std::uint32_t projectile{};RE::BGSProjectile* base{};RE::BGSExplosion* explosion{};RE::MagicItem* spell{};Contact::Shot shot{};bool actor{},flame{};Clock::time_point when;};
struct Blast {float x{},y{},groundZ{},slope[2]{},strength{},radius{};Contact::BlastFront front;float age{},swept{};};
struct Flight {float along{},x{},y{},z{};bool struck{},counted{};std::uint64_t gather{};float burnAlong{-1e9f};};
struct Carried {std::uint32_t base{};float x{},y{},z{};Clock::time_point when;};
struct HazardSeen {RE::ObjectRefHandle handle;float x{},y{},z{},radius{},lifetime{};RE::TESForm* base{};RE::MagicItem* spell{};std::uint32_t form{};Clock::time_point when;};
struct Burning {RE::ObjectRefHandle handle;float x{},y{},z{},radius{};double lifetime{};Clock::time_point started,lastBurn;std::uint32_t form{};};
std::mutex seenLock;std::vector<Seen> seen;std::vector<Hit> hits;std::vector<HazardSeen> hazards;
std::vector<Burning> burning;
std::map<std::pair<std::uintptr_t,std::uint32_t>,std::uint64_t> known;
std::atomic<bool> listening{false};std::atomic<std::uint64_t> gatherIndex{0};
std::vector<Blast> blasts;std::unordered_map<std::uint32_t,Flight> flights;std::vector<Carried> carried;
std::unordered_map<std::uint32_t,std::uint64_t> struck;
std::unordered_map<std::uint32_t,Clock::time_point> flameBurns;
Stats stats;
constexpr std::size_t kMaxSeen=64,kMaxHits=64,kMaxKnown=4096;
constexpr double kStaleSeconds=0.25;
constexpr double kHazardBurnSeconds=0.5,kHazardMaxSeconds=120;constexpr std::size_t kMaxHazards=64;
constexpr float kGroundStrike=32;
constexpr double kCarriedSeconds=1.0;constexpr float kCarriedDistance=256;
constexpr double kFlameBurnSeconds=0.2;
constexpr int kDetailLines=40;
int explosionLines=kDetailLines,impactLines=kDetailLines,hazardLines=kDetailLines;
void Record(RE::Explosion* explosion,bool chain) {
    if(!explosion)return;
    const auto key=std::pair(reinterpret_cast<std::uintptr_t>(explosion),explosion->GetFormID());
    const auto index=gatherIndex.load(std::memory_order_relaxed);
    std::lock_guard lock(seenLock);
    if(const auto found=known.find(key);found!=known.end()) {found->second=index;return;}
    if(known.size()>=kMaxKnown)known.clear();
    known.emplace(key,index);
    if(seen.size()>=kMaxSeen)return;
    Seen s;const auto position=explosion->GetPosition();s.x=position.x;s.y=position.y;s.z=position.z;s.chain=chain;
    const auto& data=explosion->GetExplosionRuntimeData();
    s.radius=data.radius;s.underwater=data.flags.any(RE::Explosion::Flags::kUnderwater);
    s.spell=data.magicCaster?data.magicCaster->currentSpell:nullptr;
    auto* base=explosion->GetBaseObject();s.baseForm=base;
    if(auto* form=base?base->As<RE::BGSExplosion>():nullptr) {s.force=form->data.force;if(!(s.radius>0))s.radius=form->data.radius;if(!s.spell)s.spell=form->formEnchanting;}
    s.form=explosion->GetFormID();s.base=base?base->GetFormID():0;s.when=Clock::now();
    seen.push_back(s);
}
void RecordHazard(RE::Hazard* hazard) {
    if(!hazard||(hazard->GetFormID()>>24)!=0xFF)return;
    const auto& data=hazard->GetHazardRuntimeData();
    auto* object=hazard->GetBaseObject();
    auto* base=data.hazard?data.hazard:(object?object->As<RE::BGSHazard>():nullptr);
    HazardSeen s;const auto position=hazard->GetPosition();s.x=position.x;s.y=position.y;s.z=position.z;
    s.radius=data.radius>0?data.radius:(base?base->data.radius:0);
    s.lifetime=data.lifetime>0?data.lifetime:(base?base->data.lifetime:0);
    s.base=base?static_cast<RE::TESForm*>(base):object;s.spell=base?base->data.spell:nullptr;s.form=hazard->GetFormID();
    s.handle=hazard->CreateRefHandle();s.when=Clock::now();
    std::lock_guard lock(seenLock);
    if(hazards.size()<kMaxHazards)hazards.push_back(s);
}
struct HazardHook {
    static void Thunk(RE::Hazard* hazard) {
        original(hazard);
        if(listening.load(std::memory_order_relaxed))RecordHazard(hazard);
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
template<bool kChain>
struct UpdateHook {
    static void Thunk(RE::Explosion* explosion,float delta) {
        original(explosion,delta);
        if(listening.load(std::memory_order_relaxed))Record(explosion,kChain);
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
void RecordHit(RE::Projectile* projectile,RE::TESObjectREFR* target,const RE::NiPoint3& position,Contact::Shot shot,bool flame) {
    const auto& p=projectile->GetProjectileRuntimeData();
    Hit h;h.x=position.x;h.y=position.y;h.z=position.z;h.projectile=projectile->GetFormID();h.base=projectile->GetProjectileBase();
    h.explosion=p.explosion;h.spell=p.spell;h.shot=shot;h.actor=target&&target->As<RE::Actor>();h.flame=flame;h.when=Clock::now();
    std::lock_guard lock(seenLock);
    if(hits.size()<kMaxHits)hits.push_back(h);
}
template<class T>
struct ImpactHook {
    static void* Thunk(RE::Projectile* projectile,RE::TESObjectREFR* target,const RE::NiPoint3& position,const RE::NiPoint3& velocity,RE::hkpCollidable* collidable,std::int32_t a6,std::uint32_t a7) {
        void* added=original(projectile,target,position,velocity,collidable,a6,a7);
        if(added&&projectile&&listening.load(std::memory_order_relaxed)) {
            constexpr auto shot=std::is_same_v<T,RE::ArrowProjectile>?Contact::Shot::Arrow:std::is_same_v<T,RE::BeamProjectile>?Contact::Shot::Beam:Contact::Shot::Other;
            RecordHit(projectile,target,position,shot,std::is_same_v<T,RE::FlameProjectile>);
        }
        return added;
    }
    static inline REL::Relocation<decltype(Thunk)> original;
    static Hook Install(const char* what) {
        REL::Relocation<std::uintptr_t> vtable{T::VTABLE[0]};
        original=vtable.write_vfunc(0xBD+Blasts::VRSlot(),Thunk);
        return {what,original.address()};
    }
};
bool Forceful(const RE::MagicItem* spell) {
    if(!spell)return false;
    for(const auto* effect:spell->effects) {
        const auto* base=effect?effect->baseEffect:nullptr;
        if(!base||!base->IsHostile())continue;
        const auto& data=base->data;
        if(data.resistVariable==RE::ActorValue::kResistFire||data.resistVariable==RE::ActorValue::kResistFrost||data.resistVariable==RE::ActorValue::kResistShock||
           data.archetype==RE::EffectArchetypes::ArchetypeID::kStagger||data.archetype==RE::EffectArchetypes::ArchetypeID::kConcussion)return true;
    }
    return false;
}
bool Fiery(const RE::MagicItem* spell) {
    if(!spell)return false;
    for(const auto* effect:spell->effects) {
        const auto* base=effect?effect->baseEffect:nullptr;
        if(base&&base->IsHostile()&&base->data.resistVariable==RE::ActorValue::kResistFire)return true;
    }
    return false;
}
struct RawSpinLock {volatile std::uint32_t owner;volatile std::uint32_t count;};
static_assert(sizeof(RawSpinLock)==sizeof(RE::BSSpinLock));
bool TryLock(RE::BSSpinLock& lock) {
    auto& raw=reinterpret_cast<RawSpinLock&>(lock);
    const std::uint32_t me=REX::W32::GetCurrentThreadId();
    _mm_lfence();
    if(raw.owner==me) {_InterlockedIncrement(reinterpret_cast<volatile long*>(&raw.count));return true;}
    for(int attempt=0;attempt<256;++attempt) {
        if(_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&raw.count),1,0)==0) {_mm_lfence();raw.owner=me;_mm_sfence();return true;}
        _mm_pause();
    }
    return false;
}
bool Ground(RE::TES* tes,float x,float y,float z,float& height,bool* onMesh=nullptr) {
    return tes&&GroundUnder(x,y,z,height,onMesh);
}
bool Plane(RE::TES* tes,float x,float y,float z,float span,float& height,float (&slope)[2]) {
    bool mesh{};
    if(!Ground(tes,x,y,z,height,&mesh))return false;
    slope[0]=slope[1]=0;
    float e{},w{},n{},s{};bool me{},mw{},mn{},ms{};
    if(Ground(tes,x+span,y,z,e,&me)&&Ground(tes,x-span,y,z,w,&mw)&&me==mesh&&mw==mesh)slope[0]=(e-w)/(2*span);
    if(Ground(tes,x,y+span,z,n,&mn)&&Ground(tes,x,y-span,z,s,&ms)&&mn==mesh&&ms==mesh)slope[1]=(n-s)/(2*span);
    return true;
}
bool UnderWater(RE::TES* tes,float x,float y,float z) {
    if(!tes)return false;
    const RE::NiPoint3 at{x,y,z};
    auto* cell=tes->GetCell(at);if(!cell)return false;
    float water{};
    return cell->GetWaterHeight(at,water)&&std::isfinite(water)&&std::abs(water)<4000000&&z<water-4;
}
void SetPlane(Contact::Wave& w,float x,float y,float ground,const float (&slope)[2]) {
    w.groundZ=ground-(slope[0]*(x-w.origin[0])+slope[1]*(y-w.origin[1]));w.slope[0]=slope[0];w.slope[1]=slope[1];
}
std::string Name(const RE::TESForm* form) {
    if(!form)return "none";
    const char* id=form->GetFormEditorID();
    const auto* file=form->GetFile(0);
    std::string text=fmt::format("{:08X}",form->GetFormID());
    if(id&&*id)text+=fmt::format(" '{}'",id);
    text+=file?fmt::format(" ({})",file->GetFilename()):std::string(" (made at run time)");
    return text;
}
std::string Model(const RE::TESForm* form) {
    const auto* model=form?form->As<RE::TESModel>():nullptr;
    const char* path=model?model->GetModel():nullptr;
    return path&&*path?std::string(path):std::string("none");
}
}
std::vector<Hook> Install() {
    std::vector<Hook> done;
    {
        REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_Explosion[0]};
        UpdateHook<false>::original=vtable.write_vfunc(0xA3+VRSlot(),UpdateHook<false>::Thunk);
        done.push_back({"Explosion::Update (0xA3)",UpdateHook<false>::original.address()});
    }
    {
        REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_ChainExplosion[0]};
        UpdateHook<true>::original=vtable.write_vfunc(0xA3+VRSlot(),UpdateHook<true>::Thunk);
        done.push_back({"ChainExplosion::Update (0xA3)",UpdateHook<true>::original.address()});
    }
    done.push_back(ImpactHook<RE::MissileProjectile>::Install("MissileProjectile::AddImpact (0xBD)"));
    done.push_back(ImpactHook<RE::GrenadeProjectile>::Install("GrenadeProjectile::AddImpact (0xBD)"));
    done.push_back(ImpactHook<RE::ArrowProjectile>::Install("ArrowProjectile::AddImpact (0xBD)"));
    done.push_back(ImpactHook<RE::BeamProjectile>::Install("BeamProjectile::AddImpact (0xBD)"));
    done.push_back(ImpactHook<RE::FlameProjectile>::Install("FlameProjectile::AddImpact (0xBD)"));
    {
        REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_Hazard[0]};
        HazardHook::original=vtable.write_vfunc(0xA2+VRSlot(),HazardHook::Thunk);
        done.push_back({"Hazard::Initialize (0xA2)",HazardHook::original.address()});
    }
    return done;
}
void Reset() {
    listening.store(false,std::memory_order_relaxed);
    {std::lock_guard lock(seenLock);seen.clear();hits.clear();hazards.clear();known.clear();}
    blasts.clear();flights.clear();carried.clear();struck.clear();flameBurns.clear();burning.clear();
}
const Stats& GetStats() {return stats;}
bool GroundPlane(float x,float y,float z,float span,float& height,float (&slope)[2]) {return Plane(RE::TES::GetSingleton(),x,y,z,span,height,slope);}
bool UnderWaterAt(float x,float y,float z) {return UnderWater(RE::TES::GetSingleton(),x,y,z);}
void Gather(float deltaSeconds,const float (&anchor)[3],float reach,const Contact::Settings& settings,std::vector<Contact::Wave>& out,std::vector<Marks::Burn>& burns) {
    const auto started=Clock::now();
    const auto index=gatherIndex.fetch_add(1,std::memory_order_relaxed)+1;
    listening.store(settings.blasts||settings.fire,std::memory_order_relaxed);
    std::vector<Seen> fresh;std::vector<Hit> freshHits;std::vector<HazardSeen> freshHazards;
    {
        std::lock_guard lock(seenLock);fresh.swap(seen);freshHits.swap(hits);freshHazards.swap(hazards);
        for(auto it=known.begin();it!=known.end();)it=it->second+120<index?known.erase(it):std::next(it);
    }
    if(!settings.blasts&&!settings.fire) {blasts.clear();flights.clear();carried.clear();struck.clear();flameBurns.clear();burning.clear();return;}
    if(!settings.fire)burning.clear();
    auto* tes=RE::TES::GetSingleton();
    const float pad=1.5f*settings.cellSize;
    auto inField=[&](float x,float y,float extra){return std::hypot(x-anchor[0],y-anchor[1])<=reach+extra;};
    const auto now=Clock::now();
    auto stale=[&](Clock::time_point when){return std::chrono::duration<double>(now-when).count()>kStaleSeconds;};
    auto startBlast=[&](float x,float y,float z,float radiusIn,float force,bool underwater,Blast& b,float& aboveGround)->const char* {
        const float strength=Contact::BlastStrength(force,settings.blastStrength);
        const float radius=std::min(radiusIn,Contact::kBlastMaxRadius);
        const auto front=Contact::FrontFor(radius);
        aboveGround=0;
        if(underwater) {++stats.underwater;return "under water";}
        if(!(radiusIn>=Contact::kBlastMinRadius)) {++stats.tiny;return "too small";}
        if(strength<=0) {++stats.weak;return "too weak";}
        if(!inField(x,y,front.reach)) {++stats.away;return "outside the field";}
        float ground=z;float slope[2]{};
        if(!Plane(tes,x,y,z,0.5f*radius,ground,slope)) {ground=z;slope[0]=slope[1]=0;}
        aboveGround=z-ground;
        const float fade=Contact::BlastHeightFade(aboveGround,radius);
        if(fade<=0) {++stats.aloft;return "too high above the ground";}
        b.x=x;b.y=y;b.groundZ=ground;b.slope[0]=slope[0];b.slope[1]=slope[1];b.strength=strength*fade;b.radius=radius;b.front=front;
        blasts.push_back(b);++stats.pressed;
        return nullptr;
    };
    auto outcome=[](const char* skipped,const Blast& b) {
        return skipped?std::string("left out: ")+skipped:fmt::format("pressing at strength {:.2f}, its front out to {:.0f} units in {:.2f} s",b.strength,b.front.reach,b.front.seconds);
    };
    auto burn=[&](float x,float y,float z,float radius,float strength,float maxAbove,std::uint64_t& counter,std::uint32_t seed)->bool {
        if(!settings.fire||strength<=0.01f||std::hypot(x-anchor[0],y-anchor[1])>0.5f*Marks::kSpan)return false;
        float ground{};
        if(!Ground(tes,x,y,z,ground)||UnderWater(tes,x,y,z))return false;
        const float above=std::max(z-ground,0.0f);
        if(above>=maxAbove)return false;
        Marks::Burn b;b.x=x;b.y=y;b.radius=radius;b.strength=strength*(1-above/maxAbove);b.seed=seed;
        burns.push_back(b);++counter;return true;
    };
    for(auto it=carried.begin();it!=carried.end();)it=std::chrono::duration<double>(now-it->when).count()>kCarriedSeconds?carried.erase(it):std::next(it);
    for(auto it=struck.begin();it!=struck.end();)it=it->second+120<index?struck.erase(it):std::next(it);
    for(auto it=flameBurns.begin();it!=flameBurns.end();)it=std::chrono::duration<double>(now-it->second).count()>2?flameBurns.erase(it):std::next(it);
    for(const auto& h:freshHits) {
        if(stale(h.when))continue;
        const bool fiery=settings.fire&&Fiery(h.spell);
        if(fiery&&h.flame&&!h.actor) {
            auto [last,first]=flameBurns.try_emplace(h.projectile,now);
            if(first||std::chrono::duration<double>(now-last->second).count()>=kFlameBurnSeconds) {last->second=now;burn(h.x,h.y,h.z,40,0.3f,48,stats.burnsFlame,h.projectile);}
        }
        const auto [entry,added]=struck.try_emplace(h.projectile,index);entry->second=index;
        if(!added)continue;
        if(auto found=flights.find(h.projectile);found!=flights.end())found->second.struck=true;
        ++stats.impacts;
        Blast b;float aboveGround=0;const char* skipped=nullptr;float force=0,radius=0;bool forceful=false;
        if(h.explosion) {
            ++stats.carried;
            carried.push_back({h.explosion->GetFormID(),h.x,h.y,h.z,now});
            force=h.explosion->data.force;radius=h.explosion->data.radius;forceful=Forceful(h.spell);
            if(force<Contact::kBlastMinForce&&forceful)force=Contact::kSpellBlastForce;
            skipped=startBlast(h.x,h.y,h.z,radius,force,UnderWater(tes,h.x,h.y,h.z),b,aboveGround);
            if(fiery)burn(h.x,h.y,h.z,0.55f*std::min(radius,Contact::kBlastMaxRadius),1.0f,std::max(0.5f*radius,64.0f),stats.burnsBlast,h.projectile);
        } else if(h.actor) skipped="struck an actor";
        else {
            float ground{};float slope[2]{};
            if(!inField(h.x,h.y,256))skipped="outside the field";
            else if(!Plane(tes,h.x,h.y,h.z,32,ground,slope))skipped="no ground loaded there";
            else if(aboveGround=h.z-ground;aboveGround>=kGroundStrike)skipped="struck something above the ground";
            else if(UnderWater(tes,h.x,h.y,h.z))skipped="under water";
            else {
                const float collision=h.base?h.base->data.collisionRadius:1.0f;
                b.x=h.x;b.y=h.y;b.groundZ=ground;b.slope[0]=slope[0];b.slope[1]=slope[1];
                b.radius=Contact::ImpactRadius(h.shot,collision);b.strength=Contact::ImpactStrength(h.shot,settings.blastStrength);b.front=Contact::FrontFor(b.radius);
                if(b.strength>0) {blasts.push_back(b);++stats.strikes;} else skipped="too weak";
                if(fiery&&!h.flame)burn(h.x,h.y,h.z,56,0.7f,kGroundStrike,stats.burnsBolt,h.projectile);
            }
        }
        stats.lastImpact=fmt::format("{} {:08X} base {}: {}",h.shot==Contact::Shot::Arrow?"arrow":h.shot==Contact::Shot::Beam?"beam":"projectile",h.projectile,Name(h.base),outcome(skipped,b));
        if(impactLines>0&&inField(h.x,h.y,256)) {
            --impactLines;
            SKSE::log::info("NMN blasts: impact of {} {:08X}, base {}, spell {}, carrying explosion {} (force {:.0f}{}, radius {:.0f}), at ({:.0f}, {:.0f}, {:.0f}), {:.0f} above the ground{}: {}",
                h.shot==Contact::Shot::Arrow?"arrow":h.shot==Contact::Shot::Beam?"beam":"projectile",h.projectile,Name(h.base),Name(h.spell),Name(h.explosion),force,
                h.explosion&&forceful&&h.explosion->data.force<Contact::kBlastMinForce?" taken from the spell":"",radius,h.x,h.y,h.z,aboveGround,h.actor?", struck an actor":"",outcome(skipped,b));
            if(!impactLines)SKSE::log::info("NMN blasts: further impact lines left out until the next game start");
        }
    }
    for(const auto& s:fresh) {
        if(stale(s.when))continue;
        ++stats.explosions;
        const char* skipped=nullptr;float aboveGround=0;Blast b;
        for(const auto& c:carried)if(c.base==s.base&&std::hypot(c.x-s.x,c.y-s.y)<kCarriedDistance&&std::abs(c.z-s.z)<kCarriedDistance) {skipped="its projectile's impact already pressed";break;}
        if(skipped)++stats.fromImpacts;
        else {
            skipped=startBlast(s.x,s.y,s.z,s.radius,s.force,s.underwater,b,aboveGround);
            if(!s.underwater&&Fiery(s.spell))burn(s.x,s.y,s.z,0.55f*std::min(s.radius,Contact::kBlastMaxRadius),0.9f,std::max(0.5f*s.radius,64.0f),stats.burnsExplosion,s.form);
        }
        stats.lastExplosion=fmt::format("ref {:08X} base {}: force {:.0f}, radius {:.0f}, {:.0f} units above the ground, {}",s.form,Name(s.baseForm),s.force,s.radius,aboveGround,outcome(skipped,b));
        if(explosionLines>0&&inField(s.x,s.y,s.radius)) {
            --explosionLines;
            SKSE::log::info("NMN blasts: {}explosion {:08X}, base {} (model {}), spell {}: force {:.0f}, radius {:.0f}, at ({:.0f}, {:.0f}, {:.0f}){}, {:.0f} above the ground: {}",
                s.chain?"chain ":"",s.form,Name(s.baseForm),Model(s.baseForm),Name(s.spell),s.force,s.radius,s.x,s.y,s.z,s.underwater?", under water":"",aboveGround,outcome(skipped,b));
            if(!explosionLines)SKSE::log::info("NMN blasts: further explosion lines left out until the next game start");
        }
    }
    for(const auto& h:freshHazards) {
        if(stale(h.when))continue;
        ++stats.hazards;
        const bool fiery=settings.fire&&Fiery(h.spell)&&h.radius>0;
        if(fiery&&burning.size()<kMaxHazards) {
            ++stats.fireHazards;
            const double lifetime=std::clamp(h.lifetime>0?static_cast<double>(h.lifetime):30.0,1.0,kHazardMaxSeconds);
            burning.push_back({h.handle,h.x,h.y,h.z,h.radius,lifetime,now,now-std::chrono::seconds(1),h.form});
        }
        if(hazardLines>0&&inField(h.x,h.y,h.radius)) {
            --hazardLines;
            SKSE::log::info("NMN blasts: hazard {:08X}, base {}, spell {}: radius {:.0f}, lifetime {:.1f} s, at ({:.0f}, {:.0f}, {:.0f}): {}",
                h.form,Name(h.base),Name(h.spell),h.radius,h.lifetime,h.x,h.y,h.z,fiery?"burns round it while it lasts":"not fire, left alone");
            if(!hazardLines)SKSE::log::info("NMN blasts: further hazard lines left out until the next game start");
        }
    }
    for(auto it=burning.begin();it!=burning.end();) {
        const auto ref=it->handle.get();
        if(std::chrono::duration<double>(now-it->started).count()>it->lifetime||!ref||ref->IsMarkedForDeletion()||ref->IsDisabled()) {it=burning.erase(it);continue;}
        if(std::chrono::duration<double>(now-it->lastBurn).count()>=kHazardBurnSeconds) {
            it->lastBurn=now;
            burn(it->x,it->y,it->z,std::clamp(0.9f*it->radius,Marks::kMinBurnRadius,384.0f),0.2f,std::max(it->radius,64.0f),stats.burnsHazard,it->form);
        }
        ++it;
    }
    std::vector<Contact::Wave> coneWaves,downwash,wakes;
    if(auto* manager=RE::Projectile::Manager::GetSingleton()) {
        std::vector<RE::ProjectileHandle> handles;
        if(TryLock(manager->projectileLock)) {
            for(const auto* list:{&manager->unlimited,&manager->limited,&manager->pending})for(const auto& handle:*list)handles.push_back(handle);
            manager->projectileLock.Unlock();
        } else ++stats.listsBusy;
        for(const auto& handle:handles) {
            const auto ref=handle.get();auto* projectile=ref.get();
            if(!projectile)continue;
            const auto type=projectile->GetFormType();
            const bool cone=type==RE::FormType::ProjectileCone,arrow=type==RE::FormType::ProjectileArrow,beam=type==RE::FormType::ProjectileBeam;
            const bool bolt=type==RE::FormType::ProjectileMissile||type==RE::FormType::ProjectileGrenade;
            if(!cone&&!arrow&&!beam&&!bolt)continue;
            const auto& p=projectile->GetProjectileRuntimeData();
            if(p.flags.any(RE::Projectile::Flags::kDestroyed))continue;
            const auto id=projectile->GetFormID();
            auto entry=flights.find(id);const bool first=entry==flights.end();
            auto& tracked=first?flights.emplace(id,Flight{}).first->second:entry->second;
            tracked.gather=index;
            auto* base=projectile->GetProjectileBase();
            const auto position=projectile->GetPosition();
            if(cone) {
                const float force=base?base->data.force:0;
                const float strength=Contact::ConeStrength(force,settings.blastStrength);
                if(first) {++stats.cones;if(strength<=0)++stats.conesWeak;}
                if(strength<=0)continue;
                const auto& c=static_cast<RE::ConeProjectile*>(projectile)->GetConeRuntimeData();
                const float dx=position.x-c.origin.x,dy=position.y-c.origin.y,along=std::hypot(dx,dy);
                float axis[2]{};
                if(along>1) {axis[0]=dx/along;axis[1]=dy/along;}
                else {
                    const float vx=p.linearVelocity.x,vy=p.linearVelocity.y,speed=std::hypot(vx,vy);
                    if(speed<1)continue;
                    axis[0]=vx/speed;axis[1]=vy/speed;
                }
                const float travelled=position.GetDistance(c.origin);
                const float radius=c.initialCollisionSphereRadius+travelled*c.coneAngleTangent;
                float ground=position.z;float slope[2]{};
                if(!Plane(tes,position.x,position.y,position.z,128,ground,slope)) {ground=position.z-radius;slope[0]=slope[1]=0;}
                const float fade=Contact::ConeHeightFade(position.z-radius-ground,radius);
                const float range=std::min(p.range>0?p.range:(base?base->data.range:2048.0f),4096.0f);
                if(!tracked.counted) {
                    tracked.counted=true;++stats.conesPressed;
                    stats.lastCone=fmt::format("ref {:08X} base {}: force {:.0f}, strength {:.2f}, cone tangent {:.3f}, start radius {:.0f}, range {:.0f}, speed {:.0f}",
                        id,Name(base),force,strength,c.coneAngleTangent,c.initialCollisionSphereRadius,range,base?base->data.speed:0);
                }
                if(fade>0&&settings.fire&&along-tracked.burnAlong>=0.5f*radius&&Fiery(p.spell)) {
                    if(burn(position.x,position.y,ground,std::min(radius,384.0f),0.6f*fade,1,stats.burnsBreath,id))tracked.burnAlong=along;
                }
                if(fade>0) {
                    Contact::Wave w;w.origin[0]=c.origin.x;w.origin[1]=c.origin.y;SetPlane(w,position.x,position.y,ground,slope);
                    w.strength=strength*fade;w.band[0]=std::max(tracked.along-pad,0.0f);w.band[1]=along;
                    w.axis[0]=axis[0];w.axis[1]=axis[1];w.width=c.initialCollisionSphereRadius;w.spread=c.coneAngleTangent;
                    w.fade[0]=0.5f*range;w.fade[1]=range;
                    w.keep=settings.shoutTrailHeight;
                    coneWaves.push_back(w);
                }
                tracked.along=along;
                continue;
            }
            const float collision=base?base->data.collisionRadius:1.0f;
            if(!p.impacts.empty())tracked.struck=true;
            if(!first&&!tracked.struck&&!beam&&inField(position.x,position.y,256)) {
                const float dx=position.x-tracked.x,dy=position.y-tracked.y,moved=std::hypot(dx,dy);
                float ground{};float slope[2]{};
                if(moved>1&&moved<4096&&Plane(tes,position.x,position.y,position.z,64,ground,slope)) {
                    const float radius=Contact::WakeRadius(arrow,collision);
                    const float strength=Contact::WakeStrength(arrow,std::min(position.z,tracked.z)-radius-ground,settings.blastStrength);
                    if(strength>0.02f) {
                        auto w=Contact::Capsule(tracked.x,tracked.y,position.x,position.y,radius,strength);
                        SetPlane(w,position.x,position.y,ground,slope);
                        wakes.push_back(w);++stats.wakes;
                    }
                }
            }
            tracked.x=position.x;tracked.y=position.y;tracked.z=position.z;
        }
    }
    for(auto it=flights.begin();it!=flights.end();)it=it->second.gather!=index?flights.erase(it):std::next(it);
    if(auto* lists=RE::ProcessLists::GetSingleton()) {
        for(auto& handle:lists->highActorHandles) {
            const auto actor=handle.get();
            auto* state=actor?actor->AsActorState():nullptr;
            if(!state||!state->IsFlying())continue;
            const auto position=actor->GetPosition();
            if(!inField(position.x,position.y,Contact::kDownwashRadius))continue;
            float ground{};float slope[2]{};
            if(!Plane(tes,position.x,position.y,position.z,0.5f*Contact::kDownwashRadius,ground,slope))continue;
            const float altitude=position.z-ground;
            const float strength=Contact::DownwashStrength(state->GetFlyState()==RE::FLY_STATE::kCruising,altitude,settings.blastStrength);
            if(strength<=0.02f)continue;
            Contact::Wave w;w.origin[0]=position.x;w.origin[1]=position.y;SetPlane(w,position.x,position.y,ground,slope);
            w.strength=strength;w.band[0]=0;w.band[1]=Contact::kDownwashRadius;w.fade[0]=0.25f*Contact::kDownwashRadius;w.fade[1]=Contact::kDownwashRadius;
            downwash.push_back(w);++stats.downwash;
            stats.lastDownwash=fmt::format("ref {:08X}, fly state {}, {:.0f} units up, strength {:.2f}",actor->GetFormID(),static_cast<unsigned>(state->GetFlyState()),altitude,strength);
        }
    }
    if(!settings.blasts) {blasts.clear();coneWaves.clear();downwash.clear();wakes.clear();}
    const float trail=settings.blastTrails?1.0f:0.0f;
    auto emit=[&](const Contact::Wave& wave) {
        if(out.size()>=Contact::kMaxWaves) {++stats.dropped;return;}
        out.push_back(wave);out.back().trail=trail;++stats.waves;
    };
    for(auto it=blasts.begin();it!=blasts.end();) {
        auto& b=*it;
        b.age+=std::max(deltaSeconds,0.0f);
        const float to=Contact::FrontAt(b.front,b.age);
        Contact::Wave w;w.origin[0]=b.x;w.origin[1]=b.y;w.groundZ=b.groundZ;w.strength=b.strength;w.slope[0]=b.slope[0];w.slope[1]=b.slope[1];
        w.band[0]=std::max(b.swept-pad,0.0f);w.band[1]=to;w.fade[0]=0.5f*b.radius;w.fade[1]=b.front.reach;
        emit(w);b.swept=to;
        it=b.swept>=b.front.reach-1e-3f?blasts.erase(it):std::next(it);
    }
    for(const auto* list:{&coneWaves,&downwash,&wakes})for(const auto& w:*list)emit(w);
    const double ms=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
    stats.gatherMs+=ms;stats.worstMs=std::max(stats.worstMs,ms);++stats.gathers;
}
}
