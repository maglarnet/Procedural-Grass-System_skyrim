// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarTerrainCache.h"
#include "GrassWorld.h"
#include <cstddef>
#include <vector>

namespace NMN::Grass {
struct FarPlacementSettings {
    float innerRadius=8000,outerRadius=16000,spacing=64;
    unsigned maxCandidates=262144;
};
struct FarPlacementStats {
    unsigned grid{},outsideRing{},missingTerrain{},grassMask{},waterUnknown{},submerged{},slope{},accepted{};
    unsigned ruleDensity{};
    unsigned paintShare{};
    bool invalidSettings{},capacityReached{};
};
struct FarPlacementResult {std::vector<Root> roots;FarPlacementStats stats;};
FarPlacementResult BuildFarCandidates(const FarTerrainCache& cache,Vec3 center,const FarPlacementSettings& settings);
struct FarThinning {std::size_t removed{};float fullDistance{};float keepScale{};bool active{};};
FarThinning ThinFarCandidates(std::vector<Root>& roots,std::size_t limit,Vec3 center,float fullDistance);
float FarKeepProbability(const FarThinning& thinning,float distance);
inline constexpr float kFarInnerSpacing=40;
}
