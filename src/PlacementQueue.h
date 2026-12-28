// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
#include <deque>
#include <map>
namespace NMN::Grass {
class PlacementQueue {
public:
    explicit PlacementQueue(std::size_t capacity=262144) : capacity_(capacity) {}
    std::uint64_t Epoch() const {return epoch_;}
    std::uint64_t Scene() const {return scene_;}
    std::size_t Size() const {return count_;}
    void Suspend() {queues_.clear();count_=0;scene_=0;++epoch_;}
    void SetScene(std::uint64_t scene) {
        if(scene==scene_)return;
        scene_=scene;
        for(auto it=queues_.begin();it!=queues_.end();) {
            if(it->first!=scene) {count_-=it->second.size();it=queues_.erase(it);}else ++it;
        }
    }
    std::size_t Push(std::uint64_t scene,std::uint64_t epoch,std::span<const Root> roots) {
        if(!scene||epoch!=epoch_||count_>=capacity_||roots.empty())return 0;
        const auto accepted=std::min(roots.size(),capacity_-count_);
        auto& queue=queues_[scene];queue.insert(queue.end(),roots.begin(),roots.begin()+accepted);count_+=accepted;return accepted;
    }
    std::vector<Root> Drain(std::size_t budget) {
        const auto it=queues_.find(scene_);if(it==queues_.end())return {};
        auto& queue=it->second;const auto amount=std::min(queue.size(),budget);std::vector<Root> roots;roots.reserve(amount);
        for(std::size_t i=0;i<amount;++i) {roots.push_back(queue.front());queue.pop_front();}
        count_-=amount;if(queue.empty())queues_.erase(it);return roots;
    }
private:
    std::size_t capacity_,count_{};
    std::uint64_t epoch_{},scene_{};
    std::map<std::uint64_t,std::deque<Root>> queues_;
};
}
