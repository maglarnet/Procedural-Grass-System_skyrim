// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassPipeline.h"
namespace NMN::Grass {
struct SkyWind {bool valid{};float speed01{},fromRadians{};};
struct FogValues {bool valid{};float nearDistance{},farDistance{},power{},clamp{};float nearColor[3]{},farColor[3]{};float fade=1;};
enum class FogSource {None,Composite,Property,Weather};
struct FogReading {FogValues weather,game,composite;float gameUnknown[2]{};float cameraNearFar[2]{};FogSource used{};};
void ReadEnvironment(Constants& frame,bool useSkyLighting,bool useSkyFog,bool useGameFog,const FogValues* composite,SkyWind& wind,FogReading& fog);
struct GameLight {float sun[4]{};float ambient[3][4]{};float diffuse[3]{};float fade{},sunlightScale{};};
bool ReadGameLight(GameLight& out);
float RainShare();
}
