// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassSpecies.h"
#include <array>
#include <memory>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace NMN::Grass {
inline constexpr unsigned FarLatticeSide=33;
inline constexpr unsigned FarLatticeSamples=FarLatticeSide*FarLatticeSide;
inline constexpr unsigned FarGrassQuadrantSide=17;
inline constexpr unsigned FarGrassSamples=4*FarGrassQuadrantSide*FarGrassQuadrantSide;
inline constexpr unsigned FarCacheHeaderBytes=64;
inline constexpr unsigned FarCacheCellBytes=16+FarLatticeSamples*4+FarGrassSamples;

inline constexpr std::array<std::uint8_t,FarGrassSamples> kFullGrassDensity=[] {std::array<std::uint8_t,FarGrassSamples> a{};for(auto& v:a)v=255;return a;}();
struct FarTerrainCell {
    std::int32_t x{},y{};
    float waterHeight{};
    bool hasWater{};
    std::array<float,FarLatticeSamples> heights{};
    std::array<std::uint8_t,FarGrassSamples> grassWeight{};
    std::array<std::uint8_t,FarGrassSamples> grassDensity=kFullGrassDensity;
    std::vector<std::uint8_t> mix;
};
struct FarTerrainSample {float height{},grassWeight{},waterHeight{};bool hasWater{};float grassDensity=1;std::uint8_t mix{};};

class FarTerrainCache {
public:
    std::uint32_t worldspace{};
    std::array<std::uint8_t,32> fingerprint{};
    std::vector<FarTerrainCell> cells;
    std::shared_ptr<const MixTable> mixes;MixPatches patches;
    const FarTerrainCell* Find(std::int32_t x,std::int32_t y) const;
    std::optional<FarTerrainSample> Sample(float worldX,float worldY) const;
};

bool DecodeFarTerrainCache(std::span<const std::uint8_t> bytes,std::uint32_t expectedWorldspace,
    const std::array<std::uint8_t,32>& expectedFingerprint,FarTerrainCache& output,std::string& error);
}
