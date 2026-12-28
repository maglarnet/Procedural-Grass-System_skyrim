// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarSource.h"
#include <cstdint>
#include <vector>
namespace NMN::Grass {
struct GroundMap {
    static constexpr unsigned kSize=2048,kCells=kSize/32;
    static constexpr float kTexel=128,kHeightRange=65536;
    int originX{},originY{};
    std::vector<std::uint32_t> texels;
    std::vector<std::uint8_t> mixes;
    unsigned cells{},grassCells{};
    static std::uint32_t Pack(float height,float weight);
    static float Height(std::uint32_t texel);
    static float Weight(std::uint32_t texel);
};
GroundMap BuildGroundMap(const FarSource& source,int originX,int originY);
}
