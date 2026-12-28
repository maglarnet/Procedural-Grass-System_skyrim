// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarTerrainCache.h"
#include "GrassAreas.h"
#include "GrassSpecies.h"
#include <memory>
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stop_token>
#include <string>
#include <unordered_map>
#include <vector>

namespace NMN::Grass {
struct FarPluginFile {std::string name;std::filesystem::path path;};
inline std::uint64_t FarFormKey(unsigned fileIndex,std::uint32_t local) {return (std::uint64_t(fileIndex)<<32)|(local&0x00FFFFFF);}
struct FarWorldKey {std::string owner;std::uint32_t local{};};
struct FarAreaRules {std::unordered_map<std::uint64_t,float> density;std::unordered_map<std::uint64_t,std::uint8_t> mix;};
struct FarSourceRequest {
    std::vector<FarPluginFile> files;
    std::vector<FarWorldKey> worlds;
    std::uint32_t worldspace{};
    float defaultWater{};bool hasDefaultWater{};
    std::unordered_map<std::uint64_t,float> groundDensity;
    std::unordered_map<std::uint64_t,std::uint8_t> groundMix;
    std::shared_ptr<const MixTable> mixes;MixPatches patches;
    std::vector<FarAreaRules> areas;std::shared_ptr<const WorldAreas> areaShapes;
};
struct FarSourceCell {
    std::int32_t x{},y{};
    float water{};bool hasWater{};
    float offset{};std::array<std::int8_t,FarLatticeSamples> deltas{};
    std::vector<std::uint8_t> grass;
    std::vector<std::uint8_t> density;
    std::vector<std::uint8_t> mix;
};
struct FarLandTexture {std::uint64_t key{};std::string editorId;bool grassList{};};
struct FarRegion {std::uint64_t key{},world=~std::uint64_t{};std::string editorId;std::vector<AreaOutline> outlines;};
struct FarSourceStats {
    unsigned files{},filesWithWorld{},skippedFiles{},cells{},lands{},landsReplaced{},ltex{},missingLtex{},badRecords{},unresolvedWater{},grassCells{};
    std::uint64_t groupBytes{};
    double milliseconds{};
    std::string firstSkipped;
};
class FarSource {
public:
    std::uint32_t worldspace{};
    std::vector<FarSourceCell> cells;
    std::shared_ptr<const MixTable> mixes;MixPatches patches;
    const FarSourceCell* Find(std::int32_t x,std::int32_t y) const;
    FarTerrainCache Region(float centerX,float centerY,float radius) const;
    std::size_t Bytes() const;
};
struct FarPluginBytes {std::string name;std::span<const std::uint8_t> bytes;};
bool BuildFarSource(const FarSourceRequest& request,std::stop_token stop,FarSource& output,FarSourceStats& stats,std::string& error);
bool BuildFarSourceFromMemory(std::span<const FarPluginBytes> plugins,const FarSourceRequest& request,std::stop_token stop,
    FarSource& output,FarSourceStats& stats,std::string& error);
bool ReadFarLandTextures(std::span<const FarPluginFile> files,std::stop_token stop,std::vector<FarLandTexture>& output,FarSourceStats& stats,std::vector<FarRegion>* regions=nullptr);
bool ReadFarLandTexturesFromMemory(std::span<const FarPluginBytes> plugins,std::stop_token stop,std::vector<FarLandTexture>& output,FarSourceStats& stats,std::vector<FarRegion>* regions=nullptr);

struct FarTreeType {
    std::uint64_t key{};std::string editorId,model;
    std::int16_t bounds[6]{};
    bool distantLod{};
    unsigned refs{};
};
struct FarTreeRef {
    std::uint64_t key{};std::uint32_t type{};
    float position[3]{},rotation[3]{};float scale=1;
    std::uint8_t world{};
    std::uint8_t flags{};
    static constexpr std::uint8_t kPersistent=1,kEnableParent=2;
};
struct FarTrees {std::vector<FarTreeType> types;std::vector<FarTreeRef> refs;};
struct FarTreeStats {
    unsigned files{},skippedFiles{},treeForms{},types{},refs{},persistent{},parented{},deleted{},disabled{},overridden{},changedBase{},badRecords{};
    unsigned staticForms{},staticRefs{};
    double milliseconds{};
    std::string firstSkipped;
};
bool ReadFarTrees(const FarSourceRequest& request,std::stop_token stop,FarTrees& output,FarTreeStats& stats,std::string& error);
bool ReadFarTreesFromMemory(std::span<const FarPluginBytes> plugins,const FarSourceRequest& request,std::stop_token stop,
    FarTrees& output,FarTreeStats& stats,std::string& error);
}
