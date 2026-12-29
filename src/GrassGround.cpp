// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include "GrassGround.h"
#include "GrassRules.h"
#include "GroundPatch.h"
#include "LandSurface.h"
#include "LandMask.h"
#include "MaskEdge.h"
#include "TerrainDomain.h"
#include "MeshPlants.h"
#include "CityWorld.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
namespace NMN::Grass {
namespace {
std::shared_ptr<const GroundDensityTable> groundDensity;
GroundRule TextureRule(const RE::TESLandTexture* texture,std::uint64_t areas) {
    if(!texture)return {0,0};
    if(groundDensity) {
        const auto& sections=groundDensity->areaTextures;
        for(auto bits=areas;bits;bits&=bits-1) {
            const auto s=static_cast<std::size_t>(std::countr_zero(bits));
            if(s<sections.size())if(const auto it=sections[s].find(texture);it!=sections[s].end())return it->second;
        }
        if(const auto it=groundDensity->textures.find(texture);it!=groundDensity->textures.end())return it->second;
    }
    return {texture->textureGrassList.empty()?0.0f:1.0f,0};
}
float TextureDensity(const RE::TESLandTexture* texture,std::uint64_t areas) {return TextureRule(texture,areas).density;}
unsigned SpeciesAt(const auto& data,float localX,float localY,float worldX,float worldY,std::uint64_t areas) {
    if(!groundDensity||groundDensity->mixes.size()<=1)return 0;
    const auto point=LocateLandMask(localX,localY);const int q=point.quadrant;
    GroundRule rules[7]{TextureRule(data.defQuadTextures[q],areas)};
    bool mixed=rules[0].mix!=0;
    for(unsigned layer=0;layer<6;++layer)if(data.quadTextures[q][layer]) {rules[layer+1]=TextureRule(data.quadTextures[q][layer],areas);mixed=mixed||rules[layer+1].mix!=0;}
    if(!mixed)return 0;
    const auto& mixes=groundDensity->mixes;
    SpeciesMix blend=EmptyMix();
    const float corner[4]{(1-point.u)*(1-point.v),point.u*(1-point.v),(1-point.u)*point.v,point.u*point.v};
    const int vertex[4]{point.y*17+point.x,point.y*17+point.x+1,(point.y+1)*17+point.x,(point.y+1)*17+point.x+1};
    for(unsigned c=0;c<4;++c) {
        if(corner[c]<=0)continue;
        float share[7]{1};
        for(unsigned layer=0;layer<6;++layer)if(data.quadTextures[q][layer]) {
            const float a=static_cast<std::uint8_t>(data.percents[q][vertex[c]][layer])/255.0f;
            for(unsigned k=0;k<=layer;++k)share[k]*=1-a;
            share[layer+1]=a;
        }
        for(unsigned t=0;t<7;++t)if(share[t]>0&&rules[t].density>0&&rules[t].mix<mixes.size())AddMix(blend,mixes[rules[t].mix],corner[c]*share[t]*rules[t].density);
    }
    return PickClump(blend,worldX,worldY,groundDensity->patches);
}
struct GroundGrass {float weight{},density=1;};
GroundGrass GrassAt(const auto& data,float localX,float localY,std::uint64_t areas) {
    const auto point=LocateLandMask(localX,localY);const int q=point.quadrant;
    const float base=TextureDensity(data.defQuadTextures[q],areas);
    float layers[6]{};
    for(unsigned layer=0;layer<6;++layer)if(data.quadTextures[q][layer])layers[layer]=TextureDensity(data.quadTextures[q][layer],areas);
    GroundGrass result;
    result.weight=InterpolateGrassMask(point,[&](int quadrant,int vertex){
        float covered=base>0?1.0f:0.0f;
        for(unsigned layer=0;layer<6;++layer)if(data.quadTextures[quadrant][layer])covered=BlendGrassLayer(covered,layers[layer]>0,data.percents[quadrant][vertex][layer]);
        return covered;
    });
    if(result.weight<=0)return result;
    bool thinned=base>0&&base<1;
    for(float d:layers)thinned=thinned||(d>0&&d<1);
    if(!thinned)return result;
    const float dense=InterpolateGrassMask(point,[&](int quadrant,int vertex){
        float blended=base;
        for(unsigned layer=0;layer<6;++layer)if(data.quadTextures[quadrant][layer])blended=BlendGrassValue(blended,layers[layer],data.percents[quadrant][vertex][layer]);
        return blended;
    });
    result.density=std::clamp(dense/result.weight,0.0f,1.0f);
    return result;
}
float GrassWeight(const auto& data,float localX,float localY,std::uint64_t areas) {return GrassAt(data,localX,localY,areas).weight;}
std::uint32_t SpotHash(std::uint32_t n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
float SpotUnit(float x,float y,std::uint32_t salt=0) {
    std::uint32_t a,b;std::memcpy(&a,&x,4);std::memcpy(&b,&y,4);
    return static_cast<float>(SpotHash(a*0x9E3779B1u^SpotHash(b+0x632BE5ABu)^salt)>>8)/16777216.0f;
}
constexpr std::uint32_t kPaintSalt=0xA511E9B3u;
constexpr float kGrassEdgeShare=0.25f;
}
void SetGroundDensity(std::shared_ptr<const GroundDensityTable> table) {groundDensity=std::move(table);}
namespace {
const WorldAreas* AreaWorld(std::uint64_t worldspace) {
    if(!groundDensity||groundDensity->areaWorlds.empty())return nullptr;
    const auto it=groundDensity->areaWorlds.find(worldspace);
    return it==groundDensity->areaWorlds.end()?nullptr:it->second.get();
}
}
std::uint64_t GroundAreasAt(std::uint64_t worldspace,float x,float y) {return AreasAt(AreaWorld(worldspace),x,y);}
bool MeshRulesActive() {return groundDensity&&!groundDensity->meshes.empty();}
namespace {
const SceneTops* groundTops=nullptr;
struct Ground {float height{},gx{},gy{};bool edited{},covered{};};
bool GroundAt(RE::TES& tes,const RE::NiPoint3& at,const SceneTops* tops,Ground& out) {
    if(tops)if(const auto land=tops->LandAt(at.x,at.y);land&&std::isfinite(land->height)) {out={land->height,land->gx,land->gy,true,land->covered};return true;}
    out={};return tes.GetLandHeight(at,out.height)&&std::isfinite(out.height);
}
}
void UseSceneTops(const SceneTops* tops) {groundTops=tops;}
bool GroundUnder(float x,float y,float z,float& height,bool* onMesh) {
    if(onMesh)*onMesh=false;
    auto* tes=RE::TES::GetSingleton();if(!tes)return false;
    Ground ground;if(!GroundAt(*tes,RE::NiPoint3{x,y,z},groundTops,ground))return false;
    const float land=ground.height;height=land;
    if(!groundTops)return true;
    const auto surface=groundTops->SurfaceAt(x,y);
    if(!surface||!surface->rule||!std::isfinite(surface->height))return true;
    const auto smooth=groundTops->HeightOn(x,y,surface->rule);
    const float top=smooth?*smooth:surface->height;
    if(top>land+SceneTops::kTolerance&&top<=z+kGroundAbove) {height=top;if(onMesh)*onMesh=true;}
    return true;
}
bool CityMeshesOnly(std::uint64_t worldspace) {
    if(!groundDensity||!groundDensity->cityMeshesOnly||!worldspace)return false;
    static std::atomic<std::uint64_t> last{0};
    if(const auto held=last.load(std::memory_order_relaxed);held&&(held>>1)==worldspace)return held&1;
    const bool city=IsCityWorld(RE::TESForm::LookupByID<RE::TESWorldSpace>(static_cast<RE::FormID>(worldspace)));
    last.store((worldspace<<1)|(city?1u:0u),std::memory_order_relaxed);
    return city;
}
bool MeshTexturesWanted() {return groundDensity&&(!groundDensity->meshes.empty()||groundDensity->listMeshTextures);}
bool SeasonsOnMeshes() {return groundDensity&&groundDensity->seasons;}
bool SeasonsSnowMaterial(const void* material) {
    if(!material||!SeasonsOnMeshes())return false;
    const auto& list=groundDensity->seasonsMaterials;
    return std::find(list.begin(),list.end(),material)!=list.end();
}
bool SeasonsSnowsHere() {
    if(!SeasonsOnMeshes()||!groundDensity->seasonsWinter)return false;
    const auto& worlds=groundDensity->seasonsSnowWorlds;
    if(worlds.empty())return true;
    auto* player=RE::PlayerCharacter::GetSingleton();auto* cell=player?player->GetParentCell():nullptr;
    auto* space=cell&&!cell->IsInteriorCell()?cell->GetRuntimeData().worldSpace:nullptr;
    const char* id=space?space->GetFormEditorID():nullptr;
    return id&&*id&&std::find(worlds.begin(),worlds.end(),LowerText(id))!=worlds.end();
}
std::uint8_t MeshRuleOf(std::string_view path,bool snow) {
    if(!MeshRulesActive()||path.empty())return 0;
    snow=snow&&groundDensity->seasons;
    const auto normalized=NormalizeTexturePath(path);
    const auto& meshes=groundDensity->meshes;
    for(std::size_t i=0;i<meshes.size()&&i<GrassRules::kMaxMeshRules;++i)
        if(meshes[i].snow==snow&&GrassRules::MatchesPath(meshes[i].pattern,normalized))return static_cast<std::uint8_t>(i+1);
    return 0;
}
bool MeshBlacklistSet() {return groundDensity&&!groundDensity->meshBlacklist.empty();}
bool MeshBlacklisted(std::string_view model,const FormName& object,const FormName& base) {
    return MeshBlacklistSet()&&GrassRules::Blacklists(groundDensity->meshBlacklist,model,object,base);
}
namespace {
float MeshLeastUp() {return groundDensity?groundDensity->meshLeastUp:0.70710678f;}
constexpr std::uint32_t kMeshSalt=0x3C6EF372u;
std::optional<Vec3> MeshNormal(const SceneTops& tops,float x,float y,std::uint8_t rule) {
    const float t=SceneTops::kTexel;
    const auto c=tops.HeightOn(x,y,rule);if(!c)return {};
    auto gradient=[&](std::optional<float> plus,std::optional<float> minus,float& out) {
        if(plus&&minus)out=(*plus-*minus)/(2*t);else if(plus)out=(*plus-*c)/t;else if(minus)out=(*c-*minus)/t;else return false;
        return true;
    };
    float dx{},dy{};
    if(!gradient(tops.HeightOn(x+t,y,rule),tops.HeightOn(x-t,y,rule),dx)||!gradient(tops.HeightOn(x,y+t,rule),tops.HeightOn(x,y-t,rule),dy))return {};
    const float length=std::sqrt(1+dx*dx+dy*dy);
    return Vec3{-dx/length,-dy/length,1/length};
}
float MeshNormalZ(const SceneTops& tops,float x,float y,std::uint8_t rule) {
    const auto normal=MeshNormal(tops,x,y,rule);return normal?normal->z:-1;
}
std::optional<DensitySample> SampleMesh(float x,float y,float ground,const SceneTops& tops,RE::TESObjectCELL& cell,float edgeWidth,std::uint64_t worldspace) {
    const auto surface=tops.SurfaceAt(x,y);
    if(!surface||!surface->rule||!groundDensity||surface->rule>groundDensity->meshes.size())return {};
    if(surface->height<ground-SceneTops::kTolerance)return {};
    const auto rule=surface->rule;
    const auto& mesh=groundDensity->meshes[rule-1u];
    auto rejected=[](DensityReason reason){DensitySample s{GroundStatus::Rejected,0,reason};s.rayless=true;s.onMesh=true;return s;};
    GroundRule grows{mesh.density,mesh.mix};
    if(!mesh.areas.empty())if(const auto held=GroundAreasAt(worldspace,x,y))
        for(const auto& [section,ruled]:mesh.areas)if(held>>section&1u) {grows=ruled;break;}
    if(grows.density<1&&SpotUnit(x,y,kMeshSalt)>=grows.density)return rejected(DensityReason::RuleDensity);
    const auto top=tops.HeightOn(x,y,rule);
    if(!top)return rejected(DensityReason::Slope);
    for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
        const auto other=tops.SurfaceAt(x+dx*SceneTops::kTexel,y+dy*SceneTops::kTexel);
        if(other&&other->rule!=rule&&other->height>*top+2)return rejected(DensityReason::Drawn);
    }
    const float leastUp=MeshLeastUp();
    const auto topNormal=MeshNormal(tops,x,y,rule);
    if(!topNormal||topNormal->z<leastUp)return rejected(DensityReason::Slope);
    RE::NiPoint3 at{x,y,*top};
    float water{};if(cell.GetWaterHeight(at,water)&&std::isfinite(water)&&std::abs(water)<4000000&&water>*top-2)return rejected(DensityReason::Water);
    const float edge=MaskEdgeFactor(x,y,0.5f,groundDensity?groundDensity->meshEdge:edgeWidth,[&](float px,float py)->std::optional<float>{
        const auto there=tops.SurfaceAt(px,py);if(!there)return {};
        return there->rule==rule&&MeshNormalZ(tops,px,py,rule)>=leastUp?1.0f:0.0f;
    });
    unsigned species=0;
    if(const auto& mixes=groundDensity->mixes;grows.mix&&grows.mix<mixes.size())species=PickClump(mixes[grows.mix],x,y,groundDensity->patches);
    DensitySample sample{GroundStatus::Valid,*top,DensityReason::None,edge,species};sample.rayless=true;sample.onMesh=true;sample.normal=*topNormal;
    return sample;
}
}
namespace {
bool PassesThrough(RE::COL_LAYER layer,RE::TESObjectREFR* ref) {
    switch(layer) {
    case RE::COL_LAYER::kStatic: case RE::COL_LAYER::kAnimStatic: case RE::COL_LAYER::kTransparent: case RE::COL_LAYER::kClutter:
    case RE::COL_LAYER::kTrees: case RE::COL_LAYER::kProps: case RE::COL_LAYER::kTerrain: case RE::COL_LAYER::kGround:
    case RE::COL_LAYER::kDebrisSmall: case RE::COL_LAYER::kDebrisLarge: case RE::COL_LAYER::kTransparentSmall: case RE::COL_LAYER::kTransparentSmallAnim:
        return ref&&ref->As<RE::Actor>();
    default:
        return true;
    }
}
}
std::vector<SourceTile> LoadedTerrainTiles(Vec3 center,float range,std::uint64_t worldspace,const Limits& limits) {
    std::vector<SourceTile> cells;
    auto* tes=RE::TES::GetSingleton();if(!tes||!tes->gridCells)return {};
    auto* grid=tes->gridCells;
    for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y) {
        auto* cell=grid->GetCell(x,y);if(!cell||cell->IsInteriorCell())continue;
        const auto& data=cell->GetRuntimeData();const auto* coordinates=cell->GetCoordinates();
        if(!coordinates||!data.cellLand||!data.cellLand->loadedData||!data.worldSpace||data.worldSpace->GetFormID()!=worldspace)continue;
        cells.push_back({coordinates->cellX,coordinates->cellY});
    }
    return TerrainTiles(cells,center,range,limits.tileSize,limits.maxTiles);
}
DensitySample SampleDensityGround(Vec3 position,std::uint64_t worldspace,float edgeWidth,const SceneTops* tops,CaptureMode mode,unsigned* clearCount,CaptureAnswers* answers,CaptureCompare* compare) {
    auto unavailable=[](DensityReason reason){return DensitySample{GroundStatus::Unavailable,0,reason};};
    auto rejected=[](DensityReason reason){return DensitySample{GroundStatus::Rejected,0,reason};};
    auto* tes=RE::TES::GetSingleton();if(!tes)return unavailable(DensityReason::NoTerrain);
    RE::NiPoint3 at{position.x,position.y,position.z};auto* cell=tes->GetCell(at);
    if(!cell||cell->IsInteriorCell())return unavailable(DensityReason::NoTerrain);
    auto* space=cell->GetRuntimeData().worldSpace;if(!space||space->GetFormID()!=worldspace)return unavailable(DensityReason::NoTerrain);
    Ground ground;if(!GroundAt(*tes,at,tops,ground))return unavailable(DensityReason::NoTerrain);
    float height=ground.height;
    auto* land=cell->GetRuntimeData().cellLand;const auto* coordinates=cell->GetCoordinates();
    if(!land||!land->loadedData||!coordinates)return unavailable(DensityReason::NoTerrain);
    const bool meshes=tops&&mode!=CaptureMode::Off&&MeshRulesActive()&&cell->IsAttached();
    if(meshes) {
        if(!tops->Covers(at.x,at.y))return unavailable(DensityReason::AwaitCapture);
        if(auto onMesh=SampleMesh(at.x,at.y,height,*tops,*cell,edgeWidth,worldspace))return *onMesh;
    }
    if(CityMeshesOnly(worldspace)) {auto result=rejected(DensityReason::CityLand);result.rayless=true;return result;}
    const auto* areaWorld=AreaWorld(worldspace);
    const auto areas=AreasAt(areaWorld,at.x,at.y);
    const auto grass=GrassAt(*land->loadedData,at.x-coordinates->worldX,at.y-coordinates->worldY,areas);
    if(grass.weight<=0)return rejected(DensityReason::GrassMask);
    if(grass.weight<1&&SpotUnit(at.x,at.y,kPaintSalt)>=grass.weight)return rejected(DensityReason::PaintShare);
    if(grass.density<1&&SpotUnit(at.x,at.y)>=grass.density)return rejected(DensityReason::RuleDensity);
    at.z=height;
    float water{};if(cell->GetWaterHeight(at,water)&&std::isfinite(water)&&std::abs(water)<4000000&&water>height-2)return rejected(DensityReason::Water);
    float gx=ground.gx,gy=ground.gy;if(!ground.edited)LandGradient(land->loadedData->heights,at.x-coordinates->worldX,at.y-coordinates->worldY,gx,gy);
    const float slopeLength=std::sqrt(1+gx*gx+gy*gy);
    if(1/slopeLength<0.70710678f)return rejected(DensityReason::Slope);
    const Vec3 landNormal{-gx/slopeLength,-gy/slopeLength,1/slopeLength};
    constexpr float above=128,below=32;
    using Verdict=SceneTops::Verdict;
    const bool answering=tops&&mode==CaptureMode::Answer;
    float top=SceneTops::kEmpty;
    auto verdict=tops&&mode!=CaptureMode::Off?tops->Query(at.x,at.y,height,above,&top,answering):Verdict::Unknown;
    if(ground.covered&&verdict==Verdict::Clear)verdict=Verdict::Object;
    if(answering&&verdict==Verdict::Object) {
        if(answers)++answers->objects;
        auto result=rejected(DensityReason::Drawn);result.rayless=true;return result;
    }
    const bool clear=answering&&verdict==Verdict::Clear;
    const bool check=clear&&clearCount&&++*clearCount%32==0;
    if(clear&&answers)++answers->clear;
    float hit=0,blockerZ=0;bool found=false,passed=false,cast=false;RE::TESObjectREFR* blocker=nullptr;std::uint8_t blockerLayer{};
    const auto rayStart=std::chrono::steady_clock::now();
    if(!clear||check) {
        cast=true;
        const float scale=RE::bhkWorld::GetWorldScale();
        const float toZ=height-below;float fromZ=height+above;
        for(unsigned pass=0;pass<=6&&fromZ>toZ;++pass) {
            RE::bhkPickData pick;
            pick.rayInput.from=RE::hkVector4(at.x*scale,at.y*scale,fromZ*scale,0);
            pick.rayInput.to=RE::hkVector4(at.x*scale,at.y*scale,toZ*scale,0);
            pick.rayInput.filterInfo.SetCollisionLayer(RE::COL_LAYER::kLOS);tes->Pick(pick);
            if(!pick.rayOutput.HasHit()||!pick.rayOutput.rootCollidable)break;
            const auto* collidable=pick.rayOutput.rootCollidable;
            auto* ref=RE::TESHavokUtilities::FindCollidableRef(*collidable);
            const float z=fromZ+(toZ-fromZ)*std::clamp(pick.rayOutput.hitFraction,0.0f,1.0f);
            if(!std::isfinite(z))break;
            if(PassesThrough(collidable->GetCollisionLayer(),ref)) {passed=true;fromZ=z-1;continue;}
            if(ref) {blocker=ref;blockerZ=z;blockerLayer=static_cast<std::uint8_t>(collidable->GetCollisionLayer());break;}
            hit=z;found=true;break;
        }
    }
    const float rayUs=cast?std::chrono::duration<float,std::micro>(std::chrono::steady_clock::now()-rayStart).count():0.0f;
    auto missOf=[&]{
        CaptureMiss miss;miss.form=blocker->GetFormID();miss.layer=blockerLayer;miss.top=top;miss.ground=height;miss.hit=blockerZ;
        if(auto* base=blocker->GetBaseObject()) {
            miss.base=base->GetFormID();miss.type=static_cast<std::uint8_t>(base->GetFormType());
            if(const auto* model=base->As<RE::TESModel>())if(const char* path=model->GetModel())miss.model=path;
        }
        return miss;
    };
    if(answering&&answers&&cast) {
        if(check) {++answers->checks;if(blocker&&blockerZ>height+SceneTops::kTolerance) {++answers->checkMisses;answers->lastMiss=missOf();}}
        else if(verdict==Verdict::Overhang) {++answers->overhang;if(blocker)++answers->overhangMet;}
        else {++answers->unknown;if(blocker)++answers->unknownMet;}
    }
    if(tops&&compare&&mode==CaptureMode::Compare&&cast) {
        ++compare->probes;
        switch(verdict) {
        case SceneTops::Verdict::Unknown:++compare->unknown;break;
        case SceneTops::Verdict::Overhang:++compare->overhang;if(blocker)++compare->overhangMet;break;
        case SceneTops::Verdict::Object:
            if(blocker)++compare->agreeObject;
            else {++compare->drawnOnly;compare->lastDrawnOnlyRise=top-height;compare->worstDrawnOnlyRise=std::max(compare->worstDrawnOnlyRise,top-height);}
            break;
        case SceneTops::Verdict::Clear:
            if(!blocker) {++compare->agreeClear;break;}
            if(auto* base=blocker->GetBaseObject();base&&(base->Is(RE::FormType::Tree)||base->Is(RE::FormType::Flora))) {++compare->plants;break;}
            if(blockerZ<=height+SceneTops::kTolerance) {++compare->buried;break;}
            ++compare->missed;compare->lastMiss=missOf();
            break;
        }
    }
    auto after=[&](DensitySample result){
        result.passedThrough=passed;result.rayMicroseconds=rayUs;result.rayCast=cast;result.rayless=!cast;
        result.checked=check;result.missed=check&&blocker;result.proving=answering&&cast&&!check;result.found=result.proving&&blocker;return result;
    };
    if(blocker)return after(rejected(DensityReason::Reference));
    if(!found&&!clear)return after(unavailable(DensityReason::NoCollision));
    if(ground.edited) {if(found&&ground.covered)height=hit;}
    else if(found&&std::abs(hit-height)>24)return after(rejected(DensityReason::HeightMismatch));
    const float cellX=coordinates->worldX,cellY=coordinates->worldY;
    const float edge=MaskEdgeFactor(at.x,at.y,kGrassEdgeShare,edgeWidth,[&](float x,float y)->std::optional<float>{
            if(x>=cellX&&x<cellX+4096&&y>=cellY&&y<cellY+4096)return GrassWeight(*land->loadedData,x-cellX,y-cellY,AreasAt(areaWorld,x,y));
            RE::NiPoint3 neighbor{x,y,height};
            auto* adjacent=tes->GetCell(neighbor);
            if(!adjacent||adjacent->IsInteriorCell())return {};
            const auto& adjacentData=adjacent->GetRuntimeData();const auto* adjacentCoordinates=adjacent->GetCoordinates();
            if(!adjacentData.worldSpace||adjacentData.worldSpace->GetFormID()!=worldspace||!adjacentData.cellLand||!adjacentData.cellLand->loadedData||!adjacentCoordinates)return {};
            return GrassWeight(*adjacentData.cellLand->loadedData,neighbor.x-adjacentCoordinates->worldX,neighbor.y-adjacentCoordinates->worldY,AreasAt(areaWorld,neighbor.x,neighbor.y));
        });
    DensitySample valid{GroundStatus::Valid,height,DensityReason::None,edge,SpeciesAt(*land->loadedData,at.x-cellX,at.y-cellY,at.x,at.y,areas)};
    valid.normal=landNormal;
    return after(valid);
}
DensitySample SampleMeshPlant(Vec3 position,std::uint64_t worldspace,const GrassSurvey& survey,float densityScale,const SceneTops* tops) {
    auto unavailable=[](DensityReason reason){return DensitySample{GroundStatus::Unavailable,0,reason};};
    auto rejected=[](DensityReason reason){return DensitySample{GroundStatus::Rejected,0,reason};};
    auto* tes=RE::TES::GetSingleton();if(!tes)return unavailable(DensityReason::NoTerrain);
    RE::NiPoint3 at{position.x,position.y,position.z};auto* cell=tes->GetCell(at);
    if(!cell||cell->IsInteriorCell())return unavailable(DensityReason::NoTerrain);
    auto* space=cell->GetRuntimeData().worldSpace;if(!space||space->GetFormID()!=worldspace)return unavailable(DensityReason::NoTerrain);
    Ground ground;if(!GroundAt(*tes,at,tops,ground))return unavailable(DensityReason::NoTerrain);
    float height=ground.height;
    auto* land=cell->GetRuntimeData().cellLand;const auto* coordinates=cell->GetCoordinates();
    if(!land||!land->loadedData||!coordinates)return unavailable(DensityReason::NoTerrain);
    if(CityMeshesOnly(worldspace))return rejected(DensityReason::CityLand);
    at.z=height;
    float water{};if(cell->GetWaterHeight(at,water)&&std::isfinite(water)&&std::abs(water)<4000000&&water>height-2)return rejected(DensityReason::Water);
    auto* texture=tes->GetLandTexture(at);if(!texture)return rejected(DensityReason::GrassMask);
    const auto list=survey.lists.find(texture);
    if(list==survey.lists.end()||list->second.empty())return rejected(DensityReason::GrassMask);
    float gx=ground.gx,gy=ground.gy;if(!ground.edited)LandGradient(land->loadedData->heights,at.x-coordinates->worldX,at.y-coordinates->worldY,gx,gy);
    const float slopeLength=std::sqrt(1+gx*gx+gy*gy);
    const float degrees=std::acos(std::clamp(1/slopeLength,-1.0f,1.0f))*57.2957795f;
    constexpr std::uint32_t kMeshPlantSalt=0x510E527Fu;
    const float u=SpotUnit(at.x,at.y,kMeshPlantSalt);
    float total=0;
    for(const auto index:list->second)if(index<survey.types.size())total+=survey.types[index].cover*densityScale;
    const float scale=total>1?1/total:1.0f;
    float reached=0;
    for(const auto index:list->second) {
        if(index>=survey.types.size())continue;
        const auto& type=survey.types[index];
        reached+=type.cover*densityScale*scale;
        if(u>=reached)continue;
        if(degrees<type.minSlope||degrees>type.maxSlope)return rejected(DensityReason::Slope);
        DensitySample sample{GroundStatus::Valid,height,DensityReason::None,1,index};
        sample.rayless=true;
        if(type.fitSlope)sample.normal={-gx/slopeLength,-gy/slopeLength,1/slopeLength};
        return sample;
    }
    return rejected(DensityReason::RuleDensity);
}
GroundPatch SampleGroundPatch(const Root& root,float radius,std::uint64_t worldspace,const SceneTops* tops) {
    auto* tes=RE::TES::GetSingleton();if(!tes)return {};
    const RE::NiPoint3 anchor{root.position.x,root.position.y,root.position.z};
    if(Ground land;tops&&MeshRulesActive()&&GroundAt(*tes,anchor,tops,land)&&std::abs(land.height-root.position.z)>4) {
        const auto surface=tops->SurfaceAt(anchor.x,anchor.y);
        if(!surface)return {};
        if(!surface->rule)return {GroundStatus::Rejected};
        constexpr int corners[5][2]{{0,0},{1,1},{1,-1},{-1,1},{-1,-1}};
        std::array<GroundPoint,5> points;
        for(unsigned i=0;i<5;++i) {
            RE::NiPoint3 at{anchor.x+corners[i][0]*radius,anchor.y+corners[i][1]*radius,anchor.z};
            const auto height=tops->HeightOn(at.x,at.y,surface->rule);if(!height)return {GroundStatus::Rejected};
            at.z=*height;
            auto* cell=tes->GetCell(at);if(!cell||cell->IsInteriorCell())return {};
            float water{};
            const bool submerged=cell->GetWaterHeight(at,water)&&std::isfinite(water)&&std::abs(water)<4000000&&water>*height-2;
            points[i]={*height,true,submerged};
        }
        return FitGroundPatch(root,radius,points,MeshLeastUp());
    }
    auto* texture=tes->GetLandTexture(anchor);if(!texture)return {};
    constexpr int offsets[5][2]{{0,0},{1,1},{1,-1},{-1,1},{-1,-1}};
    std::array<GroundPoint,5> points;
    for(unsigned i=0;i<5;++i) {
        RE::NiPoint3 at{anchor.x+offsets[i][0]*radius,anchor.y+offsets[i][1]*radius,anchor.z};
        auto* cell=tes->GetCell(at);
        if(!cell||cell->IsInteriorCell())return {};
        auto* space=cell->GetRuntimeData().worldSpace;
        if(!space||space->GetFormID()!=worldspace)return {};
        Ground ground;if(!GroundAt(*tes,at,tops,ground))return {};
        const float height=ground.height;
        if(i==0&&std::abs(height-root.position.z)>4)return {GroundStatus::Rejected};
        auto* sampleTexture=tes->GetLandTexture(at);if(!sampleTexture)return {};
        if(sampleTexture!=texture)return {GroundStatus::Rejected};
        float water{};const bool hasWater=cell->GetWaterHeight(at,water);
        if(hasWater&&std::isfinite(water)&&std::abs(water)<4000000&&water>height-2)return {GroundStatus::Rejected};
        points[i]={height,true,false};
    }
    return FitGroundPatch(root,radius,points);
}
}
