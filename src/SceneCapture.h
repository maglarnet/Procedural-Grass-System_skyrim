// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "HeightCapture.h"
#include "SceneTops.h"
#include "SeenTextures.h"
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
namespace NMN::Grass {
struct SceneCaptureStats {
    unsigned captures{},lastMeshes{},lastFrames{};int lastX{},lastY{};
    unsigned fromObjectRoot{},fromCells{},cards{},unlit{},skinned{},otherShapes{},noBuffers{},decals{},unowned{},actors{},hidden{};
    unsigned visited{},pruned{};
    unsigned halfMeshes{},badLayouts{};std::string badLayoutExample;
    double walkMs{},worstWalkMs{},stepMs{},worstStepMs{},collectMs{},worstCollectMs{},worstMapMs{},worstReadMs{},worstConvertMs{};
    std::uint64_t meshesDrawn{},readbacks{},slowReadbacks{};
    unsigned failedReads{};long lastReadError{};
    unsigned ruled{};
    unsigned plants{};
    unsigned multipass{},seasonsSnow{};
    unsigned cutouts{},cutoutsWaiting{};
    unsigned blacklisted{};
    unsigned land{};
};
struct SharedTiles {
    ID3D11ShaderResourceView* view{};
    int centerX{},centerY{};
    std::array<int,25> grid{};
    std::array<int,25> cellX{},cellY{};std::array<std::uint32_t,25> generation{};
    unsigned slices{};
};
struct FirstTiles {unsigned cells{};float seconds{},longest{},attachedNearest=-1,readNearest=-1;};
class SceneCapture {
public:
    static constexpr float kFirstSeconds=1,kLaterSeconds=60;
    static constexpr float kAgainSeconds[3]{3,8,20};
    static constexpr float kLandRests=0.4f,kLandLongest=1.5f;
    static constexpr float kLandFromRecord=3,kLandFromLand=0.25f;
    static constexpr int kSharedGrid=5,kSharedHalf=kSharedGrid/2;static constexpr unsigned kSharedSlices=kSharedGrid*kSharedGrid;
    void Reset() {cells_.clear();stats_={};first_={};frames_=0;textures_.Clear();sliceOf_.clear();slices_={};changed_.clear();watch_=0;}
    void FollowLand(bool on) {followLand_=on;}
    std::vector<GroundBlocks> TakeChanged() {return std::exchange(changed_,{});}
    std::vector<SceneTops::CellKey> RedrawnCells() const;
    unsigned BareCells() const;
    void Share(bool on) {share_=on;}
    SharedTiles Shared() const;
    std::uint64_t SharedCopies() const {return sharedCopies_;}
    unsigned SharedFilled() const;
    const std::string& ShareError() const {return shareError_;}
    void Update(ID3D11Device* device,ID3D11DeviceContext* context,float time,float centerX,float centerY,float centerZ,std::uint64_t worldspace,SceneTops& tops,std::string& error);
    const SceneCaptureStats& Stats() const {return stats_;}
    unsigned TexturesSeen() const {return static_cast<unsigned>(textures_.All().size());}
    unsigned TexturesRuled() const;
    std::vector<std::pair<std::string,SeenTexture>> TakeUnlisted();
    FirstTiles TakeFirstTiles() {auto out=first_;first_={};return out;}
    bool Failed() const {return failed_;}
private:
    struct CellState {float due{};unsigned captures{},lastMeshes{};bool settled{},drawnSettled{};float seen{},seenDistance{};bool tiled{};
        std::uint64_t redrawn{},watched{};float redrawnSince=-1,redrawnDue=-1;LandRecord record;std::vector<float> planted;bool bare{};};
    HeightCapture gpu_;ID3D11Device* device_{};bool failed_{};
    std::map<SceneTops::CellKey,CellState> cells_;
    SeenTextures textures_;
    std::unordered_set<const void*> seen_,cellRoots_;
    SceneCaptureStats stats_;FirstTiles first_;
    unsigned frames_{};
    struct Slice {int cellX{},cellY{};std::uint32_t generation{};bool used{},filled{};};
    bool share_{},shareFailed_{};std::string shareError_;
    std::array<Slice,kSharedSlices> slices_{};
    std::map<SceneTops::CellKey,int> sliceOf_;
    SceneTops::CellKey sharing_{};
    int playerCellX_{},playerCellY_{};
    std::uint64_t sharedCopies_{};
    bool followLand_=true;unsigned watch_{};std::vector<GroundBlocks> changed_;
};
}
