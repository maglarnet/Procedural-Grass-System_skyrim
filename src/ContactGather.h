// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "ContactField.h"
#include <unordered_map>
#include <vector>
namespace NMN::Grass {
struct ContactGatherStats {
    unsigned living{},corpses{},items{},shapes{};
    double gatherMs{},worstGatherMs{},worstScanMs{};std::uint64_t gathers{},scans{};
};
class ContactGather {
public:
    Contact::Snapshot Gather(float deltaSeconds,const Contact::Settings& settings);
    void Reset();
    const ContactGatherStats& Stats() const {return stats_;}
private:
    struct Tracked {float x,y;std::uint64_t frame;};
    std::unordered_map<std::uint32_t,Tracked> motion_;
    std::vector<RE::ObjectRefHandle> corpses_,items_;
    std::vector<Contact::Shape> pushOnly_;
    std::vector<Contact::Body> swingBodies_;std::vector<Contact::Shape> swingShapes_;
    std::uint64_t frame_{},nextId_{1};float scanTimer_{};bool scanned_{};
    ContactGatherStats stats_;
};
}
