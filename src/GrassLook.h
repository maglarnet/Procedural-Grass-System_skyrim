// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
namespace NMN::Grass {
inline constexpr std::array<std::string_view,32> kLookKeys{
    "NMN_HeightMinUnits","NMN_HeightMaxUnits","NMN_WidthMinUnits","NMN_WidthMaxUnits",
    "NMN_Curvature","NMN_CurvatureVariation","NMN_BendAtTip","NMN_Taper","NMN_TipWidth","NMN_Twist",
    "NMN_ClumpCoherence","NMN_ClumpSizeVariation","NMN_RootSpreadUnits","NMN_TuftHeight","NMN_TuftUnits",
    "NMN_RootColor","NMN_TipColor","NMN_DryRootColor","NMN_DryTipColor",
    "NMN_DryGrassMix","NMN_ColorPatches","NMN_ColorVariation","NMN_RootShade","NMN_Sheen","NMN_Translucency",
    "NMN_SeedHeads","NMN_HeadLength","NMN_HeadWidth","NMN_StemWidth","NMN_HeadColor","NMN_DryHeadColor","NMN_Stiffness"};
inline constexpr std::array<std::string_view,108> kLightKeys{
    "NMN_GrassLook","NMN_GrassRules","NMN_AreaStyles","NMN_WorkFolder","NMN_Curvature","NMN_CurvatureVariation","NMN_BendAtTip","NMN_Taper","NMN_TipWidth","NMN_Twist",
    "NMN_SeedHeads","NMN_HeadLength","NMN_HeadWidth","NMN_StemWidth","NMN_HeadColor","NMN_DryHeadColor","NMN_Stiffness",
    "NMN_RootColor","NMN_TipColor","NMN_DryRootColor","NMN_DryTipColor",
    "NMN_DryGrassMix","NMN_ColorPatches","NMN_ColorVariation","NMN_RootShade","NMN_Sheen","NMN_Translucency",
    "NMN_Brightness","NMN_AmbientStrength","NMN_Saturation","NMN_TextureSaturation","NMN_GrassSpecular","NMN_GrassRoughness","NMN_WetRoughness",
    "NMN_WindBend","NMN_WindLeast","NMN_WindFlutter","NMN_WindGustFronts","NMN_WindPale","NMN_WindLean","NMN_SurfaceDetail",
    "NMN_WindBursts","NMN_WindBurstRate","NMN_WindBurstSpeed","NMN_WindMoods","NMN_WindWander","NMN_WindHonami","NMN_WindHonamiSpacing","NMN_WindStorm","NMN_WindBuffeting",
    "NMN_FarGroundBreakup","NMN_FarGroundBump","NMN_FarTufts","NMN_FarTuftsEnd",
    "NMN_SkyShading","NMN_CanopyShade",
    "NMN_TreeCardBrightness","NMN_TreeCardDebug","NMN_TreeCardSoftEdges","NMN_TreeCardMinWidth","NMN_TreeCardFade","NMN_HideGameTreeLOD",
    "NMN_TreeCardCrownNormal","NMN_TreeCardTranslucency","NMN_TreeCardShadows","NMN_TreeCardSelfShadow",
    "NMN_TreeCrownRing","NMN_TreeCrownBlend","NMN_TreeCrownLeafPixels","NMN_TreeCrownLeastLeaves","NMN_TreeCrownTrunkPixels",
    "NMN_TreeCardSway","NMN_TreeCardSwayRock","NMN_TreeCardSwayFrequency","NMN_TreeCardSwayCalm",
    "NMN_GrassGameLight","NMN_GameFog","NMN_TreeCardSeasons","NMN_TreeCards",
    "NMN_Enabled","NMN_Season","NMN_BloodAmount","NMN_BloodSeconds",
    "NMN_ContactPush","NMN_ContactPushReach","NMN_ContactPushWobble","NMN_ContactPushSpread","NMN_ContactMess","NMN_ContactPlantEase",
    "NMN_ContactLandings","NMN_BluntSwings","NMN_HideNearTrees","NMN_BlastTrails","NMN_ShoutTrailHeight",
    "NMN_DrawStage","NMN_DepthPassTiers","NMN_ColourBeforeEffects","NMN_MotionVectors","NMN_GrassShadows","NMN_Shadows","NMN_ShadowStrength",
    "NMN_UseSkyLighting","NMN_UseSkyFog","NMN_DebugLOD","NMN_BladeRound","NMN_RainWetness","NMN_WetDryHours","NMN_WetnessTest"};
struct LinearColour {float r{},g{},b{};};
inline constexpr LinearColour kRootGreen{0.035f,0.07f,0.012f},kRootDry{0.16f,0.11f,0.028f};
inline constexpr LinearColour kTipGreen{0.18f,0.27f,0.05f},kTipDry{0.42f,0.32f,0.13f};
inline constexpr LinearColour kHeadGreen{0.31f,0.27f,0.078f},kHeadDry{0.52f,0.36f,0.13f};
inline std::optional<LinearColour> ParseColour(std::string_view text) {
    while(!text.empty()&&(text.front()==' '||text.front()=='\t'))text.remove_prefix(1);
    while(!text.empty()&&(text.back()==' '||text.back()=='\t'||text.back()=='\r'))text.remove_suffix(1);
    if(text.empty())return {};
    float c[3]{};
    auto hex=[](char h)->int {return h>='0'&&h<='9'?h-'0':h>='a'&&h<='f'?h-'a'+10:h>='A'&&h<='F'?h-'A'+10:-1;};
    std::string_view digits=text.front()=='#'?text.substr(1):text;
    bool isHex=digits.size()==6;
    for(char h:digits)if(hex(h)<0){isHex=false;break;}
    if(isHex&&(text.front()=='#'||text.find(',')==text.npos)) {
        for(int i=0;i<3;++i)c[i]=static_cast<float>(hex(digits[2*i])*16+hex(digits[2*i+1]));
    } else {
        const std::string copy(text);int used=0;
        if(std::sscanf(copy.c_str()," %f , %f , %f %n",&c[0],&c[1],&c[2],&used)!=3||used!=static_cast<int>(copy.size()))return {};
        for(float v:c)if(!std::isfinite(v)||v<0||v>255)return {};
    }
    auto linear=[](float v){return std::pow(v/255.0f,2.2f);};
    return LinearColour{linear(c[0]),linear(c[1]),linear(c[2])};
}
inline std::string FormatColour(LinearColour c) {
    auto s=[](float v){return static_cast<int>(std::lround(255.0f*std::pow(std::max(v,0.0f),1.0f/2.2f)));};
    return std::to_string(s(c.r))+","+std::to_string(s(c.g))+","+std::to_string(s(c.b));
}
struct LookValues {
    float heightMin=24,heightMax=56,widthMin=1,widthMax=2;
    float coherence=0.3f,sizeVariation=0.25f,rootSpread=18;
    float tuftHeight=0,tuftUnits=200;
    float curvature=0.85f,curvatureVariation=0.5f,bendAtTip=0.65f,taper=0.5f,tipWidth=0,twist=0;
    float colourVariation=1,translucency=0.3f,dryMix=0.55f,rootShade=0.5f,patches=1,sheen=0.15f;
    LinearColour root=kRootGreen,tip=kTipGreen,dryRoot=kRootDry,dryTip=kTipDry;
    float seedHeads=0,headLength=0.22f,headWidth=2.5f,stemWidth=0.4f,stiffness=1;
    LinearColour head=kHeadGreen,dryHead=kHeadDry;
};
template<class Settings> LookValues ReadLook(const Settings& settings) {
    LookValues v;
    auto scalar=[&](const char* key,float fallback,float lo,float hi){return settings.Scalar(key,fallback,lo,hi);};
    v.heightMin=scalar("NMN_HeightMinUnits",24,8,128);v.heightMax=scalar("NMN_HeightMaxUnits",56,v.heightMin,128);
    v.widthMin=scalar("NMN_WidthMinUnits",1.0f,0.1f,4);v.widthMax=scalar("NMN_WidthMaxUnits",2.0f,v.widthMin,4);
    v.dryMix=scalar("NMN_DryGrassMix",0.55f,0,1);v.rootShade=scalar("NMN_RootShade",0.5f,0,1);
    v.patches=scalar("NMN_ColorPatches",1,0,2);v.sheen=scalar("NMN_Sheen",0.15f,0,1);
    v.rootSpread=scalar("NMN_RootSpreadUnits",18,0,32);
    v.coherence=scalar("NMN_ClumpCoherence",0.30f,0,0.45f);v.sizeVariation=scalar("NMN_ClumpSizeVariation",0.25f,0,0.25f);
    v.tuftHeight=scalar("NMN_TuftHeight",0,0,0.6f);v.tuftUnits=scalar("NMN_TuftUnits",200,32,2000);
    v.curvature=scalar("NMN_Curvature",0.85f,0,2);v.curvatureVariation=scalar("NMN_CurvatureVariation",0.5f,0,1);
    v.bendAtTip=scalar("NMN_BendAtTip",0.65f,0,1);v.taper=scalar("NMN_Taper",0.5f,0.1f,1);
    v.tipWidth=scalar("NMN_TipWidth",0,0,1);v.twist=scalar("NMN_Twist",0,0,180);
    v.colourVariation=scalar("NMN_ColorVariation",1,0,2);v.translucency=scalar("NMN_Translucency",0.3f,0,1);
    v.seedHeads=scalar("NMN_SeedHeads",0,0,1);v.headLength=scalar("NMN_HeadLength",0.22f,0.05f,0.5f);
    v.headWidth=scalar("NMN_HeadWidth",2.5f,1,6);v.stemWidth=scalar("NMN_StemWidth",0.4f,0.1f,1);
    v.stiffness=scalar("NMN_Stiffness",1,0.25f,4);
    auto colour=[&](const char* key,LinearColour fallback) {
        const auto text=settings.Text(key);
        if(text.empty())return fallback;
        if(const auto parsed=ParseColour(text))return *parsed;
        settings.NoteClamped(std::string(key)+" = "+text+" (not a colour: write R,G,B from 0 to 255, or #RRGGBB; used "+FormatColour(fallback)+")");
        return fallback;
    };
    v.root=colour("NMN_RootColor",kRootGreen);v.tip=colour("NMN_TipColor",kTipGreen);
    v.dryRoot=colour("NMN_DryRootColor",kRootDry);v.dryTip=colour("NMN_DryTipColor",kTipDry);
    v.head=colour("NMN_HeadColor",kHeadGreen);v.dryHead=colour("NMN_DryHeadColor",kHeadDry);
    return v;
}
inline bool ValidFileName(std::string_view name) {
    if(name.empty()||name.size()>64||name.front()==' '||name.back()==' ')return false;
    return std::all_of(name.begin(),name.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='-'||c=='_';});
}
inline std::optional<std::filesystem::path> LookPath(std::string_view name) {
    if(!ValidFileName(name))return {};
    return std::filesystem::path("Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks")/(std::string(name)+".ini");
}
}
