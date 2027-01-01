// SPDX-License-Identifier: GPL-3.0-only
#include "Stereo.h"
#include "GrassWorld.h"
#include "GrassPipeline.h"
#include "SimulationClock.h"
#include <thread>
#include "PlacementQueue.h"
#include "Ini.h"
#include "GrassLook.h"
#include "GrassRules.h"
#include "AreaStyles.h"
#include "CityWorld.h"
#include "GrassPrograms.h"
#include "EarlyGrass.h"
#include "GroundSeasonMarks.h"
#include "EnbSafeShader.h"
#include "GrassSpecies.h"
#include "PlantFile.h"
#include "PlantMarks.h"
#include "SurfaceAtlas.h"
#include "DdsImage.h"
#include "WorkFolder.h"
#include "SurfaceLayout.h"
#include "Json.h"
#include "GameFog.h"
#include "GrassGloss.h"
#include "Marks.h"
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iterator>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
void CheckSelection(D3D_DRIVER_TYPE driver);
void CheckGround();
void CheckFarCache();
void CheckFarSource();
void CheckCapture(D3D_DRIVER_TYPE driver);
void CheckTreeCards(D3D_DRIVER_TYPE driver);
namespace {
D3D_DRIVER_TYPE testDriver=D3D_DRIVER_TYPE_WARP;
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {if(FAILED(hr))throw std::runtime_error("D3D HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
Root MakeRoot(Vec3 p) {return {p,PositionSeed(p)};}
std::size_t Count(const Frame& frame) {return frame.lod[0].size()+frame.lod[1].size()+frame.lod[2].size()+frame.lod[3].size();}
View TestView(bool reversed=false) {
    View view;view.position={0,-320,45};view.adjust={0,0,0};view.cull=true;
    view.view={1,0,0,0, 0,0,1,0, 0,1,0,0, 0,-45,320,1};
    const float n=1,f=2000;
    view.projection={1.2f,0,0,0, 0,1.8f,0,0, 0,0,reversed?n/(n-f):f/(f-n),1, 0,0,reversed?-n*f/(n-f):-n*f/(f-n),0};
    return view;
}
void CheckLook() {
    auto close=[](float a,float b){return std::abs(a-b)<=std::max(0.0005f,b*0.025f);};
    const auto tip=ParseColour("117,141,65"),hex=ParseColour("#758D41"),bare=ParseColour("758d41"),spaced=ParseColour(" 117 , 141 , 65 ");
    Require(tip&&hex&&bare&&spaced,"colours parse as R,G,B and as #RRGGBB");
    Require(close(tip->r,kTipGreen.r)&&close(tip->g,kTipGreen.g)&&close(tip->b,kTipGreen.b),"the default tip colour in sRGB comes back to the built-in linear colour");
    Require(hex->r==tip->r&&bare->g==tip->g&&spaced->b==tip->b,"every colour form reads the same");
    Require(!ParseColour("")&&!ParseColour("12,34")&&!ParseColour("300,0,0")&&!ParseColour("green")&&!ParseColour("#75-D41")&&!ParseColour("1,2,3,4"),"bad colours are refused");
    Require(FormatColour(kRootGreen)=="56,76,34"&&FormatColour(kTipDry)=="172,152,101","the log writes colours in sRGB");
    Require(LookPath("Meadow")&&LookPath("My look_2-b")&&!LookPath("")&&!LookPath("..\\x")&&!LookPath("a/b")&&!LookPath("C:")&&!LookPath(" a")&&!LookPath(std::string(65,'a')),"look names are file names, never paths");
    Require(LookPath("Lawn")->generic_string()=="Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks/Lawn.ini","a look lives in the GrassLooks folder");
    Ini primary("[NMN_GrassSystem]\nNMN_GrassLook=Lawn\nNMN_HeightMinUnits=32\nNMN_Curvature=0.8\nNMN_Brightness=1.6\nNMN_TipColor=#758D41 ; a comment\n# a whole-line comment=1\n");
    Require(primary.Text("NMN_TipColor")=="#758D41"&&primary.Text("# a whole-line comment").empty(),"a value may start with #; a line starting with # is a comment");
    const Ini look("[NMN_GrassSystem]\nNMN_Curvature=9\n[NMN_GrassLook]\nNMN_Curvature=1.5\nNMN_Brightness=3\nNMN_TipColor=10,200,10\nNMN_Enabled=0\n","[nmn_grasslook]");
    Require(look.HasSection()&&!Ini("[NMN_GrassSystem]\nNMN_Curvature=1\n","[nmn_grasslook]").HasSection(),"a look file is read from its [NMN_GrassLook] section only");
    const auto before=primary.Fingerprint(kLightKeys);
    Require(primary.Overlay(look,kLookKeys)==2,"a look sets only look keys (curvature and the tip colour here; never brightness or NMN_Enabled)");
    Require(primary.Scalar("NMN_Curvature",0,0,2)==1.5f&&primary.Text("NMN_TipColor")=="10,200,10"&&primary.Scalar("NMN_Brightness",0,0,4)==1.6f&&primary.Scalar("NMN_HeightMinUnits",0,8,128)==32,"the look's keys win; the main INI keeps the rest");
    Require(primary.Fingerprint(kLightKeys)==before,"a look changing only draw settings leaves the rebuild fingerprint alone");
    Ini taller("[NMN_GrassSystem]\nNMN_HeightMinUnits=32\n");const auto shorter=taller.Fingerprint(kLightKeys);
    taller.Overlay(Ini("[NMN_GrassLook]\nNMN_HeightMinUnits=12\n","[nmn_grasslook]"),kLookKeys);
    Require(taller.Fingerprint(kLightKeys)!=shorter,"a look changing blade heights rebuilds");
    unsigned shipped=0;
    for(const auto& entry:std::filesystem::directory_iterator(NMN_LOOKS_DIR)) {
        if(entry.path().extension()!=".ini")continue;
        std::ifstream file(entry.path(),std::ios::binary);const std::string text((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        const auto name=entry.path().stem().string();const Ini look(text,"[nmn_grasslook]");
        Require(look.HasSection()&&LookPath(name),name+": a look file with an [NMN_GrassLook] section and a valid name");
        Ini all("[NMN_GrassSystem]\n");Require(all.Overlay(look,kLookKeys)==kLookKeys.size(),name+": sets every look key");
        for(const char* key:{"NMN_RootColor","NMN_TipColor","NMN_DryRootColor","NMN_DryTipColor","NMN_HeadColor","NMN_DryHeadColor"})Require(ParseColour(look.Text(key)).has_value(),name+": "+key+" is a colour");
        const auto values=ReadLook(look);
        if(name=="Default")Require(values.seedHeads==0&&values.headLength==0.22f&&values.headWidth==2.5f&&values.stemWidth==0.4f&&values.stiffness==1,"Default.ini: no seed heads, stiffness 1, the reader's defaults");
        const bool tufts=name=="Meadow"||name=="Steppe"||name=="DryStalks";
        Require(values.tuftHeight==(tufts?0.5f:0.0f)&&values.tuftUnits==200,name+(tufts?": ships with tufts":": ships without tufts")+", at the reader's width");
        if(name=="Wheat")Require(values.seedHeads==0&&values.stiffness==1.3f&&values.headLength==0.22f,"Wheat.ini: no seed heads until asked for, stiffer than grass");
        Require(look.Clamped().empty(),name+": every value in range"+(look.Clamped().empty()?std::string{}:" ("+look.Clamped().front()+")"));
        ++shipped;
    }
    Require(shipped>=2,"the shipped looks are found");
    {
        std::ifstream file(std::filesystem::path(NMN_LOOKS_DIR)/"Default.ini",std::ios::binary);const std::string text((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        const Ini look(text,"[nmn_grasslook]");
        Require(look.Scalar("NMN_Curvature",0,0,2)==0.85f&&look.Scalar("NMN_BendAtTip",0,0,1)==0.65f&&look.Scalar("NMN_Taper",0,0.1f,1)==0.5f&&look.Scalar("NMN_HeightMinUnits",0,8,128)==17&&look.Scalar("NMN_HeightMaxUnits",0,8,128)==102,"Default.ini is the built-in look, but for its heights");
        const auto root=ParseColour(look.Text("NMN_RootColor"));
        Require(root&&close(root->r,kRootGreen.r)&&close(root->g,kRootGreen.g)&&close(root->b,kRootGreen.b),"Default.ini's colours are the built-in palette");
    }
    {
        const Ini edges("[NMN_GrassSystem]\nNMN_Taper=0.1\nNMN_ClumpCoherence=0.45\nNMN_HeadLength=0.05\nNMN_Curvature=2.0001\n");
        edges.Scalar("NMN_Taper",0.5f,0.1f,1);edges.Scalar("NMN_ClumpCoherence",0.3f,0,0.45f);edges.Scalar("NMN_HeadLength",0.22f,0.05f,0.5f);
        Require(edges.Clamped().empty(),"bounds written as themselves are in range");
        edges.Scalar("NMN_Curvature",0.85f,0,2);
        Require(edges.Clamped().size()==1&&edges.Clamped().front().starts_with("NMN_Curvature"),"a value truly past its bound is still reported");
    }
    std::cout<<"Look: colours, names, the look file over the main INI, light and full reloads: PASS\n";
}
void CheckRules() {
    Require(Glob("*tundra*","LandscapeTundra01")&&Glob("t?ndra","TUNDRA")&&!Glob("tundra","tundra01")&&Glob("*","")&&!Glob("a*b","acbd"),"wildcards");
    Require(NormalizeTexturePath("Data/Textures/Landscape/Tundra01.DDS")=="landscape\\tundra01.dds","texture paths compare in one form");
    const GrassRules rules(
        "; comment\n[NMN_GrassSystem]\nignored = 1\n[NMN_GrassRules]\nNMN_GrassListsGrow=0\nNMN_GrassRulesLog=1\n"
        "*tundra* = 0.6 ; a comment\nlandscape\\dirt02.dds = 0.25\nsnow01.dds = 0\nSkyrim.esm|0x000C16 = 1\nbroken line\nfield = 2\nNMN_Unknown=1\n");
    Require(!rules.grassListsGrow&&rules.logTextures&&rules.rules.size()==4,"settings and four rules read; other sections ignored");
    Require(rules.problems.size()==3,"a line without '=', a density over 1 and an unknown setting are reported");
    const GroundTexture tundra{"LandscapeTundra01","landscape\\tundra\\t01.dds","Skyrim.esm",0x123,false};
    const GroundTexture dirt{"","Textures\\Landscape\\Dirt02.dds","Skyrim.esm",0x200,true};
    const GroundTexture snow{"SnowGrass","landscape/snow01.dds","Skyrim.esm",0x300,true};
    const GroundTexture byForm{"Grass","landscape\\grass.dds","SKYRIM.ESM",0xC16,false};
    const GroundTexture other{"Grass","landscape\\grass.dds","Mod.esp",0xC16,true};
    int decided=-2;
    Require(rules.Density(tundra,&decided)==0.6f&&decided==0,"an EditorID with wildcards");
    Require(rules.Density(dirt,&decided)==0.25f&&decided==1,"a texture path, in any case and with or without textures\\");
    Require(rules.Density(snow,&decided)==0&&decided==2,"a texture's file name; density 0 though it has a grass list");
    Require(rules.Density(byForm,&decided)==1&&decided==3,"plugin and form ID, in any case, with 0x");
    Require(rules.Density(other,&decided)==0&&decided==-1,"no rule: with NMN_GrassListsGrow=0 nothing grows");
    const GrassRules none;
    Require(none.Density(other)==1&&none.Density(tundra)==0,"no rules: the grass lists decide");
    const GrassRules first("[NMN_GrassRules]\n*tundra* = 0.3\nLandscapeTundra01 = 0.9\n");
    Require(first.Density(tundra)==0.3f,"the first matching rule decides");
    Require(GrassRules("[NMN_GrassRules]\n; a note\n*Tundra* =  0.3\n").Canonical()==GrassRules("[NMN_GrassRules]\n*tundra*=0.3\n").Canonical(),"comments, spacing and case do not change the rules");
    const GrassRules mixed("[NMN_GrassRules]\nNMN_MixPatchUnits=400\nNMN_MixScatter=0.2\nA = 1 : Meadow 70, Steppe 20, Reeds\nB = 0.5 : Tall 2 1\nC = 1 : Bad -1\nD = 1 : \nNMN_MixScatter=2\n");
    Require(mixed.rules.size()==4&&mixed.patchUnits==400&&mixed.scatter==0.2f,"four rules and the drifts' settings read (a scatter of 2 is refused)");
    const auto& abc=mixed.rules[0].mix;
    Require(abc.size()==3&&abc[0].look=="Meadow"&&abc[0].weight==70&&abc[1].look=="Steppe"&&abc[1].weight==20&&abc[2].look=="Reeds"&&abc[2].weight==1,"a mix: names, weights, and 1 where none is written");
    Require(mixed.rules[1].mix.size()==1&&mixed.rules[1].mix[0].look=="Tall 2"&&mixed.rules[1].mix[0].weight==1,"a look named with a number takes its weight after it");
    Require(mixed.rules[2].mix.empty()&&mixed.rules[3].mix.empty()&&mixed.rules[2].density==1,"a bad mix leaves the rule growing the main look");
    Require(mixed.problems.size()==3,"a negative weight, an empty mix and a scatter out of range are reported");
    Require(GrassRules("[NMN_GrassRules]\nA = 1 : Meadow 70\n").Canonical()!=GrassRules("[NMN_GrassRules]\nA = 1 : Meadow 60\n").Canonical(),"a mix change is a rules change");
    const GrassRules meshes("[NMN_GrassRules]\n*tundra* = 0.5\n[NMN_MeshRules]\nNMN_MeshRulesLog=1\nlandscape\\dirtcliffs\\* = 0.8 : Meadow 80, Curly 20\nmossrock*.dds = 0.3\nSkyrim.esm|000C16 = 1\nNMN_Other=1\nCliff = 2\n[Other]\nIgnored = 1\n");
    Require(meshes.rules.size()==1&&meshes.meshRules.size()==2&&meshes.logMeshTextures&&meshes.meshesFollowGround,"the ground rule and two mesh rules read, the listing on, meshes following the ground by default");
    Require(!GrassRules("[NMN_MeshRules]\nNMN_MeshesFollowGround=0\n").meshesFollowGround&&GrassRules("[NMN_MeshRules]\nNMN_MeshesFollowGround=0\n").Canonical()!=GrassRules("").Canonical(),"following the ground can be switched off, and that is a rules change");
    Require(meshes.meshRules[0].mix.size()==2&&meshes.meshRules[0].density==0.8f&&meshes.meshRules[1].density==0.3f,"a mesh rule takes a density and a mix");
    Require(meshes.problems.size()==3,"a form ID, an unknown mesh setting and a density out of range are reported ("+std::to_string(meshes.problems.size())+")");
    Require(meshes.DecideMesh("Textures\\Landscape\\DirtCliffs\\DirtCliff01.dds")==0&&meshes.DecideMesh("data/textures/landscape/dirtcliffs/x.dds")==0,"a mesh rule matches a path in any case, with or without data\\textures\\, either slash");
    Require(meshes.DecideMesh("textures\\rocks\\MossRock02.dds")==1&&meshes.DecideMesh("textures\\rocks\\rock02.dds")==-1&&meshes.DecideMesh("")==-1,"a file name with a wildcard; no match and no texture grow nothing");
    Require(meshes.Density({"LandscapeTundra01","",""})==0.5f,"ground rules are unchanged by the mesh section");
    Require(GrassRules("[NMN_MeshRules]\nA = 1\n").Canonical()!=GrassRules("[NMN_MeshRules]\nA = 0.5\n").Canonical()&&GrassRules("[NMN_MeshRules]\nA = 1\n").Canonical()!=GrassRules("[NMN_GrassRules]\nA = 1\n").Canonical(),"a mesh rule change is a rules change, and a mesh rule is no ground rule");
    {
        std::string many="[NMN_MeshRules]\n";for(unsigned i=0;i<300;++i)many+="t"+std::to_string(i)+" = 1\n";
        const GrassRules capped(many);
        Require(capped.meshRules.size()==GrassRules::kMaxMeshRules&&capped.problems.size()==300-GrassRules::kMaxMeshRules,"at most 254 mesh rules, the rest reported");
    }
    {
        const GrassRules tuned("[NMN_GrassRules]\nNMN_GrassUnderPlants=0\n[NMN_MeshRules]\nNMN_MeshEdgeFalloffUnits=16\n");
        const GrassRules plain("");
        Require(!tuned.grassUnderPlants&&tuned.meshEdgeUnits==16&&tuned.problems.empty()&&plain.grassUnderPlants&&plain.meshEdgeUnits==48,"grass under plants and the mesh edge read, with their defaults");
        Require(GrassRules("[NMN_GrassRules]\nNMN_GrassUnderPlants=0\n").Canonical()!=plain.Canonical()&&GrassRules("[NMN_MeshRules]\nNMN_MeshEdgeFalloffUnits=16\n").Canonical()!=plain.Canonical(),"each is a rules change");
        const GrassRules seasonal("[NMN_GrassRules]\nNMN_Seasons_V1.09.esp|00754E = 1 : Meadow 1\nNMN_Other=1\n");
        Require(seasonal.rules.size()==1&&seasonal.problems.size()==1&&seasonal.Density({"","","NMN_Seasons_V1.09.esp",0x00754E,false})==1&&seasonal.Density({"","","Other.esp",0x00754E,false})==0,
            "a rule may name NMN_Seasons.esp|FormID; an unknown NMN_ setting is still reported");
        const GrassRules wide("[NMN_MeshRules]\nNMN_MeshEdgeFalloffUnits=600\n");
        Require(wide.problems.size()==1&&wide.meshEdgeUnits==48,"a mesh edge past 512 is reported and the default kept");
        const GrassRules steep("[NMN_MeshRules]\nNMN_MeshMaxSlope=65\n"),tooSteep("[NMN_MeshRules]\nNMN_MeshMaxSlope=89\n");
        Require(steep.meshMaxSlope==65&&steep.problems.empty()&&plain.meshMaxSlope==45&&steep.Canonical()!=plain.Canonical(),"the mesh slope limit read, 45 by default, a rules change");
        Require(tooSteep.problems.size()==1&&tooSteep.meshMaxSlope==45,"a mesh slope past 80 is reported and the default kept");
    }
    {
        const GrassRules zoned("[NMN_GrassRules]\nNMN_AreaBlendUnits=2048\n*tundra* = 0.5\n[NMN_Area: Tundra , Reach*]\n*tundra* = 1 : Steppe 60, Meadow 40\nNMN_MixScatter=0.3\nbroken\n"
            "[NMN_Area:]\nA = 1\n[NMN_Area Tundra]\nB = 1\n[NMN_Area:Snow]\n*snow* = 0\nSkyrim.esm|000C16 = 0.25\n[NMN_MeshRules]\nmoss*.dds = 1\n");
        Require(zoned.areaBlend==2048&&zoned.rules.size()==1&&zoned.meshRules.size()==1&&zoned.areas.size()==2,"the band, one ground rule, one mesh rule and two area sections read");
        const auto& tundraArea=zoned.areas[0];const auto& snowArea=zoned.areas[1];
        Require(tundraArea.regions.size()==2&&tundraArea.regions[0]=="Tundra"&&tundraArea.regions[1]=="Reach*"&&tundraArea.line==4&&tundraArea.rules.size()==1&&tundraArea.rules[0].mix.size()==2,
            "an area's regions split at commas and trimmed, its line, its rule and mix");
        Require(snowArea.title=="Snow"&&snowArea.rules.size()==2&&snowArea.rules[1].density==0.25f,"an area rule may name Plugin|FormID");
        Require(zoned.problems.size()==4,"a setting in an area, a line without '=', an area naming no region and a bad header are reported ("+std::to_string(zoned.problems.size())+")");
        Require(zoned.DecideIn(0,tundra)==0&&zoned.DecideIn(1,tundra)==-1&&zoned.DecideIn(1,snow)==0&&zoned.DecideIn(1,byForm)==1&&zoned.DecideIn(7,tundra)==-1&&zoned.Density(tundra)==0.5f,
            "each area decides by its own rules, first match; the file's own rules are unchanged");
        Require(GrassRules::AreaNames("Tundra","WeatherTundra")&&GrassRules::AreaNames("tundra","Tundra")&&!GrassRules::AreaNames("Tundra","WeatherTundraMarsh")&&
            GrassRules::AreaNames("Tundra*","WeatherTundraMarsh")&&GrassRules::AreaNames("WeatherReach","WEATHERREACH")&&!GrassRules::AreaNames("","WeatherReach")&&!GrassRules::AreaNames("Reach",""),
            "an area names regions by EditorID, any case, wildcards, the 'Weather' left out or not");
        Require(GrassRules("[NMN_GrassRules]\nA = 1\n").Canonical().find("area")==std::string::npos&&GrassRules("[NMN_GrassRules]\nA = 1\n").Canonical()!=GrassRules("[NMN_GrassRules]\nA = 1\n[NMN_Area:Reach]\n").Canonical(),
            "a file without areas reads as before; adding one is a rules change");
        Require(GrassRules("[NMN_Area:Reach]\nA = 1\n").Canonical()!=GrassRules("[NMN_Area:Reach]\nA = 0.5\n").Canonical()&&GrassRules("[NMN_Area:Reach]\nA = 1\n").Canonical()!=GrassRules("[NMN_Area:Tundra]\nA = 1\n").Canonical()&&
            GrassRules("[NMN_GrassRules]\nNMN_AreaBlendUnits=100\n[NMN_Area:Reach]\n").Canonical()!=GrassRules("[NMN_Area:Reach]\n").Canonical(),"an area rule, an area's regions and the band are rules changes");
        std::string many;for(unsigned i=0;i<70;++i)many+="[NMN_Area:R"+std::to_string(i)+"]\nA = 1\n";
        const GrassRules capped(many);
        Require(capped.areas.size()==kMaxAreas&&capped.problems.size()==70-kMaxAreas&&GrassRules("[NMN_GrassRules]\nNMN_AreaBlendUnits=-5\n").problems.size()==1,"at most 64 areas, the rest reported; a negative band refused");
    }
    {
        const GrassRules named("[NMN_GrassRules]\nA = 1 : Meadow 70, Curly 30\n[NMN_MeshRules]\nB = 1 : meadow 100, Reeds 10\n[NMN_Area:Reach]\nC = 1 : Pampas 80, CURLY 20\n");
        const auto looks=named.NamedLooks();
        Require(looks==std::vector<std::string>{"Meadow","Curly","Reeds","Pampas"},"the names a file uses: ground, mesh and area rules, once each whatever their case, in the order first named");
        Require(GrassRules("[NMN_Area:Reach]\nC = 1 : Pampas 100\n").NamedLooks()==std::vector<std::string>{"Pampas"},"a name only an area section uses is named");
        const GrassRules plain("");
        Require(plain.cityMeshesOnly&&!GrassRules("[NMN_MeshRules]\nNMN_CityMeshesOnly=0\n").cityMeshesOnly&&GrassRules("[NMN_MeshRules]\nNMN_CityMeshesOnly=0\n").Canonical()!=plain.Canonical(),
            "cities grow grass on meshes alone unless switched off, and the switch is a rules change");
        Require(GrassRules("[NMN_GrassRules]\nNMN_CityMeshesOnly=0\n").problems.size()==1&&GrassRules("[NMN_GrassRules]\nNMN_CityMeshesOnly=0\n").cityMeshesOnly,"in [NMN_GrassRules] it is an unknown setting, reported");
    }
    {
        const GrassRules listed("[NMN_MeshBlacklist]\nMeshes\\Landscape\\Bridges\\*  ; road bridges\nRockPile*.nif\nSkyrim.esm|0x088640\nUpdate.esm|ZZ\n|0x10\nBridge01.nif = 0\n[NMN_MeshRules]\nreachdirt01.dds = 1\n");
        Require(listed.meshBlacklist.size()==3&&listed.meshBlacklist[0].pattern=="Meshes\\Landscape\\Bridges\\*"&&listed.meshBlacklist[2].line==4&&listed.meshRules.size()==1,
            "three blacklist lines read, comment cut, with their lines; the next section reads on");
        Require(listed.problems.size()==3,"a bad form ID, a form without its plugin and a line with '=' are reported ("+std::to_string(listed.problems.size())+")");
        const FormName none{},bridgeBase{"Skyrim.esm",0x088640},otherBase{"Skyrim.esm",0x022468},placed{"Skyrim.esm",0x0001B2E7};
        Require(listed.Blacklists(NormalizeModelPath("Landscape\\Bridges\\Bridge01.nif"),placed,otherBase)&&listed.Blacklists(NormalizeModelPath("data/meshes/LANDSCAPE/bridges/snow/bridge01.nif"),none,none),
            "a model under the path, any case, either slash, with or without data\\meshes\\, deeper folders too");
        Require(listed.Blacklists(NormalizeModelPath("Clutter\\RockPile01.NIF"),none,none)&&!listed.Blacklists(NormalizeModelPath("Clutter\\Rock01.nif"),none,none)&&!listed.Blacklists("",none,none),
            "a file name with a wildcard; another model, or none, is not named");
        Require(listed.Blacklists("architecture\\x.nif",none,bridgeBase)&&listed.Blacklists("",bridgeBase,none)&&!listed.Blacklists("architecture\\x.nif",placed,otherBase)&&
            !listed.Blacklists("architecture\\x.nif",FormName{"",0x088640},FormName{"Dawnguard.esm",0x088640}),
            "a form names the object or its base by plugin and local ID; another plugin, or none, is not it");
        const GrassRules plain("");
        Require(plain.meshBlacklist.empty()&&plain.Canonical()==GrassRules("[NMN_MeshBlacklist]\n").Canonical()&&plain.Canonical()!=GrassRules("[NMN_MeshBlacklist]\nA.nif\n").Canonical()&&
            GrassRules("[NMN_MeshBlacklist]\nA.nif\n").Canonical()!=GrassRules("[NMN_MeshBlacklist]\nB.nif\n").Canonical(),"an empty blacklist reads as none; each line is a rules change");
        Require(NormalizeModelPath("Data\\Meshes\\A\\B.nif")=="a\\b.nif"&&NormalizeTexturePath("Data/Textures/A/B.dds")=="a\\b.dds"&&NormalizeTexturePath("meshes\\a.dds")=="meshes\\a.dds",
            "model paths lose data\\meshes\\, texture paths data\\textures\\, each only its own");
    }
    {
        struct Location {const char* keyword=nullptr;const Location* parentLoc=nullptr;bool HasKeywordString(std::string_view k) const {return keyword&&k==keyword;}};
        struct World {const World* parentWorld=nullptr;const Location* location=nullptr;};
        const Location hold{"LocTypeHold"},city{"LocTypeCity",&hold},district{"LocTypeDwelling",&city},wild{"LocTypeHold"};
        const World tamriel{},whiterun{&tamriel,&district},walled{&tamriel,&wild},open{nullptr,&city};
        Location loopA{"LocTypeDwelling"},loopB{"LocTypeDwelling",&loopA};loopA.parentLoc=&loopB;
        const World looped{&tamriel,&loopA};
        Require(IsCityWorld(&whiterun)&&IsCityLocation(&city)&&!IsCityWorld(&walled)&&!IsCityWorld(&open)&&!IsCityWorld(&tamriel)&&!IsCityWorld<World>(nullptr)&&!IsCityWorld(&looped),
            "a city's own worldspace: a parent world and a city location up its parents; not the open world, a worldspace of no city, nor a cycle");
    }
    std::cout<<"Grass rules: wildcards, EditorID, path, file name, form, first match, grass lists for the rest, mixes, mesh rules, grass under plants, the mesh edge, areas, the names areas use, cities on meshes alone, the mesh blacklist: PASS\n";
}
void CheckAreas() {
    auto square=[](float x0,float y0,float x1,float y1){return AreaOutline{x0,y0,x1,y0,x1,y1,x0,y1};};
    const float units=600;
    const AreaShape alone({square(0,0,40960,40960)},4096,3*units);
    Require(!alone.Empty()&&alone.Outlines()==1&&alone.BorderEdges()==4&&alone.Inside(20480,20480)&&!alone.Inside(-100,100),"one outline: its four edges, inside and out");
    Require(alone.Membership(20480,20480)==1&&alone.Membership(-10000,20480)==0&&std::abs(alone.Membership(0,20480)-0.5f)<1e-4f&&
        std::abs(alone.Membership(1024,20480)-0.75f)<1e-3f&&std::abs(alone.Membership(-1024,20480)-0.25f)<1e-3f,"a straight ramp across the band, half on the outline");
    Require(alone.Standing(20480,20480)==1&&alone.Standing(-20000,20480)==0&&alone.Standing(100,20480)==-1&&alone.CellStanding(5,5)==1&&alone.CellStanding(-6,5)==0,"spots and cells wholly in, out, or for their drift to decide");
    Require(AreaShape({square(0,0,40960,40960)},4096,3*units).CellsInside()==alone.CellsInside()&&alone.CellsInside()>=16,"the same outline shapes alike");
    const AreaShape turned({AreaOutline{0,0,0,40960,40960,40960,40960,0,0,0}},4096,3*units);
    Require(turned.BorderEdges()==4&&std::abs(turned.Membership(1024,20480)-0.75f)<1e-3f,"an outline either way round, closed or not");
    const AreaShape pair({square(0,0,40960,40960),square(40960,0,81920,40960)},4096,3*units);
    Require(pair.BorderEdges()==6&&pair.Membership(40960,20480)==1&&pair.Standing(40960,20480)==1&&std::abs(pair.Membership(81920,20480)-0.5f)<1e-4f,"regions drawn side by side join, the shared edge no border");
    const AreaShape over({square(0,0,40960,40960),square(20480,20480,61440,61440)},4096,3*units);
    Require(over.Membership(40960,30000)==1&&over.Membership(30000,40960)==1&&std::abs(over.Membership(61440,50000)-0.5f)<1e-4f&&std::abs(over.Membership(40960,10000)-0.5f)<1e-4f,
        "a region over another joins it: the edges inside the other are no border");
    const AreaShape strip({square(0,-200000,40960,200000)},4096,3*units);
    unsigned outsideHeld=0,insideMissed=0,deepIn=0,deepOut=0,band=0,bandHeld=0,splits=0,differ=0;
    for(int i=0;i<4000;++i) {
        const float y=-180000.0f+static_cast<float>(i)*90.0f;
        outsideHeld+=AreaHolds(strip,0,-2048-3*units-50,y,units);insideMissed+=!AreaHolds(strip,0,2048+3*units+50,y,units);
        deepIn+=AreaHolds(strip,0,1500,y,units);deepOut+=AreaHolds(strip,0,-1500,y,units);
        for(float x=-2000;x<=2000;x+=500) {++band;bandHeld+=AreaHolds(strip,0,x,y,units);}
        const float x=static_cast<float>(i%41)*100-2000;
        if(PatchCell(x,y,units).hash==PatchCell(x+3,y+2,units).hash&&AreaHolds(strip,0,x,y,units)!=AreaHolds(strip,0,x+3,y+2,units))++splits;
        differ+=AreaHolds(strip,0,0,y,units)!=AreaHolds(strip,1,0,y,units);
    }
    const float share=static_cast<float>(bandHeld)/static_cast<float>(band);
    Require(outsideHeld==0&&insideMissed==0,"beyond the band, out and in, every spot decided by its side");
    Require(deepIn>3*deepOut&&deepIn>2400&&deepOut<1600,"deeper in the band, more drifts held ("+std::to_string(deepIn)+" against "+std::to_string(deepOut)+")");
    Require(share>0.4f&&share<0.6f,"about half the band held ("+std::to_string(share)+")");
    Require(splits==0,"a drift is held or not as a whole");
    Require(AreaHolds(strip,0,100,7000,units)==AreaHolds(strip,0,100,7000,units),"the same spot always decides the same");
    Require(differ>1000,"each section draws its own drifts ("+std::to_string(differ)+" of 4000 spots differ)");
    const AreaShape hard({square(0,0,40960,40960)},0,3*units);
    Require(AreaHolds(hard,0,5,20480,units)&&!AreaHolds(hard,0,-5,20480,units)&&hard.Membership(5,20480)==1&&hard.Membership(-5,20480)==0,"a band of 0 follows the outline");
    Require(AreaShape({AreaOutline{0,0,1,1},AreaOutline{0,0,std::numeric_limits<float>::quiet_NaN(),5,5,5}},4096,0).Empty(),"outlines of fewer than three points or with a non-number are left out");
    WorldAreas world;world.units=units;
    world.sections={std::make_shared<const AreaShape>(std::vector<AreaOutline>{square(0,0,40960,40960)},4096.0f,3*units),nullptr,std::make_shared<const AreaShape>(std::vector<AreaOutline>{square(-40960,0,81920,40960)},4096.0f,3*units)};
    Require(AreasAt(&world,20480,20480)==0b101&&AreasAt(&world,-20480,20480)==0b100&&AreasAt(&world,20480,-20000)==0&&AreasAt(nullptr,20480,20480)==0,"the sections holding a spot");
    std::cout<<"Areas: outlines and their union, the band's ramp, whole drifts deciding it, each section apart, a hard border, the sections at a spot: PASS\n";
}
std::string PlantJson(const std::string& id,unsigned triangles0,float z,float phase,float normal,const std::string& extra="",const std::string& surface="",bool blooms=false) {
    auto lod=[&](unsigned triangles) {
        std::string v;
        for(unsigned t=0;t<triangles;++t)for(unsigned k=0;k<3;++k) {
            const float x=k==1?4.0f:0.0f,y=k==2?4.0f:0.0f,h=static_cast<float>(t)+z+(k==0?0:10);
            const bool bloom=blooms&&t%2==1;
            v+=(v.empty()?"":",")+std::to_string(x)+","+std::to_string(y)+","+std::to_string(h)+",0,0,"+std::to_string(normal)+(bloom?",0.9,0.1,0.5,0.5,":",0.4,0.6,0.2,0.5,")+std::to_string(k/2.0)+",0.5,"+std::to_string(phase)+(bloom?",0":",1");
            if(!surface.empty())v+=","+std::to_string(k==1?1.0:0.0)+","+std::to_string(k==2?1.0:0.5)+","+surface;
        }
        return "{\"stride\":"+std::string(surface.empty()?"14":"17")+",\"vertices\":["+v+"]}";
    };
    return "{\"format\":\"NMN_Plant\",\"version\":"+std::string(surface.empty()?"1":"2")+",\"id\":\""+id+"\",\"name\":\"Test\",\"author\":\"\",\"license\":\"CC0-1.0\",\"generator\":{},"
        "\"height\":10,\"radius\":4,\"instance\":{\"scaleMin\":0.8,\"scaleMax\":1.2,\"tiltMaxDegrees\":6,\"hueJitter\":0.03,\"valueJitter\":0.1},"
        "\"motion\":{\"stiffness\":1.5,\"branchAmplitude\":2,\"flutterAmplitude\":0.5,\"flutterFrequency\":6,\"foldLimitDegrees\":80},"
        "\"far\":{\"color\":\"#6f8a3c\",\"coverage\":0.3}"+extra+",\"variants\":[{\"lods\":["+lod(triangles0)+","+lod(2)+","+lod(1)+"]}]}";
}
std::string FileText(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary);return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
}
void CheckSplitPresets(const std::filesystem::path& folder) {
    const std::vector<std::string> regions{"WeatherTundra","WeatherReach","WeatherFallForest","WeatherPineForest","WeatherVolcanicTundra","WeatherTundraMarsh","WeatherSnow","WeatherCoast","VolcanicAsh01",""};
    std::vector<GroundTexture> grounds;std::vector<std::string> presets,texts;
    for(const auto& entry:std::filesystem::directory_iterator(folder/"Areas"/"Tundra"))presets.push_back(StyleOf(entry.path().filename().string()));
    for(const auto& preset:presets) {
        texts.push_back(FileText(folder/RulesFileName(preset,Season::None)));Require(!texts.back().empty(),preset+": its rules file");
        std::string_view text=texts.back(),name;
        while(!text.empty()) {
            const auto end=text.find('\n');auto line=SeasonText::Trim(text.substr(0,end));text=end==text.npos?std::string_view{}:text.substr(end+1);
            if(line.starts_with(";\"")&&line.ends_with("\"")) {name=line.substr(2,line.size()-3);continue;}
            const auto bar=line.find('|'),equals=line.find('=');
            if(name.empty()||line.starts_with(';')||bar==line.npos||equals==line.npos)continue;
            const std::string id(SeasonText::Trim(line.substr(bar+1,equals-bar-1)));
            GroundTexture ground{std::string(name),"",std::string(line.substr(0,bar)),static_cast<std::uint32_t>(std::strtoul(id.c_str(),nullptr,16)),false};name={};
            if(std::none_of(grounds.begin(),grounds.end(),[&](const GroundTexture& g){return g.editorId==ground.editorId;}))grounds.push_back(std::move(ground));
        }
    }
    auto told=[](const GrassRule& rule) {
        if(rule.density<=0)return std::string{"nothing"};
        std::string out=std::to_string(rule.density);for(const auto& entry:rule.mix)out+=" "+LowerText(entry.look)+":"+std::to_string(entry.weight);return out;
    };
    auto grows=[&](const GrassRules& rules,const GroundTexture& ground,const std::string& region) {
        for(std::size_t a=0;a<rules.areas.size();++a) {
            const auto& own=rules.areas[a].regions;
            if(std::none_of(own.begin(),own.end(),[&](const std::string& name){return GrassRules::AreaNames(name,region);}))continue;
            if(const int d=rules.DecideIn(a,ground);d>=0)return told(rules.areas[a].rules[static_cast<std::size_t>(d)]);
        }
        const int d=rules.Decide(ground);return d<0?std::string{rules.grassListsGrow?"its grass list":"nothing"}:told(rules.rules[static_cast<std::size_t>(d)]);
    };
    unsigned asked=0,byStyle=0,apart=0;std::string first;
    for(std::size_t a=0;a<presets.size();++a)for(std::size_t b=0;b<presets.size();++b) {
        GrassRules laid(texts[a]);const GrassRules base(texts[a]),whole(texts[b]);unsigned files=0;
        for(const auto& area:std::filesystem::directory_iterator(folder/"Areas")) {
            const auto file=area.path()/(presets[b]+".ini");const auto text=FileText(file);
            Require(!text.empty(),"a style for each area: "+file.string());
            const auto note=laid.Lay(GrassRules(text,true),file.filename().string());++files;
            if(a!=b)std::cout<<"  "<<presets[a]<<" + "<<area.path().filename().string()<<": "<<presets[b]<<": "<<note<<"\n";
        }
        for(const auto& problem:laid.styleProblems)std::cout<<"  "<<problem<<"\n";
        Require(files==9&&laid.problems.empty()&&laid.styleProblems.empty()&&laid.NamedLooks().size()<=255,"nine areas laid without a complaint");
        for(const auto& ground:grounds)for(const auto& region:regions) {
            const int d=laid.Decide(ground);const bool styled=d>=0&&!laid.rules[static_cast<std::size_t>(d)].from.empty();
            const bool shared=std::any_of(laid.areas.begin(),laid.areas.end(),[&](const AreaSection& s){return !s.from.empty()&&
                std::any_of(s.regions.begin(),s.regions.end(),[&](const std::string& name){return GrassRules::AreaNames(name,region);})&&
                std::any_of(s.rules.begin(),s.rules.end(),[&](const GrassRule& r){return GrassRules::Matches(r,ground);});});
            ++asked;byStyle+=styled||shared;const auto now=grows(laid,ground,region),then=grows(styled||shared?whole:base,ground,region);
            if(now==then)continue;
            if(!apart++)first=presets[a]+" with "+presets[b]+"'s areas, "+ground.editorId+" in "+(region.empty()?"no region":region)+": "+now+", not "+then;
        }
        std::cout<<"  "<<presets[a]<<" with every area as "<<presets[b]<<": "<<laid.NamedLooks().size()<<" looks and plants\n";
    }
    std::cout<<"  "<<asked<<" grounds and regions asked, "<<byStyle<<" a style's, "<<apart<<" apart"<<(apart?", the first "+first:std::string{})<<"\n";
    Require(!apart,"a preset cut into its areas grows as itself");
}
void CheckMeshFile() {
    const std::string ground="[NMN_GrassRules]\nLTundra01 = 1 : Steppe\n",old="[NMN_MeshRules]\nNMN_MeshMaxSlope=60\nNMN_CityMeshesOnly=0\nroof.dds = 1 : Straw\n[NMN_MeshBlacklist]\nbridge.nif\n";
    const std::string own="[NMN_MeshRules]\nNMN_MeshEdgeFalloffUnits=8\nwrfieldgrass01.dds = 1 : Meadow\nsgrass01.dds = 0.5 : Moss\n[NMN_MeshBlacklist]\nroads\\*\n";
    GrassRules apart(ground+old);
    Require(apart.meshSections&&apart.groundSections&&!GrassRules(ground).meshSections&&!GrassRules(own).groundSections&&GrassRules("[NMN_MeshBlacklist]\n").meshSections&&GrassRules("[NMN_Area:Reach]\n").groundSections,
        "a rules file knows whether it has mesh sections, and ground ones");
    apart.TakeMeshes(GrassRules(own),"Lawn_MeshRules.ini");
    Require(apart.meshRules.size()==2&&apart.DecideMesh("roof.dds")<0&&apart.DecideMesh("architecture/whiterun/WRFieldGrass01.dds")==0&&apart.meshBlacklist.size()==1&&apart.rules.size()==1&&apart.meshProblems.empty(),
        "the file stands in for the rules file's mesh rules and blacklist; the ground's stay");
    Require(apart.meshEdgeUnits==8&&apart.meshMaxSlope==45&&apart.cityMeshesOnly&&LineOf(apart.meshRules[1])=="line 4 of Lawn_MeshRules.ini"&&LineOf(apart.meshBlacklist[0])=="line 6 of Lawn_MeshRules.ini",
        "its settings too, those it leaves out as they come; its lines named with it");
    const auto looks=apart.NamedLooks();
    Require(looks==std::vector<std::string>{"Steppe","Meadow","Moss"}&&apart.Canonical()==GrassRules(ground+own).Canonical(),"the same grass as with its lines in the rules file");
    apart.Lay(GrassRules("[NMN_MeshRules]\nWRFieldGrass01.dds = 1 : Meadow 25, Poppy 5\n",true),"Areas\\Whiterun\\Flowery.ini");
    Require(apart.meshRules.size()==2&&apart.meshRules[0].mix.size()==2&&apart.meshRules[1].pattern=="sgrass01.dds"&&apart.styleProblems.empty()&&apart.areas.empty()&&apart.rules.size()==1,"a city's style changes that city's texture alone");
    GrassRules bad(ground);bad.TakeMeshes(GrassRules("roof.dds = 1\n[NMN_GrassRules]\nLSnow01 = 1\n"),"b.ini");
    Require(bad.meshProblems.size()==2&&bad.rules.size()==1&&bad.meshRules.empty(),"ground rules in it, and no mesh section, are reported and left out");
    std::cout<<"Mesh rules in a file of their own, and a city's style over them: PASS\n";
}
void CheckAreaStyles() {
    std::vector<std::string> problems;
    const auto chosen=ReadAreaChoices(" Tundra: Flowers ,Fall Forest:Red",problems);
    Require(chosen==std::vector<AreaChoice>{{"Tundra","Flowers"},{"Fall Forest","Red"}}&&problems.empty()&&AreaChoicesText(chosen)=="Tundra: Flowers, Fall Forest: Red"&&
        ReadAreaChoices(AreaChoicesText(chosen),problems)==chosen&&ReadAreaChoices("  ",problems).empty()&&problems.empty(),"the areas' styles read, written and read again; none for an empty value");
    Require(ReadAreaChoices("Tundra, : Red, Reach: a/b, Snow:, tundra: Red, TUNDRA: Dry,",problems)==std::vector<AreaChoice>{{"tundra","Red"}}&&problems.size()==6,
        "no style, no area, a name no file can have, an area given twice and an empty part are left out and reported ("+std::to_string(problems.size())+")");
    Require(StyleFileName("Red",Season::None)=="Red.ini"&&StyleFileName("Red",Season::Winter)=="Red.Winter.ini"&&StyleOf("Red.ini")=="Red"&&StyleOf("Red tall.WINTER.INI")=="Red tall"&&
        StyleOf("Red.txt").empty()&&StyleOf(".ini").empty()&&!ValidFileName(StyleOf(".Winter.ini"))&&!ValidFileName(StyleOf("Red.old.ini")),"a style's files, the seasons' own too, and the style a file belongs to");
    {
        auto files=[](std::vector<std::string> there){return [there=std::move(there)](const std::string& name){return std::find(there.begin(),there.end(),name)==there.end()?std::string{}:"text of "+name;};};
        const auto winter=ChooseStyleFile("Red",Season::Winter,files({"Red.ini","Red.Winter.ini"})),summer=ChooseStyleFile("Red",Season::Summer,files({"Red.ini","Red.Winter.ini"}));
        const auto all=ChooseStyleFile("Red",Season::None,files({"Red.ini","Red.Winter.ini"})),lost=ChooseStyleFile("Red",Season::Summer,files({"Red.Winter.ini"}));
        Require(winter.file=="Red.Winter.ini"&&winter.season&&winter.text=="text of Red.Winter.ini"&&summer.file=="Red.ini"&&!summer.season&&!summer.text.empty()&&all.file=="Red.ini"&&lost.text.empty()&&lost.file=="Red.ini",
            "a season's own file, else the style's for all year, else none");
    }
    {
        const std::vector<AreaStyles> areas{{"Ash",{"Dry"}},{"Reach",{"Dry","Green"}},{"Tundra",{"dry","Green","Red"}}};
        Require(EveryStyle(areas)==std::vector<std::string>{"Dry","Green","Red"},"every style once, whatever its case");
        const auto dry=ChooseEverywhere(areas,"Dry"),green=ChooseEverywhere(areas,"green");
        Require(dry==std::vector<AreaChoice>{{"Ash","Dry"},{"Reach","Dry"},{"Tundra","dry"}}&&green==std::vector<AreaChoice>{{"Reach","Green"},{"Tundra","Green"}}&&ChooseEverywhere(areas,"").empty(),
            "one style for all: the areas that have it, the rest as the grass mod");
        Require(ChosenEverywhere({},areas)==""&&ChosenEverywhere(dry,areas)=="Dry"&&ChosenEverywhere(green,areas)=="Green"&&!ChosenEverywhere(WithStyle(dry,"Tundra","Red"),areas)&&
            !ChosenEverywhere(WithStyle(dry,"Ash",""),areas)&&!ChosenEverywhere({{"Ash","Gone"}},areas)&&!ChosenEverywhere({{"Gone","Dry"}},areas),"the style all areas share, none, or a mixture");
        Require(StyleIn(dry,"reach")=="Dry"&&StyleIn(dry,"Coast").empty()&&WithStyle({},"Ash","")==std::vector<AreaChoice>{}&&WithStyle({},"Ash","Dry")==std::vector<AreaChoice>{{"Ash","Dry"}}&&
            WithStyle(WithStyle(dry,"ash","Red"),"ASH","")==std::vector<AreaChoice>{{"Reach","Dry"},{"Tundra","dry"}},"one area's style changed, added and taken away");
    }
    const auto size=[](const AreaSection& s){return s.regions.front()=="Volcanic"?1.0:s.regions.front()=="Reach"?3.0:s.regions.front()=="Tundra"?4.0:s.regions.front()=="Pine"?8.0:0.5;};
    const std::string base="[NMN_GrassRules]\nNMN_GrassListsGrow=0\nNMN_MixPatchUnits=800\nLTundra01 = 1 : Pampas\nLPine01 = 1 : Poppy\nLRocks01 = 0.5 : Meadow\nLField01 = 1 : Meadow\n"
        "[NMN_Area:Tundra, Reach]\nLField01 = 1 : Curly\n[NMN_Area:Volcanic]\nLRocks01 = 1 : Dry\n[NMN_MeshRules]\nroof.dds = 1 : Straw\n[NMN_MeshBlacklist]\nbridge.nif\n";
    const std::string flowers="[NMN_GrassRules]\nLTundra01 = 0.8 : Flowers\n[NMN_Area:Tundra]\nLField01 = 0.7 : Flowers\n[NMN_MeshRules]\nroof.dds = 0.3 : Flowers\n[NMN_MeshBlacklist]\ngate.nif\n";
    const GroundTexture tundra{"LTundra01","","",0,false},pine{"LPine01","","",0,false},rocks{"LRocks01","","",0,false},field{"LField01","","",0,false};
    auto grows=[](const GrassRules& rules,const GroundTexture& ground,std::initializer_list<const char*> regions) {
        for(std::size_t a=0;a<rules.areas.size();++a) {
            const auto& own=rules.areas[a].regions;
            if(std::none_of(own.begin(),own.end(),[&](const std::string& name){return std::any_of(regions.begin(),regions.end(),[&](const char* r){return GrassRules::AreaNames(name,r);});}))continue;
            if(const int d=rules.DecideIn(a,ground);d>=0)return rules.areas[a].rules[static_cast<std::size_t>(d)].mix.front().look;
        }
        const int d=rules.Decide(ground);return d<0?std::string{}:rules.rules[static_cast<std::size_t>(d)].mix.front().look;
    };
    {
        GrassRules laid(base);const auto told=laid.Lay(GrassRules(flowers,true),"Areas\\Tundra\\Flowers.ini");laid.OrderAreas(size);
        Require(laid.problems.empty()&&laid.styleProblems.empty()&&!laid.grassListsGrow&&laid.patchUnits==800,"the rules file's settings stay");
        Require(grows(laid,tundra,{"Tundra"})=="Flowers"&&grows(laid,tundra,{})=="Flowers"&&grows(laid,field,{"Tundra"})=="Flowers"&&grows(laid,field,{"Reach"})=="Curly"&&grows(laid,field,{"Pine"})=="Meadow"&&
            grows(laid,pine,{"Pine"})=="Poppy"&&grows(laid,rocks,{"Tundra"})=="Meadow","an area's own ground grows its style anywhere, the shared ground within the area only, the other areas as before");
        Require(laid.areas.size()==3&&laid.areas[0].title=="Reach"&&laid.areas[0].line==8&&laid.areas[0].from.empty()&&told.find("in place of [NMN_Area:Tundra, Reach] (line 8)")!=std::string::npos,
            "the region is taken from the rules file's own section, which keeps its others: "+told);
        Require(laid.DecideMesh("roof.dds")==0&&laid.meshRules[0].density==0.3f&&laid.meshRules.size()==1&&laid.meshBlacklist.size()==2,"its mesh rule first, its blacklist line added");
        const auto looks=laid.NamedLooks();
        Require(std::find(looks.begin(),looks.end(),"Pampas")==looks.end()&&std::find(looks.begin(),looks.end(),"Straw")==looks.end()&&std::find(looks.begin(),looks.end(),"Flowers")!=looks.end(),
            "a look only a replaced rule grew is not named any more");
        Require(LineOf(laid.rules[0])=="line 2 of Areas\\Tundra\\Flowers.ini"&&LineOf(laid.rules[1])=="line 5","a rule's line with its file, for the log");
        Require(laid.Canonical()!=GrassRules(base).Canonical()&&laid.Canonical().find("style area tundra")!=std::string::npos,"a style laid is a rules change");
    }
    {
        const std::string deep="[NMN_GrassRules]\nLPine01 = 1 : Fern\n[NMN_Area:Pine]\nLRocks01 = 1 : Moss\nLField01 = 1 : Fern\n",dry="[NMN_GrassRules]\nLVolcanic01 = 1 : Ember\n[NMN_Area:Volcanic]\nLPine01 = 1 : Ember\n";
        for(const bool pineFirst:{true,false}) {
            GrassRules laid(base);
            laid.Lay(GrassRules(pineFirst?deep:dry,true),"a");laid.Lay(GrassRules(pineFirst?dry:deep,true),"b");laid.OrderAreas(size);
            Require(grows(laid,pine,{"Pine"})=="Fern"&&grows(laid,pine,{"Pine","Volcanic"})=="Ember"&&grows(laid,rocks,{"Pine"})=="Moss"&&grows(laid,field,{"Pine","Volcanic"})=="Fern"&&laid.styleProblems.empty(),
                "the area inside another decides there, whichever was chosen first");
        }
        GrassRules own(base);own.Lay(GrassRules(deep,true),"a");own.OrderAreas(size);
        Require(grows(own,rocks,{"Pine","Volcanic"})=="Dry"&&own.areas.back().title=="Pine","the rules file's own section for the inner area keeps deciding there");
    }
    {
        GrassRules laid(base);
        laid.Lay(GrassRules("[NMN_GrassRules]\nNMN_MixPatchUnits=100\nbroken\nX = 1 : A\nNMN_Seasons.esp|0x10 = 1 : A\n[NMN_MeshRules]\nNMN_MeshesFollowGround=0\n",true),"a.ini");
        Require(laid.styleProblems.size()==3&&laid.styleProblems[0].starts_with("a.ini, line 2: NMN_MixPatchUnits")&&laid.patchUnits==800&&laid.meshesFollowGround&&laid.rules.size()==6&&laid.problems.empty(),
            "a style's settings and its bad line are reported with its file and left out ("+std::to_string(laid.styleProblems.size())+")");
        laid.Lay(GrassRules("[NMN_GrassRules]\nx = 1 : B\nY = 1 : B\n",true),"b.ini");
        Require(laid.styleProblems.size()==4&&laid.styleProblems[3].starts_with("b.ini: 1 of its rules")&&grows(laid,{"X","","",0,false},{})=="A"&&grows(laid,{"Y","","",0,false},{})=="B"&&laid.rules[2].pattern=="Y",
            "a texture two styles name grows the first one's, and is reported");
        std::string many;for(unsigned i=0;i<62;++i)many+="[NMN_Area:R"+std::to_string(i)+"]\nA = 1\n";
        GrassRules full(many);full.Lay(GrassRules("[NMN_Area:A]\nB = 1\n[NMN_Area:B]\nB = 1\n[NMN_Area:C]\nB = 1\n",true),"c.ini");
        Require(full.areas.size()==kMaxAreas&&full.styleProblems.size()==1,"at most 64 sections with the styles'");
        std::string meshes="[NMN_MeshRules]\n";for(unsigned i=0;i<GrassRules::kMaxMeshRules;++i)meshes+="t"+std::to_string(i)+" = 1\n";
        GrassRules capped(meshes);capped.Lay(GrassRules("[NMN_MeshRules]\nA = 1\nt3 = 0.5\n",true),"d.ini");
        Require(capped.meshRules.size()==GrassRules::kMaxMeshRules&&capped.styleProblems.size()==1&&capped.DecideMesh("a")==0&&capped.meshRules[1].density==0.5f,"at most 254 mesh rules with the styles', which come first");
        Require(GrassRules::Covers("VolcanicAsh*","VolcanicAsh0?")&&GrassRules::Covers("WeatherReach","reach")&&GrassRules::Covers("Reach","WeatherReach")&&!GrassRules::Covers("Tundra","Tundra*")&&!GrassRules::Covers("Tundra","TundraMarsh"),
            "a style takes the regions it names, not a wider name's");
        Require(OutlineSize({0,0,4,0,4,2,0,2})==8&&OutlineSize({0,2,4,2,4,0,0,0})==8&&OutlineSize({0,0,4,0,0,3})==6&&OutlineSize({})==0&&OutlineSize({1,1})==0,"the land in an outline, either way round");
    }
    std::cout<<"Area styles: the choices, the files, the page's lists, laid over the rules, one area inside another, limits: PASS\n";
}
void CheckSettingsWrites() {
    constexpr std::string_view section="[nmn_grasssystem]";
    const std::string crlf="\xEF\xBB\xBF; a note\r\n[NMN_GrassSystem]\r\nNMN_Enabled=1\r\nNMN_Brightness = 1.0   ; how bright\r\n[Other]\r\nNMN_Brightness=3\r\n";
    const auto bright=SetIniValue(crlf,section,"nmn_brightness","1.25");
    Require(bright&&*bright=="\xEF\xBB\xBF; a note\r\n[NMN_GrassSystem]\r\nNMN_Enabled=1\r\nNMN_Brightness = 1.25   ; how bright\r\n[Other]\r\nNMN_Brightness=3\r\n",
        "a setting is changed in its line, its spacing, comment, line ends and mark kept, and no other section's");
    const auto added=SetIniValue(crlf,section,"NMN_Season","3");
    Require(added&&added->find("; how bright\r\nNMN_Season=3\r\n[Other]")!=std::string::npos&&Ini(*added).Integer("NMN_Season",0,0,5)==3,"a key the section lacks is added below its last one");
    const std::string twice="[NMN_GrassSystem]\nNMN_Enabled=0\nNMN_Enabled=1";
    const auto off=SetIniValue(twice,section,"NMN_Enabled","0");
    Require(off&&*off=="[NMN_GrassSystem]\nNMN_Enabled=0\nNMN_Enabled=0"&&!Ini(*off).Boolean("NMN_Enabled",true),"of two lines with the key the one that counts, the last, is changed");
    const auto end=SetIniValue("[NMN_GrassSystem]\nNMN_Enabled=1",section,"NMN_TreeCards","1");
    Require(end&&*end=="[NMN_GrassSystem]\nNMN_Enabled=1\nNMN_TreeCards=1\n","a key is added after a last line without an end");
    const auto blank=SetIniValue("[NMN_GrassSystem]\nNMN_GrassLook=\n",section,"NMN_GrassLook","Lawn");
    Require(blank&&*blank=="[NMN_GrassSystem]\nNMN_GrassLook=Lawn\n","a blank value is filled in");
    const auto noted=SetIniValue("[NMN_GrassSystem]\n; NMN_Enabled=1\n",section,"NMN_Enabled","0");
    Require(noted&&*noted=="[NMN_GrassSystem]\nNMN_Enabled=0\n; NMN_Enabled=1\n","a commented key is not the key");
    Require(!SetIniValue("NMN_Enabled=1\n",section,"NMN_Enabled","0")&&!SetIniValue("",section,"NMN_Enabled","0"),"a file without the section is left alone");
    Require(*SetIniValue(crlf,section,"NMN_Brightness","1.0")==crlf,"the same value changes nothing");
    const std::string a="[NMN_GrassSystem]\nNMN_Enabled=1\n",b="[NMN_GrassSystem]\nNMN_Enabled=0\n";
    IniReload reload;reload.Loaded(a);
    Require(!reload.Observe(a)&&!reload.Observe(b)&&reload.Observe(b)&&!reload.Observe(b),"an edit is taken once two polls agree");
    Require(reload.Observe(a,true)&&!reload.Observe(a,true),"the plugin's own write is taken at once, and only once");
    Require(reload.Observe(b+std::string(200000,';'),true)&&!reload.Observe("",true),"rules of any sensible length reload; an empty file never does");
    for(auto key:{"NMN_Enabled","NMN_TreeCards","NMN_Season","NMN_Brightness","NMN_AmbientStrength","NMN_WindLeast","NMN_BloodAmount","NMN_GrassLook","NMN_GrassRules","NMN_AreaStyles"})
        Require(std::find(kLightKeys.begin(),kLightKeys.end(),key)!=kLightKeys.end(),std::string("the page's ")+key+" rebuilds nothing");
    std::cout<<"Settings: written in place from the game, reloaded at once or after two polls: PASS\n";
}
void CheckPlants() {
    {
        Json::Value v;std::string error;
        Require(Json::Parse("{\"a\":[1,2.5e1,-0],\"b\":\"x\\u00e9\\n\",\"c\":true,\"d\":null}",v,error)&&v.Find("a")->items[1].number==25&&v.Find("b")->text=="x\xC3\xA9\n"&&v.Find("c")->boolean,"JSON: objects, arrays, numbers, escapes");
        for(const char* bad:{"{\"a\":1,}","[1 2]","\"a\x01\"","{\"a\":01}","[1]x","{\"a\" 1}"})Require(!Json::Parse(bad,v,error)&&!error.empty(),std::string("JSON refuses ")+bad);
    }
    PlantAsset plant;std::string error;
    Require(ReadPlant(PlantJson("test_plant",4,0,0.25f,1),plant,error),"a valid plant reads: "+error);
    Require(plant.id=="test_plant"&&plant.variants.size()==1&&plant.Triangles(0)==4&&plant.Triangles(2)==1&&plant.stiffness==1.5f&&std::abs(plant.height-13)<0.01f,"its levels, motion and height (from the geometry)");
    Require(std::abs(plant.farColor[0]-std::pow(0x6f/255.0f,2.2f))<1e-4f,"far colour in linear light");
    auto refused=[&](const std::string& json,const char* what){PlantAsset p;std::string why;Require(!ReadPlant(json,p,why)&&!why.empty(),std::string("refused: ")+what);};
    refused(PlantJson("Bad Id",4,0,0.25f,1),"an id with capitals and a space");
    {
        PlantAsset p;std::string why;
        Require(!ReadPlant(PlantJson("too_many",1025,0,0.25f,1),p,why)&&why.find("over its 1024")!=std::string::npos,"1025 triangles at LOD 0 are over the cap: "+why);
        const bool read=ReadPlant(PlantJson("most_allowed",1024,0,0.25f,1),p,why);
        Require(read||why.find("triangles")==std::string::npos,"1024 triangles at LOD 0 are within the cap: "+why);
        Require(kPlantTriangles[0]==1024&&kPlantTriangles[1]==256&&kPlantTriangles[2]==64,"the cap is 1024 / 256 / 64");
    }
    refused(PlantJson("floating",4,5,0.25f,1),"a plant whose lowest point is 5 units up");
    refused(PlantJson("phase_one",4,0,1,1),"a phase of 1");
    refused(PlantJson("flat_normal",4,0,0.25f,0.5f),"a normal half a unit long");
    refused("{\"format\":\"NMN_Plant\",\"version\":4}","version 4");
    Require(plant.variants[0][0][0].surface[0]==0.125f&&plant.variants[0][0][0].surface[1]==0.125f,"a version 1 vertex reads the flat tile's middle");
    {
        PlantAsset v2;Require(ReadPlant(PlantJson("petal_plant",4,0,0.25f,1,"","6"),v2,error),"a version 2 plant reads: "+error);
        float expected[2];SurfaceUV(6,1,0.5f,expected);
        const auto& corner=v2.variants[0][0][1];
        Require(std::abs(corner.surface[0]-expected[0])<1e-6f&&std::abs(corner.surface[1]-expected[1])<1e-6f,"its vertices read their tile (6, the petal) at their u, v");
        Require(std::abs(expected[0]-(2+1.0f/32+30.0f/32)/4)<1e-6f&&std::abs(expected[1]-(1+1.0f/32+15.0f/32)/4)<1e-6f,"tile 6 is column 2, row 1, its surface in the middle 30/32");
        refused(PlantJson("bad_tile",4,0,0.25f,1,"","16"),"a surface tile of 16");
        refused(PlantJson("half_tile",4,0,0.25f,1,"","2.5"),"a surface tile of 2.5");
        std::string mixed=PlantJson("mixed",4,0,0.25f,1,"","3");const auto at=mixed.find("\"version\":2");mixed.replace(at,11,"\"version\":1");
        refused(mixed,"a version 1 file with 17 numbers a vertex");
    }
    {
        auto v3=[](const std::string& texture,const std::string& tile="0") {
            std::string json=PlantJson("card_plant",4,0,0.25f,1,texture,tile);const auto at=json.find("\"version\":2");json.replace(at,11,"\"version\":3");return json;
        };
        const std::string good=",\"texture\":{\"diffuse\":\"textures\\\\plants\\\\card.dds\",\"alpha\":0.4}";
        PlantAsset v3plant;Require(ReadPlant(v3(good),v3plant,error),"a version 3 plant reads: "+error);
        Require(v3plant.Textured()&&v3plant.texture=="textures\\plants\\card.dds"&&v3plant.alpha==0.4f,"its texture and alpha threshold");
        const auto& corner=v3plant.variants[0][0][1];
        Require(corner.surface[0]==1&&corner.surface[1]==0.5f,"its vertices keep the texture's own u and v");
        Require(!plant.Textured(),"a version 1 plant has no texture");
        refused(v3(""),"a version 3 file without its texture");
        refused(v3(",\"texture\":{\"diffuse\":\"C:\\\\textures\\\\card.dds\",\"alpha\":0.4}"),"a texture path with a drive");
        refused(v3(",\"texture\":{\"diffuse\":\"textures\\\\..\\\\..\\\\card.dds\",\"alpha\":0.4}"),"a texture path climbing out");
        refused(v3(",\"texture\":{\"diffuse\":\"textures\\\\plants\\\\card.png\",\"alpha\":0.4}"),"a texture that is not a DDS");
        refused(v3(",\"texture\":{\"diffuse\":\"textures\\\\plants\\\\card.dds\",\"alpha\":2}"),"an alpha threshold of 2");
        refused(v3(good,"1"),"a textured vertex on tile 1");
        Require(std::abs(v3plant.bitsColor[0]-0x6f/255.0f)<1e-4f&&std::abs(v3plant.bitsColor[1]-0x8a/255.0f)<1e-4f&&std::abs(v3plant.bitsColor[2]-0x3c/255.0f)<1e-4f,"a textured plant's bits take its far colour as written");
        Require(v3plant.bloom==1,"a textured plant counts as all bloom (v0.2.42): its texture does not say");
        Require(ValidTexturePath("textures/plants/x.DDS")&&ValidTexturePath("Textures\\a..b\\x.dds")&&!ValidTexturePath("textures\\x.dds\\..")&&!ValidTexturePath("meshes\\x.dds")&&!ValidTexturePath("textures\\x|y.dds"),"texture paths: slashes and case, '..' only as a step, textures\\ only, no wildcard");
    }
    {
        const auto close=[](const float* a,float r,float g,float b){return std::abs(a[0]-r)<1e-4f&&std::abs(a[1]-g)<1e-4f&&std::abs(a[2]-b)<1e-4f;};
        const auto linear=[](float c){return std::pow(c,2.2f);};
        Require(close(plant.bitsColor,linear(0.4f),linear(0.6f),linear(0.2f)),"a plant without flowers throws its leaves' colour");
        PlantAsset blooming;Require(ReadPlant(PlantJson("blooming",4,0,0.25f,1,"","",true),blooming,error),"a flowering plant reads: "+error);
        Require(close(blooming.bitsColor,linear(0.9f),linear(0.1f),linear(0.5f)),"a flowering plant throws its flowers' colour");
        const auto leafPetals=[&](const char* red,const char* why,float r,float g,float b) {
            std::string json=PlantJson("leaf_petals",4,0,0.25f,1,"","",true);
            const std::string from=",0.9,0.1,0.5,0.5,";
            for(std::size_t at=json.find(from);at!=std::string::npos;at=json.find(from,at+1)) {
                json.replace(at,from.size(),std::string(",")+red+",0.5,");
                const auto end=json.find(",0",json.find(",0.5,0.250000",at)+12);
                json.replace(end,2,",1");
            }
            PlantAsset petals;Require(ReadPlant(json,petals,error),std::string(why)+" reads: "+error);
            Require(petals.variants[0][0][3].foliage==1&&close(petals.bitsColor,linear(r),linear(g),linear(b)),why);
        };
        leafPetals("0.7,0.2,0.2","red petals written as foliage give the bits their colour",0.7f,0.2f,0.2f);
        leafPetals("0.5,0.3,0.6","purple petals written as foliage give the bits their colour",0.5f,0.3f,0.6f);
        PlantAsset olive;
        {
            std::string json=PlantJson("olive_stem",4,0,0.25f,1);
            Require(ReadPlant(json,olive,error)&&close(olive.bitsColor,linear(0.4f),linear(0.6f),linear(0.2f)),"green tissue stays the leaves'");
        }
        const auto row=BuildPlantSet({blooming},9).rows[0];
        Require(row.extra[1]==blooming.bitsColor[0]&&row.extra[2]==blooming.bitsColor[1]&&row.extra[3]==blooming.bitsColor[2],"the bits' colour goes to the grass events");
        Require(plant.bloom==0&&olive.bloom==0&&blooming.bloom>0.05f&&blooming.bloom<0.95f&&row.bloom[0]==blooming.bloom,
            "a plant's bloom is its flowers' share by area ("+std::to_string(blooming.bloom)+"), none with only leaves, and goes to the grass events");
    }
    unsigned shipped=0;
    for(const auto& entry:std::filesystem::directory_iterator(NMN_PLANTS_DIR)) {
        if(entry.path().extension()!=".json")continue;
        std::ifstream file(entry.path(),std::ios::binary);const std::string text((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        PlantAsset p;Require(ReadPlant(text,p,error),entry.path().filename().string()+": "+error);
        Require(p.id==entry.path().stem().string(),entry.path().filename().string()+": the file is named by its id");
        ++shipped;
    }
    Require(shipped>=14,"the shipped plants are found");
    std::vector<PlantAsset> two{plant,plant};two[1].id="second";
    const auto set=BuildPlantSet(std::move(two),7);
    Require(set.rows.size()==2&&set.vertices.size()==2*(12+6+3)&&set.rows[1].ranges[0]==21&&set.rows[1].ranges[1]==12&&set.rows[0].ranges[4]==18&&set.rows[0].ranges[5]==3&&set.revision==7&&set.Variants(1)==1&&set.Triangles(1,0)==4&&set.Triangles(1,2)==1&&set.plants[1].variants.empty(),"the pool lists every level in order");
    Require(set.rows[0].motion[0]==1.5f&&BuildPlantSet({plant},8,0.5f).rows[0].motion[0]==0.75f,"a plant's stiffness, times NMN_WindStiffness (v0.2.31)");
    std::cout<<"Plants: JSON, "<<shipped<<" shipped plants valid, the brief's refusals, the pooled set, version 2's surface: PASS\n";
}
std::vector<std::uint8_t> TestDds(unsigned width,unsigned height,unsigned mips,const char* kind) {
    std::vector<std::uint8_t> file(128,0);
    auto put=[&](std::size_t at,std::uint32_t v){std::memcpy(file.data()+at,&v,4);};
    put(0,0x20534444);put(4,124);put(8,0x1|0x2|0x4|0x1000|0x20000);put(12,height);put(16,width);put(28,mips);put(76,32);
    const std::string k=kind;std::size_t texel=4;bool block=false;
    if(k=="rgba"||k=="bgra") {put(80,0x41);put(88,32);put(92,k=="rgba"?0xFFu:0xFF0000u);put(96,0xFF00u);put(100,k=="rgba"?0xFF0000u:0xFFu);put(104,0xFF000000u);}
    else if(k=="dxt1") {put(80,0x4);file[84]='D';file[85]='X';file[86]='T';file[87]='1';block=true;texel=8;}
    else {put(80,0x4);file[84]='D';file[85]='X';file[86]='1';file[87]='0';file.resize(148,0);put(128,k=="bc7"?98u:29u);put(132,3);put(140,1);block=k=="bc7";texel=block?16:4;}
    for(unsigned m=0;m<mips;++m) {
        const std::size_t s=std::max(1u,width>>m),t=std::max(1u,height>>m);
        file.resize(file.size()+(block?std::max<std::size_t>(1,(s+3)/4)*std::max<std::size_t>(1,(t+3)/4)*texel:s*t*texel),0x80);
    }
    return file;
}
void CheckSurfaceAtlas() {
    SurfaceImage image;std::string error;
    auto rgba=TestDds(256,256,7,"rgba");
    Require(ReadSurfaceAtlas(rgba.data(),rgba.size(),image,error),"an uncompressed atlas with mips reads: "+error);
    Require(image.size==256&&image.mips==7&&image.format==DXGI_FORMAT_R8G8B8A8_UNORM&&image.offsets[1]==256*256*4&&image.rowPitches[6]==16&&image.bytes.size()==rgba.size()-128,"its size, mips, format and layout");
    auto bgra=TestDds(128,128,1,"bgra");Require(ReadSurfaceAtlas(bgra.data(),bgra.size(),image,error)&&image.format==DXGI_FORMAT_B8G8R8A8_UNORM&&image.mips==1,"B8G8R8A8 without mips reads: "+error);
    auto bc7=TestDds(512,512,8,"bc7");Require(ReadSurfaceAtlas(bc7.data(),bc7.size(),image,error)&&image.format==DXGI_FORMAT_BC7_UNORM&&image.rowPitches[0]==128*16&&image.mips==8,"BC7 reads: "+error);
    auto refused=[&](std::vector<std::uint8_t> file,const char* what){SurfaceImage i;std::string why;Require(!ReadSurfaceAtlas(file.data(),file.size(),i,why)&&!why.empty(),std::string("refused: ")+what);};
    refused(TestDds(256,128,1,"rgba"),"a texture that is not square");
    refused(TestDds(96,96,1,"rgba"),"a size that is not a power of two");
    refused(TestDds(256,256,1,"dxt1"),"BC1, which loses the colour and light channels");
    refused(TestDds(256,256,1,"srgb"),"an sRGB format");
    auto cut=TestDds(256,256,1,"rgba");cut.resize(cut.size()/2);refused(cut,"pixel data cut short");
    refused(std::vector<std::uint8_t>(200,7),"a file that is not a DDS");
    const auto shippedPath=std::filesystem::path(NMN_PLANTS_DIR).parent_path()/"NMN_SurfaceAtlas.dds";
    std::ifstream file(shippedPath,std::ios::binary);const std::vector<std::uint8_t> shipped((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    Require(ReadSurfaceAtlas(shipped.data(),shipped.size(),image,error),"the shipped atlas reads: "+error);
    Require(image.size==1024&&image.mips==7&&image.format==DXGI_FORMAT_R8G8B8A8_UNORM,"the shipped atlas: 1024, mips down to 4 texels a tile, uncompressed");
    const auto* flat=image.bytes.data()+(40*1024+40)*4;
    Require(flat[0]==128&&flat[1]==128&&flat[2]==128&&flat[3]==255,"the shipped atlas's tile 0 is flat");
    std::cout<<"Surface atlas: uncompressed, BGRA and BC7 read; the wrong shapes and formats refused; the shipped atlas: PASS\n";
}
void CheckDdsImage() {
    DdsImage image;std::string error;
    auto bc7=TestDds(1024,2048,12,"bc7");
    Require(ReadDdsImage(bc7.data(),bc7.size(),image,error),"a tall BC7 texture with its mips reads: "+error);
    Require(image.width==1024&&image.height==2048&&image.mips==12&&image.format==DXGI_FORMAT_BC7_UNORM&&image.rowPitches[0]==256*16&&image.offsets[1]==256*512*16&&image.rowPitches[11]==16,
        "its size, mips, format and layout");
    Require(image.FormatName()=="BC7"&&image.bytes.size()==bc7.size()-148,"its name and its bytes, the headers left out");
    auto dxt1=TestDds(256,64,9,"dxt1");
    Require(ReadDdsImage(dxt1.data(),dxt1.size(),image,error)&&image.format==DXGI_FORMAT_BC1_UNORM&&image.rowPitches[0]==64*8&&image.mips==9,"BC1 (DXT1) reads: "+error);
    auto rgba=TestDds(256,128,1,"rgba");Require(ReadDdsImage(rgba.data(),rgba.size(),image,error)&&image.format==DXGI_FORMAT_R8G8B8A8_UNORM&&image.rowPitches[0]==1024,"uncompressed RGBA reads: "+error);
    auto bgra=TestDds(64,64,7,"bgra");Require(ReadDdsImage(bgra.data(),bgra.size(),image,error)&&image.format==DXGI_FORMAT_B8G8R8A8_UNORM&&image.mips==7,"BGRA reads: "+error);
    auto srgb=TestDds(32,32,1,"srgb");Require(ReadDdsImage(srgb.data(),srgb.size(),image,error)&&image.format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,"an sRGB format reads as it is stored: "+error);
    auto many=TestDds(64,64,20,"rgba");Require(ReadDdsImage(many.data(),many.size(),image,error)&&image.mips==7,"more mips than the texture has are cut to its chain: "+error);
    auto refused=[&](std::vector<std::uint8_t> file,const char* what){DdsImage i;std::string why;Require(!ReadDdsImage(file.data(),file.size(),i,why)&&!why.empty(),std::string("refused: ")+what);};
    auto cut=TestDds(512,512,10,"bc7");cut.resize(cut.size()-8);refused(cut,"pixel data cut short");
    auto cube=TestDds(64,64,1,"rgba");{const std::uint32_t caps2=0x200|0xFC00;std::memcpy(cube.data()+112,&caps2,4);}refused(cube,"a cube map");
    auto odd=TestDds(64,64,1,"rgba");{const std::uint32_t mask=0xFF;std::memcpy(odd.data()+104,&mask,4);}refused(odd,"a pixel layout it does not know");
    refused(std::vector<std::uint8_t>(200,7),"a file that is not a DDS");
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    Require(ReadDdsImage(bc7.data(),bc7.size(),image,error),"the BC7 texture again");
    ComPtr<ID3D11ShaderResourceView> view;
    Require(MakeDdsTexture(device.Get(),image,view,error)&&view,"it is made as a texture: "+error);
    D3D11_SHADER_RESOURCE_VIEW_DESC made{};view->GetDesc(&made);
    Require(made.Format==DXGI_FORMAT_BC7_UNORM&&made.Texture2D.MipLevels==12,"in its own format, with every mip");
    std::cout<<"Plant textures from the work folder: BC1 to BC7 and RGBA of any shape read, their mips cut to the chain, the rest refused, made on a device: PASS\n";
}
void CheckWorkFolder() {
    const auto root=std::filesystem::temp_directory_path()/("NMN_WorkFolderCheck_"+std::to_string(GetCurrentProcessId()));
    std::filesystem::remove_all(root);
    struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} cleanup{root};
    const auto looks=root/"SKSE"/"Plugins"/"NMN_GrassSystem"/"GrassLooks";std::filesystem::create_directories(looks);
    std::filesystem::create_directories(root/"textures"/"plants");
    std::ofstream(looks/"New.ini")<<"[NMN_GrassLook]\n";std::ofstream(root/"textures"/"plants"/"lily.dds")<<"DDS ";
    Require(!ReadWorkFolder("").On()&&ReadWorkFolder("").problem.empty(),"none set: none used, nothing to warn of");
    Require(!ReadWorkFolder("Mods\\GrassMOD").On()&&!ReadWorkFolder("Mods\\GrassMOD").problem.empty(),"a path without its drive is refused, with the reason");
    const auto quoted=ReadWorkFolder("\""+PathText(root)+"\"");
    Require(!quoted.On()&&quoted.problem.find("quotes")!=std::string::npos,"a quoted path is refused and the quotes named, not taken off");
    Require(!ReadWorkFolder(PathText(root/"missing")).On(),"a folder that is not there is refused");
    const auto work=ReadWorkFolder(PathText(root));
    Require(work.On()&&work.problem.empty()&&work.note.empty(),"the mod's own folder is used: "+work.problem+work.note);
    Require(ReadWorkFolder(PathText(root)+"\\").folder==work.folder,"a last backslash makes no difference");
    Require(ReadWorkFolder(PathText(root/"textures")).On()&&!ReadWorkFolder(PathText(root/"textures")).note.empty(),"a folder without SKSE\\Plugins\\NMN_GrassSystem is used, with a note");
    const std::filesystem::path data="Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks";
    Require(work.Find(data/"New.ini")==root/"SKSE"/"Plugins"/"NMN_GrassSystem"/"GrassLooks"/"New.ini","a file the work folder holds is read from it");
    Require(work.Find(data/"Missing.ini")==data/"Missing.ini","a file it lacks is read through Data");
    Require(WorkFolder{}.Find(data/"New.ini")==data/"New.ini","without a work folder every file is read through Data");
    Require(work.Own("textures\\plants\\lily.dds")==root/"textures"/"plants"/"lily.dds"&&IsFile(work.Own("textures\\plants\\lily.dds")),"a texture's game path is its file in the work folder");
    Require(work.Own("Data/../Other/x.ini").empty()&&work.Own("textures\\..\\..\\x.dds").empty()&&work.Own("C:\\Windows\\x.ini").empty()&&work.Own("Data").empty(),"nothing outside Data is looked for there");
    const auto wide=root/L"Tr\u00E1vn\u00EDk";std::filesystem::create_directories(wide/"SKSE"/"Plugins"/"NMN_GrassSystem");
    Require(PathFromText(PathText(wide))==wide&&ReadWorkFolder(PathText(wide)).On(),"a folder named in UTF-8 is found, and named back the same");
    std::cout<<"Work folder: read and checked, files there first and Data's for the rest, textures mapped, nothing outside Data, UTF-8 names: PASS\n";
}
void CheckSpecies() {
    SpeciesMix mix;mix.weight[0]=0.7f;mix.weight[1]=0.2f;mix.weight[5]=0.1f;
    const MixPatches patches{400,0.15f};
    std::array<unsigned,kMaxSpecies> count{};unsigned same=0,pairs=0,total=0;
    for(int y=0;y<1500;++y)for(int x=0;x<1500;++x) {
        const float px=x*16.0f+3.1f,py=y*16.0f-7.7f;
        const auto s=PickSpecies(mix,px,py,patches);++count[s];++total;
        if(x%8==0) {++pairs;same+=PickSpecies(mix,px+16,py,patches)==s;}
    }
    auto share=[&](unsigned s){return static_cast<double>(count[s])/total;};
    Require(std::abs(share(0)-0.7)<0.05&&std::abs(share(1)-0.2)<0.04&&std::abs(share(5)-0.1)<0.03,"a mix's shares hold over a field ("+std::to_string(share(0))+", "+std::to_string(share(1))+", "+std::to_string(share(5))+")");
    Require(count[0]+count[1]+count[5]==total,"only the mix's species grow");
    Require(static_cast<double>(same)/pairs>0.75,"neighbouring clumps mostly share their species: drifts, not salt and pepper ("+std::to_string(static_cast<double>(same)/pairs)+")");
    Require(PickSpecies(mix,1234.5f,-987.25f,patches)==PickSpecies(mix,1234.5f,-987.25f,patches),"the same spot picks the same species");
    SpeciesMix one;one.weight[7]=1;
    Require(PickSpecies(one,5,5,patches)==7&&PickSpecies(SpeciesMix{},5,5,patches)==0,"one species needs no draw; no mix is the main look");
    SpeciesMix withPlant;withPlant.weight[0]=0.3f;withPlant.weight[2]=0.2f;withPlant.weight[4]=0.5f;
    MixPatches under=patches;under.plants=1u<<4;
    SpeciesMix grassOnly=withPlant;grassOnly.weight[4]=0;
    unsigned plantClumps=0,covered=0,bare=0,ownAgree=0,clumps=0;
    for(int y=0;y<300;++y)for(int x=0;x<300;++x) {
        const float px=x*16.0f+1.3f,py=y*16.0f-2.9f;
        const auto code=PickClump(withPlant,px,py,under);++clumps;
        ownAgree+=OwnSpecies(code)==PickSpecies(withPlant,px,py,under);
        if(OwnSpecies(code)==4) {++plantClumps;covered+=UnderSpecies(code)==PickSpecies(grassOnly,px,py,under)+1;}
        else bare+=UnderSpecies(code)==0;
    }
    Require(ownAgree==clumps&&plantClumps>clumps/4&&covered==plantClumps&&bare==clumps-plantClumps,"a plant's clump grows its mix's grass under it, as that grass alone picks it ("+std::to_string(covered)+" of "+std::to_string(plantClumps)+")");
    SpeciesMix plantsOnly;plantsOnly.weight[4]=1;
    Require(PickClump(plantsOnly,5,5,under)==4&&PickClump(withPlant,7,7,patches)==PickSpecies(withPlant,7,7,patches),"a mix of plants alone grows nothing under them; no plants marked, the plain pick");
    SpeciesMix high;high.weight[0]=0.4f;high.weight[40]=0.3f;high.weight[255]=0.3f;SpeciesMix low=mix;low.Trim();high.Trim();
    Require(low.top==6&&high.top==256&&MainLookOnly().top==1&&EmptyMix().top==0,"a mix ends past its highest species");
    SpeciesMix blend=EmptyMix();AddMix(blend,low,0.5f);Require(blend.top==6,"a blend ends where its mixes do");AddMix(blend,high,0.5f);
    Require(blend.top==256&&std::abs(blend.weight[255]-0.15f)<1e-6f&&std::abs(blend.weight[0]-0.55f)<1e-6f,"a blend adds its mixes' shares");
    MixPatches tall=patches;tall.plants.set(255);unsigned highs=0,agree=0,spots=0;
    for(int y=0;y<200;++y)for(int x=0;x<200;++x) {
        const float px=x*16.0f+0.7f,py=y*16.0f+4.1f;++spots;agree+=PickSpecies(low,px,py,patches)==PickSpecies(mix,px,py,patches);
        const auto code=PickClump(high,px,py,tall);if(OwnSpecies(code)==255) {++highs;const auto grass=UnderSpecies(code)-1;Require(grass==0||grass==40,"under the last species grows its mix's grass");}
    }
    Require(agree==spots&&highs>spots/6,"a trimmed mix picks as the whole one; the last species grows ("+std::to_string(highs)+")");
    {
        const TuftShape tuft{0.4f,110};double sum=0,step=0,apart=0,spread=0;float least=9,most=0;unsigned n=0;
        for(int y=0;y<500;++y)for(int x=0;x<500;++x) {
            const float px=x*24.0f-6000+2.3f,py=y*24.0f-6000-5.1f,f=TuftFactor(px,py,tuft);
            sum+=f;spread+=(f-1)*(f-1);least=std::min(least,f);most=std::max(most,f);++n;
            step+=std::abs(f-TuftFactor(px+24,py,tuft));apart+=std::abs(f-TuftFactor(px+1100,py,tuft));
        }
        const double mean=sum/n,deviation=std::sqrt(spread/n);
        const std::string said="mean "+std::to_string(mean)+", deviation "+std::to_string(deviation)+", "+std::to_string(least)+" to "+std::to_string(most)+", a step apart "+std::to_string(step/n)+", far apart "+std::to_string(apart/n);
        Require(least>=0.6f&&most<=1.4f&&least<0.68f&&most>1.32f,"tufts keep within their share and use it ("+said+")");
        Require(std::abs(mean-1)<0.02&&deviation>0.12,"a field with tufts keeps its height on average ("+said+")");
        Require(step<apart*0.7,"clumps a step apart stand more alike than clumps far apart ("+said+")");
        Require(TuftFactor(123,456,{0,110})==1&&TuftFactor(123,456,{})==1,"no tufts leave every clump as it was");
        Require(TuftFactor(-812.5f,99.25f,tuft)==TuftFactor(-812.5f,99.25f,tuft)&&TuftFactor(5,5,{9,110})<=1+kTuftMost,"the same spot stands in the same tuft; a share past the most is held");
        std::cout<<"Tufts: "<<said<<": PASS\n";
    }
    for(const unsigned s:{0u,31u,32u,255u})for(const unsigned cut:{0u,1u,64u,127u})for(const float edge:{0.0f,0.37f,1.0f}) {
        float carried=edge+2.0f*static_cast<float>(s)+Marks::kCutEdgeStep*static_cast<float>(cut);
        const float c=std::floor(carried*(1.0f/Marks::kCutEdgeStep));carried-=Marks::kCutEdgeStep*c;const float back=std::floor(carried*0.5f);carried-=2*back;
        Require(c==static_cast<float>(cut)&&back==static_cast<float>(s)&&std::abs(carried-edge)<0.005f,"a blade's edge gives back its cut, species "+std::to_string(s)+" and edge");
    }
    std::cout<<"Species: shares hold, drifts, stable per spot, grass under plants: PASS\n";
}
std::string Contents(ID3DBlob* blob) {return blob?std::string(static_cast<const char*>(blob->GetBufferPointer()),blob->GetBufferSize()):std::string{};}
void CheckSeasonMarks() {
    auto mark=[](std::uint32_t form,std::uint32_t set){return (static_cast<std::uint64_t>(form)<<32)|set;};
    SeasonMarks table;
    table.shown={{0x100,0x900},{0x101,0x901}};
    table.seen={mark(0x100,0x900),mark(0x300,0xA00),mark(0x301,0xA01)};
    table.used={mark(0x100,0x900)};
    auto now=table.seen;
    unsigned rebuilds=0;for(int poll=0;poll<1000;++poll)rebuilds+=ChangedSeasonMark(table,now).rebuild;
    Require(rebuilds==0,"marks the table could not place ask for no rebuild while nothing changes ("+std::to_string(rebuilds)+" in 1000 polls)");
    now.push_back(mark(0x101,0x901));std::ranges::sort(now);
    Require(!ChangedSeasonMark(table,now).rebuild,"a texture marked as the swap files already said asks for none");
    now.push_back(mark(0x302,0xA02));std::ranges::sort(now);
    const auto fresh=ChangedSeasonMark(table,now);Require(fresh.rebuild&&!fresh.gone&&fresh.mark==mark(0x302,0xA02),"a mark never seen asks for one");
    table.seen=now;Require(!ChangedSeasonMark(table,now).rebuild,"and once the table was built with it, for no more");
    auto other=now;for(auto& m:other)if(m==mark(0x100,0x900))m=mark(0x100,0x9FF);
    Require(ChangedSeasonMark(table,other).rebuild,"another season's set on the same texture asks for one");
    std::erase(now,mark(0x100,0x900));const auto gone=ChangedSeasonMark(table,now);
    Require(gone.rebuild&&gone.gone,"a mark the table followed that is taken back asks for one");
    Require(!ChangedSeasonMark({},{}).rebuild,"no marks, no rebuild");
    std::cout<<"Seasons of Skyrim: unplaced marks ask for 0 rebuilds in 1000 polls, a changed season for one: PASS\n";
}
void CheckShaderCache() {
    const std::filesystem::path root=std::filesystem::path(NMN_TEST_OUTPUT).parent_path()/"ShaderCacheCheck";
    std::filesystem::remove_all(root);
    const std::string source="float4 A(float4 p:SV_Position):SV_Target{return float4(X,0,0,1);} float4 B(float4 p:SV_Position):SV_Target{return float4(0,X,0,1);}";
    const D3D_SHADER_MACRO one[]{{"X","1"},{nullptr,nullptr}},two[]{{"X","2"},{nullptr,nullptr}};
    const ShaderJob job{.source=source,.file="Check.hlsl",.entry="A",.target="ps_5_0",.flags=D3DCOMPILE_ENABLE_STRICTNESS,.macros=one};
    const auto compiler=ShaderCompilerVersion();const auto key=ShaderKey(job,compiler);
    Require(key.size()==64&&key==ShaderKey(job,compiler)&&compiler.find(':')!=std::string::npos,"a shader's key is the same each time, and the compiler's own version is known ("+compiler+")");
    {
        auto entry=job;entry.entry="B";auto target=job;target.target="ps_4_0";auto flags=job;flags.flags|=D3DCOMPILE_OPTIMIZATION_LEVEL3;auto macro=job;macro.macros=two;auto none=job;none.macros=nullptr;
        const std::string edited=source+" ";auto text=job;text.source=edited;
        std::vector<std::string> keys{key,ShaderKey(entry,compiler),ShaderKey(target,compiler),ShaderKey(flags,compiler),ShaderKey(macro,compiler),ShaderKey(none,compiler),ShaderKey(text,compiler),ShaderKey(job,compiler+"1")};
        std::ranges::sort(keys);Require(std::ranges::adjacent_find(keys)==keys.end(),"source, entry, target, flags, macros and compiler each make another key");
    }
    std::string error;ComPtr<ID3DBlob> cold,warm,after;
    ShaderCache first(root/"1.0.0-a");Require(first.Compile(job,&cold,error),error);
    Require(first.Stats().compiled==1&&first.Stats().loaded==0&&first.Stats().unwritten==0&&std::filesystem::is_regular_file(first.FileOf(job)),"the first time it is compiled and written");
    ShaderCache again(root/"1.0.0-a");Require(again.Compile(job,&warm,error),error);
    Require(again.Stats().loaded==1&&again.Stats().compiled==0&&Contents(cold.Get())==Contents(warm.Get()),"the next time it is read back, the same bytes");
    ShaderCache other(root/"1.0.0-b");Require(other.Compile(job,after.ReleaseAndGetAddressOf(),error)&&other.Stats().compiled==1&&other.Stats().loaded==0,"another version's folder is another cache");
    const auto file=first.FileOf(job);const auto size=std::filesystem::file_size(file);
    std::string good;{std::ifstream in(file,std::ios::binary);good.assign(std::istreambuf_iterator<char>(in),{});}
    Require(good.size()==size&&size>80,"the file is a header and the shader");
    auto broken=[&](const std::string& bytes,const char* what) {
        {std::ofstream out(file,std::ios::binary|std::ios::trunc);out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));}
        ShaderCache cache(root/"1.0.0-a");ComPtr<ID3DBlob> code;Require(cache.Compile(job,&code,error),error);
        Require(cache.Stats().refused==1&&cache.Stats().compiled==1&&cache.Stats().loaded==0&&Contents(code.Get())==Contents(cold.Get()),std::string(what)+" is compiled again, never used");
        ShaderCache healed(root/"1.0.0-a");Require(healed.Compile(job,code.ReleaseAndGetAddressOf(),error)&&healed.Stats().loaded==1,std::string(what)+" is written over");
    };
    auto flipped=good;flipped[flipped.size()-5]^=1;broken(flipped,"a file with one bit turned");
    broken(good.substr(0,good.size()/2),"a file cut short");broken({},"an empty file");broken(good+"x","a file with something after it");
    auto keyed=good;keyed[8]^=1;broken(keyed,"another shader's file");
    std::filesystem::create_directories(root);{std::ofstream blocked(root/"blocked");blocked<<'x';}
    ShaderCache off(root/"blocked");Require(off.Folder().empty()&&off.Compile(job,after.ReleaseAndGetAddressOf(),error)&&off.Stats().compiled==1,"with no folder to write to, shaders are only compiled");
    auto wrong=job;wrong.entry="Missing";error.clear();Require(!first.Compile(wrong,after.ReleaseAndGetAddressOf(),error)&&!error.empty(),"a shader that does not compile says why and is not kept");
    Require(DefaultShaderCacheFolder().has_filename()&&DefaultShaderCacheFolder().parent_path().filename()=="ShaderCache","the plugin's folder is its version's own");
    const auto folder=root/"programs";
    auto time=[](auto&& run) {const auto start=std::chrono::steady_clock::now();run();return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();};
    UseShaderCache(folder);const Programs* compiled=nullptr;Programs rebuilt;ShaderCache writing(folder),reading(folder);
    double compileMs=time([&]{compiled=PreparePrograms(error);});Require(compiled!=nullptr,error);auto wrote=ProgramCache().Stats();UseShaderCache({});
    if(!wrote.compiled) {compileMs=time([&]{Require(BuildPrograms(writing,rebuilt,error),error);});wrote=writing.Stats();}
    Programs read;const double readMs=time([&]{Require(BuildPrograms(reading,read,error),error);});
    Require(wrote.loaded==0&&reading.Stats().compiled==0&&reading.Stats().loaded==wrote.compiled&&wrote.compiled>30,"every shader is compiled once and then read ("+std::to_string(wrote.compiled)+", "+std::to_string(reading.Stats().loaded)+")");
    Require(Contents(read.vertex.Get())==Contents(compiled->vertex.Get())&&Contents(read.pixelSurface.Get())==Contents(compiled->pixelSurface.Get())&&Contents(read.compute[5].Get())==Contents(compiled->compute[5].Get())&&
        Contents(read.plantPixelTextured.Get())==Contents(compiled->plantPixelTextured.Get())&&Contents(read.cardDrawPixelDepth[1].Get())==Contents(compiled->cardDrawPixelDepth[1].Get())&&Contents(read.crownPixel.Get())==Contents(compiled->crownPixel.Get()),
        "what is read is what this process compiled");
    std::filesystem::remove_all(root);
    std::cout<<"Shader cache: "<<wrote.compiled<<" shaders compiled in "<<compileMs<<" ms, read back in "<<readMs<<" ms, byte for byte; broken, cut, foreign files and another version never used: PASS\n";
}
void CheckEarlyGrass() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    constexpr unsigned width=384,height=256;
    auto texture=[&](unsigned w,unsigned h,DXGI_FORMAT format,UINT bind,ComPtr<ID3D11Texture2D>& out,bool staging=false) {
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=1;d.ArraySize=1;d.Format=format;d.SampleDesc.Count=1;d.BindFlags=bind;
        if(staging) {d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
        HR(device->CreateTexture2D(&d,nullptr,out.ReleaseAndGetAddressOf()));
    };
    struct Scene {ComPtr<ID3D11Texture2D> color,depth,copy,normals,snow,bare,material;ComPtr<ID3D11RenderTargetView> colorView,normalView,snowView,bareView,materialView;ComPtr<ID3D11DepthStencilView> depthWrite;ComPtr<ID3D11ShaderResourceView> depthRead,copyRead;};
    auto scene=[&](unsigned w,unsigned h) {
        Scene s;constexpr UINT both=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE,target=D3D11_BIND_RENDER_TARGET;
        texture(w,h,DXGI_FORMAT_R8G8B8A8_UNORM,target,s.color);texture(w,h,DXGI_FORMAT_R10G10B10A2_UNORM,target,s.normals);texture(w,h,DXGI_FORMAT_R16G16B16A16_FLOAT,target,s.snow);
        texture(w,h,DXGI_FORMAT_R24G8_TYPELESS,both,s.depth);texture(w,h,DXGI_FORMAT_R24G8_TYPELESS,both,s.copy);
        HR(device->CreateRenderTargetView(s.color.Get(),nullptr,&s.colorView));HR(device->CreateRenderTargetView(s.normals.Get(),nullptr,&s.normalView));HR(device->CreateRenderTargetView(s.snow.Get(),nullptr,&s.snowView));
        texture(w,h,DXGI_FORMAT_R8G8B8A8_UNORM,target,s.bare);texture(w,h,DXGI_FORMAT_R8_SNORM,target,s.material);
        HR(device->CreateRenderTargetView(s.bare.Get(),nullptr,&s.bareView));HR(device->CreateRenderTargetView(s.material.Get(),nullptr,&s.materialView));
        D3D11_DEPTH_STENCIL_VIEW_DESC dv{};dv.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;dv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;HR(device->CreateDepthStencilView(s.depth.Get(),&dv,&s.depthWrite));
        D3D11_SHADER_RESOURCE_VIEW_DESC rv{};rv.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;rv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;rv.Texture2D.MipLevels=1;
        HR(device->CreateShaderResourceView(s.depth.Get(),&rv,&s.depthRead));HR(device->CreateShaderResourceView(s.copy.Get(),&rv,&s.copyRead));
        return s;
    };
    auto targetsOf=[](const Scene& s){return EarlyTargets{s.depth.Get(),s.copy.Get(),s.depthRead.Get(),s.copyRead.Get(),s.normalView.Get(),s.snowView.Get(),{s.bareView.Get(),s.materialView.Get()}};};
    const auto s=scene(width,height);auto targets=targetsOf(s);
    std::string error;EarlyGrass pass;Require(pass.Create(device.Get(),error),error);Require(EarlyGrass::Fits(targets),"the copy takes the depth");
    {auto other=scene(64,64);auto wrong=targets;wrong.copy=other.copy.Get();Require(!EarlyGrass::Fits(wrong),"a copy of another size is refused");auto same=targets;same.copy=same.depth;Require(!EarlyGrass::Fits(same),"and the depth itself");}
    const float wall[4]{0.2f,0.8f,0.4f,1},shine[4]{3,2,1,1},black[4]{},skin[4]{0.8f,0.6f,0.5f,0.25f};
    context->ClearRenderTargetView(s.bareView.Get(),skin);context->ClearRenderTargetView(s.materialView.Get(),skin);
    context->ClearRenderTargetView(s.colorView.Get(),black);context->ClearRenderTargetView(s.normalView.Get(),wall);context->ClearRenderTargetView(s.snowView.Get(),shine);
    context->ClearDepthStencilView(s.depthWrite.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,0.99999f,1);
    const D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&viewport);
    Pipeline pipeline;Require(pipeline.Create(device.Get(),8192,error),error);
    Frame frame;for(unsigned i=0;i<1000;++i)frame.lod[i%4].push_back({{static_cast<float>(i%40)*8-160,static_cast<float>(i/40)*10,0},static_cast<float>(i)*2.4f,55+static_cast<float>(i%23),1.6f,12,static_cast<float>(i)});
    Constants constants{};const auto view=TestView();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
    pass.Before(context.Get(),targets);
    auto words=[&](ID3D11Texture2D* from,DXGI_FORMAT format,unsigned each) {
        ComPtr<ID3D11Texture2D> read;texture(width,height,format,0,read,true);context->CopyResource(read.Get(),from);
        D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&map));std::vector<std::uint32_t> out(std::size_t(width)*height*each);
        for(unsigned y=0;y<height;++y)std::memcpy(out.data()+std::size_t(y)*width*each,static_cast<const char*>(map.pData)+std::size_t(y)*map.RowPitch,std::size_t(width)*each*4);
        context->Unmap(read.Get(),0);return out;
    };
    const auto world=words(s.copy.Get(),DXGI_FORMAT_R24G8_TYPELESS,1),wallNormals=words(s.normals.Get(),DXGI_FORMAT_R10G10B10A2_UNORM,1),shining=words(s.snow.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,2),bare=words(s.bare.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,1);
    auto bytes=[&](ID3D11Texture2D* from) {
        ComPtr<ID3D11Texture2D> read;texture(width,height,DXGI_FORMAT_R8_SNORM,0,read,true);context->CopyResource(read.Get(),from);
        D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&map));std::vector<std::int8_t> out(std::size_t(width)*height);
        for(unsigned y=0;y<height;++y)std::memcpy(out.data()+std::size_t(y)*width,static_cast<const char*>(map.pData)+std::size_t(y)*map.RowPitch,width);
        context->Unmap(read.Get(),0);return out;
    };
    const auto material=bytes(s.material.Get());
    Require(pipeline.Draw(context.Get(),s.colorView.Get(),s.depthWrite.Get(),frame,constants,false,error),error);
    ID3D11RenderTargetView* bound[3]{s.colorView.Get(),nullptr,s.normalView.Get()};context->OMSetRenderTargets(3,bound,s.depthWrite.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    auto same=[&](ID3D11RenderTargetView* const (&views)[8]) {
        ID3D11RenderTargetView* now[8]{};ID3D11DepthStencilView* depth=nullptr;context->OMGetRenderTargets(8,now,&depth);bool equal=depth==s.depthWrite.Get();
        for(unsigned i=0;i<8;++i) {equal=equal&&now[i]==views[i];if(now[i])now[i]->Release();}
        if(depth)depth->Release();
        return equal;
    };
    {
        ID3D11RenderTargetView* own[2]{s.bareView.Get(),s.bareView.Get()};EarlyGrass::FindOwn(context.Get(),s.colorView.Get(),own);
        Require(!own[0]&&!own[1]&&same({bound[0],nullptr,bound[2]}),"no targets of ENB's are found without it, and the game's stay bound");
        ID3D11RenderTargetView* enb[8]{bound[0],nullptr,bound[2],nullptr,nullptr,s.bareView.Get(),s.materialView.Get()};context->OMSetRenderTargets(8,enb,s.depthWrite.Get());
        EarlyGrass::FindOwn(context.Get(),s.colorView.Get(),own);Require(own[0]==enb[5]&&own[1]==enb[6]&&same(enb),"ENB's are found in slots 5 and 6");
        context->OMSetRenderTargets(3,bound,s.depthWrite.Get());
    }
    float normal[3];GrassFieldNormal(constants.view,normal);
    {const auto written=pass.After(context.Get(),targets,normal);Require(written.normals&&written.own==2,"the normals and ENB's own two are written");}
    {
        ID3D11RenderTargetView* after[3]{};ID3D11DepthStencilView* depth=nullptr;context->OMGetRenderTargets(3,after,&depth);D3D11_PRIMITIVE_TOPOLOGY topology;context->IAGetPrimitiveTopology(&topology);
        ID3D11ShaderResourceView* slots[2]{};context->PSGetShaderResources(0,2,slots);
        Require(after[0]==bound[0]&&!after[1]&&after[2]==bound[2]&&depth==s.depthWrite.Get()&&topology==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST&&!slots[0]&&!slots[1],"the game's targets and state are put back");
        for(auto* v:after)if(v)v->Release();
        if(depth)depth->Release();
    }
    const auto withGrass=words(s.depth.Get(),DXGI_FORMAT_R24G8_TYPELESS,1),copied=words(s.copy.Get(),DXGI_FORMAT_R24G8_TYPELESS,1),normals=words(s.normals.Get(),DXGI_FORMAT_R10G10B10A2_UNORM,1),snow=words(s.snow.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,2),bareAfter=words(s.bare.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,1);const auto materialAfter=bytes(s.material.Get());
    Require(copied==withGrass,"the copy the game shades by ends as the depth with the grass in it");
    float encoded[2];EncodeGameNormal(normal,encoded);unsigned grass=0;
    for(std::size_t i=0;i<world.size();++i) {
        if((withGrass[i]&0xFFFFFFu)==(world[i]&0xFFFFFFu)) {
            Require(normals[i]==wallNormals[i]&&snow[i*2]==shining[i*2]&&snow[i*2+1]==shining[i*2+1],"what the grass did not cover keeps its normal and shine, to the bit");
            Require(bareAfter[i]==bare[i]&&materialAfter[i]==material[i]&&bare[i]!=0xFF000000u&&material[i]!=0,"and ENB's colour and material");continue;
        }
        ++grass;const auto n=normals[i];
        Require(std::abs(static_cast<float>(n&1023)/1023-encoded[0])<0.002f&&std::abs(static_cast<float>(n>>10&1023)/1023-encoded[1])<0.002f&&(n>>20)==0,"the grass has its own normal, outside the mirror and anti-aliasing masks");
        Require(snow[i*2]==0&&snow[i*2+1]==0,"and no snow shines through it");
        Require(bareAfter[i]==0xFF000000u&&materialAfter[i]==0,"and ENB's own two hold what it clears them to, so nothing behind is lit through the blade");
    }
    Require(grass>2000&&grass<world.size()-2000,"the grass covers a part of the picture ("+std::to_string(grass)+" pixels)");
    for(const float pitch:{-1.55f,-0.8f,0.0f,0.8f,1.55f}) {
        const float v[16]{1,0,0,0, 0,-std::sin(pitch),std::cos(pitch),0, 0,std::cos(pitch),std::sin(pitch),0, 0,0,0,1};
        float n[3],e[2];GrassFieldNormal(v,n);EncodeGameNormal(n,e);
        const float x=(e[0]-0.5f)*4,y=(e[1]-0.5f)*4,f=x*x+y*y,g=std::sqrt(std::max(0.0f,1-f/4)),back[3]{x*g,y*g,-(1-f/2)};
        Require(n[2]<-0.3f&&std::abs(back[0]-n[0])+std::abs(back[1]-n[1])+std::abs(back[2]-n[2])<1e-3f,"the field's normal faces the camera and survives the game's encoding at pitch "+std::to_string(pitch));
    }
    auto none=targets;none.normals=nullptr;{const auto written=pass.After(context.Get(),none,normal);Require(!written.normals&&written.own==2,"without a normals target ENB's own two are written all the same");}
    none.own[0]=nullptr;Require(pass.After(context.Get(),none,normal).own==1,"and one of them alone");
    none.own[1]=nullptr;{const auto written=pass.After(context.Get(),none,normal);Require(!written.normals&&!written.own,"without any only the copy is made");}
    std::cout<<"Early grass: "<<grass<<" of "<<world.size()<<" pixels are grass; copy, normals, shine and ENB's own two right there, everything else unchanged: PASS\n";
    if(testDriver!=D3D_DRIVER_TYPE_HARDWARE)return;
    const auto big=scene(2560,1440);context->ClearDepthStencilView(big.depthWrite.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,0.9f,0);
    D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT,0};ComPtr<ID3D11Query> disjoint,start,stop;HR(device->CreateQuery(&q,&disjoint));q.Query=D3D11_QUERY_TIMESTAMP;HR(device->CreateQuery(&q,&start));HR(device->CreateQuery(&q,&stop));
    double with=0;constexpr int runs=400;
    for(const bool enb:{false,true,false,true}) {
    auto bigTargets=targetsOf(big);if(!enb)bigTargets.own[0]=bigTargets.own[1]=nullptr;double ms=0;
    for(int warm=0;warm<4;++warm) {
        context->Begin(disjoint.Get());context->End(start.Get());
        for(int i=0;i<runs;++i) {pass.Before(context.Get(),bigTargets);pass.After(context.Get(),bigTargets,normal);}
        context->End(stop.Get());context->End(disjoint.Get());D3D11_QUERY_DATA_TIMESTAMP_DISJOINT d{};std::uint64_t a=0,b=0;
        while(context->GetData(disjoint.Get(),&d,sizeof(d),0)==S_FALSE)std::this_thread::yield();
        while(context->GetData(start.Get(),&a,sizeof(a),0)==S_FALSE)std::this_thread::yield();
        while(context->GetData(stop.Get(),&b,sizeof(b),0)==S_FALSE)std::this_thread::yield();
        if(!d.Disjoint&&d.Frequency)ms=1000.0*static_cast<double>(b-a)/static_cast<double>(d.Frequency)/runs;
    }
    std::cout<<"Early grass at 2560 x 1440 on the card"<<(enb?", ENB's own two too":"")<<": "<<ms<<" ms a frame\n";with=ms;
    }
    Require(with<1.0,"the hand-over stays under a millisecond");
}
void CheckEnbSafe() {
    std::string error;const auto* programs=PreparePrograms(error);Require(programs!=nullptr,"shaders compile: "+error);
    const std::pair<const char*,ID3DBlob*> shaders[]{{"grass VS",programs->vertex.Get()},{"grass PS",programs->pixel.Get()},
        {"capture VS",programs->captureVertex.Get()},{"capture PS",programs->capturePixel.Get()},
        {"capture rule VS",programs->captureRuleVertex.Get()},{"capture rule PS",programs->captureRulePixel.Get()},
        {"capture cut-out VS",programs->captureCutoutVertex.Get()},{"capture cut-out PS",programs->captureCutoutPixel.Get()},
        {"far ground VS",programs->groundVertex.Get()},{"far ground PS",programs->groundPixel.Get()},{"far tuft VS",programs->tuftVertex.Get()},{"far tuft PS",programs->tuftPixel.Get()},
        {"plant VS",programs->plantVertex.Get()},{"plant PS",programs->plantPixel.Get()},{"textured plant PS",programs->plantPixelTextured.Get()},{"grass surface PS",programs->pixelSurface.Get()},
        {"mesh plant VS",programs->meshVertex.Get()},{"mesh plant PS",programs->meshPixel.Get()},
        {"tree card VS",programs->cardVertex.Get()},{"tree card PS",programs->cardPixel.Get()},
        {"tree card samples VS",programs->cardDownVertex.Get()},{"tree card samples PS",programs->cardDownPixel.Get()},
        {"tree card draw VS",programs->cardDrawVertex.Get()},{"tree card draw PS",programs->cardDrawPixel.Get()},
        {"tree card draw PS, pixel depth",programs->cardDrawPixelDepth[0].Get()},{"tree card draw PS, pixel depth reversed",programs->cardDrawPixelDepth[1].Get()},
        {"tree crown VS",programs->crownVertex.Get()},{"tree crown PS",programs->crownPixel.Get()},
        {"early grass VS",programs->earlyVertex.Get()},{"early grass PS",programs->earlyPixel.Get()}};
    for(const auto& [name,code]:shaders) {
        const auto unsafe=EnbUnsafeOpcodes(code);
        Require(unsafe.empty(),std::string(name)+" uses opcodes ENB's rewriter is not known to pass: "+unsafe);
    }
    std::cout<<"ENB: every vertex and pixel shader keeps to the opcodes ENB passes: PASS\n";
}
void CheckWetness() {
    Wetness w;
    Require(w.Update(1,100,1,3)==1,"the first reading in rain starts soaked");
    Require(w.Update(0,101.5,1,3)==0.5f,"half dry after half the drying hours");
    Require(w.Update(0,103,1,3)==0,"dry after the drying hours");
    Require(std::abs(w.Update(1,103.125,1,3)-0.5f)<1e-5f,"rain soaks it half in an eighth of an hour");
    Require(w.Update(1,104,0.6f,3)==0.6f,"NMN_RainWetness caps it");
    Require(w.Update(0,90,1,3)==0,"game time running back starts it where the weather stands");
    Wetness dry;Require(dry.Update(0,5,1,3)==0&&dry.Update(1,5.125,0,3)==0,"no rain, or NMN_RainWetness 0, leaves it dry");
    const Constants c;Require(c.gloss[0]==1&&c.gloss[2]==0&&c.rounding[0]==1&&c.rounding[2]==1&&c.rounding[3]==1,"by default the shine is on, the grass dry, the blades as round as before and the colours as designed");
    std::cout<<"Wetness: soaks, dries, caps, restarts: PASS\n";
}
void CheckStereo() {
    const float yaw=0.7f,pitch=-0.3f;
    const float right[3]{std::cos(yaw),-std::sin(yaw),0},ahead[3]{std::sin(yaw)*std::cos(pitch),std::cos(yaw)*std::cos(pitch),std::sin(pitch)};
    const float up[3]{right[1]*ahead[2]-right[2]*ahead[1],right[2]*ahead[0]-right[0]*ahead[2],right[0]*ahead[1]-right[1]*ahead[0]};
    auto eye=[&](float side,Vec3 adjust) {
        View v;v.adjust=adjust;v.previousAdjust=adjust;
        const float at[3]{1000+side*2.2f*right[0]-adjust.x,2000+side*2.2f*right[1]-adjust.y,300+side*2.2f*right[2]-adjust.z};
        for(int r=0;r<3;++r) {v.view[r*4]=right[r];v.view[r*4+1]=up[r];v.view[r*4+2]=ahead[r];}
        for(int c=0;c<3;++c)v.view[12+c]=-(at[0]*v.view[c]+at[1]*v.view[4+c]+at[2]*v.view[8+c]);
        v.view[15]=1;
        const float left=side<0?-1.2f:-0.9f,rightTan=side<0?0.9f:1.2f,top=1.1f,bottom=-1.3f,nearZ=10,farZ=400000;
        auto& p=v.projection;p[0]=2/(rightTan-left);p[8]=-(rightTan+left)/(rightTan-left);p[5]=2/(top-bottom);p[9]=-(top+bottom)/(top-bottom);
        p[10]=-nearZ/(farZ-nearZ);p[14]=nearZ*farZ/(farZ-nearZ);p[11]=1;
        for(int r=0;r<4;++r)for(int c=0;c<4;++c)for(int k=0;k<4;++k)v.viewProjNow[r*4+c]+=v.view[r*4+k]*p[k*4+c];
        v.viewProjPrev=v.viewProjNow;
        return v;
    };
    auto clip=[](const View& v,Vec3 world,float out[4]) {
        const float p[4]{world.x-v.adjust.x,world.y-v.adjust.y,world.z-v.adjust.z,1};float seen[4]{};
        for(int c=0;c<4;++c)for(int r=0;r<4;++r)seen[c]+=p[r]*v.view[r*4+c];
        for(int c=0;c<4;++c) {out[c]=0;for(int r=0;r<4;++r)out[c]+=seen[r]*v.projection[r*4+c];}
    };
    auto inside=[&](const View& v,Vec3 world) {float c[4];clip(v,world,c);return c[3]>0&&std::abs(c[0])<=c[3]&&std::abs(c[1])<=c[3]&&c[2]>=0&&c[2]<=c[3];};
    const View left=eye(-1,{990,1990,290});View other=eye(1,{1003,2005,296});
    const View apart=other;
    Stereo::ShareAdjust(other,left);
    Require(other.adjust.x==left.adjust.x&&other.adjust.z==left.adjust.z,"the right eye takes the left eye's adjust");
    View both;Require(Stereo::Combine(left,other,both),"two eyes combine into one view");
    Require(std::abs(both.position.x-1000)<0.01f&&std::abs(both.position.y-2000)<0.01f&&std::abs(both.position.z-300)<0.01f,"the combined view is placed between the eyes");
    std::uint32_t seed=12345;auto random=[&]{seed=seed*1664525u+1013904223u;return static_cast<float>(seed>>8)/16777216.0f;};
    unsigned seen=0,either=0;
    for(int i=0;i<200000;++i) {
        const float reach=i%2?60.0f:30000.0f;
        const Vec3 p{1000+(random()*2-1)*reach,2000+(random()*2-1)*reach,300+(random()*2-1)*reach*0.5f};
        float a[4],b[4];clip(apart,p,a);clip(other,p,b);
        for(int c=0;c<4;++c)Require(std::abs(a[c]-b[c])<=0.002f*(1+std::abs(a[c])),"sharing an adjust leaves the right eye's picture unchanged");
        const bool l=inside(left,p),r=inside(other,p);
        if(l||r) {++either;Require(inside(both,p),"everything either eye sees is inside the combined view");}
        if(inside(both,p))++seen;
    }
    Require(either>20000&&seen<either*1.6,"the combined view is not much wider than the two eyes");
    std::cout<<"Stereo: one combined view holds both eyes ("<<either<<" points seen by an eye, "<<seen<<" by the combined view): PASS\n";
}
void CheckCore() {
    CheckStereo();
    CheckEnbSafe();
    CheckSpecies();
    CheckPlants();
    CheckSurfaceAtlas();
    CheckDdsImage();
    CheckWorkFolder();
    CheckLook();
    CheckRules();
    CheckAreas();
    CheckMeshFile();
    CheckAreaStyles();
    CheckSettingsWrites();
    CheckWetness();
    Require(HalfToFloat(0)==0&&HalfToFloat(0x3c00)==1&&HalfToFloat(0xbc00)==-1,"half normal decode");
    Require(HalfToFloat(1)==std::ldexp(1.0f,-24)&&HalfToFloat(0x7bff)==65504,"half subnormal / maximum");
    Require(std::isinf(HalfToFloat(0x7c00))&&std::isnan(HalfToFloat(0x7e00)),"half non-finite decode");
    World world;world.Reset(42);
    const Root points[]{MakeRoot({-1,-1,0}),MakeRoot({1,1,0}),MakeRoot({2048,2048,5})};
    PlacementQueue queue(4);const auto epoch=queue.Epoch();
    Require(queue.Push(42,epoch,points)==3&&queue.Drain(8).empty(),"retain world-tagged placement before player scene exists");
    Require(queue.Push(99,epoch,{points,1})==1&&queue.Size()==4,"bounded source-world staging");
    queue.SetScene(42);Require(queue.Size()==3,"discard placement belonging to a different world");
    queue.SetScene(42);Require(queue.Drain(1).size()==1&&queue.Size()==2,"scene refresh preserves queued loading placement");
    queue.Suspend();Require(queue.Push(42,epoch,points)==0&&queue.Size()==0,"reject in-flight work across load epoch");
    Require(queue.Push(42,queue.Epoch(),points)==3,"accept new loading generation");
    queue.SetScene(42);Require(queue.Drain(8).size()==3,"post-load activation keeps new generation");
    Require(world.Insert(42,points,{})==3&&world.TileCount()==3,"negative / boundary world tiles");
    Require(world.Insert(42,points,{})==0&&world.RootCount()==3,"placement deduplication");
    Require(world.Insert(99,points,{})==0,"reject stale worldspace");
    Root invalid=MakeRoot({0,0,0});invalid.position.x=std::numeric_limits<float>::quiet_NaN();
    Require(world.Insert(42,{&invalid,1},{})==0,"reject invalid positions");
    View view;const auto first=world.Build(view),again=world.Build(view);
    Require(Count(first)==Count(again)&&first.lod[0].size()>0,"deterministic repeated selection");
    Require(std::memcmp(first.lod[0].data(),again.lod[0].data(),first.lod[0].size()*sizeof(Blade))==0,"stable blade appearance");
    world.Evict({100000,100000,0});Require(world.RootCount()==0&&world.TileCount()==0,"bounded tile eviction");
    world.Reset(43);Require(world.Worldspace()==43&&Count(world.Build(view))==0,"scene reset");
    Limits limits;limits.maxTiles=2;limits.maxRoots=2;limits.maxBlades=5;
    World bounded(limits);bounded.Reset(1);bounded.Insert(1,points,{});
    Require(bounded.RootCount()==2&&bounded.TileCount()==2,"storage budgets");
    const auto capped=bounded.Build(view);Require(Count(capped)==5&&capped.droppedBlades>0,"draw budget");
    World lod;lod.Reset(1);const auto root=MakeRoot({0,0,0});lod.Insert(1,{&root,1},{});
    auto nearFrame=lod.Build(view);view.position={0,6000,0};auto middle=lod.Build(view);view.position={0,12000,0};auto farFrame=lod.Build(view);
    Require(!nearFrame.lod[0].empty()&&!middle.lod[1].empty()&&!farFrame.lod[2].empty(),"three LOD bins");
    Require(Count(nearFrame)>Count(middle)&&Count(middle)>Count(farFrame),"distance density reduction");
    Require(nearFrame.lod[0][0].phase==middle.lod[1][0].phase&&middle.lod[1][0].phase==farFrame.lod[2][0].phase,"stable identity across LODs");
    view.position={0,16000,0};Require(Count(lod.Build(view))==0,"far cutoff");
    view=TestView();Require(TileVisible({-10,0,0},{10,50,80},view),"visible bounds");
    Require(!TileVisible({-10,-1000,0},{10,-900,80},view),"reject bounds behind camera");
    World coverage;coverage.Reset(7);std::vector<Root> wideRoots;
    for(int x=-240;x<240;++x)for(int y=-240;y<240;++y)wideRoots.push_back(MakeRoot({x*64.0f,y*64.0f,0}));
    coverage.Insert(7,wideRoots,{});
    const auto start=std::chrono::steady_clock::now();
    View wideView;const auto wideFrame=coverage.Build(wideView);
    const double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    Require(coverage.TileCount()>100&&coverage.RootCount()>100000,"wide area contains many tiles / roots");
    Require(!wideFrame.lod[0].empty()&&!wideFrame.lod[1].empty()&&!wideFrame.lod[2].empty(),"wide area populates every LOD");
    Require(Count(wideFrame)<=524288,"wide area draw budget");
    std::cout<<"Wide-area CPU reference (no frustum): "<<coverage.RootCount()<<" roots, "<<coverage.TileCount()<<" tiles, "<<Count(wideFrame)<<" blades, "<<elapsed<<" ms build\n";
    std::cout<<"CPU: placement, world tiles, deduplication, resets, budgets, stable LODs, frustum: PASS\n";
}
void CheckPlantMarks() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    struct Asked {std::string what;unsigned width,height;std::uint32_t corner,rest;DXGI_FORMAT format;bool complex;std::vector<std::uint32_t> firstRow{};};
    // A texel's colours, 8 bits each from the lowest: 128,128,255 reads as a normal of length 1.
    const std::vector<Asked> all{{"an atlas",64,64,0xFFFF8080,0xFF305020,DXGI_FORMAT_R8G8B8A8_UNORM,true},{"a plain leaf",64,64,0xFF305020,0xFFFF8080,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"a clear corner",32,128,0x00000000,0xFF305020,DXGI_FORMAT_R8G8B8A8_UNORM,false},{"a mid grey corner",128,32,0xFF808080,0xFFFF8080,DXGI_FORMAT_R8G8B8A8_UNORM,false},{"one texel, a normal",1,1,0x00FF8080,0,DXGI_FORMAT_R8G8B8A8_UNORM,true},
        {"one row",16,1,0xFFC0C060,0xFF808080,DXGI_FORMAT_B8G8R8A8_UNORM,false},{"a sideways normal",37,21,0xFF80FF80,0xFF101010,DXGI_FORMAT_B8G8R8A8_UNORM,false},
        {"a slightly short normal",64,64,0xFFFB8080,0xFF101010,DXGI_FORMAT_R8G8B8A8_UNORM,true},
        {"a corner outside the tolerance",64,64,0xFFF88080,0xFF101010,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"ColumbineDrJ",64,64,0x002A4134,0,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"NettleDrJ_Y",64,64,0x00224643,0,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"swordfern",64,64,0x002C4337,0,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"empty lower half",10,20,0,0,DXGI_FORMAT_R8G8B8A8_UNORM,false},
        {"one normal among clear texels",10,20,0,0,DXGI_FORMAT_R8G8B8A8_UNORM,true,{0x00FF8080}},
        {"half normals at the aspect threshold",10,19,0,0,DXGI_FORMAT_R8G8B8A8_UNORM,true,{0x00F08080,0xFF000000}},
        {"below half including opaque black",10,20,0,0,DXGI_FORMAT_R8G8B8A8_UNORM,false,{0x00FF8080,0xFF000000,0x00305020}},
        {"below the aspect threshold",10,18,0,0x00FF8080,DXGI_FORMAT_R8G8B8A8_UNORM,false}};
    std::vector<ComPtr<ID3D11ShaderResourceView>> views;std::vector<ID3D11ShaderResourceView*> raw;
    for(const auto& a:all) {
        std::vector<std::uint32_t> texels(a.width*a.height,a.rest);texels[(a.height-1)*a.width]=a.corner;
        // Sparse cases are 10 pixels wide, with samples at x=1,3,5,7,9.
        for(std::size_t x=0;x<a.firstRow.size();++x)texels[(a.height*55/100)*a.width+1+2*x]=a.firstRow[x];
        const D3D11_SUBRESOURCE_DATA initial{texels.data(),a.width*4,0};
        D3D11_TEXTURE2D_DESC desc{};desc.Width=a.width;desc.Height=a.height;desc.MipLevels=desc.ArraySize=1;desc.Format=a.format;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&desc,&initial,&texture));HR(device->CreateShaderResourceView(texture.Get(),nullptr,&views.emplace_back()));raw.push_back(views.back().Get());
    }
    {   // as the game has them: a block compressed atlas, its corner block all one colour
        struct Block {std::uint64_t alpha;std::uint16_t colours[2];std::uint32_t picks;};std::array<Block,16> blocks;blocks.fill({0xFF,{0x3286,0x3286},0});blocks[12].colours[0]=blocks[12].colours[1]=0x841F; // 16,32,31 of 5:6:5 bits
        const D3D11_SUBRESOURCE_DATA initial{blocks.data(),64,0};D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=16;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_BC3_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&desc,&initial,&texture));HR(device->CreateShaderResourceView(texture.Get(),nullptr,&views.emplace_back()));raw.push_back(views.back().Get());
    }
    raw.push_back(nullptr);raw.push_back(raw[0]); // a plant without a texture, and two plants with the same
    PlantMarks marks;std::string error;Require(marks.Create(device.Get(),error),error);
    // MarkCS runs one thread per texture. Count every invocation, including repeated updates.
    D3D11_QUERY_DESC desc{D3D11_QUERY_PIPELINE_STATISTICS,0};ComPtr<ID3D11Query> query;HR(device->CreateQuery(&desc,&query));
    context->Begin(query.Get());
    marks.Update(context.Get(),raw);Require(!marks.Of(raw[0]).known,"the first update does not wait for an answer");
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    auto known=[&]{return std::ranges::all_of(raw,[&](auto* t){return !t||marks.Of(t).known;});};
    while(!known()&&std::chrono::steady_clock::now()<until) {context->Flush();Sleep(1);marks.Update(context.Get(),raw);}
    Require(known(),"every texture's answer comes in");
    for(int i=0;i<10;++i)marks.Update(context.Get(),raw);
    context->End(query.Get());
    D3D11_QUERY_DATA_PIPELINE_STATISTICS stats{};HRESULT hr;
    while((hr=context->GetData(query.Get(),&stats,sizeof(stats),0))==S_FALSE&&std::chrono::steady_clock::now()<until)std::this_thread::yield();
    Require(hr==S_OK&&stats.CSInvocations==views.size(),"one MarkCS per texture ("+std::to_string(stats.CSInvocations)+" invocations)");
    for(std::size_t i=0;i<all.size();++i) {
        const auto m=marks.Of(raw[i]);Require(m.complex==all[i].complex&&m.width==static_cast<float>(all[i].width)&&m.height==static_cast<float>(all[i].height),all[i].what+" is taken for what it is");
    }
    const auto packed=marks.Of(raw[all.size()]);Require(packed.complex&&packed.width==16&&packed.height==16,"a block compressed atlas");
    Require(!marks.Of(nullptr).known,"no texture has no answer");
    auto held=[&]{raw[1]->AddRef();return raw[1]->Release();};const auto with=held();marks.Update(context.Get(),std::span(raw).first(1));
    Require(!marks.Of(raw[1]).known&&marks.Of(raw[0]).known&&held()==with-1,"a texture no longer used is let go of");
    std::cout<<"Plant marks: "<<views.size()<<" textures, "<<stats.CSInvocations<<" MarkCS invocations, unused textures released: PASS\n";
}
void CheckPlantDraw() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    constexpr unsigned width=384,height=256;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&desc,nullptr,&color));HR(device->CreateRenderTargetView(color.Get(),nullptr,&rtv));
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&desc,nullptr,&depth));HR(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv));
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readback;HR(device->CreateTexture2D(&desc,nullptr,&readback));
    D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&viewport);
    Limits limits;limits.nearEnd=400;limits.middleEnd=500;limits.farEnd=1000;limits.fourthStart=1000;limits.maxBlades=8192;
    World world(limits);world.Reset(1);std::vector<Root> roots;
    for(int i=0;i<5;++i) {Root r=MakeRoot({static_cast<float>(i*40-80),0,0});r.species=1;roots.push_back(r);}
    world.Insert(1,roots,{});
    PlantAsset plant;plant.id="magenta_card";plant.height=40;plant.radius=10;plant.foldLimitDegrees=80;
    auto vertex=[](float x,float z){PlantVertex v;v.position[0]=x;v.position[2]=z;v.normal[1]=-1;v.color[0]=1;v.color[1]=0;v.color[2]=1;v.translucency=0.3f;return v;};
    std::array<std::vector<PlantVertex>,3> lods;
    for(auto& lod:lods)lod={vertex(-10,0),vertex(10,0),vertex(10,40),vertex(-10,0),vertex(10,40),vertex(-10,40)};
    plant.variants.push_back(lods);
    std::vector<PlantAsset> plants{plant};
    Pipeline pipeline;std::string error;Require(pipeline.Create(device.Get(),limits.maxBlades,error),error);
    Constants constants{};const auto view=TestView();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    auto row=MakeSpeciesRow(constants,limits);row.extra[2]=1;const SpeciesRow extra[]{row};
    pipeline.SetSpecies(extra);
    auto drawSet=[&](std::shared_ptr<const PlantSet> set) {
        pipeline.SetPlants(std::move(set));
        const float clear[4]{0,0,0,1};unsigned magenta=0;
        for(int frame=0;frame<4;++frame) {
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,constants,false,error),error);
        }
        context->CopyResource(readback.Get(),color.Get());D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map));
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
            const auto* p=static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4;
            magenta+=p[0]>p[1]+40&&p[2]>p[1]+40;
        }
        context->Unmap(readback.Get(),0);return magenta;
    };
    auto draw=[&](bool withPlants) {return drawSet(withPlants?std::make_shared<const PlantSet>(BuildPlantSet(plants,1)):nullptr);};
    {
        std::vector<SpeciesRow> many(255,MakeSpeciesRow(constants,limits));for(unsigned s=0;s<255;++s)many[s].extra[2]=static_cast<float>(s+1);
        pipeline.SetSpecies(many);
        std::vector<Root> lastRoots=roots;for(auto& r:lastRoots)r.species=255;
        world.Reset(3);world.Insert(3,lastRoots,{});
        const auto last=drawSet(std::make_shared<const PlantSet>(BuildPlantSet(std::vector<PlantAsset>(255,plant),3)));
        Require(last>200&&pipeline.PlantDraws()==3,"the 255th plant draws, its three levels' calls the only ones ("+std::to_string(last)+" pixels, "+std::to_string(pipeline.PlantDraws())+" calls)");
        pipeline.SetSpecies(extra);world.Reset(1);world.Insert(1,roots,{});
    }
    const auto without=draw(false),with=draw(true);
    Require(without==0,"no plant set: the plant roots draw as blades, nothing magenta");
    Require(with>200,"the plant roots draw their magenta cards ("+std::to_string(with)+" pixels)");
    for(int frame=0;frame<40&&pipeline.Statistics().stats.plants[0]!=5;++frame) {
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,constants,false,error),error);context->Flush();
    }
    Require(pipeline.Statistics().stats.plants[0]==5,"the telemetry counts five near copies ("+std::to_string(pipeline.Statistics().stats.plants[0])+")");
    unsigned bladesUnder=0;
    {
        unsigned bladesAlone=0;for(unsigned l=0;l<4;++l)bladesAlone+=pipeline.Statistics().stats.blades[l];
        std::vector<Root> covered=roots;for(auto& r:covered)r.species=1u|(1u<<kUnderShift);
        world.Reset(2);world.Insert(2,covered,{});
        for(int frame=0;frame<40&&(bladesUnder==0||pipeline.Statistics().stats.plants[0]!=5);++frame) {
            Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,constants,false,error),error);context->Flush();
            bladesUnder=0;for(unsigned l=0;l<4;++l)bladesUnder+=pipeline.Statistics().stats.blades[l];
        }
        Require(bladesAlone==0&&bladesUnder>0&&pipeline.Statistics().stats.plants[0]==5,"plants alone grow no blades ("+std::to_string(bladesAlone)+"); with grass under them "+
            std::to_string(bladesUnder)+" blades and still five copies");
        world.Reset(1);world.Insert(1,roots,{});
    }
    PlantAsset textured=plant;textured.id="textured_card";textured.texture="textures\\test\\card.dds";textured.alpha=0.5f;
    for(auto& lod:textured.variants[0])for(auto& v:lod) {v.color[0]=v.color[1]=v.color[2]=1;v.surface[0]=v.position[0]>0?1.0f:0.0f;v.surface[1]=v.position[2]>0?0.0f:1.0f;}
    auto image=[&](unsigned w,unsigned h,const std::vector<std::uint32_t>& texels) {
        D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{texels.data(),w*4,0};ComPtr<ID3D11Texture2D> tex;HR(device->CreateTexture2D(&t,&init,&tex));
        ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(tex.Get(),nullptr,&view));return view;
    };
    const auto opaque=image(4,1,{0xFFFFFF00u,0xFFFFFF00u,0xFFFFFF00u,0xFFFFFF00u});
    const auto halfClear=image(4,1,{0xFFFFFF00u,0xFFFFFF00u,0x00FFFF00u,0x00FFFF00u});
    std::vector<std::uint32_t> atlasTexels(32);for(int i=0;i<32;++i)atlasTexels[i]=i<16?0xFFFFFF00u:0x00FF8080u;
    const auto complexAtlas=image(4,8,atlasTexels);
    atlasTexels[28]=0; // The clear corner leaves the lower half to identify this atlas.
    const auto clearCorner=image(4,8,atlasTexels);
    auto mipped=[&](unsigned w,unsigned h,std::uint32_t texel) {
        D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.MipLevels=0;t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_IMMUTABLE;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        unsigned levels=1;for(unsigned m=std::max(w,h);m>1;m/=2)++levels;
        std::vector<std::uint32_t> texels(std::size_t(w)*h,texel);std::vector<D3D11_SUBRESOURCE_DATA> init(levels);
        for(unsigned m=0;m<levels;++m)init[m]={texels.data(),std::max(w>>m,1u)*4,0};
        ComPtr<ID3D11Texture2D> tex;HR(device->CreateTexture2D(&t,init.data(),&tex));
        ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(tex.Get(),nullptr,&view));return view;
    };
    const auto farPetal=mipped(4096,4,0x66FFFF00u);
    pipeline.SetPlants(std::make_shared<const PlantSet>(BuildPlantSet({textured},2)));
    desc.Format=DXGI_FORMAT_D32_FLOAT;
    ComPtr<ID3D11Texture2D> depthRead,motionRead,motion;ComPtr<ID3D11RenderTargetView> motionView;
    HR(device->CreateTexture2D(&desc,nullptr,&depthRead));
    desc.Format=DXGI_FORMAT_R16G16_FLOAT;HR(device->CreateTexture2D(&desc,nullptr,&motionRead));
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;desc.Usage=D3D11_USAGE_DEFAULT;desc.CPUAccessFlags=0;
    HR(device->CreateTexture2D(&desc,nullptr,&motion));HR(device->CreateRenderTargetView(motion.Get(),nullptr,&motionView));
    pipeline.SetMotionTarget(motionView.Get());
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)for(int k=0;k<4;++k)constants.viewProjNow[r*4+c]+=view.view[r*4+k]*view.projection[k*4+c];
    std::memcpy(constants.viewProjPrev,constants.viewProjNow,64);constants.viewProjPrev[12]+=2.5f;constants.motion[1]=1;
    auto pixels=[&](ID3D11Texture2D* source,ID3D11Texture2D* staging) {
        context->CopyResource(staging,source);D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(staging,0,D3D11_MAP_READ,0,&map));
        std::vector<unsigned char> bytes(width*height*4);
        for(unsigned y=0;y<height;++y)std::memcpy(bytes.data()+y*width*4,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch,width*4);
        context->Unmap(staging,0);return bytes;
    };
    auto drawTextured=[&](ID3D11ShaderResourceView* texture) {
        pipeline.SetPlantTextures(texture?std::vector<ID3D11ShaderResourceView*>{texture}:std::vector<ID3D11ShaderResourceView*>{});
        const float clear[4]{0,0,0,1};
        auto picture=[&] {
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearRenderTargetView(motionView.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,constants,false,error),error);
            return std::array{pixels(color.Get(),readback.Get()),pixels(depth.Get(),depthRead.Get()),pixels(motion.Get(),motionRead.Get())};
        };
        // Reading the first frame back also completes the mark queued before the draw.
        const auto first=picture(),marked=picture();
        Require(first==marked,"the first and marked plant draws match bit for bit");
        unsigned cyan=0,other=0;
        for(std::size_t i=0;i<marked[0].size();i+=4) {
            const auto* p=marked[0].data()+i;
            cyan+=p[1]>p[0]+30&&p[2]>p[0]+30;other+=p[0]>p[1]+40&&p[2]>p[1]+40;
        }
        return std::pair{cyan,other};
    };
    const auto [waiting,waitingOther]=drawTextured(nullptr);
    const auto [full,fullOther]=drawTextured(opaque.Get());
    const auto [cut,cutOther]=drawTextured(halfClear.Get());
    const auto [complex,complexOther]=drawTextured(complexAtlas.Get());
    Require(drawTextured(clearCorner.Get()).first>full*85/100,"the atlas still covers the cards with a clear corner");
    // Remove the normals after marking. Only a fresh view should now draw the transparent lower half.
    std::fill(atlasTexels.begin()+16,atlasTexels.end(),0x00FFFF00u);
    ComPtr<ID3D11Resource> atlas;clearCorner->GetResource(&atlas);context->UpdateSubresource(atlas.Get(),0,nullptr,atlasTexels.data(),16,0);
    const auto cached=drawTextured(clearCorner.Get()).first;
    const auto plain=image(4,8,atlasTexels);
    const auto fresh=drawTextured(plain.Get()).first;
    Require(cached>full*85/100&&fresh>full/4&&fresh<full*3/4,"only the marked texture keeps its atlas layout");
    std::cout<<"Plant marks: first and cached colour, depth and motion match bit for bit, cached atlas layout reused: PASS\n";
    const auto [shrunk,shrunkOther]=drawTextured(farPetal.Get());
    pipeline.SetPlantTextures({});
    Require(waiting==0&&waitingOther==0,"a textured plant whose texture has not loaded draws nothing");
    Require(full>200&&fullOther==0,"an opaque texture covers the cards in its colour ("+std::to_string(full)+" pixels)");
    Require(cut>full/4&&cut<full*3/4,"the alpha test cuts the clear half ("+std::to_string(cut)+" of "+std::to_string(full)+")");
    Require(complex>full*85/100,"a complex grass atlas draws its upper half over the whole card ("+std::to_string(complex)+" of "+std::to_string(full)+")");
    Require(shrunk>full*85/100,"a texture shrunk many levels keeps its coverage: alpha 0.4 at every level still passes the 0.5 test ("+std::to_string(shrunk)+" of "+std::to_string(full)+")");
    std::cout<<"Plant draw: five plant roots draw their cards through the pipeline ("<<with<<" pixels), "<<bladesUnder<<" blades with grass under them; textured (NMN_Plant 3): none before the texture, "<<full<<" opaque, "<<cut<<" cut by alpha, "<<complex<<" from a complex atlas, "<<shrunk<<" shrunk with its coverage kept: PASS\n";
}
void CheckMeshPlantDraw() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    constexpr unsigned width=384,height=256;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&desc,nullptr,&color));HR(device->CreateRenderTargetView(color.Get(),nullptr,&rtv));
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&desc,nullptr,&depth));HR(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv));
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readback;HR(device->CreateTexture2D(&desc,nullptr,&readback));
    D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&viewport);
    Limits limits;limits.nearEnd=400;limits.middleEnd=500;limits.farEnd=1000;limits.fourthStart=1000;limits.maxBlades=8192;
    World world(limits);world.Reset(1);std::vector<Root> roots;for(int i=0;i<3;++i)roots.push_back(MakeRoot({static_cast<float>(150+i*10),0,0}));
    world.Insert(1,roots,{});
    struct GameVertex {float p[4];std::uint16_t uv[2];std::uint8_t normal[4],tangent[4],colour[4];};static_assert(sizeof(GameVertex)==32);
    auto vertex=[](float x,float z,float u,float v){GameVertex g{};g.p[0]=x;g.p[2]=z;g.uv[0]=u!=0?std::uint16_t(0x3C00):std::uint16_t(0);g.uv[1]=v!=0?std::uint16_t(0x3C00):std::uint16_t(0);g.normal[0]=128;g.normal[1]=0;g.normal[2]=128;g.normal[3]=255;
        g.colour[0]=g.colour[1]=g.colour[2]=g.colour[3]=255;return g;};
    const GameVertex quad[4]{vertex(-20,0,0,1),vertex(20,0,1,1),vertex(20,40,1,0),vertex(-20,40,0,0)};
    const std::uint16_t indices[6]{0,1,2,0,2,3};
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=sizeof(quad);buffer.Usage=D3D11_USAGE_IMMUTABLE;buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{quad,0,0};ComPtr<ID3D11Buffer> vertices,indexBuffer;HR(device->CreateBuffer(&buffer,&data,&vertices));
    buffer.ByteWidth=sizeof(indices);buffer.BindFlags=D3D11_BIND_INDEX_BUFFER;data.pSysMem=indices;HR(device->CreateBuffer(&buffer,&data,&indexBuffer));
    auto texture=[&](bool half) {
        const std::uint32_t texels[4]{0xFFFFFF00u,0xFFFFFF00u,half?0x00FFFF00u:0xFFFFFF00u,half?0x00FFFF00u:0xFFFFFF00u};
        D3D11_TEXTURE2D_DESC t{};t.Width=4;t.Height=1;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_IMMUTABLE;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{texels,16,0};ComPtr<ID3D11Texture2D> tex;HR(device->CreateTexture2D(&t,&init,&tex));
        ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(tex.Get(),nullptr,&view));return view;
    };
    const auto opaque=texture(false),halfClear=texture(true);
    auto atlas=[&](std::uint32_t below) {
        std::uint32_t texels[32];for(int i=0;i<32;++i)texels[i]=i<16?0xFFFFFF00u:below;
        D3D11_TEXTURE2D_DESC t{};t.Width=4;t.Height=8;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_IMMUTABLE;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{texels,16,0};ComPtr<ID3D11Texture2D> tex;HR(device->CreateTexture2D(&t,&init,&tex));
        ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(tex.Get(),nullptr,&view));return view;
    };
    const auto complexAtlas=atlas(0x00FF8080u),unmarked=atlas(0x00000000u);
    Pipeline pipeline;std::string error;Require(pipeline.Create(device.Get(),limits.maxBlades,error),error);
    Constants constants{};const auto view=TestView();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    Limits meshLimits=limits;meshLimits.maxRoots=4096;meshLimits.edgeVariation=0;
    World meshWorld(meshLimits);meshWorld.Reset(1);
    auto unit=[](std::uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;n^=n>>16;return static_cast<float>(n>>8)/16777216.0f;};
    auto facing=[&](Vec3 p,std::uint32_t species){Root r=MakeRoot(p);while(std::abs(std::cos(unit(r.seed+101u)*6.2831853f))<0.95f)++r.seed;r.species=species;return r;};
    std::vector<Root> meshRoots;for(int i=0;i<3;++i)meshRoots.push_back(facing({static_cast<float>(i*60-60),0,0},0));
    meshRoots.push_back(facing({0,1500,0},0));meshRoots.push_back(facing({900,0,0},0));meshRoots.push_back(facing({30,50,0},1));
    meshWorld.Insert(1,meshRoots,{});
    MeshPlantFrame frame;
    auto draw=[&](ID3D11ShaderResourceView* diffuse) {
        frame.Clear();frame.range=1000;frame.rows.resize(2);
        MeshPlantModel model;model.vertices=vertices.Get();model.indices=indexBuffer.Get();model.diffuse=diffuse;model.stride=32;model.uvOffset=16;model.normalOffset=20;model.colorOffset=28;
        model.indexCount=6;model.normal=model.color=true;model.alpha=0.5f;model.height=40;model.reach=20;
        frame.rows[0].shape[0]=40;frame.rows[0].shape[1]=20;frame.rows[0].draw[0]=6;frame.rows[0].draw[1]=1;
        frame.rows[1].shape[0]=40;frame.rows[1].shape[1]=20;
        frame.types.push_back(0);frame.models.push_back(model);
        pipeline.SetMeshPlants(diffuse?&meshWorld:nullptr,diffuse?&frame:nullptr);
        const float clear[4]{0,0,0,1};
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,constants,false,error),error);
        if(const auto meshError=pipeline.TakeMeshError();!meshError.empty())throw std::runtime_error(meshError);
        context->CopyResource(readback.Get(),color.Get());D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map));
        unsigned cyan=0;
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {const auto* p=static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4;cyan+=p[1]>p[0]+30&&p[2]>p[0]+30;}
        context->Unmap(readback.Get(),0);return cyan;
    };
    auto read=[&](ID3D11Buffer* source,unsigned bytes) {
        D3D11_BUFFER_DESC d{};d.ByteWidth=bytes;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> staging;HR(device->CreateBuffer(&d,nullptr,&staging));
        const D3D11_BOX box{0,0,0,bytes,1,1};context->CopySubresourceRegion(staging.Get(),0,0,0,0,source,0,&box);
        D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&map));
        std::vector<std::uint8_t> bytesRead(bytes);std::memcpy(bytesRead.data(),map.pData,bytes);context->Unmap(staging.Get(),0);return bytesRead;
    };
    const auto none=draw(nullptr),full=draw(opaque.Get());
    {
        const auto args=read(pipeline.MeshSelection().MeshArguments(),2*Selection::kMeshArgumentBytes);
        std::uint32_t a[10];std::memcpy(a,args.data(),sizeof(a));
        Require(a[0]==6&&a[1]==3&&a[2]==0&&a[3]==0&&a[4]==0,"type 0 draws its 6 indices for three copies from the first ("+std::to_string(a[1])+" copies)");
        Require(a[6]==0,"a type whose model is not ready draws no copies ("+std::to_string(a[6])+")");
        const auto copies=read(pipeline.MeshSelection().MeshInstances(),3*sizeof(MeshPlantInstance));
        for(int i=0;i<3;++i) {
            MeshPlantInstance gpu;std::memcpy(&gpu,copies.data()+i*sizeof(MeshPlantInstance),sizeof(gpu));
            const auto root=std::find_if(meshRoots.begin(),meshRoots.end(),[&](const Root& r){return r.position.x==gpu.position[0]&&r.position.y==gpu.position[1];});
            Require(root!=meshRoots.end()&&root->species==0&&root->position.y==0,"each copy is one of the three roots in range and in view");
            const float d=std::hypot(root->position.x-view.position.x,root->position.y-view.position.y);
            const auto cpu=MeshPlantCopy(*root,frame.rows[0],d,frame.range,view.time);
            auto same=[](float x,float y){return std::abs(x-y)<=1e-4f*(1+std::abs(y));};
            Require(same(gpu.yaw,cpu.yaw)&&same(gpu.scale,cpu.scale)&&same(gpu.tint,cpu.tint)&&same(gpu.phase,cpu.phase)&&same(gpu.fade,cpu.fade)&&gpu.position[2]==root->position.z,
                "a copy is the CPU reference's (turn "+std::to_string(gpu.yaw)+" against "+std::to_string(cpu.yaw)+", fade "+std::to_string(gpu.fade)+" against "+std::to_string(cpu.fade)+")");
            Require(gpu.windNow==0&&gpu.windPrev==0&&gpu.pressNow==0&&gpu.pressPrev==0&&gpu.shade==255,"in still air, untouched and unshaded a copy stands straight in the sun");
        }
        WindFrame storm;storm.nowA[1]=storm.prevA[1]=300;
        storm.shape[0]=1;storm.shape[1]=1.0f/(150*150);storm.shape[2]=1.3f;storm.shape[3]=1;storm.scale[0]=1.0f/2500;storm.scale[1]=1.0f/600;
        pipeline.SetWind(storm);const auto bentPixels=draw(opaque.Get());pipeline.SetWind({});
        const auto bent=read(pipeline.MeshSelection().MeshInstances(),3*sizeof(MeshPlantInstance));
        for(int i=0;i<3;++i) {
            MeshPlantInstance gpu;std::memcpy(&gpu,bent.data()+i*sizeof(MeshPlantInstance),sizeof(gpu));
            const float x=HalfToFloat(static_cast<std::uint16_t>(gpu.windNow&0xffff)),y=HalfToFloat(static_cast<std::uint16_t>(gpu.windNow>>16));
            Require(x>0.3f&&std::abs(y)<0.05f*x&&gpu.windPrev==gpu.windNow,"a storm bends every copy the way the air goes ("+std::to_string(x)+", "+std::to_string(y)+")");
        }
        Require(bentPixels>300,"bent copies still draw ("+std::to_string(bentPixels)+" pixels)");
    }
    const auto cut=draw(halfClear.Get());
    const auto complex=draw(complexAtlas.Get()),plain=draw(unmarked.Get());
    Require(none==0,"no mesh plants, nothing cyan");
    Require(full>300,"three copies of the model draw ("+std::to_string(full)+" pixels)");
    Require(pipeline.MeshPlants().LastDraws()==1,"one draw, of the ready type");
    Require(cut>full/4&&cut<full*3/4,"the alpha test cuts the transparent half ("+std::to_string(cut)+" of "+std::to_string(full)+" pixels)");
    Require(complex>full*85/100,"a complex grass atlas draws its upper half over the whole model ("+std::to_string(complex)+" of "+std::to_string(full)+" pixels)");
    Require(plain>full/4&&plain<full*3/4,"without the mark the same layout is a plain texture, its clear half cut ("+std::to_string(plain)+" of "+std::to_string(full)+" pixels)");
    std::cout<<"Mesh plant draw: a model in the game's layout, three copies chosen and built on the GPU as the CPU reference makes them (past the range, out of view and a type not ready left out; "<<full<<" pixels), the alpha test cutting half ("<<cut<<"), a complex grass atlas read by its mark ("<<complex<<", unmarked "<<plain<<"): PASS\n";
}
ComPtr<ID3D11ShaderResourceView> SolidAtlas(ID3D11Device* device,std::uint32_t texel) {
    std::vector<std::uint32_t> pixels(64*64,texel);
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=64;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA initial{pixels.data(),64*4,0};
    ComPtr<ID3D11Texture2D> texture;ComPtr<ID3D11ShaderResourceView> view;
    HR(device->CreateTexture2D(&desc,&initial,&texture));HR(device->CreateShaderResourceView(texture.Get(),nullptr,&view));return view;
}
void CheckSurfaceDraw() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    constexpr unsigned width=384,height=256;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&desc,nullptr,&color));HR(device->CreateRenderTargetView(color.Get(),nullptr,&rtv));
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&desc,nullptr,&depth));HR(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv));
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readback;HR(device->CreateTexture2D(&desc,nullptr,&readback));
    D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&viewport);
    Limits limits;limits.nearEnd=400;limits.middleEnd=500;limits.farEnd=1000;limits.fourthStart=1000;limits.maxBlades=8192;
    World world(limits);world.Reset(1);std::vector<Root> roots;
    for(unsigned i=0;i<200;++i)roots.push_back(MakeRoot({static_cast<float>(i%20)*16-160,static_cast<float>(i/20)*25,0}));
    world.Insert(1,roots,{});
    Pipeline pipeline;std::string error;Require(pipeline.Create(device.Get(),limits.maxBlades,error),error);
    Constants constants{};const auto view=TestView();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    constants.lodDistances[0]=limits.nearEnd;constants.lodDistances[1]=limits.middleEnd;constants.lodDistances[2]=limits.farEnd;
    constants.detail[0]=1;constants.detail[1]=4000;
    struct Image {std::vector<unsigned char> pixels;double sum{};unsigned covered{};};
    auto draw=[&](ID3D11ShaderResourceView* atlas,float strength,const Constants* light=nullptr) {
        pipeline.SetSurface(atlas);auto c=light?*light:constants;c.detail[0]=strength;
        const float clear[4]{0,0,0,1};
        for(int frame=0;frame<3;++frame) {
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,c,false,error),error);
        }
        context->CopyResource(readback.Get(),color.Get());D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map));
        Image image;image.pixels.resize(width*height*4);
        for(unsigned y=0;y<height;++y)std::memcpy(image.pixels.data()+y*width*4,static_cast<unsigned char*>(map.pData)+y*map.RowPitch,width*4);
        context->Unmap(readback.Get(),0);
        for(std::size_t i=0;i<image.pixels.size();i+=4) {const unsigned s=image.pixels[i]+image.pixels[i+1]+image.pixels[i+2];image.sum+=s;image.covered+=s>0;}
        return image;
    };
    const auto flat=draw(nullptr,1);
    Require(flat.covered>300,"shaded grass draws ("+std::to_string(flat.covered)+" pixels)");
    const auto brighter=SolidAtlas(device.Get(),0xFFFF8080u);
    const auto doubled=draw(brighter.Get(),1);
    Require(doubled.covered==flat.covered&&doubled.sum>flat.sum*1.3,"an atlas doubling the colour brightens the grass ("+std::to_string(doubled.sum/flat.sum)+"x)");
    const auto off=draw(nullptr,0);
    Require(draw(brighter.Get(),0).pixels==off.pixels,"strength 0 ignores the atlas, pixel for pixel");
    int most=0;for(std::size_t i=0;i<off.pixels.size();++i)most=std::max(most,std::abs(static_cast<int>(off.pixels[i])-static_cast<int>(flat.pixels[i])));
    Require(most<=1,"the flat atlas (128, 128, 128, 255) draws what no atlas draws (largest difference "+std::to_string(most)+")");
    const auto leaning=SolidAtlas(device.Get(),0xFF80FFFFu);
    const auto leaned=draw(leaning.Get(),1);
    Require(leaned.covered==flat.covered,"a leaning atlas leaves no pixel black (no NaN from the frame)");
    Require(leaned.pixels!=flat.pixels,"a leaning atlas changes the shading");
    std::cout<<"Surface draw: the atlas brightens and leans the near grass, the flat atlas and strength 0 change nothing, no NaN: PASS\n";
    Require(constants.sky[3]==1&&constants.sky[2]==0&&constants.canopy[0]==0,"the constants' defaults are the flat sky and no canopy shade");
    auto canopy=constants;canopy.canopy[0]=1;canopy.canopy[3]=4000;
    const auto shaded=draw(nullptr,1,&canopy);
    Require(shaded.covered==flat.covered&&shaded.sum<flat.sum*0.98,"the canopy's shade darkens the grass ("+std::to_string(shaded.sum/flat.sum)+"x), no pixel black");
    auto sky=constants;sky.canopy[3]=4000;SkyShape(sky,1);
    Require(sky.sky[3]<1&&sky.sky[2]>0&&std::abs(sky.sky[3]+sky.sky[2]-1)<1e-6f,"the sky's shape keeps 1 straight up");
    bool shaped=true;
    for(unsigned c=0;c<3;++c)for(unsigned i=0;i<4;++i)shaped=shaped&&std::abs(sky.ambientLight[c][i]-sky.ambient[c]*sky.sky[i])<1e-6f;
    for(unsigned c=0;c<3;++c)shaped=shaped&&constants.ambientLight[c][3]==constants.ambient[c]&&constants.ambientLight[c][2]==0;
    Require(shaped,"the shaders' ambient light is the flat ambient by the sky's shape, by default flat");
    const auto skied=draw(nullptr,1,&sky);
    Require(skied.covered==flat.covered&&skied.pixels!=flat.pixels,"the sky by facing changes the shading, no pixel black (no NaN)");
    auto both=sky;both.canopy[0]=0.5f;
    const auto together=draw(nullptr,1,&both);
    Require(together.covered==flat.covered&&together.pixels!=skied.pixels,"sky and canopy together shade further, no pixel black");
    auto behind=constants,ahead=constants;
    behind.lightDirection[0]=ahead.lightDirection[0]=0;behind.lightDirection[2]=ahead.lightDirection[2]=0.259f;
    behind.lightDirection[1]=-0.966f;ahead.lightDirection[1]=0.966f;
    {auto opaqueBehind=behind,opaqueAhead=ahead;opaqueBehind.appearance[3]=opaqueAhead.appearance[3]=0;
     const double lit=draw(nullptr,1,&opaqueBehind).sum,against=draw(nullptr,1,&opaqueAhead).sum;
     Require(lit>against*1.3,"the sun behind the camera lights the side seen ("+std::to_string(lit/against)+"x the light with the sun ahead)");}
    const double backlit=draw(nullptr,1,&ahead).sum/draw(nullptr,1,&behind).sum;
    Require(backlit>0.55&&backlit<1,"grass against the sun keeps "+std::to_string(backlit)+" of its light with the sun behind (want 0.55 to 1)");
    std::cout<<"Light draw: canopy shade darkens, the sky by facing shades, against the sun "<<backlit<<" of the light, no NaN: PASS\n";
}
void CheckGPU() {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,testDriver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    constexpr unsigned width=384,height=256;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=width;desc.Height=height;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&desc,nullptr,&color));HR(device->CreateRenderTargetView(color.Get(),nullptr,&rtv));
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&desc,nullptr,&depth));HR(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv));
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> readback;HR(device->CreateTexture2D(&desc,nullptr,&readback));
    D3D11_VIEWPORT viewport{0,0,static_cast<float>(width),static_cast<float>(height),0,1};context->RSSetViewports(1,&viewport);
    Pipeline pipeline;std::string error;Require(pipeline.Create(device.Get(),8192,error),error);
    Frame frame;
    for(unsigned i=0;i<1000;++i) {
        const float x=static_cast<float>(i%40)*8-160,y=static_cast<float>(i/40)*10;
        frame.lod[i%4].push_back({{x,y,0},static_cast<float>(i)*2.4f,55+static_cast<float>(i%23),1.6f,12,static_cast<float>(i)});
    }
    Constants constants{};const auto view=TestView();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);constants.debugLod=1;
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    auto* sentinelTarget=rtv.Get();context->OMSetRenderTargets(1,&sentinelTarget,nullptr);
    const float clear[4]{0,0,0,0.5f};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
    Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),frame,constants,false,error),error);
    D3D11_PRIMITIVE_TOPOLOGY topology;context->IAGetPrimitiveTopology(&topology);Require(topology==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST,"restore topology");
    ComPtr<ID3D11RenderTargetView> restoredTarget;ComPtr<ID3D11DepthStencilView> restoredDepth;context->OMGetRenderTargets(1,&restoredTarget,&restoredDepth);
    Require(restoredTarget.Get()==rtv.Get()&&!restoredDepth,"restore render targets");
    ComPtr<ID3D11VertexShader> restoredShader;context->VSGetShader(&restoredShader,nullptr,nullptr);Require(!restoredShader,"restore VS");
    auto read=[&](bool output) {
        context->CopyResource(readback.Get(),color.Get());D3D11_MAPPED_SUBRESOURCE map{};HR(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map));
        unsigned covered=0,red=0,green=0,blue=0;
        std::ofstream preview;if(output){preview.open(NMN_TEST_OUTPUT,std::ios::binary);preview<<"P6\n"<<width<<' '<<height<<"\n255\n";}
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            const auto* pixel=static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*4;
            if(pixel[0]||pixel[1]||pixel[2]){++covered;red+=pixel[0]>pixel[1]&&pixel[0]>pixel[2];green+=pixel[1]>pixel[0]&&pixel[1]>pixel[2];blue+=pixel[2]>pixel[0]&&pixel[2]>pixel[1];}
            Require(pixel[3]>=127&&pixel[3]<=128,"preserve scene alpha (UNORM clear rounding)");if(output)preview.write(reinterpret_cast<const char*>(pixel),3);
        }
        context->Unmap(readback.Get(),0);
        if(output)Require(red>20&&green>20&&blue>20,"all three LOD shaders visible");return covered;
    };
    const auto covered=read(true);Require(covered>100,"procedural blades rasterized");
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),frame,constants,false,error),error);Require(read(false)==0,"depth occlusion");
    const auto reverse=TestView(true);std::memcpy(constants.projection,reverse.projection.data(),64);
    Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),frame,constants,true,error),error);Require(read(false)>100,"reversed depth visibility");
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
    Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),frame,constants,true,error),error);Require(read(false)==0,"reversed depth occlusion");
    Limits generatedLimits;generatedLimits.nearEnd=400;generatedLimits.middleEnd=500;generatedLimits.farEnd=1000;generatedLimits.fourthStart=1000;generatedLimits.maxBlades=8192;
    World generated(generatedLimits);generated.Reset(1);std::vector<Root> generatedRoots;
    for(unsigned i=0;i<200;++i)generatedRoots.push_back(MakeRoot({static_cast<float>(i%20)*16-160,static_cast<float>(i/20)*25,0}));
    generated.Insert(1,generatedRoots,{});
    constants.lodDistances[0]=generatedLimits.nearEnd;constants.lodDistances[1]=generatedLimits.middleEnd;constants.lodDistances[2]=generatedLimits.farEnd;
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    std::memcpy(constants.projection,view.projection.data(),64);
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error),error);
    Require(read(true)>100,"indirect grass draw / all three LODs visible");
    {
        constexpr unsigned kSide=128;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kSide;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> map;HR(device->CreateTexture2D(&desc,nullptr,&map));
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};view.Format=DXGI_FORMAT_D32_FLOAT;view.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;view.Texture2DArray.ArraySize=1;
        ComPtr<ID3D11DepthStencilView> mapDepth;HR(device->CreateDepthStencilView(map.Get(),&view,&mapDepth));
        context->ClearDepthStencilView(mapDepth.Get(),D3D11_CLEAR_DEPTH,1,0);
        const float worldToMap[16]{1.0f/1024,0,0,0, 0,1.0f/1024,0,0, 0,0,-1.0f/2000,0, 0.5f,0.5f,0.5f,1};
        const D3D11_VIEWPORT port{0,0,static_cast<float>(kSide),static_cast<float>(kSide),0,1};
        Require(pipeline.CastersReady(),"the near tier's constants are kept for the casters");
        Require(pipeline.DrawShadowCasters(context.Get(),mapDepth.Get(),port,worldToMap,error),error);
        ComPtr<ID3D11VertexShader> after;context->VSGetShader(&after,nullptr,nullptr);Require(!after,"the casters restore the state");
        auto staging=desc;staging.Usage=D3D11_USAGE_STAGING;staging.BindFlags=0;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> back;HR(device->CreateTexture2D(&staging,nullptr,&back));context->CopyResource(back.Get(),map.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(back.Get(),0,D3D11_MAP_READ,0,&mapped));
        unsigned written=0;bool where=true,depth=true;float lx=1e9f,hx=-1e9f,ly=1e9f,hy=-1e9f,ld=1e9f,hd=-1e9f;
        for(unsigned y=0;y<kSide;++y)for(unsigned x=0;x<kSide;++x) {
            float d;std::memcpy(&d,static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch+x*4,4);
            if(d>=0.9999f)continue;
            ++written;
            const float wx=(static_cast<float>(x)+0.5f)/kSide*1024-512,wy=(static_cast<float>(y)+0.5f)/kSide*1024-512;
            lx=std::min(lx,wx);hx=std::max(hx,wx);ly=std::min(ly,wy);hy=std::max(hy,wy);ld=std::min(ld,d);hd=std::max(hd,d);
            where=where&&wx>-200&&wx<190&&wy>-30&&wy<270;
            depth=depth&&d>(1000-200.0f)/2000&&d<=0.5f+0.005f;
        }
        context->Unmap(back.Get(),0);
        Require(written>20&&where&&depth,"the near blades cast into the map where they stand, at their height ("+std::to_string(written)+" texels, x "+std::to_string(lx)+".."+std::to_string(hx)+", y "+std::to_string(ly)+".."+std::to_string(hy)+", depth "+std::to_string(ld)+".."+std::to_string(hd)+")");
        std::cout<<"Grass shadow casters: the near blades drawn into a shadow map from above, in place and at height: PASS\n";
    }
    auto imageBytes=[&]() {
        context->CopyResource(readback.Get(),color.Get());D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::vector<unsigned char> pixels(width*height*4);
        for(unsigned y=0;y<height;++y)std::memcpy(pixels.data()+y*width*4,static_cast<unsigned char*>(mapped.pData)+y*mapped.RowPitch,width*4);
        context->Unmap(readback.Get(),0);return pixels;
    };
    const auto gpuImage=imageBytes();
    {
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error,DrawPass::DepthOnly),error);
        Require(read(false)==0,"the depth pass writes no colour");
        Require(pipeline.DrawSelected(context.Get(),rtv.Get(),dsv.Get(),view,constants,false,error),error);
        Require(imageBytes()==gpuImage,"the colour pass over the depth pass draws the full draw's image");
        pipeline.SetDepthTiers(1);
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error,DrawPass::DepthOnly),error);
        Require(pipeline.DrawSelected(context.Get(),rtv.Get(),dsv.Get(),view,constants,false,error),error);
        Require(imageBytes()==gpuImage,"with the near tier's depth alone, the colour pass still draws the full draw's image");
        pipeline.SetDepthTiers(3);
        std::cout<<"Split draw: the depth pass (all tiers, or the near one) then the colour pass draw the full draw's image: PASS\n";
    }
    {
        Pipeline staged;Require(staged.Create(device.Get(),generatedLimits.maxBlades,error),error);
        staged.StagePlacement(generatedLimits,generated.Capture(),false);
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(staged.DrawStaged(context.Get(),rtv.Get(),dsv.Get(),view,constants,false,error),error);
        Require(staged.Staging().completed&&staged.Staging().frames==1,"a small staged pool swaps in on its first frame");
        Require(imageBytes()==gpuImage,"a staged placement draws exactly what the resident world draws");
        staged.ClearPlacement();
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(staged.DrawStaged(context.Get(),rtv.Get(),dsv.Get(),view,constants,false,error),error);
        Require(read(false)==0,"a cleared staged pipeline draws nothing");
        std::cout<<"Staged far pipeline: same image as the resident path, nothing after clear: PASS\n";
    }
    {
        Limits limits;limits.nearEnd=200;limits.middleEnd=400;limits.fourthStart=1000;limits.farEnd=1800;
        limits.maxBlades=8192;limits.heightMin=limits.heightMax=128;limits.widthMin=limits.widthMax=4;
        const Root third=MakeRoot({-250,400,0}),fourth=MakeRoot({250,900,0});
        World both(limits),outerOnly(limits);both.Reset(1);outerOnly.Reset(1);
        const Root roots[]{third,fourth};both.Insert(1,roots,{});outerOnly.Insert(1,{&fourth,1},{});
        View outerView=view;outerView.cull=false;
        Require(!both.Build(outerView).lod[3].empty()&&!outerOnly.Build(outerView).lod[3].empty(),"fourth LOD fixture must classify its outer root");
        Pipeline fourthPipeline;Require(fourthPipeline.Create(device.Get(),limits.maxBlades,error),error);
        Constants fourthConstants=constants;fourthConstants.debugScale=4;
        auto render=[&](const World& world){
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(fourthPipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,outerView,fourthConstants,false,error),error);
            return imageBytes();
        };
        const auto full=render(both),outer=render(outerOnly);
        unsigned fourthPixels=0;
        for(unsigned p=0;p<full.size();p+=4){
            const bool fullFourth=full[p]>full[p+1]&&full[p+2]>full[p+1];
            const bool isolatedFourth=outer[p]>outer[p+1]&&outer[p+2]>outer[p+1];
            Require(fullFourth==isolatedFourth,"fourth LOD raster must fetch its own blade bin after the third LOD");
            fourthPixels+=fullFourth;
        }
        Require(fourthPixels>0,"fourth LOD raster must reach visible pixels");
        fourthConstants.debugLod=0;fourthConstants.debugScale=1;
        const float terrain[4]{0.4f,0.4f,0.4f,0.5f};
        auto renderCoverage=[&](float opacity){
            fourthConstants.wind[3]=opacity;
            context->ClearRenderTargetView(rtv.Get(),terrain);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(fourthPipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),outerOnly,outerView,fourthConstants,false,error),error);
            return imageBytes();
        };
        const auto opaque=renderCoverage(0),soft=renderCoverage(0.45f);
        unsigned blended=0;
        for(unsigned p=0;p<opaque.size();p+=4) {
            if(opaque[p]+5<102&&soft[p]>opaque[p]+2&&soft[p]<102)++blended;
            Require(soft[p+3]>=127&&soft[p+3]<=128,"far blend preserves scene alpha");
        }
        Require(blended>10,"fourth-tier canopy must blend over terrain instead of painting opaque dark dots");
    }
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
    Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),generated.Build(view),constants,false,error),error);
    const auto cpuImage=imageBytes();unsigned different=0;
    for(unsigned pixel=0;pixel<width*height;++pixel)if(std::abs(static_cast<int>(gpuImage[pixel*4])-cpuImage[pixel*4])>3||std::abs(static_cast<int>(gpuImage[pixel*4+1])-cpuImage[pixel*4+1])>3||std::abs(static_cast<int>(gpuImage[pixel*4+2])-cpuImage[pixel*4+2])>3)++different;
    Require(different<width*height/1000,"indirect LOD images must match CPU reference positions");
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,0,0);
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error),error);
    Require(read(false)==0,"indirect depth occlusion");
    Require(pipeline.Uploads()==1,"stationary placement must remain GPU resident");
    Require(pipeline.Statistics().serial>0&&pipeline.Statistics().stats.sourceRoots==200,"nonblocking GPU telemetry returns completed frame counters");
    Require(pipeline.Statistics().passedSamples>0,"telemetry confirms rasterized depth-passing samples, beyond submitted blade counts");
    std::cout<<"Indirect draw completed GPU sample: selection "<<pipeline.Statistics().selectionMs<<" ms, draw "<<pipeline.Statistics().drawMs<<" ms\n";
    D3D11_PRIMITIVE_TOPOLOGY restoredTopology;context->IAGetPrimitiveTopology(&restoredTopology);
    Require(restoredTopology==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST,"indirect draw restores topology");
    {
        World births(generatedLimits);births.Reset(1);auto planted=generatedRoots;
        for(auto& root:planted)root.spawnTime=0;
        births.Insert(1,planted,{});View growingView=view;
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
        Require(read(false)==0,"zero-age generated blades count but rasterize no pixels");
        for(unsigned frame=0;frame<32;++frame)growingView.time=AdvanceSimulation(growingView.time,1.0f/60,false);
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
        Require(read(false)>100,"engine-clock-driven zero-native population grows into visible production indirect geometry");
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
        Require(pipeline.Statistics().passedSamples>0&&pipeline.Statistics().stats.probes[0].height>0,"delayed visibility telemetry distinguishes mature pixels from zero-size dispatch counts");
        ComPtr<ID3D11Predicate> predicate;D3D11_QUERY_DESC desc{D3D11_QUERY_OCCLUSION_PREDICATE,0};HR(device->CreatePredicate(&desc,&predicate));
        context->Begin(predicate.Get());context->End(predicate.Get());context->Flush();
        BOOL ready=TRUE;while(context->GetData(predicate.Get(),&ready,sizeof(ready),0)==S_FALSE)std::this_thread::yield();
        Require(!ready,"empty test predicate");
        for(BOOL predicateValue:{FALSE,TRUE}) {
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            context->SetPredication(predicate.Get(),predicateValue);
            Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
            ComPtr<ID3D11Predicate> restored;BOOL value{};context->GetPredication(&restored,&value);
            Require(restored==predicate&&value==predicateValue,"restore inherited engine predication after grass");
            context->SetPredication(nullptr,FALSE);Require(read(false)>100,"owned grass draw cannot inherit a suppressing engine predicate");
        }
        std::cout<<"Visibility: zero-native grow-in, actual blade dimensions, depth-passing samples and inherited predication: PASS\n";
        const auto residentUploads=pipeline.Uploads();
        births.RetainTerrainTiles({});context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
        Require(read(false)==0&&pipeline.Uploads()==residentUploads,"resident retirement removes all rasterized grass without a full upload");
        births.Insert(1,planted,{});
        Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),births,growingView,constants,false,error),error);
        Require(read(false)>100&&pipeline.Uploads()==residentUploads,"resident slot reuse restores visible grass without a full upload");
    }
    ComPtr<ID3D11VertexShader> restoredIndirectShader;context->VSGetShader(&restoredIndirectShader,nullptr,nullptr);Require(!restoredIndirectShader,"indirect draw restores VS");
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error),error);
    const auto uploadsBeforeStreaming=pipeline.Uploads();
    const auto added=MakeRoot({7,7,0});generated.Insert(1,{&added,1},{});
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error),error);
    Require(pipeline.Uploads()==uploadsBeforeStreaming,"streaming insertion must patch resident placement without a full upload");
    const auto uploadsBeforeGround=pipeline.Uploads();
    const auto patchesBeforeGround=pipeline.RootPatches();
    const auto refined=generated.RefineGround({},1000,2,0,[](const Root&){return GroundPatch{GroundStatus::Valid,{0,0,1},18};});
    Require(refined.refined==2,"prepare terrain roots for indirect pipeline update");
    View spreadView=view;spreadView.time=1;
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,spreadView,constants,false,error),error);
    Require(pipeline.Uploads()==uploadsBeforeGround&&pipeline.RootPatches()==patchesBeforeGround+2,"terrain refinement must patch GPU roots without re-uploading the full field");
    generated.Reset(2);
    context->ClearRenderTargetView(rtv.Get(),clear);
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),generated,view,constants,false,error),error);Require(read(false)==0,"scene reset must clear GPU indirect draws");
    std::vector<Blade> tuft;
    for(unsigned b=0;b<32;++b)tuft.push_back({{static_cast<float>(b/8)*50-75,0,0},static_cast<float>(b)*2.4f,36+static_cast<float>(b%7)*3,1.4f,16+static_cast<float>(b%9),static_cast<float>(b)*0.7f});
    constants.debugLod=0;constants.lodDistances[0]=320;constants.lodDistances[1]=640;constants.lodDistances[3]=0.2f;
    auto naturalImage=[&](unsigned lod) {
        Frame shape;shape.lod[lod]=tuft;
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pipeline.Draw(context.Get(),rtv.Get(),dsv.Get(),shape,constants,false,error),error);return imageBytes();
    };
    auto changedPixels=[&](const auto& a,const auto& b) {
        unsigned changed=0;
        for(unsigned p=0;p<width*height;++p)if(std::abs(static_cast<int>(a[p*4])-b[p*4])>3||std::abs(static_cast<int>(a[p*4+1])-b[p*4+1])>3||std::abs(static_cast<int>(a[p*4+2])-b[p*4+2])>3)++changed;
        return changed;
    };
    const auto nearBoundary=naturalImage(0),middleBoundary=naturalImage(1);
    Require(changedPixels(nearBoundary,middleBoundary)<width*height/1000,"6 to 3 segment morph must agree at the LOD boundary");
    const auto originalTuft=tuft;for(auto& blade:tuft)blade.position.x=0;
    constants.lodDistances[1]=360;
    Require(changedPixels(naturalImage(0),naturalImage(1))<16,"closely spaced LOD thresholds must not overlap transition bands");
    tuft=originalTuft;constants.lodDistances[1]=640;
    constants.camera[1]=-640;
    const auto middleFarBoundary=naturalImage(1),farBoundary=naturalImage(2);
    const auto farBoundaryChanges=changedPixels(middleFarBoundary,farBoundary);
    Require(farBoundaryChanges<width*height/1000,"3 to 3 segment LODs must agree at the boundary; changed pixels "+std::to_string(farBoundaryChanges));
    constants.shape[2]=0;constants.lodDistances[2]=1600;constants.camera[1]=-960;
    const auto unmorphedFar=naturalImage(2);
    constants.shape[2]=960;
    const auto outerBoundaryChanges=changedPixels(naturalImage(2),naturalImage(3));
    const auto noMorphChanges=changedPixels(unmorphedFar,naturalImage(3));
    Require(outerBoundaryChanges<noMorphChanges&&outerBoundaryChanges<width*height/300,
        "far-to-fourth morph must reduce raster discontinuity; changed pixels "+std::to_string(outerBoundaryChanges)+" vs "+std::to_string(noMorphChanges));
    constants.shape[2]=0;constants.lodDistances[2]=16000;constants.camera[1]=-640;
    const auto randomFacing=naturalImage(2);
    constants.shape[1]=1;
    const auto cameraFacing=naturalImage(2);
    Require(changedPixels(randomFacing,cameraFacing)>width*height/1000,"far camera-facing clumps must change projected coverage");
    constants.shape[1]=0;
    constants.camera[1]=-320;constants.lodDistances[0]=2500;constants.lodDistances[1]=6500;
    std::fill_n(constants.ambient,3,1.0f);std::fill_n(constants.sunlight,3,0.0f);AmbientFromSky(constants);
    auto channels=[](const auto& pixels) {std::array<std::uint64_t,3> sums{};for(std::size_t p=0;p<pixels.size();p+=4)for(unsigned c=0;c<3;++c)sums[c]+=pixels[p+c];return sums;};
    constants.appearance[0]=0;const auto fresh=channels(naturalImage(0));
    constants.appearance[0]=1;const auto dry=channels(naturalImage(0));
    Require(fresh[1]>fresh[0]&&dry[0]>dry[1],"fresh and dry grass palette controls");
    constants.appearance[0]=0.55f;
    const auto darkFar=channels(naturalImage(2));constants.shape[3]=0.5f;
    const auto softenedFar=channels(naturalImage(2));constants.shape[3]=0;
    Require(softenedFar[0]>darkFar[0]&&softenedFar[1]>darkFar[1],"far root lift must reduce the dark distant speckle without changing geometry");
    std::fill_n(constants.ambient,3,0.0f);AmbientFromSky(constants);naturalImage(0);Require(read(false)==0,"natural material must respond to zero lighting");
    constants.fogNear[0]=constants.fogFar[0]=0.2f;constants.fogNear[1]=constants.fogFar[1]=0.4f;constants.fogNear[2]=constants.fogFar[2]=0.8f;
    constants.fogNear[3]=1;constants.fog[0]=0;constants.fog[1]=1;constants.fog[2]=1;constants.fog[3]=1;
    const auto fogged=channels(naturalImage(0));Require(fogged[2]>fogged[1]&&fogged[1]>fogged[0]&&fogged[0]>0,"sky fog blends the natural material");
    constants.fogFar[3]=0.5f;const auto faded=channels(naturalImage(0));constants.fogFar[3]=1;
    Require(faded[2]*10>fogged[2]*4&&faded[2]*10<fogged[2]*6,"the fog pass's fade halves the fogged grass at 0.5");
    {
        CompositeConstants pass{{1500.0f/48500.0f,1.0f/48500.0f,0.55f,0.8f},{0.24f,0.27f,0.29f,0.9f},{0.41f,0.46f,0.5f,0},{15,353840,0,0}};
        FogValues read;
        Require(FogFromComposite(pass,read)&&std::abs(read.nearDistance-1500)<0.5f&&std::abs(read.farDistance-50000)<1.0f&&read.power==0.55f&&read.clamp==0.8f&&read.fade==0.9f&&read.farColor[2]==0.5f,
            "the fog pass's constants read back as its near, far, power, clamp, fade and colours");
        pass.param[1]=0;Require(!FogFromComposite(pass,read)&&!read.valid,"a fog pass without a range is not fog");
        pass.param[1]=1.0f/48500.0f;pass.nearColor[3]=std::numeric_limits<float>::quiet_NaN();Require(!FogFromComposite(pass,read),"a fog pass without a finite fade is not fog");
    }
    constants.fogNear[3]=0;std::fill_n(constants.ambient,3,0.6f);AmbientFromSky(constants);constants.appearance[0]=0.55f;
    constants.time=1;const auto paused=naturalImage(0),pausedAgain=naturalImage(0);
    Require(paused==pausedAgain,"frozen wind must be deterministic");
    constants.time=3;Require(changedPixels(paused,naturalImage(0))>0,"wind must animate the curved grass");
    {
        D3D11_TEXTURE2D_DESC m{};m.Width=width;m.Height=height;m.MipLevels=1;m.ArraySize=1;m.Format=DXGI_FORMAT_R16G16_FLOAT;m.SampleDesc.Count=1;m.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> motionTexture;ComPtr<ID3D11RenderTargetView> motionView;HR(device->CreateTexture2D(&m,nullptr,&motionTexture));HR(device->CreateRenderTargetView(motionTexture.Get(),nullptr,&motionView));
        m.BindFlags=0;m.Usage=D3D11_USAGE_STAGING;m.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ComPtr<ID3D11Texture2D> motionRead;HR(device->CreateTexture2D(&m,nullptr,&motionRead));
        auto motionAfter=[&](auto&& draw) {
            const float zero[4]{};context->ClearRenderTargetView(motionView.Get(),zero);
            auto image=draw();
            context->CopyResource(motionRead.Get(),motionTexture.Get());D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(motionRead.Get(),0,D3D11_MAP_READ,0,&mapped));
            std::vector<float> largest(width*height);
            for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
                const auto* p=reinterpret_cast<const std::uint16_t*>(static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch)+x*2;
                largest[y*width+x]=std::max(std::abs(HalfToFloat(p[0])),std::abs(HalfToFloat(p[1])));
            }
            context->Unmap(motionRead.Get(),0);return std::pair{image,largest};
        };
        float viewProj[16]{};
        for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c)for(unsigned k=0;k<4;++k)viewProj[r*4+c]+=constants.view[r*4+k]*constants.projection[k*4+c];
        const auto colourOnly=naturalImage(0);
        std::memcpy(constants.viewProjNow,viewProj,64);std::memcpy(constants.viewProjPrev,viewProj,64);
        std::fill_n(constants.prevAdjust,3,0.0f);constants.prevAdjust[3]=constants.time;constants.motion[1]=1;
        pipeline.SetMotionTarget(motionView.Get());
        const auto [still,stillMotion]=motionAfter([&]{return naturalImage(0);});
        Require(changedPixels(still,colourOnly)==0,"the motion target leaves colour unchanged");
        Require(*std::max_element(stillMotion.begin(),stillMotion.end())<1e-4f,"a still camera and frozen wind write no motion");
        auto moving=[&](const auto& image,const auto& motion) {
            unsigned covered=0,outside=0;
            for(unsigned p=0;p<width*height;++p) {
                const bool drawn=image[p*4]||image[p*4+1]||image[p*4+2];
                covered+=drawn&&motion[p]>1e-4f;outside+=!drawn&&motion[p]>0;
            }
            return std::pair{covered,outside};
        };
        constants.prevAdjust[0]=8;
        const auto [panned,pannedMotion]=motionAfter([&]{return naturalImage(0);});
        const auto [cameraCovered,cameraOutside]=moving(panned,pannedMotion);
        Require(cameraCovered>100&&cameraOutside==0,"camera motion reaches the drawn grass, and only it");
        constants.prevAdjust[0]=0;constants.prevAdjust[3]=constants.time-0.25f;
        const auto [fluttered,flutterMotion]=motionAfter([&]{return naturalImage(0);});
        Require(moving(fluttered,flutterMotion).first>0,"flutter in the wind has motion vectors");
        pipeline.SetMotionTarget(nullptr);constants.motion[1]=0;std::fill_n(constants.prevAdjust,4,0.0f);
        std::cout<<"Motion vectors: colour unchanged, still is zero, camera and flutter motion only on drawn grass: PASS\n";
    }
    {
        constants.debugLod=1;constants.shape[0]=0;const auto baseline=naturalImage(0);
        constants.shape[0]=1;const auto curved=naturalImage(0);
        auto coverage=[](const auto& pixels){unsigned count=0;for(unsigned p=0;p<pixels.size();p+=4)count+=(pixels[p]||pixels[p+1]||pixels[p+2]);return count;};
        const auto oldArea=coverage(baseline),newArea=coverage(curved);
        Require(changedPixels(baseline,curved)>100,"curvature control must visibly change the blade silhouette");
        Require(newArea>oldArea,"fuller arched blades increase canopy coverage in the fixed tuft comparison");
        auto save=[&](const char* name,const auto& pixels){std::ofstream file(std::filesystem::path(NMN_TEST_OUTPUT).parent_path()/name,std::ios::binary);file<<"P6\n"<<width<<' '<<height<<"\n255\n";for(unsigned p=0;p<pixels.size();p+=4)file.write(reinterpret_cast<const char*>(pixels.data()+p),3);};
        save("NMN_GrassShape_Baseline.ppm",baseline);save("NMN_GrassShape_Curved.ppm",curved);
        std::cout<<"Curved silhouette: same 32-blade tuft covers "<<oldArea<<" -> "<<newArea<<" pixels; baseline/arched previews saved: PASS\n";
        constants.shape[0]=0.85f;const auto standard=naturalImage(0);
        auto changedBy=[&](auto set){const Constants saved=constants;set();const auto image=naturalImage(0);constants=saved;return changedPixels(standard,image);};
        Require(changedBy([&]{constants.shape[0]=2;})>100,"curvature past 1 droops the blades further");
        Require(changedBy([&]{constants.form[0]=1;})>50&&changedBy([&]{constants.form[0]=0;})>50,"the bend's share at the tip reshapes the arc");
        Require(changedBy([&]{constants.form[1]=1;})>50&&changedBy([&]{constants.form[1]=8;})>50,"taper changes the width profile");
        Require(changedBy([&]{constants.form[2]=0.6f;})>50,"a blunt tip keeps width at the tip");
        Require(changedBy([&]{constants.form[3]=1.5f;})>50,"twist turns the blades");
        Require(changedBy([&]{constants.variation[0]=1;})>50,"curvature variation spreads the blades' arches");
        Require(changedBy([&]{constants.head[3]=1;})>50,"seed heads (v0.1.79) reshape the blades into stems with heads");
        Require(changedBy([&]{constants.variation[0]=0.5f;constants.form[0]=0.65f;constants.form[1]=2;constants.form[2]=0;constants.form[3]=0;})==0,"the Constants defaults are the old blade's form");
        constants.debugLod=0;
        const auto green=naturalImage(0);
        const Constants saved=constants;
        for(float* c:{constants.rootGreen,constants.tipGreen,constants.rootDry,constants.tipDry}){c[0]=0.5f;c[1]=0.05f;c[2]=0.02f;}
        const auto red=naturalImage(0);constants=saved;
        unsigned redder=0;for(unsigned p=0;p<red.size();p+=4)redder+=(static_cast<int>(red[p])-red[p+1])>(static_cast<int>(green[p])-green[p+1])+20;
        Require(redder>100,"the palette's colours reach the drawn blades");
        {
            const Constants plain=constants;
            constants.head[3]=1;for(float* h:{constants.headGreen,constants.headDry}){h[0]=0.02f;h[1]=0.05f;h[2]=0.5f;}
            const auto headed=naturalImage(0);constants=plain;
            unsigned bluer=0;for(unsigned p=0;p<headed.size();p+=4)bluer+=(static_cast<int>(headed[p+2])-headed[p+1])>(static_cast<int>(green[p+2])-green[p+1])+20;
            Require(bluer>50,"the seed heads' colour reaches their tips");
        }
        std::cout<<"Look form and palette: curvature to 2, bend at tip, taper, blunt tip, twist, variation, seed heads and colours each change the image; defaults unchanged: PASS\n";
        constants.debugLod=0;
    }
    World naturalPreview(generatedLimits);naturalPreview.Reset(1);naturalPreview.Insert(1,generatedRoots,{});
    constants.lodDistances[0]=generatedLimits.nearEnd;constants.lodDistances[1]=generatedLimits.middleEnd;constants.lodDistances[2]=generatedLimits.farEnd;
    context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
    Require(pipeline.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),naturalPreview,view,constants,false,error),error);
    const auto naturalPixels=imageBytes();
    const auto previewPath=std::filesystem::path(NMN_TEST_OUTPUT).parent_path()/"NMN_GrassNaturalPreview.ppm";
    std::ofstream naturalFile(previewPath,std::ios::binary);naturalFile<<"P6\n"<<width<<' '<<height<<"\n255\n";
    for(std::size_t p=0;p<naturalPixels.size();p+=4)naturalFile.write(reinterpret_cast<const char*>(naturalPixels.data()+p),3);
    std::cout<<"Natural grass: palette, lighting/fog, deterministic wind, 6/3/3/2 geometry morph continuity: PASS\n";
    {
        Limits config;config.maxBlades=8192;config.heightMin=config.heightMax=128;config.widthMin=config.widthMax=4;config.nearBlades=32;
        const Root roots[]{MakeRoot({0,0,0}),MakeRoot({-280,0,0}),MakeRoot({-900,0,0}),MakeRoot({900,0,0}),MakeRoot({0,-1000,0}),MakeRoot({0,0,5000})};
        Constants appearance=constants;appearance.debugLod=1;
        auto render=[&](bool cull,float scale,bool edgeOnly) {
            config.clumpCulling=cull;World world(config);world.Reset(1);world.Insert(1,edgeOnly?std::span(roots+1,1):std::span(roots),{});
            Pipeline temporary;Require(temporary.Create(device.Get(),config.maxBlades,error),error);appearance.debugScale=scale;
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(temporary.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),world,view,appearance,false,error),error);return imageBytes();
        };
        const auto edge=render(true,1,true);unsigned visiblePixels=0;for(unsigned p=0;p<edge.size();p+=4)visiblePixels+=(edge[p]||edge[p+1]||edge[p+2]);
        Require(visiblePixels>0,"a bent blade entering the screen must survive even when its anchor is outside the view");
        for(float curve:{0.0f,1.0f,2.0f})for(float scale:{1.0f,4.0f}) {appearance.shape[0]=curve;Require(render(false,scale,false)==render(true,scale,false),"conservative clump culling must preserve baseline/full-curvature raster output including max debug scale");}
        appearance.form[0]=1;appearance.form[1]=10;appearance.form[2]=1;appearance.form[3]=3.14159f;appearance.variation[0]=1;
        Require(render(false,4,false)==render(true,4,false),"conservative clump culling must hold for the look's extreme form");
        std::cout<<"Clump raster: off-screen anchors with visible bent blades and pixel-identical coarse/fine draws at scale 1/4: PASS\n";
    }
    {
        const D3D11_VIEWPORT halves[2]{{0,0,width/2.0f,static_cast<float>(height),0,1},{width/2.0f,0,width/2.0f,static_cast<float>(height),0,1}};
        View eyes[2]{view,view};Constants eyeConstants[2]{constants,constants};
        for(int e=0;e<2;++e) {
            std::memcpy(eyes[e].view.data(),constants.view,64);std::memcpy(eyes[e].projection.data(),constants.projection,64);
            eyes[e].view[12]+=e?-2.2f:2.2f;eyes[e].projection[8]=e?0.12f:-0.12f;eyes[e].cull=true;
        }
        View both;Require(Stereo::Combine(eyes[0],eyes[1],both),"the two test eyes combine");
        for(int e=0;e<2;++e) {
            eyes[e].position=both.position;
            std::memcpy(eyeConstants[e].view,eyes[e].view.data(),64);std::memcpy(eyeConstants[e].projection,eyes[e].projection.data(),64);
        }
        auto alone=[&](int e) {
            Pipeline temporary;Require(temporary.Create(device.Get(),generatedLimits.maxBlades,error),error);
            context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            Require(temporary.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),naturalPreview,eyes[e],eyeConstants[e],false,error,DrawPass::Full,&halves[e]),error);return imageBytes();
        };
        const auto leftAlone=alone(0),rightAlone=alone(1);
        Pipeline pair;Require(pair.Create(device.Get(),generatedLimits.maxBlades,error),error);
        context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(pair.DrawGenerated(context.Get(),rtv.Get(),dsv.Get(),naturalPreview,both,eyeConstants[0],false,error,DrawPass::Full,&halves[0]),error);
        Require(pair.DrawAgain(context.Get(),rtv.Get(),dsv.Get(),both,eyeConstants[1],false,error,DrawPass::Full,&halves[1]),error);
        const auto together=imageBytes();
        unsigned drawn[2]{},wrong[2]{},spilled=0,differ=0;
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x) {
            const unsigned p=(y*width+x)*4;const int e=x>=width/2;const auto& single=e?rightAlone:leftAlone;const auto& other=e?leftAlone:rightAlone;
            drawn[e]+=single[p]||single[p+1]||single[p+2];spilled+=other[p]||other[p+1]||other[p+2];
            wrong[e]+=together[p]!=single[p]||together[p+1]!=single[p+1]||together[p+2]!=single[p+2];
            const unsigned q=(y*width+(x+width/2)%width)*4;differ+=e==0&&(leftAlone[p]!=rightAlone[q]||leftAlone[p+1]!=rightAlone[q+1]);
        }
        Require(drawn[0]>500&&drawn[1]>500,"each eye draws grass in its own half");
        Require(spilled==0,"no eye draws into the other eye's half");
        Require(differ>100,"the two eyes see different pictures");
        Require(wrong[0]==0&&wrong[1]==0,"both eyes drawn from one selection match each eye drawn alone ("+std::to_string(wrong[0])+" / "+std::to_string(wrong[1])+" pixels differ)");
        std::cout<<"Two eyes: one selection from the combined view, "<<drawn[0]<<" / "<<drawn[1]<<" pixels, each half identical to that eye drawn alone: PASS\n";
    }
    std::cout<<(testDriver==D3D_DRIVER_TYPE_WARP?"WARP":"Hardware")<<": production shaders / four LODs / forward+reverse depth / state / alpha / indirect resident placement / async telemetry: PASS ("<<covered<<" reference pixels)\nPreview: "<<NMN_TEST_OUTPUT<<'\n';
}
}
int main(int argc,char** argv) {
    try {
        std::vector<std::string> wanted;for(int i=1;i<argc;++i)if(const std::string a=argv[i];a=="--hardware")testDriver=D3D_DRIVER_TYPE_HARDWARE;else wanted.push_back(a);
        if(wanted.size()==2&&wanted[0]=="areas") {CheckSplitPresets(wanted[1]);return 0;}
        const std::pair<const char*,void(*)()> parts[]{{"core",[]{CheckSeasonMarks();CheckShaderCache();CheckCore();CheckGround();CheckFarCache();CheckFarSource();}},{"selection",[]{CheckSelection(testDriver);}},
            {"draw",[]{CheckCapture(testDriver);CheckGPU();CheckEarlyGrass();}},{"plants",[]{CheckPlantMarks();CheckPlantDraw();CheckMeshPlantDraw();CheckSurfaceDraw();}},{"trees",[]{CheckTreeCards(testDriver);}}};
        for(const auto& w:wanted)Require(std::any_of(std::begin(parts),std::end(parts),[&](const auto& p){return w==p.first;}),"no part named "+w);
        if(!wanted.empty()&&std::find(wanted.begin(),wanted.end(),"core")==wanted.end())UseShaderCache(std::filesystem::path(NMN_TEST_OUTPUT).parent_path()/"TestShaders");
        for(const auto& [name,run]:parts)if(wanted.empty()||std::find(wanted.begin(),wanted.end(),name)!=wanted.end())run();
        return 0;
    } catch(const std::exception& error) {std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
}
