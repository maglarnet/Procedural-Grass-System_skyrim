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
#include <string>
#include <mutex>
namespace NMN::Grass {
const Programs* PreparePrograms(std::string& error) {
    static std::once_flag once;
    static Programs programs;
    static std::string failure;
    static bool ready=false;
    std::call_once(once,[] {
        auto compile=[](const char* source,std::size_t size,const char* file,const char* entry,const char* target,
            unsigned flags,Microsoft::WRL::ComPtr<ID3DBlob>& output) {
            Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
            const auto result=D3DCompile(source,size,file,nullptr,nullptr,entry,target,flags,0,&output,&diagnostic);
            if(SUCCEEDED(result))return true;
            failure=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):"NMN grass shader compilation failed";
            return false;
        };
        constexpr unsigned flags=D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS;
        if(!compile(ShaderSource,sizeof(ShaderSource)-1,"NMN_Grass.hlsl","VSMain","vs_5_0",flags,programs.vertex)||
           !compile(ShaderSource,sizeof(ShaderSource)-1,"NMN_Grass.hlsl","PSMain","ps_5_0",flags,programs.pixel))return;
        {
            const D3D_SHADER_MACRO surface[]{{"NMN_SURFACE","1"},{nullptr,nullptr}};
            Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
            if(FAILED(D3DCompile(ShaderSource,sizeof(ShaderSource)-1,"NMN_Grass.hlsl",surface,nullptr,"PSMain","ps_5_0",flags,0,&programs.pixelSurface,&diagnostic))) {
                failure=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):"NMN grass surface shader compilation failed";
                return;
            }
        }
        const char* entries[]{"CullTiles","Classify","ScanRoots","ScanGroups","BuildArguments","Expand","PlantCount","PlantArguments","PlantEmit","MeshCount","MeshArguments","MeshEmit"};
        for(unsigned i=0;i<12;++i)if(!compile(SelectionSource,sizeof(SelectionSource)-1,"NMN_GrassSelection.hlsl",entries[i],"cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.compute[i]))return;
        if(!compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CaptureVS","vs_5_0",flags,programs.captureVertex)||
           !compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CapturePS","ps_5_0",flags,programs.capturePixel)||
           !compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CaptureRuleVS","vs_5_0",flags,programs.captureRuleVertex)||
           !compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CaptureRulePS","ps_5_0",flags,programs.captureRulePixel)||
           !compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CaptureCutoutVS","vs_5_0",flags,programs.captureCutoutVertex)||
           !compile(CaptureSource,sizeof(CaptureSource)-1,"NMN_GrassCapture.hlsl","CaptureCutoutPS","ps_5_0",flags,programs.captureCutoutPixel))return;
        if(!compile(GroundSource,sizeof(GroundSource)-1,"NMN_GrassGround.hlsl","GroundVS","vs_5_0",flags,programs.groundVertex)||
           !compile(GroundSource,sizeof(GroundSource)-1,"NMN_GrassGround.hlsl","GroundPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.groundPixel)||
           !compile(GroundSource,sizeof(GroundSource)-1,"NMN_GrassGround.hlsl","TuftCS","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftPlace)||
           !compile(GroundSource,sizeof(GroundSource)-1,"NMN_GrassGround.hlsl","TuftVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftVertex)||
           !compile(GroundSource,sizeof(GroundSource)-1,"NMN_GrassGround.hlsl","TuftPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.tuftPixel))return;
        if(!compile(ContactUpdateSource,sizeof(ContactUpdateSource)-1,"NMN_GrassContact.hlsl","ContactUpdate","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.contactUpdate))return;
        if(!compile(PushUpdateSource,sizeof(PushUpdateSource)-1,"NMN_GrassPush.hlsl","PushUpdate","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.pushUpdate))return;
        if(!compile(MarksStampSource,sizeof(MarksStampSource)-1,"NMN_GrassMarks.hlsl","StampBurns","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.marksStamp))return;
        if(!compile(MarksCutSource,sizeof(MarksCutSource)-1,"NMN_GrassCuts.hlsl","StampCuts","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.marksCut))return;
        if(!compile(BloodStampSource,sizeof(BloodStampSource)-1,"NMN_GrassBlood.hlsl","StampBlood","cs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.bloodStamp))return;
        if(!compile(PlantSource,sizeof(PlantSource)-1,"NMN_GrassPlants.hlsl","PlantVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantVertex)||
           !compile(PlantSource,sizeof(PlantSource)-1,"NMN_GrassPlants.hlsl","PlantPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.plantPixel))return;
        {
            const D3D_SHADER_MACRO texture[]{{"NMN_PLANT_TEXTURE","1"},{nullptr,nullptr}};
            Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
            if(FAILED(D3DCompile(PlantSource,sizeof(PlantSource)-1,"NMN_GrassPlants.hlsl",texture,nullptr,"PlantPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&programs.plantPixelTextured,&diagnostic))) {
                failure=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):"NMN textured plant shader compilation failed";
                return;
            }
        }
        if(!compile(MeshPlantSource,sizeof(MeshPlantSource)-1,"NMN_GrassMeshPlants.hlsl","MeshVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.meshVertex)||
           !compile(MeshPlantSource,sizeof(MeshPlantSource)-1,"NMN_GrassMeshPlants.hlsl","MeshPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.meshPixel))return;
        if(!compile(TreeCardSource,sizeof(TreeCardSource)-1,"NMN_GrassTreeCards.hlsl","CardVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardVertex)||
           !compile(TreeCardSource,sizeof(TreeCardSource)-1,"NMN_GrassTreeCards.hlsl","CardPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardPixel)||
           !compile(TreeCardDownSource,sizeof(TreeCardDownSource)-1,"NMN_GrassTreeCardsDown.hlsl","DownVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDownVertex)||
           !compile(TreeCardDownSource,sizeof(TreeCardDownSource)-1,"NMN_GrassTreeCardsDown.hlsl","DownPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDownPixel))return;
        if(!compile(TreeCardDrawSource,sizeof(TreeCardDrawSource)-1,"NMN_GrassTreeCardsDraw.hlsl","CardDrawVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,programs.cardDrawVertex))return;
        for(unsigned variant=0;variant<3;++variant) {
            const char* depth[3]{"0","1","2"};
            const D3D_SHADER_MACRO pixel[]{{"NMN_CARD_PIXEL","1"},{"NMN_CARD_DEPTH",depth[variant]},{nullptr,nullptr}};
            Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
            auto& blob=variant==0?programs.cardDrawPixel:programs.cardDrawPixelDepth[variant-1];
            if(FAILED(D3DCompile(TreeCardDrawSource,sizeof(TreeCardDrawSource)-1,"NMN_GrassTreeCardsDraw.hlsl",pixel,nullptr,"CardDrawPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&diagnostic))) {
                failure=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):"NMN tree card draw shader compilation failed";
                return;
            }
        }
        {
            const std::string source=std::string(TreeCardDrawSource)+TreeCrownSource;
            const D3D_SHADER_MACRO vertex[]{{"NMN_CROWN","1"},{nullptr,nullptr}};
            const D3D_SHADER_MACRO pixel[]{{"NMN_CROWN","1"},{"NMN_CARD_PIXEL","1"},{nullptr,nullptr}};
            Microsoft::WRL::ComPtr<ID3DBlob> diagnostic;
            if(FAILED(D3DCompile(source.data(),source.size(),"NMN_GrassTreeCrowns.hlsl",vertex,nullptr,"CrownVS","vs_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&programs.crownVertex,&diagnostic))||
               FAILED(D3DCompile(source.data(),source.size(),"NMN_GrassTreeCrowns.hlsl",pixel,nullptr,"CrownPS","ps_5_0",flags|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&programs.crownPixel,&diagnostic))) {
                failure=diagnostic?std::string(static_cast<const char*>(diagnostic->GetBufferPointer()),diagnostic->GetBufferSize()):"NMN tree crown shader compilation failed";
                return;
            }
        }
        ready=true;
    });
    if(!ready) {error=failure;return nullptr;}return &programs;
}
}
