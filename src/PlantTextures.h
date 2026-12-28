// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <d3d11.h>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace NMN::Grass {
class PlantTextures {
public:
    PlantTextures();
    ~PlantTextures();
    void Want(std::uint64_t revision,const std::vector<std::string>& paths,const std::filesystem::path& work={});
    void Refresh();
    void Make(ID3D11Device* device);
    std::vector<ID3D11ShaderResourceView*> Views() const;
    std::vector<std::string> TakeReports();
    struct Counts {unsigned own{},kept{};};
    Counts Own() const;
    void Stop();
private:
    struct Slot;
    void Run(std::stop_token stop);
    std::uint64_t revision_=~std::uint64_t{};bool refresh_{};std::filesystem::path work_;
    std::vector<std::shared_ptr<Slot>> slots_,retired_;
    mutable std::mutex lock_;std::condition_variable_any wake_;std::deque<std::shared_ptr<Slot>> queue_;
    std::jthread worker_;
};
}
