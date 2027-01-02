// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassSelection.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
namespace NMN::Grass {
// The plugin logs its samples every 300 frames, so it times and reads back one frame in this many.
inline constexpr unsigned kTelemetryFrames=60;
// When a pass ran in the last frames it was timed in, and how long the card took. Answers come in later, each pass's in its own time; the frame's number tells which belong together.
class FrameTimes {
public:
    struct Entry {std::uint32_t frame{};bool known{};double ms{};unsigned pending{};};
    // A VR pass can run once for each eye. Keep the first answer while the other eye is still pending.
    void Asked(std::uint32_t frame) {
        for(std::size_t i=0;i<count_;++i)if(entries_[i].frame==frame) {++entries_[i].pending;entries_[i].known=false;return;}
        entries_[next_]={frame,false,0,1};next_=(next_+1)%entries_.size();count_=std::min(count_+1,entries_.size());
    }
    void Answered(std::uint32_t frame,double ms) {
        for(auto& e:entries_)if(e.frame==frame&&e.pending) {e.ms+=ms;e.known=(--e.pending==0);return;}
    }
    std::span<const Entry> Kept() const {return {entries_.data(),count_};}
    const Entry* At(std::uint32_t frame) const {for(const auto& e:Kept())if(e.frame==frame)return &e;return nullptr;}
private:
    std::array<Entry,8> entries_{};std::size_t next_{},count_{};
};
// One frame's passes together: `ms` is 0 for a pass that did not run in it.
template<std::size_t N> struct FrameCost {bool known{};std::uint32_t frame{};double total{};std::array<double,N> ms{};std::array<bool,N> ran{};};
// Of the frames passes[0] ran in, the newest whose passes have all answered. What a pass took in another frame, as one no longer drawn, never counts.
template<std::size_t N> FrameCost<N> CostOfFrame(const std::array<const FrameTimes*,N>& passes) {
    FrameCost<N> newest;
    for(const auto& first:passes[0]->Kept()) {
        if(newest.known&&static_cast<std::int32_t>(first.frame-newest.frame)<=0)continue;
        FrameCost<N> cost{true,first.frame};
        for(std::size_t i=0;i<N;++i)if(const auto* pass=passes[i]->At(first.frame)) {cost.known=cost.known&&pass->known;cost.ran[i]=true;cost.ms[i]=pass->ms;cost.total+=pass->ms;}
        if(cost.known)newest=cost;
    }
    return newest;
}
struct TelemetrySample {SelectionStats stats;double selectionMs{},drawMs{};std::uint64_t serial{},passedSamples{};};
class Telemetry {
public:
    void Create(ID3D11Device* device,bool occlusion=true);
    void SetInterval(unsigned frames) {every_=frames?frames:1;}
    void SetFrame(std::uint32_t frame) {frame_=frame;}
    void Poll(ID3D11DeviceContext* context);
    void Begin(ID3D11DeviceContext* context);
    void SelectionDone(ID3D11DeviceContext* context);
    void End(ID3D11DeviceContext* context,ID3D11Buffer* stats);
    const TelemetrySample& Latest() const {return latest_;}
    const FrameTimes& Times() const {return times_;}
private:
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Query> disjoint,start,selection,end,ready,occlusion;
        Microsoft::WRL::ComPtr<ID3D11Buffer> staging;
        std::uint64_t serial{};std::uint32_t frame{};bool pending{};
    };
    std::array<Slot,6> slots_;
    int active_=-1;
    std::uint64_t serial_{};std::uint32_t frame_{};unsigned every_=1;
    FrameTimes times_;
    TelemetrySample latest_;
    bool enabled_{},occlusion_=true;
};
struct GpuTiming {double ms{},worst{},latest{};std::uint64_t samples{};double Average() const {return samples?ms/static_cast<double>(samples):0.0;}};
// The GPU time between Begin and End, read back later and never waited for; the frames whose number `frames` divides are timed.
class GpuTimer {
public:
    void Create(ID3D11Device* device,const char* name);
    void SetInterval(unsigned frames) {every_=frames?frames:1;}
    void SetFrame(std::uint32_t frame) {frame_=frame;}
    void Begin(ID3D11DeviceContext* context);
    void End(ID3D11DeviceContext* context);
    const GpuTiming& Timing() const {return timing_;}
    const FrameTimes& Times() const {return times_;}
private:
    struct Slot {Microsoft::WRL::ComPtr<ID3D11Query> disjoint,begin,end;std::uint32_t frame{};bool pending{};};
    std::array<Slot,4> slots_;int active_=-1;std::uint32_t frame_{};unsigned every_=1;bool enabled_{};
    GpuTiming timing_;FrameTimes times_;
};
}
