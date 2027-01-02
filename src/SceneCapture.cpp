// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include "SceneCapture.h"
#include "GrassGround.h"
#include "GrassRules.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
namespace NMN::Grass {
namespace {
float CellDistance(SceneTops::CellKey key,float x,float y) {
    const float x0=static_cast<float>(key.x)*SceneTops::kCell,y0=static_cast<float>(key.y)*SceneTops::kCell;
    const float dx=std::max({x0-x,0.0f,x-(x0+SceneTops::kCell)}),dy=std::max({y0-y,0.0f,y-(y0+SceneTops::kCell)});
    return std::sqrt(dx*dx+dy*dy);
}
struct Walk {
    float minX{},minY{},maxX{},maxY{};
    float originX{},originY{},baseZ{};
    std::vector<CaptureMesh>* out{};std::unordered_set<const void*>* seen{};SceneCaptureStats* stats{};unsigned* found{};
    const std::unordered_set<const void*>* cellRoots{};
    SeenTextures* textures{};
    std::unordered_map<RE::FormID,RE::BGSTextureSet*>* seasonSets{};
    bool seasonsSnow{};
    const RE::TESObjectREFR* askedOwner{};bool blacklisted{};
};
enum class Snow:std::uint8_t {None,Shapes,All};
RE::BGSTextureSet* AsTextureSetForm(RE::BSTextureSet* set) {
    static const std::uintptr_t vtable=[]()->std::uintptr_t {
        auto* handler=RE::TESDataHandler::GetSingleton();if(!handler)return 0;
        for(auto* form:handler->GetFormArray<RE::BGSTextureSet>())if(form)return *reinterpret_cast<const std::uintptr_t*>(static_cast<RE::BSTextureSet*>(form));
        return 0;
    }();
    if(!set||!vtable||*reinterpret_cast<const std::uintptr_t*>(set)!=vtable)return nullptr;
    return static_cast<RE::BGSTextureSet*>(set);
}
const char* DiffuseTexture(RE::BSLightingShaderProperty& lighting,Walk& w) {
    auto* material=static_cast<RE::BSLightingShaderMaterialBase*>(lighting.GetBaseMaterial());
    if(!material)return nullptr;
    if(SeasonsOnMeshes())if(auto* form=AsTextureSetForm(material->textureSet.get());form&&form->pad12C&&form->pad12C!=form->GetFormID()) {
        const auto [known,first]=w.seasonSets->try_emplace(form->pad12C);
        if(first)known->second=RE::TESForm::LookupByID<RE::BGSTextureSet>(form->pad12C);
        if(auto* season=known->second)
            if(const char* path=season->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);path&&*path)return path;
    }
    if(material->textureSet)if(const char* path=material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);path&&*path)return path;
    if(material->diffuseTexture)if(const char* name=material->diffuseTexture->name.c_str();name&&*name)return name;
    return nullptr;
}
std::string ModelOf(RE::TESObjectREFR* owner) {
    auto* base=owner?owner->GetBaseObject():nullptr;
    if(const auto* model=base?base->As<RE::TESModel>():nullptr)if(const char* path=model->GetModel();path&&*path)return path;
    return {};
}
FormName FormNameOf(const RE::TESForm* form) {
    const auto* file=form?form->GetFile(0):nullptr;
    if(!file)return {};
    return {file->GetFilename(),form->GetLocalFormID()};
}
bool Blacklisted(RE::TESObjectREFR* owner,Walk& w) {
    if(owner==w.askedOwner)return w.blacklisted;
    w.askedOwner=owner;
    const auto* base=owner->GetBaseObject();
    w.blacklisted=MeshBlacklisted(NormalizeModelPath(ModelOf(owner)),FormNameOf(owner),FormNameOf(base));
    return w.blacklisted;
}
bool CutoutOf(CaptureMesh& mesh,RE::BSLightingShaderProperty& lighting,const RE::NiAlphaProperty& alpha,const VertexLayout& layout,bool vertexAlpha) {
    if(layout.uvOffset==~0u)return false;
    auto* material=static_cast<RE::BSLightingShaderMaterialBase*>(lighting.GetBaseMaterial());
    if(!material||!material->diffuseTexture)return false;
    const auto* texture=material->diffuseTexture->rendererTexture;
    if(!texture||!texture->resourceView)return false;
    const float opacity=material->materialAlpha;
    if(!std::isfinite(opacity)||opacity<1.0f/255)return false;
    mesh.texture=reinterpret_cast<ID3D11ShaderResourceView*>(texture->resourceView);
    mesh.uvOffset=layout.uvOffset;mesh.colorOffset=vertexAlpha?layout.colorOffset:~0u;
    mesh.threshold=std::min(static_cast<float>(alpha.alphaThreshold)/255.0f/opacity,1.0f);
    mesh.cutout=true;return true;
}
bool Reaches(const RE::NiBound& bound,const Walk& w) {
    if(!std::isfinite(bound.radius)||bound.radius<=0||!std::isfinite(bound.center.x)||!std::isfinite(bound.center.y))return true;
    const float dx=bound.center.x-std::clamp(bound.center.x,w.minX,w.maxX),dy=bound.center.y-std::clamp(bound.center.y,w.minY,w.maxY);
    return dx*dx+dy*dy<=bound.radius*bound.radius;
}
bool BuffersOf(RE::BSGeometry& geometry,Walk& w,CaptureMesh& mesh,VertexLayout& layout) {
    auto& data=geometry.GetGeometryRuntimeData();
    auto* renderer=data.rendererData;
    if(!renderer||!renderer->vertexBuffer||!renderer->indexBuffer) {++w.stats->noBuffers;return false;}
    auto desc=data.vertexDesc;
    if(!desc.HasFlag(RE::BSGraphics::Vertex::VF_VERTEX)||desc.HasFlag(RE::BSGraphics::Vertex::VF_SKINNED)) {++w.stats->skinned;return false;}
    auto* shape=geometry.AsTriShape();if(!shape) {++w.stats->otherShapes;return false;}
    const unsigned triangles=shape->GetTrishapeRuntimeData().triangleCount;
    std::uint64_t raw{};std::memcpy(&raw,&desc,sizeof(raw));
    layout=DecodeVertexDesc(raw);
    if(!layout.valid) {
        if(!w.stats->badLayouts++)w.stats->badLayoutExample=std::format("{:016X} (size field {} bytes, flags give {})",raw,layout.stride,layout.expected);
        return false;
    }
    if(!triangles) {++w.stats->noBuffers;return false;}
    mesh.vertices=reinterpret_cast<ID3D11Buffer*>(renderer->vertexBuffer);mesh.indices=reinterpret_cast<ID3D11Buffer*>(renderer->indexBuffer);
    mesh.stride=layout.stride;mesh.positionOffset=0;mesh.indexCount=triangles*3;mesh.halfPositions=!layout.fullPrecision;
    return true;
}
void PlaceOf(const RE::BSGeometry& geometry,const Walk& w,CaptureMesh& mesh) {
    const auto& t=geometry.world;const float s=t.scale;
    const float origin[3]{w.originX,w.originY,w.baseZ};const float translate[3]{t.translate.x,t.translate.y,t.translate.z};
    for(int r=0;r<3;++r) {
        mesh.rows[r*4+0]=t.rotate.entry[r][0]*s;mesh.rows[r*4+1]=t.rotate.entry[r][1]*s;mesh.rows[r*4+2]=t.rotate.entry[r][2]*s;
        mesh.rows[r*4+3]=translate[r]-origin[r];
    }
}
void AddMesh(RE::BSGeometry& geometry,RE::TESObjectREFR* owner,Walk& w,Snow snow) {
    using Type=RE::BSGeometry::Type;
    const auto type=geometry.GetType();
    const bool multipass=type==Type::kMultiIndexTriShape;
    if(!(type==Type::kTriShape||type==Type::kMeshLODTriShape||multipass)) {++w.stats->otherShapes;return;}
    auto& data=geometry.GetGeometryRuntimeData();
    if(data.skinInstance) {++w.stats->skinned;return;}
    const auto* alpha=data.alphaProperty.get();
    const bool tested=alpha&&alpha->GetAlphaTesting();
    if(alpha&&alpha->GetAlphaBlending()&&!tested) {++w.stats->cards;return;}
    if(tested&&!w.textures) {++w.stats->cards;return;}
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());
    if(!lighting) {++w.stats->unlit;return;}
    using Flag=RE::BSShaderProperty::EShaderPropertyFlag;
    if(lighting->flags.any(Flag::kDecal,Flag::kDynamicDecal)) {++w.stats->decals;return;}
    if(lighting->flags.any(Flag::kMultiTextureLandscape,Flag::kLODLandscape,Flag::kLODObjects)) {++w.stats->unowned;return;}
    bool plant=false;
    if(owner)if(const auto* base=owner->GetBaseObject();base&&(base->Is(RE::FormType::Tree)||base->Is(RE::FormType::Flora)))plant=true;
    if(tested&&plant) {++w.stats->cards;return;}
    std::uint8_t rule=0;bool under=false;
    if(w.textures)if(const char* path=DiffuseTexture(*lighting,w)) {
        const bool shows=multipass||lighting->flags.any(Flag::kProjectedUV,Flag::kSnow,Flag::kMultiIndexSnow);
        under=SeasonsOnMeshes()&&(snow==Snow::All||(snow==Snow::Shapes&&shows));
        const auto [texture,added]=w.textures->Take(path,under);
        if(added) {texture->rule=MeshRuleOf(path,under);texture->model=ModelOf(owner);texture->cutout=tested;}
        rule=texture->rule;
    }
    if(rule&&MeshBlacklistSet()&&Blacklisted(owner,w)) {rule=0;++w.stats->blacklisted;}
    if(tested&&!rule) {++w.stats->cards;return;}
    CaptureMesh mesh;VertexLayout layout;
    if(!BuffersOf(geometry,w,mesh,layout))return;
    mesh.plant=plant;mesh.rule=rule;
    if(tested) {
        if(!CutoutOf(mesh,*lighting,*alpha,layout,lighting->flags.any(Flag::kVertexAlpha))) {++w.stats->cutoutsWaiting;return;}
        ++w.stats->cutouts;
    }
    if(mesh.halfPositions)++w.stats->halfMeshes;
    if(mesh.plant)++w.stats->plants;
    if(multipass)++w.stats->multipass;
    if(under)++w.stats->seasonsSnow;
    if(mesh.rule)++w.stats->ruled;
    PlaceOf(geometry,w,mesh);
    w.out->push_back(std::move(mesh));++*w.found;
}
bool Hidden(const RE::NiAVObject& object) {return object.GetFlags().any(RE::NiAVObject::Flag::kHidden);}
RE::BSGeometry* LandShape(RE::NiAVObject* object) {
    auto* geometry=object&&!Hidden(*object)?object->AsGeometry():nullptr;
    if(!geometry||geometry->GetType()!=RE::BSGeometry::Type::kTriShape)return nullptr;
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(geometry->GetGeometryRuntimeData().shaderProperty.get());
    const auto* material=lighting?lighting->GetBaseMaterial():nullptr;if(!material)return nullptr;
    const auto feature=material->GetFeature();
    return feature==RE::BSShaderMaterial::Feature::kMultiTexLand||feature==RE::BSShaderMaterial::Feature::kMultiTexLandLODBlend?geometry:nullptr;
}
std::vector<RE::BSGeometry*> RedrawnLand(RE::TESObjectCELL& cell,bool* bare=nullptr) {
    if(bare)*bare=false;
    std::vector<RE::BSGeometry*> shapes;
    const auto& data=cell.GetRuntimeData();
    auto* root=data.loadedData?data.loadedData->cell3D.get():nullptr;
    const auto* land=data.cellLand?data.cellLand->loadedData:nullptr;
    if(!root||!land)return shapes;
    unsigned hidden=0;
    for(auto* quad:land->mesh) {
        if(!quad)continue;
        const bool whole=Hidden(*quad);
        for(auto& child:quad->GetChildren())if(child&&child->AsGeometry()) {if(!whole&&!Hidden(*child))return shapes;++hidden;}
    }
    if(!hidden)return shapes;
    constexpr unsigned kFew=8;
    for(auto& child:root->GetChildren()) {
        if(!child||Hidden(*child)||child->GetUserData())continue;
        if(auto* shape=LandShape(child.get())) {shapes.push_back(shape);continue;}
        auto* node=child->AsNode();if(!node||node->GetChildren().size()>kFew)continue;
        for(auto& inner:node->GetChildren())if(auto* shape=LandShape(inner.get()))shapes.push_back(shape);
    }
    if(bare)*bare=shapes.empty();
    return shapes;
}
std::uint64_t SignatureOf(const std::vector<RE::BSGeometry*>& shapes) {
    if(shapes.empty())return 0;
    std::uint64_t hash=0xCBF29CE484222325ull;
    auto mix=[&](std::uint64_t value) {hash=(hash^value)*0x100000001B3ull;hash^=hash>>29;};
    for(auto* shape:shapes) {
        const auto* renderer=shape->GetGeometryRuntimeData().rendererData;
        mix(reinterpret_cast<std::uint64_t>(shape));mix(renderer?reinterpret_cast<std::uint64_t>(renderer->vertexBuffer):0);
        if(auto* triangles=shape->AsTriShape())mix(triangles->GetTrishapeRuntimeData().triangleCount);
    }
    return hash?hash:1;
}
void AddLand(RE::BSGeometry& geometry,Walk& w) {
    CaptureMesh mesh;VertexLayout layout;
    if(!BuffersOf(geometry,w,mesh,layout))return;
    mesh.land=true;mesh.rule=SceneTops::kLandRule;PlaceOf(geometry,w,mesh);
    w.out->push_back(std::move(mesh));++w.stats->land;
}
LandRecord RecordOf(RE::TESObjectCELL& cell) {
    LandRecord record;const auto* land=cell.GetRuntimeData().cellLand;const auto* loaded=land?land->loadedData:nullptr;
    if(!loaded)return record;
    std::memcpy(&record.base,&loaded->unk49C0,sizeof(record.base));
    if(!std::isfinite(record.base)) {record.base=0;return record;}
    record.heights.assign(&loaded->heights[0][0],&loaded->heights[0][0]+4*289);
    return record;
}
bool SnowShaded(RE::NiAVObject* object) {
    static const RE::BSFixedString key{"SOS_SNOW_SHADER"};
    auto* extra=object->GetExtraData(key);if(!extra)return false;
    if(auto* flag=netimmerse_cast<RE::NiBooleanExtraData*>(extra))return flag->data;
    return true;
}
bool SeasonsWouldSnow(const RE::TESObjectSTAT& stat) {
    static std::unordered_map<RE::FormID,bool> known;
    if(const auto it=known.find(stat.GetFormID());it!=known.end())return it->second;
    bool snows=!stat.IsSnowObject()&&!stat.IsSkyObject()&&!stat.HasTreeLOD();
    if(snows)if(const auto* material=stat.data.materialObj;material&&!SeasonsSnowMaterial(material)) {
        const char* id=material->GetFormEditorID();
        const auto lower=LowerText(id?id:"");
        snows=lower.find("snow")==std::string::npos&&lower.find("ice")==std::string::npos;
    }
    if(snows) {
        const auto model=LowerText(stat.GetModel()?stat.GetModel():"");
        static constexpr std::array<std::string_view,7> kSkipped{"effects\\","sky\\","lod\\","wetrocks","dyndolod","marker","brazier"};
        snows=!model.empty()&&std::none_of(kSkipped.begin(),kSkipped.end(),[&](std::string_view part){return model.find(part)!=std::string::npos;});
    }
    known.emplace(stat.GetFormID(),snows);
    return snows;
}
Snow SnowOf(RE::TESObjectREFR* owner,const Walk& w) {
    if(!w.textures||!SeasonsOnMeshes())return Snow::None;
    const auto* base=owner->GetBaseObject();
    const auto* stat=base&&base->Is(RE::FormType::Static)?base->As<RE::TESObjectSTAT>():nullptr;
    if(!stat)return Snow::None;
    if(SeasonsSnowMaterial(stat->data.materialObj))return Snow::All;
    return w.seasonsSnow&&SeasonsWouldSnow(*stat)?Snow::Shapes:Snow::None;
}
void WalkNode(RE::NiAVObject* object,RE::TESObjectREFR* owner,Walk& w,unsigned depth,Snow snow=Snow::None) {
    if(!object||depth>64)return;
    if(depth>0&&w.cellRoots&&w.cellRoots->contains(object))return;
    ++w.stats->visited;
    if(object->GetFlags().any(RE::NiAVObject::Flag::kHidden)) {++w.stats->hidden;return;}
    auto* user=object->GetUserData();if(user) {owner=user;snow=SnowOf(user,w);}
    if(owner&&owner->As<RE::Actor>()) {++w.stats->actors;return;}
    if((user||(depth==0&&owner))&&!Reaches(object->worldBound,w)) {++w.stats->pruned;return;}
    if(owner&&snow!=Snow::All&&w.textures&&SeasonsOnMeshes()&&SnowShaded(object))snow=Snow::All;
    if(auto* node=object->AsNode()) {
        for(auto& child:node->GetChildren())if(child)WalkNode(child.get(),owner,w,depth+1,snow);
        return;
    }
    auto* geometry=object->AsGeometry();if(!geometry)return;
    if(!w.seen->insert(geometry).second)return;
    if(!owner) {++w.stats->unowned;return;}
    AddMesh(*geometry,owner,w,snow);
}
}
std::vector<SceneTops::CellKey> SceneCapture::RedrawnCells() const {
    std::vector<SceneTops::CellKey> out;for(const auto& [key,state]:cells_)if(state.watched)out.push_back(key);
    return out;
}
unsigned SceneCapture::BareCells() const {
    return static_cast<unsigned>(std::count_if(cells_.begin(),cells_.end(),[](const auto& entry){return entry.second.bare;}));
}
unsigned SceneCapture::TexturesRuled() const {
    return static_cast<unsigned>(std::count_if(textures_.All().begin(),textures_.All().end(),[](const auto& entry){return entry.second.rule!=0;}));
}
static_assert(SceneCapture::kSharedSlices==25&&SceneCapture::kSharedGrid==5,"SharedTiles and GrassView.h v3 hold a 5 x 5 grid and 25 slices");
SharedTiles SceneCapture::Shared() const {
    SharedTiles out;out.grid.fill(-1);
    if(!gpu_.SharedView())return out;
    out.view=gpu_.SharedView();out.centerX=playerCellX_;out.centerY=playerCellY_;out.slices=kSharedSlices;
    for(int i=0;i<static_cast<int>(kSharedSlices);++i) {
        const SceneTops::CellKey key{playerCellX_+i%kSharedGrid-kSharedHalf,playerCellY_+i/kSharedGrid-kSharedHalf};
        if(const auto held=sliceOf_.find(key);held!=sliceOf_.end()&&slices_[static_cast<std::size_t>(held->second)].filled)out.grid[static_cast<std::size_t>(i)]=held->second;
        const auto& s=slices_[static_cast<std::size_t>(i)];
        out.cellX[static_cast<std::size_t>(i)]=s.cellX;out.cellY[static_cast<std::size_t>(i)]=s.cellY;out.generation[static_cast<std::size_t>(i)]=s.generation;
    }
    return out;
}
unsigned SceneCapture::SharedFilled() const {
    return static_cast<unsigned>(std::count_if(slices_.begin(),slices_.end(),[](const Slice& s){return s.used&&s.filled;}));
}
std::vector<std::pair<std::string,SeenTexture>> SceneCapture::TakeUnlisted() {
    std::vector<std::pair<std::string,SeenTexture>> out;
    for(auto& [path,texture]:textures_.All())if(!texture.listed) {texture.listed=true;out.emplace_back(path,texture);}
    return out;
}
void SceneCapture::Update(ID3D11Device* device,ID3D11DeviceContext* context,float time,float centerX,float centerY,float centerZ,std::uint64_t worldspace,SceneTops& tops,std::string& error) {
    if(failed_||!device||!context)return;
    if(device!=device_) {
        gpu_=HeightCapture{};
        if(!gpu_.Create(device,error)) {failed_=true;return;}
        device_=device;cells_.clear();sliceOf_.clear();slices_={};shareFailed_=false;
    }
    playerCellX_=static_cast<int>(std::floor(centerX/SceneTops::kCell));playerCellY_=static_cast<int>(std::floor(centerY/SceneTops::kCell));
    ++frames_;
    std::vector<SceneTops::CellKey> arrivedKeys;
    {
        const auto started=std::chrono::steady_clock::now();
        std::vector<CaptureResult> arrived;gpu_.Collect(context,arrived);
        for(auto& result:arrived) {
            const SceneTops::CellKey key{result.cellX,result.cellY};
            ++stats_.readbacks;arrivedKeys.push_back(key);
            const auto it=cells_.find(key);
            if(it!=cells_.end()&&!it->second.tiled) {
                it->second.tiled=true;
                const float waited=std::max(time-it->second.seen,0.0f),now=CellDistance(key,centerX,centerY);
                ++first_.cells;first_.seconds+=waited;first_.longest=std::max(first_.longest,waited);
                if(first_.attachedNearest<0||it->second.seenDistance<first_.attachedNearest) {first_.attachedNearest=it->second.seenDistance;first_.readNearest=now;}
            }
            gpu_.Recycle(it!=cells_.end()?tops.SetTile(key,std::move(result.tops),std::move(result.rules),time,it->second.drawnSettled):std::move(result.tops));
        }
        stats_.collectMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        stats_.worstCollectMs=std::max(stats_.worstCollectMs,stats_.collectMs);
        if(stats_.collectMs>2)++stats_.slowReadbacks;
        stats_.worstMapMs=gpu_.WorstMapMs();stats_.worstReadMs=gpu_.WorstReadMs();stats_.worstConvertMs=gpu_.WorstConvertMs();
        stats_.failedReads=gpu_.FailedMaps();stats_.lastReadError=gpu_.LastFailure();
    }
    std::vector<std::pair<SceneTops::CellKey,RE::TESObjectCELL*>> loaded;
    if(auto* tes=RE::TES::GetSingleton();tes&&tes->gridCells) {
        auto* grid=tes->gridCells;
        for(unsigned x=0;x<grid->length;++x)for(unsigned y=0;y<grid->length;++y) {
            auto* cell=grid->GetCell(x,y);if(!cell||cell->IsInteriorCell()||!cell->IsAttached())continue;
            const auto& data=cell->GetRuntimeData();const auto* coordinates=cell->GetCoordinates();
            if(!coordinates||!data.worldSpace||data.worldSpace->GetFormID()!=worldspace)continue;
            loaded.push_back({{coordinates->cellX,coordinates->cellY},cell});
        }
    }
    std::vector<SceneTops::CellKey> keys;keys.reserve(loaded.size());for(const auto& [key,cell]:loaded)keys.push_back(key);
    for(auto it=cells_.begin();it!=cells_.end();)if(std::find(keys.begin(),keys.end(),it->first)==keys.end())it=cells_.erase(it);else ++it;
    for(const auto& key:keys)if(const auto [it,added]=cells_.try_emplace(key,CellState{time+kFirstSeconds});added) {it->second.seen=time;it->second.seenDistance=CellDistance(key,centerX,centerY);}
    tops.Retain(keys);
    for(auto& [key,cell]:loaded) {
        auto& state=cells_[key];if(state.record.Empty()&&state.planted.empty())state.record=RecordOf(*cell);
        if(std::find(arrivedKeys.begin(),arrivedKeys.end(),key)==arrivedKeys.end())continue;
        std::vector<bool> covered;auto now=tops.LandSamples(key,&covered);
        if(now.empty()&&state.planted.empty())continue;
        auto own=RecordOf(*cell);GroundBlocks blocks;
        if(now.empty()) {
            blocks=CompareGround(key.x,key.y,state.planted,own.Samples(),kLandFromRecord);
            state.planted.clear();state.record=std::move(own);
        } else if(state.planted.empty()) {
            blocks=CompareGround(key.x,key.y,state.record.Samples(),now,kLandFromRecord,&covered);
            blocks.changed|=CompareGround(key.x,key.y,own.Samples(),now,kLandFromRecord,&covered).changed;
            state.planted=std::move(now);
        } else {
            blocks=CompareGround(key.x,key.y,state.planted,now,kLandFromLand,&covered);
            TakeGround(blocks,now,state.planted);
        }
        if(blocks.changed.any())changed_.push_back(blocks);
    }
    for(std::size_t i=0;i<std::min<std::size_t>(2,loaded.size());++i) {
        const auto& [key,cell]=loaded[watch_++%loaded.size()];auto& state=cells_[key];
        const auto signature=followLand_?SignatureOf(RedrawnLand(*cell,&state.bare)):0;
        if(signature==state.watched)continue;
        state.watched=signature;
        if(signature==state.redrawn) {state.redrawnSince=state.redrawnDue=-1;continue;}
        if(state.redrawnSince<0)state.redrawnSince=time;
        state.redrawnDue=std::min(time+kLandRests,state.redrawnSince+kLandLongest);
    }
    if(share_&&!gpu_.SharedTexture()&&!shareFailed_) {
        if(gpu_.CreateShared(device,kSharedSlices,shareError_)) {for(auto& [key,state]:cells_)if(state.settled)state.due=std::min(state.due,time);}
        else shareFailed_=true;
    }
    if(!share_&&gpu_.SharedTexture()) {gpu_.ReleaseShared();sliceOf_.clear();slices_={};}
    for(auto it=sliceOf_.begin();it!=sliceOf_.end();) {
        const bool inGrid=std::abs(it->first.x-playerCellX_)<=kSharedHalf&&std::abs(it->first.y-playerCellY_)<=kSharedHalf;
        if(inGrid&&cells_.contains(it->first)) {++it;continue;}
        slices_[static_cast<std::size_t>(it->second)].used=slices_[static_cast<std::size_t>(it->second)].filled=false;it=sliceOf_.erase(it);
    }
    if(!gpu_.Busy()&&gpu_.CanBegin()) {
        const SceneTops::CellKey* pick=nullptr;float best=0;
        for(const auto& [key,cell]:loaded) {
            const auto& state=cells_[key];if(state.due>time&&!(state.redrawnDue>=0&&state.redrawnDue<=time))continue;
            const float dx=(static_cast<float>(key.x)+0.5f)*SceneTops::kCell-centerX,dy=(static_cast<float>(key.y)+0.5f)*SceneTops::kCell-centerY;
            const float d=dx*dx+dy*dy;
            if(!pick||d<best) {pick=&key;best=d;}
        }
        if(pick) {
            const auto key=*pick;
            const auto started=std::chrono::steady_clock::now();
            std::vector<CaptureMesh> meshes;meshes.reserve(cells_[key].lastMeshes);
            auto& seen=seen_;auto& cellRoots=cellRoots_;seen.clear();cellRoots.clear();
            std::unordered_map<RE::FormID,RE::BGSTextureSet*> seasonSets;
            for(const auto& [cellKey,cell]:loaded)if(const auto* data=cell->GetRuntimeData().loadedData;data&&data->cell3D)cellRoots.insert(data->cell3D.get());
            const float x0=static_cast<float>(key.x)*SceneTops::kCell,y0=static_cast<float>(key.y)*SceneTops::kCell,margin=2*SceneTops::kTexel;
            SceneCaptureStats walkStats=stats_;
            walkStats.fromObjectRoot=walkStats.fromCells=walkStats.cards=walkStats.unlit=walkStats.skinned=walkStats.otherShapes=walkStats.noBuffers=walkStats.decals=walkStats.unowned=walkStats.actors=walkStats.hidden=0;
            walkStats.visited=walkStats.pruned=walkStats.halfMeshes=walkStats.badLayouts=walkStats.ruled=walkStats.plants=walkStats.multipass=walkStats.seasonsSnow=walkStats.cutouts=walkStats.cutoutsWaiting=walkStats.blacklisted=walkStats.land=0;
            Walk w{x0-margin,y0-margin,x0+SceneTops::kCell+margin,y0+SceneTops::kCell+margin,x0,y0,centerZ,&meshes,&seen,&walkStats,&walkStats.fromObjectRoot,&cellRoots};
            if(MeshTexturesWanted()) {w.textures=&textures_;w.seasonSets=&seasonSets;w.seasonsSnow=SeasonsSnowsHere();}
            auto* objRoot=[]()->RE::NiNode* {auto* tes=RE::TES::GetSingleton();return tes?tes->objRoot:nullptr;}();
            if(objRoot)WalkNode(objRoot,nullptr,w,0);
            auto nearby=[&](SceneTops::CellKey other) {return std::abs(other.x-key.x)<=1&&std::abs(other.y-key.y)<=1;};
            w.found=&walkStats.fromCells;
            for(const auto& [cellKey,cell]:loaded)
                if(const auto* data=cell->GetRuntimeData().loadedData;nearby(cellKey)&&data&&data->cell3D)WalkNode(data->cell3D.get(),nullptr,w,0);
            stats_=walkStats;
            stats_.walkMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
            stats_.worstWalkMs=std::max(stats_.worstWalkMs,stats_.walkMs);
            stats_.lastMeshes=static_cast<unsigned>(meshes.size());stats_.lastX=key.x;stats_.lastY=key.y;stats_.lastFrames=0;++stats_.captures;
            auto& state=cells_[key];
            const auto found=static_cast<unsigned>(meshes.size());
            state.settled=state.settled||(state.captures>0&&found==state.lastMeshes);
            state.lastMeshes=found;
            {
                const auto own=std::find_if(loaded.begin(),loaded.end(),[&](const auto& entry){return entry.first==key;});
                const auto shapes=followLand_&&own!=loaded.end()?RedrawnLand(*own->second):std::vector<RE::BSGeometry*>{};
                w.stats=&stats_;for(auto* shape:shapes)AddLand(*shape,w);
                state.redrawn=state.watched=SignatureOf(shapes);state.redrawnSince=state.redrawnDue=-1;
            }
            int slice=-1;
            if(gpu_.SharedTexture()&&state.settled&&std::abs(key.x-playerCellX_)<=kSharedHalf&&std::abs(key.y-playerCellY_)<=kSharedHalf) {
                if(const auto held=sliceOf_.find(key);held!=sliceOf_.end())slice=held->second;
                else for(std::size_t i=0;i<slices_.size();++i)if(!slices_[i].used) {
                    slices_[i].used=true;slices_[i].filled=false;slices_[i].cellX=key.x;slices_[i].cellY=key.y;
                    slice=static_cast<int>(i);sliceOf_[key]=slice;break;
                }
            }
            sharing_=key;
            gpu_.Begin(key.x,key.y,centerZ,std::move(meshes),slice);
            state.drawnSettled=state.settled;
            state.due=time+(state.captures<3?kAgainSeconds[state.captures]:kLaterSeconds);++state.captures;
        }
    }
    if(gpu_.Busy()) {
        const auto started=std::chrono::steady_clock::now();
        stats_.meshesDrawn+=gpu_.Step(context);++stats_.lastFrames;
        if(const int written=gpu_.TakeSharedSlice();written>=0) {
            if(const auto held=sliceOf_.find(sharing_);held!=sliceOf_.end()&&held->second==written) {
                auto& s=slices_[static_cast<std::size_t>(written)];++s.generation;s.filled=true;++sharedCopies_;
            }
        }
        stats_.stepMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
        stats_.worstStepMs=std::max(stats_.worstStepMs,stats_.stepMs);
    }
}
}
