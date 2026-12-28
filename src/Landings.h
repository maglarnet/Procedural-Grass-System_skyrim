// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ContactField.h"
#include <cstdint>
#include <string>
#include <vector>
namespace NMN::Grass::Landings {
struct Stats {
    std::uint64_t landings{},pressed{},low{},water{},aloft{},blows{},blowsPressed{},waves{},dropped{};
    std::string lastLanding,lastBlow;
    double gatherMs{},worstMs{};std::uint64_t gathers{};
};
void Blow(float x,float y,float z,float radius,float strength,std::string what);
void Gather(float deltaSeconds,const float (&anchor)[3],float reach,const Contact::Settings& settings,std::vector<Contact::Wave>& out);
void Reset();
const Stats& GetStats();
}
