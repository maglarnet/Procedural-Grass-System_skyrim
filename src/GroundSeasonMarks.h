// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>
namespace NMN::Grass {
struct SeasonMarks {std::vector<std::uint64_t> seen,used;std::unordered_map<std::uint32_t,std::uint32_t> shown;};
struct SeasonMarkChange {bool rebuild{},gone{};std::uint64_t mark{};};
inline SeasonMarkChange ChangedSeasonMark(const SeasonMarks& table,const std::vector<std::uint64_t>& now) {
    for(const auto mark:now) {
        if(std::binary_search(table.seen.begin(),table.seen.end(),mark))continue;
        const auto it=table.shown.find(static_cast<std::uint32_t>(mark>>32));
        if(it==table.shown.end()||it->second!=static_cast<std::uint32_t>(mark&0xFFFFFFFFu))return {true,false,mark};
    }
    for(const auto mark:table.used)if(!std::binary_search(now.begin(),now.end(),mark))return {true,true,mark};
    return {};
}
}
