// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarGroundMap.h"
#include "FarPlacement.h"
#include "FarSource.h"
#include "GrassWorld.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace NMN::Grass {
struct FarPublication {Snapshot snapshot;std::size_t roots{},tiles{};FarThinning thinning;bool validated{};};
void UpdateFarRegion(Vec3 player,std::uint64_t worldspace,const std::function<std::optional<FarSourceRequest>()>& makeRequest,const Limits& farLimits,bool groundMap);
std::optional<FarPublication> TakeFarPublication();
inline constexpr int kGroundRecentreCells=8;
std::optional<GroundMap> TakeFarGround();
void ResetFarRegion(bool keepSource);
}
