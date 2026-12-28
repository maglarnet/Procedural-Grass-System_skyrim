// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
struct ID3D11ShaderResourceView;
inline constexpr std::uint32_t kGrassViewVersion=3;
inline constexpr std::uint32_t kGrassViewV1Size=184,kGrassViewV2Size=296;
inline constexpr std::uint32_t kGrassTileGrid=5,kGrassTileSlices=25;
struct NMN_Grass_Event {
    float position[3];std::uint32_t kind;
    float size[4];
    float colour[3];std::uint32_t seed;
    float velocity[3];float reserved;
};
static_assert(sizeof(NMN_Grass_Event)==64,"NMN_Grass_Event's layout is a contract with its readers");
struct NMN_Grass_View {
    std::uint32_t size;
    std::uint32_t version;
    std::uint32_t contactOn;
    std::uint32_t groundOn;
    ID3D11ShaderResourceView* contactCells;
    ID3D11ShaderResourceView* contactActive;
    float contactEye[3];
    float contactWorld;
    float contactOffset[2];
    std::uint32_t contactOrigin[2];
    std::uint32_t contactTexels;
    float contactCellSize;
    ID3D11ShaderResourceView* ground;
    std::int32_t groundOriginX,groundOriginY;
    float groundTexel;
    std::uint32_t groundTexels;
    float groundHeightRange;
    float windA[4],windB[4];
    float gustScaleInv,swirlScaleInv,gustAmplitude,pad0;
    float frontsA[4],frontsB[4];
    std::uint32_t pad1;
    std::uint32_t marksOn;
    std::uint32_t cutsOn;
    ID3D11ShaderResourceView* burnEnd;
    ID3D11ShaderResourceView* burnStart;
    ID3D11ShaderResourceView* cutZero;
    ID3D11ShaderResourceView* events;
    ID3D11ShaderResourceView* eventCount;
    float burnCorner[2];
    float burnTexel;
    std::uint32_t burnTexels;
    float cutCorner[2];
    float cutTexel;
    std::uint32_t cutTexels;
    std::uint32_t marksNow;
    float ticksPerSecond;
    std::uint32_t burnRegrowTicks;
    std::uint32_t emberTicks;
    float cutRate;
    std::uint32_t eventsOn;
    std::uint32_t eventCapacity;
    std::uint32_t eventSerial;
    ID3D11ShaderResourceView* tiles;
    std::int32_t tileCenter[2];
    std::uint32_t tilesOn;
    std::uint32_t tileGrid;
    std::uint32_t tileSlices;
    std::uint32_t pad2;
    std::int32_t tileSlice[kGrassTileGrid*kGrassTileGrid];
    std::int32_t tileCellX[kGrassTileSlices];
    std::int32_t tileCellY[kGrassTileSlices];
    std::uint32_t tileGeneration[kGrassTileSlices];
};
static_assert(offsetof(NMN_Grass_View,contactCells)==16&&offsetof(NMN_Grass_View,contactEye)==32&&offsetof(NMN_Grass_View,ground)==72&&
    offsetof(NMN_Grass_View,windA)==100&&offsetof(NMN_Grass_View,frontsA)==148&&offsetof(NMN_Grass_View,marksOn)==kGrassViewV1Size,"NMN_Grass_View's layout is a contract with its readers");
static_assert(offsetof(NMN_Grass_View,burnEnd)==192&&offsetof(NMN_Grass_View,events)==216&&offsetof(NMN_Grass_View,burnCorner)==232&&offsetof(NMN_Grass_View,cutCorner)==248&&
    offsetof(NMN_Grass_View,marksNow)==264&&offsetof(NMN_Grass_View,eventSerial)==292&&offsetof(NMN_Grass_View,tiles)==kGrassViewV2Size,"NMN_Grass_View v2's layout is a contract with its readers");
static_assert(offsetof(NMN_Grass_View,tileCenter)==304&&offsetof(NMN_Grass_View,tilesOn)==312&&offsetof(NMN_Grass_View,tileSlice)==328&&offsetof(NMN_Grass_View,tileCellX)==428&&
    offsetof(NMN_Grass_View,tileCellY)==528&&offsetof(NMN_Grass_View,tileGeneration)==628&&sizeof(NMN_Grass_View)==728,"NMN_Grass_View v3's layout is a contract with its readers");
