// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "EditedLand.h"
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>
namespace NMN::Grass {
class SceneTops {
public:
    static constexpr unsigned kSize=512;
    static constexpr float kCell=4096,kTexel=kCell/kSize;
    static constexpr float kEmpty=-1e30f;
    static constexpr float kTolerance=1;
    struct CellKey {int x{},y{};auto operator<=>(const CellKey&) const=default;};
    enum class Verdict {Unknown,Clear,Object,Overhang};
    static constexpr std::uint8_t kLandRule=255;
    std::vector<float> SetTile(CellKey key,std::vector<float> tops,float time,bool settled=true);
    std::vector<float> SetTile(CellKey key,std::vector<float> tops,std::vector<std::uint8_t> rules,float time,bool settled=true);
    void Retain(std::span<const CellKey> loaded);
    bool Has(CellKey key) const {return tiles_.contains(key);}
    float CapturedAt(CellKey key) const {const auto it=tiles_.find(key);return it==tiles_.end()?-1:it->second.time;}
    unsigned Tiles() const {return static_cast<unsigned>(tiles_.size());}
    unsigned SettledTiles() const;
    template<class F> void ForEach(F&& f) const {for(const auto& [key,tile]:tiles_)f(key,tile.tops,tile.time);}
    float Top(float x,float y,bool settledOnly=false) const;
    Verdict Query(float x,float y,float ground,float above,float* top=nullptr,bool settledOnly=false) const;
    struct Surface {float height=kEmpty;std::uint8_t rule{};};
    std::optional<Surface> SurfaceAt(float x,float y) const;
    std::optional<float> HeightOn(float x,float y,std::uint8_t rule) const;
    bool Covers(float x,float y) const;
    struct Land {float height{},gx{},gy{};bool covered{};};
    std::optional<Land> LandAt(float x,float y) const;
    bool HasLand(CellKey key) const {const auto it=tiles_.find(key);return it!=tiles_.end()&&!it->second.land.empty();}
    unsigned LandTiles() const;
    std::vector<float> LandSamples(CellKey key,std::vector<bool>* covered=nullptr) const;
private:
    struct Tile {std::vector<float> tops;std::vector<std::uint8_t> rules;float time{};bool settled{};std::vector<float> land;};
    const Tile* TexelAt(long long gx,long long gy,std::size_t& index) const;
    std::map<CellKey,Tile> tiles_;
};
}
