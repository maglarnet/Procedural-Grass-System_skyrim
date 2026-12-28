// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <Windows.h>
#include "MeshPlants.h"
#include "HeightCapture.h"
#include "MeshPlantCover.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <set>
#include <unordered_map>
namespace NMN::Grass {
namespace {
std::string Lower(std::string text) {std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return text;}
std::string Field(const std::string& text) {
    std::string out="\"";for(char c:text)out+=c=='"'?std::string("\"\""):std::string(1,c);return out+"\"";
}
std::string TexturePath(RE::BSLightingShaderProperty& lighting,RE::BSTextureSet::Texture slot) {
    auto* material=static_cast<RE::BSLightingShaderMaterialBase*>(lighting.GetBaseMaterial());
    if(!material||!material->textureSet)return {};
    const char* path=material->textureSet->GetTexturePath(slot);
    return path&&*path?std::string(path):std::string{};
}
void Inspect(RE::NiAVObject* object,ModelStats& stats,std::set<std::string>& textures,unsigned depth) {
    if(!object||depth>64)return;
    if(auto* node=object->AsNode()) {
        if(const auto* rtti=object->GetRTTI();rtti&&rtti->GetName()) {
            const std::string_view name=rtti->GetName();
            if(depth==0&&name=="BSTreeNode")stats.treeRoot=true;
            else if(name=="BSLeafAnimNode"||name=="BSTreeNode")++stats.leafNodes;
        }
        for(auto& child:node->GetChildren())Inspect(child.get(),stats,textures,depth+1);
        return;
    }
    auto* geometry=object->AsGeometry();if(!geometry)return;
    using Type=RE::BSGeometry::Type;
    const auto type=geometry->GetType();
    if(!(type==Type::kTriShape||type==Type::kMeshLODTriShape))return;
    auto& data=geometry->GetGeometryRuntimeData();
    ++stats.shapes;
    if(data.skinInstance) {++stats.skinned;return;}
    if(const auto* alpha=data.alphaProperty.get()) {stats.alphaTested+=alpha->GetAlphaTesting()?1u:0u;stats.alphaBlended+=alpha->GetAlphaBlending()?1u:0u;}
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());
    if(!lighting)++stats.unlit;
    else {
        using Flag=RE::BSShaderProperty::EShaderPropertyFlag;
        stats.twoSided+=lighting->flags.any(Flag::kTwoSided)?1u:0u;
        for(auto slot:{RE::BSTextureSet::Texture::kDiffuse,RE::BSTextureSet::Texture::kNormal})
            if(auto path=TexturePath(*lighting,slot);!path.empty()&&textures.insert(Lower(path)).second)stats.textures.push_back(path);
    }
    auto* shape=geometry->AsTriShape();
    if(!data.rendererData||!data.rendererData->vertexBuffer||!data.rendererData->indexBuffer)++stats.noBuffers;
    std::uint64_t raw{};std::memcpy(&raw,&data.vertexDesc,sizeof(raw));
    const auto layout=DecodeVertexDesc(raw);
    if(!layout.valid)++stats.badLayouts;
    else if(!layout.fullPrecision)++stats.halfPositions;
    if(shape) {const auto& runtime=shape->GetTrishapeRuntimeData();stats.triangles+=runtime.triangleCount;stats.vertices+=runtime.vertexCount;}
}
}
GrassSurvey SurveyGrassTypes() {
    GrassSurvey survey;
    auto* handler=RE::TESDataHandler::GetSingleton();if(!handler)return survey;
    std::unordered_map<const RE::TESGrass*,std::size_t> index;std::vector<unsigned> lists;std::set<std::string> models;
    for(auto* texture:handler->GetFormArray<RE::TESLandTexture>()) {
        if(!texture)continue;
        ++survey.textures;
        unsigned listed=0;std::vector<std::uint32_t> list;
        for(auto* grass:texture->textureGrassList) {
            if(!grass)continue;
            ++listed;++survey.entries;
            auto [it,added]=index.try_emplace(grass,survey.types.size());
            list.push_back(static_cast<std::uint32_t>(it->second));
            if(added) {
                GrassType type;type.formId=grass->GetFormID();
                if(const char* id=grass->GetFormEditorID();id&&*id)type.editorId=id;
                if(const auto* file=grass->GetFile(0))type.plugin=std::string(file->GetFilename());
                if(const char* path=grass->GetModel();path&&*path)type.model=path;
                const auto& d=grass->data;
                type.density=static_cast<std::uint8_t>(d.density);type.minSlope=static_cast<std::uint8_t>(d.minSlopeDegrees);type.maxSlope=static_cast<std::uint8_t>(d.maxSlopeDegrees);
                type.fromWater=d.distanceFromWaterLevel;type.underwater=d.underwater.underlying();
                type.positionRange=d.positionRange;type.heightRange=d.heightRange;type.colorRange=d.colorRange;type.wavePeriod=d.wavePeriod;
                type.fitSlope=d.flags.any(RE::TESGrass::GRASS_DATA::Flag::kFitSlope);
                survey.types.push_back(std::move(type));
                ++survey.plugins[survey.types.back().plugin.empty()?std::string("(unknown)"):survey.types.back().plugin];
                if(!survey.types.back().model.empty())models.insert(Lower(survey.types.back().model));
            }
            ++survey.types[it->second].textures;
        }
        if(listed) {++survey.listing;lists.push_back(listed);survey.lists[texture]=std::move(list);}
    }
    survey.models=static_cast<unsigned>(models.size());
    if(!lists.empty()) {std::sort(lists.begin(),lists.end());survey.longestList=lists.back();survey.medianList=lists[lists.size()/2];}
    return survey;
}
void LogGrassSurvey(const GrassSurvey& survey,int maxTypes,const std::filesystem::path& table) {
    std::vector<unsigned> densities;for(const auto& t:survey.types)densities.push_back(t.density);std::sort(densities.begin(),densities.end());
    std::string plugins;
    std::vector<std::pair<unsigned,std::string>> byCount;for(const auto& [name,count]:survey.plugins)byCount.emplace_back(count,name);
    std::sort(byCount.rbegin(),byCount.rend());
    for(std::size_t i=0;i<byCount.size()&&i<6;++i)plugins+=fmt::format("{}{} {}",plugins.empty()?"":", ",byCount[i].second,byCount[i].first);
    if(byCount.size()>6)plugins+=fmt::format(" and {} more",byCount.size()-6);
    SKSE::log::info("NMN mesh plants (phase 0): {} of {} landscape textures list grass ({} entries, up to {} a texture, median {}; the game draws {} a texture, iMaxGrassTypesPerTexure); {} grass types from {}; {} distinct models; density {} to {} (median {})",
        survey.listing,survey.textures,survey.entries,survey.longestList,survey.medianList,maxTypes,survey.types.size(),plugins.empty()?std::string("none"):plugins,survey.models,
        densities.empty()?0u:densities.front(),densities.empty()?0u:densities.back(),densities.empty()?0u:densities[densities.size()/2]);
    std::ofstream out(table,std::ios::binary|std::ios::trunc);
    if(!out) {SKSE::log::warn("NMN mesh plants: could not write {}",table.string());return;}
    out<<"editorId,plugin,formId,model,density,minSlope,maxSlope,fromWater,underwater,positionRange,heightRange,colorRange,wavePeriod,fitSlope,textures,cover\r\n";
    for(const auto& t:survey.types)
        out<<Field(t.editorId)<<','<<Field(t.plugin)<<','<<fmt::format("{:08X}",t.formId)<<','<<Field(t.model)<<','<<unsigned(t.density)<<','<<unsigned(t.minSlope)<<','<<unsigned(t.maxSlope)<<','
           <<t.fromWater<<','<<t.underwater<<','<<t.positionRange<<','<<t.heightRange<<','<<t.colorRange<<','<<t.wavePeriod<<','<<(t.fitSlope?1:0)<<','<<t.textures<<','<<t.cover<<"\r\n";
    SKSE::log::info("NMN mesh plants: the grass types' table is {}",table.string());
}
GrassCoverStats PrepareGrassCover(GrassSurvey& survey,float grid,int maxTypes) {
    GrassCoverStats stats;
    for(auto& type:survey.types)type.cover=GrassCover(type.density,type.positionRange,grid);
    const auto limit=GrassListLimit(maxTypes);
    for(auto& [texture,list]:survey.lists) {
        if(list.size()>limit) {++stats.cutLists;stats.cutEntries+=static_cast<unsigned>(list.size()-limit);list.resize(limit);}
        float total=0;
        for(const auto index:list)if(index<survey.types.size())total+=survey.types[index].cover;
        stats.densest=std::max(stats.densest,total);
    }
    return stats;
}
std::vector<std::string> SurveyModels(const GrassSurvey& survey) {
    std::map<std::string,std::pair<unsigned,std::string>> uses;
    for(const auto& t:survey.types)if(!t.model.empty()) {auto& u=uses[Lower(t.model)];++u.first;if(u.second.empty())u.second=t.model;}
    std::vector<std::pair<unsigned,std::string>> order;for(const auto& [key,u]:uses)order.emplace_back(u.first,u.second);
    std::stable_sort(order.begin(),order.end(),[](const auto& a,const auto& b){return a.first>b.first;});
    std::vector<std::string> out;for(auto& [count,path]:order)out.push_back(path);
    return out;
}
void ModelSurvey::Start(std::vector<std::string> models,double interval,std::filesystem::path table,bool stepped) {
    if(started_)return;
    models_=std::move(models);interval_=interval;table_=std::move(table);started_=true;stepped_=stepped;
    if(!stepped)worker_=std::jthread([this](std::stop_token stop){Run(stop);});
}
void ModelSurvey::Stop() {if(worker_.joinable()) {worker_.request_stop();worker_.join();}}
ModelStats ModelSurvey::Load(const std::string& path) {
    const RE::BSModelDB::DBTraits::ArgsType args{};
    ModelStats stats;stats.model=path;
    const auto started=std::chrono::steady_clock::now();
    RE::NiPointer<RE::NiNode> root;
    for(const auto& tried:{path,std::string("meshes\\")+path}) {
        if(RE::BSModelDB::Demand(tried.c_str(),root,args)==RE::BSResource::ErrorCode::kNone&&root) {stats.loaded=true;stats.loadedAs=tried;break;}
        root.reset();
    }
    stats.loadMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    if(root) {std::set<std::string> seen;Inspect(root.get(),stats,seen,0);}
    root.reset();
    return stats;
}
void ModelSurvey::Step() {
    if(!stepped_||!started_||done_.load(std::memory_order_acquire))return;
    const auto now=std::chrono::steady_clock::now();
    if(now<next_)return;
    if(index_<models_.size()) {
        auto stats=Load(models_[index_++]);
        {std::lock_guard guard(lock_);results_.push_back(std::move(stats));}
        next_=std::chrono::steady_clock::now()+std::chrono::microseconds(static_cast<long long>(interval_*1e6));
    }
    if(index_>=models_.size()) {WriteTable();done_.store(true,std::memory_order_release);}
}
void ModelSurvey::Run(std::stop_token stop) {
    for(const auto& path:models_) {
        if(stop.stop_requested())return;
        auto stats=Load(path);
        {std::lock_guard guard(lock_);results_.push_back(std::move(stats));}
        for(double waited=0;waited<interval_&&!stop.stop_requested();waited+=0.05)std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    WriteTable();
    done_.store(true,std::memory_order_release);
}
void ModelSurvey::WriteTable() {
    std::ofstream out(table_,std::ios::binary|std::ios::trunc);
    if(out) {
        out<<"model,loaded,loadedAs,loadMs,shapes,triangles,vertices,alphaTested,alphaBlended,twoSided,halfPositions,badLayouts,noBuffers,skinned,unlit,textures,treeRoot,leafNodes\r\n";
        std::lock_guard guard(lock_);
        for(const auto& s:results_) {
            std::string textures;for(const auto& t:s.textures)textures+=(textures.empty()?"":";")+t;
            out<<Field(s.model)<<','<<(s.loaded?1:0)<<','<<Field(s.loadedAs)<<','<<fmt::format("{:.2f}",s.loadMs)<<','<<s.shapes<<','<<s.triangles<<','<<s.vertices<<','<<s.alphaTested<<','<<s.alphaBlended<<','
               <<s.twoSided<<','<<s.halfPositions<<','<<s.badLayouts<<','<<s.noBuffers<<','<<s.skinned<<','<<s.unlit<<','<<Field(textures)<<','<<(s.treeRoot?1:0)<<','<<s.leafNodes<<"\r\n";
        }
    }
}
std::string ModelSurvey::Summary() const {
    std::lock_guard guard(lock_);
    unsigned loaded=0,failed=0,shapes=0,alphaTested=0,alphaBlended=0,twoSided=0,half=0,bad=0,noBuffers=0,skinned=0,unlit=0,viaMeshes=0,treeRoots=0,leafNodes=0;std::uint64_t triangles=0;
    std::vector<unsigned> perModel;std::vector<double> times;std::string slowest;double slowestMs=0;std::set<std::string> textures;
    for(const auto& s:results_) {
        if(!s.loaded) {++failed;continue;}
        ++loaded;shapes+=s.shapes;triangles+=s.triangles;alphaTested+=s.alphaTested;alphaBlended+=s.alphaBlended;twoSided+=s.twoSided;half+=s.halfPositions;bad+=s.badLayouts;
        noBuffers+=s.noBuffers;skinned+=s.skinned;unlit+=s.unlit;viaMeshes+=s.loadedAs.rfind("meshes\\",0)==0&&s.model.rfind("meshes\\",0)!=0?1u:0u;
        treeRoots+=s.treeRoot?1u:0u;leafNodes+=s.leafNodes;
        perModel.push_back(s.triangles);times.push_back(s.loadMs);if(s.loadMs>slowestMs) {slowestMs=s.loadMs;slowest=s.model;}
        for(const auto& t:s.textures)textures.insert(Lower(t));
    }
    std::sort(perModel.begin(),perModel.end());std::sort(times.begin(),times.end());
    return fmt::format("{} of {} models{}: {} loaded ({} as meshes\\...), {} failed; {} shapes, {} triangles (median {} a model, largest {}); alpha-tested shapes {}, blended {}, two-sided {}; half positions {}, layouts refused {}, without buffers {}, skinned {}, unlit {}; {} distinct textures; tree roots {}, leaf animation nodes {}; load median {:.2f} ms, longest {:.2f} ms ({})",
        results_.size(),models_.size(),done_.load(std::memory_order_acquire)?" (done)":"",loaded,viaMeshes,failed,shapes,triangles,perModel.empty()?0u:perModel[perModel.size()/2],perModel.empty()?0u:perModel.back(),
        alphaTested,alphaBlended,twoSided,half,bad,noBuffers,skinned,unlit,textures.size(),treeRoots,leafNodes,times.empty()?0.0:times[times.size()/2],slowestMs,slowest.empty()?std::string("none"):slowest);
}
struct MeshModels::Slot {
    std::string path;std::atomic<int> state{0};
    RE::NiPointer<RE::NiNode> root;RE::BSLightingShaderProperty* lighting{};MeshPlantModel model;double loadMs{};
};
namespace {
RE::BSTriShape* FirstShape(RE::NiAVObject* object,const RE::NiTransform& parent,RE::NiTransform& placed,unsigned depth) {
    if(!object||depth>64)return nullptr;
    const RE::NiTransform here=depth==0?RE::NiTransform{}:parent*object->local;
    if(auto* node=object->AsNode()) {
        for(auto& child:node->GetChildren())if(auto* found=FirstShape(child.get(),here,placed,depth+1))return found;
        return nullptr;
    }
    auto* geometry=object->AsGeometry();if(!geometry)return nullptr;
    const auto type=geometry->GetType();
    if(!(type==RE::BSGeometry::Type::kTriShape||type==RE::BSGeometry::Type::kMeshLODTriShape))return nullptr;
    auto* shape=geometry->AsTriShape();if(!shape)return nullptr;
    const auto& data=geometry->GetGeometryRuntimeData();
    if(data.skinInstance||!data.rendererData||!data.rendererData->vertexBuffer||!data.rendererData->indexBuffer)return nullptr;
    if(!netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get()))return nullptr;
    placed=here;return shape;
}
ID3D11ShaderResourceView* DiffuseView(RE::BSLightingShaderProperty* lighting) {
    auto* material=lighting?static_cast<RE::BSLightingShaderMaterialBase*>(lighting->GetBaseMaterial()):nullptr;
    if(!material||!material->diffuseTexture)return nullptr;
    const auto* texture=material->diffuseTexture->rendererTexture;
    return texture?reinterpret_cast<ID3D11ShaderResourceView*>(texture->resourceView):nullptr;
}
}
MeshModels::MeshModels()=default;
MeshModels::~MeshModels() {Stop();}
void MeshModels::Stop() {
    if(worker_.joinable()) {worker_.request_stop();wake_.notify_all();worker_.join();}
}
void MeshModels::Reset(const std::vector<GrassType>& types) {
    if(!worker_.joinable())worker_=std::jthread([this](std::stop_token stop){Run(stop);});
    std::lock_guard guard(lock_);
    queue_.clear();slots_.clear();slots_.reserve(types.size());
    for(const auto& t:types) {auto slot=std::make_unique<Slot>();slot->path=t.model;slot->model.wavePeriod=t.wavePeriod>0?t.wavePeriod:200;slots_.push_back(std::move(slot));}
}
void MeshModels::Request(std::uint32_t type) {
    std::lock_guard guard(lock_);
    if(type>=slots_.size())return;
    auto& slot=*slots_[type];int expected=0;
    if(slot.path.empty()) {slot.state.store(3,std::memory_order_release);return;}
    if(slot.state.compare_exchange_strong(expected,1,std::memory_order_acq_rel)) {queue_.push_back(type);wake_.notify_one();}
}
void MeshModels::Run(std::stop_token stop) {
    const RE::BSModelDB::DBTraits::ArgsType args{};
    while(!stop.stop_requested()) {
        std::uint32_t type{};Slot* slot{};
        {
            std::unique_lock guard(lock_);
            wake_.wait(guard,stop,[this]{return !queue_.empty();});
            if(stop.stop_requested())return;
            type=queue_.front();queue_.pop_front();
            if(type>=slots_.size())continue;
            slot=slots_[type].get();
        }
        const auto started=std::chrono::steady_clock::now();
        RE::NiPointer<RE::NiNode> root;
        if(RE::BSModelDB::Demand(slot->path.c_str(),root,args)!=RE::BSResource::ErrorCode::kNone)root.reset();
        RE::NiTransform placed;RE::BSTriShape* shape=root?FirstShape(root.get(),RE::NiTransform{},placed,0):nullptr;
        if(!shape) {slot->loadMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();slot->state.store(3,std::memory_order_release);continue;}
        auto& data=shape->GetGeometryRuntimeData();
        std::uint64_t raw{};std::memcpy(&raw,&data.vertexDesc,sizeof(raw));
        const auto layout=DecodeVertexDesc(raw);
        const auto flags=static_cast<unsigned>((raw>>44)&0xFFF);
        auto offset=[&](unsigned attribute){return static_cast<unsigned>((raw>>(4*attribute+4))&0xF)*4;};
        auto& m=slot->model;
        m.vertices=reinterpret_cast<ID3D11Buffer*>(data.rendererData->vertexBuffer);m.indices=reinterpret_cast<ID3D11Buffer*>(data.rendererData->indexBuffer);
        m.stride=layout.stride;m.fullPrecision=layout.fullPrecision;
        m.uvOffset=offset(1);m.normal=(flags&(1u<<3))!=0;m.normalOffset=offset(3);m.color=(flags&(1u<<5))!=0;m.colorOffset=offset(5);
        m.indexCount=shape->GetTrishapeRuntimeData().triangleCount*3;
        if(const auto* alpha=data.alphaProperty.get())m.alpha=alpha->GetAlphaTesting()?static_cast<float>(alpha->alphaThreshold)/255.0f:0.0f;
        auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());
        m.twoSided=lighting&&lighting->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kTwoSided);
        m.color=m.color&&lighting&&lighting->flags.any(RE::BSShaderProperty::EShaderPropertyFlag::kVertexColors);
        const float s=placed.scale;
        for(int r=0;r<3;++r) {
            m.rows[r*4+0]=placed.rotate.entry[r][0]*s;m.rows[r*4+1]=placed.rotate.entry[r][1]*s;m.rows[r*4+2]=placed.rotate.entry[r][2]*s;
        }
        m.rows[3]=placed.translate.x;m.rows[7]=placed.translate.y;m.rows[11]=placed.translate.z;
        const auto& bound=shape->GetModelData().modelBound;
        m.height=std::max((bound.center.z+bound.radius)*s+placed.translate.z,1.0f);
        const float centre=std::sqrt(bound.center.x*bound.center.x+bound.center.y*bound.center.y+bound.center.z*bound.center.z);
        m.reach=std::max((centre+bound.radius)*s+std::sqrt(placed.translate.x*placed.translate.x+placed.translate.y*placed.translate.y),1.0f);
        const bool usable=layout.valid&&(flags&(1u<<1))!=0&&m.indexCount>0;
        slot->root=std::move(root);slot->lighting=lighting;
        slot->loadMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        slot->state.store(usable?2:3,std::memory_order_release);
    }
}
bool MeshModels::Fill(std::uint32_t type,MeshPlantModel& out) const {
    if(type>=slots_.size())return false;
    const auto& slot=*slots_[type];
    if(slot.state.load(std::memory_order_acquire)!=2)return false;
    out=slot.model;out.diffuse=DiffuseView(slot.lighting);
    return out.diffuse!=nullptr;
}
std::string MeshModels::Summary() const {
    std::lock_guard guard(lock_);
    unsigned queued=0,ready=0,failed=0;double longest=0;
    for(const auto& slot:slots_) {
        const int state=slot->state.load(std::memory_order_acquire);
        queued+=state==1;ready+=state==2;failed+=state==3;
        if(state>=2)longest=std::max(longest,slot->loadMs);
    }
    return fmt::format("{} of {} grass types' models ready, {} loading, {} failed (longest load {:.1f} ms)",ready,slots_.size(),queued,failed,longest);
}
void FrameStats::Tick() {
    const double now=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if(last_>=0) {const double ms=now-last_;++frames_;total_+=ms;worst_=std::max(worst_,ms);slow_+=ms>25?1u:0u;}
    last_=now;
}
std::string FrameStats::TakeSummary() {
    const auto line=frames_?fmt::format("{} frames, {:.2f} ms on average ({:.1f} fps), worst {:.1f} ms, {} over 25 ms",frames_,total_/frames_,1000*frames_/std::max(total_,1e-3),worst_,slow_):std::string("no frames");
    frames_=slow_=0;total_=worst_=0;return line;
}
}
