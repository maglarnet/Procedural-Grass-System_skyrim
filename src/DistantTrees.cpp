// SPDX-License-Identifier: GPL-3.0-only
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <SKSE/Logger.h>
#include <Windows.h>
#include "DistantTrees.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <array>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <unordered_map>
namespace NMN::Grass {
namespace {
std::string Lower(std::string text) {std::transform(text.begin(),text.end(),text.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});return text;}
std::string Field(const std::string& text) {
    std::string out="\"";for(char c:text)out+=c=='"'?std::string("\"\""):std::string(1,c);return out+"\"";
}
std::string Top(const std::map<std::string,unsigned>& counts,std::size_t shown=6) {
    std::vector<std::pair<unsigned,std::string>> order;for(const auto& [name,count]:counts)order.emplace_back(count,name);
    std::sort(order.begin(),order.end(),[](const auto& a,const auto& b){return a.first!=b.first?a.first>b.first:a.second<b.second;});
    std::string out;
    for(std::size_t i=0;i<order.size()&&i<shown;++i)out+=fmt::format("{}{} {}",out.empty()?"":", ",order[i].second,order[i].first);
    if(order.size()>shown)out+=fmt::format(" and {} more",order.size()-shown);
    return out.empty()?std::string("none"):out;
}
std::vector<std::string> SplitCsv(const std::string& line) {
    std::vector<std::string> out;std::string field;bool quoted=false;
    for(std::size_t i=0;i<line.size();++i) {
        const char c=line[i];
        if(quoted) {
            if(c!='"')field+=c;
            else if(i+1<line.size()&&line[i+1]=='"') {field+='"';++i;}
            else quoted=false;
        }
        else if(c=='"')quoted=true;
        else if(c==',') {out.push_back(std::move(field));field.clear();}
        else if(c!='\r'&&c!='\n')field+=c;
    }
    out.push_back(std::move(field));
    return out;
}
float Quantile(std::vector<float>& values,float q) {
    if(values.empty())return 0;
    const auto at=static_cast<std::size_t>(std::clamp(q,0.0f,1.0f)*static_cast<float>(values.size()-1));
    std::nth_element(values.begin(),values.begin()+static_cast<std::ptrdiff_t>(at),values.end());return values[at];
}
}
void TreeSurvey::Start(FarSourceRequest request) {
    Stop();
    {std::lock_guard guard(lock_);result_.reset();busy_=true;}
    worker_=std::jthread([this,request=std::move(request)](std::stop_token stop) {
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        TreeSurveyResult result;result.worldspace=request.worldspace;
        result.ok=ReadFarTrees(request,stop,result.trees,result.stats,result.error);
        if(stop.stop_requested())return;
        std::lock_guard guard(lock_);result_=std::move(result);busy_=false;
    });
}
std::optional<TreeSurveyResult> TreeSurvey::Take() {
    std::lock_guard guard(lock_);
    auto out=std::move(result_);result_.reset();return out;
}
bool TreeSurvey::Busy() const {std::lock_guard guard(lock_);return busy_;}
void TreeSurvey::Stop() {
    if(worker_.joinable()) {worker_.request_stop();worker_.join();}
    std::lock_guard guard(lock_);busy_=false;
}
GameTrees ReadGameTrees() {
    GameTrees game;
    if(auto* setting=RE::GetINISetting("uGridsToLoad:General"))game.gridsToLoad=static_cast<int>(setting->GetUnsignedInteger());
    if(auto* setting=RE::GetINISetting("fTreeLoadDistance:TerrainManager"))game.treeLoadDistance=setting->GetFloat();
    if(auto* manager=RE::BSTreeManager::GetSingleton()) {game.treeManager=true;game.loadedTrees=manager->loadedTrees.size();game.midLodSwitch=manager->midLODSwitchDist;}
    // VR Address Library has no entries for the billboard tree LOD's types and atlas; they are only reported.
    if(!REL::Module::IsVR()) {
        game.billboardTypes=RE::BGSDistantTreeBlock::GetTreeTypes().size();
        game.billboardAtlas=RE::BGSDistantTreeBlock::GetAtlasTexture()!=nullptr;
    }
    return game;
}
std::vector<TreeModelUse> LogTreeSurvey(const TreeSurveyResult& result,std::span<const FarPluginFile> loadOrder,Vec3 player,const GameTrees& game,const std::filesystem::path& table,
    std::vector<std::string>* typeModels,std::vector<std::uint32_t>* typeForms) {
    const auto& s=result.stats;const auto& trees=result.trees;
    if(!result.ok) {SKSE::log::warn("NMN trees (phase 0): worldspace {:08X}'s trees could not be read: {}",result.worldspace,result.error);return {};}
    auto plugin=[&](std::uint64_t key)->std::string {const auto file=static_cast<std::size_t>(key>>32);return file<loadOrder.size()?loadOrder[file].name:std::string("(unknown)");};
    struct Resolved {std::string plugin,model;std::uint32_t formId{};bool found{},tree{};};
    std::vector<Resolved> resolved(trees.types.size());
    unsigned notFound=0,notTree=0,otherModel=0,lodTypes=0,lodRefs=0;
    auto* handler=RE::TESDataHandler::GetSingleton();
    for(std::size_t i=0;i<trees.types.size();++i) {
        const auto& type=trees.types[i];auto& r=resolved[i];
        r.plugin=plugin(type.key);
        if(auto* form=handler&&r.plugin!="(unknown)"?handler->LookupForm(static_cast<RE::FormID>(type.key&0x00FFFFFF),r.plugin):nullptr) {
            r.found=true;r.formId=form->GetFormID();
            if(auto* tree=form->As<RE::TESObjectTREE>()) {r.tree=true;if(const char* model=tree->GetModel();model&&*model)r.model=model;}
        }
        if(!r.found)++notFound;else if(!r.tree)++notTree;else if(Lower(r.model)!=Lower(type.model))++otherModel;
        if(r.model.empty())r.model=type.model;
        if(type.distantLod) {++lodTypes;lodRefs+=type.refs;}
    }
    const float loaded=game.gridsToLoad>0?(static_cast<float>(game.gridsToLoad/2)+0.5f)*4096.0f:10240.0f;
    const float edges[]{loaded,16384,32768,65536};unsigned bands[5]{};
    std::unordered_map<std::int64_t,unsigned> cells;std::vector<float> heights;heights.reserve(trees.refs.size());
    unsigned tall=0,low=0;std::map<std::string,unsigned> placedBy,typesFrom;
    for(const auto& ref:trees.refs) {
        const float dx=ref.position[0]-player.x,dy=ref.position[1]-player.y,d=std::sqrt(dx*dx+dy*dy);
        unsigned band=0;while(band<4&&d>=edges[band])++band;
        ++bands[band];
        const auto cx=static_cast<std::int64_t>(std::floor(ref.position[0]/4096.0f)),cy=static_cast<std::int64_t>(std::floor(ref.position[1]/4096.0f));
        ++cells[(cx<<32)^(cy&0xFFFFFFFF)];
        const float top=static_cast<float>(trees.types[ref.type].bounds[5])*ref.scale;heights.push_back(top);
        tall+=top>=512?1u:0u;low+=top<128?1u:0u;
        ++placedBy[plugin(ref.key)];
    }
    for(std::size_t i=0;i<trees.types.size();++i)++typesFrom[resolved[i].plugin];
    std::vector<unsigned> perCell;for(const auto& [cell,count]:cells)perCell.push_back(count);std::sort(perCell.begin(),perCell.end());
    std::set<std::string> models;for(const auto& r:resolved)models.insert(Lower(r.model));
    SKSE::log::info("NMN trees (phase 0): worldspace {:08X}: {} placed trees of {} types ({} tree forms in the load order; {} types with the distant LOD flag place {}), read from {} plugins in {:.0f} ms ({} skipped{}); {} persistent, {} with an enable parent; left out: {} deleted, {} initially disabled, {} turned into something else; {} moved or changed by a later plugin; statics in trees folders: {} forms, {} placed; {} distinct models; {} bad records",
        result.worldspace,s.refs,s.types,s.treeForms,lodTypes,lodRefs,s.files,s.milliseconds,s.skippedFiles,s.firstSkipped.empty()?std::string{}:": "+s.firstSkipped,s.persistent,s.parented,s.deleted,s.disabled,s.changedBase,s.overridden,s.staticForms,s.staticRefs,models.size(),s.badRecords);
    const float median=Quantile(heights,0.5f),high=Quantile(heights,0.9f),tallest=heights.empty()?0.0f:*std::max_element(heights.begin(),heights.end());
    SKSE::log::info("NMN trees: by distance from the player: {} within the loaded cells (about {:.0f}, uGridsToLoad {}), {} to 16,384, {} to 32,768, {} to 65,536, {} beyond; {} cells hold trees (median {} a cell, most {}); height (the record's bounds x scale) median {:.0f}, 90% under {:.0f}, tallest {:.0f}; {} at 512 or taller, {} under 128",
        bands[0],loaded,game.gridsToLoad,bands[1],bands[2],bands[3],bands[4],cells.size(),perCell.empty()?0u:perCell[perCell.size()/2],perCell.empty()?0u:perCell.back(),median,high,tallest,tall,low);
    SKSE::log::info("NMN trees: placed by {}; types from {}; against the game's forms: {} not found, {} not trees, {} with another model in game (the game's is surveyed)",
        Top(placedBy),Top(typesFrom),notFound,notTree,otherModel);
    SKSE::log::info("NMN trees: the game now: {} full trees loaded{}, mid-LOD switch at {:.0f} units; billboard tree LOD: {} types{}; fTreeLoadDistance {}",
        game.loadedTrees,game.treeManager?std::string{}:" (no tree manager)",std::sqrt(std::max(game.midLodSwitch,0.0f)),game.billboardTypes,game.billboardAtlas?", atlas loaded":", no atlas",
        game.treeLoadDistance>=0?fmt::format("{:.0f}",game.treeLoadDistance):std::string("not set"));
    std::vector<std::size_t> order(trees.types.size());for(std::size_t i=0;i<order.size();++i)order[i]=i;
    std::stable_sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b){return trees.types[a].refs>trees.types[b].refs;});
    if(std::ofstream out(table,std::ios::binary|std::ios::trunc);out) {
        out<<"editorId,plugin,formId,model,gameModel,refs,distantLod,minX,minY,minZ,maxX,maxY,maxZ\r\n";
        for(const auto i:order) {
            const auto& t=trees.types[i];const auto& r=resolved[i];
            out<<Field(t.editorId)<<','<<Field(r.plugin)<<','<<fmt::format("{:08X}",r.formId)<<','<<Field(t.model)<<','<<Field(r.model)<<','<<t.refs<<','<<(t.distantLod?1:0);
            for(auto b:t.bounds)out<<','<<b;
            out<<"\r\n";
        }
        SKSE::log::info("NMN trees: the types' table is {}",table.string());
    } else SKSE::log::warn("NMN trees: could not write {}",table.string());
    if(typeModels) {typeModels->clear();for(const auto& r:resolved)typeModels->push_back(Lower(r.model));}
    if(typeForms) {typeForms->clear();for(const auto& r:resolved)typeForms->push_back(r.found?r.formId:0u);}
    std::map<std::string,TreeModelUse> uses;
    for(std::size_t i=0;i<trees.types.size();++i) {
        if(resolved[i].model.empty())continue;
        const auto& t=trees.types[i];
        auto& u=uses[Lower(resolved[i].model)];
        if(u.model.empty())u.model=resolved[i].model;
        u.refs+=t.refs;++u.types;
        if(u.editorId.empty()||t.bounds[5]>u.bounds[5]) {u.editorId=t.editorId;std::copy(std::begin(t.bounds),std::end(t.bounds),u.bounds);}
    }
    std::vector<TreeModelUse> list;for(auto& [key,u]:uses)list.push_back(std::move(u));
    std::stable_sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.refs>b.refs;});
    return list;
}
std::vector<TreeModelUse> ModelUses(const FarTrees& trees,std::span<const TypeModel> types) {
    std::map<std::string,TreeModelUse> uses;
    for(std::size_t i=0;i<trees.types.size()&&i<types.size();++i) {
        const auto& t=types[i];if(t.model.empty())continue;
        auto& u=uses[t.model];
        if(u.model.empty())u.model=t.model;
        u.refs+=trees.types[i].refs;++u.types;
        if(u.editorId.empty()||t.bounds[5]>u.bounds[5]) {u.editorId=t.editorId;std::copy(std::begin(t.bounds),std::end(t.bounds),u.bounds);}
    }
    std::vector<TreeModelUse> list;for(auto& [key,u]:uses)list.push_back(std::move(u));
    std::stable_sort(list.begin(),list.end(),[](const auto& a,const auto& b){return a.refs>b.refs;});
    return list;
}
namespace {
bool ReadText(const std::filesystem::path& path,std::string& text) {
    std::ifstream in(path,std::ios::binary);if(!in)return false;
    text.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());return true;
}
const std::filesystem::path kSeasonsFolder="Data/Seasons";
std::vector<std::filesystem::path> SeasonFiles(Season season,const SeasonSettings& settings,bool skipKind,bool& autoWinter) {
    std::vector<std::filesystem::path> files;autoWinter=false;
    if(season==Season::None)return files;
    if(season==Season::Winter&&!settings.ignoreAutoWinter&&!skipKind&&std::filesystem::exists(kSeasonsFolder/"MainFormSwap_WIN.ini")) {
        files.push_back(kSeasonsFolder/"MainFormSwap_WIN.ini");autoWinter=true;
    }
    std::vector<std::filesystem::path> mods;std::error_code error;
    for(std::filesystem::directory_iterator it(kSeasonsFolder,error),end;!error&&it!=end;it.increment(error))
        if(it->is_regular_file(error)&&IsSeasonFile(it->path().filename().string(),season))mods.push_back(it->path());
    std::sort(mods.begin(),mods.end(),[](const auto& a,const auto& b){return Lower(a.filename().string())<Lower(b.filename().string());});
    files.insert(files.end(),mods.begin(),mods.end());
    return files;
}
}
RE::TESForm* FindSeasonForm(const std::string& text) {
    std::uint32_t id{};std::string plugin;
    if(SplitFormId(text,id,plugin)) {auto* handler=RE::TESDataHandler::GetSingleton();return handler?handler->LookupForm(id,plugin):nullptr;}
    return RE::TESForm::LookupByEditorID(text);
}
SeasonSettings ReadSeasonSettings() {
    std::string text;
    if(!ReadText("Data/SKSE/Plugins/po3_SeasonsOfSkyrim.ini",text))return {};
    return ParseSeasonSettings(text);
}
SeasonTreeSwaps ReadSeasonTreeSwaps(Season season,const SeasonSettings& settings) {
    SeasonTreeSwaps out;out.season=season;
    const auto files=SeasonFiles(season,settings,settings.skipAutoTrees,out.autoWinter);
    auto find=[](const std::string& text){return FindSeasonForm(text);};
    for(const auto& path:files) {
        std::string text;if(!ReadText(path,text))continue;
        ++out.files;out.names+=(out.names.empty()?"":", ")+path.filename().string();
        for(const auto& swap:ParseSeasonSwaps(text,"Trees",out.bad)) {
            ++out.lines;
            auto* from=find(swap.from);auto* to=find(swap.to);
            if(!from||!to) {if(!out.unresolved++)out.firstUnresolved=fmt::format("{}|{} in {}",swap.from,swap.to,path.filename().string());continue;}
            auto* tree=to->As<RE::TESObjectTREE>();const char* model=tree?tree->GetModel():nullptr;
            if(!tree||!model||!*model) {++out.notTrees;continue;}
            SeasonVariant v;v.model=Lower(model);
            if(const char* id=tree->GetFormEditorID();id&&*id)v.editorId=id;else v.editorId=swap.to;
            const auto& b=tree->boundData;
            const std::int16_t bounds[6]{b.boundMin.x,b.boundMin.y,b.boundMin.z,b.boundMax.x,b.boundMax.y,b.boundMax.z};
            std::copy(std::begin(bounds),std::end(bounds),v.bounds);
            auto [it,fresh]=out.variants.try_emplace(from->GetFormID(),v);
            if(!fresh) {if(it->second.model!=v.model)++out.replaced;it->second=std::move(v);}
        }
    }
    return out;
}
SeasonLandSwaps ReadSeasonLandSwaps(Season season,const SeasonSettings& settings) {
    SeasonLandSwaps out;bool autoWinter=false;
    for(const auto& path:SeasonFiles(season,settings,settings.skipAutoLand,autoWinter)) {
        std::string text;if(!ReadText(path,text))continue;
        ++out.files;out.names+=(out.names.empty()?"":", ")+path.filename().string();
        auto lines=ParseSeasonSwaps(text,"LandTextures",out.bad);
        std::move(lines.begin(),lines.end(),std::back_inserter(out.lines));
    }
    return out;
}
struct TreeCardBake::Record {
    std::string model,editorId,file,error;unsigned refs{},types{};std::int16_t bounds[6]{};
    unsigned shapes{},skinned{},partitions{},lodShapes{},lodWhole{},readBack{},noTexture{},leftOut{},triangles{},vertices{},waitFrames{};
    unsigned tinted{},vertexAlpha{},treeAnim{};
    CardFit fit;double loadMs{},finishMs{};std::uint64_t bytes{};bool baked{},reused{};
    unsigned cell{};
    std::vector<std::string> inputs;std::string print;
    std::uint64_t crownBytes{};unsigned crownPruned{},crownElements{};std::string crownError;
};
namespace {
struct Source {const std::uint8_t* raw{};std::size_t bytes{};ID3D11Buffer* gpu{};};
struct Piece {Source indices;std::uint32_t count{};};
struct ShapeSource {
    Source vertices;std::uint32_t vertexCount{};std::uint64_t desc{};float rows[12]{};
    std::vector<Piece> pieces;
    RE::BSLightingShaderProperty* lighting{};float alpha{},materialAlpha=1;bool twoSided{},tint{},vertexAlpha{},skinned{};
    std::string texture;
};
struct ReadBack {Microsoft::WRL::ComPtr<ID3D11Buffer> staging;std::vector<std::uint8_t> bytes;bool ready{};};
std::string GamePath(std::string path,std::string_view folder) {
    path=Lower(std::move(path));std::replace(path.begin(),path.end(),'/','\\');
    while(!path.empty()&&path.front()=='\\')path.erase(0,1);
    if(path.rfind("data\\",0)==0)path.erase(0,5);
    if(path.rfind(folder,0)!=0)path.insert(0,folder);
    return path;
}
constexpr std::uint64_t kFnvOffset=14695981039346656037ull,kFnvPrime=1099511628211ull;
std::uint64_t Fnv(std::uint64_t hash,const void* data,std::size_t size) {
    const auto* bytes=static_cast<const std::uint8_t*>(data);
    for(std::size_t i=0;i<size;++i)hash=(hash^bytes[i])*kFnvPrime;
    return hash;
}
template<class Marks>
std::string FingerprintOf(const std::vector<std::string>& inputs,const Marks& marks) {
    std::uint64_t hash=kFnvOffset;
    for(const auto& path:inputs) {
        hash=Fnv(hash,path.data(),path.size());
        const auto it=marks.find(path);
        const std::uint64_t parts[3]{it!=marks.end()&&it->second.found?1u:0u,it!=marks.end()?it->second.size:0u,it!=marks.end()?it->second.hash:0u};
        hash=Fnv(hash,parts,sizeof(parts));
    }
    return fmt::format("{:016x}",hash);
}
ID3D11ShaderResourceView* CardDiffuse(RE::BSLightingShaderProperty* lighting) {
    auto* material=lighting?static_cast<RE::BSLightingShaderMaterialBase*>(lighting->GetBaseMaterial()):nullptr;
    if(!material||!material->diffuseTexture)return nullptr;
    const auto* texture=material->diffuseTexture->rendererTexture;
    return texture?reinterpret_cast<ID3D11ShaderResourceView*>(texture->resourceView):nullptr;
}
void WalkCardShapes(RE::NiAVObject* object,const RE::NiTransform& parent,unsigned depth,std::vector<ShapeSource>& out,TreeCardBake::Record& r) {
    if(!object||depth>64||object->GetFlags().any(RE::NiAVObject::Flag::kHidden))return;
    if(const char* name=object->name.c_str();name&&Lower(name).find("editormarker")!=std::string::npos)return;
    const RE::NiTransform here=depth==0?RE::NiTransform{}:parent*object->local;
    if(auto* node=object->AsNode()) {
        for(auto& child:node->GetChildren())WalkCardShapes(child.get(),here,depth+1,out,r);
        return;
    }
    auto* geometry=object->AsGeometry();if(!geometry)return;
    using Type=RE::BSGeometry::Type;
    const auto type=geometry->GetType();
    auto* shape=geometry->AsTriShape();
    auto& data=geometry->GetGeometryRuntimeData();
    auto* lighting=netimmerse_cast<RE::BSLightingShaderProperty*>(data.shaderProperty.get());
    if((type!=Type::kTriShape&&type!=Type::kMeshLODTriShape)||!shape||!lighting) {++r.leftOut;return;}
    ShapeSource s;s.lighting=lighting;
    using Flag=RE::BSShaderProperty::EShaderPropertyFlag;
    const bool tree=lighting->flags.any(Flag::kTreeAnim);
    s.twoSided=lighting->flags.any(Flag::kTwoSided);s.tint=tree||lighting->flags.any(Flag::kVertexColors);s.vertexAlpha=!tree&&lighting->flags.any(Flag::kVertexAlpha);
    if(auto* material=static_cast<RE::BSLightingShaderMaterialBase*>(lighting->GetBaseMaterial())) {
        s.materialAlpha=std::clamp(material->materialAlpha,0.0f,1.0f);
        if(material->textureSet)
            if(const char* path=material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kDiffuse);path&&*path) {
                auto input=GamePath(path,"textures\\");
                s.texture=input;
                if(std::find(r.inputs.begin(),r.inputs.end(),input)==r.inputs.end())r.inputs.push_back(std::move(input));
            }
    }
    r.tinted+=s.tint?1u:0u;r.vertexAlpha+=s.vertexAlpha?1u:0u;r.treeAnim+=tree?1u:0u;
    if(const auto* alpha=data.alphaProperty.get())s.alpha=alpha->GetAlphaTesting()?static_cast<float>(alpha->alphaThreshold)/255.0f:alpha->GetAlphaBlending()?0.5f:0.0f;
    const float scale=here.scale;
    for(int row=0;row<3;++row) {
        for(int c=0;c<3;++c)s.rows[row*4+c]=here.rotate.entry[row][c]*scale;
    }
    s.rows[3]=here.translate.x;s.rows[7]=here.translate.y;s.rows[11]=here.translate.z;
    const auto& runtime=shape->GetTrishapeRuntimeData();
    if(auto* skin=data.skinInstance.get()) {
        auto* partition=skin->skinPartition.get();
        auto* parts=partition?partition->partitions.data():nullptr;
        if(!parts||!partition->numPartitions||!parts[0].buffData) {++r.leftOut;return;}
        s.skinned=true;
        auto* buffer=parts[0].buffData;
        std::memcpy(&s.desc,&buffer->vertexDesc,sizeof(s.desc));
        s.vertexCount=partition->vertexCount;
        s.vertices={buffer->rawVertexData,std::size_t(s.vertexCount)*((s.desc&0xF)*4),reinterpret_cast<ID3D11Buffer*>(buffer->vertexBuffer)};
        bool lists=true;
        for(std::uint32_t i=0;i<partition->numPartitions;++i)lists=lists&&parts[i].triList&&parts[i].triangles;
        if(lists)
            for(std::uint32_t i=0;i<partition->numPartitions;++i)
                s.pieces.push_back({{reinterpret_cast<const std::uint8_t*>(parts[i].triList),std::size_t(parts[i].triangles)*6,nullptr},parts[i].triangles*3u});
        else
            for(std::uint32_t i=0;i<partition->numPartitions;++i) {
                auto* b=parts[i].buffData;if(!b||!b->indexBuffer)continue;
                bool seen=false;for(const auto& p:s.pieces)seen=seen||p.indices.gpu==reinterpret_cast<ID3D11Buffer*>(b->indexBuffer);
                if(!seen)s.pieces.push_back({{nullptr,0,reinterpret_cast<ID3D11Buffer*>(b->indexBuffer)},0});
            }
        ++r.skinned;r.partitions+=partition->numPartitions;
    } else {
        auto* renderer=data.rendererData;
        if(!renderer) {++r.leftOut;return;}
        std::memcpy(&s.desc,&data.vertexDesc,sizeof(s.desc));
        s.vertexCount=runtime.vertexCount;
        s.vertices={renderer->rawVertexData,std::size_t(s.vertexCount)*((s.desc&0xF)*4),reinterpret_cast<ID3D11Buffer*>(renderer->vertexBuffer)};
        std::uint32_t triangles=runtime.triangleCount;
        if(type==Type::kMeshLODTriShape) {
            const auto* sizes=reinterpret_cast<const std::uint32_t*>(&runtime+1);
            if(sizes[0]&&sizes[0]<=triangles&&(sizes[0]+sizes[1]+sizes[2]==triangles||sizes[0]==triangles)) {triangles=sizes[0];++r.lodShapes;}
            else ++r.lodWhole;
        }
        s.pieces.push_back({{reinterpret_cast<const std::uint8_t*>(renderer->rawIndexData),std::size_t(runtime.triangleCount)*6,reinterpret_cast<ID3D11Buffer*>(renderer->indexBuffer)},triangles*3});
    }
    ++r.shapes;
    out.push_back(std::move(s));
}
std::string CardStem(std::string model) {
    model=Lower(std::move(model));
    if(model.rfind("meshes\\",0)==0||model.rfind("meshes/",0)==0)model.erase(0,7);
    if(model.size()>4&&model.ends_with(".nif"))model.resize(model.size()-4);
    for(auto& c:model)if(c=='\\'||c=='/'||c==' '||c==':')c='_';
    return model;
}
double Since(std::chrono::steady_clock::time_point t) {return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();}
bool Blocks(std::uint32_t format) {return CrownLevelBytes(format,1,1)==CrownLevelBytes(format,4,4);}
bool GrabTexture(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11ShaderResourceView* view,unsigned cap,Microsoft::WRL::ComPtr<ID3D11Texture2D>& staging,CrownTexture& out,std::string& why) {
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};view->GetDesc(&v);
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(&resource);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if(v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||!resource||FAILED(resource.As(&texture))) {why="a texture not 2D";return false;}
    D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
    const auto format=static_cast<std::uint32_t>(v.Format!=DXGI_FORMAT_UNKNOWN?v.Format:desc.Format);
    if(!CrownLevelBytes(format,1,1)) {why=fmt::format("a texture of DXGI format {}, which the crowns do not take",format);return false;}
    if(desc.ArraySize!=1||desc.SampleDesc.Count!=1||!desc.MipLevels||v.Texture2D.MostDetailedMip>=desc.MipLevels) {why="a texture array, multisampled or without levels";return false;}
    const bool blocks=Blocks(format);
    auto odd=[&](unsigned level){return blocks&&(((desc.Width>>level)&3u)||((desc.Height>>level)&3u));};
    unsigned skip=v.Texture2D.MostDetailedMip;
    while(skip+1<desc.MipLevels&&((desc.Width>>skip)>cap||(desc.Height>>skip)>cap))++skip;
    while(skip>v.Texture2D.MostDetailedMip&&odd(skip))--skip;
    if(odd(skip)) {why="a compressed texture whose sides are not multiples of 4";return false;}
    D3D11_TEXTURE2D_DESC copy{};copy.Width=std::max(desc.Width>>skip,1u);copy.Height=std::max(desc.Height>>skip,1u);copy.MipLevels=desc.MipLevels-skip;copy.ArraySize=1;
    copy.Format=desc.Format;copy.SampleDesc.Count=1;copy.Usage=D3D11_USAGE_STAGING;copy.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(device->CreateTexture2D(&copy,nullptr,&staging))) {why="a texture's copy could not be made";return false;}
    for(unsigned m=0;m<copy.MipLevels;++m)context->CopySubresourceRegion(staging.Get(),m,0,0,0,texture.Get(),skip+m,nullptr);
    out=CrownTexture{};out.format=format;out.width=copy.Width;out.height=copy.Height;out.mips=copy.MipLevels;
    return true;
}
std::string CrownTextureFile(const std::string& name,unsigned size) {return fmt::format("{}_{}.dds",name,size);}
bool CrownKept(const std::filesystem::path& folder,const std::string& file,unsigned size) {
    std::ifstream in(folder/(file+".crown"),std::ios::binary);if(!in)return false;
    std::vector<std::uint8_t> head(65536);in.read(reinterpret_cast<char*>(head.data()),static_cast<std::streamsize>(head.size()));
    head.resize(static_cast<std::size_t>(in.gcount()));
    std::vector<std::string> names;if(!ReadCrownNames(head,names))return false;
    for(const auto& name:names) {std::error_code e;if(!std::filesystem::is_regular_file(folder/"CrownTextures"/CrownTextureFile(name,size),e))return false;}
    return true;
}
bool ReadWhole(const std::filesystem::path& path,std::vector<std::uint8_t>& bytes) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)return false;
    const auto size=in.tellg();if(size<0)return false;
    bytes.resize(static_cast<std::size_t>(size));in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    return static_cast<std::size_t>(in.gcount())==bytes.size();
}
}
struct TreeCardBake::Model {
    Record record;RE::NiPointer<RE::NiNode> root;
    std::vector<ShapeSource> shapes;bool walked{};
    std::map<ID3D11Buffer*,ReadBack> reads;
    enum class Stage {Loaded,Reading,Baking} stage=Stage::Loaded;
    unsigned waitFrames{},collectFrames{};
    struct Grab {std::string name;Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;CrownTexture texture;unsigned level{};bool ready{};};
    std::vector<Grab> grabs;CardMesh crownMesh;std::vector<std::string> crownNames;std::string crownError;
};
struct TreeCardBake::Job {
    CardImage image;CardLayout layout;Record record;
    bool crown{};CardMesh crownMesh;std::vector<std::string> crownNames;std::vector<std::pair<std::string,CrownTexture>> crownTextures;std::string crownError;
};
struct TreeCardBake::Check {Record record;TreeModelUse use;std::string expected;bool verify{};};
namespace {
template<class Mark>
Mark ReadMark(const std::string& path,std::size_t& budget) {
    Mark mark;
    RE::BSResourceNiBinaryStream stream(path);
    if(!stream.good())return mark;
    mark.found=true;mark.size=stream.stream?stream.stream->totalSize:0;
    const std::size_t cap=path.ends_with(".nif")?std::size_t(64)<<20:std::size_t(256)<<10;
    std::size_t want=std::min<std::size_t>(mark.size,cap);
    std::uint64_t hash=kFnvOffset;
    static thread_local std::vector<std::uint8_t> buffer(std::size_t(64)<<10);
    while(want>0) {
        const auto count=static_cast<std::uint32_t>(std::min(want,buffer.size()));
        if(!stream.read(buffer.data(),count))break;
        hash=Fnv(hash,buffer.data(),count);
        want-=count;budget-=std::min<std::size_t>(budget,count);
    }
    mark.hash=hash;
    return mark;
}
}
TreeCardBake::TreeCardBake()=default;
TreeCardBake::~TreeCardBake() {Stop();}
void TreeCardBake::Stop() {
    if(worker_.joinable()) {worker_.request_stop();wake_.notify_all();worker_.join();}
}
namespace {
constexpr std::string_view kCardTableHeader="model,editorId,refs,types,file,baked,error,cellWidth,cellHeight,views,above,aboveAngle,columns,margin,radius,bottom,top,unitsPerTexel,shapes,skinned,partitions,lodShapes,lodWhole,readBack,noTexture,leftOut,tinted,vertexAlpha,treeAnim,triangles,vertices,obndMinX,obndMinY,obndMinZ,obndMaxX,obndMaxY,obndMaxZ,loadMs,waitFrames,finishMs,bytes,format,reused,inputs,fingerprint";
}
void TreeCardBake::Start(std::vector<TreeModelUse> models,const CardLayout& layout,const CardSizing& sizing,double interval,std::filesystem::path folder,bool reuse,unsigned crownTexture) {
    if(started_&&!done_)return;
    if(!started_) {layout_=layout;sizing_=sizing;folder_=std::move(folder);crownTexture_=crownTexture;}
    models_=std::move(models);interval_=interval;started_=true;done_=endLogged_=false;endLines_.clear();index_=0;total_+=models_.size();++round_;
    std::error_code ignored;std::filesystem::create_directories(folder_,ignored);
    if(reuse)Reuse();
    auto guess=[this](const TreeModelUse& use) {
        const float reach=static_cast<float>(std::max({std::abs(use.bounds[0]),std::abs(use.bounds[1]),std::abs(use.bounds[3]),std::abs(use.bounds[4])}));
        return CardCellFor(sizing_,layout_.margin,reach,static_cast<float>(use.bounds[5]-use.bounds[2]));
    };
    std::stable_sort(models_.begin(),models_.end(),[&](const TreeModelUse& a,const TreeModelUse& b){return guess(a)>guess(b);});
    if(!worker_.joinable())worker_=std::jthread([this](std::stop_token stop){Run(stop);});
}
void TreeCardBake::Reuse() {
    carried_.clear();
    std::ifstream in(folder_/"TreeCards.csv",std::ios::binary);
    std::string line;if(!in||!std::getline(in,line))return;
    auto bare=[](std::string& text){while(!text.empty()&&(text.back()=='\r'||text.back()=='\n'))text.pop_back();};
    bare(line);
    const bool sameHeader=line==kCardTableHeader;
    const auto header=SplitCsv(line);
    auto column=[&](std::string_view name){for(std::size_t i=0;i<header.size();++i)if(header[i]==name)return static_cast<int>(i);return -1;};
    const int modelColumn=column("model"),fileColumn=column("file"),inputsColumn=column("inputs"),printColumn=column("fingerprint");
    if(modelColumn<0||fileColumn<0||column("format")<0)return;
    std::unordered_map<std::string,std::vector<std::string>> rows;
    while(std::getline(in,line)) {
        bare(line);auto fields=SplitCsv(line);if(fields.size()!=header.size())continue;
        auto model=Lower(fields[modelColumn]);
        if(sameHeader)carried_[model]=line;
        rows[std::move(model)]=std::move(fields);
    }
    std::vector<TreeModelUse> bake;
    for(auto& use:models_) {
        const auto it=rows.find(Lower(use.model));
        if(it==rows.end()) {bake.push_back(std::move(use));continue;}
        const auto& fields=it->second;
        auto number=[&](std::string_view name){const int c=column(name);return c<0?0.0:std::strtod(fields[c].c_str(),nullptr);};
        Record r;
        r.fit.radius=static_cast<float>(number("radius"));r.fit.bottom=static_cast<float>(number("bottom"));r.fit.top=static_cast<float>(number("top"));
        r.fit.unitsPerTexel=static_cast<float>(number("unitsPerTexel"));
        r.cell=CardCellFor(sizing_,layout_.margin,r.fit.radius,r.fit.top-r.fit.bottom);
        const auto layout=LayoutOf(r.cell);
        bool keep=number("baked")==1&&number("format")==kCardFormat&&number("cellWidth")==layout.cellWidth&&number("cellHeight")==layout.cellHeight&&
            number("views")==layout.views&&number("columns")==layout.columns&&number("margin")==layout.margin&&!fields[fileColumn].empty()&&
            number("above")==layout.above&&(layout.above==0||std::abs(number("aboveAngle")-layout.aboveAngle)<0.01);
        const std::uintmax_t size=128+CardLevelBytes(layout);
        for(const char* suffix:{".dds","_n.dds"}) {
            std::error_code e;
            keep=keep&&std::filesystem::file_size(folder_/(fields[fileColumn]+suffix),e)==size&&!e;
        }
        r.fit.axis=layout.cellWidth*0.5f;r.fit.base=static_cast<float>(layout.cellHeight-layout.margin);
        r.fit.valid=r.fit.unitsPerTexel>0&&r.fit.top>r.fit.bottom&&r.fit.radius>0;
        keep=keep&&inputsColumn>=0&&printColumn>=0&&!fields[inputsColumn].empty()&&!fields[printColumn].empty();
        keep=keep&&(!crownTexture_||CrownKept(folder_,fields[fileColumn],crownTexture_));
        if(!keep||!r.fit.valid) {bake.push_back(std::move(use));continue;}
        r.model=use.model;r.editorId=use.editorId;r.refs=use.refs;r.types=use.types;std::copy(std::begin(use.bounds),std::end(use.bounds),r.bounds);
        r.file=fields[fileColumn];r.baked=r.reused=true;
        auto count=[&](std::string_view name){return static_cast<unsigned>(number(name));};
        r.shapes=count("shapes");r.skinned=count("skinned");r.partitions=count("partitions");r.lodShapes=count("lodShapes");r.lodWhole=count("lodWhole");
        r.readBack=count("readBack");r.noTexture=count("noTexture");r.leftOut=count("leftOut");r.tinted=count("tinted");r.vertexAlpha=count("vertexAlpha");
        r.treeAnim=count("treeAnim");r.triangles=count("triangles");r.vertices=count("vertices");r.waitFrames=count("waitFrames");
        r.loadMs=number("loadMs");r.finishMs=number("finishMs");r.bytes=static_cast<std::uint64_t>(number("bytes"));
        for(std::size_t from=0;from<=fields[inputsColumn].size();) {
            const auto to=std::min(fields[inputsColumn].find('|',from),fields[inputsColumn].size());
            if(to>from)r.inputs.push_back(fields[inputsColumn].substr(from,to-from));
            from=to+1;
        }
        auto check=std::make_unique<Check>();check->expected=fields[printColumn];check->verify=true;check->record=std::move(r);check->use=std::move(use);
        checks_.push_back(std::move(check));
    }
    models_=std::move(bake);
}
void TreeCardBake::Fingerprints() {
    std::size_t budget=std::size_t(2)<<20;unsigned opened=0;
    while(!checks_.empty()&&budget>0&&opened<64) {
        auto& c=*checks_.front();
        bool read=false;
        for(const auto& path:c.record.inputs)
            if(!marks_.contains(path)) {marks_.emplace(path,ReadMark<FileMark>(path,budget));++opened;read=true;break;}
        if(read)continue;
        auto print=FingerprintOf(c.record.inputs,marks_);
        if(!c.verify)prints_[Lower(c.record.model)]=std::move(print);
        else if(print==c.expected) {c.record.print=std::move(print);std::lock_guard guard(lock_);records_.push_back(std::move(c.record));++reused_;}
        else {models_.push_back(std::move(c.use));++changed_;}
        checks_.pop_front();
    }
}
std::vector<BakedCard> TreeCardBake::Cards() const {
    std::lock_guard guard(lock_);
    std::vector<BakedCard> cards;
    for(const auto& r:records_)if(r.baked&&r.fit.valid)cards.push_back({r.model,r.file,r.fit,r.cell?r.cell:layout_.cellHeight});
    return cards;
}
void TreeCardBake::Fail(std::string why) {
    if(!current_)return;
    current_->record.error=std::move(why);
    for(const auto& g:current_->grabs)if(g.ready)grabbed_.erase(g.name);
    {std::lock_guard guard(lock_);records_.push_back(std::move(current_->record));}
    current_.reset();
    next_=std::chrono::steady_clock::now()+std::chrono::microseconds(static_cast<long long>(interval_*1e6));
}
void TreeCardBake::Step() {
    if(!started_||done_)return;
    Fingerprints();
    const auto now=std::chrono::steady_clock::now();
    if(!current_&&index_<models_.size()&&now>=next_) {
        const auto& use=models_[index_++];
        auto model=std::make_unique<Model>();auto& r=model->record;
        r.model=use.model;r.editorId=use.editorId;r.refs=use.refs;r.types=use.types;std::copy(std::begin(use.bounds),std::end(use.bounds),r.bounds);
        r.inputs.push_back(GamePath(use.model,"meshes\\"));
        const RE::BSModelDB::DBTraits::ArgsType args{};
        RE::NiPointer<RE::NiNode> root;
        for(const auto& tried:{use.model,std::string("meshes\\")+use.model}) {
            if(RE::BSModelDB::Demand(tried.c_str(),root,args)==RE::BSResource::ErrorCode::kNone&&root)break;
            root.reset();
        }
        r.loadMs=Since(now);
        model->root=std::move(root);current_=std::move(model);
        if(!current_->root)Fail("the game could not load it");
    }
    if(!current_&&index_>=models_.size()&&checks_.empty()) {
        bool idle=false;
        {std::lock_guard guard(lock_);idle=jobs_.empty()&&!working_;}
        if(idle) {WriteTable();done_=true;}
    }
}
void TreeCardBake::Render(ID3D11Device* device,ID3D11DeviceContext* context) {
    if(!current_||!device||!context)return;
    auto& m=*current_;auto& r=m.record;
    if(m.stage==Model::Stage::Loaded) {
        if(!m.walked) {WalkCardShapes(m.root.get(),RE::NiTransform{},0,m.shapes,r);m.walked=true;}
        if(m.shapes.empty()) {Fail("no shape the bake can draw");return;}
        bool waiting=false;for(const auto& s:m.shapes)waiting=waiting||!CardDiffuse(s.lighting);
        if(waiting&&m.waitFrames<90) {++m.waitFrames;return;}
        r.waitFrames=m.waitFrames;
        for(const auto& s:m.shapes) {
            auto want=[&](const Source& source){if(!source.raw&&source.gpu)m.reads.try_emplace(source.gpu);};
            want(s.vertices);for(const auto& p:s.pieces)want(p.indices);
        }
        for(auto& [buffer,read]:m.reads) {
            D3D11_BUFFER_DESC desc{};buffer->GetDesc(&desc);
            D3D11_BUFFER_DESC staging{};staging.ByteWidth=desc.ByteWidth;staging.Usage=D3D11_USAGE_STAGING;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(device->CreateBuffer(&staging,nullptr,&read.staging))) {Fail("a readback buffer failed");return;}
            context->CopyResource(read.staging.Get(),buffer);
        }
        r.readBack=static_cast<unsigned>(m.reads.size());
        if(crownTexture_) {
            std::set<std::string> named;
            for(std::size_t i=0;i<m.shapes.size();++i) {
                auto* view=CardDiffuse(m.shapes[i].lighting);if(!view)continue;
                const auto name=CrownTextureName(m.shapes[i].texture.empty()?fmt::format("{}#{}",Lower(r.model),i):m.shapes[i].texture);
                if(!named.insert(name).second||grabbed_.contains(name))continue;
                Model::Grab grab;grab.name=name;std::string why;
                if(!GrabTexture(device,context,view,crownTexture_,grab.staging,grab.texture,why)) {if(m.crownError.empty())m.crownError=why;continue;}
                m.grabs.push_back(std::move(grab));
            }
        }
        m.stage=Model::Stage::Reading;
    }
    if(m.stage==Model::Stage::Reading) {
        for(auto& [buffer,read]:m.reads) {
            if(read.ready)continue;
            D3D11_MAPPED_SUBRESOURCE mapped{};
            const auto hr=context->Map(read.staging.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
            if(FAILED(hr)) {Fail("reading a buffer back failed");return;}
            D3D11_BUFFER_DESC desc{};read.staging->GetDesc(&desc);
            read.bytes.assign(static_cast<const std::uint8_t*>(mapped.pData),static_cast<const std::uint8_t*>(mapped.pData)+desc.ByteWidth);
            context->Unmap(read.staging.Get(),0);read.ready=true;read.staging.Reset();
        }
        for(auto& g:m.grabs) {
            while(!g.ready) {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                const auto hr=context->Map(g.staging.Get(),g.level,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
                if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return;
                if(FAILED(hr)) {if(m.crownError.empty())m.crownError="reading a texture back failed";g.ready=true;g.texture.levels.clear();g.staging.Reset();break;}
                const unsigned w=std::max(g.texture.width>>g.level,1u),h=std::max(g.texture.height>>g.level,1u);
                const std::size_t bytes=CrownLevelBytes(g.texture.format,w,h);
                const unsigned rows=Blocks(g.texture.format)?(h+3)/4:h;const std::size_t row=bytes/rows;
                for(unsigned y=0;y<rows;++y) {
                    const auto* from=static_cast<const std::uint8_t*>(mapped.pData)+std::size_t(y)*mapped.RowPitch;
                    g.texture.levels.insert(g.texture.levels.end(),from,from+row);
                }
                context->Unmap(g.staging.Get(),g.level);
                if(++g.level==g.texture.mips) {g.ready=true;g.staging.Reset();grabbed_.insert(g.name);}
            }
        }
        CardMesh mesh;std::string why;
        auto bytes=[&](const Source& source,const std::uint8_t*& data,std::size_t& size) {
            if(source.raw) {data=source.raw;size=source.bytes;return true;}
            const auto it=m.reads.find(source.gpu);if(it==m.reads.end()||!it->second.ready)return false;
            data=it->second.bytes.data();size=it->second.bytes.size();return true;
        };
        for(std::size_t shape=0;shape<m.shapes.size();++shape) {
            const auto& s=m.shapes[shape];
            const std::uint8_t* data{};std::size_t size{};
            auto* diffuse=CardDiffuse(s.lighting);
            if(!diffuse) {++r.noTexture;continue;}
            const auto base=static_cast<std::uint32_t>(mesh.vertices.size());const auto first=static_cast<std::uint32_t>(mesh.indices.size());
            if(!bytes(s.vertices,data,size)||!ReadGameVertices(data,size,s.desc,s.vertexCount,s.rows,s.tint||s.vertexAlpha,mesh.vertices,why)) {
                ++r.leftOut;if(r.error.empty())r.error=why.empty()?std::string("a shape's vertices could not be read"):why;continue;
            }
            bool good=true;
            for(const auto& p:s.pieces) {
                if(!bytes(p.indices,data,size)) {good=false;break;}
                const std::size_t count=p.count?p.count:size/2;
                if(count*2>size) {good=false;break;}
                for(std::size_t k=0;k<count;++k) {
                    std::uint16_t index;std::memcpy(&index,data+k*2,2);
                    if(index>=s.vertexCount) {good=false;break;}
                    mesh.indices.push_back(base+index);
                }
                if(!good)break;
            }
            if(!good||mesh.indices.size()==first) {
                mesh.vertices.resize(base);mesh.indices.resize(first);++r.leftOut;
                if(r.error.empty())r.error="a shape's triangles name vertices it does not have";
                continue;
            }
            mesh.draws.push_back({first,static_cast<std::uint32_t>(mesh.indices.size()-first),diffuse,s.alpha,s.twoSided,s.tint,s.vertexAlpha,s.materialAlpha});
            m.crownNames.push_back(CrownTextureName(s.texture.empty()?fmt::format("{}#{}",Lower(r.model),shape):s.texture));
            r.triangles+=static_cast<unsigned>((mesh.indices.size()-first)/3);r.vertices+=s.vertexCount;
        }
        m.reads.clear();
        const auto largest=FitCard(mesh,layout_);
        r.cell=largest.valid?CardCellFor(sizing_,layout_.margin,largest.radius,largest.top-largest.bottom):layout_.cellHeight;
        const auto layout=LayoutOf(r.cell);
        r.fit=FitCard(mesh,layout);
        if(mesh.draws.empty()||!r.fit.valid) {Fail(r.error.empty()?std::string("nothing drawable"):r.error);return;}
        std::string error;
        if(!baker_.Bake(device,context,mesh,layout,r.fit,error)) {Fail(error);return;}
        if(crownTexture_)m.crownMesh=std::move(mesh);
        m.stage=Model::Stage::Baking;
        return;
    }
    if(m.stage==Model::Stage::Baking) {
        CardImage image;std::string error;
        if(!baker_.Collect(context,image,++m.collectFrames>30,error)) {if(!error.empty())Fail(error);return;}
        auto check=std::make_unique<Check>();check->record.model=r.model;check->record.inputs=r.inputs;checks_.push_back(std::move(check));
        auto job=std::make_unique<Job>();job->image=std::move(image);job->layout=LayoutOf(r.cell);job->record=std::move(r);
        if(crownTexture_) {
            job->crown=true;job->crownMesh=std::move(m.crownMesh);job->crownNames=std::move(m.crownNames);job->crownError=std::move(m.crownError);
            for(auto& g:m.grabs)if(g.ready&&!g.texture.levels.empty())job->crownTextures.emplace_back(g.name,std::move(g.texture));
        }
        {std::lock_guard guard(lock_);jobs_.push_back(std::move(job));}
        wake_.notify_one();
        current_.reset();
        next_=std::chrono::steady_clock::now()+std::chrono::microseconds(static_cast<long long>(interval_*1e6));
    }
}
void TreeCardBake::Run(std::stop_token stop) {
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    while(!stop.stop_requested()) {
        std::unique_ptr<Job> job;
        {
            std::unique_lock guard(lock_);
            wake_.wait(guard,stop,[this]{return !jobs_.empty();});
            if(stop.stop_requested())return;
            job=std::move(jobs_.front());jobs_.pop_front();working_=true;
        }
        const auto started=std::chrono::steady_clock::now();
        auto& r=job->record;
        const auto files=FinishCard(std::move(job->image),job->layout);
        r.file=CardStem(r.model);
        bool written=true;
        for(const auto& [suffix,bytes]:{std::pair{".dds",&files.colour},std::pair{"_n.dds",&files.normal}}) {
            std::ofstream out(folder_/(r.file+suffix),std::ios::binary|std::ios::trunc);
            if(out)out.write(reinterpret_cast<const char*>(bytes->data()),static_cast<std::streamsize>(bytes->size()));
            written=written&&out.good();
        }
        r.finishMs=Since(started);r.bytes=files.colour.size()+files.normal.size();r.baked=written;
        if(!written&&r.error.empty())r.error="could not write its files";
        if(job->crown&&written) {
            CrownModel crown;std::string why=job->crownError;
            if(why.empty()&&!BuildCrown(job->crownMesh,job->crownNames,static_cast<std::uint32_t>(Fnv(kFnvOffset,r.model.data(),r.model.size())),crown,why))crown=CrownModel{};
            if(!why.empty())crown=CrownModel{};
            r.crownError=why;
            const auto bytes=WriteCrown(crown);
            std::ofstream out(folder_/(r.file+".crown"),std::ios::binary|std::ios::trunc);
            if(out)out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
            if(!out.good()) {if(r.crownError.empty())r.crownError="could not write its crown";}
            else if(!crown.Empty()) {
                r.crownBytes=bytes.size();
                for(const auto& d:crown.draws)if(d.elementCount) {++r.crownPruned;r.crownElements+=d.elementCount;}
            }
            std::error_code ignored;std::filesystem::create_directories(folder_/"CrownTextures",ignored);
            for(const auto& [name,texture]:job->crownTextures) {
                const auto dds=MakeCrownDds(texture);
                std::ofstream t(folder_/"CrownTextures"/CrownTextureFile(name,crownTexture_),std::ios::binary|std::ios::trunc);
                if(t)t.write(reinterpret_cast<const char*>(dds.data()),static_cast<std::streamsize>(dds.size()));
                if(!t.good()&&r.crownError.empty())r.crownError="could not write a crown texture";
                r.crownBytes+=t.good()?dds.size():0;
            }
        }
        std::lock_guard guard(lock_);records_.push_back(std::move(r));working_=false;
    }
}
void TreeCardBake::WriteTable() {
    std::vector<Record> records;{std::lock_guard guard(lock_);records=records_;}
    std::stable_sort(records.begin(),records.end(),[](const Record& a,const Record& b){return a.refs>b.refs;});
    const auto table=folder_/"TreeCards.csv";
    if(std::ofstream out(table,std::ios::binary|std::ios::trunc);out) {
        out<<kCardTableHeader<<"\r\n";
        for(const auto& r:records) {
            const auto layout=LayoutOf(r.cell);
            out<<Field(r.model)<<','<<Field(r.editorId)<<','<<r.refs<<','<<r.types<<','<<Field(r.file)<<','<<(r.baked?1:0)<<','<<Field(r.error)<<','
               <<layout.cellWidth<<','<<layout.cellHeight<<','<<layout.views<<','<<layout.above<<','<<fmt::format("{:g}",layout.aboveAngle)<<','<<layout.columns<<','<<layout.margin<<','
               <<fmt::format("{:.4f},{:.4f},{:.4f},{:.6f}",r.fit.radius,r.fit.bottom,r.fit.top,r.fit.unitsPerTexel)<<','
               <<r.shapes<<','<<r.skinned<<','<<r.partitions<<','<<r.lodShapes<<','<<r.lodWhole<<','<<r.readBack<<','<<r.noTexture<<','<<r.leftOut<<','<<r.tinted<<','<<r.vertexAlpha<<','<<r.treeAnim<<','<<r.triangles<<','<<r.vertices;
            for(auto b:r.bounds)out<<','<<b;
            out<<fmt::format(",{:.2f},{},{:.1f},{},{},{}",r.loadMs,r.waitFrames,r.finishMs,r.bytes,kCardFormat,r.reused?1:0);
            std::string inputs;for(const auto& input:r.inputs)inputs+=(inputs.empty()?"":"|")+input;
            std::string print=r.print;
            if(print.empty())if(const auto it=prints_.find(Lower(r.model));it!=prints_.end())print=it->second;
            out<<','<<Field(inputs)<<','<<Field(r.baked?print:std::string{})<<"\r\n";
        }
        std::set<std::string> written;for(const auto& r:records)written.insert(Lower(r.model));
        unsigned carried=0;
        for(const auto& [model,row]:carried_)if(!written.contains(model)) {out<<row<<"\r\n";++carried;}
        endLines_.push_back(fmt::format("NMN tree cards: the cards' table is {}{}",table.string(),
            carried?fmt::format(" ({} rows of models this session has not met kept, other worldspaces' cards)",carried):std::string{}));
    } else endLines_.push_back(fmt::format("NMN tree cards: could not write {}",table.string()));
    std::string off;unsigned offCount=0;
    for(const auto& r:records) {
        if(!r.baked)continue;
        const float top=r.bounds[5],bottom=r.bounds[2];
        const float slack=0.1f*std::max(top-bottom,64.0f);
        if(std::abs(r.fit.top-top)>slack||std::abs(r.fit.bottom-bottom)>slack) {
            if(++offCount<=8)off+=fmt::format("{}{} (baked {:.0f}..{:.0f}, record {:.0f}..{:.0f})",off.empty()?"":", ",r.model,r.fit.bottom,r.fit.top,bottom,top);
        }
    }
    if(offCount)endLines_.push_back(fmt::format("NMN tree cards: {} baked models' height disagrees with their record's bounds by more than a tenth: {}{}",offCount,off,offCount>8?", ...":""));
    std::string failed;unsigned failedCount=0;
    for(const auto& r:records)if(!r.baked&&++failedCount<=8)failed+=fmt::format("{}{} ({})",failed.empty()?"":", ",r.model,r.error);
    if(failedCount)endLines_.push_back(fmt::format("NMN tree cards: {} models not baked: {}{}",failedCount,failed,failedCount>8?", ...":""));
}
std::vector<std::string> TreeCardBake::TakeEndLines() {
    if(!done_||endLogged_)return {};
    endLogged_=true;return std::move(endLines_);
}
std::string TreeCardBake::Summary() const {
    std::lock_guard guard(lock_);
    unsigned baked=0,failed=0,shapes=0,skinned=0,partitions=0,lod=0,lodWhole=0,readBack=0,noTexture=0,leftOut=0,tinted=0,vertexAlpha=0,treeAnim=0;std::uint64_t triangles=0,bytes=0;
    double longestLoad=0;std::vector<double> finish;std::map<unsigned,unsigned,std::greater<>> cells;
    unsigned crowns=0,crownless=0,pruned=0;std::uint64_t crownBytes=0,elements=0;std::string firstCrownless;
    for(const auto& r:records_) {
        if(r.baked&&!r.reused) {
            if(r.crownError.empty()&&r.crownBytes) {++crowns;crownBytes+=r.crownBytes;pruned+=r.crownPruned;elements+=r.crownElements;}
            else if(!r.crownError.empty()&&crownless++==0)firstCrownless=r.model+" ("+r.crownError+")";
        }
        if(r.baked)++cells[r.cell?r.cell:layout_.cellHeight];
        baked+=r.baked?1u:0u;failed+=r.baked?0u:1u;shapes+=r.shapes;skinned+=r.skinned;partitions+=r.partitions;lod+=r.lodShapes;lodWhole+=r.lodWhole;
        readBack+=r.readBack;noTexture+=r.noTexture;leftOut+=r.leftOut;triangles+=r.triangles;bytes+=r.bytes;tinted+=r.tinted;vertexAlpha+=r.vertexAlpha;treeAnim+=r.treeAnim;
        longestLoad=std::max(longestLoad,r.loadMs);if(r.baked)finish.push_back(r.finishMs);
    }
    std::sort(finish.begin(),finish.end());
    return fmt::format("{} of {} models{}: {} baked ({} kept from an earlier session{}{}), {} failed; {} shapes ({} skinned in {} partitions, {} mesh-LOD shapes at their first level, {} drawn whole; {} buffers read back from the GPU; {} without a texture, {} left out; {} tinted by vertex colours, {} with vertex alpha as alpha, {} with the tree shader); {} triangles; longest load {:.1f} ms, finishing median {:.1f} ms; {:.1f} MB written ({}; {} views{}, {}x{} samples a texel)",
        records_.size(),total_,done_?" (done)":"",baked,reused_,
        changed_?fmt::format(", {} baked again: their model or textures changed",changed_):std::string{},
        checks_.empty()?std::string{}:fmt::format(", {} cards still to check",checks_.size()),failed,shapes,skinned,partitions,lod,lodWhole,readBack,noTexture,leftOut,tinted,vertexAlpha,treeAnim,triangles,longestLoad,
        finish.empty()?0.0:finish[finish.size()/2],static_cast<double>(bytes)/1048576.0,
        [&]{std::string text;for(const auto& [cell,count]:cells)text+=fmt::format("{}{} at {}x{}",text.empty()?"":", ",count,cell/2,cell);return text.empty()?std::string("none baked"):text;}(),
        layout_.views,layout_.above?fmt::format(" and {} from {:g} degrees above",layout_.above,layout_.aboveAngle):std::string{},layout_.supersample,layout_.supersample)+
        (crownTexture_?fmt::format("; crowns made this session: {} ({:.1f} MB with their textures, at most {} texels a side; {} shapes pruned, {} elements){}",crowns,static_cast<double>(crownBytes)/1048576.0,
            crownTexture_,pruned,elements,crownless?fmt::format("; {} without one, the first {}",crownless,firstCrownless):std::string{}):std::string("; no crowns (NMN_TreeCrowns=0)"));
}
void TreeCardLoader::Start(std::vector<BakedCard> cards,const CardLayout& layout,std::filesystem::path folder,unsigned normalDrop,unsigned crownTexture) {
    Stop();
    {std::lock_guard guard(lock_);result_.reset();}
    started_=true;
    worker_=std::jthread([this,cards=std::move(cards),layout,folder=std::move(folder),normalDrop,crownTexture](std::stop_token stop) {
        SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
        const auto started=std::chrono::steady_clock::now();
        auto read=std::make_unique<TreeCardsRead>();read->normalDrop=normalDrop;
        std::vector<CrownModel> crowns;std::unordered_map<std::string,CrownTexture> crownTextures;
        std::map<unsigned,std::vector<const BakedCard*>,std::greater<>> byCell;
        for(const auto& card:cards)byCell[card.cell?card.cell:layout.cellHeight].push_back(&card);
        for(const auto& [cell,group]:byCell) {
            TreeCardsRead::Set set;set.layout=layout;set.layout.cellHeight=cell;set.layout.cellWidth=cell/2;
            const auto& l=set.layout;
            set.normalDrop=std::min(normalDrop,l.Mips()-1);
            const std::size_t bytes=CardLevelBytes(l),normalBytes=CardLevelBytes(l,set.normalDrop);
            set.colours.reserve(bytes*group.size());set.normals.reserve(normalBytes*group.size());
            std::vector<std::uint8_t> colour(128+bytes),normal(128+bytes);
            auto load=[&](const std::filesystem::path& path,std::vector<std::uint8_t>& into) {
                std::ifstream in(path,std::ios::binary);if(!in)return false;
                in.read(reinterpret_cast<char*>(into.data()),static_cast<std::streamsize>(into.size()));
                if(static_cast<std::size_t>(in.gcount())!=into.size())return false;
                char extra;in.read(&extra,1);if(in.gcount()!=0)return false;
                std::uint32_t header[32];std::memcpy(header,into.data(),sizeof(header));
                return header[0]==0x20534444&&header[3]==l.Height()&&header[4]==l.Width()&&header[7]==l.Mips()&&header[21]==0x35545844;
            };
            const auto index=static_cast<unsigned>(read->sets.size());
            for(const auto* card:group) {
                if(stop.stop_requested())return;
                const bool room=set.count<D3D11_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION;
                if(!room||!load(folder/(card->file+".dds"),colour)||!load(folder/(card->file+"_n.dds"),normal)) {
                    if(read->skipped++==0)read->firstSkipped=card->file+(room?" (a file missing or not of its layout)":" (past the array's 2048 slices)");
                    continue;
                }
                set.colours.insert(set.colours.end(),colour.begin()+128,colour.end());
                set.normals.insert(set.normals.end(),normal.end()-static_cast<std::ptrdiff_t>(normalBytes),normal.end());
                read->places.push_back({static_cast<unsigned>(read->models.size()),index,set.count++});
                read->models.push_back(Lower(card->model));read->shapes.push_back(ShapeOf(card->fit,l));
                CrownModel crown;
                if(crownTexture) {
                    std::string why;std::vector<std::uint8_t> bytes;
                    bool good=ReadWhole(folder/(card->file+".crown"),bytes);
                    if(!good)why="no crown file";
                    else good=ReadCrown(bytes,crown,why);
                    for(std::size_t t=0;good&&t<crown.textures.size();++t) {
                        const auto& name=crown.textures[t];
                        if(crownTextures.contains(name))continue;
                        CrownTexture texture;
                        good=ReadWhole(folder/"CrownTextures"/CrownTextureFile(name,crownTexture),bytes)&&ReadCrownDds(bytes,texture,why);
                        if(!good&&why.empty())why="its texture "+CrownTextureFile(name,crownTexture)+" missing";
                        if(good)crownTextures.emplace(name,std::move(texture));
                    }
                    if(!good) {crown=CrownModel{};if(read->crownless++==0)read->firstCrownless=card->file+" ("+why+")";}
                    if(!crown.Empty()) {read->shapes.back().crowned=1;++read->crowned;}
                }
                crowns.push_back(std::move(crown));
            }
            if(set.count)read->sets.push_back(std::move(set));
        }
        if(read->crowned) {
            read->crownTextures=static_cast<unsigned>(crownTextures.size());
            for(const auto& c:crowns)read->crownBytes+=c.Bytes();
            for(const auto& [name,t]:crownTextures)read->crownBytes+=t.levels.size();
            read->crownUpload=PrepareCrowns(std::move(crowns),std::move(crownTextures),read->shapes);
        }
        read->milliseconds=Since(started);
        std::lock_guard guard(lock_);result_=std::move(read);
    });
}
std::unique_ptr<TreeCardsRead> TreeCardLoader::Take() {std::lock_guard guard(lock_);return std::move(result_);}
void TreeCardLoader::Stop() {if(worker_.joinable()) {worker_.request_stop();worker_.join();}}
std::vector<CardInstance> PlaceTreeCards(const FarTrees& trees,std::span<const std::string> typeModels,const std::unordered_map<std::string,CardPlace>& places,unsigned& without) {
    std::vector<const CardPlace*> typePlace(trees.types.size(),nullptr);
    for(std::size_t i=0;i<trees.types.size()&&i<typeModels.size();++i)if(const auto it=places.find(typeModels[i]);it!=places.end())typePlace[i]=&it->second;
    std::vector<std::vector<CardInstance>> bySet;without=0;
    for(const auto& ref:trees.refs) {
        const auto* place=ref.type<typePlace.size()?typePlace[ref.type]:nullptr;
        if(!place||!(ref.scale>0)) {++without;continue;}
        CardInstance c;
        std::copy_n(ref.position,3,c.place);c.place[3]=ref.rotation[2];c.scale=ref.scale;
        c.card=static_cast<float>(place->card);c.slice=static_cast<float>(place->slice);c.set=static_cast<float>(place->set);
        if(bySet.size()<=place->set)bySet.resize(place->set+1);
        bySet[place->set].push_back(c);
    }
    std::vector<CardInstance> out;std::size_t count=0;for(const auto& s:bySet)count+=s.size();
    out.reserve(count);for(const auto& s:bySet)out.insert(out.end(),s.begin(),s.end());
    return out;
}
void LogTreeTurn(Vec3 player) {
    auto* tes=RE::TES::GetSingleton();auto* origin=RE::PlayerCharacter::GetSingleton();
    if(!tes||!origin)return;
    unsigned clockwise=0,anticlockwise=0;std::string sample;
    tes->ForEachReferenceInRange(origin,12000,[&](RE::TESObjectREFR* ref)->RE::BSContainer::ForEachResult {
        auto* base=ref?ref->GetBaseObject():nullptr;auto* root=ref?ref->Get3D():nullptr;
        if(!base||!base->Is(RE::FormType::Tree)||!root)return RE::BSContainer::ForEachResult::kContinue;
        const float z=ref->GetAngleZ(),s=std::sin(z);
        if(std::abs(s)<0.2f)return RE::BSContainer::ForEachResult::kContinue;
        const auto& m=root->world.rotate.entry;
        ++(std::abs(m[1][0]+s)<std::abs(m[1][0]-s)?clockwise:anticlockwise);
        if(sample.empty())sample=fmt::format("{:08X} at angle {:.3f} turns +X to ({:.3f}, {:.3f})",ref->GetFormID(),z,m[0][0],m[1][0]);
        return clockwise+anticlockwise>=24?RE::BSContainer::ForEachResult::kStop:RE::BSContainer::ForEachResult::kContinue;
    });
    SKSE::log::info("NMN tree cards: loaded trees near ({:.0f}, {:.0f}) turned clockwise by their angle {}, anticlockwise {} (the cards take clockwise){}",
        player.x,player.y,clockwise,anticlockwise,sample.empty()?std::string{}:"; e.g. "+sample);
}
}
