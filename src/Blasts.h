// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ContactField.h"
#include <cstdint>
#include <string>
#include <vector>
namespace NMN::Grass::Blasts {
struct Stats {
    std::uint64_t explosions{};
    std::uint64_t pressed{},weak{},tiny{},underwater{},aloft{},away{};
    std::uint64_t cones{},conesPressed{},conesWeak{};
    std::uint64_t strikes{},wakes{},downwash{};
    std::uint64_t impacts{},carried{},fromImpacts{};
    std::uint64_t burnsBlast{},burnsBolt{},burnsFlame{},burnsExplosion{},burnsBreath{};
    std::uint64_t hazards{},fireHazards{},burnsHazard{};
    std::uint64_t listsBusy{};
    std::uint64_t waves{},dropped{};
    std::string lastExplosion,lastCone,lastDownwash,lastImpact;
    double gatherMs{},worstMs{};std::uint64_t gathers{};
};
struct Hook {const char* what{};std::uintptr_t chained{};};
std::vector<Hook> Install();
void Gather(float deltaSeconds,const float (&anchor)[3],float reach,const Contact::Settings& settings,std::vector<Contact::Wave>& out,std::vector<Marks::Burn>& burns);
void Reset();
const Stats& GetStats();
bool GroundPlane(float x,float y,float z,float span,float& height,float (&slope)[2]);
bool UnderWaterAt(float x,float y,float z);
}
