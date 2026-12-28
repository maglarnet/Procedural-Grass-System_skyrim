// SPDX-License-Identifier: GPL-3.0-only
#include "FarSource.h"
#include <Windows.h>
#include <zlib.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace NMN::Grass {
namespace {
constexpr std::uint32_t Tag(const char (&s)[5]) {
    return std::uint32_t(std::uint8_t(s[0]))|(std::uint32_t(std::uint8_t(s[1]))<<8)|(std::uint32_t(std::uint8_t(s[2]))<<16)|(std::uint32_t(std::uint8_t(s[3]))<<24);
}
constexpr std::uint32_t GRUP=Tag("GRUP"),TES4=Tag("TES4"),WRLD=Tag("WRLD"),CELL=Tag("CELL"),LAND=Tag("LAND"),LTEX=Tag("LTEX");
constexpr std::uint32_t MAST=Tag("MAST"),XXXX=Tag("XXXX"),DNAM=Tag("DNAM"),XCLC=Tag("XCLC"),XCLW=Tag("XCLW"),DATA=Tag("DATA");
constexpr std::uint32_t VHGT=Tag("VHGT"),BTXT=Tag("BTXT"),ATXT=Tag("ATXT"),VTXT=Tag("VTXT"),GNAM=Tag("GNAM"),EDID=Tag("EDID");
constexpr std::uint32_t TREE=Tag("TREE"),STAT=Tag("STAT"),REFR=Tag("REFR"),MODL=Tag("MODL"),OBND=Tag("OBND"),NAME=Tag("NAME"),XSCL=Tag("XSCL"),XESP=Tag("XESP");
constexpr std::uint32_t REGN=Tag("REGN"),WNAM=Tag("WNAM"),RPLD=Tag("RPLD");
constexpr std::uint32_t kCompressed=0x00040000;
constexpr std::uint32_t kDeleted=0x20,kPersistent=0x400,kInitiallyDisabled=0x800,kHasDistantLod=0x8000;
constexpr double kWaterLimit=4000000.0;
std::uint32_t U32(const std::uint8_t* p) {std::uint32_t v;std::memcpy(&v,p,4);return v;}
std::uint16_t U16(const std::uint8_t* p) {std::uint16_t v;std::memcpy(&v,p,2);return v;}
std::int32_t I32(const std::uint8_t* p) {std::int32_t v;std::memcpy(&v,p,4);return v;}
float F32(const std::uint8_t* p) {float v;std::memcpy(&v,p,4);return v;}
std::string Lower(std::string_view text) {
    std::string out;out.reserve(text.size());
    for(unsigned char c:text)out.push_back(c>='A'&&c<='Z'?static_cast<char>(c+32):static_cast<char>(c));
    return out;
}
using Key=std::uint64_t;
constexpr Key kNoKey=~Key{};
template<class F> bool Fields(std::span<const std::uint8_t> body,F&& visit) {
    std::size_t at=0;std::optional<std::uint32_t> extended;
    while(at<body.size()) {
        if(at+6>body.size())return false;
        const auto type=U32(body.data()+at);std::size_t size=U16(body.data()+at+4);at+=6;
        if(type==XXXX) {if(size!=4||at+4>body.size()||extended)return false;extended=U32(body.data()+at);at+=4;continue;}
        if(extended) {size=*extended;extended.reset();}
        if(at+size>body.size())return false;
        visit(type,body.subspan(at,size));at+=size;
    }
    return !extended;
}
struct WorldInfo {float defaultWater{};bool hasDefaultWater{};};
struct CellInfo {int world=-1;std::int32_t x{},y{};bool hasCoords{};float water{};bool hasXclw{};std::uint8_t flags{};};
struct Layer {std::uint8_t quadrant{};std::int8_t layer{};Key ltex=kNoKey;std::vector<std::pair<std::uint16_t,float>> alpha;};
struct LandInfo {Key cell=kNoKey;unsigned file{};float offset{};std::array<std::int8_t,FarLatticeSamples> deltas{};std::vector<Layer> layers;};
struct TreeTypeInfo {std::string editorId,model;std::int16_t bounds[6]{};bool distantLod{};};
struct TreeRefInfo {Key base=kNoKey;float position[3]{},rotation[3]{};float scale=1;std::uint8_t world{},flags{};};
bool InTreesFolder(std::string_view model) {
    std::string path(model);
    for(auto& c:path)c=c=='/'?'\\':(c>='A'&&c<='Z'?static_cast<char>(c+32):c);
    return path.rfind("trees\\",0)==0||path.find("\\trees\\")!=std::string::npos;
}
class Parser {
public:
    Parser(const FarSourceRequest& request,std::span<const std::string> names,FarSourceStats& stats,std::stop_token stop):request_(request),stats_(stats),stop_(stop) {
        for(unsigned i=0;i<names.size();++i)order_.emplace(Lower(names[i]),i);
        for(const auto& world:request.worlds) {
            const auto it=order_.find(Lower(world.owner));
            worlds_.push_back(it==order_.end()?kNoKey:(Key(it->second)<<32)|(world.local&0x00FFFFFF));
        }
        worldInfo_.resize(worlds_.size());
    }
    bool File(std::span<const std::uint8_t> bytes,unsigned index,std::string& problem) {
        file_=index;masters_.clear();
        if(bytes.size()<24||U32(bytes.data())!=TES4) {problem="no TES4 header";return false;}
        const auto headerSize=U32(bytes.data()+4);
        if(24ull+headerSize>bytes.size()) {problem="truncated TES4 header";return false;}
        const auto header=Body(bytes.data(),headerSize,U32(bytes.data()+8));
        if(!header||!Fields(*header,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type!=MAST)return;
            const auto end=std::find(value.begin(),value.end(),std::uint8_t{0});
            const auto it=order_.find(Lower(std::string_view(reinterpret_cast<const char*>(value.data()),static_cast<std::size_t>(end-value.begin()))));
            masters_.push_back(it==order_.end()?~0u:it->second);
        })) {problem="bad TES4 header";return false;}
        std::size_t at=24+headerSize;bool any=false;
        while(at<bytes.size()) {
            if(stop_.stop_requested())return true;
            if(at+24>bytes.size()||U32(bytes.data()+at)!=GRUP) {problem="top-level record outside a group at "+std::to_string(at);return false;}
            const auto size=U32(bytes.data()+at+4),label=U32(bytes.data()+at+8);
            if(size<24||at+size>bytes.size()) {problem="bad top-level group at "+std::to_string(at);return false;}
            if(label==WRLD) {
                stats_.groupBytes+=size;
                if(!Walk(bytes,at+24,at+size,-1,kNoKey,any)) {problem="malformed WRLD group near "+std::to_string(at);return false;}
            } else if(label==LTEX&&!trees_) {
                if(!Walk(bytes,at+24,at+size,-1,kNoKey,any)) {problem="malformed LTEX group near "+std::to_string(at);return false;}
            } else if(label==REGN&&regions_) {
                if(!Walk(bytes,at+24,at+size,-1,kNoKey,any)) {problem="malformed REGN group near "+std::to_string(at);return false;}
            } else if(trees_&&(label==TREE||label==STAT)) {
                if(!Walk(bytes,at+24,at+size,-1,kNoKey,any)) {problem="malformed TREE or STAT group near "+std::to_string(at);return false;}
            }
            at+=size;
        }
        if(any)++stats_.filesWithWorld;
        return true;
    }
    void Finish(FarSource& output) {
        struct Choice {const LandInfo* land{};const CellInfo* cell{};Key key{};};
        std::map<std::pair<std::int32_t,std::int32_t>,Choice> chosen;
        for(const auto& [key,land]:lands_) {
            const auto it=cells_.find(land.cell);
            if(it==cells_.end()||it->second.world<0||!it->second.hasCoords)continue;
            auto& slot=chosen[{it->second.x,it->second.y}];
            const bool better=!slot.land||it->second.world<slot.cell->world||
                (it->second.world==slot.cell->world&&(land.file>slot.land->file||(land.file==slot.land->file&&key>slot.key)));
            if(better)slot={&land,&it->second,key};
        }
        output.cells.clear();output.cells.reserve(chosen.size());
        for(const auto& [xy,choice]:chosen) {
            FarSourceCell cell;cell.x=xy.first;cell.y=xy.second;
            if(choice.cell->flags&0x02) {
                const auto& world=worldInfo_[static_cast<std::size_t>(choice.cell->world)];
                const double own=choice.cell->water;
                if(choice.cell->hasXclw&&std::isfinite(own)&&std::abs(own)<kWaterLimit) cell.water=choice.cell->water;
                else if(world.hasDefaultWater&&std::isfinite(world.defaultWater)&&std::abs(world.defaultWater)<kWaterLimit) cell.water=world.defaultWater;
                else if(request_.hasDefaultWater&&std::isfinite(request_.defaultWater)&&std::abs(request_.defaultWater)<kWaterLimit) cell.water=request_.defaultWater;
                else {++stats_.unresolvedWater;continue;}
                cell.hasWater=true;
            }
            cell.offset=choice.land->offset;cell.deltas=choice.land->deltas;
            Mask(*choice.land,xy.first,xy.second,cell.grass,cell.density,cell.mix);
            if(!cell.grass.empty())++stats_.grassCells;
            output.cells.push_back(std::move(cell));
        }
        output.worldspace=request_.worldspace;
        stats_.cells=static_cast<unsigned>(output.cells.size());stats_.lands=static_cast<unsigned>(lands_.size());stats_.ltex=static_cast<unsigned>(ltex_.size());
    }
    void ReadTrees(FarTreeStats& stats) {trees_=true;treeStats_=&stats;}
    void FinishTrees(FarTrees& output) {
        auto& s=*treeStats_;
        output={};
        std::unordered_map<Key,std::uint32_t> index;
        std::vector<std::pair<Key,const TreeRefInfo*>> refs;refs.reserve(treeRefs_.size());
        for(const auto& [key,ref]:treeRefs_)refs.emplace_back(key,&ref);
        std::sort(refs.begin(),refs.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        std::vector<Key> used;for(const auto& [key,ref]:refs)used.push_back(ref->base);
        std::sort(used.begin(),used.end());used.erase(std::unique(used.begin(),used.end()),used.end());
        for(const auto key:used) {
            const auto it=treeTypes_.find(key);if(it==treeTypes_.end())continue;
            FarTreeType type;type.key=key;type.editorId=it->second.editorId;type.model=it->second.model;type.distantLod=it->second.distantLod;
            std::copy(std::begin(it->second.bounds),std::end(it->second.bounds),type.bounds);
            index.emplace(key,static_cast<std::uint32_t>(output.types.size()));output.types.push_back(std::move(type));
        }
        output.refs.reserve(refs.size());
        for(const auto& [key,ref]:refs) {
            const auto it=index.find(ref->base);if(it==index.end())continue;
            FarTreeRef out;out.key=key;out.type=it->second;out.scale=ref->scale;out.world=ref->world;out.flags=ref->flags;
            std::copy(std::begin(ref->position),std::end(ref->position),out.position);std::copy(std::begin(ref->rotation),std::end(ref->rotation),out.rotation);
            ++output.types[it->second].refs;
            s.persistent+=(out.flags&FarTreeRef::kPersistent)?1u:0u;s.parented+=(out.flags&FarTreeRef::kEnableParent)?1u:0u;
            output.refs.push_back(out);
        }
        s.treeForms=static_cast<unsigned>(treeTypes_.size());s.types=static_cast<unsigned>(output.types.size());s.refs=static_cast<unsigned>(output.refs.size());
        s.staticForms=static_cast<unsigned>(treeStatics_.size());s.staticRefs=static_cast<unsigned>(staticRefs_.size());
    }
    std::vector<FarLandTexture> LandTextures() const {
        std::vector<FarLandTexture> out;out.reserve(ltex_.size());
        for(const auto& [key,grows]:ltex_) {const auto it=names_.find(key);out.push_back({key,it==names_.end()?std::string{}:it->second,grows});}
        std::sort(out.begin(),out.end(),[](const FarLandTexture& a,const FarLandTexture& b){return a.key<b.key;});
        stats_.ltex=static_cast<unsigned>(out.size());
        return out;
    }
    void ReadRegions() {regions_=true;}
    std::vector<FarRegion> Regions() const {
        std::vector<FarRegion> out;out.reserve(regionRecords_.size());
        for(const auto& [key,region]:regionRecords_)out.push_back(region);
        std::sort(out.begin(),out.end(),[](const FarRegion& a,const FarRegion& b){return a.key<b.key;});
        return out;
    }
private:
    std::optional<std::span<const std::uint8_t>> Body(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags) {
        const std::span<const std::uint8_t> raw(record+24,size);
        if(!(flags&kCompressed))return raw;
        if(raw.size()<4)return {};
        const auto expected=U32(raw.data());
        if(expected>32u*1024*1024)return {};
        scratch_.resize(expected);uLongf length=expected;
        if(uncompress(scratch_.data(),&length,raw.data()+4,static_cast<uLong>(raw.size()-4))!=Z_OK||length!=expected)return {};
        return std::span<const std::uint8_t>(scratch_.data(),expected);
    }
    Key Canonical(std::uint32_t formID) const {
        const auto slot=formID>>24;
        const unsigned owner=slot<masters_.size()?masters_[slot]:slot==masters_.size()?file_:~0u;
        return owner==~0u?kNoKey:(Key(owner)<<32)|(formID&0x00FFFFFF);
    }
    int WorldIndex(Key key) const {
        if(key==kNoKey)return -1;
        for(std::size_t i=0;i<worlds_.size();++i)if(worlds_[i]==key)return static_cast<int>(i);
        return -1;
    }
    bool Walk(std::span<const std::uint8_t> bytes,std::size_t at,std::size_t end,int world,Key cell,bool& any) {
        unsigned count=0;
        while(at<end) {
            if((++count&4095)==0&&stop_.stop_requested())return true;
            if(at+24>end)return false;
            const auto type=U32(bytes.data()+at),size=U32(bytes.data()+at+4);
            if(type==GRUP) {
                if(size<24||at+size>end)return false;
                const auto label=U32(bytes.data()+at+8);const auto groupType=I32(bytes.data()+at+12);
                bool ok=true;
                if(groupType==1) {
                    const int index=WorldIndex(Canonical(label));
                    if(index>=0) {any=true;ok=Walk(bytes,at+24,at+size,index,kNoKey,any);}
                } else if(world>=0&&(groupType==4||groupType==5)) ok=Walk(bytes,at+24,at+size,world,kNoKey,any);
                else if(world>=0&&groupType==6) ok=Walk(bytes,at+24,at+size,world,Canonical(label),any);
                else if(world>=0&&cell!=kNoKey&&(groupType==8||groupType==9||groupType==10)) ok=Walk(bytes,at+24,at+size,world,cell,any);
                if(!ok)return false;
                at+=size;continue;
            }
            if(at+24ull+size>end)return false;
            const auto flags=U32(bytes.data()+at+8),formID=U32(bytes.data()+at+12);
            if(trees_) {
                if(type==TREE) TreeRecord(bytes.data()+at,size,flags,formID);
                else if(type==STAT) StaticRecord(bytes.data()+at,size,flags,formID);
                else if(type==REFR&&world>=0&&cell!=kNoKey) Reference(bytes.data()+at,size,flags,formID,world);
            }
            else if(type==REGN) Region(bytes.data()+at,size,flags,formID);
            else if(type==WRLD) World(bytes.data()+at,size,flags,formID);
            else if(type==LTEX) Texture(bytes.data()+at,size,flags,formID);
            else if(type==CELL&&world>=0) Cell(bytes.data()+at,size,flags,formID,world);
            else if(type==LAND&&world>=0&&cell!=kNoKey) Land(bytes.data()+at,size,flags,formID,cell);
            at+=24ull+size;
        }
        return at==end;
    }
    void World(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID) {
        const int index=WorldIndex(Canonical(formID));if(index<0)return;
        const auto body=Body(record,size,flags);if(!body) {++stats_.badRecords;return;}
        auto& info=worldInfo_[static_cast<std::size_t>(index)];
        Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==DNAM&&value.size()>=8) {info.defaultWater=F32(value.data()+4);info.hasDefaultWater=true;}
        });
    }
    void Texture(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        const auto body=Body(record,size,flags);if(!body) {++stats_.badRecords;return;}
        bool grows=false;std::string name;
        Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==GNAM&&value.size()==4&&U32(value.data())!=0)grows=true;
            else if(type==EDID&&!value.empty()) {
                const auto end=std::find(value.begin(),value.end(),std::uint8_t{0});
                name.assign(reinterpret_cast<const char*>(value.data()),static_cast<std::size_t>(end-value.begin()));
            }
        });
        ltex_[key]=grows;
        if(!name.empty())names_[key]=std::move(name);
    }
    void Region(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        if(flags&kDeleted) {regionRecords_.erase(key);return;}
        const auto body=Body(record,size,flags);if(!body) {++stats_.badRecords;return;}
        FarRegion region;region.key=key;
        const bool ok=Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==EDID)region.editorId=ZString(value);
            else if(type==WNAM&&value.size()==4)region.world=Canonical(U32(value.data()));
            else if(type==RPLD&&value.size()>=24&&value.size()%8==0) {
                AreaOutline outline(value.size()/4);
                for(std::size_t i=0;i<outline.size();++i)outline[i]=F32(value.data()+4*i);
                region.outlines.push_back(std::move(outline));
            }
        });
        if(!ok) {++stats_.badRecords;return;}
        regionRecords_[key]=std::move(region);
    }
    void Cell(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID,int world) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        const auto body=Body(record,size,flags);if(!body) {++stats_.badRecords;return;}
        CellInfo info;info.world=world;
        const bool ok=Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==XCLC&&value.size()>=8) {info.x=I32(value.data());info.y=I32(value.data()+4);info.hasCoords=true;}
            else if(type==XCLW&&value.size()==4) {info.water=F32(value.data());info.hasXclw=true;}
            else if(type==DATA&&!value.empty()) info.flags=value[0];
        });
        if(!ok) {++stats_.badRecords;return;}
        if(info.hasCoords)cells_[key]=info;
    }
    void Land(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID,Key cell) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        const auto body=Body(record,size,flags);if(!body) {++stats_.badRecords;return;}
        LandInfo land;land.cell=cell;land.file=file_;
        bool heights=false,valid=true;Layer* current=nullptr;
        const bool ok=Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==VHGT) {
                if(value.size()<4+FarLatticeSamples) {valid=false;return;}
                land.offset=F32(value.data());std::memcpy(land.deltas.data(),value.data()+4,FarLatticeSamples);heights=true;
            } else if(type==BTXT||type==ATXT) {
                if(value.size()!=8||value[4]>3) {valid=false;current=nullptr;return;}
                Layer layer;layer.quadrant=value[4];layer.ltex=U32(value.data())==0?kNoKey:Canonical(U32(value.data()));
                if(type==BTXT) {layer.layer=-1;land.layers.push_back(std::move(layer));current=nullptr;return;}
                const auto index=U16(value.data()+6);
                if(index>5) {valid=false;current=nullptr;return;}
                layer.layer=static_cast<std::int8_t>(index);land.layers.push_back(std::move(layer));current=&land.layers.back();
            } else if(type==VTXT) {
                if(!current||value.size()%8) {valid=false;return;}
                for(std::size_t at=0;at<value.size();at+=8) {
                    const auto position=U16(value.data()+at);const auto opacity=F32(value.data()+at+4);
                    if(position>=FarGrassQuadrantSide*FarGrassQuadrantSide||!std::isfinite(opacity)||opacity<0||opacity>1) {valid=false;return;}
                    current->alpha.emplace_back(position,opacity);
                }
            }
        });
        if(!ok||!valid||!heights) {++stats_.badRecords;return;}
        auto [it,inserted]=lands_.insert_or_assign(key,std::move(land));
        if(!inserted)++stats_.landsReplaced;
    }
    static std::string ZString(std::span<const std::uint8_t> value) {
        const auto end=std::find(value.begin(),value.end(),std::uint8_t{0});
        return std::string(reinterpret_cast<const char*>(value.data()),static_cast<std::size_t>(end-value.begin()));
    }
    void TreeRecord(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        if(flags&kDeleted) {treeTypes_.erase(key);return;}
        const auto body=Body(record,size,flags);if(!body) {++treeStats_->badRecords;return;}
        TreeTypeInfo info;info.distantLod=(flags&kHasDistantLod)!=0;
        if(const auto it=treeTypes_.find(key);it!=treeTypes_.end()) {info.editorId=it->second.editorId;std::copy(std::begin(it->second.bounds),std::end(it->second.bounds),info.bounds);}
        const bool ok=Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==EDID)info.editorId=ZString(value);
            else if(type==MODL)info.model=ZString(value);
            else if(type==OBND&&value.size()==12)for(unsigned i=0;i<6;++i)info.bounds[i]=static_cast<std::int16_t>(U16(value.data()+2*i));
        });
        if(!ok) {++treeStats_->badRecords;return;}
        treeTypes_[key]=std::move(info);
    }
    void StaticRecord(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        if(flags&kDeleted) {treeStatics_.erase(key);return;}
        const auto body=Body(record,size,flags);if(!body) {++treeStats_->badRecords;return;}
        std::string model;
        if(!Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value){if(type==MODL)model=ZString(value);})) {++treeStats_->badRecords;return;}
        if(InTreesFolder(model))treeStatics_.insert(key);else treeStatics_.erase(key);
    }
    void Reference(const std::uint8_t* record,std::uint32_t size,std::uint32_t flags,std::uint32_t formID,int world) {
        const auto key=Canonical(formID);if(key==kNoKey)return;
        auto drop=[&](unsigned* counter) {
            const bool tree=treeRefs_.erase(key)>0;staticRefs_.erase(key);
            if(tree&&counter)++*counter;
        };
        if(flags&kDeleted) {drop(&treeStats_->deleted);return;}
        const auto body=Body(record,size,flags);if(!body) {++treeStats_->badRecords;return;}
        TreeRefInfo ref;ref.world=static_cast<std::uint8_t>(world);
        bool placed=false,parent=false;
        const bool ok=Fields(*body,[&](std::uint32_t type,std::span<const std::uint8_t> value) {
            if(type==NAME&&value.size()==4)ref.base=Canonical(U32(value.data()));
            else if(type==DATA&&value.size()==24) {for(unsigned i=0;i<3;++i) {ref.position[i]=F32(value.data()+4*i);ref.rotation[i]=F32(value.data()+12+4*i);}placed=true;}
            else if(type==XSCL&&value.size()==4)ref.scale=F32(value.data());
            else if(type==XESP&&value.size()>=4)parent=true;
        });
        if(!ok||!placed) {
            if(treeTypes_.count(ref.base))++treeStats_->badRecords;
            return;
        }
        const bool tree=treeTypes_.count(ref.base)>0,stat=treeStatics_.count(ref.base)>0;
        if(!tree&&!stat) {drop(&treeStats_->changedBase);return;}
        if(flags&kInitiallyDisabled) {drop(nullptr);if(tree)++treeStats_->disabled;return;}
        if(stat) {treeRefs_.erase(key);staticRefs_.insert(key);return;}
        staticRefs_.erase(key);
        if(!std::isfinite(ref.scale)||ref.scale<=0)ref.scale=1;
        ref.flags=static_cast<std::uint8_t>(((flags&kPersistent)?FarTreeRef::kPersistent:0)|(parent?FarTreeRef::kEnableParent:0));
        auto [it,inserted]=treeRefs_.insert_or_assign(key,ref);
        if(!inserted)++treeStats_->overridden;
    }
    double Density(Key key) {
        if(key==kNoKey||(key&0x00FFFFFF)==0)return 0;
        const auto it=ltex_.find(key);
        if(it==ltex_.end()) {++stats_.missingLtex;return 0;}
        if(const auto rule=request_.groundDensity.find(key);rule!=request_.groundDensity.end())return std::clamp(static_cast<double>(rule->second),0.0,1.0);
        return it->second?1.0:0.0;
    }
    std::uint8_t Mix(Key key) const {
        if(request_.groundMix.empty())return 0;
        const auto it=request_.groundMix.find(key);return it==request_.groundMix.end()?0:it->second;
    }
    const FarAreaRules* AreaRule(Key key,std::uint64_t held) const {
        for(auto bits=held;bits;bits&=bits-1) {
            const auto s=static_cast<std::size_t>(std::countr_zero(bits));
            if(s<request_.areas.size()&&request_.areas[s].density.contains(key))return &request_.areas[s];
        }
        return nullptr;
    }
    double AreaDensity(const FarAreaRules& area,Key key) const {
        if(key==kNoKey||(key&0x00FFFFFF)==0||!ltex_.contains(key))return 0;
        return std::clamp(static_cast<double>(area.density.at(key)),0.0,1.0);
    }
    static std::uint8_t AreaMix(const FarAreaRules& area,Key key) {const auto it=area.mix.find(key);return it==area.mix.end()?0:it->second;}
    void Mask(const LandInfo& land,std::int32_t cellX,std::int32_t cellY,std::vector<std::uint8_t>& out,std::vector<std::uint8_t>& densityOut,std::vector<std::uint8_t>& mixOut) {
        constexpr unsigned side=FarGrassQuadrantSide*FarGrassQuadrantSide;
        std::array<std::uint8_t,FarGrassSamples> bytes{},densityBytes{},mixBytes{};bool any=false,thinned=false,mixed=false;
        densityBytes.fill(255);
        const WorldAreas* areas=request_.areaShapes&&!request_.areas.empty()?request_.areaShapes.get():nullptr;
        const std::uint64_t sections=areas?(request_.areas.size()>=64?~std::uint64_t{}:(std::uint64_t{1}<<request_.areas.size())-1):0;
        std::uint64_t cellHeld=0;bool perVertex=false;
        if(areas)for(unsigned s=0;s<areas->sections.size()&&s<request_.areas.size();++s)if(const auto& shape=areas->sections[s]) {
            const int standing=shape->CellStanding(cellX,cellY);
            if(standing<0)perVertex=true;else if(standing==1)cellHeld|=std::uint64_t{1}<<s;
        }
        for(std::uint8_t q=0;q<4;++q) {
            double ownBase=0;std::uint8_t ownBaseMix=0;Key baseKey=kNoKey;
            std::array<const Layer*,6> slots{};
            for(const auto& layer:land.layers) {
                if(layer.quadrant!=q)continue;
                if(layer.layer<0) {ownBase=Density(layer.ltex);ownBaseMix=Mix(layer.ltex);baseKey=layer.ltex;}
                else slots[static_cast<std::size_t>(layer.layer)]=&layer;
            }
            std::array<double,6> ownDensity{};std::array<std::uint8_t,6> ownMixes{};std::array<std::array<double,side>,6> alpha{};
            for(unsigned i=0;i<6;++i)if(slots[i]) {
                ownDensity[i]=Density(slots[i]->ltex);ownMixes[i]=Mix(slots[i]->ltex);
                for(const auto& [position,opacity]:slots[i]->alpha)alpha[i][position]=opacity;
            }
            double base=0;std::uint8_t baseMix=0;std::array<double,6> density{};std::array<std::uint8_t,6> mixes{};bool anyMix=false;
            std::uint64_t ruled=~std::uint64_t{};
            for(unsigned v=0;v<side;++v) {
                std::uint64_t held=cellHeld;
                if(perVertex) {
                    const float x=static_cast<float>(cellX)*4096.0f+static_cast<float>((q&1)*16+v%FarGrassQuadrantSide)*128.0f;
                    const float y=static_cast<float>(cellY)*4096.0f+static_cast<float>((q>>1)*16+v/FarGrassQuadrantSide)*128.0f;
                    held=AreasAt(areas,x,y)&sections;
                }
                if(held!=ruled) {
                    ruled=held;base=ownBase;baseMix=ownBaseMix;density=ownDensity;mixes=ownMixes;
                    if(held) {
                        if(const auto* area=AreaRule(baseKey,held)) {base=AreaDensity(*area,baseKey);baseMix=AreaMix(*area,baseKey);}
                        for(unsigned i=0;i<6;++i)if(slots[i])if(const auto* area=AreaRule(slots[i]->ltex,held)) {density[i]=AreaDensity(*area,slots[i]->ltex);mixes[i]=AreaMix(*area,slots[i]->ltex);}
                    }
                    anyMix=baseMix!=0;
                    for(unsigned i=0;i<6;++i)if(slots[i])anyMix=anyMix||mixes[i]!=0;
                }
                double covered=base>0?1.0:0.0,dense=base;
                for(unsigned i=0;i<6;++i)if(slots[i]) {const double a=alpha[i][v];covered=covered*(1.0-a)+(density[i]>0?a:0.0);dense=dense*(1.0-a)+a*density[i];}
                if(anyMix) {
                    double share[7]{1.0};
                    for(unsigned i=0;i<6;++i)if(slots[i]) {const double a=alpha[i][v];for(unsigned k=0;k<=i;++k)share[k]*=1.0-a;share[i+1]=a;}
                    double best=share[0]*base;std::uint8_t chosen=baseMix;
                    for(unsigned i=0;i<6;++i)if(slots[i]&&share[i+1]*density[i]>best) {best=share[i+1]*density[i];chosen=mixes[i];}
                    mixBytes[q*side+v]=chosen;mixed=mixed||chosen!=0;
                }
                const auto value=static_cast<std::uint8_t>(std::clamp(std::nearbyint(covered*255.0),0.0,255.0));
                bytes[q*side+v]=value;any=any||value!=0;
                if(covered>1e-9) {
                    const auto d=static_cast<std::uint8_t>(std::clamp(std::nearbyint(dense/covered*255.0),0.0,255.0));
                    densityBytes[q*side+v]=d;thinned=thinned||d<255;
                }
            }
        }
        if(any)out.assign(bytes.begin(),bytes.end());else out.clear();
        if(any&&thinned)densityOut.assign(densityBytes.begin(),densityBytes.end());else densityOut.clear();
        if(any&&mixed)mixOut.assign(mixBytes.begin(),mixBytes.end());else mixOut.clear();
    }
    const FarSourceRequest& request_;
    FarSourceStats& stats_;
    std::stop_token stop_;
    std::unordered_map<std::string,unsigned> order_;
    std::vector<Key> worlds_;
    std::vector<WorldInfo> worldInfo_;
    std::unordered_map<Key,CellInfo> cells_;
    std::unordered_map<Key,LandInfo> lands_;
    std::unordered_map<Key,bool> ltex_;
    std::unordered_map<Key,std::string> names_;
    bool regions_{};std::unordered_map<Key,FarRegion> regionRecords_;
    bool trees_{};FarTreeStats* treeStats_{};
    std::unordered_map<Key,TreeTypeInfo> treeTypes_;std::unordered_map<Key,TreeRefInfo> treeRefs_;
    std::unordered_set<Key> treeStatics_,staticRefs_;
    unsigned file_{};
    std::vector<unsigned> masters_;
    std::vector<std::uint8_t> scratch_;
};
class MappedFile {
public:
    ~MappedFile() {if(view_)UnmapViewOfFile(view_);if(mapping_)CloseHandle(mapping_);if(file_!=INVALID_HANDLE_VALUE)CloseHandle(file_);}
    bool Open(const std::filesystem::path& path) {
        file_=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(file_==INVALID_HANDLE_VALUE)return false;
        LARGE_INTEGER size{};if(!GetFileSizeEx(file_,&size)||size.QuadPart<=0)return false;
        size_=static_cast<std::size_t>(size.QuadPart);
        mapping_=CreateFileMappingW(file_,nullptr,PAGE_READONLY,0,0,nullptr);if(!mapping_)return false;
        view_=static_cast<const std::uint8_t*>(MapViewOfFile(mapping_,FILE_MAP_READ,0,0,0));
        return view_!=nullptr;
    }
    std::span<const std::uint8_t> Bytes() const {return {view_,size_};}
private:
    HANDLE file_=INVALID_HANDLE_VALUE,mapping_=nullptr;const std::uint8_t* view_{};std::size_t size_{};
};
template<class Next> bool Build(std::span<const std::string> names,const FarSourceRequest& request,std::stop_token stop,
    FarSource& output,FarSourceStats& stats,std::string& error,Next&& next) {
    const auto started=std::chrono::steady_clock::now();
    stats={};error.clear();
    if(request.worlds.empty()) {error="no worldspace requested";return false;}
    Parser parser(request,names,stats,stop);
    for(unsigned i=0;i<names.size();++i) {
        if(stop.stop_requested())return false;
        std::string problem;
        if(!next(i,parser,problem)) {
            ++stats.skippedFiles;
            if(stats.firstSkipped.empty())stats.firstSkipped=names[i]+": "+problem;
        }
        ++stats.files;
    }
    if(stop.stop_requested())return false;
    FarSource built;parser.Finish(built);built.mixes=request.mixes;built.patches=request.patches;
    stats.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    if(built.cells.empty()) {error="no LAND cells for this worldspace in the load order";return false;}
    output=std::move(built);return true;
}
}
const FarSourceCell* FarSource::Find(std::int32_t x,std::int32_t y) const {
    const auto it=std::lower_bound(cells.begin(),cells.end(),std::pair{x,y},[](const FarSourceCell& c,const auto& key){return std::pair{c.x,c.y}<key;});
    return it!=cells.end()&&it->x==x&&it->y==y?&*it:nullptr;
}
FarTerrainCache FarSource::Region(float centerX,float centerY,float radius) const {
    FarTerrainCache region;region.worldspace=worldspace;region.mixes=mixes;region.patches=patches;
    for(const auto& source:cells) {
        const float x0=source.x*4096.0f,y0=source.y*4096.0f;
        const float dx=std::max({x0-centerX,0.0f,centerX-(x0+4096)}),dy=std::max({y0-centerY,0.0f,centerY-(y0+4096)});
        if(dx*dx+dy*dy>radius*radius)continue;
        FarTerrainCell cell;cell.x=source.x;cell.y=source.y;cell.waterHeight=source.hasWater?source.water:0.0f;cell.hasWater=source.hasWater;
        int rowStart=0;
        for(unsigned y=0;y<FarLatticeSide;++y) {
            rowStart+=source.deltas[y*FarLatticeSide];int value=rowStart;
            cell.heights[y*FarLatticeSide]=static_cast<float>((static_cast<double>(source.offset)+value)*8.0);
            for(unsigned x=1;x<FarLatticeSide;++x) {
                value+=source.deltas[y*FarLatticeSide+x];
                cell.heights[y*FarLatticeSide+x]=static_cast<float>((static_cast<double>(source.offset)+value)*8.0);
            }
        }
        if(!source.grass.empty())std::copy(source.grass.begin(),source.grass.end(),cell.grassWeight.begin());
        if(!source.density.empty())std::copy(source.density.begin(),source.density.end(),cell.grassDensity.begin());
        cell.mix=source.mix;
        region.cells.push_back(std::move(cell));
    }
    return region;
}
std::size_t FarSource::Bytes() const {
    std::size_t total=cells.capacity()*sizeof(FarSourceCell);
    for(const auto& cell:cells)total+=cell.grass.capacity()+cell.density.capacity()+cell.mix.capacity();
    return total;
}
bool BuildFarSource(const FarSourceRequest& request,std::stop_token stop,FarSource& output,FarSourceStats& stats,std::string& error) {
    std::vector<std::string> names;names.reserve(request.files.size());
    for(const auto& file:request.files)names.push_back(file.name);
    return Build(names,request,stop,output,stats,error,[&](unsigned i,Parser& parser,std::string& problem) {
        MappedFile mapped;
        if(!mapped.Open(request.files[i].path)) {problem="could not open";return false;}
        return parser.File(mapped.Bytes(),i,problem);
    });
}
bool BuildFarSourceFromMemory(std::span<const FarPluginBytes> plugins,const FarSourceRequest& request,std::stop_token stop,
    FarSource& output,FarSourceStats& stats,std::string& error) {
    std::vector<std::string> names;names.reserve(plugins.size());
    for(const auto& plugin:plugins)names.push_back(plugin.name);
    return Build(names,request,stop,output,stats,error,[&](unsigned i,Parser& parser,std::string& problem) {return parser.File(plugins[i].bytes,i,problem);});
}
namespace {
template<class Next> bool ReadTextures(std::span<const std::string> names,std::stop_token stop,std::vector<FarLandTexture>& output,FarSourceStats& stats,std::vector<FarRegion>* regions,Next&& next) {
    const auto started=std::chrono::steady_clock::now();
    stats={};
    const FarSourceRequest none;
    Parser parser(none,names,stats,stop);
    if(regions)parser.ReadRegions();
    for(unsigned i=0;i<names.size();++i) {
        if(stop.stop_requested())return false;
        std::string problem;
        if(!next(i,parser,problem)) {++stats.skippedFiles;if(stats.firstSkipped.empty())stats.firstSkipped=names[i]+": "+problem;}
        ++stats.files;
    }
    output=parser.LandTextures();
    if(regions)*regions=parser.Regions();
    stats.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    return true;
}
}
bool ReadFarLandTextures(std::span<const FarPluginFile> files,std::stop_token stop,std::vector<FarLandTexture>& output,FarSourceStats& stats,std::vector<FarRegion>* regions) {
    std::vector<std::string> names;names.reserve(files.size());
    for(const auto& file:files)names.push_back(file.name);
    return ReadTextures(names,stop,output,stats,regions,[&](unsigned i,Parser& parser,std::string& problem) {
        MappedFile mapped;
        if(!mapped.Open(files[i].path)) {problem="could not open";return false;}
        return parser.File(mapped.Bytes(),i,problem);
    });
}
bool ReadFarLandTexturesFromMemory(std::span<const FarPluginBytes> plugins,std::stop_token stop,std::vector<FarLandTexture>& output,FarSourceStats& stats,std::vector<FarRegion>* regions) {
    std::vector<std::string> names;names.reserve(plugins.size());
    for(const auto& plugin:plugins)names.push_back(plugin.name);
    return ReadTextures(names,stop,output,stats,regions,[&](unsigned i,Parser& parser,std::string& problem) {return parser.File(plugins[i].bytes,i,problem);});
}
namespace {
template<class Next> bool ReadTrees(std::span<const std::string> names,const FarSourceRequest& request,std::stop_token stop,FarTrees& output,FarTreeStats& stats,std::string& error,Next&& next) {
    const auto started=std::chrono::steady_clock::now();
    stats={};error.clear();
    if(request.worlds.empty()) {error="no worldspace requested";return false;}
    FarSourceStats terrain;Parser parser(request,names,terrain,stop);parser.ReadTrees(stats);
    for(unsigned i=0;i<names.size();++i) {
        if(stop.stop_requested())return false;
        std::string problem;
        if(!next(i,parser,problem)) {++stats.skippedFiles;if(stats.firstSkipped.empty())stats.firstSkipped=names[i]+": "+problem;}
        ++stats.files;
    }
    if(stop.stop_requested())return false;
    FarTrees built;parser.FinishTrees(built);
    stats.milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();
    output=std::move(built);return true;
}
}
bool ReadFarTrees(const FarSourceRequest& request,std::stop_token stop,FarTrees& output,FarTreeStats& stats,std::string& error) {
    std::vector<std::string> names;names.reserve(request.files.size());
    for(const auto& file:request.files)names.push_back(file.name);
    return ReadTrees(names,request,stop,output,stats,error,[&](unsigned i,Parser& parser,std::string& problem) {
        MappedFile mapped;
        if(!mapped.Open(request.files[i].path)) {problem="could not open";return false;}
        return parser.File(mapped.Bytes(),i,problem);
    });
}
bool ReadFarTreesFromMemory(std::span<const FarPluginBytes> plugins,const FarSourceRequest& request,std::stop_token stop,
    FarTrees& output,FarTreeStats& stats,std::string& error) {
    std::vector<std::string> names;names.reserve(plugins.size());
    for(const auto& plugin:plugins)names.push_back(plugin.name);
    return ReadTrees(names,request,stop,output,stats,error,[&](unsigned i,Parser& parser,std::string& problem) {return parser.File(plugins[i].bytes,i,problem);});
}
}
