// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace NMN::Grass {
struct PlantVertex {float position[3]{},normal[3]{},color[3]{};float translucency{},branch{},flutter{},phase{},foliage{};float surface[2]{0.125f,0.125f};};
static_assert(sizeof(PlantVertex)==64);
inline constexpr unsigned kPlantTriangles[3]{1024,256,64};
inline constexpr unsigned kMaxPlantVariants=4;
struct PlantAsset {
    std::string id,name,author,license;
    float height{},radius{};
    float scaleMin=1,scaleMax=1,tiltMaxDegrees=0,hueJitter=0,valueJitter=0;
    float stiffness=1,branchAmplitude=0,flutterAmplitude=0,flutterFrequency=1,foldLimitDegrees=80;
    float windScale=1,pressSquash=0;
    float farColor[3]{};float farCoverage{};
    float bitsColor[3]{};
    float bloom{};
    std::string texture;float alpha=0.5f;
    bool Textured() const {return !texture.empty();}
    std::vector<std::array<std::vector<PlantVertex>,3>> variants;
    unsigned Triangles(unsigned lod) const {unsigned most=0;for(const auto& v:variants)most=std::max<unsigned>(most,static_cast<unsigned>(v[lod].size()/3));return most;}
};
bool ReadPlant(std::string_view json,PlantAsset& out,std::string& error);
bool ValidPlantId(std::string_view id);
bool ValidTexturePath(std::string_view path);
struct alignas(16) PlantRow {float shape[4]{},motion[4]{},instance[4]{},extra[4]{};std::uint32_t ranges[24]{};float bloom[4]{};};
static_assert(sizeof(PlantRow)==176);
struct PlantSet {
    std::vector<PlantAsset> plants;
    std::vector<PlantVertex> vertices;
    std::vector<PlantRow> rows;
    std::uint64_t revision{};
    bool Empty() const {return plants.empty();}
    unsigned Variants(std::size_t plant) const {return static_cast<unsigned>(rows[plant].shape[2]+0.5f);}
    unsigned Triangles(std::size_t plant,unsigned lod) const {unsigned most=0;for(unsigned v=0;v<Variants(plant);++v)most=std::max(most,rows[plant].ranges[(v*3+lod)*2+1]/3);return most;}
};
PlantSet BuildPlantSet(std::vector<PlantAsset> plants,std::uint64_t revision,float stiffness=1);
}
