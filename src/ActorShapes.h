// SPDX-License-Identifier: GPL-3.0-only
// Modifications Copyright (c) 2026 NearMidnightNow (NMN).
// Adapted from Community Shaders src/Utils/ActorUtils.h (GPLv3).
#pragma once
namespace NMN::Grass::ActorShapes {
bool GetBound(RE::bhkNiCollisionObject* object,RE::NiPoint3& centre,float& radius);
bool ExtractRadius(const RE::hkpShape* shape,float& radius);
}
