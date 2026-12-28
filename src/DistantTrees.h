// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FarSource.h"
#include "GrassWorld.h"
#include "Seasons.h"
#include "TreeCards.h"
#include "TreeCrowns.h"
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
namespace NMN::Grass {
struct TreeSurveyResult {std::uint32_t worldspace{};FarTrees trees;FarTreeStats stats;std::string error;bool ok{};};
class TreeSurvey {
public:
    ~TreeSurvey() {Stop();}
    void Start(FarSourceRequest request);
    std::optional<TreeSurveyResult> Take();
    bool Busy() const;
    void Stop();
private:
    mutable std::mutex lock_;std::optional<TreeSurveyResult> result_;bool busy_{};
    std::jthread worker_;
};
struct GameTrees {int gridsToLoad=-1;unsigned loadedTrees{};bool treeManager{};float midLodSwitch{};unsigned billboardTypes{};bool billboardAtlas{};float treeLoadDistance=-1;};
GameTrees ReadGameTrees();
struct TreeModelUse {std::string model,editorId;unsigned refs{},types{};std::int16_t bounds[6]{};};
std::vector<TreeModelUse> LogTreeSurvey(const TreeSurveyResult& result,std::span<const FarPluginFile> loadOrder,Vec3 player,const GameTrees& game,const std::filesystem::path& table,
    std::vector<std::string>* typeModels=nullptr,std::vector<std::uint32_t>* typeForms=nullptr);
struct TypeModel {std::string model,editorId;std::int16_t bounds[6]{};};
std::vector<TreeModelUse> ModelUses(const FarTrees& trees,std::span<const TypeModel> types);
struct SeasonVariant {std::string model,editorId;std::int16_t bounds[6]{};};
struct SeasonTreeSwaps {
    Season season{};std::unordered_map<std::uint32_t,SeasonVariant> variants;
    unsigned files{},lines{},bad{},unresolved{},notTrees{},replaced{};bool autoWinter{};std::string names,firstUnresolved;
};
SeasonSettings ReadSeasonSettings();
SeasonTreeSwaps ReadSeasonTreeSwaps(Season season,const SeasonSettings& settings);
struct SeasonLandSwaps {std::vector<SeasonSwap> lines;unsigned files{},bad{};std::string names;};
SeasonLandSwaps ReadSeasonLandSwaps(Season season,const SeasonSettings& settings);
}
namespace RE {class TESForm;}
namespace NMN::Grass {
RE::TESForm* FindSeasonForm(const std::string& text);
struct BakedCard {std::string model,file;CardFit fit;unsigned cell{};};
class TreeCardBake {
public:
    TreeCardBake();
    ~TreeCardBake();
    void Start(std::vector<TreeModelUse> models,const CardLayout& layout,const CardSizing& sizing,double interval,std::filesystem::path folder,bool reuse,unsigned crownTexture=0);
    unsigned CrownTextureSize() const {return crownTexture_;}
    unsigned Round() const {return round_;}
    const CardSizing& Sizing() const {return sizing_;}
    void Step();
    void Render(ID3D11Device* device,ID3D11DeviceContext* context);
    bool Started() const {return started_;}
    bool Done() const {return done_;}
    const CardLayout& Layout() const {return layout_;}
    const std::filesystem::path& Folder() const {return folder_;}
    std::vector<BakedCard> Cards() const;
    std::string Summary() const;
    std::vector<std::string> TakeEndLines();
    void Stop();
    struct Record;
private:
    struct Model;
    struct Job;
    struct FileMark {bool found{};std::uint32_t size{};std::uint64_t hash{};};
    struct Check;
    void Fingerprints();
    void Fail(std::string why);
    void Run(std::stop_token stop);
    void WriteTable();
    void Reuse();
    std::size_t total_{};unsigned reused_{},changed_{},round_{};
    std::map<std::string,std::string> carried_;
    std::deque<std::unique_ptr<Check>> checks_;std::unordered_map<std::string,FileMark> marks_;std::unordered_map<std::string,std::string> prints_;
    std::vector<TreeModelUse> models_;CardLayout layout_{};CardSizing sizing_{};double interval_{};std::filesystem::path folder_;
    CardLayout LayoutOf(unsigned cell) const {auto layout=layout_;if(cell) {layout.cellHeight=cell;layout.cellWidth=cell/2;}return layout;}
    unsigned crownTexture_{};std::set<std::string> grabbed_;
    std::size_t index_{};std::chrono::steady_clock::time_point next_{};
    std::unique_ptr<Model> current_;
    TreeCardBaker baker_;
    bool started_{},done_{},endLogged_{};
    std::vector<std::string> endLines_;
    mutable std::mutex lock_;std::condition_variable_any wake_;std::deque<std::unique_ptr<Job>> jobs_;bool working_{};
    std::vector<Record> records_;
    std::jthread worker_;
};
struct TreeCardsRead {
    struct Set {CardLayout layout;std::vector<std::uint8_t> colours,normals;unsigned count{},normalDrop{};};
    std::vector<Set> sets;std::vector<std::string> models;std::vector<CardShape> shapes;std::vector<CardPlace> places;
    unsigned skipped{};std::string firstSkipped;double milliseconds{};unsigned normalDrop{};
    std::unique_ptr<CrownUpload> crownUpload;unsigned crowned{},crownless{},crownTextures{};std::size_t crownBytes{};std::string firstCrownless;
    std::size_t Bytes() const {std::size_t bytes=0;for(const auto& s:sets)bytes+=s.colours.size()+s.normals.size();return bytes;}
};
class TreeCardLoader {
public:
    ~TreeCardLoader() {Stop();}
    void Start(std::vector<BakedCard> cards,const CardLayout& layout,std::filesystem::path folder,unsigned normalDrop=0,unsigned crownTexture=0);
    bool Started() const {return started_;}
    std::unique_ptr<TreeCardsRead> Take();
    void Stop();
private:
    std::mutex lock_;std::unique_ptr<TreeCardsRead> result_;bool started_{};
    std::jthread worker_;
};
std::vector<CardInstance> PlaceTreeCards(const FarTrees& trees,std::span<const std::string> typeModels,const std::unordered_map<std::string,CardPlace>& places,unsigned& without);
void LogTreeTurn(Vec3 player);
}
