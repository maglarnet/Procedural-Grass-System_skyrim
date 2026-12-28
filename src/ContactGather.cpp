// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include "ContactGather.h"
#include "ActorShapes.h"
#include "Blasts.h"
#include "Landings.h"
#include "Swings.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_set>
namespace NMN::Grass {
namespace {
enum class Kind {Living,Corpse,Item};
constexpr std::size_t kMaxCorpses=128,kMaxItems=128;
constexpr float kMaxMotion=48;
double Since(std::chrono::steady_clock::time_point started) {return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
bool IsItem(RE::TESObjectREFR* ref) {
    const auto* base=ref?ref->GetBaseObject():nullptr;if(!base)return false;
    switch(base->GetFormType()) {
    case RE::FormType::Weapon:case RE::FormType::Armor:case RE::FormType::Ammo:case RE::FormType::Book:case RE::FormType::Misc:
    case RE::FormType::Ingredient:case RE::FormType::AlchemyItem:case RE::FormType::SoulGem:case RE::FormType::Scroll:case RE::FormType::KeyMaster:return true;
    default:return false;
    }
}
bool Usable(RE::TESObjectREFR* ref) {return ref&&ref->Is3DLoaded()&&!ref->IsDisabled()&&!ref->IsMarkedForDeletion();}
template<class Visitor> bool VisitCollision(RE::NiAVObject* object,Visitor& visitor,unsigned depth=0) {
    if(!object||depth>64)return false;
    auto* collision=static_cast<RE::bhkNiCollisionObject*>(object->collisionObject.get());
    if(collision&&visitor(collision))return true;
    if(auto* node=object->AsNode())for(auto& child:node->GetChildren())if(VisitCollision(child.get(),visitor,depth+1))return true;
    return false;
}
struct Candidate {RE::NiPointer<RE::TESObjectREFR> ref;Kind kind{Kind::Living};float distanceSq{};};
}
void ContactGather::Reset() {motion_.clear();corpses_.clear();items_.clear();scanned_=false;scanTimer_=0;Blasts::Reset();Swings::Reset();Landings::Reset();}
Contact::Snapshot ContactGather::Gather(float deltaSeconds,const Contact::Settings& settings) {
    const auto started=std::chrono::steady_clock::now();
    Contact::Snapshot next;
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* cell=player?player->GetParentCell():nullptr;
    if(!player||!player->Is3DLoaded()||!cell||cell->IsInteriorCell())return next;
    ++frame_;
    const auto anchor=player->GetPosition();
    const float range=Contact::LayoutFor(settings.range,settings.cellSize).Reach()*0.95f,rangeSq=range*range;
    scanTimer_-=deltaSeconds;
    if(!scanned_||scanTimer_<=0) {
        const auto scanning=std::chrono::steady_clock::now();
        corpses_.clear();items_.clear();
        if(auto* tes=RE::TES::GetSingleton();tes&&(settings.corpses||settings.items)) {
            tes->ForEachReferenceInRange(player,range,[&](RE::TESObjectREFR* ref)->RE::BSContainer::ForEachResult {
                if(!Usable(ref))return RE::BSContainer::ForEachResult::kContinue;
                if(auto* actor=ref->As<RE::Actor>()) {if(settings.corpses&&actor->IsDead()&&corpses_.size()<kMaxCorpses)corpses_.push_back(ref->CreateRefHandle());}
                else if(settings.items&&items_.size()<kMaxItems&&IsItem(ref))items_.push_back(ref->CreateRefHandle());
                return corpses_.size()>=kMaxCorpses&&items_.size()>=kMaxItems?RE::BSContainer::ForEachResult::kStop:RE::BSContainer::ForEachResult::kContinue;
            });
        }
        scanTimer_=settings.scanSeconds;scanned_=true;
        stats_.worstScanMs=std::max(stats_.worstScanMs,Since(scanning));++stats_.scans;
    }
    std::vector<Candidate> candidates;std::unordered_set<std::uint32_t> seen;
    candidates.reserve(64+corpses_.size()+items_.size());
    auto addActor=[&](RE::NiPointer<RE::TESObjectREFR> ref) {
        auto* actor=ref?ref->As<RE::Actor>():nullptr;
        if(!actor||!Usable(actor)||actor->IsOnMount()||!seen.insert(actor->GetFormID()).second)return;
        const Kind kind=actor->IsDead()?Kind::Corpse:Kind::Living;
        if(kind==Kind::Corpse&&!settings.corpses)return;
        const float distanceSq=anchor.GetSquaredDistance(actor->GetPosition());
        if(distanceSq<=rangeSq)candidates.push_back({std::move(ref),kind,distanceSq});
    };
    if(auto* lists=RE::ProcessLists::GetSingleton())for(auto& handle:lists->highActorHandles) {auto actor=handle.get();addActor(RE::NiPointer<RE::TESObjectREFR>(actor.get()));}
    addActor(RE::NiPointer<RE::TESObjectREFR>(player));
    for(const auto& handle:corpses_)addActor(handle.get());
    if(settings.items)for(const auto& handle:items_) {
        auto ref=handle.get();
        if(!Usable(ref.get())||!seen.insert(ref->GetFormID()).second)continue;
        const float distanceSq=anchor.GetSquaredDistance(ref->GetPosition());
        if(distanceSq<=rangeSq)candidates.push_back({std::move(ref),Kind::Item,distanceSq});
    }
    std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){return a.distanceSq<b.distanceSq;});
    next.deltaSeconds=deltaSeconds;next.anchor[0]=anchor.x;next.anchor[1]=anchor.y;next.anchor[2]=anchor.z;
    swingBodies_.clear();swingShapes_.clear();
    Swings::Gather(next.anchor,settings,deltaSeconds,next.cuts,swingBodies_,swingShapes_);
    Landings::Gather(deltaSeconds,next.anchor,range,settings,next.waves);
    Blasts::Gather(deltaSeconds,next.anchor,range,settings,next.waves,next.burns);
    next.bodies.reserve(Contact::kMaxBoxes);next.shapes.reserve(512);
    unsigned living=0,corpses=0,items=0;
    for(const auto& candidate:candidates) {
        if(next.bodies.size()>=Contact::kMaxBoxes||next.shapes.size()>=Contact::kMaxShapes)break;
        auto* ref=candidate.ref.get();auto* root=ref?ref->Get3D(false):nullptr;
        if(!root)continue;
        const auto position=ref->GetPosition();
        const float distance=std::sqrt(candidate.distanceSq),feetZ=position.z;
        const bool isLiving=candidate.kind==Kind::Living;
        const auto first=static_cast<std::uint32_t>(next.shapes.size());
        float lowest=std::numeric_limits<float>::max();
        const bool pushing=isLiving&&settings.push>0;
        pushOnly_.clear();
        auto visitor=[&](RE::bhkNiCollisionObject* collision)->bool {
            if(next.shapes.size()>=Contact::kMaxShapes)return true;
            RE::NiPoint3 centre;float radius=0;
            if(!ActorShapes::GetBound(collision,centre,radius)||!(radius>0))return false;
            if(radius<distance*0.001f)return false;
            if(isLiving&&centre.z-radius>feetZ+settings.shapeReach) {
                if(pushing&&centre.z-radius<=feetZ+Contact::kPushHeight)pushOnly_.push_back({centre.x,centre.y,centre.z,radius});
                return false;
            }
            lowest=std::min(lowest,centre.z-radius);
            next.shapes.push_back({centre.x,centre.y,centre.z,radius});
            return false;
        };
        VisitCollision(root,visitor);
        auto count=static_cast<std::uint32_t>(next.shapes.size())-first;
        if(!count)continue;
        std::sort(next.shapes.begin()+first,next.shapes.end(),[](const Contact::Shape& a,const Contact::Shape& b){return a.radius>b.radius;});
        if(count>Contact::kMaxShapesPerBox) {next.shapes.resize(first+Contact::kMaxShapesPerBox);count=Contact::kMaxShapesPerBox;}
        Contact::Body body;body.first=first;body.count=count;
        if(!pushOnly_.empty()) {
            std::sort(pushOnly_.begin(),pushOnly_.end(),[](const Contact::Shape& a,const Contact::Shape& b){return a.radius>b.radius;});
            const auto room=Contact::kMaxShapes-std::min<std::size_t>(next.shapes.size(),Contact::kMaxShapes);
            const auto kept=static_cast<std::uint32_t>(std::min<std::size_t>({pushOnly_.size(),std::size_t{Contact::kMaxPushShapesPerBox},room}));
            next.shapes.insert(next.shapes.end(),pushOnly_.begin(),pushOnly_.begin()+kept);body.pushCount=kept;
        }
        body.groundZ=isLiving?feetZ:lowest;
        body.widthScale=candidate.kind==Kind::Corpse?settings.corpseWidthScale:settings.widthScale;
        body.footprintCap=candidate.kind==Kind::Corpse?settings.corpseFootprintCap:settings.footprintCap;
        body.lay=isLiving?1.0f:settings.restingLay;
        body.living=isLiving;
        if(auto* actor=isLiving?ref->As<RE::Actor>():nullptr) {
            RE::NiPoint3 v{};actor->GetLinearVelocity(v);
            if(std::isfinite(v.x)&&std::isfinite(v.y)) {body.velocity[0]=v.x;body.velocity[1]=v.y;}
        }
        if(candidate.kind!=Kind::Corpse) {
            const auto id=ref->GetFormID();
            if(const auto previous=motion_.find(id);previous!=motion_.end()) {
                const float dx=position.x-previous->second.x,dy=position.y-previous->second.y;
                if(dx*dx+dy*dy<=kMaxMotion*kMaxMotion) {body.motion[0]=dx;body.motion[1]=dy;}
            }
            motion_[id]={position.x,position.y,frame_};
        }
        next.bodies.push_back(body);
        (candidate.kind==Kind::Living?living:candidate.kind==Kind::Corpse?corpses:items)++;
    }
    for(auto body:swingBodies_) {
        if(next.bodies.size()>=Contact::kMaxBoxes||next.shapes.size()+body.pushCount>Contact::kMaxShapes)break;
        const auto first=static_cast<std::uint32_t>(next.shapes.size());
        next.shapes.insert(next.shapes.end(),swingShapes_.begin()+body.first,swingShapes_.begin()+body.first+body.pushCount);
        body.first=first;next.bodies.push_back(body);
    }
    for(auto it=motion_.begin();it!=motion_.end();)it=it->second.frame+120<frame_?motion_.erase(it):std::next(it);
    next.id=nextId_++;
    stats_.living=living;stats_.corpses=corpses;stats_.items=items;stats_.shapes=static_cast<unsigned>(next.shapes.size());
    const double ms=Since(started);stats_.gatherMs+=ms;stats_.worstGatherMs=std::max(stats_.worstGatherMs,ms);++stats_.gathers;
    return next;
}
}
