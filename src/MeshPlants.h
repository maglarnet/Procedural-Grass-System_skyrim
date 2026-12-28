// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "MeshPlantDraw.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
namespace NMN::Grass {
struct GrassType {
    std::string editorId,plugin,model;std::uint32_t formId{};
    std::uint8_t density{},minSlope{},maxSlope{};std::uint16_t fromWater{};std::uint32_t underwater{};
    float positionRange{},heightRange{},colorRange{},wavePeriod{};bool fitSlope{};
    unsigned textures{};
    float cover{};
};
struct GrassSurvey {
    std::vector<GrassType> types;
    unsigned textures{},listing{},entries{},longestList{},medianList{},models{};
    std::map<std::string,unsigned> plugins;
    std::unordered_map<const void*,std::vector<std::uint32_t>> lists;
};
GrassSurvey SurveyGrassTypes();
void LogGrassSurvey(const GrassSurvey& survey,int maxTypes,const std::filesystem::path& table);
std::vector<std::string> SurveyModels(const GrassSurvey& survey);
struct GrassCoverStats {float densest{};unsigned cutLists{},cutEntries{};};
GrassCoverStats PrepareGrassCover(GrassSurvey& survey,float grid,int maxTypes);

struct ModelStats {
    std::string model,loadedAs;bool loaded{};double loadMs{};
    unsigned shapes{},triangles{},vertices{},alphaTested{},alphaBlended{},twoSided{},halfPositions{},badLayouts{},noBuffers{},skinned{},unlit{};
    std::vector<std::string> textures;
    bool treeRoot{};unsigned leafNodes{};
};
class ModelSurvey {
public:
    ~ModelSurvey() {Stop();}
    void Start(std::vector<std::string> models,double interval,std::filesystem::path table,bool stepped=false);
    void Step();
    void Stop();
    bool Started() const {return started_;}
    bool Done() const {return done_.load(std::memory_order_acquire);}
    std::string Summary() const;
private:
    ModelStats Load(const std::string& path);
    void WriteTable();
    void Run(std::stop_token stop);
    std::vector<std::string> models_;double interval_{};std::filesystem::path table_;
    mutable std::mutex lock_;std::vector<ModelStats> results_;
    std::atomic<bool> done_{false};bool started_{},stepped_{};
    std::size_t index_{};std::chrono::steady_clock::time_point next_{};
    std::jthread worker_;
};
class MeshModels {
public:
    MeshModels();
    ~MeshModels();
    void Reset(const std::vector<GrassType>& types);
    void Request(std::uint32_t type);
    bool Fill(std::uint32_t type,MeshPlantModel& out) const;
    std::string Summary() const;
    void Stop();
private:
    struct Slot;
    void Run(std::stop_token stop);
    std::vector<std::unique_ptr<Slot>> slots_;
    mutable std::mutex lock_;std::condition_variable_any wake_;std::deque<std::uint32_t> queue_;
    std::jthread worker_;
};
struct FrameStats {
    void Tick();
    std::string TakeSummary();
    double last_{-1};unsigned frames_{},slow_{};double total_{},worst_{};
};
}
