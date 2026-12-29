// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include "Density.h"
#include "SceneTops.h"
#include "GrassSpecies.h"
#include "GrassAreas.h"
#include "GrassRules.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
namespace NMN::Grass {
struct GroundRule {float density=1;std::uint8_t mix=0;};
struct MeshRule {std::string pattern;float density{};std::uint8_t mix=0;bool snow{};std::vector<std::pair<std::uint8_t,GroundRule>> areas;};
struct GroundDensityTable {
    std::unordered_map<const void*,GroundRule> textures;MixTable mixes{MainLookOnly()};MixPatches patches;std::vector<MeshRule> meshes;bool listMeshTextures{};bool seasons{};
    float meshEdge=48;
    float meshLeastUp=0.70710678f;
    std::vector<const void*> seasonsMaterials;bool seasonsWinter{};std::vector<std::string> seasonsSnowWorlds;
    std::vector<std::unordered_map<const void*,GroundRule>> areaTextures;
    std::unordered_map<std::uint64_t,std::shared_ptr<const WorldAreas>> areaWorlds;
    bool cityMeshesOnly=true;
    std::vector<BlacklistEntry> meshBlacklist;
};
void SetGroundDensity(std::shared_ptr<const GroundDensityTable> table);
bool MeshBlacklisted(std::string_view model,const FormName& object,const FormName& base);
bool MeshBlacklistSet();
std::uint64_t GroundAreasAt(std::uint64_t worldspace,float x,float y);
bool MeshRulesActive();
bool CityMeshesOnly(std::uint64_t worldspace);
std::uint8_t MeshRuleOf(std::string_view path,bool snow=false);
bool SeasonsOnMeshes();
bool SeasonsSnowMaterial(const void* material);
bool SeasonsSnowsHere();
bool MeshTexturesWanted();
inline constexpr float kGroundAbove=32;
void UseSceneTops(const SceneTops* tops);
bool GroundUnder(float x,float y,float z,float& height,bool* onMesh=nullptr);
GroundPatch SampleGroundPatch(const Root& root,float radius,std::uint64_t worldspace,const SceneTops* tops=nullptr);
enum class CaptureMode {Off,Answer,Compare};
struct CaptureMiss {std::uint32_t form{},base{};std::uint8_t type{},layer{};float top{},ground{},hit{};std::string model;};
struct CaptureCompare {
    std::uint64_t probes{},unknown{},agreeClear{},agreeObject{},drawnOnly{},overhang{},overhangMet{},plants{},buried{},missed{};
    CaptureMiss lastMiss;float lastDrawnOnlyRise{},worstDrawnOnlyRise{};
};
struct CaptureAnswers {std::uint64_t clear{},objects{},unknown{},unknownMet{},overhang{},overhangMet{},checks{},checkMisses{};CaptureMiss lastMiss;};
DensitySample SampleDensityGround(Vec3 position,std::uint64_t worldspace,float edgeWidth,const SceneTops* tops=nullptr,CaptureMode mode=CaptureMode::Off,unsigned* clearCount=nullptr,CaptureAnswers* answers=nullptr,CaptureCompare* compare=nullptr);
struct GrassSurvey;
DensitySample SampleMeshPlant(Vec3 position,std::uint64_t worldspace,const GrassSurvey& survey,float densityScale,const SceneTops* tops=nullptr);
std::vector<SourceTile> LoadedTerrainTiles(Vec3 center,float range,std::uint64_t worldspace,const Limits& limits);
}
