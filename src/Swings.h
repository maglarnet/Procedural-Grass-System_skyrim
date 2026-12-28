// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ContactField.h"
#include <cstdint>
#include <string>
#include <vector>
namespace NMN::Grass::Swings {
struct Stats {
    std::uint64_t swings{},cuttingSwings{},cuts{},capsules{},tooHigh{},tooSlow{};
    std::string lastSwing;
    std::uint64_t bluntSwings{},pushingSwings{},pushes{},bluntSlow{},bluntHigh{},blows{};
    std::string lastBlunt;
};
void Gather(const float (&anchor)[3],const Contact::Settings& settings,float seconds,std::vector<Marks::Cut>& out,std::vector<Contact::Body>& pushBodies,std::vector<Contact::Shape>& pushShapes);
void Reset();
const Stats& GetStats();
}
