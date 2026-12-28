// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassSelection.h"
#include <array>
namespace NMN::Grass {
struct TelemetrySample {SelectionStats stats;double selectionMs{},drawMs{};std::uint64_t serial{},passedSamples{};};
class Telemetry {
public:
    void Create(ID3D11Device* device,bool occlusion=true);
    void Poll(ID3D11DeviceContext* context);
    void Begin(ID3D11DeviceContext* context);
    void SelectionDone(ID3D11DeviceContext* context);
    void End(ID3D11DeviceContext* context,ID3D11Buffer* stats);
    const TelemetrySample& Latest() const {return latest_;}
private:
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Query> disjoint,start,selection,end,ready,occlusion;
        Microsoft::WRL::ComPtr<ID3D11Buffer> staging;
        std::uint64_t serial{};bool pending{};
    };
    std::array<Slot,6> slots_;
    int active_=-1;
    std::uint64_t serial_{};
    TelemetrySample latest_;
    bool enabled_{},occlusion_=true;
};
}
