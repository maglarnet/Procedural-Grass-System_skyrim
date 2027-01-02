// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassRules.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
namespace NMN::Grass {
struct SeenTexture {std::uint8_t rule{};std::string model;bool listed{},cutout{};};
// The textures the walk over the scene has met, by their normalized path. The same few hundred come back on thousands of shapes, so where the game keeps a path is remembered too:
// a shape whose path is at a known address and still reads the same skips the normalizing. An address that reads differently now (freed and used again) is looked up anew.
class SeenTextures {
public:
    // `second` is true the first time; `under`: seen under Seasons of Skyrim's snow, listed apart.
    std::pair<SeenTexture*,bool> Take(const char* path,bool under) {
        auto& known=byAddress_[path];
        if(known.text!=path) {known.text=path;known.seen={};}
        if(auto* seen=known.seen[under]) {++hits_;return {seen,false};}
        const auto [it,added]=all_.try_emplace(NormalizeTexturePath(known.text)+(under?" (under Seasons of Skyrim's snow)":""));
        known.seen[under]=&it->second;return {&it->second,added};
    }
    void Clear() {byAddress_.clear();all_.clear();hits_=0;}
    std::map<std::string,SeenTexture>& All() {return all_;}
    const std::map<std::string,SeenTexture>& All() const {return all_;}
    std::uint64_t Hits() const {return hits_;}
private:
    struct Known {std::string text;std::array<SeenTexture*,2> seen{};};
    std::map<std::string,SeenTexture> all_;
    std::unordered_map<const char*,Known> byAddress_;
    std::uint64_t hits_{};
};
}
