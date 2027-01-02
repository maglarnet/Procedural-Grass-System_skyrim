// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include "FarObjects.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <string_view>
namespace NMN::Grass {
namespace {
struct LodWalk {
    float minX{},minY{},maxX{},maxY{};
    std::vector<RE::BSGeometry*>* out{};FarObjectStats* stats{};
    std::uint64_t hash{0xcbf29ce484222325ull};
};
void Mix(std::uint64_t& hash,std::uint64_t value) {for(int i=0;i<8;++i) {hash^=(value>>(8*i))&0xFF;hash*=0x100000001b3ull;}}
bool StartsWith(std::string_view name,std::string_view lowerPrefix) {
    if(name.size()<lowerPrefix.size())return false;
    for(std::size_t i=0;i<lowerPrefix.size();++i) {
        const char c=name[i]>='A'&&name[i]<='Z'?static_cast<char>(name[i]-'A'+'a'):name[i];
        if(c!=lowerPrefix[i])return false;
    }
    return true;
}
enum class LodKind {Objects,Trees,Grass};
LodKind KindOf(std::string_view name,LodKind inherited) {
    if(StartsWith(name,"tree"))return LodKind::Trees;
    if(StartsWith(name,"grass"))return LodKind::Grass;
    return inherited;
}
std::string_view NameOf(const RE::NiAVObject* object) {const char* raw=object?object->name.c_str():nullptr;return raw?raw:"";}
std::string NameKey(const RE::NiAVObject& object) {
    const auto parent=NameOf(object.parent),own=NameOf(&object);
    return std::format("{}/{}",parent.empty()?"-":parent,own.empty()?"-":own);
}
bool LodObjectShape(RE::BSGeometry& geometry) {
    using Flag=RE::BSShaderProperty::EShaderPropertyFlag;
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(geometry.GetGeometryRuntimeData().shaderProperty.get());
    return lighting&&lighting->flags.any(Flag::kLODObjects,Flag::kHDLODObjects);
}
bool DrawnKind(RE::BSGeometry& geometry) {
    using Type=RE::BSGeometry::Type;
    const auto type=geometry.GetType();
    return (type==Type::kTriShape||type==Type::kSubIndexTriShape)&&!geometry.GetGeometryRuntimeData().skinInstance;
}
// Only the log asks for the names, so they are counted in a walk of their own (FarObjects::WantNames).
void TallyNames(RE::NiAVObject* object,std::map<std::string,unsigned>& names,std::map<std::string,unsigned>& hiddenNames,unsigned depth,bool hidden) {
    if(!object||depth>64)return;
    hidden=hidden||object->GetFlags().any(RE::NiAVObject::Flag::kHidden);
    if(auto* node=object->AsNode()) {for(auto& child:node->GetChildren())if(child)TallyNames(child.get(),names,hiddenNames,depth+1,hidden);return;}
    if(auto* geometry=object->AsGeometry();geometry&&(hidden||DrawnKind(*geometry))&&LodObjectShape(*geometry))++(hidden?hiddenNames:names)[NameKey(*geometry)];
}
void AddLodShape(RE::BSGeometry& geometry,LodWalk& w,LodKind kind) {
    if(!DrawnKind(geometry)) {++w.stats->otherKinds;return;}
    auto& data=geometry.GetGeometryRuntimeData();
    using Flag=RE::BSShaderProperty::EShaderPropertyFlag;
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());
    if(!lighting) {++w.stats->otherKinds;return;}
    if(!lighting->flags.any(Flag::kLODObjects,Flag::kHDLODObjects)) {if(lighting->flags.any(Flag::kLODLandscape))++w.stats->terrain;else ++w.stats->otherKinds;return;}
    kind=KindOf(NameOf(&geometry),kind);
    if(kind==LodKind::Trees) {++w.stats->treeLod;return;}
    if(kind==LodKind::Grass) {++w.stats->grassLod;return;}
    const auto& b=geometry.worldBound;
    if(std::isfinite(b.radius)&&b.radius>0&&std::isfinite(b.center.x)&&std::isfinite(b.center.y)) {
        const float dx=b.center.x-std::clamp(b.center.x,w.minX,w.maxX),dy=b.center.y-std::clamp(b.center.y,w.minY,w.maxY);
        if(dx*dx+dy*dy>b.radius*b.radius) {++w.stats->outside;return;}
    }
    auto* renderer=data.rendererData;
    if(!renderer||!renderer->vertexBuffer||!renderer->indexBuffer) {++w.stats->otherKinds;return;}
    auto* shape=geometry.AsTriShape();if(!shape) {++w.stats->otherKinds;return;}
    const unsigned triangles=shape->GetTrishapeRuntimeData().triangleCount;
    std::uint64_t desc{};std::memcpy(&desc,&data.vertexDesc,sizeof(desc));
    const auto layout=DecodeVertexDesc(desc);
    if(!layout.valid||!triangles) {++w.stats->badLayouts;return;}
    Mix(w.hash,reinterpret_cast<std::uintptr_t>(&geometry));Mix(w.hash,triangles);
    w.stats->triangles+=triangles;
    w.out->push_back(&geometry);
}
// Only for a shape AddLodShape let through, in the same update.
CaptureMesh MeshOf(RE::BSGeometry& geometry,float originX,float originY,float baseZ) {
    auto& data=geometry.GetGeometryRuntimeData();const auto* renderer=data.rendererData;
    std::uint64_t desc{};std::memcpy(&desc,&data.vertexDesc,sizeof(desc));
    const auto layout=DecodeVertexDesc(desc);const unsigned triangles=geometry.AsTriShape()->GetTrishapeRuntimeData().triangleCount;
    CaptureMesh mesh;
    mesh.vertices=reinterpret_cast<ID3D11Buffer*>(renderer->vertexBuffer);mesh.indices=reinterpret_cast<ID3D11Buffer*>(renderer->indexBuffer);
    mesh.stride=layout.stride;mesh.positionOffset=0;mesh.indexCount=triangles*3;mesh.halfPositions=!layout.fullPrecision;
    const auto& t=geometry.world;const float s=t.scale;
    const float origin[3]{originX,originY,baseZ};const float translate[3]{t.translate.x,t.translate.y,t.translate.z};
    for(int r=0;r<3;++r) {
        mesh.rows[r*4+0]=t.rotate.entry[r][0]*s;mesh.rows[r*4+1]=t.rotate.entry[r][1]*s;mesh.rows[r*4+2]=t.rotate.entry[r][2]*s;
        mesh.rows[r*4+3]=translate[r]-origin[r];
    }
    return mesh;
}
void WalkLod(RE::NiAVObject* object,LodWalk& w,unsigned depth,LodKind kind) {
    if(!object||depth>64)return;
    if(object->GetFlags().any(RE::NiAVObject::Flag::kHidden)) {++w.stats->hidden;return;}
    if(auto* node=object->AsNode()) {
        kind=KindOf(NameOf(node),kind);
        for(auto& child:node->GetChildren())if(child)WalkLod(child.get(),w,depth+1,kind);
        return;
    }
    if(auto* geometry=object->AsGeometry())AddLodShape(*geometry,w,kind);
}
std::string NameList(const std::map<std::string,unsigned>& names) {
    std::vector<std::pair<std::string,unsigned>> sorted(names.begin(),names.end());
    std::sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){return a.second!=b.second?a.second>b.second:a.first<b.first;});
    std::string text;unsigned shown=0,rest=0;
    for(const auto& [name,count]:sorted) {
        if(shown<10) {text+=std::format("{}{} {}",shown?", ":"",name,count);++shown;}else rest+=count;
    }
    if(rest)text+=std::format(", {} more",rest);
    return text.empty()?std::string{"none"}:text;
}
double Since(std::chrono::steady_clock::time_point started) {return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();}
}
void FarObjects::Update(ID3D11Device* device,ID3D11DeviceContext* context,float time,float centerX,float centerY,float centerZ,const SceneTops& tops,std::string& error) {
    if(failed_||!device||!context)return;
    if(device!=device_) {
        gpu_=FarObjectMap{};drawn_=false;near_.clear();
        if(!gpu_.Create(device,error)) {failed_=true;return;}
        device_=device;
    }
    constexpr float cell=SceneTops::kCell;
    const int originX=static_cast<int>(std::floor(centerX/cell))-kHalfCells,originY=static_cast<int>(std::floor(centerY/cell))-kHalfCells;
    const bool recentre=!drawn_||originX!=originX_||originY!=originY_;
    if(recentre||time>=nextCheck_) {
        nextCheck_=time+kCheckSeconds;
        const auto started=std::chrono::steady_clock::now();
        FarObjectStats walk=stats_;
        walk.shapes=walk.triangles=walk.treeLod=walk.grassLod=walk.terrain=walk.otherKinds=walk.outside=walk.badLayouts=walk.hidden=0;
        shapes_.clear();
        const float x0=static_cast<float>(originX)*cell,y0=static_cast<float>(originY)*cell;
        LodWalk w{x0,y0,x0+FarObjectMap::kExtent,y0+FarObjectMap::kExtent,&shapes_,&walk};
        auto* tes=RE::TES::GetSingleton();auto* root=tes?tes->lodLandRoot:nullptr;
        if(root)WalkLod(root,w,0,LodKind::Objects);
        walk.shapes=static_cast<unsigned>(shapes_.size());
        if(namesWanted_) {
            std::map<std::string,unsigned> names,hiddenNames;if(root)TallyNames(root,names,hiddenNames,0,false);
            walk.names=NameList(names);walk.hiddenNames=NameList(hiddenNames);namesWanted_=false;
        }
        walk.walkMs=Since(started);walk.worstWalkMs=std::max(walk.worstWalkMs,walk.walkMs);
        if(recentre||w.hash!=lodHash_) {
            const auto drawing=std::chrono::steady_clock::now();
            std::vector<CaptureMesh> meshes;meshes.reserve(shapes_.size());
            for(auto* shape:shapes_)meshes.push_back(MeshOf(*shape,x0,y0,centerZ));
            gpu_.Draw(context,meshes);
            walk.drawMs=Since(drawing);walk.worstDrawMs=std::max(walk.worstDrawMs,walk.drawMs);
            ++walk.draws;if(recentre)++walk.recentred;else ++walk.lodChanged;
            lodHash_=w.hash;baseZ_=centerZ;
            if(recentre) {
                gpu_.ClearNear(context);for(auto& [key,state]:near_)state.uploaded=false;
                originX_=originX;originY_=originY;
            }
            drawn_=true;
        }
        walk.originX=originX_;walk.originY=originY_;
        stats_=walk;
    }
    if(!drawn_)return;
    const auto started=std::chrono::steady_clock::now();
    unsigned coarsened=0,uploads=0;
    std::vector<SceneTops::CellKey> present;
    tops.ForEach([&](SceneTops::CellKey key,const std::vector<float>& cellTops,float captured) {
        present.push_back(key);
        auto& state=near_[key];
        if(!state.coarse.empty()&&state.time==captured)return;
        if(coarsened>=kCoarsenPerFrame)return;
        auto coarse=CoarsenTops(cellTops,SceneTops::kSize,SceneTops::kSize/FarObjectMap::kCellTexels);
        if(coarse.empty())return;
        state.coarse=std::move(coarse);state.time=captured;state.uploaded=false;++coarsened;
    });
    auto place=[&](SceneTops::CellKey key,unsigned& column,unsigned& row) {
        const int cx=key.x-originX_,cy=key.y-originY_;
        if(cx<0||cy<0||cx>=2*kHalfCells||cy>=2*kHalfCells)return false;
        column=static_cast<unsigned>(cx)*FarObjectMap::kCellTexels;row=static_cast<unsigned>(cy)*FarObjectMap::kCellTexels;return true;
    };
    for(auto it=near_.begin();it!=near_.end();) {
        if(std::find(present.begin(),present.end(),it->first)!=present.end()) {++it;continue;}
        unsigned column{},row{};
        if(it->second.uploaded&&place(it->first,column,row)) {
            if(empty_.empty())empty_.assign(static_cast<std::size_t>(FarObjectMap::kCellTexels)*FarObjectMap::kCellTexels,SceneTops::kEmpty);
            gpu_.UploadNear(context,column,row,empty_);++uploads;
        }
        it=near_.erase(it);
    }
    unsigned shown=0;
    for(auto& [key,state]:near_) {
        if(state.coarse.empty())continue;
        unsigned column{},row{};
        if(!place(key,column,row)) {state.uploaded=true;continue;}
        if(!state.uploaded&&uploads<kUploadsPerFrame) {gpu_.UploadNear(context,column,row,state.coarse);state.uploaded=true;++uploads;++stats_.nearUploads;}
        if(state.uploaded)++shown;
    }
    stats_.nearCells=shown;
    if(coarsened||uploads) {stats_.nearMs=Since(started);stats_.worstNearMs=std::max(stats_.worstNearMs,stats_.nearMs);}
}
void FarObjects::Constants(int mode,float a[4],float b[4]) const {
    constexpr float cell=SceneTops::kCell;
    a[0]=static_cast<float>(originX_)*cell;a[1]=static_cast<float>(originY_)*cell;a[2]=1/FarObjectMap::kTexel;
    a[3]=drawn_&&!failed_?static_cast<float>(mode):0.0f;
    b[0]=baseZ_;b[1]=kTolerance;b[2]=kCeiling;b[3]=static_cast<float>(FarObjectMap::kSize);
}
}
