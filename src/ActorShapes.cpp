// SPDX-License-Identifier: GPL-3.0-only
// Modifications Copyright (c) 2026 NearMidnightNow (NMN).
// Adapted from Community Shaders src/Utils/ActorUtils.cpp (GPLv3).
#include <RE/Skyrim.h>
#include "ActorShapes.h"
#include "CollisionRadius.h"
#include <xmmintrin.h>
namespace NMN::Grass::ActorShapes {
bool GetBound(RE::bhkNiCollisionObject* object,RE::NiPoint3& centre,float& radius) {
    if(!object)return false;
    auto* rigid=object->body.get()?object->body.get()->AsBhkRigidBody():nullptr;
    if(!rigid)return false;
    auto* hkpRigid=skyrim_cast<RE::hkpRigidBody*>(rigid->referencedObject.get());
    if(!hkpRigid)return false;
    if(skyrim_cast<RE::hkpListShape*>(hkpRigid))return false;
    RE::hkVector4 massCentre;rigid->GetCenterOfMassWorld(massCentre);
    float components[4];_mm_storeu_ps(components,massCentre.quad);
    centre=RE::NiPoint3(components[0],components[1],components[2])*RE::bhkWorld::GetWorldScaleInverse();
    return ExtractRadius(hkpRigid->collidable.GetShape(),radius);
}
bool ExtractRadius(const RE::hkpShape* shape,float& radius) {
    if(!shape)return false;
    const auto project=[shape](float x,float y,float z) {return shape->GetMaximumProjection(RE::hkVector4{x,y,z,0.0f})*RE::bhkWorld::GetWorldScaleInverse();};
    CollisionRadius::Kind kind=CollisionRadius::Kind::Other;
    switch(shape->type) {
    case RE::hkpShapeType::kSphere: kind=CollisionRadius::Kind::Sphere;break;
    case RE::hkpShapeType::kCapsule: kind=CollisionRadius::Kind::Capsule;break;
    case RE::hkpShapeType::kBox: kind=CollisionRadius::Kind::Box;break;
    case RE::hkpShapeType::kCylinder: kind=CollisionRadius::Kind::Cylinder;break;
    default: break;
    }
    radius=CollisionRadius::Evaluate(kind,project);
    return true;
}
}
