// SPDX-License-Identifier: GPL-3.0-only
#include "GrassPrograms.h"
#include "GrassShaders.h"
#include "GrassSelectionShaders.h"
#include "CaptureShaders.h"
#include "FarGroundShaders.h"
#include "ContactShaders.h"
#include "PlantShaders.h"
#include "MeshPlantShaders.h"
#include "MarksShaders.h"
#include "BloodShaders.h"
#include "TreeCardShaders.h"
#include "TreeCrownShaders.h"
#include "EarlyGrassShaders.h"
#include <string>
#include <string_view>
#include <mutex>
namespace NMN::Grass {
bool BuildPrograms(ShaderCache& cache,Programs& programs,std::string& error) {
    auto compile=[&](std::string_view source,const char* file,const char* entry,const char* target,
        unsigned flags,Microsoft::WRL::ComPtr<ID3DBlob>& output,const D3D_SHADER_MACRO* macros=nullptr) {
        return cache.Compile({.source=source,.file=file,.entry=entry,.target=target,.flags=flags,.macros=macros},output.ReleaseAndGetAddressOf(),error);
    };
    constexpr unsigned flags=D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS;
    if(!compile(ShaderSource,"NMN_Grass.hlsl","VSMain","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.vertex)||
       !compile(ShaderSource,"NMN_Grass.hlsl","PSMain","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.pixel))return false;
    {
        const D3D_SHADER_MACRO surface[]{{"NMN_SURFACE","1"},{nullptr,nullptr}};
        if(!compile(ShaderSource,"NMN_Grass.hlsl","PSMain","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.pixelSurface,surface))return false;
    }
    const char* entries[]{"CullTiles","Classify","ScanRoots","ScanGroups","BuildArguments","Expand","PlantCount","PlantArguments","PlantEmit","MeshCount","MeshArguments","MeshEmit"};
    for(unsigned i=0;i<12;++i)if(!compile(SelectionSource,"NMN_GrassSelection.hlsl",entries[i],"cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.compute[i]))return false;
    if(!compile(CaptureSource,"NMN_GrassCapture.hlsl","CaptureVS","vs_5_0",flags,programs.captureVertex)||
       !compile(CaptureSource,"NMN_GrassCapture.hlsl","CapturePS","ps_5_0",flags,programs.capturePixel)||
       !compile(CaptureSource,"NMN_GrassCapture.hlsl","CaptureRuleVS","vs_5_0",flags,programs.captureRuleVertex)||
       !compile(CaptureSource,"NMN_GrassCapture.hlsl","CaptureRulePS","ps_5_0",flags,programs.captureRulePixel)||
       !compile(CaptureSource,"NMN_GrassCapture.hlsl","CaptureCutoutVS","vs_5_0",flags,programs.captureCutoutVertex)||
       !compile(CaptureSource,"NMN_GrassCapture.hlsl","CaptureCutoutPS","ps_5_0",flags,programs.captureCutoutPixel))return false;
    if(!compile(GroundSource,"NMN_GrassGround.hlsl","GroundVS","vs_5_0",flags,programs.groundVertex)||
       !compile(GroundSource,"NMN_GrassGround.hlsl","GroundPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.groundPixel)||
       !compile(GroundSource,"NMN_GrassGround.hlsl","TuftCS","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftPlace)||
       !compile(GroundSource,"NMN_GrassGround.hlsl","TuftVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftVertex)||
       !compile(GroundSource,"NMN_GrassGround.hlsl","TuftPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftPixel))return false;
    if(!compile(ContactUpdateSource,"NMN_GrassContact.hlsl","ContactUpdate","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.contactUpdate))return false;
    if(!compile(PushUpdateSource,"NMN_GrassPush.hlsl","PushUpdate","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.pushUpdate))return false;
    if(!compile(MarksStampSource,"NMN_GrassMarks.hlsl","StampBurns","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.marksStamp))return false;
    if(!compile(MarksCutSource,"NMN_GrassCuts.hlsl","StampCuts","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.marksCut))return false;
    if(!compile(BloodStampSource,"NMN_GrassBlood.hlsl","StampBlood","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.bloodStamp))return false;
    if(!compile(PlantSource,"NMN_GrassPlants.hlsl","PlantVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantVertex)||
       !compile(PlantSource,"NMN_GrassPlants.hlsl","PlantPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantPixel)||
       !compile(PlantSource,"NMN_GrassPlants.hlsl","PlantDepthPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantPixelDepth))return false;
    {
        const D3D_SHADER_MACRO texture[]{{"NMN_PLANT_TEXTURE","1"},{nullptr,nullptr}};
        if(!compile(PlantSource,"NMN_GrassPlants.hlsl","PlantPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantPixelTextured,texture)||
           !compile(PlantSource,"NMN_GrassPlants.hlsl","PlantDepthPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantPixelDepthTextured,texture))return false;
    }
    if(!compile(MeshPlantSource,"NMN_GrassMeshPlants.hlsl","MeshVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.meshVertex)||
       !compile(MeshPlantSource,"NMN_GrassMeshPlants.hlsl","MeshPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.meshPixel))return false;
    if(!compile(TreeCardSource,"NMN_GrassTreeCards.hlsl","CardVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardVertex)||
       !compile(TreeCardSource,"NMN_GrassTreeCards.hlsl","CardPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardPixel)||
       !compile(TreeCardDownSource,"NMN_GrassTreeCardsDown.hlsl","DownVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDownVertex)||
       !compile(TreeCardDownSource,"NMN_GrassTreeCardsDown.hlsl","DownPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDownPixel))return false;
    if(!compile(TreeCardDrawSource,"NMN_GrassTreeCardsDraw.hlsl","CardDrawVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDrawVertex))return false;
    for(unsigned variant=0;variant<3;++variant) {
        const char* depth[3]{"0","1","2"};
        const D3D_SHADER_MACRO pixel[]{{"NMN_CARD_PIXEL","1"},{"NMN_CARD_DEPTH",depth[variant]},{nullptr,nullptr}};
        auto& blob=variant==0?programs.cardDrawPixel:programs.cardDrawPixelDepth[variant-1];
        if(!compile(TreeCardDrawSource,"NMN_GrassTreeCardsDraw.hlsl","CardDrawPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,blob,pixel))return false;
    }
    {
        const std::string source=std::string(TreeCardDrawSource)+TreeCrownSource;
        const D3D_SHADER_MACRO vertex[]{{"NMN_CROWN","1"},{nullptr,nullptr}};
        const D3D_SHADER_MACRO pixel[]{{"NMN_CROWN","1"},{"NMN_CARD_PIXEL","1"},{nullptr,nullptr}};
        if(!compile(source,"NMN_GrassTreeCrowns.hlsl","CrownVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.crownVertex,vertex)||
           !compile(source,"NMN_GrassTreeCrowns.hlsl","CrownPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.crownPixel,pixel))return false;
    }
    if(!compile(EarlyGrassSource,"NMN_GrassEarly.hlsl","EarlyVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.earlyVertex)||
       !compile(EarlyGrassSource,"NMN_GrassEarly.hlsl","EarlyPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.earlyPixel))return false;
    return true;
}
namespace {ShaderCache programCache;}
void UseShaderCache(const std::filesystem::path& folder) {programCache=ShaderCache(folder);}
const ShaderCache& ProgramCache() {return programCache;}
const Programs* PreparePrograms(std::string& error) {
    static std::once_flag once;
    static Programs programs;
    static std::string failure;
    static bool ready=false;
    std::call_once(once,[] {ready=BuildPrograms(programCache,programs,failure);});
    if(!ready) {error=failure;return nullptr;}return &programs;
}
}
