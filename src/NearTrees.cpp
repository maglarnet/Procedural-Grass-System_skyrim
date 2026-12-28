// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "NearTrees.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>
namespace NMN::Grass::NearTrees {
namespace {
using Clock=std::chrono::steady_clock;
struct Hidden {RE::ObjectRefHandle ref;RE::NiAVObject* root{};std::uint64_t triangles{};};
std::vector<Hidden> hidden;
bool on{};Clock::time_point nextScan;
int lines=40;double worstScanMs{};
struct Count {std::uint64_t triangles{};std::uint32_t shapes{},skinned{};};
void CountShapes(RE::NiAVObject* object,unsigned depth,Count& count) {
    if(!object||depth>64||object->GetAppCulled())return;
    if(auto* node=object->AsNode()) {for(auto& child:node->GetChildren())CountShapes(child.get(),depth+1,count);return;}
    auto* geometry=object->AsGeometry();auto* shape=geometry?geometry->AsTriShape():nullptr;
    if(!shape)return;
    ++count.shapes;
    if(auto* skin=geometry->GetGeometryRuntimeData().skinInstance.get()) {
        ++count.skinned;
        auto* partition=skin->skinPartition.get();auto* parts=partition?partition->partitions.data():nullptr;
        if(parts)for(std::uint32_t i=0;i<partition->numPartitions;++i)count.triangles+=parts[i].triangles;
        return;
    }
    count.triangles+=shape->GetTrishapeRuntimeData().triangleCount;
}
std::uint64_t HiddenTriangles() {std::uint64_t t=0;for(const auto& h:hidden)t+=h.triangles;return t;}
void Scan() {
    auto* tes=RE::TES::GetSingleton();
    if(!tes||!tes->gridCells)return;
    const auto start=Clock::now();
    std::erase_if(hidden,[](const Hidden& h) {const auto ref=h.ref.get();return !ref||ref->Get3D()!=h.root;});
    auto* grid=tes->gridCells;
    Count added;std::uint32_t trees=0,cells=0;
    for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y) {
        auto* cell=grid->GetCell(x,y);
        if(!cell||cell->IsInteriorCell()||!cell->IsAttached())continue;
        ++cells;
        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
            auto* base=ref?ref->GetBaseObject():nullptr;
            if(!base||!base->Is(RE::FormType::Tree))return RE::BSContainer::ForEachResult::kContinue;
            auto* root=ref->Get3D();
            if(!root||root->GetAppCulled())return RE::BSContainer::ForEachResult::kContinue;
            Count one;CountShapes(root,0,one);
            root->SetAppCulled(true);
            hidden.push_back({ref->GetHandle(),root,one.triangles});
            added.triangles+=one.triangles;added.shapes+=one.shapes;added.skinned+=one.skinned;++trees;
            return RE::BSContainer::ForEachResult::kContinue;
        });
    }
    const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    worstScanMs=std::max(worstScanMs,ms);
    if(!trees||lines<=0)return;
    --lines;
    SKSE::log::info("NMN near trees: hid {} more in {} loaded cells ({} triangles in {} shapes, {} of them skinned); {} hidden now, {} triangles; looking took {:.2f} ms (worst {:.2f})",
        trees,cells,added.triangles,added.shapes,added.skinned,hidden.size(),HiddenTriangles(),ms,worstScanMs);
    if(!lines)SKSE::log::info("NMN near trees: further lines left out until the next game start");
}
void Show() {
    std::uint32_t shown=0;
    for(const auto& h:hidden)if(const auto ref=h.ref.get();ref&&ref->Get3D()==h.root) {h.root->SetAppCulled(false);++shown;}
    hidden.clear();
    SKSE::log::info("NMN near trees: {} shown again (NMN_HideNearTrees=0)",shown);
}
}
void Update(bool hide) {
    if(!hide) {if(on) {Show();on=false;}return;}
    const auto now=Clock::now();
    if(!on) {
        on=true;nextScan=now;
        SKSE::log::info("NMN near trees: the loaded cells' trees hidden, their shadows with them (NMN_HideNearTrees=1), to measure what they cost; set it to 0 to show them again");
    }
    if(now<nextScan)return;
    nextScan=now+std::chrono::milliseconds(500);
    Scan();
}
}
