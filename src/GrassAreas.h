// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassSpecies.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
namespace NMN::Grass {
using AreaOutline=std::vector<float>;
inline double OutlineSize(const AreaOutline& outline) {
    double twice=0;const std::size_t points=outline.size()/2;
    for(std::size_t i=0;i<points;++i) {const auto next=(i+1)%points;twice+=static_cast<double>(outline[2*i])*outline[2*next+1]-static_cast<double>(outline[2*next])*outline[2*i+1];}
    return (twice<0?-twice:twice)/2;
}
inline constexpr unsigned kMaxAreas=64;
class AreaShape {
public:
    static constexpr float kCell=4096;
    AreaShape(std::vector<AreaOutline> outlines,float blend,float reach);
    bool Inside(float x,float y) const;
    float Membership(float x,float y) const;
    int Standing(float x,float y) const;
    int CellStanding(std::int32_t cellX,std::int32_t cellY) const;
    float Blend() const {return blend_;}
    bool Empty() const {return outlines_.empty();}
    std::size_t Outlines() const {return outlines_.size();}
    std::size_t BorderEdges() const {return boundary_.size();}
    std::size_t CellsInside() const;
private:
    struct Edge {float ax,ay,bx,by;};
    struct Box {float x0,y0,x1,y1;};
    int Index(std::int32_t cellX,std::int32_t cellY) const;
    std::vector<AreaOutline> outlines_;std::vector<Box> boxes_;std::vector<Edge> boundary_;
    float blend_{},reach_{};
    std::int32_t cellX0_{},cellY0_{},cellsX_{},cellsY_{};
    std::vector<std::int8_t> standing_,uniform_;
    std::vector<std::vector<std::uint32_t>> near_;
};
struct WorldAreas {std::vector<std::shared_ptr<const AreaShape>> sections;float units=600;};
bool AreaHolds(const AreaShape& shape,unsigned section,float x,float y,float units);
std::uint64_t AreasAt(const WorldAreas* areas,float x,float y);
}
