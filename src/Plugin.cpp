// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <spdlog/async.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <Windows.h>
#include <Psapi.h>
#include "GrassPipeline.h"
#include "GrassEnvironment.h"
#include "GrassGloss.h"
#include "GameFog.h"
#include "GrassPrograms.h"
#include "GrassWind.h"
#include "GrassGround.h"
#include "SceneCapture.h"
#include "EarlyGrass.h"
#include "GroundSeasonMarks.h"
#include "StateGuard.h"
#include "FarObjects.h"
#include "FarGround.h"
#include "ContactGather.h"
#include "ContactGpu.h"
#include "Blasts.h"
#include "Landings.h"
#include "NearTrees.h"
#include "Swings.h"
#include "Marks.h"
#include "MarksGpu.h"
#include "BloodGpu.h"
#include "Wounds.h"
#include "FarRegion.h"
#include "MeshPlants.h"
#include "PlantTextures.h"
#include "DistantTrees.h"
#include "MeshPlantCover.h"
#include "GrassCulling.h"
#include "Ini.h"
#include "GrassLook.h"
#include "GrassRules.h"
#include "PlantFile.h"
#include "SettingsMenu.h"
#include "AreaStyles.h"
#include "GrassView.h"
#include "SunShadow.h"
#include "SurfaceAtlas.h"
#include "WorkFolder.h"
#include "FarSource.h"
#include "SimulationClock.h"
#include "Stereo.h"
#include <bit>
#include <limits>
#include <optional>
#include <unordered_map>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <unordered_set>

