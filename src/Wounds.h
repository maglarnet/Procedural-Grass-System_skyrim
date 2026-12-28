// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <RE/Skyrim.h>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>
namespace NMN::Wounds {
struct Wound {
    RE::NiPoint3 at;
    RE::NiPoint3 direction;
    float feet{};
    float share{1};
    float size{1};
    std::uint32_t seed{};
    bool arrow{};
    bool recorded{};
    std::chrono::steady_clock::time_point time;
};
struct Death {RE::ObjectRefHandle body;float size{1};std::uint32_t seed{};std::chrono::steady_clock::time_point time;};
struct Stats {std::uint64_t hits{},bled{},recorded{},blocked{},notWeapons{},bloodless{},repeats{},deaths{},dropped{};};
bool Register();
void SetOn(bool on);
void Take(std::vector<Wound>& wounds,std::vector<Death>& deaths);
void Reset();
Stats GetStats();
std::vector<std::string> TakeLines();
bool Bleeds(RE::Actor* actor);
RE::NiPoint3 Torso(RE::TESObjectREFR* body);
}
