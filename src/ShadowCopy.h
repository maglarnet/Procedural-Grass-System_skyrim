// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <span>
namespace NMN::Grass {
// How much of the sun's shadow map has to be copied before the grass reads it.
// The plugin only ever draws into the first cascade (the grass's own casters), so only that one has to be kept as the game left it.
enum class ShadowCopy : std::uint8_t {None,First,All};
struct ShadowMapUse {
    bool casters{};      // the grass draws its own shadows into the map after this
    bool otherReaders{}; // something samples every cascade from one map (plants and tree cards)
    std::uint32_t viewSlices{};
};
// `slices[i]` is cascade i's place in the game's own view; a shader can read that view directly only when the two counts run alike.
inline ShadowCopy PlanShadowCopy(const ShadowMapUse& use,std::span<const std::uint32_t> slices) {
    if(slices.empty()||use.viewSlices<slices.size())return ShadowCopy::All;
    for(std::uint32_t i=0;i<slices.size();++i)if(slices[i]!=i)return ShadowCopy::All;
    if(!use.casters)return ShadowCopy::None;
    return use.otherReaders||slices.size()<2?ShadowCopy::All:ShadowCopy::First;
}
}