using namespace std::literals;
namespace {
using namespace NMN::Grass;
namespace Wounds=NMN::Wounds;
std::mutex frameLock;
World world;
std::vector<SourceTile> terrainDomain;
float nextTerrainRefresh=-1;
std::chrono::steady_clock::time_point nextGenerationLog;
Pipeline pipeline;
Pipeline farPipeline;
std::optional<FarPublication> farPending;
std::size_t farRoots{},farTiles{};
FarThinning farThinning;
bool farResident{};
Microsoft::WRL::ComPtr<ID3D11Device> pipelineDevice;
bool enabled=true,debugLod=false,diagnostic=false,active=false,loading=false,failed=false,farFailed=false;
bool farPipelineReady=false;
bool farGrass=true;
std::vector<FarPluginFile> loadOrder;
bool useSkyLighting=true,useSkyFog=true;
bool terrainSpread=true;
GrassSurvey grassSurvey;ModelSurvey modelSurvey;FrameStats frameStats;bool meshPlantSurvey=false,modelSurveyLogged{};float activeSince=-1;
TreeSurvey treeSurvey;ModelSurvey treeModelSurvey;bool treeSurveyOn=false,treeModelsLogged{};std::uint64_t treeSurveyWorld{};
TreeCardBake treeCardBake;bool treeCardsOn=false,treeCardsLogged{};float treeCardMinHeight=512;int treeCardCell=512,treeCardViews=16;std::vector<TreeModelUse> treeCardModels;
int treeCardViewsAbove=8;float treeCardAboveAngle=30;
int treeCardCellMin=128;float treeCardTexelUnits=8;
std::unordered_set<std::string> treeCardAsked;unsigned treeCardLoadedRound{};
bool hideGameTreeLod=true,gameTreesHidden{},gameTreesLogged{};float gameTreeDistance{};
bool hideNearTrees{};
bool treeCardReuse=true,treeTurnLogged{};
FarTrees treeForest;std::vector<std::string> treeForestModels;std::uint64_t treeForestWorld{};bool treeForestChanged{};
TreeCardLoader treeCardLoader;std::unordered_map<std::string,CardPlace> treeCardPlaces;
std::unique_ptr<TreeCardsRead> treeCardsPending;std::optional<std::vector<CardInstance>> treeInstancesPending;std::uint64_t treeInstancesPendingWorld{};
bool treeCardSeasons=true;std::vector<TypeModel> treeForestOwn;std::vector<std::uint32_t> treeForestForms;Season treeForestSeason{};
std::vector<std::uint8_t> treeForestTall;
std::optional<SeasonSettings> seasonSettings;std::map<Season,SeasonTreeSwaps> seasonSwaps;std::chrono::steady_clock::time_point nextSeasonCheck{};
std::string seasonSource;
bool grassSeasons=true;std::chrono::steady_clock::time_point nextGroundSeasonCheck{};
TreeCardRenderer treeCardRenderer;bool treeCardDrawFailed{};std::uint64_t treeDrawWorld{};std::uint32_t treeDrawnFrame=~0u;
TreeCrownRenderer treeCrownRenderer;bool treeCrownsOn=true,treeCrownDrawFailed{},treeCrownsUploadLogged{};
float treeCrownRing=12288,treeCrownBlend=2048,treeCrownLeafPixels=6,treeCrownLeastLeaves=0.1f,treeCrownTrunkPixels=1,treeCrownEnd{};unsigned treeCrownTexture=512;
std::shared_ptr<const CrownTrees> treeCrownTreesPending;
constexpr std::size_t kCrownUploadBytes=std::size_t(8)<<20;
GameLight gameLight;bool gameLightRead{},lightLogged{};
CardLight treeLight;
CardWind treeWind;float treeSwayClock{};struct CardAirHistory {CardAir air;bool valid{};} treeLastAir;
float treeCardFade=1;
bool treeCardShadows=true;std::uint64_t treeShadowFrames{};
bool treeCardHalfNormals=true;
struct TreeCellStats {unsigned waited{},forced{},atOnce{};double longestMs{};};
TreeCellStats treeCellStats;
World meshWorld;Density meshDensity;DensitySettings meshSettings;MeshModels meshModels;MeshPlantFrame meshFrame;
bool meshPlantsOn=false;float meshPlantRange=2500,meshPlantSpacing=0,meshPlantDensity=1;
float meshPlantStiffness=2;
float meshPlantStep=60,meshPlantDensest=0;GrassCoverStats meshCover;
float gameGrassGrid=60,meshPlantShare=0.25f;
struct MeshWindow {unsigned frames{},draws{},probes{},accepted{};double buildMs{},worstBuildMs{};
    unsigned samples{},mostCopies{},dropped{};double copies{},selectionMs{},drawMs{},worstGpuMs{};std::uint64_t serial{};} meshWindow;
std::vector<std::uint8_t> meshWanted,meshAsked;
float rootSpread=18,groundRange=6000;
unsigned groundBudget=32;
Density density;DensitySettings densitySettings;bool generateDensity=true;
std::array<std::uint64_t,static_cast<unsigned>(DensityReason::Count)> densityReasons{};
std::uint64_t densityAttempts{},densityAccepted{},densityEdgeFaded{},densityRejected{},densityUnavailable{},densityRetired{},densityReclaimed{},densityRetireLimitHits{},densityTrimScanLimitHits{};
std::uint64_t densityScanned{},densityDeferred{},densityRecalled{},densityRechecked{},densityRetried{};unsigned densityRetrying{};
std::uint64_t densityRays{},densityRayless{};
bool followEditedLand=true;struct EditedLandWindow {std::size_t cells{},blocks{},removed{},reopened{};double worstMs{};};EditedLandWindow editedLand;unsigned bareCellsLogged{};
int sceneCaptureMode=1;SceneTops sceneTops;SceneCapture sceneCapture;CaptureCompare captureCompare;CaptureAnswers captureAnswers;unsigned captureClear{};bool captureErrorLogged{};
int farObjectsMode=1;FarObjects farObjects;bool farObjectsErrorLogged{};
bool contactEnabled=true;Contact::Settings contactSettings;ContactGather contactGather;ContactGpu contactGpu;Contact::Snapshot contactPending;
Marks::Store marksStore;MarksGpu marksGpu;ID3D11Device* marksDevice=nullptr;bool marksFailed=false,marksErrorLogged=false;
std::uint32_t marksNow=0;float fireRegrowSeconds=300;std::uint64_t marksAdded=0;
double marksClock=0;std::uint32_t marksSpace=0;double gameDaysAt=-1,clockAt=0;std::uint64_t marksAgings=0;double marksAgedSeconds=0;
std::vector<Marks::Saved> pendingBurns;bool restorePending=false;
constexpr std::uint32_t kSaveId='NMNG',kBurnRecord='BURN',kBurnVersion=1;
Marks::CutStore cutStore;float cutRegrowSeconds=900;bool cutsErrorLogged=false;
std::uint64_t burnEventFrames=0,cutEventFrames=0;
std::vector<Marks::SavedCut> pendingCuts;bool restoreCutsPending=false;
constexpr std::uint32_t kCutRecord='CUTS',kCutVersion=1;
float bloodAmount=1,bloodSeconds=900;
Marks::BloodStore bloodStore;BloodGpu bloodGpu;ID3D11Device* bloodDevice=nullptr;bool bloodFailed=false,bloodErrorLogged=false;
double washClock=0;std::uint32_t bloodWash=0,bloodDry=0,bloodLifeDrawn=0;
std::vector<Marks::SavedSpatter> pendingBlood;bool restoreBloodPending=false;
constexpr std::uint32_t kBloodRecord='BLOD',kBloodVersion=1;
struct DyingPool {RE::ObjectRefHandle body;float size{1},age{};int next{};std::uint32_t seed{};};
std::vector<DyingPool> dyingPools;
struct BloodCounts {std::uint64_t spatters{},pools{},offGround{},tooFar{};} bloodCounts;
ID3D11Device* contactDevice{};bool contactFailed{},contactErrorLogged{};
int farGroundMode=1;float farGroundBreakup=0.5f,farGroundBump=1,farTufts=1,farTuftsEnd=60000;FarGround farGround;std::optional<GroundMap> farGroundPending;ID3D11Device* farGroundDevice{};bool farGroundFailed{};
std::uint64_t densityWords{},densitySkipped{},densityOutside{},densityMaskRows{},densityMaskCells{};
double densityLastMs{},densityWorstMs{};bool densityCapped{};
DensityTiming densityWorstTiming;
double densityWorstDomainMs{},densityDomainLastMs{},evictLastMs{},evictWorstMs{};
double densityPeakTrimMs{},densityPeakReclaimMs{},densityPeakInsertMs{};
unsigned densityWorstProbes{},densityWorstAccepted{},densityWorstRetired{},densityWorstReclaimed{},densityWorstMaskCells{};
std::uint64_t densityPassedThrough{};
std::uint64_t densityMeshProbes{},densityMeshAccepted{};
std::uint64_t fillProbes{},fillAccepted{};
std::vector<std::string> meshRuleNames;std::vector<float> meshRuleDensity;std::size_t meshRulesWritten{},meshRulesFollowed{};bool listMeshTextures{};
struct PopWindow {unsigned within1000{},within2500{},within5000{},fadingIn{},cappedUpdates{},updates{},probes{},catchUpUpdates{},catchUpStarts{},catchUpProbes{};double probeMs{},rayMs{},recheckMs{},catchUpWorstMs{};float nearest=-1;Vec3 start{};float startTime=-1;
    unsigned captureWaits{};float captureWaitSeconds{},captureWaitLongest{},captureWaitNearest=-1,captureWaitNearestFrom{},captureWaitNearestSeconds{};unsigned afterCapture{};} popWindow;
std::uint64_t groundAttempts{},groundRefined{},groundRejected{},groundUnavailable{};
double groundLastMs{},groundWorstMs{};
bool hooksInstalled=false;bool blastsHooked=false;
bool shadowsOn=true;float shadowStrength=1;bool shadowHooked=false;
bool grassShadows=true;std::uint64_t castFrames=0;std::string castOff;bool castErrorLogged=false;
int drawStage=2;bool inWorld=false;bool decalsHooked=false;
bool enbLoaded=false;
bool compositeFogs=false;
EarlyGrass earlyGrass;ID3D11Device* earlyDevice=nullptr;bool earlyUnfit=false,earlyErrorLogged=false;float earlyNormal[3]{0,0,-1};
std::uint64_t earlyFrames=0,earlyNormals=0,earlyOwn=0;int earlyOwnLogged=-1;
int depthPassTiers=1;
DrawPass drawPass=DrawPass::Full;
struct ColourPass {bool valid{},farPool{},ground{};std::uint32_t frame{};View view{};Constants constants{},farConstants{},groundConstants{};DepthWay way{};D3D11_VIEWPORT viewport{};};
ColourPass colourPass;std::uint64_t colourDrawn=0;
bool colourBeforeEffects=true,effectsHooked=false;std::uint64_t colourBeforeEffectsFrames=0;
std::uint64_t drawnInside=0,drawnAfter=0,insideSkipped=0;
float debugScale=1,ambientStrength=1,skyShading=1;
bool grassUsesGameLight{},useGameFog=true;FogReading fogReading,fogLogged;std::chrono::steady_clock::time_point nextFogLog{};
bool compositeHooked=false;
constexpr std::int32_t kCompositeFresh=120;
int StageNow() {
    if(drawStage==2&&enbLoaded&&decalsHooked&&compositeHooked&&!earlyUnfit&&!REL::Module::IsVR())return 1;
    return drawStage==3?2:drawStage;
}
bool FogDiffers(const FogValues& a,const FogValues& b) {
    if(a.valid!=b.valid)return true;
    if(!a.valid)return false;
    auto off=[](float x,float y){return std::abs(x-y)>0.02f*std::max({std::abs(x),std::abs(y),1.0f});};
    if(off(a.nearDistance,b.nearDistance)||off(a.farDistance,b.farDistance)||off(a.power,b.power)||off(a.clamp,b.clamp)||std::abs(a.fade-b.fade)>0.01f)return true;
    for(unsigned c=0;c<3;++c)if(std::abs(a.nearColor[c]-b.nearColor[c])>0.02f||std::abs(a.farColor[c]-b.farColor[c])>0.02f)return true;
    return false;
}
std::string FogText(const FogValues& f,bool fade=false) {
    if(!f.valid)return "unreadable";
    return fmt::format("near {:.0f}, far {:.0f}, power {:.2f}, clamp {:.2f}{}, colour {:.2f} {:.2f} {:.2f} near to {:.2f} {:.2f} {:.2f} far",
        f.nearDistance,f.farDistance,f.power,f.clamp,fade?fmt::format(", fade {:.3f}",f.fade):std::string{},
        f.nearColor[0],f.nearColor[1],f.nearColor[2],f.farColor[0],f.farColor[1],f.farColor[2]);
}
float windBend=1,windFlutter=0.12f,colourPatches=1,sheen=0.15f;
float windFronts=1,windPale=0.5f,windLean=0.5f;
constexpr float kLargestWindBend=1.6f;
constexpr float kWindReference=110;
bool motionVectors=true;
GrassWind wind;
WindConstants windConstants;
float windStiffness=1;
Wetness wetness;float rainWetness=1,wetDryHours=3,wetnessTest=-1,loggedRain=-1;int loggedWet=-1;
SkyWind skyWind;
float windClock{};
struct WindHistory {WindState state;float clock{};bool valid{};};
WindHistory lastWind;
float windMoodLogged=-1;
bool motionLogged{};
Constants environment;
Constants DrawEnvironment() {
    Constants out=environment;
    if(inWorld&&drawPass==DrawPass::Full&&compositeFogs)out.fogNear[3]=0;
    return out;
}
Vec3 center;
std::uint64_t scene{};
float simulationTime{};
Limits limits;
Limits FarLimitsFor(const Limits& base) {
    Limits result=base;result.tuftHeight=0;
    result.maxRoots=262144;result.maxTiles=768;result.maxBlades=524288;
    result.farEnd=24000;
    result.fourthStart=16000;
    result.nearBlades=std::min(base.nearBlades,8.0f);result.farBlades=std::min(base.farBlades,3.0f);
    result.heightMin=std::min(128.0f,base.heightMin*1.15f);
    result.heightMax=std::min(128.0f,std::max(result.heightMin,base.heightMax*1.2f));
    result.widthMin=std::min(4.0f,base.widthMin*1.8f);
    result.widthMax=std::min(4.0f,std::max(result.widthMin,base.widthMax*1.625f));
    result.minDrawRange=std::min(base.generatedRange*0.8f,result.farEnd-500.0f);
    result.fadeInRange=std::min(base.generatedRange-result.minDrawRange,1600.0f);
    return result;
}
Limits FarLimits() {return FarLimitsFor(limits);}
void BuildMeshFrame() {
    const auto started=std::chrono::steady_clock::now();
    meshFrame.Clear();
    if(!meshPlantsOn||grassSurvey.types.empty())return;
    const auto types=grassSurvey.types.size();
    if(meshWanted.size()!=types)meshWanted.assign(types,0);
    if(meshAsked.size()!=types)meshAsked.assign(types,0);
    meshFrame.rows.resize(types);meshFrame.range=meshPlantRange;meshFrame.stiffness=meshPlantStiffness;
    for(std::uint32_t type=0;type<types;++type) {
        const auto& grass=grassSurvey.types[type];
        auto& row=meshFrame.rows[type];
        row.shape[2]=grass.heightRange;row.shape[3]=grass.colorRange;
        MeshPlantModel model;
        if(meshModels.Fill(type,model)) {
            row.shape[0]=model.height;row.shape[1]=model.reach;row.draw[0]=model.indexCount;row.draw[1]=1;
            meshFrame.types.push_back(type);meshFrame.models.push_back(model);
        } else if(meshWanted[type]&&!meshAsked[type]) {meshModels.Request(type);meshAsked[type]=1;}
    }
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    ++meshWindow.frames;meshWindow.draws+=static_cast<unsigned>(meshFrame.types.size());
    meshWindow.buildMs+=ms;meshWindow.worstBuildMs=std::max(meshWindow.worstBuildMs,ms);
}
void TakeMeshStatistics(const TelemetrySample& sample) {
    if(sample.serial==0||sample.serial==meshWindow.serial)return;
    meshWindow.serial=sample.serial;++meshWindow.samples;
    const unsigned copies=sample.stats.plants[0];
    meshWindow.copies+=copies;meshWindow.mostCopies=std::max(meshWindow.mostCopies,copies);meshWindow.dropped+=sample.stats.plantsDropped;
    meshWindow.selectionMs+=sample.selectionMs;meshWindow.drawMs+=sample.drawMs;
    meshWindow.worstGpuMs=std::max(meshWindow.worstGpuMs,sample.selectionMs+sample.drawMs);
}
FarHandover CurrentFarHandover() {
    if(!generateDensity)return {};
    const auto farLimits=FarLimits();
    const float start=farLimits.minDrawRange,end=farLimits.minDrawRange+farLimits.fadeInRange;
    const float keepStart=farThinning.active?FarKeepProbability(farThinning,start):1.0f,keepEnd=farThinning.active?FarKeepProbability(farThinning,end):1.0f;
    return ComputeFarHandover(limits,farLimits,densitySettings.thinning,densitySettings.spacing,kFarInnerSpacing,keepStart,keepEnd,Selection::kFarWidest);
}
void ApplyLook(const LookValues& v,Limits& l,Constants& c) {
    l.heightMin=v.heightMin;l.heightMax=v.heightMax;l.widthMin=v.widthMin;l.widthMax=v.widthMax;
    l.clumpCoherence=v.coherence;l.edgeVariation=v.sizeVariation;
    c.appearance[0]=v.dryMix;c.appearance[2]=v.rootShade;c.appearance[3]=v.translucency;
    c.surface[0]=v.patches;c.surface[1]=v.sheen;
    c.shape[0]=v.curvature;c.variation[0]=v.curvatureVariation;c.variation[1]=v.colourVariation;
    c.form[0]=v.bendAtTip;c.form[1]=1.0f/v.taper;c.form[2]=v.tipWidth;c.form[3]=v.twist*(3.14159265f/180.0f);
    auto copy=[](LinearColour from,float* to){to[0]=from.r;to[1]=from.g;to[2]=from.b;};
    copy(v.root,c.rootGreen);copy(v.tip,c.tipGreen);copy(v.dryRoot,c.rootDry);copy(v.dryTip,c.tipDry);
    c.head[0]=1-v.headLength;c.head[1]=v.headWidth;c.head[2]=v.stemWidth;c.head[3]=v.seedHeads;
    copy(v.head,c.headGreen);copy(v.dryHead,c.headDry);c.stiffness[0]=v.stiffness*windStiffness;
}
struct Camera {View view;bool valid{};unsigned eyes=1;std::array<View,2> eye{};};
struct EyeDraw {View view;D3D11_VIEWPORT viewport{};};
unsigned eyeCount=1;std::array<EyeDraw,2> eyeDraws;
void ForEye(Constants& constants,unsigned eye) {
    if(eyeCount<2)return;
    const auto& v=eyeDraws[eye].view;
    std::memcpy(constants.view,v.view.data(),64);std::memcpy(constants.projection,v.projection.data(),64);
    if(constants.motion[1]>0.5f) {std::memcpy(constants.viewProjNow,v.viewProjNow.data(),64);std::memcpy(constants.viewProjPrev,v.viewProjPrev.data(),64);}
}
D3D11_VIEWPORT HalfOf(D3D11_VIEWPORT full,unsigned eye) {
    const float half=std::floor(full.Width*0.5f);
    full.TopLeftX+=eye?half:0.0f;full.Width=eye?full.Width-half:half;
    return full;
}
Camera before;
unsigned logFrames{};
unsigned lastFrame=~0u;
unsigned capturedFrame=~0u;
unsigned waitingReasons{};
IniReload iniReload;
std::chrono::steady_clock::time_point nextIniPoll;
const std::filesystem::path iniPath="Data/SKSE/Plugins/NMN_GrassSystem.ini";

std::string ReadText(const std::filesystem::path& path,std::streamoff longest=1<<20) {
    std::ifstream file(path,std::ios::binary);if(!file)return {};
    file.seekg(0,std::ios::end);const std::streamoff size=file.tellg();file.seekg(0);if(size<=0||size>longest)return {};
    std::string text(static_cast<std::size_t>(size),'\0');file.read(text.data(),size);text.resize(static_cast<std::size_t>(file.gcount()));
    return text;
}
std::string FileStamp(const std::filesystem::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data)||data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY||!(data.nFileSizeLow|data.nFileSizeHigh))return "none";
    return fmt::format("{:X}.{:X} {:X}.{:X}",data.nFileSizeHigh,data.nFileSizeLow,data.ftLastWriteTime.dwHighDateTime,data.ftLastWriteTime.dwLowDateTime);
}
const std::filesystem::path rulesFolder="Data/SKSE/Plugins/NMN_GrassSystem",rulesPath=rulesFolder/"GrassRules.ini";
struct SpeciesFile {std::string name,stamp;std::filesystem::path path;bool plant{};};
const std::filesystem::path plantsPath="Data/SKSE/Plugins/NMN_GrassSystem/Plants";
const std::filesystem::path surfaceAtlasPath="Data/SKSE/Plugins/NMN_GrassSystem/NMN_SurfaceAtlas.dds";
struct SettingsFiles {
    std::string main,look,name,rules,atlas;std::optional<std::filesystem::path> path;
    std::filesystem::path rulesFile=rulesPath;Season season{};std::string seasonWhy,preset;bool ofPreset{},ofSeason{};
    std::vector<SpeciesFile> species;
    WorkFolder work;std::filesystem::path atlasPath=surfaceAtlasPath;
    struct Style {std::string file,text,laid;std::filesystem::path path;bool ofSeason{};};
    std::vector<AreaChoice> areas;std::vector<Style> styles;std::vector<std::string> areaProblems;GrassRules merged;
    std::filesystem::path meshFile;std::string meshes;bool meshOfSeason{},meshInstead{};
    std::string Combined() const {
        std::string all=main+"\n; NMN look file\n"+look+"\n; NMN grass rules "+PathText(rulesFile)+"\n"+rules+"\n; NMN season "+std::string(kSeasonNames[static_cast<std::size_t>(season)])+"\n; NMN surface atlas "+atlas+" "+PathText(atlasPath);
        all+="\n; NMN work folder "+PathText(work.folder);
        if(!meshFile.empty())all+="\n; NMN mesh rules "+PathText(meshFile)+"\n"+meshes;
        for(const auto& s:styles)all+="\n; NMN area style "+PathText(s.path)+"\n"+s.text;
        for(const auto& s:species)all+=(s.plant?"\n; NMN plant ":"\n; NMN species look ")+s.name+" "+s.stamp+" "+PathText(s.path);
        return all+"\n";
    }
};
std::string ReadPlantText(const std::filesystem::path& path) {return ReadText(path,(4<<20)-1);}
std::filesystem::path rulesFile=rulesPath;Season rulesSeason{};std::string rulesSeasonWhy="no game loaded yet",rulesPreset;
Season SeasonsOfSkyrimSeason(std::string& source);
Season CurrentRulesSeason(int setting,std::string& why) {
    if(setting==kSeasonAlways) {why="NMN_Season=5";return Season::None;}
    if(setting!=0) {why=fmt::format("NMN_Season={}",setting);return static_cast<Season>(setting);}
    auto* player=RE::PlayerCharacter::GetSingleton();auto* menus=RE::UI::GetSingleton();auto* calendar=RE::Calendar::GetSingleton();
    if(loading||!calendar||!player||!player->GetParentCell()||(menus&&menus->IsMenuOpen(RE::MainMenu::MENU_NAME))) {why=rulesSeasonWhy;return rulesSeason;}
    std::string source;const bool theirs=GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll")!=nullptr;
    const auto season=SeasonsOfSkyrimSeason(source);
    why=theirs?"by Seasons of Skyrim":"by the game's calendar";
    return RulesSeasonFor(0,theirs,season,*seasonSettings,calendar->GetMonth());
}
SettingsFiles ReadFilesFor(std::string main,Season season,std::string why) {
    SettingsFiles files;files.main=std::move(main);files.season=season;files.seasonWhy=std::move(why);
    const Ini chosen(files.main);
    files.work=ReadWorkFolder(chosen.Text("NMN_WorkFolder"));
    const auto& work=files.work;
    files.atlasPath=work.Find(surfaceAtlasPath);files.atlas=FileStamp(files.atlasPath);
    files.preset=chosen.Text("NMN_GrassRules");
    {
        auto rules=ChooseRules(ValidFileName(files.preset)?std::string_view{files.preset}:std::string_view{},files.season,[&](const std::string& name){return ReadText(work.Find(rulesFolder/name));});
        files.rulesFile=work.Find(rulesFolder/rules.file);files.rules=std::move(rules.text);files.ofPreset=rules.preset;files.ofSeason=rules.season;
    }
    files.name=chosen.Text("NMN_GrassLook");
    if(!files.name.empty()) {files.path=LookPath(files.name);if(files.path) {files.path=work.Find(*files.path);files.look=ReadText(*files.path);}}
    files.merged=GrassRules(files.rules);
    {
        auto own=ChooseRules(files.ofPreset?std::string_view{files.preset}:std::string_view{},files.season,[&](const std::string& name){return ReadText(work.Find(rulesFolder/name));},kMeshRules);
        if(!own.text.empty()&&(own.preset||!files.ofPreset||!files.merged.meshSections)) {
            files.meshFile=work.Find(rulesFolder/own.file);files.meshes=std::move(own.text);files.meshOfSeason=own.season;files.meshInstead=files.merged.meshSections;
            files.merged.TakeMeshes(GrassRules(files.meshes),own.file);
        }
    }
    files.areas=ReadAreaChoices(chosen.Text("NMN_AreaStyles"),files.areaProblems);
    for(const auto& choice:files.areas) {
        const auto folder=rulesFolder/kAreasFolder/choice.area;
        auto found=ChooseStyleFile(choice.style,files.season,[&](const std::string& name){return ReadText(work.Find(folder/name));});
        SettingsFiles::Style style{std::string(kAreasFolder)+"\\"+choice.area+"\\"+found.file,std::move(found.text),{},work.Find(folder/found.file),found.season};
        if(!style.text.empty())style.laid=files.merged.Lay(GrassRules(style.text,true),style.file);
        files.styles.push_back(std::move(style));
    }
    for(const auto& look:files.merged.NamedLooks()) {
        if(LowerText(look)==LowerText(files.name))continue;
        const auto name=LookPath(look);const auto path=name?work.Find(*name):std::filesystem::path{};
        auto stamp=name?FileStamp(path):std::string{"none"};
        if(stamp=="none"&&ValidPlantId(look)) {
            const auto plantPath=work.Find(plantsPath/(look+".json"));
            if(auto plant=FileStamp(plantPath);plant!="none") {files.species.push_back({look,std::move(plant),plantPath,true});continue;}
        }
        files.species.push_back({look,std::move(stamp),path,false});
    }
    return files;
}
SettingsMenu::Names FindNames(const WorkFolder& work) {
    SettingsMenu::Names names;
    auto add=[](const std::filesystem::path& folder,std::vector<std::string>& out,auto name,bool folders=false) {
        std::error_code error;
        for(std::filesystem::directory_iterator it(folder,error),end;!error&&it!=end;it.increment(error)) {
            if(std::error_code kind;folders&&!it->is_directory(kind))continue;
            const auto wide=it->path().filename().wstring();
            if(std::any_of(wide.begin(),wide.end(),[](wchar_t c){return c>126;}))continue;
            std::string file(wide.size(),' ');std::transform(wide.begin(),wide.end(),file.begin(),[](wchar_t c){return static_cast<char>(c);});
            auto found=name(file);
            if(ValidFileName(found))out.push_back(std::move(found));
        }
        auto less=[](const std::string& a,const std::string& b){return LowerText(a)<LowerText(b);};
        std::sort(out.begin(),out.end(),less);
        out.erase(std::unique(out.begin(),out.end(),[](const std::string& a,const std::string& b){return LowerText(a)==LowerText(b);}),out.end());
    };
    const auto look=[](const std::string& file){return file.size()>4&&LowerText(file).ends_with(".ini")?file.substr(0,file.size()-4):std::string{};};
    const auto preset=[](const std::string& file){return RulesPresetOf(file);};
    add(rulesFolder/"GrassLooks",names.looks,look);add(rulesFolder,names.presets,preset);
    if(work.On()) {add(work.Own(rulesFolder/"GrassLooks"),names.looks,look);add(work.Own(rulesFolder),names.presets,preset);}
    const auto styles=rulesFolder/kAreasFolder;std::vector<std::string> areas;
    const auto same=[](const std::string& file){return file;};const auto style=[](const std::string& file){return StyleOf(file);};
    add(styles,areas,same,true);if(work.On())add(work.Own(styles),areas,same,true);
    for(auto& name:areas) {
        AreaStyles area{name,{}};
        add(styles/name,area.styles,style);if(work.On())add(work.Own(styles/name),area.styles,style);
        if(!area.styles.empty())names.areas.push_back(std::move(area));
    }
    return names;
}
int SeasonSettingOf(const std::string& main) {return Ini(main).Integer("NMN_Season",0,0,kSeasonAlways);}
SettingsFiles ReadSettingsFiles() {
    auto main=ReadText(iniPath);std::string why;const auto season=CurrentRulesSeason(SeasonSettingOf(main),why);
    return ReadFilesFor(std::move(main),season,std::move(why));
}
class SettingsReader {
public:
    struct Read {SettingsFiles files;std::string combined;std::optional<SettingsMenu::Names> names;};
    void Ask(Season season,std::string why,bool names) {
        std::scoped_lock guard(lock_);
        if(asked_||busy_)return;
        asked_.emplace(Question{season,std::move(why),names});
        if(!worker_.joinable())worker_=std::jthread([this](std::stop_token stop){Run(stop);});
        wake_.notify_one();
    }
    std::optional<Read> Take() {std::scoped_lock guard(lock_);return std::exchange(read_,std::nullopt);}
    void Drop() {std::scoped_lock guard(lock_);asked_.reset();read_.reset();stale_=busy_;}
private:
    void Run(std::stop_token stop) {
        std::unique_lock guard(lock_);
        while(wake_.wait(guard,stop,[this]{return asked_.has_value();})) {
            auto [season,why,names]=std::move(*asked_);asked_.reset();busy_=true;stale_=false;
            guard.unlock();
            Read read;read.files=ReadFilesFor(ReadText(iniPath),season,std::move(why));read.combined=read.files.Combined();
            if(names)read.names=FindNames(read.files.work);
            guard.lock();
            busy_=false;if(!stale_)read_=std::move(read);
        }
    }
    struct Question {Season season;std::string why;bool names;};
    std::mutex lock_;std::condition_variable_any wake_;std::optional<Question> asked_;std::optional<Read> read_;bool busy_{},stale_{};
    std::jthread worker_;
};
SettingsReader settingsReader;
std::string lookSource="the main INI (NMN_GrassLook is not set)";
std::string settingsFingerprint;
bool menuOn=false;std::string menuRules,menuMeshes;int seasonSetting=0;bool pollNow=false;
WorkFolder workFolder;std::string menuWork,menuReloaded;bool reloadNow=false;
std::vector<AreaChoice> areaChoices;std::string areaStylesLogged;
std::string meshRulesFile;
double pollWorstMs=0;
float lookTaper=0.5f;
std::string rulesCanonical;GrassRules rulesInUse;bool rulesFound=false;
struct SpeciesLook {std::string name;LookValues look;bool loaded{};bool plant{};unsigned plantIndex{};};
std::shared_ptr<const PlantSet> plantSet;std::string plantFingerprint;std::uint64_t plantRevision{};
PlantTextures plantTextures;
std::shared_ptr<const SurfaceImage> surfaceImage;std::string surfaceStamp;std::filesystem::path surfaceFile;SurfaceAtlas surfaceAtlas;float surfaceDetail=1;
void LoadSurfaceAtlas(const std::string& stamp,const std::filesystem::path& path) {
    surfaceStamp=stamp;surfaceFile=path;surfaceImage=nullptr;
    if(stamp=="none") {SKSE::log::info("NMN surface atlas: none at {}; grass and plants draw without surface detail",PathText(path));return;}
    std::ifstream file(path,std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    auto image=std::make_shared<SurfaceImage>();std::string why;
    if(bytes.size()>(96u<<20))why="it is over 96 MiB";
    else if(ReadSurfaceAtlas(bytes.data(),bytes.size(),*image,why)) {
        SKSE::log::info("NMN surface atlas: {} x {}, {} mips, {}, from {}; strength {}",image->size,image->size,image->mips,image->FormatName(),PathText(path),surfaceDetail);
        surfaceImage=std::move(image);return;
    }
    SKSE::log::warn("NMN surface atlas {} cannot be used: {}; grass and plants draw without surface detail",PathText(path),why);
}
NMN_Grass_View grassView{};std::mutex grassViewLock;
void ClearGrassView() {std::lock_guard lock(grassViewLock);grassView={};}
std::atomic<bool> tilesWanted{false},eventsAsked{false};bool shareErrorLogged{};
void FillTiles(NMN_Grass_View& v) {
    v.tilesOn=0;v.tiles=nullptr;
    if(!sceneCaptureMode||sceneCapture.Failed())return;
    const auto t=sceneCapture.Shared();if(!t.view)return;
    v.tilesOn=1;v.tiles=t.view;v.tileCenter[0]=t.centerX;v.tileCenter[1]=t.centerY;v.tileGrid=kGrassTileGrid;v.tileSlices=t.slices;
    std::copy(t.grid.begin(),t.grid.end(),v.tileSlice);std::copy(t.cellX.begin(),t.cellX.end(),v.tileCellX);
    std::copy(t.cellY.begin(),t.cellY.end(),v.tileCellY);std::copy(t.generation.begin(),t.generation.end(),v.tileGeneration);
}
std::vector<SpeciesLook> speciesLooks;std::string speciesCanonical,speciesSizes,mainLookName;LookValues mainLookValues;
std::shared_ptr<const MixTable> farMixes;MixPatches farPatches;
std::unordered_map<std::uint64_t,std::uint8_t> farGroundMix;
std::vector<FarLandTexture> landTextureNames;bool landTextureNamesRead{};
std::unordered_map<std::uint64_t,float> farGroundDensity;
std::vector<FarRegion> regionRecords;std::vector<FarAreaRules> farAreaRules;
std::unordered_map<std::uint64_t,std::shared_ptr<const WorldAreas>> farAreaWorlds;std::vector<std::string> areaTitles;
void BuildGroundTable();
void ResetPlacement(bool regenerate,bool spreadChanged,bool rulesChanged);
void ReloadSettings(std::chrono::steady_clock::time_point now);
void ApplyMeshPlantSpacing() {
    meshPlantStep=meshPlantSpacing>0?meshPlantSpacing:AutoMeshPlantSpacing(meshPlantDensest,meshPlantDensity,gameGrassGrid);
    const float ratio=meshPlantStep/gameGrassGrid;
    meshPlantShare=meshPlantDensity*ratio*ratio;
    meshSettings.spacing=meshPlantStep;
    meshSettings.probes=static_cast<unsigned>(std::clamp(256/(ratio*ratio),256.0f,2048.0f));
}
struct PlantRead {std::string name,why;std::filesystem::path path;bool ok{};unsigned index{};};
std::vector<PlantRead> plantReads;
constexpr std::size_t kMostPlantVertices=(128u<<20)/sizeof(PlantVertex);
void ReadPlantSet(std::span<const SpeciesFile> species) {
    std::string print="stiffness "+std::to_string(windStiffness)+"\nwork "+PathText(workFolder.folder)+"\n";
    for(const auto& s:species)if(s.plant)print+=s.name+" "+s.stamp+" "+PathText(s.path)+"\n";
    if(plantSet&&print==plantFingerprint)return;
    plantFingerprint=std::move(print);plantReads.clear();
    const auto started=std::chrono::steady_clock::now();
    for(const auto& s:species)if(s.plant)plantReads.push_back({s.name,{},s.path});
    std::vector<PlantAsset> assets(plantReads.size());std::atomic<std::size_t> next{0};
    auto work=[&] {
        for(std::size_t i;(i=next.fetch_add(1,std::memory_order_relaxed))<plantReads.size();)
            plantReads[i].ok=ReadPlant(ReadPlantText(plantReads[i].path),assets[i],plantReads[i].why);
    };
    const auto threads=std::min<std::size_t>(plantReads.size(),std::clamp(std::thread::hardware_concurrency()/2,1u,8u));
    {
        std::vector<std::jthread> helpers;
        for(std::size_t t=1;t<threads;++t)helpers.emplace_back(work);
        work();
    }
    std::vector<PlantAsset> plants;std::size_t vertices=0;
    for(std::size_t i=0;i<assets.size();++i) {
        auto& read=plantReads[i];if(!read.ok)continue;
        std::size_t own=0;for(const auto& variant:assets[i].variants)for(const auto& level:variant)own+=level.size();
        if(vertices+own>kMostPlantVertices) {read.ok=false;read.why="the plants named before it fill the 128 MiB a rules file's plants may take together";continue;}
        if(assets[i].id!=read.name)SKSE::log::warn("NMN plant file {}.json holds id '{}'; the rules' name '{}' is used",read.name,assets[i].id,read.name);
        vertices+=own;read.index=static_cast<unsigned>(plants.size());plants.push_back(std::move(assets[i]));
    }
    const auto fromWork=std::count_if(plantReads.begin(),plantReads.end(),[](const PlantRead& r){return r.path.is_absolute();});
    if(!plantReads.empty())SKSE::log::info("NMN plants: {} of {} files read in {:.0f} ms by {} threads, {:.1f} MiB of geometry{}",plants.size(),plantReads.size(),
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count(),threads,vertices*sizeof(PlantVertex)/1048576.0,
        fromWork?fmt::format("; {} from the work folder",fromWork):std::string{});
    plantSet=std::make_shared<const PlantSet>(BuildPlantSet(std::move(plants),++plantRevision,windStiffness));
}
void ApplyWorkFolder(const WorkFolder& work) {
    static bool logged=false;
    const bool changed=!logged||work.text!=workFolder.text||work.folder!=workFolder.folder||work.problem!=workFolder.problem||work.note!=workFolder.note;
    workFolder=work;logged=true;
    if(!work.problem.empty())menuWork=fmt::format("Work folder not used: {} ({}).",work.problem,work.text);
    else if(work.On())menuWork=fmt::format("Work folder: {}",PathText(work.folder));
    else menuWork="Work folder: not set.";
    if(!changed)return;
    if(!work.problem.empty())SKSE::log::warn("NMN work folder: NMN_WorkFolder={} is not used: {}; every file is read through Data",work.text,work.problem);
    else if(work.On()) {
        SKSE::log::info("NMN work folder: {} (NMN_WorkFolder): the rules, looks, plants and surface atlas are read from there when it has them, past the mod manager, so new ones show without a restart; the plants' textures there are read by the plugin itself",PathText(work.folder));
        if(!work.note.empty())SKSE::log::warn("NMN work folder: {}",work.note);
    }
    else SKSE::log::info("NMN work folder: none (NMN_WorkFolder): every file is read through Data; under MO2 one added while the game runs is seen only after a restart");
}
void ReadSettings(const SettingsFiles& files) {
    ApplyWorkFolder(files.work);
    const Ini mainSettings(files.main);Ini settings=mainSettings;
    lookSource="the main INI (NMN_GrassLook is not set)";
    if(!files.name.empty()) {
        if(!files.path)SKSE::log::warn("NMN look '{}' is not a file name (letters, digits, spaces, '-' and '_' only); the main INI's look is used",files.name);
        else if(files.look.empty())SKSE::log::warn("NMN look '{}' was not found or is empty at {}; the main INI's look is used",files.name,PathText(*files.path));
        else if(const Ini look(files.look,"[nmn_grasslook]");!look.HasSection())SKSE::log::warn("NMN look '{}' has no [NMN_GrassLook] section; the main INI's look is used",files.name);
        else lookSource=fmt::format("'{}' ({}, {} keys; the main INI's for the rest)",files.name,PathText(*files.path),settings.Overlay(look,kLookKeys));
    }
    settingsFingerprint=settings.Fingerprint(kLightKeys);
    {
        const auto season=files.season==Season::None?std::string{"no season"}:std::string{kSeasonNames[static_cast<std::size_t>(files.season)]};
        const auto file=files.rulesFile.filename().string();
        const bool own=files.ofSeason,lost=!files.preset.empty()&&!files.ofPreset,named=ValidFileName(files.preset);
        const auto seasons=RulesFileName(files.ofPreset?std::string_view{files.preset}:std::string_view{},files.season);
        if(files.rulesFile!=rulesFile||files.season!=rulesSeason||files.preset!=rulesPreset||menuRules.empty()) {
            SKSE::log::info("NMN grass rules: {} in use{}: {} ({}){}",file,files.ofPreset?fmt::format(", the preset '{}' (NMN_GrassRules)",files.preset):std::string{},season,files.seasonWhy,
                files.season!=Season::None&&!own?fmt::format("; there is no {} (or it is empty, or over 1 MiB)",seasons):std::string{});
            if(lost)SKSE::log::warn("NMN grass rules: NMN_GrassRules={}: {}; {} is used",files.preset,named?fmt::format("there is no {} in {} (or it is empty, or over 1 MiB)",RulesFileName(files.preset,Season::None),rulesFolder.string()):
                std::string{"not a preset's name (letters, digits, spaces, '-' and '_' only; GrassOfSkyrim for GrassOfSkyrim_GrassRules.ini)"},file);
        }
        menuRules=files.season==Season::None?fmt::format("In use: {}.",file):
            fmt::format("In use: {}. It is {} {}{}.",file,season,files.seasonWhy.starts_with("NMN_Season")?"by this setting":files.seasonWhy,own?"":fmt::format("; add a {} beside it for rules of its own",seasons));
        if(lost)menuRules=fmt::format("{} was not found. {}",named?RulesFileName(files.preset,Season::None):files.preset,menuRules);
        rulesFile=files.rulesFile;rulesSeason=files.season;rulesSeasonWhy=files.seasonWhy;rulesPreset=files.preset;
    }
    {
        const auto file=files.meshFile.filename().string(),rules=files.rulesFile.filename().string(),preset=files.ofPreset?files.preset:std::string{};
        auto told=!files.meshFile.empty()?fmt::format("{} in use{}{}",PathText(files.meshFile),files.meshOfSeason?", the season's own":"",
                files.meshInstead?fmt::format("; the mesh sections still in {} are not read",rules):std::string{}):
            fmt::format("there is no {} beside {}, so {}",RulesFileName(preset,Season::None,kMeshRules),rules,
                files.merged.meshSections?"its own mesh sections are used":"no texture is named for meshes and the settings are the defaults");
        if(told!=menuMeshes) {SKSE::log::info("NMN mesh rules: {}",told);menuMeshes=std::move(told);}
        meshRulesFile=file;
    }
    {
        std::string all;for(const auto& s:files.styles)all+=PathText(s.path)+"|"+s.laid+"\n";
        for(const auto& problem:files.areaProblems)all+=problem+"\n";
        if(all!=areaStylesLogged) {
            if(all.empty())SKSE::log::info("NMN area styles: none chosen; every area grows as the rules file has it");
            for(const auto& problem:files.areaProblems)SKSE::log::warn("NMN area styles: NMN_AreaStyles: {}",problem);
            for(std::size_t i=0;i<files.styles.size();++i) {
                const auto& s=files.styles[i];const auto& c=files.areas[i];
                if(s.text.empty())SKSE::log::warn("NMN area styles: {}: '{}' was not found (or is empty, or over 1 MiB) at {}; the area grows as the rules file has it{}",c.area,c.style,PathText(s.path),
                    files.work.On()?"":" (under MO2 a file added while the game runs is seen only after a restart, unless NMN_WorkFolder names the mod's folder)");
                else SKSE::log::info("NMN area styles: {}: '{}', {}{}: {}",c.area,c.style,PathText(s.path),s.ofSeason?", the season's own":"",s.laid);
            }
            areaStylesLogged=std::move(all);
        }
        areaChoices=files.areas;
    }
    rulesInUse=files.merged;rulesFound=!files.rules.empty();
    rulesCanonical=rulesInUse.Canonical();
    settingsFingerprint+="\n[rules]\n"+rulesCanonical;
    auto boolean=[&](const char* key,bool fallback){return settings.Boolean(key,fallback);};
    auto number=[&](const char* key,int fallback,int lo,int hi){return settings.Integer(key,fallback,lo,hi);};
    auto scalar=[&](const char* key,float fallback,float lo,float hi){return settings.Scalar(key,fallback,lo,hi);};
    enabled=boolean("NMN_Enabled",true);debugLod=boolean("NMN_DebugLOD",false);diagnostic=boolean("NMN_DiagnosticPlane",false);
    useSkyLighting=boolean("NMN_UseSkyLighting",true);useSkyFog=boolean("NMN_UseSkyFog",true);
    grassUsesGameLight=boolean("NMN_GrassGameLight",false);useGameFog=boolean("NMN_GameFog",true);fogLogged={};nextFogLog={};
    terrainSpread=boolean("NMN_TerrainSpread",true);
    meshPlantSurvey=boolean("NMN_MeshPlantSurvey",false);
    treeSurveyOn=boolean("NMN_TreeSurvey",false);
    treeCardsOn=boolean("NMN_TreeCards",false);
    seasonSetting=number("NMN_Season",0,0,kSeasonAlways);
    treeCardMinHeight=scalar("NMN_TreeCardMinHeight",512,0,100000);
    treeCardReuse=!boolean("NMN_TreeCardRebake",false);
    hideGameTreeLod=boolean("NMN_HideGameTreeLOD",true);
    hideNearTrees=boolean("NMN_HideNearTrees",false);
    treeCardSeasons=boolean("NMN_TreeCardSeasons",true);
    grassSeasons=boolean("NMN_GrassSeasons",true);
    treeLight.brightness=scalar("NMN_TreeCardBrightness",1,0,10);
    treeLight.debug=boolean("NMN_TreeCardDebug",false);
    treeLight.soft=boolean("NMN_TreeCardSoftEdges",true);
    treeLight.minWidth=scalar("NMN_TreeCardMinWidth",1.5f,0,32);
    treeCardFade=scalar("NMN_TreeCardFade",1,0,60);
    treeLight.crown=scalar("NMN_TreeCardCrownNormal",0.6f,0,1);
    treeLight.translucency=scalar("NMN_TreeCardTranslucency",0.6f,0,10);
    treeLight.selfShadow=scalar("NMN_TreeCardSelfShadow",0.7f,0,1);
    treeLight.parallax=boolean("NMN_TreeCardParallax",true);
    treeLight.pixelDepth=boolean("NMN_TreeCardPixelDepth",true);
    treeCardShadows=boolean("NMN_TreeCardShadows",true);
    treeCardHalfNormals=boolean("NMN_TreeCardHalfNormals",true);
    treeCrownsOn=boolean("NMN_TreeCrowns",true);
    treeCrownRing=scalar("NMN_TreeCrownRing",12288,0,1000000);
    treeCrownBlend=scalar("NMN_TreeCrownBlend",2048,0,100000);
    treeCrownTexture=static_cast<unsigned>(number("NMN_TreeCrownTexture",512,4,16384));
    treeCrownLeafPixels=scalar("NMN_TreeCrownLeafPixels",6,0,1000);
    treeCrownLeastLeaves=scalar("NMN_TreeCrownLeastLeaves",0.1f,0.001f,1);
    treeCrownTrunkPixels=scalar("NMN_TreeCrownTrunkPixels",1,0,100);
    treeWind.lean=scalar("NMN_TreeCardSway",0.05f,0,1);
    treeWind.rock=scalar("NMN_TreeCardSwayRock",0.5f,0,5);
    treeWind.frequency=scalar("NMN_TreeCardSwayFrequency",0.25f,0,5);
    treeWind.calm=scalar("NMN_TreeCardSwayCalm",0.01f,0,1);
    lightLogged=false;
    treeCardCell=number("NMN_TreeCardCell",512,32,1024);
    treeCardCellMin=number("NMN_TreeCardCellMin",128,32,1024);
    treeCardTexelUnits=scalar("NMN_TreeCardTexelUnits",8,0,10000);
    treeCardViews=number("NMN_TreeCardViews",16,4,64);
    treeCardViewsAbove=number("NMN_TreeCardViewsAbove",8,0,64);
    treeCardAboveAngle=scalar("NMN_TreeCardAboveAngle",30,1,89);
    for(auto [cell,name]:{std::pair{&treeCardCell,"NMN_TreeCardCell"},std::pair{&treeCardCellMin,"NMN_TreeCardCellMin"}})
        if(const int power=static_cast<int>(std::bit_floor(static_cast<unsigned>(*cell)));power!=*cell) {
            SKSE::log::warn("{}={} is not a power of two; {} is used",name,*cell,power);*cell=power;
        }
    if(treeCardCellMin>treeCardCell) {
        SKSE::log::warn("NMN_TreeCardCellMin={} is larger than NMN_TreeCardCell={}; {} is used for both",treeCardCellMin,treeCardCell,treeCardCell);treeCardCellMin=treeCardCell;
    }
    meshPlantsOn=boolean("NMN_MeshPlants",false);
    meshPlantSpacing=scalar("NMN_MeshPlantSpacing",0,0,512);
    meshPlantRange=scalar("NMN_MeshPlantRange",2500,500,8000);
    meshPlantDensity=scalar("NMN_MeshPlantDensity",1,0,10);
    meshPlantStiffness=scalar("NMN_MeshPlantStiffness",2,0.05f,50);
    if(auto* grid=RE::GetINISetting("iMinGrassSize:Grass"))gameGrassGrid=static_cast<float>(std::max(1,grid->GetInteger()));
    meshSettings.range=meshPlantRange;meshSettings.milliseconds=1;
    ApplyMeshPlantSpacing();
    meshSettings.maxGenerated=131072;meshSettings.fillMilliseconds=3;meshSettings.catchUpMilliseconds=0;meshSettings.spread=0;
    meshSettings.thinning={};meshSettings.speciesLimit=static_cast<unsigned>(std::max<std::size_t>(grassSurvey.types.size(),1));
    limits.nearEnd=static_cast<float>(number("NMN_NearEndUnits",2500,500,8000));
    limits.middleEnd=static_cast<float>(number("NMN_MiddleEndUnits",6500,static_cast<int>(limits.nearEnd)+500,16000));
    limits.farEnd=static_cast<float>(number("NMN_FarEndUnits",16000,static_cast<int>(limits.middleEnd)+500,48000));
    limits.fourthStart=limits.farEnd;
    limits.maxTiles=number("NMN_MaxTiles",512,16,4096);limits.maxRoots=number("NMN_MaxRoots",393216,1024,1048576);
    limits.maxBlades=number("NMN_MaxBlades",1048576,1024,1048576);
    debugScale=static_cast<float>(number("NMN_DebugScale",1,1,4));
    limits.nearBlades=static_cast<float>(number("NMN_NearBladesPerClump",16,1,32));limits.farBlades=static_cast<float>(number("NMN_FarBladesPerClump",4,1,static_cast<int>(limits.nearBlades)));
    environment.appearance[1]=scalar("NMN_Brightness",1,0,4);
    environment.rounding[2]=scalar("NMN_Saturation",1,0,4);environment.rounding[3]=scalar("NMN_TextureSaturation",1,0,4);
    ambientStrength=scalar("NMN_AmbientStrength",1,0,2);
    environment.lodDistances[3]=scalar("NMN_LODTransitionFraction",0.2f,0.01f,0.45f);
    windBend=scalar("NMN_WindBend",1,0,20);
    windConstants.least=scalar("NMN_WindLeast",0.15f,0,1);
    windStiffness=scalar("NMN_WindStiffness",1,0.05f,20);
    windFlutter=scalar("NMN_WindFlutter",0.12f,0,0.5f);
    windFronts=scalar("NMN_WindGustFronts",1,0,2);
    windConstants.burstAmplitude=scalar("NMN_WindBursts",1,0,10);
    windConstants.burstRate=scalar("NMN_WindBurstRate",0.6f,0,1);
    windConstants.burstSpeed=scalar("NMN_WindBurstSpeed",400,0,10000);
    windConstants.moods=scalar("NMN_WindMoods",1,0,5);
    windConstants.wander=scalar("NMN_WindWander",10,0,45);
    windConstants.honami=scalar("NMN_WindHonami",1,0,10);
    windConstants.honamiSpacing=scalar("NMN_WindHonamiSpacing",320,20,5000);
    windConstants.storm=scalar("NMN_WindStorm",1,0,5);
    windConstants.buffet=scalar("NMN_WindBuffeting",1,0,10);
    windPale=scalar("NMN_WindPale",0.5f,0,1);
    windLean=scalar("NMN_WindLean",0.5f,0,1);
    motionVectors=boolean("NMN_MotionVectors",true);
    farGrass=boolean("NMN_FarGrass",true);
    sceneCaptureMode=number("NMN_SceneCapture",1,0,2);
    followEditedLand=boolean("NMN_FollowEditedLand",true);
    farObjectsMode=number("NMN_FarObjects",1,0,2);
    farGroundMode=number("NMN_FarGround",1,0,2);
    farGroundBreakup=scalar("NMN_FarGroundBreakup",0.5f,0,1);
    farGroundBump=scalar("NMN_FarGroundBump",1,0,10);
    farTufts=scalar("NMN_FarTufts",1,0,4);farTuftsEnd=scalar("NMN_FarTuftsEnd",60000,FarGround::kTuftStart,200000);
    contactEnabled=boolean("NMN_Contact",true);
    contactSettings.recovery=scalar("NMN_ContactRecovery",150,10,2000);
    contactSettings.trailSeconds=scalar("NMN_ContactTrailSeconds",20,1,600);
    contactSettings.trailHeight=scalar("NMN_ContactTrailHeight",0.5f,0,1);
    contactSettings.splay=scalar("NMN_ContactSplay",16,0,48);
    contactSettings.SetWidth(scalar("NMN_ContactWidth",1,0.25f,4));
    contactSettings.push=scalar("NMN_ContactPush",1,0,10);
    contactSettings.pushReach=scalar("NMN_ContactPushReach",24,0,240);
    contactSettings.pushWobble=scalar("NMN_ContactPushWobble",1,0,10);
    contactSettings.pushSpread=scalar("NMN_ContactPushSpread",0.5f,0,5);
    contactSettings.mess=scalar("NMN_ContactMess",1,0,3);
    contactSettings.plantEase=scalar("NMN_ContactPlantEase",1,0,10);
    contactSettings.landings=scalar("NMN_ContactLandings",1,0,10);
    contactSettings.bluntSwings=scalar("NMN_BluntSwings",1,0,10);
    contactSettings.blasts=boolean("NMN_Blasts",true);
    contactSettings.blastStrength=scalar("NMN_BlastStrength",1,0,2);
    contactSettings.blastTrails=boolean("NMN_BlastTrails",true);
    contactSettings.shoutTrailHeight=scalar("NMN_ShoutTrailHeight",0.1f,0,1);
    contactSettings.fire=boolean("NMN_Fire",true);
    fireRegrowSeconds=scalar("NMN_FireRegrowSeconds",300,30,3600);
    contactSettings.cutting=boolean("NMN_Cutting",true);
    cutRegrowSeconds=scalar("NMN_CutRegrowSeconds",900,60,7200);
    contactSettings.cutDepth=scalar("NMN_CutDepth",32,0,96);
    bloodAmount=scalar("NMN_BloodAmount",1,0,10);bloodSeconds=scalar("NMN_BloodSeconds",900,10,86400);
    shadowsOn=boolean("NMN_Shadows",true);shadowStrength=scalar("NMN_ShadowStrength",1,0,1);
    drawStage=static_cast<int>(scalar("NMN_DrawStage",2,0,3)+0.5f);
    depthPassTiers=number("NMN_DepthPassTiers",1,1,3);
    colourBeforeEffects=scalar("NMN_ColourBeforeEffects",1,0,1)>=0.5f;
    grassShadows=boolean("NMN_GrassShadows",true);
    surfaceDetail=scalar("NMN_SurfaceDetail",1,0,2);
    environment.detail[0]=surfaceDetail;environment.detail[1]=limits.middleEnd;
    if(files.atlas!=surfaceStamp||files.atlasPath!=surfaceFile)LoadSurfaceAtlas(files.atlas,files.atlasPath);
    skyShading=scalar("NMN_SkyShading",1,0,2);
    environment.canopy[0]=scalar("NMN_CanopyShade",0.5f,0,1);environment.canopy[3]=limits.middleEnd;
    environment.gloss[0]=scalar("NMN_GrassSpecular",1,0,10);
    environment.gloss[1]=scalar("NMN_GrassRoughness",0.45f,0.02f,1);environment.gloss[3]=scalar("NMN_WetRoughness",0.15f,0.02f,1);
    rainWetness=scalar("NMN_RainWetness",1,0,1);wetDryHours=scalar("NMN_WetDryHours",3,0.01f,240);wetnessTest=scalar("NMN_WetnessTest",-1,-1,1);
    environment.rounding[0]=scalar("NMN_BladeRound",1,0,10);
    environment.rounding[1]=contactEnabled?contactSettings.mess:0.0f;
    groundRange=scalar("NMN_GroundProbeRangeUnits",8000,500,8000);
    groundBudget=number("NMN_GroundProbesPerFrame",64,1,128);
    generateDensity=boolean("NMN_GenerateDensity",true);
    limits.clumpCulling=boolean("NMN_ClumpFrustum",true);
    const auto mainLook=ReadLook(settings);mainLookValues=mainLook;
    ApplyLook(mainLook,limits,environment);
    lookTaper=mainLook.taper;colourPatches=mainLook.patches;sheen=mainLook.sheen;rootSpread=mainLook.rootSpread;
    mainLookName=files.name;speciesLooks.clear();speciesCanonical.clear();speciesSizes.clear();
    const std::span named(files.species.data(),std::min<std::size_t>(files.species.size(),kMaxSpecies-1));
    if(named.size()<files.species.size()) {
        std::string left;for(std::size_t i=named.size();i<files.species.size()&&i<named.size()+8;++i)left+=(left.empty()?"'":", '")+files.species[i].name+"'";
        SKSE::log::warn("NMN species: {} names {} looks and plants; a rules file may name {}, so the last {} grow as the main look: {}{}",files.rulesFile.filename().string(),files.species.size(),named.size(),
            files.species.size()-named.size(),left,files.species.size()>named.size()+8?", ...":"");
    }
    ReadPlantSet(named);std::size_t plantAt=0;
    const std::string newFile=files.work.On()?std::string{}:std::string{" (under MO2 a file added while the game runs is seen only after a restart, unless NMN_WorkFolder names the mod's folder)"};
    for(const auto& [name,stamp,file,isPlant]:named) {
        SpeciesLook species{name,mainLook,false};
        const auto path=LookPath(name);
        const auto text=!isPlant&&path?ReadText(file):std::string{};
        if(isPlant) {
            const auto& read=plantReads[plantAt++];
            if(read.ok) {species.plant=species.loaded=true;species.plantIndex=read.index;}
            else SKSE::log::warn("NMN plant '{}' ({}) cannot be used: {}; it grows as the main look",name,PathText(file),read.why);
        }
        else if(!path)SKSE::log::warn("NMN species '{}' is not a look name (letters, digits, spaces, '-' and '_' only); it grows as the main look",name);
        else if(text.empty())SKSE::log::warn("NMN species '{}' was not found or is empty at {}; it grows as the main look{}",name,PathText(file),newFile);
        else if(const Ini look(text,"[nmn_grasslook]");!look.HasSection())SKSE::log::warn("NMN species '{}' has no [NMN_GrassLook] section; it grows as the main look",name);
        else {
            Ini merged=mainSettings;merged.Overlay(look,kLookKeys);
            species.look=ReadLook(merged);species.loaded=true;
            for(const auto& clamped:merged.Clamped())SKSE::log::warn("NMN species '{}' setting out of range: {}",name,clamped);
        }
        speciesCanonical+=LowerText(name)+(species.loaded?species.plant?" plant\n":" 1\n":" 0\n");
        speciesSizes+=LowerText(name)+" "+std::to_string(species.look.sizeVariation)+" "+std::to_string(species.look.tuftHeight)+" "+std::to_string(species.look.tuftUnits)+"\n";
        speciesLooks.push_back(std::move(species));
    }
    {
        std::vector<std::string> textures;for(const auto& p:plantSet->plants)textures.push_back(p.texture);
        plantTextures.Want(plantSet->revision,textures,files.work.folder);
    }
    densitySettings.sizeVariation.fill(-1);
    densitySettings.tufts.fill({mainLook.tuftHeight,mainLook.tuftUnits});limits.tuftHeight=mainLook.tuftHeight;
    for(std::size_t i=0;i<speciesLooks.size();++i) {
        const auto& s=speciesLooks[i];densitySettings.tufts[i+1]=s.plant?TuftShape{}:TuftShape{s.look.tuftHeight,s.look.tuftUnits};
        limits.tuftHeight=std::max(limits.tuftHeight,densitySettings.tufts[i+1].height);
    }
    for(std::size_t i=0;i<speciesLooks.size();++i)if(speciesLooks[i].loaded)densitySettings.sizeVariation[i+1]=speciesLooks[i].look.sizeVariation;
    settingsFingerprint+="\n[species]\n"+speciesCanonical+speciesSizes;
    densitySettings.spacing=scalar("NMN_DensitySpacingUnits",16,16,256);
    densitySettings.edgeWidth=scalar("NMN_MaskEdgeFalloffUnits",192,0,512);
    densitySettings.edgeMinScale=scalar("NMN_MaskEdgeMinScale",0.3f,0.1f,1);
    densitySettings.range=scalar("NMN_DensityRangeUnits",8000,500,limits.farEnd);limits.generatedRange=densitySettings.range;
    densitySettings.probes=number("NMN_DensityProbesPerFrame",512,1,2048);
    densitySettings.milliseconds=scalar("NMN_DensityBudgetMs",2,0.1f,4);
    densitySettings.fillMilliseconds=scalar("NMN_DensityFillBudgetMs",6,0,12);
    densitySettings.catchUpMilliseconds=scalar("NMN_DensityCatchUpBudgetMs",6,0,12);
    densitySettings.spread=terrainSpread?rootSpread:0;
    densitySettings.maxGenerated=number("NMN_MaxGeneratedRoots",327680,1024,limits.maxRoots);
    densitySettings.thinning.full=scalar("NMN_NearFullDensityUnits",2500,0,8000);
    for(const auto& clamped:settings.Clamped())SKSE::log::warn("NMN setting out of range: {}",clamped);
}
std::string TuftText(const LookValues& v) {
    return v.tuftHeight>0?fmt::format("tufts up to {:.0f}% taller or shorter, about {:.0f} units wide",v.tuftHeight*100,v.tuftUnits):std::string{"no tufts (NMN_TuftHeight=0)"};
}
void LogLook(const char* event) {
    auto c=[](const float* v){return FormatColour({v[0],v[1],v[2]});};
    SKSE::log::info("NMN look {}: {}; blades {} to {} tall, {} to {} wide; curvature {} (variation {}), bend at the tip {}, taper {}, tip width {}, twist {:.0f} deg; clumps: coherence {}, size variation {}, spread {} units; {}",
        event,lookSource,limits.heightMin,limits.heightMax,limits.widthMin,limits.widthMax,environment.shape[0],environment.variation[0],environment.form[0],lookTaper,environment.form[2],environment.form[3]*57.2957795f,limits.clumpCoherence,limits.edgeVariation,rootSpread,TuftText(mainLookValues));
    SKSE::log::info("NMN look colours: root {}, tip {}, dry root {}, dry tip {} (sRGB); dry mix {}, patches {}, colour variation {}, root shade {}, sheen {}, translucency {}",
        c(environment.rootGreen),c(environment.tipGreen),c(environment.rootDry),c(environment.tipDry),environment.appearance[0],colourPatches,environment.variation[1],environment.appearance[2],sheen,environment.appearance[3]);
    auto heads=[&](const LookValues& v) {
        return fmt::format("stiffness {}; {}",v.stiffness,v.seedHeads>0?fmt::format("seed heads on {:.0f}% of blades, {:.0f}% of their length, {}x wide on a {}x stem, colours {} and {} dry",
            v.seedHeads*100,v.headLength*100,v.headWidth,v.stemWidth,FormatColour(v.head),FormatColour(v.dryHead)):std::string{"no seed heads"});
    };
    SKSE::log::info("NMN look shape: {}",heads(mainLookValues));
    for(std::size_t i=0;i<speciesLooks.size();++i) {
        const auto& s=speciesLooks[i];const auto& v=s.look;
        if(s.plant&&plantSet&&s.plantIndex<plantSet->plants.size()) {
            const auto& p=plantSet->plants[s.plantIndex];
            SKSE::log::info("NMN species {}: plant '{}' ({}, {}){}: {}/{}/{} triangles at LOD 0/1/2, {} variant(s), {:.0f} units tall and {:.0f} across, scale {} to {}; stiffness {}, sway {} and flutter {} units at {} Hz, folds to {:.0f} deg",
                i+1,s.name,p.name,p.license.empty()?"no licence given":p.license,p.author.empty()?std::string{}:" by "+p.author,plantSet->Triangles(s.plantIndex,0),plantSet->Triangles(s.plantIndex,1),plantSet->Triangles(s.plantIndex,2),plantSet->Variants(s.plantIndex),p.height,p.radius*2,
                p.scaleMin,p.scaleMax,p.stiffness,p.branchAmplitude,p.flutterAmplitude,p.flutterFrequency,p.foldLimitDegrees);
            continue;
        }
        SKSE::log::info("NMN species {}: '{}'{}; blades {} to {} tall, {} to {} wide; curvature {}, bend at the tip {}, taper {}, twist {:.0f} deg; colours root {}, tip {}, dry root {}, dry tip {}; dry mix {}",
            i+1,s.name,s.loaded?"":" (not loaded: grows as the main look)",v.heightMin,v.heightMax,v.widthMin,v.widthMax,v.curvature,v.bendAtTip,v.taper,v.twist,
            FormatColour(v.root),FormatColour(v.tip),FormatColour(v.dryRoot),FormatColour(v.dryTip),v.dryMix);
        SKSE::log::info("NMN species {} shape: {}; {}",i+1,heads(v),TuftText(v));
    }
}
std::string PluginVersionText() {const auto v=SKSE::PluginDeclaration::GetSingleton()->GetVersion();return fmt::format("{}.{}.{}",v.major(),v.minor(),v.patch());}
std::string BlastTrailsText() {
    if(!contactSettings.blastTrails)return "it springs back with no trail (NMN_BlastTrails=0)";
    if(contactSettings.trailHeight>=0.999f)return "it springs back: NMN_BlastTrails=1 but trails are off (NMN_ContactTrailHeight=1)";
    return fmt::format("what it lays down stays down as a trail, by its strength (NMN_BlastTrails): to {:.0f}% of its height for most of {:.0f} s",contactSettings.trailHeight*100,contactSettings.trailSeconds);
}
std::string ShoutText() {
    return fmt::format("; shouts press flatter (their strength the share of the height pressed down){}",contactSettings.blastTrails?
        fmt::format(" and their trail keeps {:.0f}% of the height at full strength (NMN_ShoutTrailHeight)",contactSettings.shoutTrailHeight*100):std::string{});
}
void LogSettings(const char* event) {
    if(!enabled)SKSE::log::info("NMN grass: off (NMN_Enabled=0): none is grown or drawn{}",treeCardsOn?"; the distant trees are (NMN_TreeCards=1)":"");
    SKSE::log::info("NMN settings {}: spacing {}, range {}, generated cap {}, blade cap {}, blades/clump {} to {}, width {} to {}; grass at the painted share of grass textures; automatic INI reload polls saved content every 0.5 s",event,densitySettings.spacing,densitySettings.range,densitySettings.maxGenerated,limits.maxBlades,limits.nearBlades,limits.farBlades,limits.widthMin,limits.widthMax);
    SKSE::log::info("NMN effective LOD distances: near {}, middle {}, far {}; supported blades/clump 1..32; spacing 16..256 (lower is denser); generated terrain range {}",limits.nearEnd,limits.middleEnd,limits.farEnd,densitySettings.range);
    SKSE::log::info("NMN clump frustum culling: {}; conservative production bend/wind/spread/card bounds",limits.clumpCulling);
    LogLook(event);
    SKSE::log::info("NMN mask-edge falloff: width {} units, minimum scale {}, stable clump-size variation {}",densitySettings.edgeWidth,densitySettings.edgeMinScale,limits.edgeVariation);
    SKSE::log::info("NMN ground probes: height and slope from the drawn landscape; collision ray {}",sceneCaptureMode==1?"only where the scene capture cannot answer (its cell not captured or settled yet, or a surface over 128 units up), and at every 32nd spot it calls clear, to check it":sceneCaptureMode==2?"at every spot, compared with the scene capture (NMN_SceneCapture=2)":"at every spot (NMN_SceneCapture=0)");
    SKSE::log::info("NMN scene capture: {}",sceneCaptureMode?fmt::format("the loaded cells' solid meshes drawn from above into 512 x 512 height tiles (8 units a texel), one cell at a time, read back {}",sceneCaptureMode==1?"to answer the probes once two captures of a cell agree":"and compared with every probe's ray"):std::string{"off (NMN_SceneCapture=0)"});
    SKSE::log::info("NMN edited ground: {}",!sceneCaptureMode?"not followed (it needs NMN_SceneCapture)":followEditedLand?"a cell whose landscape another mod redraws (SkyBuild) grows its grass on the ground drawn there, and again where that changes (NMN_FollowEditedLand=1)":"not followed (NMN_FollowEditedLand=0)");
    if(sceneCaptureMode)SKSE::log::info("NMN shared tiles: handed to a reader of the grass view v3 (NMN_Particles) once one asks: the settled tiles of the 5 x 5 cells round the player, trees and flora left out, 25 slices (25 MiB)");
    SKSE::log::info("NMN contact: {}",contactEnabled?fmt::format("the living, corpses and dropped items press the near grass within {:.0f} units of the player through a field of {:.0f}-unit cells (NMN_DynamicGrass's); pressed grass folds at its root and stands back up at {:.0f} units a second, swaying; trampled grass stands back up to {:.0f}% of its height for most of {:.0f} s (up to four times as long after {:.0f} s held down); splay {:.0f} units at the tip; footprints {:.2f} x a shape's radius, {:.0f} to {:.0f} units",
        Contact::LayoutFor(contactSettings.range,contactSettings.cellSize).Reach(),contactSettings.cellSize,contactSettings.recovery,contactSettings.trailHeight*100,contactSettings.trailSeconds,contactSettings.fatigueSeconds,contactSettings.splay,contactSettings.widthScale,contactSettings.minFootprint,contactSettings.footprintCap):std::string{"off (NMN_Contact=0)"});
    {
        const auto spring=Contact::SpringFor(contactSettings.pushWobble,contactSettings.pushSpread);
        SKSE::log::info("NMN contact push: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.push>0?fmt::format("living bodies push the grass round their legs aside, {:.0f} units past their footprints and further ahead of them the faster they move, at {:.2f} x (NMN_ContactPush); it springs back past upright at {:.1f} Hz with a damping ratio of {:.2f} (NMN_ContactPushWobble {:.2f}) and pulls on its neighbours at {:.2f} x its stiffness (NMN_ContactPushSpread); plants lean by {:.0f}% of it read across their canopy ({:.0f}% of their radius out, at most {:.0f} units) and rustle as it changes; a {} x {} field of {:.0f}-unit cells read within {:.0f} units of the player; released grass no longer sways on its own (blasts' grass still does)",
            contactSettings.pushReach,contactSettings.push,Contact::kPushFrequency,spring.damping/(2*std::sqrt(spring.stiffness)),contactSettings.pushWobble,contactSettings.pushSpread,Contact::kPlantPushShare*100,Contact::kPlantBrushShare*100,Contact::kPlantBrushReach,Contact::kPushTexels,Contact::kPushTexels,Contact::kPushCellSize,Contact::PushReach()):
            std::string{"off (NMN_ContactPush=0): released grass sways back as before"});
        SKSE::log::info("NMN trampling: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.mess>0?fmt::format("messy at {:.2f} (NMN_ContactMess): pressed blades lie up to {:.0f} degrees off the press's direction, {:.0f}% of them only half way down, and bend 10 to 25% up the stem as well as at the root",
            contactSettings.mess,35*contactSettings.mess,15*contactSettings.mess):std::string{"combed (NMN_ContactMess=0): pressed blades lie alike, bent at the root"});
        SKSE::log::info("NMN plant contact: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.plantEase>0?fmt::format("plants read the press over their footprint (the middle and four points {:.0f}% of their radius out, at most {:.0f} units) and follow it on a spring of their own (NMN_ContactPlantEase {:.2f}): pressed, critically damped at {:.1f} Hz; released, at {:.1f} Hz with a damping ratio of {:.2f}; pressed, they bend over their lower 25 to 45% and lie straight above",
            Contact::kPlantTapShare*100,Contact::kPlantTapReach,contactSettings.plantEase,Contact::kPlantEaseDown/contactSettings.plantEase,Contact::kPlantEaseUp/contactSettings.plantEase,Contact::kPlantEaseDamping):std::string{"instant (NMN_ContactPlantEase=0): plants take the press at their root as it is"});
        SKSE::log::info("NMN landings: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.landings>0?fmt::format("a body coming down after {:.1f} s or more in the air presses a ring round where it lands, at {:.2f} x (NMN_ContactLandings): {:.0f} units down or more, as the root of the drop, all the way from {:.0f}; the ring {:.0f} to {:.0f} units, by the body's size and the drop; {}",
            Contact::kLandMinSeconds,contactSettings.landings,Contact::kLandMinDrop,Contact::kLandFullDrop,Contact::kLandMinRadius,Contact::kLandMaxRadius,BlastTrailsText()):std::string{"off (NMN_ContactLandings=0)"});
    }
    SKSE::log::info("NMN fire: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.fire?fmt::format("fireballs, fire bolts, flames, fire runes and traps, and fire breath scorch the grass they reach: charred, shorter and thinner, embers glowing for {:.0f} s; it grows back over {:.0f} s; a {} x {} layer of {:.0f} units round the player",Marks::kEmberSeconds,fireRegrowSeconds,Marks::kTexels,Marks::kTexels,Marks::kTexel):std::string{"off (NMN_Fire=0)"});
    SKSE::log::info("NMN cuts: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.cutting?fmt::format("swords, daggers, war axes, greatswords and battleaxes swung within {:.0f} units of the ground cut the grass {:.0f} units under the blade, the player's and every actor's round them; it grows back from the ground over {:.0f} s; a {} x {} layer of {:.0f} units",96.0f+contactSettings.cutDepth,contactSettings.cutDepth,cutRegrowSeconds,Marks::kCutTexels,Marks::kCutTexels,Marks::kCutTexel):std::string{"off (NMN_Cutting=0)"});
    SKSE::log::info("NMN blunt swings: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.bluntSwings<=0?std::string{"off (NMN_BluntSwings=0)"}:
        fmt::format("maces, warhammers and fists swung low through the grass {}, power attacks {:.1f} x as hard; a blow coming down within {:.0f} units of the ground presses a ring there, {:.0f} units ({:.0f} in a power attack, {:.0f} two-handed), at {:.2f} x (NMN_BluntSwings)",
            contactSettings.push>0?"push it aside":"push nothing (NMN_ContactPush=0)",Contact::kBluntPower,Contact::kSlamReach,Contact::kSlamRadius,Contact::kSlamPowerRadius,Contact::kSlamTwoHandedRadius,contactSettings.bluntSwings));
    SKSE::log::info("NMN blood: {}",bloodAmount>0?fmt::format("blows that draw blood spatter the grass the way they go and bodies that die leave a pool under them, at {} x; it dries from red to brown in {:.0f} s and is gone after {:.0f} s, or {:.0f} s of heavy rain; a {} x {} layer of {:.0f} units",
        bloodAmount,Marks::kBloodDrySeconds,bloodSeconds,std::min(Marks::kBloodRainSeconds,bloodSeconds),Marks::kBloodTexels,Marks::kBloodTexels,Marks::kBloodTexel):std::string{"off (NMN_BloodAmount=0)"});
    SKSE::log::info("NMN blasts: {}",!contactEnabled?std::string{"off with contact"}:contactSettings.blasts?fmt::format("explosions (force {:.0f} and up), cone shouts (force {:.0f} and up), projectiles striking the ground and dragons flying low push the grass flat and outward, and arrows and bolts skimming it part it, at {:.2f} x the game's force; {}{}",Contact::kBlastMinForce,Contact::kConeMinForce,contactSettings.blastStrength,
        BlastTrailsText(),ShoutText()):std::string{"off (NMN_Blasts=0)"});
    SKSE::log::info("NMN far ground: {}",!farGroundMode?std::string{"off (NMN_FarGround=0)"}:fmt::format("the ground where grass grows takes the far grass's own colour {}from {:.0f} units (full from {:.0f}) out to the horizon, from a {} x {} grass map at {:.0f} units built from the load order's terrain",
        farGroundMode==2?"(magenta, NMN_FarGround=2) ":"",FarGround::kStart,FarGround::kFull,GroundMap::kSize,GroundMap::kSize,GroundMap::kTexel)+fmt::format("; breakup {}, its clumps lit x{} (NMN_FarGroundBump), none on slopes over 45 degrees; {}",farGroundBreakup,farGroundBump,
        farTufts>0?fmt::format("tufts stand on it from {:.0f} units (all from {:.0f}) to {:.0f}, {:.0f} a 4096-unit cell where they are densest",FarGround::kTuftStart,FarGround::kTuftFull,farTuftsEnd,farTufts*FarGround::kTuftsPerTile):std::string{"no tufts on it (NMN_FarTufts=0)"}));
    SKSE::log::info("NMN far objects: {}",!farObjectsMode?std::string{"off (NMN_FarObjects=0)"}:fmt::format("far grass {} where a surface stands {:.0f} to {:.0f} units above its root: the object LOD (tree and grass LOD left out) and the loaded cells' scene capture, on a {} x {} map at {:.0f} units a texel round the player",
        farObjectsMode==1?"keeps off":"is marked red (NMN_FarObjects=2)",FarObjects::kTolerance,FarObjects::kCeiling,FarObjectMap::kSize,FarObjectMap::kSize,FarObjectMap::kTexel));
    SKSE::log::info("NMN visual controls: brightness {}, colour strength {} (NMN_Saturation), {} for plants drawn with a mod's texture (NMN_TextureSaturation), ambient strength {}, root shade {}, colour patches {}, sheen {}; surface detail {}, sky shading {}, canopy shade {}",environment.appearance[1],environment.rounding[2],environment.rounding[3],ambientStrength,environment.appearance[2],colourPatches,sheen,surfaceDetail,skyShading,environment.canopy[0]);
    SKSE::log::info("NMN shine: {}; blades round x{} (NMN_BladeRound); {}",
        environment.gloss[0]>0?fmt::format("the sun's and the sky's highlight on the grass and plants x{} (NMN_GrassSpecular), roughness {} dry, {} wet",environment.gloss[0],environment.gloss[1],environment.gloss[3]):std::string{"off (NMN_GrassSpecular=0)"},
        environment.rounding[0],wetnessTest>=0?fmt::format("wetness held at {} (NMN_WetnessTest)",wetnessTest):
        rainWetness>0?fmt::format("rain wets them to {} in {} game hours, dry again {} game hours after it stops",rainWetness,kSoakHours*rainWetness,wetDryHours*rainWetness):std::string{"rain leaves them dry (NMN_RainWetness=0)"});
    if(densitySettings.thinning.Active())
        SKSE::log::info("NMN near density: full to about {} units, then thins as 1/d^2 to the generated range; roots fade by width over the last {:.0f}% of their rank, widths make up the cover up to x{}, retired {:.0f}% past their rank; new roots widen in over {:.1f} s",
            densitySettings.thinning.full,densitySettings.thinning.band*100,densitySettings.thinning.widthCap,densitySettings.thinning.hysteresis*100,kBirthFadeSeconds);
    else SKSE::log::info("NMN near density: full to the generated range (NMN_NearFullDensityUnits=0); new roots widen in over {:.1f} s",kBirthFadeSeconds);
    SKSE::log::info("NMN mesh plants (experimental): {}",meshPlantsOn?fmt::format("the grass mods' types placed as the game spreads them (each on its own grid of max(position range, {} units), kept at density / 100; x{}), a spot every {:.1f} units ({}; the densest texture's list draws {:.2f} plants a {}-unit square{}) out to {} units, {} probes an update, drawn from their models, bent by the grass's wind over a stiffness of {}; the game's own grass still draws unless switched off",gameGrassGrid,meshPlantDensity,meshPlantStep,meshPlantSpacing>0?std::string{"NMN_MeshPlantSpacing"}:std::string{"auto: one plant a spot holds it"},meshPlantDensest,gameGrassGrid,meshCover.cutLists?fmt::format("; {} lists cut to the types the game draws, {} entries left out",meshCover.cutLists,meshCover.cutEntries):std::string{},meshPlantRange,meshSettings.probes,meshPlantStiffness):std::string{"off (NMN_MeshPlants=0)"});
    if(const auto h=CurrentFarHandover();h.active)
        SKSE::log::info("NMN far handover: where the near grass fades out ({:.0f} to {:.0f} units) the far grass's blades widen x{:.2f} to x{:.2f}, to the near grass's cover, and back to their own by {:.0f}",h.start,h.end,h.atStart,h.atEnd,h.taperEnd);
    else SKSE::log::info("NMN far handover: far grass at its own width (no near grass, or it covers no more)");
    SKSE::log::info("NMN ground fill after a reset: {}",densitySettings.fillMilliseconds>0?fmt::format("up to {} probes and {} ms an update until the ground round the player is grown once (at most {:.0f} s), then {} probes and {} ms",
        densitySettings.probes*kFillProbeFactor,std::max(densitySettings.milliseconds,densitySettings.fillMilliseconds),kFillLongest,densitySettings.probes,densitySettings.milliseconds):fmt::format("off (NMN_DensityFillBudgetMs=0): {} probes and {} ms an update throughout",densitySettings.probes,densitySettings.milliseconds));
    SKSE::log::info("NMN ground catch-up: {}",densitySettings.catchUpMilliseconds>0?fmt::format("once grass appears at full fade within {:.0f} units, up to {} probes and {} ms an update until the walk has kept up inside {} probes and {} ms for {:.1f} s",
        CatchUpReach(densitySettings),densitySettings.probes*kFillProbeFactor,std::max(densitySettings.milliseconds,densitySettings.catchUpMilliseconds),densitySettings.probes,densitySettings.milliseconds,densitySettings.catchUpHold):std::string{"off (NMN_DensityCatchUpBudgetMs=0)"});
    SKSE::log::info("NMN wind: the sky's runtime wind through NMN_Particles' field (calm {} to storm {} u/s, gusts {} u across, swirls {} u), at least {:.2f} of the way to a storm (NMN_WindLeast, {:.0f} u/s); bend {} (up to {} rad at the tip), the looks' and plants' stiffness x{} (NMN_WindStiffness), flutter {} rad; motion vectors {}; gust fronts {} ({:.0f} units deep, {:.0f} across, carried downwind), bent grass pales {}; gust bursts {} ({:.0f}% of the bands {:.0f} units apart, travelling at {:.0f} u/s or {:.0f} times the air); moods {} (NMN_WindMoods), wander {} deg either side at mid wind (NMN_WindWander), honami {} (rolls {:.0f} units apart, NMN_WindHonami); storms x{} (NMN_WindStorm), buffeting {} (cells {:.0f} units across, NMN_WindBuffeting)",windConstants.calmSpeed,windConstants.stormSpeed,windConstants.gustScale,windConstants.turbulenceScale,windConstants.least,windConstants.calmSpeed+(windConstants.stormSpeed-windConstants.calmSpeed)*windConstants.least,windBend,kLargestWindBend,windStiffness,windFlutter,motionVectors,windFronts,windConstants.frontLength,windConstants.frontWidth,windPale,
        windConstants.burstAmplitude,windConstants.burstRate*100,windConstants.burstSpacing,windConstants.burstSpeed,windConstants.burstPerAir,windConstants.moods,windConstants.wander,windConstants.honami,windConstants.honamiSpacing,windConstants.storm,windConstants.buffet,windConstants.buffetScale);
}
void WriteSetting(const char* key,const std::string& value) {
    const auto text=ReadText(iniPath);const auto changed=text.empty()?std::optional<std::string>{}:SetIniValue(text,"[nmn_grasssystem]",key,value);
    std::string why;
    if(!changed)why=text.empty()?"it could not be read":"it has no [NMN_GrassSystem] section";
    else if(*changed!=text) {
        const auto file=CreateFileW(iniPath.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)why=fmt::format("it could not be opened for writing (error {})",GetLastError());
        else {
            DWORD written{};
            if(!WriteFile(file,changed->data(),static_cast<DWORD>(changed->size()),&written,nullptr)||written!=changed->size())why=fmt::format("writing failed (error {})",GetLastError());
            else if(!SetEndOfFile(file))why=fmt::format("its end could not be set (error {})",GetLastError());
            CloseHandle(file);
        }
    }
    if(why.empty())SKSE::log::info("NMN menu: {}={} written to {}",key,value,iniPath.string());
    else SKSE::log::error("NMN menu: {}={} not saved to {}: {}",key,value,iniPath.string(),why);
    pollNow=true;
}
void TakeMenuChanges() {
    if(!menuOn)return;
    for(const auto& c:SettingsMenu::Take()) {
        const std::string_view key=c.key;
        if(key=="NMN_GrassLook"||key=="NMN_GrassRules"||key=="NMN_AreaStyles") {WriteSetting(c.key,c.text);continue;}
        if(key=="NMN_Reload") {reloadNow=true;continue;}
        const bool slider=key!="NMN_Enabled"&&key!="NMN_Season";
        if(key=="NMN_Brightness")environment.appearance[1]=std::clamp(c.value,0.0f,4.0f);
        else if(key=="NMN_Saturation")environment.rounding[2]=std::clamp(c.value,0.0f,4.0f);
        else if(key=="NMN_TextureSaturation")environment.rounding[3]=std::clamp(c.value,0.0f,4.0f);
        else if(key=="NMN_GrassSpecular")environment.gloss[0]=std::clamp(c.value,0.0f,10.0f);
        else if(key=="NMN_GrassRoughness")environment.gloss[1]=std::clamp(c.value,0.02f,1.0f);
        else if(key=="NMN_WetRoughness")environment.gloss[3]=std::clamp(c.value,0.02f,1.0f);
        else if(key=="NMN_AmbientStrength")ambientStrength=std::clamp(c.value,0.0f,2.0f);
        else if(key=="NMN_WindLeast")windConstants.least=std::clamp(c.value,0.0f,1.0f);
        else if(key=="NMN_BloodAmount")bloodAmount=std::clamp(c.value,0.0f,10.0f);
        if(c.save)WriteSetting(c.key,slider?fmt::format("{:.2f}",c.value):fmt::format("{:.0f}",c.value));
    }
}
void PollSettings() {
    TakeMenuChanges();
    const auto now=std::chrono::steady_clock::now();
    ReloadSettings(now);
    if(menuOn)SettingsMenu::Show({enabled,environment.appearance[1],environment.rounding[2],environment.rounding[3],ambientStrength,environment.gloss[0],environment.gloss[1],environment.gloss[3],windConstants.least,bloodAmount,seasonSetting,menuRules+(meshRulesFile.empty()?std::string{}:" Meshes: "+meshRulesFile+"."),mainLookName,rulesPreset,menuWork,menuReloaded,areaChoices});
}
void ReloadSettings(std::chrono::steady_clock::time_point now) {
    const bool forced=std::exchange(reloadNow,false);
    const bool here=std::exchange(pollNow,false)||forced;
    std::optional<SettingsReader::Read> read;
    if(here) {
        settingsReader.Drop();nextIniPoll=now+std::chrono::milliseconds(500);
        read.emplace();read->files=ReadSettingsFiles();read->combined=read->files.Combined();
    } else {
        if(now>=nextIniPoll) {
            nextIniPoll=now+std::chrono::milliseconds(500);
            std::string why;const auto season=CurrentRulesSeason(seasonSetting,why);settingsReader.Ask(season,std::move(why),menuOn&&SettingsMenu::Seen());
        }
        read=settingsReader.Take();
        if(read&&read->names)SettingsMenu::Offer(std::move(*read->names));
    }
    if(read&&forced)iniReload.Loaded(read->combined);
    else if(read&&!iniReload.Observe(read->combined,here||read->files.season!=rulesSeason||read->files.rulesFile!=rulesFile))read.reset();
    pollWorstMs=std::max(pollWorstMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-now).count());
    if(!read)return;
    if(!here&&SeasonSettingOf(read->files.main)!=seasonSetting) {read->files=ReadSettingsFiles();iniReload.Loaded(read->files.Combined());}
    const auto& files=read->files;
    const bool oldEnabled=enabled,oldTrees=treeCardsOn;
    const auto oldDensity=densitySettings;const auto oldSpread=rootSpread;const auto oldVariation=limits.edgeVariation;const auto oldTuft=densitySettings.tufts[0];
    const bool oldGenerate=generateDensity,oldDiagnostic=diagnostic,oldGrassSeasons=grassSeasons;
    const auto oldFingerprint=settingsFingerprint,oldRules=rulesCanonical,oldSpecies=speciesCanonical,oldSizes=speciesSizes;
    if(forced) {plantFingerprint.clear();surfaceStamp.clear();plantTextures.Refresh();}
    ReadSettings(files);
    if(forced) {
        const auto looks=1+std::count_if(speciesLooks.begin(),speciesLooks.end(),[](const SpeciesLook& s){return !s.plant;});
        const auto textures=std::count_if(plantSet->plants.begin(),plantSet->plants.end(),[](const PlantAsset& p){return p.Textured();});
        const auto own=plantTextures.Own().own;
        menuReloaded=fmt::format("Reloaded: the rules, {} look{}, {} plant file{}{}.",looks,looks==1?"":"s",plantReads.size(),plantReads.size()==1?"":"s",
            !textures?std::string{}:workFolder.On()?fmt::format(", {} of their {} textures from the work folder{}",own,textures,own<textures?" (the rest are the game's, which keeps its first copy)":""):
            fmt::format("; their {} textures are the game's, which keeps its first copy (NMN_WorkFolder reads them again)",textures));
        SKSE::log::info("NMN reload (the page's Reload): {}",menuReloaded);
    }
    if(enabled!=oldEnabled) {if(!enabled)ClearGrassView();SKSE::log::info("NMN grass: {}",enabled?"on":"off (NMN_Enabled=0): none is grown or drawn");}
    if(treeCardsOn!=oldTrees) {
        SKSE::log::info("NMN tree cards: {}",treeCardsOn?"on":"off (NMN_TreeCards=0): distant trees are the game's or DynDOLOD's");
        if(treeCardsOn&&treeForestWorld!=treeSurveyWorld&&!treeSurvey.Busy())treeSurveyWorld=0;
    }
    if(settingsFingerprint==oldFingerprint) {LogLook("reloaded");SKSE::log::info("NMN INI applied: draw settings only, nothing rebuilt");return;}
    const bool rulesChanged=rulesCanonical!=oldRules||speciesCanonical!=oldSpecies||grassSeasons!=oldGrassSeasons;
    if(rulesChanged)BuildGroundTable();
    const bool regenerate=rulesChanged||oldDensity.spread!=densitySettings.spread||oldDensity.spacing!=densitySettings.spacing||oldDensity.maxGenerated!=densitySettings.maxGenerated||oldDensity.edgeWidth!=densitySettings.edgeWidth||oldDensity.edgeMinScale!=densitySettings.edgeMinScale||oldVariation!=limits.edgeVariation||oldTuft.height!=densitySettings.tufts[0].height||oldTuft.units!=densitySettings.tufts[0].units||oldSizes!=speciesSizes||oldGenerate!=generateDensity||oldDiagnostic!=diagnostic||!generateDensity;
    ResetPlacement(regenerate,oldSpread!=rootSpread,rulesChanged);
    LogSettings("reloaded");SKSE::log::info("NMN INI applied: retained {} terrain-generated roots; density rebuild {}; native placement input disabled",world.RootCount(),regenerate);
}
void ResetPlacement(bool regenerate,bool spreadChanged,bool rulesChanged) {
    world.Reconfigure(limits,center,regenerate,spreadChanged);
    meshWorld.Reset(meshWorld.Worldspace());meshDensity=Density{};
    pipeline=Pipeline{};farPipeline=Pipeline{};farPipelineReady=false;pipelineDevice.Reset();failed=farFailed=false;waitingReasons=0;
    farGroundFailed=false;contactFailed=false;contactErrorLogged=false;
    farPending.reset();farResident=false;farRoots=farTiles=0;ResetFarRegion(!rulesChanged);
    density=Density{};densityReasons={};densityAttempts=densityAccepted=densityEdgeFaded=densityRejected=densityUnavailable=densityRetired=densityReclaimed=densityRetireLimitHits=densityTrimScanLimitHits=0;densityLastMs=densityWorstMs=0;
    densityScanned=densityDeferred=densityRecalled=densityRechecked=densityRetried=0;densityRetrying=0;
    sceneTops=SceneTops{};sceneCapture.Reset();captureCompare={};captureAnswers={};captureClear=0;captureErrorLogged=false;densityRays=densityRayless=0;
    ClearGrassView();
    farObjects.Reset();farObjectsErrorLogged=false;farGround.Clear();farGroundPending.reset();
    contactGpu.Reset();contactGather.Reset();contactPending={};marksGpu.Reset();marksGpu.ResetCuts();
    densityWords=densitySkipped=densityOutside=densityMaskRows=densityMaskCells=0;
    densityWorstTiming={};densityWorstDomainMs=densityDomainLastMs=evictLastMs=evictWorstMs=0;
    densityPeakTrimMs=densityPeakReclaimMs=densityPeakInsertMs=0;
    densityWorstProbes=densityWorstAccepted=densityWorstRetired=densityWorstReclaimed=densityWorstMaskCells=0;
    densityCapped=false;groundAttempts=groundRefined=groundRejected=groundUnavailable=0;groundLastMs=groundWorstMs=0;
    densityPassedThrough=0;popWindow={};densityMeshProbes=densityMeshAccepted=0;fillProbes=fillAccepted=0;
    terrainDomain.clear();nextTerrainRefresh=-1;
}
void Reset() {
    ClearGrassView();
    meshWorld.Reset(0);meshDensity=Density{};meshFrame.Clear();activeSince=-1;
    dyingPools.clear();Wounds::Reset();
    world.Reset(0);scene=0;active=false;before={};simulationTime=0;lastFrame=capturedFrame=~0u;waitingReasons=0;
    wind.Reset();wind.Seed(static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));windClock=0;lastWind={};treeLastAir={};
    farPending.reset();farPipeline.ClearPlacement();farResident=false;farRoots=farTiles=0;ResetFarRegion(true);
    terrainDomain.clear();nextTerrainRefresh=-1;nextGenerationLog={};
    groundAttempts=groundRefined=groundRejected=groundUnavailable=0;groundLastMs=groundWorstMs=0;
    density=Density{};densityAttempts=densityAccepted=densityEdgeFaded=densityRejected=densityUnavailable=densityRetired=densityReclaimed=densityRetireLimitHits=densityTrimScanLimitHits=0;densityLastMs=densityWorstMs=0;densityCapped=false;
    densityReasons={};densityPassedThrough=0;popWindow={};densityMeshProbes=densityMeshAccepted=0;fillProbes=fillAccepted=0;
    densityScanned=densityDeferred=densityRecalled=densityRechecked=densityRetried=0;densityRetrying=0;
    sceneTops=SceneTops{};sceneCapture.Reset();captureCompare={};captureAnswers={};captureClear=0;captureErrorLogged=false;densityRays=densityRayless=0;
    farObjects.Reset();farObjectsErrorLogged=false;farGround.Clear();farGroundPending.reset();
    contactGpu.Reset();contactGather.Reset();contactPending={};marksGpu.Reset();marksGpu.ResetCuts();
    densityWords=densitySkipped=densityOutside=densityMaskRows=densityMaskCells=0;
    densityWorstTiming={};densityWorstDomainMs=densityDomainLastMs=evictLastMs=evictWorstMs=0;
    densityPeakTrimMs=densityPeakReclaimMs=densityPeakInsertMs=0;
    densityWorstProbes=densityWorstAccepted=densityWorstRetired=densityWorstReclaimed=densityWorstMaskCells=0;
}
void CaptureLoadOrder() {
    loadOrder.clear();
    auto* handler=RE::TESDataHandler::GetSingleton();if(!handler)return;
    std::unordered_set<const RE::TESFile*> loaded;
    const auto* normal=handler->GetLoadedMods();const auto* light=handler->GetLoadedLightMods();
    for(unsigned i=0;i<handler->GetLoadedModCount();++i)if(normal&&normal[i])loaded.insert(normal[i]);
    for(unsigned i=0;i<handler->GetLoadedLightModCount();++i)if(light&&light[i])loaded.insert(light[i]);
    std::unordered_set<const RE::TESFile*> seen;
    for(auto* file:handler->files)if(file&&loaded.contains(file)&&seen.insert(file).second) {
        const std::string name(file->GetFilename());
        loadOrder.push_back({name,std::filesystem::path("Data")/name});
    }
    SKSE::log::info("NMN far source: load order captured, {} of {} loaded plugins",loadOrder.size(),loaded.size());
}
Season SeasonsOfSkyrimSeason(std::string& source) {
    auto* module=GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll");
    if(!seasonSettings)seasonSettings=ReadSeasonSettings();
    if(!module) {source="Seasons of Skyrim is not loaded";return Season::None;}
    if(auto* current=reinterpret_cast<std::uint32_t(*)()>(GetProcAddress(module,"GetCurrentSeason"))) {
        const auto number=current();
        source=fmt::format("its GetCurrentSeason gives {}",number);
        return SeasonOf(number);
    }
    if(!seasonSettings->read) {source="it has no GetCurrentSeason, and Data/SKSE/Plugins/po3_SeasonsOfSkyrim.ini was not found";return Season::None;}
    auto* calendar=RE::Calendar::GetSingleton();
    const unsigned month=calendar?calendar->GetMonth():0;
    source=fmt::format("its INI's Season Type {} in month {}",seasonSettings->type,month);
    return SeasonFor(*seasonSettings,month);
}
std::vector<std::uint64_t> GroundSeasonPairs() {
    std::vector<std::uint64_t> pairs;
    if(!grassSeasons||!GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll"))return pairs;
    auto* handler=RE::TESDataHandler::GetSingleton();if(!handler)return pairs;
    for(auto* form:handler->GetFormArray<RE::TESLandTexture>()) {
        auto* set=form?form->textureSet:nullptr;
        if(!set||!set->pad12C||set->pad12C==set->GetFormID())continue;
        pairs.push_back(static_cast<std::uint64_t>(form->GetFormID())<<32|set->pad12C);
    }
    std::ranges::sort(pairs);
    return pairs;
}
struct GroundSeason {
    std::unordered_map<RE::TESLandTexture*,RE::TESLandTexture*> variants;Season season{};SeasonLandSwaps files;
    unsigned fromLines{},unresolved{},confirmed{},marked{},shared{},unmatched{};std::string firstUnresolved;
    SeasonMarks marks;
};
GroundSeason ResolveGroundSeason(const std::unordered_map<std::string,RE::TESLandTexture*>& byEditorId) {
    GroundSeason out;
    auto* handler=RE::TESDataHandler::GetSingleton();
    if(!grassSeasons||!handler||!GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll"))return out;
    out.season=SeasonsOfSkyrimSeason(seasonSource);
    const auto pairs=GroundSeasonPairs();out.marks.seen=pairs;
    if(out.season==Season::None&&pairs.empty())return out;
    out.files=ReadSeasonLandSwaps(out.season,*seasonSettings);
    auto resolve=[&](const std::string& text)->RE::TESLandTexture* {
        if(auto* form=FindSeasonForm(text))return form->As<RE::TESLandTexture>();
        const auto it=byEditorId.find(LowerText(text));return it!=byEditorId.end()?it->second:nullptr;
    };
    for(const auto& line:out.files.lines) {
        auto* from=resolve(line.from);auto* to=resolve(line.to);
        if(!from||!to) {if(!out.unresolved++)out.firstUnresolved=line.from+"|"+line.to;continue;}
        out.variants[from]=to;
    }
    out.fromLines=static_cast<unsigned>(out.variants.size());
    std::unordered_map<const RE::BGSTextureSet*,std::vector<RE::TESLandTexture*>> withSet;
    if(!pairs.empty())for(auto* form:handler->GetFormArray<RE::TESLandTexture>())if(form&&form->textureSet)withSet[form->textureSet].push_back(form);
    for(const auto pair:pairs) {
        auto* form=RE::TESForm::LookupByID<RE::TESLandTexture>(static_cast<RE::FormID>(pair>>32));
        auto* set=RE::TESForm::LookupByID<RE::BGSTextureSet>(static_cast<RE::FormID>(pair&0xFFFFFFFFu));
        if(!form||!set) {++out.unmatched;continue;}
        if(const auto it=out.variants.find(form);it!=out.variants.end()&&it->second->textureSet==set) {++out.confirmed;continue;}
        const auto it=withSet.find(set);
        if(it==withSet.end()||it->second.empty()) {++out.unmatched;continue;}
        out.variants[form]=it->second.front();out.marks.used.push_back(pair);++out.marked;out.shared+=it->second.size()>1;
    }
    for(const auto& [from,to]:out.variants)out.marks.shown[from->GetFormID()]=to->textureSet?to->textureSet->GetFormID():0u;
    return out;
}
std::uint64_t areasHere=~std::uint64_t{};std::chrono::steady_clock::time_point nextAreasCheck{};
std::unordered_map<std::uint64_t,std::shared_ptr<const WorldAreas>> BuildAreaWorlds(const GrassRules& rules) {
    std::unordered_map<std::uint64_t,std::shared_ptr<const WorldAreas>> out;
    auto* handler=RE::TESDataHandler::GetSingleton();
    if(!handler||(rules.areas.empty()&&!rules.logTextures))return out;
    const auto started=std::chrono::steady_clock::now();
    std::unordered_map<std::string,unsigned> fileIndex;for(unsigned i=0;i<loadOrder.size();++i)fileIndex[LowerText(loadOrder[i].name)]=i;
    std::unordered_map<std::uint64_t,RE::TESWorldSpace*> worlds;
    for(auto* world:handler->GetFormArray<RE::TESWorldSpace>())if(world)if(const auto* file=world->GetFile(0))
        if(const auto it=fileIndex.find(LowerText(file->GetFilename()));it!=fileIndex.end())worlds.emplace(FarFormKey(it->second,world->GetLocalFormID()),world);
    auto worldName=[](const RE::TESWorldSpace* w){const char* id=w->GetFormEditorID();return id&&*id?std::string(id):fmt::format("{:08X}",w->GetFormID());};
    if(rules.logTextures)for(const auto& region:regionRecords) {
        if(region.outlines.empty())continue;
        const auto it=worlds.find(region.world);std::size_t points=0;for(const auto& o:region.outlines)points+=o.size()/2;
        SKSE::log::info("NMN region: {} | worldspace {} | {} outlines, {} points",region.editorId.empty()?"(no EditorID)":region.editorId,it==worlds.end()?std::string{"(not loaded)"}:worldName(it->second),region.outlines.size(),points);
    }
    std::unordered_map<std::uint64_t,std::shared_ptr<WorldAreas>> built;
    for(std::size_t a=0;a<rules.areas.size();++a) {
        const auto& area=rules.areas[a];
        std::map<std::uint32_t,std::pair<const RE::TESWorldSpace*,std::vector<AreaOutline>>> outlines;std::string names;unsigned regions=0,elsewhere=0;std::size_t points=0;
        for(const auto& region:regionRecords) {
            if(std::none_of(area.regions.begin(),area.regions.end(),[&](const std::string& name){return GrassRules::AreaNames(name,region.editorId);}))continue;
            const auto it=worlds.find(region.world);
            if(it==worlds.end()||region.outlines.empty()) {++elsewhere;continue;}
            if(++regions<=12)names+=fmt::format("{}{} ({})",names.empty()?"":", ",region.editorId,worldName(it->second));
            auto& slot=outlines[it->second->GetFormID()];slot.first=it->second;
            for(const auto& o:region.outlines) {points+=o.size()/2;slot.second.push_back(o);}
        }
        std::string shaped;
        for(auto& [id,slot]:outlines) {
            auto& entry=built[id];
            if(!entry) {entry=std::make_shared<WorldAreas>();entry->sections.resize(rules.areas.size());entry->units=rules.patchUnits;}
            auto shape=std::make_shared<const AreaShape>(std::move(slot.second),rules.areaBlend,3*rules.patchUnits);
            shaped+=fmt::format("{}{}: {} cells wholly inside, {} border edges",shaped.empty()?"":"; ",worldName(slot.first),shape->CellsInside(),shape->BorderEdges());
            entry->sections[a]=std::move(shape);
        }
        if(!regions)SKSE::log::warn("NMN grass area {} ({}) [NMN_Area:{}]: names no region with an outline in a loaded worldspace{}, so its {} rules grow nowhere; set NMN_GrassRulesLog=1 to list the regions",
            a+1,LineOf(area),area.title,elsewhere?fmt::format(" ({} named without one)",elsewhere):std::string{},area.rules.size());
        else SKSE::log::info("NMN grass area {} ({}) [NMN_Area:{}]: {} regions ({} outline points): {}{}; {}; {} rules",a+1,LineOf(area),area.title,regions,points,names,regions>12?", ...":"",shaped,area.rules.size());
    }
    std::size_t shared=0;
    for(auto* world:handler->GetFormArray<RE::TESWorldSpace>()) {
        using Flag=RE::TESWorldSpace::ParentUseFlag;
        if(!world||!world->parentWorld||!world->parentUseFlags.any(Flag::kUseLandData)||built.contains(world->GetFormID()))continue;
        if(const auto it=built.find(world->parentWorld->GetFormID());it!=built.end()) {out.emplace(world->GetFormID(),it->second);++shared;}
    }
    const auto own=built.size();
    for(auto& [id,entry]:built)out.emplace(id,std::move(entry));
    if(!rules.areas.empty())SKSE::log::info("NMN grass areas: {} sections over {} worldspaces ({} more on their parent's land share it); across a band {:.0f} units wide on each outline (NMN_AreaBlendUnits) "
        "whole drifts go one side or the other; shaped in {:.1f} ms",rules.areas.size(),own,shared,rules.areaBlend,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    return out;
}
void PollAreasHere(std::uint64_t worldspace,float x,float y) {
    if(areaTitles.empty())return;
    const auto now=std::chrono::steady_clock::now();if(now<nextAreasCheck)return;
    nextAreasCheck=now+std::chrono::seconds(1);
    const auto held=GroundAreasAt(worldspace,x,y);
    if(held==areasHere)return;
    areasHere=held;
    std::string names;
    for(std::size_t a=0;a<areaTitles.size();++a)if(held>>a&1u)names+=fmt::format("{}{} (area {})",names.empty()?"":", ",areaTitles[a],a+1);
    SKSE::log::info("NMN grass areas: at {:.0f}/{:.0f} the player stands in {}",x,y,names.empty()?std::string{"none of the areas"}:names);
}
Season groundSeason{};SeasonMarks groundSeasonMarks;
void BuildGroundTable() {
    const auto started=std::chrono::steady_clock::now();
    auto rules=rulesInUse;
    for(const auto& problem:rules.problems)SKSE::log::warn("NMN grass rules ({}): {}",PathText(rulesFile),problem);
    for(const auto& problem:rules.meshProblems)SKSE::log::warn("NMN mesh rules: {}",problem);
    for(const auto& problem:rules.styleProblems)SKSE::log::warn("NMN area styles: {}",problem);
    if(!landTextureNamesRead) {
        FarSourceStats stats;ReadFarLandTextures(loadOrder,{},landTextureNames,stats,&regionRecords);landTextureNamesRead=true;
        SKSE::log::info("NMN grass rules: {} landscape texture records and {} regions read from {} plugins in {:.0f} ms{}",landTextureNames.size(),regionRecords.size(),stats.files,stats.milliseconds,
            stats.skippedFiles?fmt::format(" ({} skipped, first {})",stats.skippedFiles,stats.firstSkipped):std::string{});
    }
    rules.OrderAreas([](const AreaSection& section) {
        double size=0;
        for(const auto& region:regionRecords)if(std::any_of(section.regions.begin(),section.regions.end(),[&](const std::string& name){return GrassRules::AreaNames(name,region.editorId);}))
            for(const auto& outline:region.outlines)size+=OutlineSize(outline);
        return size;
    });
    std::unordered_map<std::string,unsigned> speciesByName;
    for(std::size_t i=0;i<speciesLooks.size();++i)speciesByName.emplace(LowerText(speciesLooks[i].name),speciesLooks[i].loaded?static_cast<unsigned>(i+1):0);
    speciesByName[LowerText(mainLookName)]=0;
    auto speciesOf=[&](const std::string& look)->unsigned {const auto it=speciesByName.find(LowerText(look));return it==speciesByName.end()?0:it->second;};
    MixTable mixes{MainLookOnly()};std::vector<std::uint8_t> ruleMix(rules.rules.size());std::vector<std::string> mixText(rules.rules.size());
    auto mixOf=[&](const GrassRule& rule,std::string& text)->std::uint8_t {
        const auto& mix=rule.mix;if(mix.empty())return 0;
        SpeciesMix shares;float total=0;
        for(const auto& entry:mix) {shares.weight[speciesOf(entry.look)]+=entry.weight;total+=entry.weight;}
        for(auto& w:shares.weight)w/=total;
        shares.Trim();
        for(const auto& entry:mix) {
            const unsigned s=speciesOf(entry.look);
            text+=fmt::format("{}{} {:.0f}%{}",text.empty()?"":", ",entry.look,100*entry.weight/total,s==0&&LowerText(entry.look)!=LowerText(mainLookName)?" (as the main look)":"");
        }
        if(shares.weight[0]>=1)return 0;
        std::size_t id=0;
        for(std::size_t m=1;m<mixes.size();++m)if(mixes[m].weight==shares.weight) {id=m;break;}
        if(!id) {
            if(mixes.size()>=256) {SKSE::log::warn("NMN grass rules: more than 255 different mixes; {} grows the main look",LineOf(rule));return 0;}
            id=mixes.size();mixes.push_back(shares);
        }
        return static_cast<std::uint8_t>(id);
    };
    for(std::size_t i=0;i<rules.rules.size();++i)ruleMix[i]=mixOf(rules.rules[i],mixText[i]);
    std::vector<std::vector<std::uint8_t>> areaRuleMix(rules.areas.size());std::vector<std::vector<std::string>> areaMixText(rules.areas.size());
    for(std::size_t a=0;a<rules.areas.size();++a) {
        const auto& list=rules.areas[a].rules;areaRuleMix[a].resize(list.size());areaMixText[a].resize(list.size());
        for(std::size_t i=0;i<list.size();++i)areaRuleMix[a][i]=mixOf(list[i],areaMixText[a][i]);
    }
    std::vector<MeshRule> meshTable;std::vector<std::string> meshMixText(rules.meshRules.size());
    struct Followed {float density{};std::uint8_t mix{};std::string editorId;std::vector<std::pair<std::uint8_t,GroundRule>> areas;};std::map<std::string,Followed> followed;
    for(std::size_t i=0;i<rules.meshRules.size();++i) {
        const auto mix=mixOf(rules.meshRules[i],meshMixText[i]);
        meshTable.push_back({rules.meshRules[i].pattern,rules.meshRules[i].density,mix});
    }
    farGroundMix.clear();
    std::unordered_map<std::uint64_t,const FarLandTexture*> named;for(const auto& t:landTextureNames)named[t.key]=&t;
    std::unordered_map<std::string,unsigned> fileIndex;for(unsigned i=0;i<loadOrder.size();++i)fileIndex[LowerText(loadOrder[i].name)]=i;
    auto table=std::make_shared<GroundDensityTable>();farGroundDensity.clear();
    std::vector<unsigned> matched(rules.rules.size());std::vector<std::string> examples(rules.rules.size());
    table->areaTextures.resize(rules.areas.size());farAreaRules.assign(rules.areas.size(),{});
    std::vector<std::vector<unsigned>> areaMatched(rules.areas.size());std::vector<std::vector<std::string>> areaExamples(rules.areas.size());
    for(std::size_t a=0;a<rules.areas.size();++a) {areaMatched[a].resize(rules.areas[a].rules.size());areaExamples[a].resize(rules.areas[a].rules.size());}
    unsigned textures=0,lists=0,growing=0,thinned=0,ruled=0,unnamed=0,seasonOther=0;
    std::map<std::string,std::string> seasonUnruled;
    auto describe=[&](RE::TESLandTexture* form,std::optional<std::uint64_t>& key) {
        GroundTexture texture;key.reset();
        const auto* file=form->GetFile(0);
        if(file)texture.plugin=std::string(file->GetFilename());
        texture.local=form->GetLocalFormID();
        if(const auto it=fileIndex.find(LowerText(texture.plugin));file&&it!=fileIndex.end())key=FarFormKey(it->second,texture.local);
        if(key)if(const auto it=named.find(*key);it!=named.end())texture.editorId=it->second->editorId;
        if(texture.editorId.empty())if(const char* id=form->GetFormEditorID();id&&*id)texture.editorId=id;
        if(form->textureSet)if(const char* path=form->textureSet->textures[0].textureName.c_str();path)texture.path=path;
        texture.grassList=!form->textureGrassList.empty();
        return texture;
    };
    auto mixOfRule=[&](int decided)->std::uint8_t {return decided>=0?ruleMix[static_cast<std::size_t>(decided)]:0;};
    auto* handler=RE::TESDataHandler::GetSingleton();
    std::unordered_map<std::string,RE::TESLandTexture*> byEditorId;
    if(handler)for(auto* form:handler->GetFormArray<RE::TESLandTexture>())if(form) {
        std::optional<std::uint64_t> unused;const auto texture=describe(form,unused);
        if(!texture.editorId.empty())byEditorId.try_emplace(LowerText(texture.editorId),form);
    }
    const auto season=ResolveGroundSeason(byEditorId);
    std::map<std::string,Followed> snowFollowed;
    if(handler)for(auto* form:handler->GetFormArray<RE::TESLandTexture>()) {
        if(!form)continue;
        ++textures;
        std::optional<std::uint64_t> key;const auto texture=describe(form,key);
        if(texture.editorId.empty())++unnamed;
        int decided=-1;const float own=rules.Density(texture,&decided);const std::uint8_t ownMix=mixOfRule(decided);
        lists+=texture.grassList;
        if(decided>=0) {
            ++ruled;++matched[static_cast<std::size_t>(decided)];
            auto& list=examples[static_cast<std::size_t>(decided)];
            if(matched[static_cast<std::size_t>(decided)]<=3)list+=(list.empty()?"":", ")+(texture.editorId.empty()?texture.path:texture.editorId);
        }
        float density=own;std::uint8_t mix=ownMix;std::string shown;bool swapped=false;std::string shownName;std::optional<GroundTexture> shownVariant;
        if(const auto it=season.variants.find(form);it!=season.variants.end()) {
            std::optional<std::uint64_t> unused;const auto variant=describe(it->second,unused);shownVariant=variant;
            int variantDecided=-1;density=rules.Density(variant,&variantDecided);mix=mixOfRule(variantDecided);
            swapped=true;shownName=variant.editorId.empty()?NormalizeTexturePath(variant.path):variant.editorId;
            seasonOther+=density!=own||mix!=ownMix;
            if(variantDecided<0&&own>0)seasonUnruled.try_emplace(variant.editorId.empty()?NormalizeTexturePath(variant.path):variant.editorId,texture.editorId.empty()?NormalizeTexturePath(texture.path):texture.editorId);
            shown=fmt::format(" | shown as {} in {}, so grows at {}{}",variant.editorId.empty()?NormalizeTexturePath(variant.path):variant.editorId,kSeasonNames[static_cast<std::size_t>(season.season)],density,
                variantDecided>=0?fmt::format(" (rule '{}', {})",rules.rules[static_cast<std::size_t>(variantDecided)].pattern,LineOf(rules.rules[static_cast<std::size_t>(variantDecided)])):std::string{});
        }
        growing+=density>0;thinned+=density>0&&density<1;
        table->textures[form]={density,mix};
        std::vector<std::pair<std::uint8_t,GroundRule>> ownAreas,shownAreas;std::string areaLog;
        for(std::size_t a=0;a<rules.areas.size();++a) {
            const auto& list=rules.areas[a].rules;
            if(const int d=rules.DecideIn(a,shownVariant?*shownVariant:texture);d>=0) {
                const GroundRule r{list[static_cast<std::size_t>(d)].density,areaRuleMix[a][static_cast<std::size_t>(d)]};
                table->areaTextures[a][form]=r;shownAreas.emplace_back(static_cast<std::uint8_t>(a),r);
                if(key) {farAreaRules[a].density[*key]=r.density;if(r.mix)farAreaRules[a].mix[*key]=r.mix;}
                if(rules.logTextures)areaLog+=fmt::format(" | in area {} grows at {} ({})",a+1,r.density,LineOf(list[static_cast<std::size_t>(d)]));
            }
            if(const int o=rules.DecideIn(a,texture);o>=0) {
                ownAreas.emplace_back(static_cast<std::uint8_t>(a),GroundRule{list[static_cast<std::size_t>(o)].density,areaRuleMix[a][static_cast<std::size_t>(o)]});
                auto& list2=areaExamples[a][static_cast<std::size_t>(o)];
                if(++areaMatched[a][static_cast<std::size_t>(o)]<=3)list2+=(list2.empty()?"":", ")+(texture.editorId.empty()?texture.path:texture.editorId);
            }
        }
        auto anyGrows=[](const std::vector<std::pair<std::uint8_t,GroundRule>>& list){return std::any_of(list.begin(),list.end(),[](const auto& e){return e.second.density>0;});};
        if(rules.meshesFollowGround&&(own>0||anyGrows(ownAreas))&&!texture.path.empty()) {
            const auto path=NormalizeTexturePath(texture.path);const auto slash=path.find_last_of('\\');
            const auto name=slash==std::string::npos?path:path.substr(slash+1);
            if(auto [it,added]=followed.try_emplace(name,Followed{own,ownMix,texture.editorId,ownAreas});!added&&own>it->second.density)it->second={own,ownMix,texture.editorId,ownAreas};
            const std::string snowName=(texture.editorId.empty()?name:texture.editorId)+"' shown as '"+shownName;
            if(swapped&&(density>0||anyGrows(shownAreas)))if(auto [it,added]=snowFollowed.try_emplace(name,Followed{density,mix,snowName,shownAreas});!added&&density>it->second.density)it->second={density,mix,snowName,shownAreas};
        }
        if(key) {farGroundDensity[*key]=density;if(mix)farGroundMix[*key]=mix;}
        if(rules.logTextures)SKSE::log::info("NMN ground texture: {} | {} | {}|{:06X} | grass list {} | grows at {}{}{}",texture.editorId.empty()?"(no EditorID)":texture.editorId,
            texture.path.empty()?"(no texture)":NormalizeTexturePath(texture.path),texture.plugin,texture.local,texture.grassList?"yes":"no",own,
            decided>=0?fmt::format(" (rule '{}', {})",rules.rules[static_cast<std::size_t>(decided)].pattern,LineOf(rules.rules[static_cast<std::size_t>(decided)])):std::string{},shown+areaLog);
    }
    const bool seasonsOn=grassSeasons&&GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll");
    if(!season.variants.empty()||season.files.lines.size()||season.unmatched)
        SKSE::log::info("NMN seasons: in {} ({}) Seasons of Skyrim shows {} landscape textures as others; the grass grows on each as on the one shown, near and far, the whole worldspace "
            "({} of them grow otherwise now): {} from its swap files' {} [LandTextures] lines ({} files{}{}), {} of them marked live so far; {} more marked live that the lines do not give{}{}",
            kSeasonNames[static_cast<std::size_t>(season.season)],seasonSource,season.variants.size(),seasonOther,season.fromLines,season.files.lines.size(),season.files.files,
            season.files.names.empty()?"":": "+season.files.names,
            season.unresolved?fmt::format("; {} lines not found, the first {}",season.unresolved,season.firstUnresolved):std::string{},season.confirmed,season.marked,
            season.shared?fmt::format(" ({} shared by several landscape textures: the first the game loaded taken)",season.shared):std::string{},
            season.unmatched?fmt::format("; {} marked with a texture set no landscape texture has, growing as their own",season.unmatched):std::string{});
    else if(!groundSeasonMarks.shown.empty())SKSE::log::info("NMN seasons: Seasons of Skyrim shows no landscape texture as another now ({}); the grass grows on each as its own",seasonsOn?seasonSource:std::string{"NMN_GrassSeasons=0"});
    if(!seasonUnruled.empty()) {
        std::string list;unsigned listed=0;
        for(const auto& [shown,original]:seasonUnruled)if(++listed<=32)list+=fmt::format("{}{} (for {})",list.empty()?"":", ",shown,original);
        SKSE::log::warn("NMN seasons: no grass rule names {} landscape textures shown in {} where their own grow grass, so {}: {}{}; name them in {} to grow grass there",
            seasonUnruled.size(),kSeasonNames[static_cast<std::size_t>(season.season)],rules.grassListsGrow?"their grass lists decide":"no grass grows on them (NMN_GrassListsGrow=0)",
            list,seasonUnruled.size()>32?", ...":"",PathText(rulesFile));
    }
    groundSeason=season.season;groundSeasonMarks=season.marks;nextGroundSeasonCheck=std::chrono::steady_clock::now()+std::chrono::milliseconds(500);
    decltype(MixPatches::plants) plantSpecies;
    if(rules.grassUnderPlants)for(std::size_t i=0;i+1<kMaxSpecies&&i<speciesLooks.size();++i)if(speciesLooks[i].loaded&&speciesLooks[i].plant)plantSpecies.set(i+1);
    table->mixes=mixes;table->patches={rules.patchUnits,rules.scatter,plantSpecies};table->meshEdge=rules.meshEdgeUnits;table->meshLeastUp=std::cos(rules.meshMaxSlope*0.017453293f);
    meshRuleNames.clear();meshRuleDensity.clear();
    for(const auto& rule:rules.meshRules) {meshRuleNames.push_back(fmt::format("rule '{}', {}",rule.pattern,LineOf(rule)));meshRuleDensity.push_back(rule.density);}
    meshRulesWritten=meshTable.size();meshRulesFollowed=0;
    std::size_t followDropped=0;
    for(const auto& [name,ground]:followed) {
        if(meshTable.size()>=GrassRules::kMaxMeshRules) {++followDropped;continue;}
        meshTable.push_back({name,ground.density,ground.mix,false,ground.areas});++meshRulesFollowed;
        meshRuleNames.push_back(fmt::format("as the ground '{}'",ground.editorId.empty()?name:ground.editorId));meshRuleDensity.push_back(ground.density);
    }
    if(followDropped)SKSE::log::warn("NMN mesh rules: {} landscape textures not followed onto meshes (254 mesh rules at most, written ones first)",followDropped);
    std::size_t snowRules=0,snowDropped=0;
    if(seasonsOn)for(const auto& [name,ground]:snowFollowed) {
        if(meshTable.size()>=GrassRules::kMaxMeshRules) {++snowDropped;continue;}
        meshTable.push_back({name,ground.density,ground.mix,true,ground.areas});++snowRules;
        meshRuleNames.push_back(fmt::format("under Seasons of Skyrim's snow, as the ground '{}' in {}",ground.editorId,kSeasonNames[static_cast<std::size_t>(season.season)]));meshRuleDensity.push_back(ground.density);
    }
    std::string snowMaterialNames;
    if(seasonsOn&&handler)for(auto* material:handler->GetFormArray<RE::BGSMaterialObject>()) {
        const auto* file=material?material->GetFile(0):nullptr;
        if(!file||LowerText(file->GetFilename())!="snowoverskyrim.esp")continue;
        table->seasonsMaterials.push_back(material);
        const char* editorId=material->GetFormEditorID();
        snowMaterialNames+=fmt::format("{}{}",snowMaterialNames.empty()?"":", ",editorId&&*editorId?std::string{editorId}:fmt::format("{:08X}",material->GetFormID()));
    }
    table->seasonsWinter=seasonsOn&&season.season==Season::Winter;
    if(table->seasonsWinter&&seasonSettings)table->seasonsSnowWorlds=seasonSettings->sections[static_cast<std::size_t>(Season::Winter)].worldspaces;
    if(seasonsOn)SKSE::log::info("NMN seasons: meshes follow Seasons of Skyrim too: a texture set it swaps gives its season's texture, and a mesh under its snow grows grass only as its "
        "ground's season variant does ({} followed grounds shown as one that grows{}). Under its snow: an object tagged SOS_SNOW_SHADER (its single pass) or whose base holds one of "
        "SnowOverSkyrim.esp's directional materials ({}); and {}",
        snowRules,snowDropped?fmt::format("; {} left out, 254 mesh rules at most",snowDropped):std::string{},snowMaterialNames.empty()?std::string{"none found"}:snowMaterialNames,
        table->seasonsWinter?fmt::format("in winter, {}, the shapes that show snow (multipass, projected) on a static it snows "
            "(no snow, sky or tree LOD object, no snow or ice material of its own, a model off its skipped paths)",
            table->seasonsSnowWorlds.empty()?std::string{"in every worldspace"}:fmt::format("in the {} worldspaces its [Winter] section lists",table->seasonsSnowWorlds.size())):
            std::string{"no more out of winter"});
    table->meshes=std::move(meshTable);table->listMeshTextures=rules.logMeshTextures;table->seasons=seasonsOn;
    table->cityMeshesOnly=rules.cityMeshesOnly;table->meshBlacklist=rules.meshBlacklist;
    if(!rules.meshBlacklist.empty()) {
        std::string list;for(const auto& entry:rules.meshBlacklist)list+=fmt::format("{}'{}' ({})",list.empty()?"":", ",entry.pattern,LineOf(entry));
        SKSE::log::info("NMN mesh blacklist: {} lines ([NMN_MeshBlacklist]): {}; the objects they name grow no grass on their tops, whatever their textures, and still hide the ground under them",
            rules.meshBlacklist.size(),list);
    }
    SKSE::log::info("NMN city worldspaces: {}",rules.cityMeshesOnly?"in a city's own worldspace (Whiterun, Solitude, Markarth, Riften, Windhelm) the land grows no grass, near or far; only meshes do, by the mesh rules (NMN_CityMeshesOnly=1)":
        "the land grows grass in cities' own worldspaces as anywhere (NMN_CityMeshesOnly=0)");
    listMeshTextures=rules.logMeshTextures;
    farMixes=std::make_shared<const MixTable>(std::move(mixes));farPatches=table->patches;
    table->areaWorlds=BuildAreaWorlds(rules);farAreaWorlds=table->areaWorlds;
    areaTitles.clear();for(const auto& area:rules.areas)areaTitles.push_back(area.title);
    areasHere=~std::uint64_t{};
    SetGroundDensity(std::move(table));
    SKSE::log::info("NMN grass rules: {}; {} landscape textures ({} without an EditorID), {} with grass lists; {} decided by a rule; grass grows on {} ({} thinned); ground no rule names grows {}; built in {:.1f} ms",
        (rulesFound?fmt::format("{} rules from {}",rules.rules.size(),PathText(rulesFile)):fmt::format("no rules file ({}), so grass grows where the game's grass lists say",PathText(rulesFile)))+
            (areaChoices.empty()?"":" and the areas' own styles"),
        textures,unnamed,lists,ruled,growing,thinned,rules.grassListsGrow?"where its grass list says":"no grass (NMN_GrassListsGrow=0)",
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    for(std::size_t i=0;i<rules.rules.size();++i)
        SKSE::log::info("NMN grass rule {} ({}): '{}' = {}: {} landscape textures{}{}",i+1,LineOf(rules.rules[i]),rules.rules[i].pattern,rules.rules[i].density,matched[i],
            matched[i]?fmt::format(" ({}{})",examples[i],matched[i]>3?", ...":""):std::string{" - matches none: check the name, or set NMN_GrassRulesLog=1 to list every texture"},
            mixText[i].empty()?std::string{}:"; grows "+mixText[i]);
    for(std::size_t a=0;a<rules.areas.size();++a)for(std::size_t i=0;i<rules.areas[a].rules.size();++i) {
        const auto& rule=rules.areas[a].rules[i];
        SKSE::log::info("NMN grass area {} rule {} ({}): '{}' = {}: {} landscape textures{}{}",a+1,i+1,LineOf(rule),rule.pattern,rule.density,areaMatched[a][i],
            areaMatched[a][i]?fmt::format(" ({}{})",areaExamples[a][i],areaMatched[a][i]>3?", ...":""):std::string{" - matches none: check the name, or set NMN_GrassRulesLog=1 to list every texture"},
            areaMixText[a][i].empty()?std::string{}:"; grows "+areaMixText[a][i]);
    }
    if(farMixes->size()>1)SKSE::log::info("NMN grass mixes: {} besides the main look, in drifts about {:.0f} units across, {:.0f}% of clumps straying; {}",farMixes->size()-1,farPatches.units,farPatches.scatter*100,
        farPatches.plants.any()?fmt::format("{} plants grow their mix's grass under them",farPatches.plants.count()):rules.grassUnderPlants?std::string{"no plants"}:std::string{"plants grow alone (NMN_GrassUnderPlants=0)"});
    if(!rules.meshRules.empty()||rules.meshesFollowGround)SKSE::log::info("NMN mesh rules: the grass on a mesh top thins over its last {:.0f} units to the edge (NMN_MeshEdgeFalloffUnits)",rules.meshEdgeUnits);
    if(meshRulesWritten||meshRulesFollowed||rules.logMeshTextures)
        SKSE::log::info("NMN mesh rules: {} written ([NMN_MeshRules]), {} landscape textures followed onto meshes{}; grass grows on the tops of loaded meshes whose diffuse texture they name, no steeper than {:.0f} degrees (NMN_MeshMaxSlope; tops past 45 grow more blades a clump, as thick as a 45-degree slope), within the generated range{}",
            meshRulesWritten,meshRulesFollowed,rules.meshesFollowGround?" (NMN_MeshesFollowGround=1, by file name)":" (NMN_MeshesFollowGround=0)",rules.meshMaxSlope,
            rules.logMeshTextures?"; each texture met on a loaded mesh is listed once (NMN_MeshRulesLog=1)":"");
    for(std::size_t i=0;i<rules.meshRules.size();++i)
        SKSE::log::info("NMN mesh rule {} ({}): '{}' = {}{}",i+1,LineOf(rules.meshRules[i]),rules.meshRules[i].pattern,rules.meshRules[i].density,
            meshMixText[i].empty()?std::string{}:"; grows "+meshMixText[i]);
    if(!rules.meshRules.empty()&&!sceneCaptureMode)
        SKSE::log::warn("NMN mesh rules need the scene capture: NMN_SceneCapture=0 in the INI, so no grass grows on meshes");
    else if(meshRulesFollowed&&!sceneCaptureMode)
        SKSE::log::info("NMN mesh rules: the scene capture is off (NMN_SceneCapture=0), so no grass grows on meshes");
}
std::optional<FarSourceRequest> MakeFarRequest(RE::TESWorldSpace* space) {
    if(!space||loadOrder.empty())return {};
    auto key=[](RE::TESWorldSpace* w)->std::optional<FarWorldKey> {
        auto* file=w?w->GetFile(0):nullptr;if(!file)return {};
        return FarWorldKey{std::string(file->GetFilename()),w->GetLocalFormID()};
    };
    FarSourceRequest request;request.files=loadOrder;request.worldspace=space->GetFormID();
    const auto own=key(space);if(!own)return {};
    request.worlds.push_back(*own);
    using Flag=RE::TESWorldSpace::ParentUseFlag;
    if(space->parentWorld&&space->parentUseFlags.any(Flag::kUseLandData,Flag::kUseLODData))if(const auto parent=key(space->parentWorld))request.worlds.push_back(*parent);
    const auto* waterWorld=space->parentWorld&&space->parentUseFlags.any(Flag::kUseWaterData)?space->parentWorld:space;
    request.defaultWater=waterWorld->defaultWaterHeight;
    request.groundDensity=farGroundDensity;request.groundMix=farGroundMix;request.mixes=farMixes;request.patches=farPatches;
    if(const auto it=farAreaWorlds.find(space->GetFormID());it!=farAreaWorlds.end()) {request.areas=farAreaRules;request.areaShapes=it->second;}
    request.hasDefaultWater=std::isfinite(request.defaultWater)&&std::abs(request.defaultWater)<4000000;
    return request;
}
bool ReadEye(View& v,std::uint32_t eye) {
    auto* state=RE::BSGraphics::RendererShadowState::GetSingleton();
    if(!state)return false;
    auto fill=[&](auto& rt) {
        const auto data=rt.cameraData.getEye(eye);const auto adjust=rt.posAdjust.getEye(eye);
        static_assert(sizeof(data.viewMat)==sizeof(v.view));static_assert(sizeof(data.projMat)==sizeof(v.projection));
        std::memcpy(v.view.data(),&data.viewMat,sizeof(v.view));std::memcpy(v.projection.data(),&data.projMat,sizeof(v.projection));
        static_assert(sizeof(data.viewProjMatrixUnjittered)==sizeof(v.viewProjNow)&&sizeof(data.previousViewProjMatrixUnjittered)==sizeof(v.viewProjPrev));
        std::memcpy(v.viewProjNow.data(),&data.viewProjMatrixUnjittered,sizeof(v.viewProjNow));
        std::memcpy(v.viewProjPrev.data(),&data.previousViewProjMatrixUnjittered,sizeof(v.viewProjPrev));
        const auto previous=rt.previousPosAdjust.getEye(eye);v.previousAdjust={previous.x,previous.y,previous.z};
        v.adjust={adjust.x,adjust.y,adjust.z};
    };
    if(REL::Module::IsVR())fill(state->GetVRRuntimeData());else fill(state->GetRuntimeData());
    return true;
}
Camera ReadEyes(const View& first) {
    Camera result;
    View left=first,right=first;
    if(!ReadEye(right,1))return result;
    bool finite=Valid(right.adjust)&&Valid(right.previousAdjust)&&Valid(left.previousAdjust);
    for(float x:right.view)finite=finite&&std::isfinite(x);
    for(float x:right.projection)finite=finite&&std::isfinite(x);
    if(!finite)return result;
    Stereo::ShareAdjust(right,left);
    if(!Stereo::Combine(left,right,result.view))return result;
    left.position=right.position=result.view.position;
    result.view.cull=true;result.eyes=2;result.eye={left,right};result.valid=true;
    return result;
}
Camera ReadCamera() {
    Camera result;
    auto* root=RE::Main::WorldRootCamera();
    auto& v=result.view;
    if(!root||!ReadEye(v,0))return result;
    const auto adjust=v.adjust;
    const auto p=root->world.translate;v.position={p.x,p.y,p.z};
    if(REL::Module::IsVR()) {
        bool finite=Valid(v.adjust)&&Valid(v.position)&&std::abs(v.projection[11])>0.5f;
        for(float x:v.view)finite=finite&&std::isfinite(x);
        for(float x:v.projection)finite=finite&&std::isfinite(x);
        return finite?ReadEyes(v):result;
    }
    const auto& r=root->world.rotate.entry;const auto& f=root->GetRuntimeData2().viewFrustum;
    const float delta=(p.x-adjust.x)*(p.x-adjust.x)+(p.y-adjust.y)*(p.y-adjust.y)+(p.z-adjust.z)*(p.z-adjust.z);
    const float facing=v.view[2]*r[0][0]+v.view[6]*r[1][0]+v.view[10]*r[2][0];
    result.valid=Valid(v.adjust)&&Valid(v.position)&&delta<=16&&facing>0.9995f&&std::abs(v.projection[11])>0.5f&&std::abs(v.projection[0]*(f.fRight-f.fLeft)*0.5f-1)<0.02f;
    for(float x:v.view) result.valid=result.valid&&std::isfinite(x);
    for(float x:v.projection) result.valid=result.valid&&std::isfinite(x);
    v.cull=true;return result;
}
std::optional<bool> gameTestsReversed;
DepthWay DepthFor(ID3D11DeviceContext* context,const View& view) {
    const bool values=view.projection[10]<0;
    auto* state=RE::BSGraphics::RendererShadowState::GetSingleton();
    if(values&&state&&context) {
        using Mode=RE::BSGraphics::DepthStencilDepthMode;
        const bool vr=REL::Module::IsVR();
        const auto mode=vr?state->GetVRRuntimeData().depthStencilDepthMode:state->GetRuntimeData().depthStencilDepthMode;
        const bool settled=vr?state->GetVRRuntimeData().stateUpdateFlags.none(RE::BSGraphics::ShaderFlags::DIRTY_DEPTH_MODE):state->GetRuntimeData().stateUpdateFlags.none(RE::BSGraphics::ShaderFlags::DIRTY_DEPTH_MODE);
        ID3D11DepthStencilState* bound=nullptr;UINT reference=0;
        if((mode==Mode::kTest||mode==Mode::kTestWrite)&&settled)
            context->OMGetDepthStencilState(&bound,&reference);
        if(bound) {
            D3D11_DEPTH_STENCIL_DESC d{};bound->GetDesc(&d);bound->Release();
            std::optional<bool> asked;
            if(d.DepthEnable) {
                if(d.DepthFunc==D3D11_COMPARISON_LESS||d.DepthFunc==D3D11_COMPARISON_LESS_EQUAL)asked=false;
                else if(d.DepthFunc==D3D11_COMPARISON_GREATER||d.DepthFunc==D3D11_COMPARISON_GREATER_EQUAL)asked=true;
            }
            if(asked&&asked!=gameTestsReversed) {
                gameTestsReversed=asked;
                SKSE::log::info("NMN depth: the camera's matrix runs reversed (m22 {:.6f}, m32 {:.3f}); the game asks for {} depth tests (its state's test {}), so the grass and trees ask {}{}",
                    view.projection[10],view.projection[14],*asked?"reversed":"forward",static_cast<int>(d.DepthFunc),*asked?"reversed":"forward",
                    *asked?"":" and the renderer flips them (Bottled Shaders' Reverse Z)");
            }
        }
    }
    return {values,values&&gameTestsReversed.value_or(true)};
}
void HideGameTreeLod(bool hide) {
    if(hide==gameTreesHidden)return;
    auto* setting=RE::GetINISetting("fTreeLoadDistance:TerrainManager");
    if(!setting||setting->GetType()!=RE::Setting::Type::kFloat)return;
    if(hide) {gameTreeDistance=setting->data.f;setting->data.f=0;}
    else setting->data.f=gameTreeDistance;
    gameTreesHidden=hide;
    if(hide&&!gameTreesLogged) {
        gameTreesLogged=true;
        SKSE::log::info("NMN tree cards: the game's billboard tree LOD hidden while the cards draw (fTreeLoadDistance {:.0f} -> 0{}; NMN_HideGameTreeLOD=0 keeps it)",
            gameTreeDistance,gameTreeDistance<=0?", already off in SkyrimPrefs.ini":"");
    }
}
Season TreeCardSeason(std::uint64_t world,std::string& why) {
    if(!treeCardSeasons) {why="NMN_TreeCardSeasons=0";return Season::None;}
    const auto season=SeasonsOfSkyrimSeason(seasonSource);
    if(season==Season::None) {why=seasonSource;return Season::None;}
    auto* space=RE::TESForm::LookupByID<RE::TESWorldSpace>(static_cast<RE::FormID>(world));
    const char* id=space?space->GetFormEditorID():nullptr;
    if(!SeasonSwapsTrees(*seasonSettings,season,id?id:"")) {why=fmt::format("its {} swaps no trees in {}",kSeasonNames[static_cast<std::size_t>(season)],id&&*id?id:"this worldspace");return Season::None;}
    why.clear();return season;
}
void ApplyTreeSeason(Season season,const std::string& why) {
    const SeasonTreeSwaps* swaps=nullptr;
    if(season!=Season::None) {
        auto it=seasonSwaps.find(season);
        if(it==seasonSwaps.end())it=seasonSwaps.emplace(season,ReadSeasonTreeSwaps(season,*seasonSettings)).first;
        swaps=&it->second;
    }
    auto types=treeForestOwn;unsigned swappedTypes=0,swappedTrees=0;
    if(swaps)for(std::size_t i=0;i<types.size()&&i<treeForestForms.size()&&i<treeForest.types.size();++i) {
        if(!treeForestForms[i])continue;
        const auto it=swaps->variants.find(treeForestForms[i]);if(it==swaps->variants.end())continue;
        types[i].model=it->second.model;types[i].editorId=it->second.editorId;std::copy(std::begin(it->second.bounds),std::end(it->second.bounds),types[i].bounds);
        ++swappedTypes;swappedTrees+=treeForest.types[i].refs;
    }
    treeForestModels.clear();treeForestTall.clear();
    for(const auto& t:types) {treeForestModels.push_back(t.model);treeForestTall.push_back(t.bounds[5]>=treeCardMinHeight);}
    unsigned tall=0,placed=0,added=0;
    for(auto& u:ModelUses(treeForest,types)) {
        if(u.bounds[5]<treeCardMinHeight)continue;
        ++tall;placed+=u.refs;
        if(treeCardAsked.insert(u.model).second) {treeCardModels.push_back(std::move(u));++added;}
    }
    const auto name=kSeasonNames[static_cast<std::size_t>(season)];
    if(!swaps)SKSE::log::info("NMN seasons: worldspace {:08X}'s tree cards show each tree's own model ({})",treeForestWorld,why);
    else SKSE::log::info("NMN seasons: worldspace {:08X} in {} (Seasons of Skyrim: {}): {} tree swaps read from {} files ({}{}){}{}{}{}; {} of its {} tree types swapped ({} placed trees)",
        treeForestWorld,name,seasonSource,swaps->lines,swaps->files,swaps->names.empty()?"none":swaps->names,swaps->autoWinter?"; its own winter formswap first":"",
        swaps->unresolved?fmt::format("; {} whose forms were not found (EditorIDs need powerofthree's Tweaks), the first {}",swaps->unresolved,swaps->firstUnresolved):std::string{},
        swaps->notTrees?fmt::format("; {} whose variant is not a tree with a model",swaps->notTrees):std::string{},
        swaps->replaced?fmt::format("; {} replaced by a later file",swaps->replaced):std::string{},
        swaps->bad?fmt::format("; {} lines without both sides",swaps->bad):std::string{},
        swappedTypes,types.size(),swappedTrees);
    SKSE::log::info("NMN tree cards (phase 1a): worldspace {:08X}{}: {} models stand for the types at least {:.0f} tall ({} placed trees); {} not yet met this session, {}",
        treeForestWorld,swaps?fmt::format(" in {}",name):std::string{},tall,treeCardMinHeight,placed,added,
        !added?"nothing to bake":treeModelSurvey.Started()&&!treeModelSurvey.Done()?"baked once the model survey is done":
        treeCardBake.Started()&&!treeCardBake.Done()?"baked after the round under way":"baked now");
    treeForestSeason=season;treeForestChanged=true;
}
void PollGroundSeason() {
    const auto now=std::chrono::steady_clock::now();if(now<nextGroundSeasonCheck)return;
    nextGroundSeasonCheck=now+std::chrono::milliseconds(500);
    if(!grassSeasons||!GetModuleHandleW(L"po3_SeasonsOfSkyrim.dll"))return;
    std::string source;const auto season=SeasonsOfSkyrimSeason(source);
    std::string why;
    if(season!=groundSeason)why=fmt::format("its season is now {} ({}), the table's {}",kSeasonNames[static_cast<std::size_t>(season)],source,kSeasonNames[static_cast<std::size_t>(groundSeason)]);
    else if(const auto change=ChangedSeasonMark(groundSeasonMarks,GroundSeasonPairs());change.rebuild)
        why=fmt::format("{} landscape texture {:08X} with texture set {:08X}, which the table {}",change.gone?"it no longer marks":"it marked",change.mark>>32,change.mark&0xFFFFFFFFu,change.gone?"followed":"does not show");
    if(why.empty())return;
    if(season!=groundSeason) {pollNow=true;PollSettings();if(season==groundSeason)return;}
    SKSE::log::info("NMN seasons: {}; the grass rules' table built again and the grass placed again",why);
    BuildGroundTable();
    ResetPlacement(true,false,true);
}
void GatherBlood(float step) {
    static std::vector<Wounds::Wound> wounds;static std::vector<Wounds::Death> deaths;
    Wounds::Take(wounds,deaths);
    for(const auto& line:Wounds::TakeLines())SKSE::log::info("NMN blood: {}",line);
    auto* tes=RE::TES::GetSingleton();if(!tes)return;
    const float more=std::sqrt(bloodAmount);
    auto land=[&](float x,float y,float z,float& out){return GroundUnder(x,y,z,out);};
    auto inReach=[&](const RE::NiPoint3& at){return std::max(std::abs(at.x-center.x),std::abs(at.y-center.y))<0.5f*Marks::kBloodSpan;};
    auto add=[&](Marks::Spatter s){s.space=marksSpace;bloodStore.Add(s,bloodWash,bloodDry);};
    for(const auto& w:wounds) {
        if(!inReach(w.at)) {++bloodCounts.tooFar;continue;}
        float z{};if(!land(w.at.x,w.at.y,w.feet,z)||w.feet-z>160||w.feet-z<-96) {++bloodCounts.offGround;continue;}
        Marks::Spatter s;s.x=w.at.x;s.y=w.at.y;s.dx=w.direction.x;s.dy=w.direction.y;s.seed=w.seed;
        s.reach=90*std::sqrt(w.share*w.size)*more;s.strength=std::min((0.6f+0.4f*w.share)*more,1.0f);
        add(s);++bloodCounts.spatters;
    }
    for(const auto& d:deaths)if(dyingPools.size()<64)dyingPools.push_back({d.body,d.size,0,0,d.seed});
    constexpr float when[]{1.2f,4,9},reach[]{22,32,42};
    std::erase_if(dyingPools,[&](DyingPool& pool) {
        pool.age+=step;
        if(pool.age<when[pool.next])return false;
        const auto body=pool.body.get();
        if(!body||body->IsDisabled()||body->IsDeleted()||!body->Is3DLoaded())return true;
        const auto at=Wounds::Torso(body.get());float z{};
        if(!inReach(at))++bloodCounts.tooFar;
        else if(!land(at.x,at.y,at.z,z)||at.z-z>60+40*pool.size||at.z-z<-96)++bloodCounts.offGround;
        else {
            Marks::Spatter s;s.x=at.x;s.y=at.y;s.seed=pool.seed;s.reach=reach[pool.next]*std::sqrt(pool.size)*more;s.strength=std::min(more,1.0f);
            add(s);++bloodCounts.pools;
        }
        return ++pool.next>=static_cast<int>(std::size(when));
    });
}
void Update() {
    frameStats.Tick();
    PollSettings();
    NearTrees::Update(hideNearTrees);
    if(!enabled&&!treeCardsOn&&!treeSurveyOn) {active=false;before={};HideGameTreeLod(false);return;}
    auto* player=RE::PlayerCharacter::GetSingleton();auto* ui=RE::UI::GetSingleton();
    auto* cell=player?player->GetParentCell():nullptr;auto* space=player?player->GetWorldspace():nullptr;
    const bool mainMenu=ui&&ui->IsMenuOpen(RE::MainMenu::MENU_NAME);
    const bool settingsMenu=mainMenu||(ui&&ui->IsMenuOpen(RE::JournalMenu::MENU_NAME));
    HideGameTreeLod(hideGameTreeLod&&treeCardsOn&&!treeCardDrawFailed&&!treeCardPlaces.empty()&&treeForestWorld==scene&&!settingsMenu);
    if(loading||mainMenu||!cell||cell->IsInteriorCell()||!space) {if(active)Reset();return;}
    const auto p=player->GetPosition();const Vec3 next{p.x,p.y,p.z};
    if(!Valid(next)) {Reset();return;}
    const auto id=static_cast<std::uint64_t>(space->GetFormID());
    const bool teleport=active&&((next.x-center.x)*(next.x-center.x)+(next.y-center.y)*(next.y-center.y)>limits.farEnd*limits.farEnd);
    if(scene!=id||teleport) {Reset();scene=id;world.Reset(id);meshWorld.Reset(id);SKSE::log::info("NMN scene reset: worldspace {:08X}, teleport {}{}",id,teleport,CityMeshesOnly(id)?"; a city's own: grass on meshes only, no far grass (NMN_CityMeshesOnly)":"");}
    center=next;active=true;
    if(enabled) {PollGroundSeason();PollAreasHere(id,next.x,next.y);}
    if(activeSince<0)activeSince=simulationTime;
    if(meshPlantSurvey&&!modelSurvey.Started()&&simulationTime-activeSince>=10&&!grassSurvey.types.empty()) {
        auto folder=SKSE::log::log_directory();auto models=SurveyModels(grassSurvey);
        SKSE::log::info("NMN mesh plants: surveying {} models through the game, one every 0.1 s",models.size());
        modelSurvey.Start(std::move(models),0.1,folder?*folder/"NMN_GrassSystem_GrassModels.csv":std::filesystem::path("NMN_GrassSystem_GrassModels.csv"));
    }
    if((treeSurveyOn||treeCardsOn)&&treeSurveyWorld!=scene&&simulationTime-activeSince>=10&&!treeSurvey.Busy())
        if(auto request=MakeFarRequest(space)) {
            treeSurveyWorld=scene;
            SKSE::log::info("NMN trees (phase 0): reading worldspace {:08X}'s trees from {} plugins",scene,request->files.size());
            treeSurvey.Start(std::move(*request));
        }
    if(auto trees=treeSurvey.Take()) {
        const auto folder=SKSE::log::log_directory();
        auto file=[&](const char* name){return folder?*folder/name:std::filesystem::path(name);};
        std::vector<std::string> typeModels;
        std::vector<std::uint32_t> typeForms;
        auto uses=LogTreeSurvey(*trees,loadOrder,center,ReadGameTrees(),file("NMN_GrassSystem_TreeTypes.csv"),&typeModels,&typeForms);
        if(treeSurveyOn&&!treeModelSurvey.Started()&&!uses.empty()) {
            std::vector<std::string> models;for(const auto& u:uses)models.push_back(u.model);
            SKSE::log::info("NMN trees: surveying {} tree models through the game on its main thread, one every 0.25 s",models.size());
            treeModelSurvey.Start(std::move(models),0.25,file("NMN_GrassSystem_TreeModels.csv"),true);
        }
        if(treeCardsOn&&trees->ok) {
            treeForest=std::move(trees->trees);treeForestWorld=treeSurveyWorld;treeForestForms=std::move(typeForms);
            treeForestOwn.assign(treeForest.types.size(),{});
            for(std::size_t i=0;i<treeForest.types.size();++i) {
                auto& t=treeForestOwn[i];const auto& type=treeForest.types[i];
                if(i<typeModels.size())t.model=typeModels[i];
                t.editorId=type.editorId;std::copy(std::begin(type.bounds),std::end(type.bounds),t.bounds);
            }
            std::string why;const auto season=TreeCardSeason(treeForestWorld,why);ApplyTreeSeason(season,why);
            nextSeasonCheck=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        }
    }
    if(treeCardsOn&&!treeForestOwn.empty()&&std::chrono::steady_clock::now()>=nextSeasonCheck) {
        nextSeasonCheck=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        std::string why;const auto season=TreeCardSeason(treeForestWorld,why);
        if(season!=treeForestSeason)ApplyTreeSeason(season,why);
    }
    treeModelSurvey.Step();
    if(!treeCardModels.empty()&&(!treeCardBake.Started()||treeCardBake.Done())&&(!treeModelSurvey.Started()||treeModelSurvey.Done())) {
        const auto folder=SKSE::log::log_directory();
        const auto cards=(folder?*folder:std::filesystem::path{})/"NMN_GrassSystem_TreeCards";
        CardLayout layout;layout.cellHeight=static_cast<unsigned>(treeCardCell);layout.cellWidth=layout.cellHeight/2;layout.views=static_cast<unsigned>(treeCardViews);
        layout.above=static_cast<unsigned>(treeCardViewsAbove);layout.aboveAngle=treeCardAboveAngle;
        const CardSizing sizing{static_cast<unsigned>(treeCardCell),static_cast<unsigned>(treeCardCellMin),treeCardTexelUnits};
        const auto count=treeCardModels.size();
        treeCardBake.Start(std::move(treeCardModels),layout,sizing,0.25,cards,treeCardReuse,treeCrownsOn?treeCrownTexture:0u);
        treeCardModels.clear();treeCardsLogged=false;
        const auto& used=treeCardBake.Layout();const auto& sized=treeCardBake.Sizing();
        const bool later=used.cellHeight!=layout.cellHeight||used.views!=layout.views||used.above!=layout.above||used.aboveAngle!=layout.aboveAngle||
            sized.least!=sizing.least||sized.texelUnits!=sizing.texelUnits;
        SKSE::log::info("NMN tree cards: baking {} models (round {} this session) on the game's main thread, one every 0.25 s, into {} ({} views a card{}, {}; {}x{} samples a texel){}{}{}",
            count,treeCardBake.Round(),treeCardBake.Folder().string(),used.views,
            used.above?fmt::format(" and {} from {:g} degrees above",used.above,used.aboveAngle):std::string(" (none from above)"),
            sized.texelUnits>0?fmt::format("each model's cell {} to {} texels tall, a texel about {:g} units",sized.least,sized.most,sized.texelUnits):fmt::format("every cell {} texels tall",sized.most),
            used.supersample,used.supersample,
            treeCardReuse?"; the cards of an earlier session are kept":"; every card baked again (NMN_TreeCardRebake)",
            treeCardBake.CrownTextureSize()?fmt::format("; each model's crown kept with its textures, at most {} texels a side",treeCardBake.CrownTextureSize()):std::string("; no crowns (NMN_TreeCrowns=0)"),
            later?"; NMN_TreeCardCell, NMN_TreeCardCellMin, NMN_TreeCardTexelUnits, NMN_TreeCardViews and the views above changes wait for the next session":"");
    }
    treeCardBake.Step();
    if(treeCardsOn&&treeCardBake.Done()&&treeCardLoadedRound!=treeCardBake.Round()) {
        treeCardLoadedRound=treeCardBake.Round();
        treeCardLoader.Start(treeCardBake.Cards(),treeCardBake.Layout(),treeCardBake.Folder(),treeCardHalfNormals?1u:0u,treeCardBake.CrownTextureSize());
    }
    if(auto read=treeCardLoader.Take()) {
        treeCardPlaces.clear();for(std::size_t i=0;i<read->models.size()&&i<read->places.size();++i)treeCardPlaces.emplace(read->models[i],read->places[i]);
        SKSE::log::info("NMN tree cards: {} cards read in {:.0f} ms ({:.1f} MiB){}{}",read->models.size(),read->milliseconds,read->Bytes()/1048576.0,
            read->skipped?fmt::format("; {} skipped, the first {}",read->skipped,read->firstSkipped):std::string{},
            treeCardBake.CrownTextureSize()?fmt::format("; {} crowns ({:.1f} MiB with {} textures){}",read->crowned,read->crownBytes/1048576.0,read->crownTextures,
                read->crownless?fmt::format(", {} without one, the first {}",read->crownless,read->firstCrownless):std::string{}):std::string{});
        treeCardsPending=std::move(read);treeForestChanged=true;
    }
    if(treeForestChanged&&!treeCardPlaces.empty()) {
        std::vector<std::string> drawn=treeForestModels;unsigned waiting=0;
        for(std::size_t i=0;i<drawn.size()&&i<treeForestOwn.size();++i)
            if(drawn[i]!=treeForestOwn[i].model&&!treeCardPlaces.contains(drawn[i])&&i<treeForestTall.size()&&treeForestTall[i]) {drawn[i]=treeForestOwn[i].model;++waiting;}
        unsigned without=0;auto instances=PlaceTreeCards(treeForest,drawn,treeCardPlaces,without);
        SKSE::log::info("NMN tree cards: {} placed trees of worldspace {:08X} drawn as cards past the loaded cells; {} without a card (shorter than NMN_TreeCardMinHeight, or not baked){}",
            instances.size(),treeForestWorld,without,waiting?fmt::format("; {} swapped types show their own card until their {} card is baked",waiting,kSeasonNames[static_cast<std::size_t>(treeForestSeason)]):std::string{});
        treeCrownTreesPending=PrepareCrownTrees(instances);
        treeInstancesPending=std::move(instances);treeInstancesPendingWorld=treeForestWorld;treeForestChanged=false;
        if(!treeTurnLogged) {treeTurnLogged=true;LogTreeTurn(center);}
    }
    if(farGrass&&enabled&&!CityMeshesOnly(scene))UpdateFarRegion(center,scene,[space]{return MakeFarRequest(space);},FarLimits(),farGroundMode>0);
    if(auto ready=TakeFarPublication())farPending=std::move(ready);
    if(auto map=TakeFarGround())farGroundPending=std::move(map);
    if(diagnostic&&enabled&&world.RootCount()==0) {
        std::vector<Root> roots;
        const float x=std::floor(center.x/2048)*2048,y=std::floor(center.y/2048)*2048;
        for(unsigned i=0;i<64;++i)for(unsigned j=0;j<64;++j) {
            Vec3 anchor{x+i*32,y+j*32,center.z-5};roots.push_back({anchor,PositionSeed(anchor)});
        }
        world.Insert(scene,roots,center);
        SKSE::log::warn("NMN diagnostic plane generated at Z {}; this is not terrain sampling",center.z-5);
    }
    const auto evictStart=std::chrono::steady_clock::now();world.Evict(center);
    evictLastMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-evictStart).count();evictWorstMs=std::max(evictWorstMs,evictLastMs);
    densityLastMs=0;
    densityDomainLastMs=0;
    if(enabled&&generateDensity&&!diagnostic&&(!ui||!ui->GameIsPaused())) {
        const auto started=std::chrono::steady_clock::now();
        if(nextTerrainRefresh<0||simulationTime>=nextTerrainRefresh) {
            const auto domainStart=std::chrono::steady_clock::now();
            terrainDomain=LoadedTerrainTiles(center,densitySettings.range,scene,limits);nextTerrainRefresh=simulationTime+0.5f;
            densityDomainLastMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-domainStart).count();
        }
        if(const auto moved=sceneCapture.TakeChanged();!moved.empty()) {
            const auto regrowStart=std::chrono::steady_clock::now();
            for(const auto& blocks:moved)editedLand.blocks+=blocks.changed.count();
            editedLand.cells+=moved.size();
            for(const auto& regrown:{density.Regrow(world,moved),meshDensity.Regrow(meshWorld,moved)}) {editedLand.removed+=regrown.removed;editedLand.reopened+=regrown.reopened;}
            editedLand.worstMs=std::max(editedLand.worstMs,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-regrowStart).count());
        }
        const auto mode=sceneCaptureMode==1?CaptureMode::Answer:sceneCaptureMode==2?CaptureMode::Compare:CaptureMode::Off;
        if(meshPlantsOn&&!grassSurvey.types.empty()) {
            const auto meshStats=meshDensity.Update(meshWorld,terrainDomain,center,simulationTime,meshSettings,[&](Vec3 p){
                auto sample=SampleMeshPlant(p,scene,grassSurvey,meshPlantShare,&sceneTops);
                if(sample.status==GroundStatus::Valid&&sample.species<meshWanted.size())meshWanted[sample.species]=1;
                return sample;
            });
            meshWindow.probes+=meshStats.attempted;meshWindow.accepted+=meshStats.accepted;
        }
        const auto stats=density.Update(world,terrainDomain,center,simulationTime,densitySettings,[&](Vec3 p){return SampleDensityGround(p,scene,densitySettings.edgeWidth,&sceneTops,mode,&captureClear,&captureAnswers,&captureCompare);});
        densityPeakTrimMs=std::max(densityPeakTrimMs,stats.timing.trimMs);
        densityPeakReclaimMs=std::max(densityPeakReclaimMs,stats.timing.reclaimMs);
        densityPeakInsertMs=std::max(densityPeakInsertMs,stats.timing.insertMs);
        densityLastMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        if(densityLastMs>densityWorstMs) {
            densityWorstMs=densityLastMs;densityWorstTiming=stats.timing;densityWorstDomainMs=densityDomainLastMs;
            densityWorstProbes=stats.attempted;densityWorstAccepted=stats.accepted;densityWorstRetired=stats.retired;densityWorstReclaimed=stats.reclaimed;densityWorstMaskCells=stats.maskCells;
        }
        densityAttempts+=stats.attempted;densityAccepted+=stats.accepted;densityEdgeFaded+=stats.edgeFaded;densityRejected+=stats.rejected;densityUnavailable+=stats.unavailable;densityRetired+=stats.retired;densityReclaimed+=stats.reclaimed;densityRetireLimitHits+=stats.retireLimitHits;densityTrimScanLimitHits+=stats.trimScanLimitHits;densityCapped=stats.capped;
        densityScanned+=stats.scanned;densityPassedThrough+=stats.passedThrough;densityDeferred+=stats.deferred;densityRecalled+=stats.recalled;densityRechecked+=stats.rechecked;densityRetried+=stats.retried;densityRetrying=stats.retrying;
        densityRays+=stats.rays;densityRayless+=stats.rayless;densityMeshProbes+=stats.meshProbes;densityMeshAccepted+=stats.meshAccepted;
        popWindow.within1000+=stats.newWithin1000;popWindow.within2500+=stats.newWithin2500;popWindow.within5000+=stats.newWithin5000;popWindow.fadingIn+=stats.newFadingIn;++popWindow.updates;popWindow.cappedUpdates+=stats.capped?1u:0u;
        popWindow.probes+=stats.attempted;popWindow.probeMs+=stats.timing.walkMs-stats.timing.reclaimMs;popWindow.rayMs+=stats.rayMs;popWindow.recheckMs+=stats.timing.recheckMs;
        if(stats.catchingUp) {++popWindow.catchUpUpdates;popWindow.catchUpProbes+=stats.attempted;popWindow.catchUpWorstMs=std::max(popWindow.catchUpWorstMs,stats.timing.totalMs);}
        popWindow.catchUpStarts+=stats.catchUpStarted?1u:0u;
        if(stats.nearestNew>=0&&(popWindow.nearest<0||stats.nearestNew<popWindow.nearest))popWindow.nearest=stats.nearestNew;
        popWindow.captureWaits+=stats.captureWaits;popWindow.captureWaitSeconds+=stats.captureWaitSeconds;popWindow.captureWaitLongest=std::max(popWindow.captureWaitLongest,stats.captureWaitLongest);popWindow.afterCapture+=stats.newAfterCapture;
        if(stats.captureWaitNearest>=0&&(popWindow.captureWaitNearest<0||stats.captureWaitNearest<popWindow.captureWaitNearest)) {
            popWindow.captureWaitNearest=stats.captureWaitNearest;popWindow.captureWaitNearestFrom=stats.captureWaitNearestFrom;popWindow.captureWaitNearestSeconds=stats.captureWaitNearestSeconds;
        }
        densityWords+=stats.words;densitySkipped+=stats.skipped;densityOutside+=stats.outsideTiles;densityMaskRows+=stats.maskRows;densityMaskCells+=stats.maskCells;
        for(unsigned i=0;i<densityReasons.size();++i)densityReasons[i]+=stats.reasons[i];
        if(stats.filling) {fillProbes+=stats.attempted;fillAccepted+=stats.accepted;}
        if(stats.fillEnded>=0) {
            SKSE::log::info("NMN ground fill after the reset: {} in {:.1f} s; {} probes, {} roots; {} generated roots now (up to {} probes and {} ms an update while it lasted)",
                stats.fillTimedOut?"gave up":"grown",stats.fillEnded,fillProbes,fillAccepted,world.RootCount()-world.NativeCount(),densitySettings.probes*kFillProbeFactor,std::max(densitySettings.milliseconds,densitySettings.fillMilliseconds));
            fillProbes=fillAccepted=0;
        }
    }
    groundLastMs=0;
    if(enabled&&terrainSpread&&rootSpread>0&&(!ui||!ui->GameIsPaused())) {
        const auto started=std::chrono::steady_clock::now();
        const auto stats=world.RefineGround(center,groundRange,groundBudget,simulationTime,[&](const Root& root){return SampleGroundPatch(root,rootSpread,scene,sceneCaptureMode?&sceneTops:nullptr);});
        groundLastMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();groundWorstMs=std::max(groundWorstMs,groundLastMs);
        groundAttempts+=stats.attempted;groundRefined+=stats.refined;groundRejected+=stats.rejected;groundUnavailable+=stats.unavailable;
    }
    CompositeConstants compositeRaw{};std::uint32_t compositeFrame{};FogValues compositeFog;const FogValues* composite=nullptr;
    compositeFogs=false;
    if(auto* graphics=RE::BSGraphics::State::GetSingleton();graphics&&LatestComposite(compositeRaw,compositeFrame)&&
       static_cast<std::int32_t>(graphics->GetFrameCount()-compositeFrame)<kCompositeFresh) {
        compositeFogs=true;if(FogFromComposite(compositeRaw,compositeFog))composite=&compositeFog;
    }
    ReadEnvironment(environment,useSkyLighting,useSkyFog,useGameFog,composite,skyWind,fogReading);
    fogReading.cameraNearFar[0]=compositeRaw.cameraNearFar[0];fogReading.cameraNearFar[1]=compositeRaw.cameraNearFar[1];
    if(const auto now=std::chrono::steady_clock::now();now>=nextFogLog&&(FogDiffers(fogReading.composite,fogLogged.composite)||FogDiffers(fogReading.game,fogLogged.game)||
       FogDiffers(fogReading.weather,fogLogged.weather)||fogReading.used!=fogLogged.used)) {
        nextFogLog=now+std::chrono::seconds(5);fogLogged=fogReading;
        const auto passes=CompositePassCounts();
        const char* by="none (unreadable)";
        if(StageNow()==1&&compositeFogs)by="that pass itself, drawn before it (draw stage 1)";
        else if(!useSkyFog)by="none (NMN_UseSkyFog=0)";
        else if(fogReading.used==FogSource::Composite)by="the game's fog pass";
        else if(fogReading.used==FogSource::Property)by="its fog property (the fog pass not seen lately)";
        else if(fogReading.used==FogSource::Weather)by=useGameFog?"the weather's (the game's unreadable)":"the weather's (NMN_GameFog=0)";
        SKSE::log::info("NMN fog: the game's fog pass: {} (camera near {:.1f}, far {:.0f}; {}passes with fog {}, without {}; {} bytes copied, read back {}, rejected {}, no constants {}); "
            "its fog property: {} (unknowns {:.3f}, {:.3f}); the weather's: {}; the grass and the tree cards fog by {}",
            FogText(fogReading.composite,true),fogReading.cameraNearFar[0],fogReading.cameraNearFar[1],compositeHooked?"":"NOT HOOKED, ",
            passes.fog,passes.plain,passes.bytes,passes.read,passes.rejected,passes.missing,
            FogText(fogReading.game),fogReading.gameUnknown[0],fogReading.gameUnknown[1],FogText(fogReading.weather),by);
    }
    gameLightRead=ReadGameLight(gameLight);
    const bool grassGameLight=grassUsesGameLight&&useSkyLighting&&gameLightRead;
    if(grassGameLight) {
        std::copy_n(gameLight.sun,4,environment.sunlight);
        for(unsigned c=0;c<3;++c)environment.ambient[c]=gameLight.ambient[c][3];
    }
    for(unsigned i=0;i<3;++i)environment.ambient[i]*=ambientStrength;
    SkyShape(environment,skyShading);
    if(grassGameLight)for(unsigned c=0;c<3;++c) {
        for(unsigned axis=0;axis<3;++axis)environment.ambientLight[c][axis]=gameLight.ambient[c][axis]*skyShading*ambientStrength;
        environment.ambientLight[c][3]=gameLight.ambient[c][3]*ambientStrength;
    }
    {
        const float rain=RainShare();float wet=0;
        if(wetnessTest>=0)wet=wetnessTest;
        else if(auto* calendar=RE::Calendar::GetSingleton())wet=wetness.Update(rain,static_cast<double>(calendar->GetCurrentGameTime())*24.0,rainWetness,wetDryHours);
        environment.gloss[2]=wet;
        const int quarter=static_cast<int>(wet*4+0.5f);
        if(quarter!=loggedWet||(rain>0.5f)!=(loggedRain>0.5f)) {
            loggedWet=quarter;loggedRain=rain;
            SKSE::log::info("NMN wetness: {:.2f} (rain {:.2f}{})",wet,rain,wetnessTest>=0?", held by NMN_WetnessTest":"");
        }
    }
    if(gameLightRead) {
        std::copy_n(gameLight.sun,4,treeLight.sun);
        for(unsigned c=0;c<3;++c)std::copy_n(gameLight.ambient[c],4,treeLight.ambient[c]);
    } else {
        std::copy_n(environment.sunlight,4,treeLight.sun);
        for(unsigned c=0;c<3;++c)std::copy_n(environment.ambientLight[c],4,treeLight.ambient[c]);
    }
    if(!lightLogged) {
        lightLogged=true;
        auto rgb=[](float r,float g,float b){return fmt::format("{:.2f} {:.2f} {:.2f}",r,g,b);};
        if(gameLightRead) {
            const auto& g=gameLight;const auto& m=g.ambient;
            std::string sides;const char* names[6]{"+X","-X","+Y","-Y","+Z","-Z"};
            for(unsigned i=0;i<6;++i) {
                const unsigned axis=i/2;const float sign=i%2?-1.0f:1.0f;
                sides+=fmt::format("{}{} {}",i?", ":"",names[i],rgb(m[0][3]+sign*m[0][axis],m[1][3]+sign*m[1][axis],m[2][3]+sign*m[2][axis]));
            }
            SKSE::log::info("NMN light: the game's: sun {} (its light {} by fade {:.2f} and sunlight scale {:.2f}); directional ambient {}; the grass {}, the tree cards' brightness {}{}, {}, crown normal {}, light through the crown {}, own shade {}, {}",
                rgb(g.sun[0],g.sun[1],g.sun[2]),rgb(g.diffuse[0],g.diffuse[1],g.diffuse[2]),g.fade,g.sunlightScale,sides,
                !useSkyLighting?std::string("on fixed light (NMN_UseSkyLighting=0)"):
                grassUsesGameLight?fmt::format("lit by it (NMN_GrassGameLight=1; ambient strength {}, sky shading {})",ambientStrength,skyShading):
                fmt::format("lit by the weather's sun {} and ambient {} (NMN_GrassGameLight=0; ambient strength {} in that, sky shading {})",
                    rgb(environment.sunlight[0],environment.sunlight[1],environment.sunlight[2]),rgb(environment.ambient[0],environment.ambient[1],environment.ambient[2]),ambientStrength,skyShading),
                treeLight.brightness,treeLight.debug?", drawn magenta (NMN_TreeCardDebug)":"",
                treeLight.soft?fmt::format("soft edges, widened below {} pixels",treeLight.minWidth):std::string("hard edges (NMN_TreeCardSoftEdges=0)"),
                treeLight.crown,treeLight.translucency,treeLight.selfShadow,
                !treeLight.parallax?std::string("flat views (NMN_TreeCardParallax=0)"):
                treeLight.pixelDepth?std::string("depth-corrected views, the leaves' own depth"):std::string("depth-corrected views, the quad's depth (NMN_TreeCardPixelDepth=0)"));
        } else SKSE::log::info("NMN light: the game's unreadable; the grass and the tree cards lit by the weather's: sun {}, ambient {} (by the sky's shape)",
            rgb(environment.sunlight[0],environment.sunlight[1],environment.sunlight[2]),rgb(environment.ambient[0],environment.ambient[1],environment.ambient[2]));
    }
    const float previousTime=simulationTime;
    simulationTime=AdvanceSimulation(simulationTime,RE::GetSecondsSinceLastFrame(),ui&&ui->GameIsPaused());
    const float step=simulationTime-previousTime;
    UseSceneTops(sceneCaptureMode?&sceneTops:nullptr);
    contactPending=contactEnabled&&enabled?contactGather.Gather(step,contactSettings):Contact::Snapshot{};
    marksClock+=std::max(step,0.0f);marksSpace=space->GetFormID();marksNow=Marks::Ticks(marksClock);
    const bool fireOn=contactEnabled&&contactSettings.fire,cutsOn=contactEnabled&&contactSettings.cutting,bleeding=enabled&&bloodAmount>0;
    washClock+=std::max(step,0.0f)*Marks::BloodWash(RainShare(),bloodSeconds);bloodWash=Marks::BloodTicks(washClock);bloodDry=Marks::BloodTicks(marksClock);
    const auto bloodLife=Marks::RegrowTicks(bloodSeconds);
    if(bleeding&&restoreBloodPending) {bloodStore.Restore(pendingBlood,bloodWash,bloodDry);restoreBloodPending=false;pendingBlood.clear();}
    const auto regrow=Marks::RegrowTicks(fireRegrowSeconds);const float cutRate=Marks::CutRate(cutRegrowSeconds);
    if(fireOn&&restorePending) {marksStore.Restore(pendingBurns,marksNow,regrow);restorePending=false;pendingBurns.clear();}
    if(cutsOn&&restoreCutsPending) {cutStore.Restore(pendingCuts,marksNow);restoreCutsPending=false;pendingCuts.clear();}
    if(fireOn||cutsOn||bleeding) {
        if(auto* calendar=RE::Calendar::GetSingleton()) {
            const double days=calendar->GetCurrentGameTime(),scale=std::max(static_cast<double>(calendar->GetTimescale()),0.01);
            if(gameDaysAt<0||days<gameDaysAt) {gameDaysAt=days;clockAt=marksClock;}
            else {
                const double game=(days-gameDaysAt)*86400.0/scale,clock=marksClock-clockAt,ahead=game-clock;
                if(ahead>10) {
                    const auto ticks=static_cast<std::uint32_t>(std::min(ahead,1e6)*Marks::kTicksPerSecond);
                    marksStore.Age(ticks,marksNow,regrow);cutStore.Age(ticks,marksNow,cutRate);bloodStore.Age(ticks,bloodWash,bloodLife);++marksAgings;marksAgedSeconds+=ahead;
                }
                if(clock>=2||ahead>10) {gameDaysAt=days;clockAt=marksClock;}
            }
        }
    }
    if(fireOn) {
        for(auto b:contactPending.burns) {b.space=marksSpace;marksStore.Add(b,marksNow,regrow);++marksAdded;}
        marksStore.Prune(marksNow,regrow);
    } else if(!marksStore.All().empty())marksStore.Clear();
    if(cutsOn) {
        for(auto c:contactPending.cuts) {c.space=marksSpace;cutStore.Add(c,marksNow);}
        cutStore.Prune(marksNow,cutRate);
    } else if(!cutStore.All().empty())cutStore.Clear();
    Wounds::SetOn(bleeding);
    if(bleeding) {GatherBlood(std::max(step,0.0f));bloodStore.Prune(bloodWash,bloodLife);}
    else if(!bloodStore.All().empty()) {bloodStore.Clear();dyingPools.clear();}
    wind.Update(step,simulationTime,skyWind.valid,skyWind.speed01,skyWind.fromRadians,windConstants,RainShare());
    const auto& air=wind.State();
    if(windConstants.moods>0&&air.moodSeconds!=windMoodLogged) {
        windMoodLogged=air.moodSeconds;
        float target[6],veer=0;GrassWind::MoodFactors(air.mood,air.moodWind,windConstants.moods,target,veer);
        const float baseRate=std::clamp(windConstants.burstRate,0.0f,1.0f);
        SKSE::log::info("NMN wind mood: {} for {:.0f} s (sky {:.2f} of the way to a storm, storm level {:.2f}): air x{:.2f}, gust patches x{:.2f}, fronts x{:.2f}, bursts x{:.2f} on {:.0f}% of the bands, honami x{:.2f}, veering {:.0f} deg",
            kWindMoodShapes[air.mood].name,air.moodSeconds,air.sky01,air.storm,target[0],target[1],target[2],target[3],std::clamp((baseRate+(1-baseRate)*0.85f*air.storm)*target[4],0.0f,1.0f)*100,target[5],veer);
    }
    windClock=std::fmod(windClock+step*(1+0.8f*air.speed01),4096.0f*6.2831853f);
    treeSwayClock=std::fmod(treeSwayClock+std::max(step,0.0f),3600.0f);
    environment.wind[0]=air.towardsX;environment.wind[1]=air.towardsY;environment.wind[2]=air.speed01;
    const auto now=std::chrono::steady_clock::now();
    if(now>=nextGenerationLog) {
        nextGenerationLog=now+std::chrono::seconds(5);
        for(const auto& line:plantTextures.TakeReports())SKSE::log::info("NMN plant texture: {}",line);
        SKSE::log::info("NMN frames: {}; the settings files cost this thread {:.2f} ms at worst{}",frameStats.TakeSummary(),std::exchange(pollWorstMs,0.0),enabled?"":"; the grass is off (NMN_Enabled=0)");
        if(meshPlantsOn) {
            const auto& w=meshWindow;const double n=w.samples?double(w.samples):1.0;
            SKSE::log::info("NMN mesh plants: {} placed; {}; {:.0f} copies in {:.1f} draws a frame on average ({} at most{}); GPU selection {:.3f} ms, draw {:.3f} ms a frame (worst both {:.3f}; {} samples); the table {:.3f} ms a frame on the CPU (worst {:.3f}); the walk probed {} spots, {} grew",
                meshWorld.RootCount(),meshModels.Summary(),w.copies/n,w.frames?double(w.draws)/w.frames:0.0,w.mostCopies,w.dropped?fmt::format(", {} past the capacity",w.dropped):std::string{},
                w.selectionMs/n,w.drawMs/n,w.worstGpuMs,w.samples,w.frames?w.buildMs/w.frames:0.0,w.worstBuildMs,w.probes,w.accepted);
            const auto serial=meshWindow.serial;meshWindow={};meshWindow.serial=serial;
        }
        if(modelSurvey.Started()&&!modelSurveyLogged) {
            const bool done=modelSurvey.Done();SKSE::log::info("NMN model survey: {}",modelSurvey.Summary());
            if(done) {modelSurveyLogged=true;if(auto folder=SKSE::log::log_directory())SKSE::log::info("NMN mesh plants: the models' table is {}",(*folder/"NMN_GrassSystem_GrassModels.csv").string());}
        }
        if(treeCardBake.Started()&&!treeCardsLogged) {
            SKSE::log::info("NMN tree cards: {}",treeCardBake.Summary());
            for(const auto& line:treeCardBake.TakeEndLines()) {SKSE::log::info("{}",line);treeCardsLogged=true;}
        }
        if(treeCardRenderer.Ready()) {
            const auto s=treeCardRenderer.TakeStats();
            auto pass=[](const CardDrawStats::Pass& p,const char* name) {
                if(!p.draws)return fmt::format("; no {}",name);
                const double n=p.timed?static_cast<double>(p.timed):1.0;
                return fmt::format("; {} {} times, GPU {:.3f} ms average (worst {:.3f}, {} timed), {:.0f} of {:.0f} triangles left after clipping, {:.0f} pixels shaded",
                    name,p.draws,p.ms/n,p.worstMs,p.timed,p.shown/n,p.primitives/n,p.pixels/n);
            };
            const auto cells=treeCellStats;treeCellStats={};
            std::string sway="; no sway (NMN_TreeCardSway=0, NMN_TreeCardSwayCalm=0)";
            if(treeWind.lean>0||treeWind.calm>0) {
                const float speed=std::hypot(air.a[1],air.a[2]),s=speed/std::max(windConstants.stormSpeed,1.0f),q=2*s*s;
                sway=fmt::format("; sway: the air {:.0f} units/s, a tree's top over by {:.2f}% of its height (more in gusts and fronts), rocking {:.0f}% of that, at least {:.2f}% of its height",
                    speed,100*treeWind.lean*q/(1+q),100*treeWind.rock,100*treeWind.calm);
            }
            const auto shadowFrames=treeShadowFrames;treeShadowFrames=0;
            const std::string shadows=!treeCardShadows?"; no sun shadows (NMN_TreeCardShadows=0)":!shadowsOn?"; no sun shadows (NMN_Shadows=0)":
                fmt::format("; the game's sun shadows on {} frames, to {:.0f} units",shadowFrames,SunShadow::Last().ends[std::max(SunShadow::Last().cascades,1u)-1]);
            SKSE::log::info("NMN tree cards: {} trees{}{}; {} cells kept their cards until their trees loaded (longest {:.0f} ms), {} hidden after 3 s without them all, {} hidden at once (loaded behind a loading screen); {}{}{}{}",
                treeCardRenderer.Instances(),pass(s.depth,"depth pass"),pass(s.colour,"colour pass"),cells.waited,cells.longestMs,cells.forced,cells.atOnce,
                treeCardFade>0?fmt::format("the cards fade out over {} s at the handover",treeCardFade):std::string("the cards go at once at the handover (NMN_TreeCardFade=0)"),shadows,sway,
                treeCardsOn?"":" (off: NMN_TreeCards=0)");
            if(treeCrownRenderer.Ready()) {
                const auto c=treeCrownRenderer.TakeStats();
                SKSE::log::info("NMN tree crowns: {} trees in view of {} in range ({} models) drawn as models out to {:.0f} units ({} past the loaded cells, handing over to the cards in the last {}), {} draws a pass, {}; {}{}{}{}",
                    c.trees,c.inRange,c.models,treeCrownEnd,treeCrownRing,treeCrownBlend,c.draws,
                    c.cpuCalls?fmt::format("the CPU {:.3f} ms a pass (the longest {:.3f})",c.cpuMs/c.cpuCalls,c.cpuWorstMs):std::string("not drawn"),
                    treeCrownLeafPixels>0?fmt::format("pruned to {:.0f}% of their triangles (leaves kept {} pixels across, at least {:.0f}% of them)",c.fullIndices?100.0*static_cast<double>(c.indices)/static_cast<double>(c.fullIndices):100.0,treeCrownLeafPixels,100*treeCrownLeastLeaves):
                        std::string("not pruned (NMN_TreeCrownLeafPixels=0)"),
                    treeCrownTrunkPixels>0?fmt::format(", trunks within {} pixels",treeCrownTrunkPixels):std::string(", trunks whole (NMN_TreeCrownTrunkPixels=0)"),
                    pass(c.passes.depth,"depth pass"),pass(c.passes.colour,"colour pass"));
            } else if(treeCrownDrawFailed)SKSE::log::info("NMN tree crowns: off after an error (above); the cards draw every tree");
        }
        if(treeModelSurvey.Started()&&!treeModelsLogged) {
            const bool done=treeModelSurvey.Done();SKSE::log::info("NMN tree model survey: {}",treeModelSurvey.Summary());
            if(done) {treeModelsLogged=true;if(auto folder=SKSE::log::log_directory())SKSE::log::info("NMN trees: the models' table is {}",(*folder/"NMN_GrassSystem_TreeModels.csv").string());}
        }
        SKSE::log::info("NMN terrain generation: {} generated roots / {} stored tiles / {} loaded terrain tiles; native input disabled; pending visits {}, word reads {}, resolved/ineligible skipped {}, outside tile skips {}; mask rows/cells {}/{}; probes {}, accepted {}, mask-edge faded {}, rejected {}, unavailable {}, retired {}, reclaimed {}, capped {}; game-thread CPU last {:.3f} ms / scene worst {:.3f} ms",world.RootCount(),world.TileCount(),terrainDomain.size(),densityScanned,densityWords,densitySkipped,densityOutside,densityMaskRows,densityMaskCells,densityAttempts,densityAccepted,densityEdgeFaded,densityRejected,densityUnavailable,densityRetired,densityReclaimed,densityCapped,densityLastMs,densityWorstMs);
        SKSE::log::info("NMN density filters: grass mask {}, thin paint {}, rules' density {}, water {}, an object drawn there {}, an object the ray met {}, landscape collision over 24 units off the drawn ground {}, slope {}, land in a city's own worldspace {}; unavailable terrain {}, collision {} (spots retried alone: {} retries, {} waiting now); rays on through actors/camera/invisible walls {}; thinned by distance: cells set aside {}, re-checked in place {}, handed back {}",densityReasons[1],densityReasons[static_cast<unsigned>(DensityReason::PaintShare)],densityReasons[static_cast<unsigned>(DensityReason::RuleDensity)],densityReasons[2],densityReasons[static_cast<unsigned>(DensityReason::Drawn)],densityReasons[3],densityReasons[4],densityReasons[5],densityReasons[static_cast<unsigned>(DensityReason::CityLand)],densityReasons[6],densityReasons[7],densityRetried,densityRetrying,densityPassedThrough,densityDeferred,densityRechecked,densityRecalled);
        if(sceneCaptureMode) {
            const auto& c=sceneCapture.Stats();
            SKSE::log::info("NMN scene capture: {} tiles held ({} settled), {} loaded terrain tiles; {} captures, {} tiles read back, {} meshes drawn; last cell {},{}: {} meshes ({} under the object root outside the cells' nodes, {} under the nearby cells' own nodes) in {} frames, {} of them half precision, {} objects visited, {} objects' 3D outside the cell; left out by the last walk: plant cards and other cut-out or blended meshes {}, unlit {}, skinned {}, other shapes {}, without buffers {}, decals {}, owned by no object {}, actors {}, hidden {}, vertex size not matching its flags {}{}; walk {:.3f} ms (worst {:.3f}), draw step {:.3f} ms (worst {:.3f}), readback {:.3f} ms (worst {:.3f}, Map worst {:.3f}, copy out of mapped memory worst {:.3f}, texels to heights worst {:.3f}, {} over 2 ms)",
                sceneTops.Tiles(),sceneTops.SettledTiles(),terrainDomain.size(),c.captures,c.readbacks,c.meshesDrawn,c.lastX,c.lastY,c.lastMeshes,c.fromObjectRoot,c.fromCells,c.lastFrames,c.halfMeshes,c.visited,c.pruned,c.cards,c.unlit,c.skinned,c.otherShapes,c.noBuffers,c.decals,c.unowned,c.actors,c.hidden,c.badLayouts,c.badLayoutExample.empty()?std::string{}:" (first: "+c.badLayoutExample+")",c.walkMs,c.worstWalkMs,c.stepMs,c.worstStepMs,c.collectMs,c.worstCollectMs,c.worstMapMs,c.worstReadMs,c.worstConvertMs,c.slowReadbacks);
            if(c.failedReads)SKSE::log::warn("NMN scene capture: {} captures could not be read back, the last with HRESULT {:#010x}; their cells keep what they had and are captured again",c.failedReads,static_cast<std::uint32_t>(c.lastReadError));
        }
        if(const auto redrawn=sceneCaptureMode?sceneCapture.RedrawnCells():std::vector<SceneTops::CellKey>{};!redrawn.empty()||editedLand.blocks||(sceneCaptureMode&&sceneCapture.BareCells()!=bareCellsLogged)) {
            bareCellsLogged=sceneCapture.BareCells();
            std::string which;for(std::size_t i=0;i<redrawn.size()&&i<9;++i)which+=fmt::format("{}{},{}",i?"; ":"",redrawn[i].x,redrawn[i].y);
            SKSE::log::info("NMN edited ground: {} loaded cells' landscape redrawn by another mod{}{}, {} of their tiles read back; {} more hidden with nothing found in their place; shapes of redrawn ground in the last walk {}; since the last line {} blocks of 128 units changed in {} tiles, {} roots taken up, {} spots asked again (worst {:.3f} ms)",
                redrawn.size(),which.empty()?"":" at ",which,sceneTops.LandTiles(),bareCellsLogged,sceneCapture.Stats().land,editedLand.blocks,editedLand.cells,editedLand.removed,editedLand.reopened,editedLand.worstMs);
            editedLand={};
        }
        if(sceneCaptureMode&&!sceneCapture.ShareError().empty()&&!shareErrorLogged) {SKSE::log::warn("NMN shared tiles: {}; NMN_Particles draws its own",sceneCapture.ShareError());shareErrorLogged=true;}
        if(sceneCaptureMode&&sceneCapture.Shared().view) {
            const auto t=sceneCapture.Shared();const unsigned named=static_cast<unsigned>(std::count_if(t.grid.begin(),t.grid.end(),[](int s){return s>=0;}));
            SKSE::log::info("NMN shared tiles: {} of the 25 cells round cell {},{} in their slices ({} slices drawn); {} copies so far; the last walk drew {} tree and flora meshes after its copy",
                named,t.centerX,t.centerY,sceneCapture.SharedFilled(),sceneCapture.SharedCopies(),sceneCapture.Stats().plants);
        }
        if(sceneCaptureMode&&MeshTexturesWanted()) {
            const auto& c=sceneCapture.Stats();
            SKSE::log::info("NMN mesh grass: {} rules written, {} landscape textures followed; {} textures met on loaded meshes, {} of them growing grass; last walk {} meshes growing grass "
                "({} of them alpha-tested, drawn where their alpha passes; {} more waiting for their texture), "
                "{} multipass snow shapes, {} under Seasons of Skyrim's snow{}; probes on their tops {}, roots grown {}; tiles waiting for their cell's first capture {} times",
                meshRulesWritten,meshRulesFollowed,sceneCapture.TexturesSeen(),sceneCapture.TexturesRuled(),c.ruled,c.cutouts,c.cutoutsWaiting,c.multipass,c.seasonsSnow,
                MeshBlacklistSet()?fmt::format(", {} more left bare by [NMN_MeshBlacklist]",c.blacklisted):std::string{},densityMeshProbes,densityMeshAccepted,
                densityReasons[static_cast<unsigned>(DensityReason::AwaitCapture)]);
            if(listMeshTextures)for(const auto& [path,texture]:sceneCapture.TakeUnlisted())
                SKSE::log::info("NMN mesh texture: {} | {}{} | first on {}",path,
                    texture.rule&&texture.rule<=meshRuleNames.size()?fmt::format("grows at {} ({})",meshRuleDensity[texture.rule-1u],meshRuleNames[texture.rule-1u]):std::string{"no rule"},
                    texture.cutout?" (alpha-tested: grows only where a mesh rule names it or it follows a landscape texture, and only where its alpha passes)":"",
                    texture.model.empty()?std::string{"(no model)"}:texture.model);
        }
        if(sceneCaptureMode==1) {
            const auto& a=captureAnswers;const auto reached=a.clear+a.objects+a.unknown+a.overhang;
            auto share=[](std::uint64_t part,std::uint64_t whole){return whole?100.0*static_cast<double>(part)/static_cast<double>(whole):0.0;};
            const auto& m=a.lastMiss;
            SKSE::log::info("NMN capture answers: {} probes got past the mask, water and slope; the capture answered {} ({:.1f}%): clear {}, an object drawn there {}; left to the ray: in cells not captured or settled yet {} (the ray met an object {}), under a surface over 128 units up {} (the ray met an object under {}); check rays at spots it called clear {}, met an object above the ground {} ({:.2f}%){}; {} rays cast, {} skipped",
                reached,a.clear+a.objects,share(a.clear+a.objects,reached),a.clear,a.objects,a.unknown,a.unknownMet,a.overhang,a.overhangMet,a.checks,a.checkMisses,share(a.checkMisses,a.checks),
                a.checkMisses?fmt::format(" (last: ref {:08X} base {:08X}, form type {}, layer {}, '{}', hit {:.0f} units above the ground, {})",m.form,m.base,m.type,m.layer,m.model,m.hit-m.ground,m.top<=SceneTops::kEmpty*0.5f?std::string{"nothing drawn"}:fmt::format("highest drawn {:.0f} units above",m.top-m.ground)):std::string{},
                densityRays,densityRayless);
        }
        if(sceneCaptureMode==2) {
            const auto& k=captureCompare;const auto answered=k.probes-k.unknown;
            const double skippable=answered?100.0*static_cast<double>(k.agreeClear+k.agreeObject+k.drawnOnly+k.plants+k.buried)/static_cast<double>(answered):0.0;
            const auto& m=k.lastMiss;
            SKSE::log::info("NMN capture vs rays: {} probes with a ray, {} in cells not captured yet; both clear {}, both an object {}; drawn but the ray met nothing {} (last {:.0f} units above the ground, highest {:.0f}); over 128 units up {} (the ray met an object under {}); the ray met a tree or plant {}, an object below the drawn ground {}; the ray met an object where nothing was drawn {}{}; the capture alone would answer {:.1f}% of the answered probes",
                k.probes,k.unknown,k.agreeClear,k.agreeObject,k.drawnOnly,k.lastDrawnOnlyRise,k.worstDrawnOnlyRise,k.overhang,k.overhangMet,k.plants,k.buried,k.missed,
                k.missed?fmt::format(" (last: ref {:08X} base {:08X}, form type {}, layer {}, '{}', hit {:.0f} units above the ground, {})",m.form,m.base,m.type,m.layer,m.model,m.hit-m.ground,m.top<=SceneTops::kEmpty*0.5f?std::string{"nothing drawn"}:fmt::format("highest drawn {:.0f} units above",m.top-m.ground)):std::string{},skippable);
        }
        SKSE::log::info("NMN draw stage: {}; {} frames drawn inside the world pass, {} after it, {} colour passes ({} of them before the game's effects); {} inside calls passed over (another target bound)",
            StageNow()>=1?(decalsHooked?(StageNow()==1?fmt::format("1, whole inside the world pass before the blended decals{} ({} frames put into the depth the game shades and fogs by, {} of them into its normals, {} into ENB's own targets{})",
                drawStage==2?", as ENB is loaded":"",earlyFrames,earlyNormals,earlyOwn,earlyUnfit?"; NOT ANY MORE, its depth copy does not fit":""):fmt::format("2, the depth inside the world pass ({}), the colour {}",
                depthPassTiers==1?"the near tier; the rest drawn whole with the colour":depthPassTiers==2?"the near and middle tiers; the rest drawn whole with the colour":"the near, middle and far tiers",
                !colourBeforeEffects?"after the world pass (NMN_ColourBeforeEffects=0)":effectsHooked?"before the game's effects (fire, smoke, spells)":"after the world pass (the effects call was not hooked)")):
                "inside asked, but the decals call was not hooked: after the world pass"):std::string{"0, after the world pass"},
            drawnInside,drawnAfter,colourDrawn,colourBeforeEffectsFrames,insideSkipped);
        {
            const auto s=SunShadow::Last();
            SKSE::log::info("NMN shadows: {}",!shadowsOn?std::string{"off (NMN_Shadows=0)"}:s.on?
                fmt::format("on at {:.2f}; {} cascades of {} texels, ending at {:.0f}/{:.0f}/{:.0f} units, {:.1f}/{:.1f}/{:.1f} units a texel; {} captures ({}), {} reads",shadowStrength,s.cascades,s.mapSize,s.ends[0],s.ends[1],s.ends[2],s.texel[0],s.texel[1],s.texel[2],s.captures,s.copied==ShadowCopy::None?"read from the game's own map, none copied":s.copied==ShadowCopy::First?"the first cascade copied, the rest read from the game's own map":"every cascade copied",s.reads):
                fmt::format("off: {} ({} captures)",s.off,s.captures));
            const auto& c=pipeline.Casters();
            SKSE::log::info("NMN grass shadows: {}",!grassShadows||!shadowsOn?std::string{"off"}:
                fmt::format("the near blades cast into the first cascade on {} frames (onto the ground and actors; the grass reads the maps before them); GPU {:.3f} ms average (worst {:.3f}, {} timed){}",castFrames,c.samples?c.ms/static_cast<double>(c.samples):0.0,c.worst,c.samples,castOff.empty()?std::string{}:"; last skipped: "+castOff));
        }
        if(contactEnabled) {
            const auto& g=contactGather.Stats();const auto& f=contactGpu.Stats();
            SKSE::log::info("NMN contact: last gather {} living, {} corpses, {} items ({} shapes); {} field updates, {} tiles ({:.0f} per update), {} bodies, {} shapes in all; {} push updates, {:.1f} pushing bodies per update; field and push update GPU {:.3f} ms average (worst {:.3f}, {} timed); gather {:.3f} ms average (worst {:.3f}), scan worst {:.3f} ms{}",
                g.living,g.corpses,g.items,g.shapes,f.updates,f.tiles,f.updates?static_cast<double>(f.tiles)/static_cast<double>(f.updates):0.0,f.boxes,f.shapes,
                f.pushUpdates,f.pushUpdates?static_cast<double>(f.pushBoxes)/static_cast<double>(f.pushUpdates):0.0,
                f.gpuSamples?f.gpuMs/static_cast<double>(f.gpuSamples):0.0,f.worstGpuMs,f.gpuSamples,
                g.gathers?g.gatherMs/static_cast<double>(g.gathers):0.0,g.worstGatherMs,g.worstScanMs,contactFailed?"; FAILED":"");
            if(contactSettings.fire) {
                const auto& b=Blasts::GetStats();const auto& m=marksGpu.Stats();
                SKSE::log::info("NMN fire: {} burns held; {} burns made in all (fireballs {}, fire bolts {}, flames {}, fire explosions {}, fire breath {}, fire left lying {}); {} hazards made at run time, {} of them fire; aged {} times for {:.0f} s of game time off the clock; layer redrawn {} times, {} burns stamped in {} dispatches{}",
                    marksStore.All().size(),marksAdded,b.burnsBlast,b.burnsBolt,b.burnsFlame,b.burnsExplosion,b.burnsBreath,b.burnsHazard,b.hazards,b.fireHazards,marksAgings,marksAgedSeconds,m.redraws,m.stamped,m.dispatches,marksFailed?"; FAILED":"");
            }
            if(contactSettings.cutting) {
                const auto& s=Swings::GetStats();const auto& m=marksGpu.Stats();
                SKSE::log::info("NMN cuts: {} cuts held of {}; {} swings seen, {} of them cutting; {} pieces swept into {} capsules ({} pieces merged in the store; sweeps too high over the grass {}, too slow {}); layer redrawn {} times, {} cuts stamped in {} dispatches, {} outside the layer left out; stamping GPU {:.3f} ms average (worst {:.3f}, a redraw's worst {:.3f}, {} timed), CPU worst {:.3f} ms{}{}",
                    cutStore.All().size(),Marks::kMaxCuts,s.swings,s.cuttingSwings,s.cuts,s.capsules,cutStore.Extended(),s.tooHigh,s.tooSlow,m.cutRedraws,m.cutsStamped,m.cutDispatches,m.cutsOutside,
                    m.cutTimed?m.cutGpuMs/static_cast<double>(m.cutTimed):0.0,m.cutGpuWorst,m.redrawGpuWorst,m.cutTimed,m.cutCpuWorst,s.lastSwing.empty()?std::string{}:"; last swing "+s.lastSwing,marksFailed?"; FAILED":"");
            }
            if(contactSettings.landings>0||contactSettings.bluntSwings>0) {
                const auto& l=Landings::GetStats();const auto& s=Swings::GetStats();
                SKSE::log::info("NMN landings: {} landings seen, {} pressing (left out: {} too short a drop, {} in water, {} on something above the ground); {} blunt swings seen, {} of them pushing, in {} updates ({} too slow, {} too high over the grass); {} blows struck, {} pressing; {} fronts handed to the field, {} past their share; gather {:.3f} ms average (worst {:.3f}){}{}{}",
                    l.landings,l.pressed,l.low,l.water,l.aloft,s.bluntSwings,s.pushingSwings,s.pushes,s.bluntSlow,s.bluntHigh,l.blows,l.blowsPressed,l.waves,l.dropped,
                    l.gathers?l.gatherMs/static_cast<double>(l.gathers):0.0,l.worstMs,l.lastLanding.empty()?std::string{}:"; last landing "+l.lastLanding,
                    s.lastBlunt.empty()?std::string{}:"; last blunt swing "+s.lastBlunt,l.lastBlow.empty()?std::string{}:"; last blow "+l.lastBlow);
            }
            if(const auto& sel=pipeline.GrassSelection();contactSettings.fire||contactSettings.cutting||sel.EventsOn()) {
                const auto& e=sel.Totals();
                SKSE::log::info("NMN grass events: {}; {} frames with fresh cuts, {} with fresh burns; {} frames read back (those and frames with bodies near plants): {} events (blades cut {}, clumps caught by fire {}, plants cut down {}, plants burnt {}, plants pushed through {}), {} past the {} a frame",
                    sel.EventsOn()?"written for other plugins (the grass view v2)":eventsAsked?"off":"off (no other plugin has asked for the grass view v2)",cutEventFrames,burnEventFrames,e.frames,e.all,e.kinds[0],e.kinds[1],e.kinds[2],e.kinds[3],e.kinds[4],e.dropped,Selection::kEventCapacity);
            }
            if(bloodAmount>0) {
                const auto w=Wounds::GetStats();const auto& m=bloodGpu.Stats();
                if(w.hits||w.deaths||!bloodStore.All().empty())
                    SKSE::log::info("NMN blood: {} spatters held of {}; {} hits seen: {} drew blood ({} at the game's record of the hit), {} blocked, {} no weapon's, {} on what doesn't bleed, {} repeats; {} deaths; {} spatters and {} pools made, {} off the ground, {} out of reach, {} dropped; layer redrawn {} times, {} stamped in {} dispatches ({} left out){}",
                        bloodStore.All().size(),Marks::kMaxSpatters,w.hits,w.bled,w.recorded,w.blocked,w.notWeapons,w.bloodless,w.repeats,w.deaths,bloodCounts.spatters,bloodCounts.pools,bloodCounts.offGround,bloodCounts.tooFar,w.dropped,
                        m.redraws,m.stamped,m.dispatches,m.outside,bloodFailed?"; FAILED":"");
            }
            if(contactSettings.blasts) {
                const auto& b=Blasts::GetStats();
                SKSE::log::info("NMN blasts: {} explosions seen, {} pressing (left out: {} too weak, {} too small, {} under water, {} too high, {} outside the field); {} already pressed by their projectile's impact; {} impacts, {} carrying an explosion; {} cone projectiles, {} pressing, {} too weak; {} projectiles struck the ground, {} wake steps, {} downwash steps; {} fronts to the field ({} past its 32 an update, {} in all field updates); gather {:.3f} ms average (worst {:.3f}){}{}{}{}{}",
                    b.explosions,b.pressed,b.weak,b.tiny,b.underwater,b.aloft,b.away,b.fromImpacts,b.impacts,b.carried,b.cones,b.conesPressed,b.conesWeak,b.strikes,b.wakes,b.downwash,b.waves,b.dropped,f.waves,
                    b.gathers?b.gatherMs/static_cast<double>(b.gathers):0.0,b.worstMs,blastsHooked?(b.listsBusy?fmt::format("; projectile lists busy {} times (left for the next update)",b.listsBusy):std::string{}):std::string{"; NOT HOOKED, explosions unseen"},
                    b.lastExplosion.empty()?std::string{}:"; last explosion "+b.lastExplosion,b.lastImpact.empty()?std::string{}:"; last impact "+b.lastImpact,b.lastCone.empty()?std::string{}:"; last cone "+b.lastCone,
                    b.lastDownwash.empty()?std::string{}:"; last downwash "+b.lastDownwash);
            }
        }
        if(farGrass&&farObjectsMode) {
            const auto& o=farObjects.Stats();
            SKSE::log::info("NMN far objects: map over cells {}..{} x {}..{}; drawn {} times ({} on entering another cell, {} on the LOD changing); last walk: {} object LOD shapes, {} triangles; shapes by name (counted once a report): {}; under hidden LOD nodes: {}; left out: tree LOD {}, grass LOD {}, terrain LOD {}, other kinds {}, outside the map {}, vertex layouts refused {}, hidden LOD nodes {}; loaded cells in the near layer {} ({} tiles uploaded); walk {:.3f} ms (worst {:.3f}), draw {:.3f} ms (worst {:.3f}), near layer {:.3f} ms (worst {:.3f}){}",
                o.originX,o.originX+2*FarObjects::kHalfCells-1,o.originY,o.originY+2*FarObjects::kHalfCells-1,o.draws,o.recentred,o.lodChanged,o.shapes,o.triangles,o.names,o.hiddenNames,o.treeLod,o.grassLod,o.terrain,o.otherKinds,o.outside,o.badLayouts,o.hidden,o.nearCells,o.nearUploads,o.walkMs,o.worstWalkMs,o.drawMs,o.worstDrawMs,o.nearMs,o.worstNearMs,farObjects.Failed()?"; FAILED":"");
            farObjects.WantNames();
        }
        {
            const float seconds=popWindow.startTime>=0?simulationTime-popWindow.startTime:0;
            const float travelled=popWindow.startTime>=0?std::hypot(center.x-popWindow.start.x,center.y-popWindow.start.y):0;
            const double perProbe=popWindow.probes?popWindow.probeMs*1000/popWindow.probes:0,perRay=popWindow.probes?popWindow.rayMs*1000/popWindow.probes:0;
            SKSE::log::info("NMN near pop-in: {} new roots within 2500 units ({} within 1000, {} within 5000), nearest {}; {} more faded in at the thinning edge; player moved {:.0f} units in {:.1f} s; generation held at the root cap in {} of {} updates; {} probes at {:.1f} us each ({:.1f} us in collision rays); set-aside checks {:.3f} ms per update; catch-up in {} updates ({} starts, {} probes, worst update {:.2f} ms)",
                popWindow.within2500,popWindow.within1000,popWindow.within5000,popWindow.nearest<0?std::string{"none"}:fmt::format("{:.0f} units",popWindow.nearest),popWindow.fadingIn,travelled,seconds,popWindow.cappedUpdates,popWindow.updates,popWindow.probes,perProbe,perRay,popWindow.updates?popWindow.recheckMs/popWindow.updates:0.0,
                popWindow.catchUpUpdates,popWindow.catchUpStarts,popWindow.catchUpProbes,popWindow.catchUpWorstMs);
            const auto first=sceneCapture.TakeFirstTiles();
            if(sceneCaptureMode) {
                const auto& w=popWindow;
                SKSE::log::info("NMN capture waits: {}; {}; {} late roots within 5000 units came after a wait (they start no catch-up)",
                    first.cells?fmt::format("{} cells had their first capture read back {:.1f} s after they attached on average (longest {:.1f} s); the nearest was {:.0f} units out when it attached and {:.0f} when read back",first.cells,first.seconds/first.cells,first.longest,first.attachedNearest,first.readNearest):std::string{"no cell had its first capture read back"},
                    w.captureWaits?fmt::format("{} grass tiles waited for one, {:.1f} s on average (longest {:.1f} s); the nearest ended {:.0f} units out after {:.1f} s, begun {:.0f} units out",w.captureWaits,w.captureWaitSeconds/w.captureWaits,w.captureWaitLongest,w.captureWaitNearest,w.captureWaitNearestSeconds,w.captureWaitNearestFrom):std::string{"no grass tile ended a wait for one"},
                    w.afterCapture);
            }
            popWindow={};popWindow.start=center;popWindow.startTime=simulationTime;
        }
        SKSE::log::info("NMN generation phase worst: total {:.3f} ms: domain {:.3f}, setup {:.3f} (retain {:.3f}, trim {:.3f}), mask {:.3f}, walk/probe {:.3f} (reclaim {:.3f}), insert {:.3f}; probes {}, accepted {}, retired {}, reclaimed {}, mask cells {}; world eviction last/worst {:.3f}/{:.3f} ms",densityWorstMs,densityWorstDomainMs,densityWorstTiming.setupMs,densityWorstTiming.retainMs,densityWorstTiming.trimMs,densityWorstTiming.maskMs,densityWorstTiming.walkMs,densityWorstTiming.reclaimMs,densityWorstTiming.insertMs,densityWorstProbes,densityWorstAccepted,densityWorstRetired,densityWorstReclaimed,densityWorstMaskCells,evictLastMs,evictWorstMs);
        const auto& insert=densityWorstTiming.insertDetail;
        SKSE::log::info("NMN generation phase peaks: trim {:.3f}, reclaim {:.3f}, insert {:.3f} ms; worst-update insert detail: evict {:.3f}, loop {:.3f} (tile lookup {:.3f}, root map {:.3f}, record {:.3f}), finalize {:.3f} ms; new tiles {}",densityPeakTrimMs,densityPeakReclaimMs,densityPeakInsertMs,insert.evictMs,insert.loopMs,insert.lookupMs,insert.mapMs,insert.recordMs,insert.finalizeMs,insert.newTiles);
        SKSE::log::info("NMN retirement batches: {}-root limit reached {} times; full batches continue next update",kRetireBatch,densityRetireLimitHits);
        SKSE::log::info("NMN retirement scans: {}-step limit reached {} times; partial scans continue next update",kTrimScanLimit,densityTrimScanLimitHits);
        SKSE::log::info("NMN terrain spread: attempts {}, refined {}, rejected {}, unavailable {}; game-thread CPU last {:.3f} ms / scene worst {:.3f} ms",groundAttempts,groundRefined,groundRejected,groundUnavailable,groundLastMs,groundWorstMs);
        SKSE::log::info("NMN clock: simulation {:.3f} s, engine frame {:.6f} s; player {:.1f}/{:.1f}/{:.1f}",simulationTime,RE::GetSecondsSinceLastFrame(),center.x,center.y,center.z);
        {
            const auto& air=wind.State();
            const float speed=std::hypot(air.a[1],air.a[2]);
            const float q=speed*speed/(kWindReference*kWindReference)*windBend;
            const float towards=std::fmod(std::atan2(air.towardsX,air.towardsY)*57.2957795f+360.0f,360.0f);
            SKSE::log::info("NMN wind now: sky {} (speed {:.2f}{}, from {:.0f} deg); grass air towards {:.0f} deg at {:.0f} u/s, gusts +/-{:.0f}%, swirls {:.0f} u/s; steady bend {:.0f} deg at the tip, {:.0f} deg of it leaned from the base; flutter {:.2f} rad; gust fronts +{:.0f}% at their crest{}; bursts {}; {}; turned {:+.0f} deg off the sky's (wander {:+.0f}, veer {:+.0f}, swing {:+.0f}); honami {}; storm level {:.2f}{}; buffeting {}",
                skyWind.valid?"read":"unavailable",skyWind.speed01,skyWind.speed01<windConstants.least?fmt::format(", taken as {:.2f} (NMN_WindLeast)",windConstants.least):std::string{},std::fmod(skyWind.fromRadians*57.2957795f+360.0f,360.0f),towards,speed,air.gust*100,air.b[3],
                kLargestWindBend*q/(1+q)*57.2957795f,std::min(kLargestWindBend*q/(1+q)*windLean,1.45f)*57.2957795f,windFlutter,air.frontAmplitude*windFronts*100,air.frontTurning?fmt::format(" (fading out while the wind turns, {:.0f}% in)",air.frontPresence*100):air.frontPresence<1?fmt::format(" (back in, {:.0f}%)",air.frontPresence*100):std::string{},
                windConstants.burstAmplitude<=0?std::string("none (NMN_WindBursts=0)"):air.bursts[2]>0&&air.burstRate>0?fmt::format("+{:.0f}% at their hardest (a hit up to {:.0f} u/s), travelling at {:.0f} u/s, {:.0f}% of the bands every {:.0f} units, so about one every {:.1f} s at a spot",
                    air.bursts[2]*100,speed*(1+air.bursts[2]*1.25f),air.bursts[3],air.burstRate*100,windConstants.burstSpacing,
                    windConstants.burstSpacing/std::max(air.bursts[3],1.0f)/std::max(air.burstRate,0.01f)):std::string("none now (the mood, or the wind turning)"),
                windConstants.moods>0?fmt::format("mood {} ({:.0f} of {:.0f} s left): air x{:.2f}, gust patches x{:.2f}, fronts x{:.2f}, bursts x{:.2f}",kWindMoodShapes[air.mood].name,air.moodLeft,air.moodSeconds,air.factors[0],air.factors[1],air.factors[2],air.factors[3]):std::string("one mood (NMN_WindMoods=0)"),
                air.wander+air.veer+air.swing,air.wander,air.veer,air.swing,
                air.honami[2]>0?fmt::format("+{:.0f}% at a crest, rolls {:.0f} units apart at {:.0f} u/s",air.honami[2]*100,windConstants.honamiSpacing,std::max(windConstants.honamiLeast,windConstants.honamiPerAir*speed)):std::string(windConstants.honami>0?"none now (too little air, or the wind turning)":"none (NMN_WindHonami=0)"),
                air.storm,windConstants.storm<=0?" (NMN_WindStorm=0)":RainShare()>0.05f?fmt::format(" (rain {:.2f})",RainShare()):std::string{},
                air.buffet[2]>0?fmt::format("+{:.0f}% at a cell's peak, riding at {:.0f} u/s",air.buffet[2]*100,std::max(windConstants.buffetLeast,windConstants.buffetPerAir*speed)):std::string(windConstants.buffet>0&&windConstants.storm>0?"none now (no storm, or a lull)":"none (off)"));
        }
    }
}
ID3D11RenderTargetView* MotionTarget(ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion) {
    if(!color||!motion)return nullptr;
    Microsoft::WRL::ComPtr<ID3D11Resource> cr,mr;color->GetResource(&cr);motion->GetResource(&mr);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> ct,mt;
    if(FAILED(cr.As(&ct))||FAILED(mr.As(&mt)))return nullptr;
    D3D11_TEXTURE2D_DESC a{},b{};ct->GetDesc(&a);mt->GetDesc(&b);
    D3D11_RENDER_TARGET_VIEW_DESC view{};motion->GetDesc(&view);
    const bool fits=a.Width==b.Width&&a.Height==b.Height&&a.SampleDesc.Count==b.SampleDesc.Count&&(view.Format==DXGI_FORMAT_R16G16_FLOAT||view.Format==DXGI_FORMAT_R32G32_FLOAT);
    if(!motionLogged) {
        motionLogged=true;
        if(fits)SKSE::log::info("NMN motion vectors: drawn into the game's target ({}x{}, format {})",b.Width,b.Height,static_cast<int>(view.Format));
        else SKSE::log::warn("NMN motion vectors off: the game's target is {}x{} x{} format {}, the main colour {}x{} x{}",b.Width,b.Height,b.SampleDesc.Count,static_cast<int>(view.Format),a.Width,a.Height,a.SampleDesc.Count);
    }
    return fits?motion:nullptr;
}
bool MatrixUsable(const std::array<float,16>& m) {
    float sum=0;for(float x:m){if(!std::isfinite(x))return false;sum+=std::abs(x);}
    return sum>0;
}
void CopyWind(float* a,float* b,const WindState& s) {std::copy_n(s.a,4,a);std::copy_n(s.b,4,b);}
std::string targetNote;
bool TargetMatches(ID3D11RenderTargetView* color,ID3D11DepthStencilView* depth,const D3D11_VIEWPORT& viewport) {
    if(!color||!depth)return false;
    Microsoft::WRL::ComPtr<ID3D11Resource> cr,dr;color->GetResource(&cr);depth->GetResource(&dr);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> ct,dt;
    if(FAILED(cr.As(&ct))||FAILED(dr.As(&dt)))return false;
    D3D11_TEXTURE2D_DESC a{},b{};ct->GetDesc(&a);dt->GetDesc(&b);
    const bool agree=a.Width==b.Width&&a.Height==b.Height&&a.SampleDesc.Count==b.SampleDesc.Count;
    const bool inside=viewport.TopLeftX>=0&&viewport.TopLeftY>=0&&viewport.Width>=1&&viewport.Height>=1&&
        viewport.TopLeftX+viewport.Width<=static_cast<float>(a.Width)+0.5f&&viewport.TopLeftY+viewport.Height<=static_cast<float>(a.Height)+0.5f;
    const bool whole=viewport.TopLeftX==0&&viewport.TopLeftY==0&&viewport.Width==static_cast<float>(a.Width)&&viewport.Height==static_cast<float>(a.Height);
    if(!agree||!inside||!whole) {
        const auto note=fmt::format("colour {}x{} ({} samples, format {}), depth {}x{} ({} samples, format {}), viewport {:.1f},{:.1f} {:.1f}x{:.1f} depth {:.3f}..{:.3f}",
            a.Width,a.Height,a.SampleDesc.Count,static_cast<int>(a.Format),b.Width,b.Height,b.SampleDesc.Count,static_cast<int>(b.Format),
            viewport.TopLeftX,viewport.TopLeftY,viewport.Width,viewport.Height,viewport.MinDepth,viewport.MaxDepth);
        if(note!=targetNote) {
            targetNote=note;
            SKSE::log::info("NMN grass targets: {}; {}",note,!agree?"colour and depth disagree: not drawn":!inside?"the viewport reaches past them: not drawn":"the viewport is part of the targets (upscaling?): drawn into it");
        }
    }
    return agree&&inside;
}
struct TreeCellWait {std::chrono::steady_clock::time_point since,readyAt;std::uint32_t checked{};bool ready{},arrived{};};
std::unordered_map<const RE::TESObjectCELL*,TreeCellWait> treeCellWaits;
std::chrono::steady_clock::time_point treeCellsDrawn;
bool CellTreesLoaded(RE::TESObjectCELL* cell) {
    bool loaded=true;
    cell->ForEachReference([&](RE::TESObjectREFR* ref) {
        auto* base=ref?ref->GetBaseObject():nullptr;
        if(base&&base->Is(RE::FormType::Tree)&&!ref->IsDisabled()&&!ref->IsDeleted()&&!ref->Get3D()) {loaded=false;return RE::BSContainer::ForEachResult::kStop;}
        return RE::BSContainer::ForEachResult::kContinue;
    });
    return loaded;
}
bool GameTreeCells(CardHide& hide,std::uint32_t frame) {
    hide=CardHide{};
    auto* tes=RE::TES::GetSingleton();if(!tes||!tes->gridCells)return false;
    auto* grid=tes->gridCells;
    int x0=std::numeric_limits<int>::max(),y0=x0;bool any=false;
    for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y) {
        auto* cell=grid->GetCell(x,y);if(!cell||cell->IsInteriorCell())continue;
        const auto* c=cell->GetCoordinates();if(!c)continue;
        x0=std::min(x0,c->cellX);y0=std::min(y0,c->cellY);any=true;
    }
    if(!any)return false;
    hide.x0=x0;hide.y0=y0;hide.across=std::min(grid->length,32u);
    const auto now=std::chrono::steady_clock::now();
    const bool arrival=now-treeCellsDrawn>std::chrono::milliseconds(250);treeCellsDrawn=now;
    std::erase_if(treeCellWaits,[&](const auto& entry){
        for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y)if(grid->GetCell(x,y)==entry.first&&entry.first->IsAttached())return false;
        return true;
    });
    for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y) {
        auto* cell=grid->GetCell(x,y);if(!cell||cell->IsInteriorCell()||!cell->IsAttached())continue;
        const auto* c=cell->GetCoordinates();if(!c)continue;
        auto [it,added]=treeCellWaits.try_emplace(cell);auto& wait=it->second;
        if(added) {wait.since=now;wait.checked=frame-10;wait.arrived=arrival;}
        if(!wait.ready&&frame-wait.checked>=10) {
            wait.checked=frame;
            const double ms=std::chrono::duration<double,std::milli>(now-wait.since).count();
            if(CellTreesLoaded(cell)) {
                wait.ready=true;wait.readyAt=now;
                if(ms>0) {++treeCellStats.waited;treeCellStats.longestMs=std::max(treeCellStats.longestMs,ms);}
                else if(wait.arrived) {wait.readyAt=now-std::chrono::hours(1);++treeCellStats.atOnce;}
            }
            else if(ms>3000) {wait.ready=true;wait.readyAt=now;++treeCellStats.forced;}
        }
        if(!wait.ready)continue;
        const double t=treeCardFade>0?std::chrono::duration<double>(now-wait.readyAt).count()/treeCardFade:1.0;
        hide.Fade(c->cellX,c->cellY,t>=1?15u:static_cast<unsigned>(std::max(t,0.0)*15+0.5));
    }
    return true;
}
struct TreePass {bool valid{};std::uint32_t frame{};Constants constants{};CardWind sway{};CardHide hidden{};DepthWay way{};D3D11_VIEWPORT viewport{};CardShadow shadow{};CardLight light{};CrownRange crowns{};};
TreePass treePass;
void DrawTreeCards(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion,ID3D11DepthStencilView* depth,const Constants& constants,
    const CardLight& light,const CrownRange& crowns,const CardWind& sway,const CardHide& hidden,DepthWay way,const D3D11_VIEWPORT* viewport,bool depthDrawn=false,const CardShadow* shadow=nullptr) {
    std::string error;
    if(!treeCardRenderer.Draw(context,color,motion,depth,constants,light,sway,hidden,way,error,viewport,depthDrawn,shadow)) {treeCardDrawFailed=true;SKSE::log::error("NMN tree cards disabled: {}",error);return;}
    if(crowns.end>0&&!treeCrownDrawFailed&&!treeCrownRenderer.Draw(context,color,motion,depth,constants,light,sway,hidden,way,crowns,error,viewport,depthDrawn,shadow,treeCardRenderer.SetViews())) {
        treeCrownDrawFailed=true;SKSE::log::error("NMN tree crowns disabled (the cards draw every tree again): {}",error);
    }
}
CardShadow TreeShadow(const View& view,const Constants& constants) {
    CardShadow s;
    if(!shadowsOn||!treeCardShadows)return s;
    const float adjust[3]{view.adjust.x,view.adjust.y,view.adjust.z};
    ShadowFrame frame;
    s.map=SunShadow::Peek(adjust,constants.lightDirection,1.0f,frame);
    if(!s.map)return s;
    std::memcpy(s.proj,frame.proj,sizeof(s.proj));std::copy_n(frame.texel,4,s.texel);std::copy_n(frame.light,4,s.light);
    s.reach=frame.reach;std::copy_n(frame.ends,3,s.ends);
    ++treeShadowFrames;
    return s;
}
void RenderTrees(RE::BSGraphics::Renderer* renderer,ID3D11Device* device,ID3D11DeviceContext* context,const View& view,DepthWay way,std::uint32_t frame) {
    if(!treeCardsOn||treeCardDrawFailed||treeDrawnFrame==frame)return;
    std::string error;
    if(treeCardsPending) {
        auto pending=std::move(treeCardsPending);
        const auto started=std::chrono::steady_clock::now();
        if(!pending->models.empty()&&!pending->sets.empty()) {
            std::vector<CardSet> sets;std::string classes;std::size_t colours=0,normals=0;
            for(const auto& s:pending->sets) {
                sets.push_back({s.layout,s.count,s.colours.data(),s.normals.data(),s.normalDrop});
                colours+=s.colours.size();normals+=s.normals.size();
                classes+=fmt::format("{}{} cards at {}x{} ({:.1f} MiB)",classes.empty()?"":", ",s.count,s.layout.cellWidth,s.layout.cellHeight,(s.colours.size()+s.normals.size())/1048576.0);
            }
            if(!treeCardRenderer.SetCards(device,sets,pending->shapes,error)) {
                treeCardDrawFailed=true;SKSE::log::error("NMN tree cards disabled: {}",error);return;
            }
            treeCrownsUploadLogged=false;
            if(pending->crownUpload&&!treeCrownDrawFailed) {
                if(!treeCrownRenderer.Start(device,std::move(pending->crownUpload),error)) {
                    treeCrownDrawFailed=true;SKSE::log::error("NMN tree crowns disabled (the cards draw every tree): {}",error);
                }
            } else treeCrownRenderer.Reset();
            SKSE::log::info("NMN tree cards: {} cards on the GPU ({:.1f} MiB: colour {:.1f}, normals {:.1f}{}): {}; uploaded in {:.1f} ms",pending->models.size(),
                (colours+normals)/1048576.0,colours/1048576.0,normals/1048576.0,
                pending->normalDrop?fmt::format(" at 1/{} size",1u<<pending->normalDrop):std::string(" at full size (NMN_TreeCardHalfNormals=0)"),classes,
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
        }
    }
    if(treeInstancesPending) {
        auto instances=std::move(*treeInstancesPending);treeInstancesPending.reset();
        if(!treeCardRenderer.SetInstances(device,instances,error)) {treeCardDrawFailed=true;SKSE::log::error("NMN tree cards disabled: {}",error);return;}
        treeCrownRenderer.SetTrees(std::move(treeCrownTreesPending));
        treeDrawWorld=treeInstancesPendingWorld;
    }
    if(treeCrownRenderer.Uploading()&&!treeCrownDrawFailed) {
        if(!treeCrownRenderer.Upload(context,kCrownUploadBytes,error)) {treeCrownDrawFailed=true;SKSE::log::error("NMN tree crowns disabled (the cards draw every tree): {}",error);}
        else if(treeCrownRenderer.Ready()&&!treeCrownsUploadLogged) {
            treeCrownsUploadLogged=true;
            SKSE::log::info("NMN tree crowns: {} models on the GPU ({:.1f} MiB: meshes {:.1f}, {} textures {:.1f}), uploaded over {} frames (the longest {:.1f} ms); {} repeated shapes dropped ({} triangles; {} kept), {} trunk shapes with {} coarser levels, made ready in {:.0f} ms",
                treeCrownRenderer.Models(),(treeCrownRenderer.MeshBytes()+treeCrownRenderer.TextureBytes())/1048576.0,treeCrownRenderer.MeshBytes()/1048576.0,
                treeCrownRenderer.Textures(),treeCrownRenderer.TextureBytes()/1048576.0,treeCrownRenderer.UploadFrames(),treeCrownRenderer.UploadWorstMs(),
                treeCrownRenderer.RepeatedShapes(),treeCrownRenderer.RepeatedTriangles(),treeCrownRenderer.Triangles(),treeCrownRenderer.SimplifiedShapes(),treeCrownRenderer.Levels(),treeCrownRenderer.PrepareMs());
        }
    }
    if(!treeCardRenderer.Ready()||treeDrawWorld!=scene)return;
    CardHide hidden;if(!GameTreeCells(hidden,frame))return;
    auto& rt=renderer->GetRuntimeData();
    auto* color=reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV);
    auto* depth=reinterpret_cast<ID3D11DepthStencilView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].views[0]);
    D3D11_VIEWPORT viewport{};UINT viewports=1;context->RSGetViewports(&viewports,&viewport);
    if(viewports!=1||!TargetMatches(color,depth,viewport))return;
    Constants constants=DrawEnvironment();std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
    constants.adjust[0]=view.adjust.x;constants.adjust[1]=view.adjust.y;constants.adjust[2]=view.adjust.z;
    constants.camera[0]=view.position.x;constants.camera[1]=view.position.y;constants.camera[2]=view.position.z;
    ID3D11RenderTargetView* motion=nullptr;
    if(motionVectors&&MatrixUsable(view.viewProjNow)&&MatrixUsable(view.viewProjPrev)&&Valid(view.previousAdjust))
        motion=MotionTarget(color,reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMOTION_VECTOR].RTV));
    if(motion) {
        std::memcpy(constants.viewProjNow,view.viewProjNow.data(),64);std::memcpy(constants.viewProjPrev,view.viewProjPrev.data(),64);
        constants.prevAdjust[0]=view.previousAdjust.x;constants.prevAdjust[1]=view.previousAdjust.y;constants.prevAdjust[2]=view.previousAdjust.z;
        constants.motion[1]=1;
    }
    treeDrawnFrame=frame;
    const auto& air=wind.State();
    CardWind sway=treeWind;
    sway.now=CardAir{{air.a[1],air.a[2]},air.gust,treeSwayClock,{air.b[0],air.b[1]},air.b[2]};
    sway.prev=treeLastAir.valid?treeLastAir.air:sway.now;treeLastAir={sway.now,true};
    sway.fronts[0]=air.fronts[0];sway.fronts[1]=air.fronts[1];sway.frontStrength=air.frontAmplitude*windFronts;
    sway.gustSize=windConstants.gustScale;sway.frontLength=windConstants.frontLength;sway.frontWidth=windConstants.frontWidth;sway.stormSpeed=windConstants.stormSpeed;
    const CardShadow shadow=TreeShadow(view,constants);
    CardLight light=treeLight;CrownRange crowns;
    if(treeCrownsOn&&!treeCrownDrawFailed&&treeCrownRenderer.Ready()&&hidden.across>0) {
        crowns.end=(static_cast<float>(hidden.across/2)+0.5f)*4096.0f+treeCrownRing;crowns.blend=treeCrownBlend;
        crowns.leafPixels=treeCrownLeafPixels;crowns.leastShare=treeCrownLeastLeaves;crowns.trunkPixels=treeCrownTrunkPixels;
        light.crownEnd=crowns.end;light.crownBlend=crowns.blend;
    }
    treeCrownEnd=crowns.end;
    if(drawPass==DrawPass::DepthOnly) {
        for(unsigned eye=0;eye<eyeCount;++eye) {Constants c=constants;ForEye(c,eye);DrawTreeCards(context,nullptr,nullptr,depth,c,light,crowns,sway,hidden,way,eyeCount>1?&eyeDraws[eye].viewport:nullptr);}
        treePass.valid=true;treePass.frame=frame;treePass.constants=constants;treePass.sway=sway;treePass.hidden=hidden;treePass.way=way;treePass.viewport=viewport;
        treePass.shadow=shadow;treePass.light=light;treePass.crowns=crowns;
    } else for(unsigned eye=0;eye<eyeCount;++eye) {Constants c=constants;ForEye(c,eye);DrawTreeCards(context,color,motion,depth,c,light,crowns,sway,hidden,way,eyeCount>1?&eyeDraws[eye].viewport:nullptr,false,&shadow);}
}
void RenderTreeColour(RE::BSGraphics::State* graphics,RE::BSGraphics::Renderer* renderer) {
    if(!treePass.valid)return;
    treePass.valid=false;
    if(!graphics||!renderer||treePass.frame!=graphics->GetFrameCount()||treeCardDrawFailed)return;
    auto& rt=renderer->GetRuntimeData();auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);if(!context)return;
    auto* color=reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV);
    auto* depth=reinterpret_cast<ID3D11DepthStencilView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].views[0]);
    ID3D11RenderTargetView* motion=treePass.constants.motion[1]>0.5f?MotionTarget(color,reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMOTION_VECTOR].RTV)):nullptr;
    for(unsigned eye=0;eye<eyeCount;++eye) {
        Constants c=treePass.constants;ForEye(c,eye);
        DrawTreeCards(context,color,motion,depth,c,treePass.light,treePass.crowns,treePass.sway,treePass.hidden,treePass.way,eyeCount>1?&eyeDraws[eye].viewport:&treePass.viewport,true,&treePass.shadow);
    }
}
bool DrawFarGround(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11ShaderResourceView* sceneDepth,const View& view,const Constants& constants,bool reversed,std::string& error,const D3D11_VIEWPORT* viewport) {
    if(eyeCount<2)return farGround.Draw(context,color,sceneDepth,view,constants,farGroundMode,reversed,error,viewport);
    for(unsigned eye=0;eye<eyeCount;++eye) {
        Constants c=constants;ForEye(c,eye);
        if(!farGround.Draw(context,color,sceneDepth,eyeDraws[eye].view,c,farGroundMode,reversed,error,&eyeDraws[eye].viewport))return false;
    }
    return true;
}
void LogTufts() {if(const auto why=farGround.TakeTuftError();!why.empty())SKSE::log::error("{}; the far ground is painted without tufts",why);}
void Render() {
    if(!active||failed)return;
    auto waiting=[&](unsigned reason,const char* message) {
        if(!(waitingReasons&reason)) {SKSE::log::info("NMN grass waiting: {}",message);waitingReasons|=reason;}
    };
    auto* renderer=RE::BSGraphics::Renderer::GetSingleton();if(!renderer)return;
    auto& rt=renderer->GetRuntimeData();
    auto* device=reinterpret_cast<ID3D11Device*>(rt.forwarder);auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);
    if(!device||!context)return;
    const auto after=ReadCamera();
    auto camera=after.valid?after:before;camera.view.time=simulationTime;
    if(!camera.valid) {waiting(2,"renderer camera does not match the world-root camera");return;}
    auto* graphics=RE::BSGraphics::State::GetSingleton();
    if(!graphics||lastFrame==graphics->GetFrameCount())return;
    const DepthWay way=DepthFor(context,camera.view);
    eyeCount=camera.eyes;
    if(eyeCount>1) {
        D3D11_VIEWPORT full{};UINT count=1;context->RSGetViewports(&count,&full);
        for(unsigned eye=0;eye<2;++eye)eyeDraws[eye]={camera.eye[eye],HalfOf(full,eye)};
    }
    const bool stepCapture=capturedFrame!=graphics->GetFrameCount();capturedFrame=graphics->GetFrameCount();
    if(stepCapture&&enabled&&sceneCaptureMode&&!sceneCapture.Failed()) {
        StateGuard guard(context);std::string captureError;
        sceneCapture.Share(tilesWanted.load(std::memory_order_relaxed));
        sceneCapture.FollowLand(followEditedLand);
        sceneCapture.Update(device,context,simulationTime,center.x,center.y,center.z,scene,sceneTops,captureError);
        if(!captureError.empty()&&!captureErrorLogged) {SKSE::log::error("NMN scene capture disabled: {}",captureError);captureErrorLogged=true;}
        {std::lock_guard lock(grassViewLock);FillTiles(grassView);}
    }
    if(stepCapture&&treeCardBake.Started()&&!treeCardBake.Done()) {StateGuard guard(context);treeCardBake.Render(device,context);}
    if(stepCapture&&enabled&&farGrass&&farObjectsMode&&!farObjects.Failed()) {
        StateGuard guard(context);std::string objectsError;
        farObjects.Update(device,context,simulationTime,center.x,center.y,center.z,sceneTops,objectsError);
        if(!objectsError.empty()&&!farObjectsErrorLogged) {SKSE::log::error("NMN far objects disabled: {}",objectsError);farObjectsErrorLogged=true;}
    }
    RenderTrees(renderer,device,context,camera.view,way,graphics->GetFrameCount());
    if(!enabled)return;
    if(world.RootCount()==0) {waiting(1,"terrain generation has no accepted roots yet; inspect loaded terrain tile count and filter counters");return;}
    auto* color=reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV);
    auto* depth=reinterpret_cast<ID3D11DepthStencilView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].views[0]);
    D3D11_VIEWPORT viewport{};UINT viewports=1;context->RSGetViewports(&viewports,&viewport);
    if(viewports!=1||!TargetMatches(color,depth,viewport)) {waiting(4,"main colour/depth targets or viewport do not match");return;}
    std::string error;
    if(device!=pipelineDevice.Get()) {
        if(!pipeline.Create(device,limits.maxBlades,error)) {failed=true;SKSE::log::error("NMN grass disabled: {}",error);return;}
        farPipeline=Pipeline{};farPipelineReady=false;farFailed=false;farResident=false;farPending.reset();ResetFarRegion(true);
        pipelineDevice=device;SKSE::log::info("NMN owned grass pipeline created");
        pipeline.SetTelemetryInterval(kTelemetryFrames);
    }
    const auto started=std::chrono::steady_clock::now();
    Constants constants=DrawEnvironment();std::memcpy(constants.view,camera.view.view.data(),64);std::memcpy(constants.projection,camera.view.projection.data(),64);
    GrassFieldNormal(constants.view,earlyNormal);
    constants.adjust[0]=camera.view.adjust.x;constants.adjust[1]=camera.view.adjust.y;constants.adjust[2]=camera.view.adjust.z;
    constants.time=windClock;constants.debugLod=debugLod?1.0f:0.0f;
    constants.debugScale=debugScale;
    const auto& air=wind.State();
    const auto& previousAir=lastWind.valid?lastWind.state:air;
    WindFrame windFrame;
    CopyWind(windFrame.nowA,windFrame.nowB,air);CopyWind(windFrame.prevA,windFrame.prevB,previousAir);
    windFrame.shape[0]=windBend;windFrame.shape[1]=1.0f/(kWindReference*kWindReference);windFrame.shape[2]=kLargestWindBend;windFrame.shape[3]=windBend>0?1.0f:0.0f;
    windFrame.scale[0]=1.0f/windConstants.gustScale;windFrame.scale[1]=1.0f/windConstants.turbulenceScale;windFrame.scale[2]=air.gust;windFrame.scale[3]=previousAir.gust;
    pipeline.SetWind(windFrame);
    const float frontsA[4]{air.fronts[0],air.fronts[1],air.fronts[2],air.fronts[3]};
    const float frontsB[4]{air.frontMix,windBend>0?air.frontAmplitude*windFronts:0.0f,1.0f/windConstants.frontLength,1.0f/windConstants.frontWidth};
    pipeline.SetFronts(frontsA,frontsB);
    const float burstA[4]{air.bursts[0],air.bursts[1],previousAir.bursts[0],previousAir.bursts[1]};
    const float burstB[4]{1.0f/windConstants.burstSpacing,1.0f/windConstants.burstWidth,windBend>0?air.bursts[2]:0.0f,air.burstRate};
    pipeline.SetBursts(burstA,burstB);
    const float honamiA[4]{air.honami[0],air.honami[1],previousAir.honami[0],previousAir.honami[1]};
    const float honamiB[4]{1.0f/windConstants.honamiSpacing,1.0f/windConstants.honamiPatch,windBend>0?air.honami[2]:0.0f,air.honami[3]};
    pipeline.SetHonami(honamiA,honamiB);
    const float buffetA[4]{air.buffet[0],air.buffet[1],previousAir.buffet[0],previousAir.buffet[1]};
    const float buffetB[4]{1.0f/windConstants.buffetScale,windBend>0?air.buffet[2]:0.0f,air.buffet[3],previousAir.buffet[3]};
    pipeline.SetBuffet(buffetA,buffetB);
    constants.motion[0]=windFlutter;constants.motion[2]=windLean;constants.surface[0]=colourPatches;constants.surface[1]=sheen;constants.surface[2]=windPale;
    constants.prevAdjust[3]=lastWind.valid?lastWind.clock:windClock;
    ID3D11RenderTargetView* motion=nullptr;
    if(motionVectors&&MatrixUsable(camera.view.viewProjNow)&&MatrixUsable(camera.view.viewProjPrev)&&Valid(camera.view.previousAdjust))
        motion=MotionTarget(color,reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMOTION_VECTOR].RTV));
    if(motion) {
        std::memcpy(constants.viewProjNow,camera.view.viewProjNow.data(),64);std::memcpy(constants.viewProjPrev,camera.view.viewProjPrev.data(),64);
        constants.prevAdjust[0]=camera.view.previousAdjust.x;constants.prevAdjust[1]=camera.view.previousAdjust.y;constants.prevAdjust[2]=camera.view.previousAdjust.z;
        constants.motion[1]=1;
    }
    pipeline.SetMotionTarget(motion);
    pipeline.SetNearThinning(center,densitySettings.thinning);
    lastWind={air,windClock,true};
    {
        float contactA[4]{},contactB[4]{},contactC[4]{},contactD[4]{},contactE[4]{};std::uint32_t contactOrigin[4]{};
        if(contactEnabled&&!contactFailed) {
            if(device!=contactDevice) {
                const auto layout=Contact::LayoutFor(contactSettings.range,contactSettings.cellSize);
                if(!contactGpu.Create(device,layout,error)) {contactFailed=true;SKSE::log::error("NMN contact disabled: {}",error);error.clear();}
                else {contactDevice=device;SKSE::log::info("NMN contact field: {} x {} cells of {:.1f} units, reaching {:.0f} units from the player, {:.1f} MiB",layout.texels,layout.texels,layout.cellSize,layout.Reach(),contactGpu.CellBytes()/1048576.0);}
            }
            if(contactGpu.Created()) {
                StateGuard guard(context);
                if(!contactGpu.Update(context,contactPending,contactSettings,error)&&!contactErrorLogged) {SKSE::log::error("NMN contact: {}",error);contactErrorLogged=true;}
                error.clear();
            }
            if(const auto& f=contactGpu.Frame();f.valid) {
                contactA[0]=f.posOffset[0];contactA[1]=f.posOffset[1];contactA[2]=f.world;contactA[3]=static_cast<float>(f.texels);
                contactB[0]=f.eye[0];contactB[1]=f.eye[1];contactB[2]=f.eye[2];contactB[3]=1;
                contactC[0]=contactSettings.depth;contactC[1]=contactSettings.recovery;contactC[2]=contactSettings.lay;contactC[3]=contactPending.deltaSeconds;
                contactD[0]=contactSettings.sway;contactD[1]=contactSettings.swayCycles;contactD[2]=contactSettings.swaySeconds;contactD[3]=0.85f;
                contactOrigin[0]=f.arrayOrigin[0];contactOrigin[1]=f.arrayOrigin[1];contactOrigin[2]=f.texels;contactOrigin[3]=contactGpu.MoverCount();
                contactE[0]=contactSettings.trailSeconds;contactE[1]=contactSettings.trailHeight;contactE[2]=contactSettings.splay;contactE[3]=contactSettings.fatigueSeconds;
            }
        }
        pipeline.SetContact(contactGpu.Cells(),contactGpu.Active(),contactGpu.Movers(),contactA,contactB,contactC,contactD,contactOrigin,contactE);
        float pushA[4]{},pushB[4]{};
        if(const auto& p=contactGpu.Push();contactEnabled&&p.valid) {pushA[0]=p.uvOrigin[0];pushA[1]=p.uvOrigin[1];pushA[2]=1.0f/p.world;pushA[3]=1;pushB[0]=p.reach;pushB[1]=Contact::kPlantPushShare;}
        pushB[2]=contactEnabled?contactSettings.mess:0.0f;
        pushB[3]=contactEnabled?contactSettings.plantEase:0.0f;
        pipeline.SetPush(contactEnabled?contactGpu.PushNow():nullptr,contactEnabled?contactGpu.PushPrev():nullptr,pushA,pushB);
    }
    bool freshBurns=false,freshCuts=false;
    {
        float marksA[4]{};std::uint32_t marksT[4]{};
        const auto regrow=Marks::RegrowTicks(fireRegrowSeconds);
        if(contactEnabled&&contactSettings.fire&&!marksFailed) {
            if(device!=marksDevice) {
                if(!marksGpu.Create(device,error)) {marksFailed=true;SKSE::log::error("NMN fire disabled: {}",error);error.clear();}
                else marksDevice=device;
            }
            if(marksGpu.Created()) {
                StateGuard guard(context);
                if(!marksGpu.Update(context,marksStore,marksSpace,center.x,center.y,regrow,error)&&!marksErrorLogged) {SKSE::log::error("NMN fire: {}",error);marksErrorLogged=true;}
                error.clear();freshBurns=marksGpu.FreshBurns();if(freshBurns)++burnEventFrames;
                marksGpu.Constants(marksNow,regrow,marksA,marksT);
            }
        }
        pipeline.SetMarks(marksGpu.End(),marksGpu.Start(),marksA,marksT);farPipeline.SetMarks(marksGpu.End(),marksGpu.Start(),marksA,marksT);
    }
    {
        float cutsC[4]{},cutsD[4]{};std::uint32_t cutsU[4]{};
        const float rate=Marks::CutRate(cutRegrowSeconds);
        if(contactEnabled&&contactSettings.cutting&&!marksFailed) {
            if(device!=marksDevice) {
                if(!marksGpu.Create(device,error)) {marksFailed=true;SKSE::log::error("NMN marks disabled: {}",error);error.clear();}
                else marksDevice=device;
            }
            if(marksGpu.Created()) {
                StateGuard guard(context);
                if(!marksGpu.UpdateCuts(context,cutStore,marksSpace,center.x,center.y,rate,error)&&!cutsErrorLogged) {SKSE::log::error("NMN cuts: {}",error);cutsErrorLogged=true;}
                error.clear();freshCuts=marksGpu.FreshCuts();if(freshCuts)++cutEventFrames;
                marksGpu.CutConstants(marksNow,rate,cutsC,cutsD,cutsU);
            }
        }
        pipeline.SetCuts(marksGpu.CutZero(),cutsC,cutsD,cutsU);farPipeline.SetCuts(marksGpu.CutZero(),cutsC,cutsD,cutsU);
    }
    {
        float bloodA[4]{};std::uint32_t bloodT[4]{};
        const auto life=Marks::RegrowTicks(bloodSeconds);
        if(!bloodStore.All().empty()&&!bloodFailed) {
            if(device!=bloodDevice) {
                if(!bloodGpu.Create(device,error)) {bloodFailed=true;SKSE::log::error("NMN blood disabled: {}",error);error.clear();}
                else bloodDevice=device;
            }
            if(bloodGpu.Created()) {
                if(life!=bloodLifeDrawn) {bloodGpu.Reset();bloodLifeDrawn=life;}
                StateGuard guard(context);
                if(!bloodGpu.Update(context,bloodStore,marksSpace,center.x,center.y,life,error)&&!bloodErrorLogged) {SKSE::log::error("NMN blood: {}",error);bloodErrorLogged=true;}
                error.clear();
                bloodGpu.Constants(bloodWash,life,bloodDry,bloodA,bloodT);
            }
        }
        pipeline.SetBlood(bloodGpu.End(),bloodGpu.Made(),bloodA,bloodT);farPipeline.SetBlood(bloodGpu.End(),bloodGpu.Made(),bloodA,bloodT);
    }
    {
        ShadowFrame shadow{};ID3D11ShaderResourceView* shadowMap=nullptr;ID3D11ShaderResourceView* shadowRest=nullptr;
        if(shadowsOn) {const float adjust[3]{camera.view.adjust.x,camera.view.adjust.y,camera.view.adjust.z};shadowMap=SunShadow::Read(adjust,constants.lightDirection,shadowStrength,shadow,shadowRest);}
        pipeline.SetShadow(shadowMap,shadow,shadowRest);farPipeline.SetShadow(shadowMap,shadow,shadowRest);
    }
    const auto frameNumber=static_cast<std::uint32_t>(graphics->GetFrameCount());
    pipeline.SetFrame(frameNumber);
    pipeline.WantEvents(eventsAsked.load(std::memory_order_relaxed)&&contactEnabled&&(contactSettings.fire||contactSettings.cutting)&&!marksFailed);
    pipeline.SetEventInputs(marksGpu.EndBefore(),freshBurns,marksGpu.CutBefore(),marksGpu.CutVelocity(),freshCuts);
    auto farConstants=constants;
    farConstants.appearance[2]=environment.appearance[2]*0.3f;
    farConstants.shape[1]=1.0f;
    farConstants.shape[3]=0.5f;
    farConstants.wind[3]=0.45f;
    {
        std::string atlasError;
        if(!surfaceAtlas.Update(device,surfaceImage,atlasError)) {SKSE::log::error("NMN surface atlas: {}; drawn without",atlasError);surfaceImage=nullptr;surfaceAtlas.Update(device,nullptr,atlasError);}
        pipeline.SetSurface(surfaceAtlas.View());farPipeline.SetSurface(nullptr);
        pipeline.SetDepthTiers(static_cast<unsigned>(depthPassTiers));farPipeline.SetDepthTiers(static_cast<unsigned>(depthPassTiers));
        farConstants.detail[0]=0;
    }
    if(farGrass&&farGroundMode&&!farGroundFailed) {
        if(device!=farGroundDevice) {
            if(!farGround.Create(device,error)) {farGroundFailed=true;SKSE::log::error("NMN far ground disabled: {}",error);error.clear();}
            else {farGroundDevice=device;farGround.SetTelemetryInterval(kTelemetryFrames);}
        }
        if(farGround.Created()) {
            farGround.SetFrame(frameNumber);
            if(farGroundPending) {farGround.Stage(std::move(*farGroundPending));farGroundPending.reset();}
            bool swapped=false;farGround.Continue(context,swapped);
            if(swapped) {
                const auto& u=farGround.LastUpload();
                SKSE::log::info("NMN far ground on the GPU: cells {}..{} x {}..{}, {:.0f} MiB in {} frames, CPU {:.2f} ms total, {:.2f} ms worst frame",farGround.OriginX(),farGround.OriginX()+static_cast<int>(GroundMap::kCells)-1,farGround.OriginY(),farGround.OriginY()+static_cast<int>(GroundMap::kCells)-1,
                    GroundMap::kSize*GroundMap::kSize*4/1048576.0,u.frames,u.totalMs,u.worstMs);
                farGround.TakeUpload();
            }
            farGround.SetBreakup(farGroundBreakup);farGround.SetRelief(farGroundBump,farTufts,farTuftsEnd);
            {
                static std::array<GroundSpeciesPaint,kMaxSpecies> rows;std::size_t count=1;
                auto look=[](GroundSpeciesPaint& row,const float* rg,const float* tg,const float* rd,const float* td,float dry) {
                    std::copy_n(rg,3,row.rootGreen);std::copy_n(tg,3,row.tipGreen);std::copy_n(rd,3,row.rootDry);std::copy_n(td,3,row.tipDry);
                    row.rootGreen[3]=dry;row.tipGreen[3]=1;
                };
                auto tall=[](float least,float most){return (least*1.15f+most*1.2f)*0.5f;};
                look(rows[0],environment.rootGreen,environment.tipGreen,environment.rootDry,environment.tipDry,environment.appearance[0]);
                rows[0].rootDry[3]=tall(limits.heightMin,limits.heightMax);
                for(const auto& s:speciesLooks) {
                    if(count==rows.size())break;
                    auto& row=rows[count++];row={};
                    if(s.plant&&plantSet&&s.plantIndex<plantSet->plants.size()) {
                        const auto& p=plantSet->plants[s.plantIndex];
                        for(float* c:{row.rootGreen,row.tipGreen,row.rootDry,row.tipDry})std::copy_n(p.farColor,3,c);
                        row.rootGreen[3]=0;row.tipGreen[3]=std::clamp(p.farCoverage*2,0.25f,1.0f);
                        row.rootDry[3]=p.height*(p.scaleMin+p.scaleMax)*0.5f;
                    } else {
                        const auto& v=s.look;
                        const float rg[3]{v.root.r,v.root.g,v.root.b},tg[3]{v.tip.r,v.tip.g,v.tip.b},rd[3]{v.dryRoot.r,v.dryRoot.g,v.dryRoot.b},td[3]{v.dryTip.r,v.dryTip.g,v.dryTip.b};
                        look(row,rg,tg,rd,td,v.dryMix);row.rootDry[3]=tall(v.heightMin,v.heightMax);
                    }
                }
                farGround.SetPaint(farMixes,{rows.data(),count},farPatches.units);
            }
            {
                const float windA[4]{air.a[1],air.a[2],air.b[0],air.b[1]};
                const float windB[4]{air.b[2]*0.5f,windBend/(kWindReference*kWindReference),kLargestWindBend,windPale};
                farGround.SetWind(windA,windB,frontsA,frontsB);
            }
            auto groundConstants=farConstants;
            groundConstants.camera[0]=camera.view.position.x;groundConstants.camera[1]=camera.view.position.y;groundConstants.camera[2]=camera.view.position.z;
            auto* sceneDepth=reinterpret_cast<ID3D11ShaderResourceView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].depthSRV);
            if(drawPass==DrawPass::DepthOnly) {colourPass.ground=true;colourPass.groundConstants=groundConstants;}
            else if(!DrawFarGround(context,color,sceneDepth,camera.view,groundConstants,way.values,error,&viewport)) {farGroundFailed=true;SKSE::log::error("NMN far ground disabled: {}",error);error.clear();}
            LogTufts();
        }
    }
    {
        static std::array<SpeciesRow,kMaxSpecies-1> nearRows,farRows;std::size_t n=0;
        for(const auto& s:speciesLooks) {
            if(n==nearRows.size())break;
            Constants c=constants;Limits l=limits;ApplyLook(s.look,l,c);
            nearRows[n]=MakeSpeciesRow(c,l);
            if(s.plant)nearRows[n].extra[2]=static_cast<float>(s.plantIndex+1);
            Constants f=c;f.appearance[2]=c.appearance[2]*0.3f;f.shape[1]=1.0f;f.shape[3]=0.5f;
            farRows[n]=MakeSpeciesRow(f,FarLimitsFor(l));
            if(s.plant)farRows[n].extra[2]=static_cast<float>(s.plantIndex+1);
            ++n;
        }
        pipeline.SetSpecies({nearRows.data(),n});farPipeline.SetSpecies({farRows.data(),n});
        pipeline.SetPlants(plantSet);farPipeline.SetPlants(plantSet);
        plantTextures.Make(device);
        {auto textures=plantTextures.Views();farPipeline.SetPlantTextures(textures);pipeline.SetPlantTextures(std::move(textures));}
    }
    {
        NMN_Grass_View v{};
        if(const auto& f=contactGpu.Frame();contactEnabled&&!contactFailed&&f.valid&&contactGpu.Cells()&&contactGpu.Active()) {
            v.contactOn=1;v.contactCells=contactGpu.Cells();v.contactActive=contactGpu.Active();
            std::copy_n(f.eye,3,v.contactEye);v.contactWorld=f.world;std::copy_n(f.posOffset,2,v.contactOffset);std::copy_n(f.arrayOrigin,2,v.contactOrigin);
            v.contactTexels=f.texels;v.contactCellSize=contactSettings.cellSize;
        }
        if(farGround.Created()&&farGround.MapView()) {
            v.groundOn=1;v.ground=farGround.MapView();v.groundOriginX=farGround.OriginX();v.groundOriginY=farGround.OriginY();
            v.groundTexel=GroundMap::kTexel;v.groundTexels=GroundMap::kSize;v.groundHeightRange=GroundMap::kHeightRange;
        }
        std::copy_n(windFrame.nowA,4,v.windA);std::copy_n(windFrame.nowB,4,v.windB);
        v.gustScaleInv=windFrame.scale[0];v.swirlScaleInv=windFrame.scale[1];v.gustAmplitude=windFrame.scale[2];
        std::copy_n(frontsA,4,v.frontsA);std::copy_n(frontsB,4,v.frontsB);v.frontsB[1]=air.frontAmplitude*windFronts;
        v.marksNow=marksNow;v.ticksPerSecond=static_cast<float>(Marks::kTicksPerSecond);
        if(const auto& f=marksGpu.Frame();contactEnabled&&contactSettings.fire&&f.valid&&marksGpu.End()&&marksGpu.Start()) {
            v.marksOn=1;v.burnEnd=marksGpu.End();v.burnStart=marksGpu.Start();
            v.burnCorner[0]=static_cast<float>(f.corner[0]);v.burnCorner[1]=static_cast<float>(f.corner[1]);v.burnTexel=Marks::kTexel;v.burnTexels=Marks::kTexels;
            v.burnRegrowTicks=Marks::RegrowTicks(fireRegrowSeconds);v.emberTicks=static_cast<std::uint32_t>(Marks::kEmberSeconds*Marks::kTicksPerSecond);
        }
        if(const auto& f=marksGpu.CutFrame();contactEnabled&&contactSettings.cutting&&f.valid&&marksGpu.CutZero()) {
            v.cutsOn=1;v.cutZero=marksGpu.CutZero();
            v.cutCorner[0]=static_cast<float>(f.corner[0]);v.cutCorner[1]=static_cast<float>(f.corner[1]);v.cutTexel=Marks::kCutTexel;v.cutTexels=Marks::kCutTexels;
            v.cutRate=Marks::CutRate(cutRegrowSeconds);
        }
        if(const auto& s=pipeline.GrassSelection();s.EventsOn()) {
            v.eventsOn=1;v.events=s.Events();v.eventCount=s.EventCount();v.eventCapacity=Selection::kEventCapacity;v.eventSerial=s.EventSerial();
        }
        FillTiles(v);
        std::lock_guard lock(grassViewLock);grassView=v;
    }
    BuildMeshFrame();pipeline.SetMeshPlants(meshPlantsOn?&meshWorld:nullptr,meshFrame.rows.empty()?nullptr:&meshFrame);
    bool drawn;
    {
        Constants c=constants;ForEye(c,0);
        drawn=pipeline.DrawGenerated(context,color,depth,world,camera.view,c,way.tests,error,drawPass,eyeCount>1?&eyeDraws[0].viewport:nullptr);
        if(drawn&&eyeCount>1) {c=constants;ForEye(c,1);drawn=pipeline.DrawAgain(context,color,depth,camera.view,c,way.tests,error,drawPass,&eyeDraws[1].viewport);}
    }
    if(!drawn) {failed=true;ClearGrassView();SKSE::log::error("NMN grass disabled: {}",error);return;}
    TakeMeshStatistics(pipeline.MeshStatistics());
    if(auto meshError=pipeline.TakeMeshError();!meshError.empty()) {meshPlantsOn=false;meshFrame.Clear();SKSE::log::error("NMN mesh plants disabled: {}",meshError);}
    if(drawPass==DrawPass::DepthOnly) {colourPass.valid=true;colourPass.frame=graphics->GetFrameCount();colourPass.view=camera.view;colourPass.constants=constants;colourPass.way=way;colourPass.farPool=false;colourPass.viewport=viewport;}
    if(const auto& s=pipeline.GrassSelection();s.EventsOn()) {std::lock_guard lock(grassViewLock);grassView.eventsOn=1;grassView.events=s.Events();grassView.eventCount=s.EventCount();grassView.eventCapacity=Selection::kEventCapacity;grassView.eventSerial=s.EventSerial();}
    if(farGrass&&(farPending||farResident)&&!farFailed) {
        if(!farPipelineReady) {
            if(!farPipeline.Create(device,FarLimits().maxBlades,error)) {farFailed=true;SKSE::log::error("NMN far grass disabled: {}",error);}
            else {farPipelineReady=true;farPipeline.SetTelemetryInterval(kTelemetryFrames);SKSE::log::info("NMN separate far grass pipeline created");}
        }
        if(farPipelineReady&&farPending) {
            farRoots=farPending->roots;farTiles=farPending->tiles;farThinning=farPending->thinning;
            farPipeline.StagePlacement(FarLimits(),std::move(farPending->snapshot),farPending->validated);farPending.reset();farResident=true;
        }
        if(farPipelineReady) {
            farPipeline.SetFrame(frameNumber);
            farPipeline.SetWind(windFrame);farPipeline.SetFronts(frontsA,frontsB);farPipeline.SetBursts(burstA,burstB);farPipeline.SetHonami(honamiA,honamiB);farPipeline.SetBuffet(buffetA,buffetB);farPipeline.SetMotionTarget(motion);
            farPipeline.SetThinning(farThinning.fullDistance,farThinning.keepScale,farThinning.active);
            farPipeline.SetHandover(CurrentFarHandover());
            float objectsA[4]{},objectsB[4]{};farObjects.Constants(farObjectsMode,objectsA,objectsB);
            farPipeline.SetObjects(farObjects.Depth(),farObjects.Near(),objectsA,objectsB);
            Constants c=farConstants;ForEye(c,0);
            bool farDrawn=farPipeline.DrawStaged(context,color,depth,camera.view,c,way.tests,error,drawPass,eyeCount>1?&eyeDraws[0].viewport:nullptr);
            if(farDrawn&&eyeCount>1) {c=farConstants;ForEye(c,1);farDrawn=farPipeline.DrawAgain(context,color,depth,camera.view,c,way.tests,error,drawPass,&eyeDraws[1].viewport);}
            if(!farDrawn) {farFailed=true;SKSE::log::error("NMN far grass disabled: {}",error);}
            if(drawPass==DrawPass::DepthOnly) {colourPass.farPool=true;colourPass.farConstants=farConstants;}
            if(const auto& staged=farPipeline.Staging();staged.completed) {
                SKSE::log::info("NMN far pool on the GPU: {} roots / {} tiles, {:.1f} MiB in {} frames, CPU {:.2f} ms total, {:.2f} ms worst frame",farRoots,farTiles,staged.bytes/1048576.0,staged.frames,staged.totalMs,staged.worstMs);
                farPipeline.TakeStagingReport();
            }
        }
    }
    lastFrame=graphics->GetFrameCount();
    if(logFrames++%300==0) {
        // A second eye reuses the selection. Count it and any later colour draws in the frame they ran in.
        const auto cost=CostOfFrame(std::array{&pipeline.DrawTimes(),&farPipeline.DrawTimes(),&pipeline.ColourTimes(),&farPipeline.ColourTimes(),&farGround.GroundTimes(),&farGround.TuftTimes(),&pipeline.CasterTimes()});
        auto part=[&](std::size_t pass,const GpuTiming& timing) {return cost.ran[pass]?fmt::format("{:.3f} (average {:.3f}, worst {:.3f})",cost.ms[pass],timing.Average(),timing.worst):std::string("not drawn");};
        if(cost.known)SKSE::log::info("NMN GPU cost of frame {}, {} frames ago: {:.3f} ms in all: selection and first draw near {:.3f} and far {:.3f}, further draws (colour pass or second eye) near {} and far {}, far ground {}, far tufts {}, grass shadows {}; one frame in {} timed",
            cost.frame,lastFrame-cost.frame,cost.total,cost.ms[0],cost.ms[1],part(2,pipeline.ColourTiming()),part(3,farPipeline.ColourTiming()),part(4,farGround.GroundTiming()),part(5,farGround.TuftTiming()),part(6,pipeline.Casters()),kTelemetryFrames);
        const auto& sample=pipeline.Statistics();const auto& gpu=sample.stats;
        const auto& probe=gpu.probes[gpu.blades[0]?0:gpu.blades[1]?1:gpu.blades[2]?2:3];
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        SKSE::log::info("NMN GPU grass: stored {} terrain-generated roots / {} tiles; full placement uploads {}; root records {}; tile records {}; upload calls {} / {:.2f} MiB; resident slots {}/{}; prepare+submit CPU {:.2f} ms; delayed GPU sample {}: {} visible roots / {} visible tiles, blades {}/{}/{}/{}, capped {}, pressed by contact {}, plants {}/{}/{} in {} draws (over capacity {}), selection {:.3f} ms, draw {:.3f} ms",
            world.RootCount(),world.TileCount(),pipeline.Uploads(),pipeline.RootPatches(),pipeline.TilePatches(),pipeline.PlacementCalls(),pipeline.PlacementBytes()/1048576.0,world.RootSlots(),world.TileSlots(),ms,sample.serial,gpu.roots,gpu.tiles,gpu.blades[0],gpu.blades[1],gpu.blades[2],gpu.blades[3],gpu.dropped,gpu.pressedBlades,gpu.plants[0],gpu.plants[1],gpu.plants[2],pipeline.PlantDraws(),gpu.plantsDropped,sample.selectionMs,sample.drawMs);
        SKSE::log::info("NMN visibility sample {}: depth-passing samples {}; clumps rejected inside visible tiles {}; blade heights {:.3f}/{:.3f}/{:.3f}/{:.3f}, widths {:.3f}/{:.3f}/{:.3f}/{:.3f}; GPU time {:.3f}, birth {:.3f}; sampled root {:.1f}/{:.1f}/{:.1f}, distance {:.1f}",sample.serial,sample.passedSamples,gpu.culledRoots,gpu.probes[0].height,gpu.probes[1].height,gpu.probes[2].height,gpu.probes[3].height,gpu.probes[0].width,gpu.probes[1].width,gpu.probes[2].width,gpu.probes[3].width,probe.time,probe.birth,probe.root.x,probe.root.y,probe.root.z,probe.distance);
        SKSE::log::info("NMN LOD budget sample {}: requested blades {}/{}/{}/{}; selected {}/{}/{}/{}; dropped {}/{}/{}/{} (near/middle/far/outer)",sample.serial,gpu.requestedBlades[0],gpu.requestedBlades[1],gpu.requestedBlades[2],gpu.requestedBlades[3],gpu.blades[0],gpu.blades[1],gpu.blades[2],gpu.blades[3],gpu.requestedBlades[0]-gpu.blades[0],gpu.requestedBlades[1]-gpu.blades[1],gpu.requestedBlades[2]-gpu.blades[2],gpu.requestedBlades[3]-gpu.blades[3]);
        if(farResident&&farPipelineReady&&!farFailed) {
            const auto& farSample=farPipeline.Statistics();const auto& fg=farSample.stats;
            SKSE::log::info("NMN far GPU: resident {} roots / {} tiles; visible {} roots / {} tiles; {} roots in view under an object's surface ({}); requested blades {}/{}/{}/{}; selected {}/{}/{}/{}; dropped {}; plants {}/{} in {} draws (over capacity {}); selection {:.3f} ms, draw {:.3f} ms",farRoots,farTiles,fg.roots,fg.tiles,fg.objectRoots,farObjectsMode==2?"marked red":farObjectsMode==1?"left out":"off",fg.requestedBlades[0],fg.requestedBlades[1],fg.requestedBlades[2],fg.requestedBlades[3],fg.blades[0],fg.blades[1],fg.blades[2],fg.blades[3],fg.dropped,fg.plants[1],fg.plants[2],farPipeline.PlantDraws(),fg.plantsDropped,farSample.selectionMs,farSample.drawMs);
            if(farGround.TuftsDrawn())SKSE::log::info("NMN far tufts: {} placed in {} cells in view, the last frame drawn",farGround.TuftsDrawn(),farGround.TuftTiles());
            SKSE::log::info("NMN far visibility: depth-passing samples {}; fourth-tier probe height {:.2f}, width {:.2f}, distance {:.1f}",farSample.passedSamples,fg.probes[3].height,fg.probes[3].width,fg.probes[3].distance);
        }
    }
}
struct UpdateHook {
    static void Thunk(RE::Main* main,float delta) {original(main,delta);std::scoped_lock guard(frameLock);Update();}
    static inline REL::Relocation<decltype(Thunk)> original;
};
struct TextureSlots {
    static constexpr UINT kSlots=32;
    ID3D11DeviceContext* context;ID3D11ShaderResourceView* vs[kSlots]{};ID3D11ShaderResourceView* ps[kSlots]{};
    explicit TextureSlots(ID3D11DeviceContext* c):context(c) {context->VSGetShaderResources(0,kSlots,vs);context->PSGetShaderResources(0,kSlots,ps);}
    ~TextureSlots() {
        context->VSSetShaderResources(0,kSlots,vs);context->PSSetShaderResources(0,kSlots,ps);
        for(auto* p:vs)if(p)p->Release();
        for(auto* p:ps)if(p)p->Release();
    }
    TextureSlots(const TextureSlots&)=delete;TextureSlots& operator=(const TextureSlots&)=delete;
};
void RenderColour(bool beforeEffects=false) {
    auto* graphics=RE::BSGraphics::State::GetSingleton();auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
    RenderTreeColour(graphics,renderer);
    if(!colourPass.valid||!graphics||!renderer||colourPass.frame!=graphics->GetFrameCount()) {colourPass.valid=false;return;}
    colourPass.valid=false;
    auto& rt=renderer->GetRuntimeData();auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);
    auto* color=reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV);
    auto* depth=reinterpret_cast<ID3D11DepthStencilView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].views[0]);
    if(!context||failed)return;
    std::optional<TextureSlots> slots;if(beforeEffects)slots.emplace(context);
    std::string error;
    if(colourPass.ground&&farGround.Created()&&!farGroundFailed) {
        auto* sceneDepth=reinterpret_cast<ID3D11ShaderResourceView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].depthSRV);
        if(!DrawFarGround(context,color,sceneDepth,colourPass.view,colourPass.groundConstants,colourPass.way.values,error,&colourPass.viewport)) {farGroundFailed=true;SKSE::log::error("NMN far ground disabled: {}",error);error.clear();}
    }
    LogTufts();colourPass.ground=false;
    for(unsigned eye=0;eye<eyeCount;++eye) {
        const D3D11_VIEWPORT* port=eyeCount>1?&eyeDraws[eye].viewport:&colourPass.viewport;
        Constants c=colourPass.constants;ForEye(c,eye);
        if(!pipeline.DrawSelected(context,color,depth,colourPass.view,c,colourPass.way.tests,error,port)) {failed=true;ClearGrassView();SKSE::log::error("NMN grass disabled: {}",error);return;}
        c=colourPass.farConstants;ForEye(c,eye);
        if(colourPass.farPool&&farPipelineReady&&!farFailed&&!farPipeline.DrawSelected(context,color,depth,colourPass.view,c,colourPass.way.tests,error,port)) {farFailed=true;SKSE::log::error("NMN far grass disabled: {}",error);}
    }
    ++colourDrawn;if(beforeEffects)++colourBeforeEffectsFrames;
}
struct ShadowMapsHook {
    static void Thunk() {
        original();
        if(!shadowsOn||!active||failed)return;
        auto* renderer=RE::BSGraphics::Renderer::GetSingleton();if(!renderer)return;
        auto& rt=renderer->GetRuntimeData();
        auto* device=reinterpret_cast<ID3D11Device*>(rt.forwarder);auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);
        std::scoped_lock guard(frameLock);
        const bool casting=grassShadows&&enabled&&device==pipelineDevice.Get();
        // Plants and tree cards sample all cascades through a single pixel shader view.
        const bool readers=(treeCardsOn&&treeCardShadows)||meshPlantsOn||(plantSet&&!plantSet->plants.empty());
        SunShadow::Capture(device,context,casting&&pipeline.CastersReady(),readers);
        if(casting) {
            if(!pipeline.CastersReady())castOff="no grass drawn yet";
            else {
                ID3D11DepthStencilView* depth=nullptr;D3D11_VIEWPORT viewport{};float worldToMap[16];std::string why;
                if(!SunShadow::FirstCascade(device,depth,viewport,worldToMap,why))castOff=why;
                else {
                    std::string error;
                    if(auto* graphics=RE::BSGraphics::State::GetSingleton())pipeline.SetFrame(static_cast<std::uint32_t>(graphics->GetFrameCount()));
                    if(pipeline.DrawShadowCasters(context,depth,viewport,worldToMap,error)) {++castFrames;castOff.clear();}
                    else {castOff=error;if(!castErrorLogged) {SKSE::log::error("NMN grass shadows: {}",error);castErrorLogged=true;}}
                }
            }
        }
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
struct WorldHook {
    static void Thunk(bool argument) {
        {std::scoped_lock guard(frameLock);before=ReadCamera();inWorld=true;}
        original(argument);
        std::scoped_lock guard(frameLock);inWorld=false;
        auto* graphics=RE::BSGraphics::State::GetSingleton();
        const bool drawnAlready=graphics&&lastFrame==graphics->GetFrameCount();
        Render();
        if(!drawnAlready&&graphics&&lastFrame==graphics->GetFrameCount())++drawnAfter;
        RenderColour();
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
bool EarlyReady(RE::BSGraphics::Renderer* renderer,ID3D11DeviceContext* context,EarlyTargets& out) {
    using Target=RE::RENDER_TARGETS;using Depth=RE::RENDER_TARGETS_DEPTHSTENCIL;
    if(earlyUnfit)return false;
    auto& rt=renderer->GetRuntimeData();auto& depths=renderer->GetDepthStencilData().depthStencils;
    out.depth=reinterpret_cast<ID3D11Texture2D*>(depths[Depth::kMAIN].texture);out.depthView=reinterpret_cast<ID3D11ShaderResourceView*>(depths[Depth::kMAIN].depthSRV);
    out.copy=reinterpret_cast<ID3D11Texture2D*>(depths[Depth::kPOST_ZPREPASS_COPY].texture);out.copyView=reinterpret_cast<ID3D11ShaderResourceView*>(depths[Depth::kPOST_ZPREPASS_COPY].depthSRV);
    if(!EarlyGrass::Fits(out)) {
        earlyUnfit=true;SKSE::log::warn("NMN draw stage: the game's depth copy does not fit its depth; grass drawn inside the world pass would show what stands behind it");
        return false;
    }
    auto* device=reinterpret_cast<ID3D11Device*>(rt.forwarder);
    if(device!=earlyDevice) {
        earlyDevice=device;std::string error;
        if(!earlyGrass.Create(device,error)&&!earlyErrorLogged) {earlyErrorLogged=true;SKSE::log::error("NMN draw stage: the grass's normals are not written: {}",error);}
    }
    auto target=[&](auto index){return reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[index].RTV);};
    ID3D11RenderTargetView* bound[3]{};context->OMGetRenderTargets(3,bound,nullptr);
    if(bound[2]&&(bound[2]==target(Target::kNORMAL_TAAMASK_SSRMASK)||bound[2]==target(Target::kNORMAL_TAAMASK_SSRMASK_SWAP)))out.normals=bound[2];
    else if(auto* state=RE::BSGraphics::RendererShadowState::GetSingleton()) {
        const auto index=state->GetRuntimeData().renderTargets[2];
        if(index==Target::kNORMAL_TAAMASK_SSRMASK||index==Target::kNORMAL_TAAMASK_SSRMASK_SWAP)out.normals=target(index);
    }
    for(auto* view:bound)if(view)view->Release();
    out.snow=target(Target::kSNOW_SPECALPHA);
    if(enbLoaded) {
        EarlyGrass::FindOwn(context,target(Target::kMAIN),out.own);
        const int found=(out.own[0]?1:0)+(out.own[1]?2:0);
        if(found!=earlyOwnLogged) {
            earlyOwnLogged=found;
            auto text=[](ID3D11RenderTargetView* view){if(!view)return std::string{"none"};D3D11_RENDER_TARGET_VIEW_DESC desc{};view->GetDesc(&desc);return fmt::format("format {}",static_cast<int>(desc.Format));};
            SKSE::log::info("NMN draw stage: ENB's own targets beside the game's: slot 5 {}, slot 6 {}{}",text(out.own[0]),text(out.own[1]),
                found?"; cleared where the grass stands, so its indirect light does not show what is behind":"");
        }
    }
    return true;
}
struct DecalsHook {
    static void Thunk(void* accumulator,std::uint32_t flags) {
        const int stage=StageNow();
        if(stage>=1&&inWorld) {
            std::scoped_lock guard(frameLock);
            auto* graphics=RE::BSGraphics::State::GetSingleton();
            auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
            if(graphics&&renderer&&lastFrame!=graphics->GetFrameCount()) {
                auto& rt=renderer->GetRuntimeData();auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);
                ID3D11RenderTargetView* bound=nullptr;ID3D11DepthStencilView* boundDepth=nullptr;
                if(context)context->OMGetRenderTargets(1,&bound,&boundDepth);
                const bool main=bound&&bound==reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV)&&
                    boundDepth==reinterpret_cast<ID3D11DepthStencilView*>(renderer->GetDepthStencilData().depthStencils[RE::RENDER_TARGETS_DEPTHSTENCIL::kMAIN].views[0]);
                if(bound)bound->Release();
                if(boundDepth)boundDepth->Release();
                if(main) {
                    EarlyTargets early;const bool handOn=stage==1&&active&&!failed&&!REL::Module::IsVR()&&EarlyReady(renderer,context,early);
                    if(handOn)earlyGrass.Before(context,early);
                    drawPass=stage==2?DrawPass::DepthOnly:DrawPass::Full;
                    Render();drawPass=DrawPass::Full;
                    if(lastFrame==graphics->GetFrameCount())++drawnInside;
                    if(handOn) {++earlyFrames;const auto written=earlyGrass.After(context,early,earlyNormal);earlyNormals+=written.normals;earlyOwn+=written.own>0;}
                } else ++insideSkipped;
            }
        }
        original(accumulator,flags);
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
template<int Site>
struct EffectsHook {
    static void Thunk(void* accumulator,std::uint32_t flags) {
        if(colourBeforeEffects&&StageNow()==2&&inWorld) {
            std::scoped_lock guard(frameLock);
            auto* renderer=RE::BSGraphics::Renderer::GetSingleton();
            if(renderer&&colourPass.valid) {
                auto& rt=renderer->GetRuntimeData();auto* context=reinterpret_cast<ID3D11DeviceContext*>(rt.context);
                ID3D11RenderTargetView* bound=nullptr;ID3D11DepthStencilView* boundDepth=nullptr;
                if(context)context->OMGetRenderTargets(1,&bound,&boundDepth);
                const bool main=bound&&bound==reinterpret_cast<ID3D11RenderTargetView*>(rt.renderTargets[RE::RENDER_TARGETS::kMAIN].RTV);
                if(bound)bound->Release();
                if(boundDepth)boundDepth->Release();
                if(main)RenderColour(true);
            }
        }
        original(accumulator,flags);
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
template<bool Fogged,int Technique>
struct CompositeDrawHook {
    static std::uintptr_t Thunk(void* effect,std::uintptr_t a,std::uintptr_t b,std::uintptr_t c) {
        const auto result=original(effect,a,b,c);
        auto* renderer=RE::BSGraphics::Renderer::GetSingleton();auto* graphics=RE::BSGraphics::State::GetSingleton();
        if(renderer&&graphics)OnCompositePass(reinterpret_cast<ID3D11DeviceContext*>(renderer->GetRuntimeData().context),Fogged,graphics->GetFrameCount());
        return result;
    }
    static inline REL::Relocation<decltype(Thunk)> original;
};
std::uintptr_t CallTarget(std::uintptr_t at) {
    if(*reinterpret_cast<const std::uint8_t*>(at)!=0xE8)return 0;
    return at+5+static_cast<std::intptr_t>(*reinterpret_cast<const std::int32_t*>(at+1));
}
bool InGame(std::uintptr_t at) {
    const auto base=REL::Module::get().base();
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    return at>=base&&at<base+nt->OptionalHeader.SizeOfImage;
}
struct CallOffsets {std::ptrdiff_t se,ae16,ae17,vr;};
std::uintptr_t FindCall(const char* name,REL::RelocationID caller,CallOffsets offsets,REL::RelocationID callee) {
    const auto runtime=REL::Module::get().version();
    const auto offset=REL::Module::IsVR()?offsets.vr:REL::Module::IsSE()?offsets.se:runtime>=REL::Version{1,7,0,0}?offsets.ae17:offsets.ae16;
    const auto start=caller.address();const auto target=callee.address();
    const auto goes=CallTarget(start+offset);
    if(goes!=0&&(goes==target||!InGame(goes))) {
        SKSE::log::info("NMN {}: runtime {}, the call at +0x{:X}{}",name,runtime.string("."),offset,goes!=target?" - another plugin patched it first and is chained":"");
        return start+offset;
    }
    std::uintptr_t found=0;int count=0;
    for(std::ptrdiff_t i=0;i<0x1000;++i)if(CallTarget(start+i)==target){found=start+i;++count;}
    if(count==1) {SKSE::log::warn("NMN {}: runtime {}, no call at +0x{:X}; its one call to the same function is at +0x{:X}, patched there",name,runtime.string("."),offset,found-start);return found;}
    SKSE::log::critical("NMN {}: runtime {}, no call at +0x{:X} and {} calls to its target; nothing was written",name,runtime.string("."),offset,count);
    return 0;
}
std::vector<std::uintptr_t> FindCallsIn(const char* name,REL::RelocationID function,REL::RelocationID callee,std::initializer_list<std::ptrdiff_t> known16,std::initializer_list<std::ptrdiff_t> knownVR) {
    const auto runtime=REL::Module::get().version();
    const auto start=function.address(),target=callee.address();
    const std::ptrdiff_t length=target>start&&target-start<0x2000?static_cast<std::ptrdiff_t>(target-start):0x1000;
    std::vector<std::uintptr_t> found;
    for(std::ptrdiff_t i=0;i+5<=length;++i)if(CallTarget(start+i)==target)found.push_back(start+i);
    if(REL::Module::IsVR()||(REL::Module::IsAE()&&runtime<REL::Version{1,7,0,0}))for(auto offset:REL::Module::IsVR()?knownVR:known16) {
        const auto goes=offset+5<=length?CallTarget(start+offset):0;
        if(goes!=0&&goes!=target&&!InGame(goes))found.push_back(start+offset);
    }
    std::sort(found.begin(),found.end());found.erase(std::unique(found.begin(),found.end()),found.end());
    std::string where;for(auto at:found)where+=fmt::format("{}+0x{:X}{}",where.empty()?"":", ",at-start,CallTarget(at)!=target?" (another plugin patched it first; chained)":"");
    SKSE::log::info("NMN {}: runtime {}, {} call{} in 0x{:X} bytes{}{}",name,runtime.string("."),found.size(),found.size()==1?"":"s",length,found.empty()?"":": ",where);
    return found;
}
std::uintptr_t FindDrawAfterSetup(const char* name,REL::RelocationID function,REL::RelocationID setupId,REL::RelocationID drawId) {
    const auto runtime=REL::Module::get().version();
    const auto start=function.address(),setup=setupId.address(),draw=drawId.address();
    std::uintptr_t at=0;int count=0;
    for(std::ptrdiff_t i=0;i+5<=0x3000;++i)if(CallTarget(start+i)==setup){at=start+i;++count;}
    if(count!=1) {SKSE::log::warn("NMN fog pass {}: runtime {}, {} calls to its setup; not patched",name,runtime.string("."),count);return 0;}
    for(std::ptrdiff_t i=5;i<0x20;++i)if(CallTarget(at+i)==draw) {
        SKSE::log::info("NMN fog pass {}: runtime {}, its setup called at +0x{:X}, its draw at +0x{:X}",name,runtime.string("."),at-start,at+i-start);
        return at+i;
    }
    SKSE::log::warn("NMN fog pass {}: runtime {}, its setup called at +0x{:X} but no draw follows it (another plugin may have patched it); not patched",name,runtime.string("."),at-start);
    return 0;
}
bool FindEnb() {
    HMODULE modules[1024]{};DWORD needed=0;
    if(!K32EnumProcessModules(GetCurrentProcess(),modules,sizeof(modules),&needed))return false;
    const auto count=std::min<std::size_t>(needed/sizeof(HMODULE),std::size(modules));
    return std::any_of(modules,modules+count,[](HMODULE m){return m&&GetProcAddress(m,"ENBGetSDKVersion");});
}
void Install() {
    enbLoaded=FindEnb();SKSE::log::info("NMN renderer: {}",enbLoaded?"ENB is loaded":GetModuleHandleW(L"CommunityShaders.dll")?"Community Shaders is loaded, no ENB":"no ENB");
    const auto files=ReadSettingsFiles();const auto& text=files.main;ReadSettings(files);iniReload.Loaded(files.Combined());world=World{limits};
    CaptureLoadOrder();
    BuildGroundTable();
    {
        grassSurvey=SurveyGrassTypes();
        int maxTypes=-1;if(auto* setting=RE::GetINISetting("iMaxGrassTypesPerTexure:Grass"))maxTypes=setting->GetInteger();
        meshCover=PrepareGrassCover(grassSurvey,gameGrassGrid,maxTypes);meshPlantDensest=meshCover.densest;ApplyMeshPlantSpacing();
        auto folder=SKSE::log::log_directory();
        LogGrassSurvey(grassSurvey,maxTypes,folder?*folder/"NMN_GrassSystem_GrassTypes.csv":std::filesystem::path("NMN_GrassSystem_GrassTypes.csv"));
        meshSettings.speciesLimit=static_cast<unsigned>(std::max<std::size_t>(grassSurvey.types.size(),1));
        meshModels.Reset(grassSurvey.types);
        Limits meshLimits=limits;meshLimits.maxRoots=131072;meshLimits.edgeVariation=0;meshLimits.tuftHeight=0;meshWorld=World{meshLimits};
    }
    LogSettings("loaded");
    SKSE::log::info("NMN INI virtual path: {}; startup bytes {}",std::filesystem::absolute(iniPath).string(),text.size());
    const auto compileStart=std::chrono::steady_clock::now();std::string compileError;
    UseShaderCache(DefaultShaderCacheFolder());
    if(!PreparePrograms(compileError)) {SKSE::log::error("NMN shader preparation failed; no hooks installed: {}",compileError);return;}
    SKSE::log::info("NMN shader bytecode prepared during data loading in {:.2f} ms; device resources deferred to render thread",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-compileStart).count());
    {
        const auto& cache=ProgramCache();const auto& s=cache.Stats();
        SKSE::log::info("NMN shader cache: {}; {} read, {} compiled, {} broken files replaced, {} could not be written",
            cache.Folder().empty()?std::string{"off (no folder)"}:"%LOCALAPPDATA%\\NMN_GrassSystem\\ShaderCache\\"+PathText(cache.Folder().filename()),s.loaded,s.compiled,s.refused,s.unwritten);
    }
    const auto update=FindCall("Main_Update",REL::RelocationID(35551,36544),{0x11F,0x160,0x160,0x11F},REL::RelocationID(35565,36564));
    const auto draw=FindCall("Main_RenderWorld",REL::RelocationID(35560,36559),{0x831,0x841,0x85E,0x791},REL::RelocationID(100424,107142));
    if(!update||!draw) {SKSE::log::error("NMN hook validation failed: no hooks installed, the game is unchanged");return;}
    SKSE::AllocTrampoline(512);
    UpdateHook::original=SKSE::GetTrampoline().write_call<5>(update,UpdateHook::Thunk);
    WorldHook::original=SKSE::GetTrampoline().write_call<5>(draw,WorldHook::Thunk);
    hooksInstalled=true;
    if(const auto decals=FindCall("FinishAccumulating_Standard decals",REL::RelocationID(99938,106583),{0x319,0x308,0x308,0x321},REL::RelocationID(99942,106587))) {
        DecalsHook::original=SKSE::GetTrampoline().write_call<5>(decals,DecalsHook::Thunk);decalsHooked=true;
    } else SKSE::log::warn("NMN draw stage: the call to the blended decals was not found; the grass draws after the world pass");
    {
        const auto sites=FindCallsIn("RenderEffects calls",REL::RelocationID(99939,106584),REL::RelocationID(99940,106585),{0x51,0x543},{0x54,0x5A7});
        if(!sites.empty()&&sites.size()<=2) {
            EffectsHook<0>::original=SKSE::GetTrampoline().write_call<5>(sites[0],EffectsHook<0>::Thunk);
            if(sites.size()>1)EffectsHook<1>::original=SKSE::GetTrampoline().write_call<5>(sites[1],EffectsHook<1>::Thunk);
            effectsHooked=true;
        } else SKSE::log::warn("NMN draw stage: {} calls to the game's effects found (1 or 2 expected); the grass colour draws after the world pass",sites.size());
    }
    if(const auto shadows=FindCall("Main_RenderShadowMaps",REL::RelocationID(35560,36559),{0x2EC,0x2EC,0x30A,0x248},REL::RelocationID(100415,107133))) {
        ShadowMapsHook::original=SKSE::GetTrampoline().write_call<5>(shadows,ShadowMapsHook::Thunk);
        SunShadow::NoteHook(true);shadowHooked=true;
    } else SKSE::log::warn("NMN shadows: the call to the game's shadow-map pass was not found; the grass draws in the sun");
    if(REL::Module::IsVR()) {
        const auto start=REL::RelocationID(100520,107245).address(),draw=REL::RelocationID(100951,107733).address();
        const auto setup=CallTarget(start+0x7A4);
        if(CallTarget(start+0x7AF)==draw&&setup!=0&&InGame(setup)) {
            CompositeDrawHook<true,0>::original=SKSE::GetTrampoline().write_call<5>(start+0x7AF,CompositeDrawHook<true,0>::Thunk);compositeHooked=true;
            if(CallTarget(start+0x460)==draw)CompositeDrawHook<false,2>::original=SKSE::GetTrampoline().write_call<5>(start+0x460,CompositeDrawHook<false,2>::Thunk);
            SKSE::log::info("NMN fog pass: Skyrim VR, its fog draw at +0x7AF");
        } else SKSE::log::warn("NMN fog pass: Skyrim VR, no draw at +0x7AF (another plugin may have patched it); the grass takes the fog from the sky's own values");
    } else {
        const REL::RelocationID renderSSAO(100520,107245),imageDraw(100951,107733);
        if(const auto at=FindDrawAfterSetup("SAOFog",renderSSAO,REL::RelocationID(101698,108781),imageDraw)) {CompositeDrawHook<true,0>::original=SKSE::GetTrampoline().write_call<5>(at,CompositeDrawHook<true,0>::Thunk);compositeHooked=true;}
        if(const auto at=FindDrawAfterSetup("Fog",renderSSAO,REL::RelocationID(101697,108780),imageDraw)) {CompositeDrawHook<true,1>::original=SKSE::GetTrampoline().write_call<5>(at,CompositeDrawHook<true,1>::Thunk);compositeHooked=true;}
        if(const auto at=FindDrawAfterSetup("SAO",renderSSAO,REL::RelocationID(101696,108779),imageDraw))CompositeDrawHook<false,2>::original=SKSE::GetTrampoline().write_call<5>(at,CompositeDrawHook<false,2>::Thunk);
    }
    {
        const auto base=REL::Module::get().base();const auto text=REL::Module::get().segment(REL::Segment::textx);
        for(const auto& hook:Blasts::Install()) {
            if(!hook.chained) {SKSE::log::error("NMN blasts: {} could not be patched",hook.what);continue;}
            blastsHooked=true;
            const bool game=hook.chained>=text.address()&&hook.chained<text.address()+text.size();
            SKSE::log::info("NMN blasts: {} patched{}, chained to {}",hook.what,REL::Module::IsVR()?" (one slot further in Skyrim VR)":"",game?fmt::format("the game's own at +0x{:X}",hook.chained-base):fmt::format("0x{:X}, outside the game: another plugin patched it first",hook.chained));
        }
    }
    SKSE::log::info("NMN terrain scheduling: permutation-preserving pending bitsets; word-level resolved/ineligible skips; cached conservative circle-row masks; mask building shares generation budget");
    SKSE::log::info("NMN resident streaming: stable root/tile GPU slots; incremental insert/retire/refine; consecutive updates coalesced; full snapshot only at reset, new storage or missed update history");
    SKSE::log::info("NMN near/far prototype: runtime {}; native grass capture hooks disabled; loaded LAND near domain; far source read per worldspace from the active load order (far grass {}); fourth GPU LOD from 16000 to 24000 units; {} to {} near blades/clump; height {} to {}; debug LOD {} scale {}; sky light {} fog {}; post-world indirect draw with motion vectors; no shadows",REL::Module::get().version().string("."),farGrass,limits.nearBlades,limits.farBlades,limits.heightMin,limits.heightMax,debugLod,debugScale,useSkyLighting,useSkyFog);
    SKSE::log::info("NMN clump spread: {}",terrainSpread?fmt::format("new clumps are born spread over {} units along the surface under them, with no check of the ground round them; the ground pass (at most {} an update within {} units) fits only clumps born as one stem",rootSpread,groundBudget,groundRange):std::string{"off, every clump one stem (NMN_TerrainSpread=0)"});
    SKSE::log::info("NMN density prototype: enabled {}, spacing {} units, range {}, max generated {}, probes/update {}, soft budget {} ms; loaded terrain tiles, blended grass mask, water/slope/collision rejection; native instance counts and GRAS density values unused",generateDensity,densitySettings.spacing,densitySettings.range,densitySettings.maxGenerated,densitySettings.probes,densitySettings.milliseconds);
}
}
extern "C" __declspec(dllexport) bool NMN_Grass_GetView(NMN_Grass_View* view) {
    if(!view)return false;
    const auto size=view->size;
    if(size!=kGrassViewV1Size&&size!=kGrassViewV2Size&&size<sizeof(NMN_Grass_View))return false;
    if(size>=sizeof(NMN_Grass_View))tilesWanted.store(true,std::memory_order_relaxed);
    if(size>=kGrassViewV2Size)eventsAsked.store(true,std::memory_order_relaxed);
    NMN_Grass_View copy;
    {std::lock_guard lock(grassViewLock);copy=grassView;}
    if(size==kGrassViewV1Size) {std::memcpy(view,&copy,kGrassViewV1Size);view->size=size;view->version=1;return true;}
    if(size==kGrassViewV2Size) {std::memcpy(view,&copy,kGrassViewV2Size);view->size=size;view->version=2;return true;}
    *view=copy;view->size=size;view->version=kGrassViewVersion;return true;
}
SKSEPluginInfo(.Version=REL::Version{NMN_PLUGIN_VERSION},.Name="NMN_GrassSystem"sv,.Author="NearMidnightNow"sv,.RuntimeCompatibility=SKSE::VersionIndependence::AddressLibrary)
SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    auto logPath=SKSE::log::log_directory();if(!logPath)return false;
    *logPath/="NMN_GrassSystem.log";
    spdlog::init_thread_pool(8192,1);
    auto sink=std::make_shared<spdlog::sinks::basic_file_sink_mt>(logPath->string(),true);
    auto logger=std::make_shared<spdlog::async_logger>("NMN_GrassSystem",sink,spdlog::thread_pool(),spdlog::async_overflow_policy::overrun_oldest);
    logger->set_level(spdlog::level::info);logger->flush_on(spdlog::level::info);spdlog::set_default_logger(logger);
    spdlog::set_pattern("[%T.%e] [%=5t] [%L] %v");
    SKSE::Init(skse,false);
    SKSE::log::info("NMN_GrassSystem v{}",SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("-"));
    if(REL::Module::IsVR()) {
        const auto runtime=REL::Module::get().version();
        if(runtime!=REL::Version{1,4,15,0}) {SKSE::log::error("NMN Grass System runs on Skyrim VR 1.4.15; this is {}; nothing was installed",runtime.string("."));return false;}
        SKSE::log::warn("NMN Grass System: Skyrim VR is supported experimentally, both eyes drawn from one selection; if something goes wrong, please send this log");
    } else if(!REL::Module::IsAE()) {
        const auto runtime=REL::Module::get().version();
        if(runtime!=REL::Version{1,5,97,0}) {SKSE::log::error("NMN Grass System runs on Skyrim 1.5.97, 1.6 and 1.7; this is {}; nothing was installed",runtime.string("."));return false;}
        SKSE::log::warn("NMN Grass System: Skyrim 1.5.97 is supported experimentally; if something goes wrong, please send this log");
    }
    auto* messaging=SKSE::GetMessagingInterface();if(!messaging)return false;
    if(auto* serialization=SKSE::GetSerializationInterface()) {
        serialization->SetUniqueID(kSaveId);
        serialization->SetSaveCallback([](SKSE::SerializationInterface* s) {
            std::scoped_lock guard(frameLock);
            const auto saved=marksStore.Save(marksNow,Marks::RegrowTicks(fireRegrowSeconds));
            if(s->OpenRecord(kBurnRecord,kBurnVersion)) {
                const auto count=static_cast<std::uint32_t>(saved.size());
                if(s->WriteRecordData(count))for(const auto& b:saved)if(!s->WriteRecordData(b))break;
            }
            const auto cuts=cutStore.Save(marksNow,Marks::CutRate(cutRegrowSeconds));
            if(s->OpenRecord(kCutRecord,kCutVersion)) {
                const auto count=static_cast<std::uint32_t>(cuts.size());
                if(s->WriteRecordData(count))for(const auto& c:cuts)if(!s->WriteRecordData(c))break;
            }
            const auto blood=bloodStore.Save(bloodWash,bloodDry,Marks::RegrowTicks(bloodSeconds));
            if(s->OpenRecord(kBloodRecord,kBloodVersion)) {
                const auto count=static_cast<std::uint32_t>(blood.size());
                if(s->WriteRecordData(count))for(const auto& b:blood)if(!s->WriteRecordData(b))break;
            }
        });
        serialization->SetLoadCallback([](SKSE::SerializationInterface* s) {
            std::scoped_lock guard(frameLock);
            std::uint32_t type{},version{},length{};
            while(s->GetNextRecordInfo(type,version,length)) {
                if(type==kCutRecord&&version==kCutVersion) {
                    std::uint32_t count{};if(!s->ReadRecordData(count))break;
                    pendingCuts.clear();
                    for(std::uint32_t i=0;i<count;++i) {Marks::SavedCut c{};if(!s->ReadRecordData(c))break;if(pendingCuts.size()<Marks::kMaxCuts)pendingCuts.push_back(c);}
                    restoreCutsPending=true;
                    SKSE::log::info("NMN cuts: {} cuts read from the save",pendingCuts.size());
                    continue;
                }
                if(type==kBloodRecord&&version==kBloodVersion) {
                    std::uint32_t count{};if(!s->ReadRecordData(count))break;
                    pendingBlood.clear();
                    for(std::uint32_t i=0;i<count;++i) {Marks::SavedSpatter b{};if(!s->ReadRecordData(b))break;if(pendingBlood.size()<Marks::kMaxSpatters)pendingBlood.push_back(b);}
                    restoreBloodPending=true;
                    SKSE::log::info("NMN blood: {} spatters read from the save",pendingBlood.size());
                    continue;
                }
                if(type!=kBurnRecord||version!=kBurnVersion)continue;
                std::uint32_t count{};if(!s->ReadRecordData(count))break;
                pendingBurns.clear();
                for(std::uint32_t i=0;i<count;++i) {Marks::Saved b{};if(!s->ReadRecordData(b))break;if(pendingBurns.size()<Marks::kMaxBurns)pendingBurns.push_back(b);}
                restorePending=true;
                SKSE::log::info("NMN fire: {} burns read from the save",pendingBurns.size());
            }
        });
        serialization->SetRevertCallback([](SKSE::SerializationInterface*) {
            std::scoped_lock guard(frameLock);
            marksStore.Clear();pendingBurns.clear();restorePending=false;gameDaysAt=-1;
            cutStore.Clear();pendingCuts.clear();restoreCutsPending=false;
            bloodStore.Clear();pendingBlood.clear();restoreBloodPending=false;dyingPools.clear();Wounds::Reset();
        });
    }
    messaging->RegisterListener([](SKSE::MessagingInterface::Message* message) {
        if(!message)return;
        std::scoped_lock guard(frameLock);
        switch(message->type) {
        case SKSE::MessagingInterface::kDataLoaded:
            if(!hooksInstalled) {
                Install();
                if(hooksInstalled&&!Wounds::Register())SKSE::log::warn("NMN blood: the game's event source is missing; no blood on grass");
                std::string why;menuOn=hooksInstalled&&SettingsMenu::Register(why,PluginVersionText());
                if(hooksInstalled)SKSE::log::info("NMN menu: {}",menuOn?"the settings page is in SKSE Menu Framework, under NMN Grass System":why+"; no in-game settings page");
            }
            break;
        case SKSE::MessagingInterface::kPreLoadGame:loading=true;gameDaysAt=-1;Reset();break;
        case SKSE::MessagingInterface::kPostLoadGame:loading=false;pollNow=true;gameDaysAt=-1;Reset();break;
        case SKSE::MessagingInterface::kNewGame:loading=false;pollNow=true;gameDaysAt=-1;Reset();break;
        default:break;
        }
    });return true;
}
