// SPDX-License-Identifier: GPL-3.0-only
#include "FarSource.h"
#include "FarPlacement.h"
#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace NMN::Grass;
namespace {
using Bytes=std::vector<std::uint8_t>;
void Require(bool ok,const std::string& message) {if(!ok)throw std::runtime_error(message);}
void Put32(Bytes& b,std::uint32_t v) {for(unsigned i=0;i<4;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}
void Put16(Bytes& b,std::uint16_t v) {b.push_back(static_cast<std::uint8_t>(v));b.push_back(static_cast<std::uint8_t>(v>>8));}
void PutF(Bytes& b,float v) {std::uint32_t u;std::memcpy(&u,&v,4);Put32(b,u);}
std::uint32_t Tag(const char* s) {return std::uint32_t(std::uint8_t(s[0]))|(std::uint32_t(std::uint8_t(s[1]))<<8)|(std::uint32_t(std::uint8_t(s[2]))<<16)|(std::uint32_t(std::uint8_t(s[3]))<<24);}
Bytes Sub(const char* tag,const Bytes& data) {Bytes b;Put32(b,Tag(tag));Put16(b,static_cast<std::uint16_t>(data.size()));b.insert(b.end(),data.begin(),data.end());return b;}
Bytes Cat(std::initializer_list<Bytes> parts) {Bytes b;for(const auto& p:parts)b.insert(b.end(),p.begin(),p.end());return b;}
Bytes Record(const char* tag,std::uint32_t formID,const Bytes& body,bool compress=false) {
    Bytes data=body;std::uint32_t flags=0;
    if(compress) {
        uLongf length=compressBound(static_cast<uLong>(body.size()));Bytes packed(length);
        Require(compress2(packed.data(),&length,body.data(),static_cast<uLong>(body.size()),6)==Z_OK,"test zlib");
        packed.resize(length);data.clear();Put32(data,static_cast<std::uint32_t>(body.size()));data.insert(data.end(),packed.begin(),packed.end());flags=0x00040000;
    }
    Bytes b;Put32(b,Tag(tag));Put32(b,static_cast<std::uint32_t>(data.size()));Put32(b,flags);Put32(b,formID);Put32(b,0);Put16(b,44);Put16(b,0);
    b.insert(b.end(),data.begin(),data.end());return b;
}
Bytes Group(std::uint32_t label,std::int32_t type,std::initializer_list<Bytes> children) {
    Bytes inner=Cat(children);Bytes b;Put32(b,Tag("GRUP"));Put32(b,static_cast<std::uint32_t>(inner.size()+24));Put32(b,label);Put32(b,static_cast<std::uint32_t>(type));
    for(unsigned i=0;i<8;++i)b.push_back(0);
    b.insert(b.end(),inner.begin(),inner.end());return b;
}
Bytes Header(std::initializer_list<const char*> masters) {
    Bytes body=Sub("HEDR",[]{Bytes h;PutF(h,1.7f);Put32(h,0);Put32(h,0x800);return h;}());
    for(const char* m:masters) {Bytes name(m,m+std::strlen(m));name.push_back(0);body=Cat({body,Sub("MAST",name),Sub("DATA",Bytes(8,0))});}
    return Record("TES4",0,body);
}
Bytes Texture(std::uint32_t id,bool grows) {return Record("LTEX",id,grows?Sub("GNAM",[]{Bytes g;Put32(g,0x00000777);return g;}()):Sub("EDID",Bytes{'t',0}));}
Bytes Worldspace(std::uint32_t id,float water) {Bytes d;PutF(d,-2048);PutF(d,water);return Record("WRLD",id,Cat({Sub("EDID",Bytes{'w',0}),Sub("DNAM",d)}));}
Bytes CellRecord(std::uint32_t id,std::int32_t x,std::int32_t y,std::uint8_t flags,const float* water=nullptr) {
    Bytes xy;Put32(xy,static_cast<std::uint32_t>(x));Put32(xy,static_cast<std::uint32_t>(y));Put32(xy,0);
    Bytes body=Cat({Sub("DATA",Bytes{flags,0}),Sub("XCLC",xy)});
    if(water) {Bytes w;PutF(w,*water);body=Cat({body,Sub("XCLW",w)});}
    return Record("CELL",id,body,true);
}
Bytes Heights(float offset,std::int8_t first,std::int8_t second) {
    Bytes v;PutF(v,offset);Bytes deltas(FarLatticeSamples,0);deltas[0]=static_cast<std::uint8_t>(first);deltas[1]=static_cast<std::uint8_t>(second);
    v.insert(v.end(),deltas.begin(),deltas.end());v.push_back(0);v.push_back(0);v.push_back(0);return Sub("VHGT",v);
}
Bytes Base(std::uint32_t ltex,std::uint8_t quadrant) {Bytes b;Put32(b,ltex);b.push_back(quadrant);b.push_back(0);Put16(b,0xFFFF);return Sub("BTXT",b);}
Bytes Alpha(std::uint32_t ltex,std::uint8_t quadrant,std::uint16_t layer,std::uint16_t position,float opacity) {
    Bytes a;Put32(a,ltex);a.push_back(quadrant);a.push_back(0);Put16(a,layer);
    Bytes v;Put16(v,position);Put16(v,0);PutF(v,opacity);
    return Cat({Sub("ATXT",a),Sub("VTXT",v)});
}
Bytes CellWithLand(const Bytes& cell,std::uint32_t cellID,const Bytes& land) {
    return Group(0,4,{Group(0,5,{cell,Group(cellID,6,{Group(cellID,9,{land})})})});
}
float Height(const FarTerrainCache& cache,float x,float y) {const auto s=cache.Sample(x,y);Require(s.has_value(),"sample");return s->height;}
Bytes Flagged(Bytes record,std::uint32_t flags) {for(unsigned i=0;i<4;++i)record[8+i]|=static_cast<std::uint8_t>(flags>>(i*8));return record;}
Bytes Text(const char* s) {Bytes b(s,s+std::strlen(s));b.push_back(0);return b;}
Bytes TreeForm(std::uint32_t id,const char* editorId,const char* model,std::int16_t top) {
    Bytes bounds;for(std::int16_t v:{std::int16_t(-100),std::int16_t(-100),std::int16_t(0),std::int16_t(100),std::int16_t(100),top})Put16(bounds,static_cast<std::uint16_t>(v));
    Bytes body=editorId?Sub("EDID",Text(editorId)):Bytes{};
    return Record("TREE",id,Cat({body,Sub("OBND",bounds),Sub("MODL",Text(model))}));
}
Bytes StaticForm(std::uint32_t id,const char* model) {return Record("STAT",id,Cat({Sub("EDID",Text("s")),Sub("MODL",Text(model))}));}
Bytes Placed(std::uint32_t id,std::uint32_t base,float x,float y,float z,float turn=0,float scale=0,bool parent=false) {
    Bytes name;Put32(name,base);Bytes data;for(float v:{x,y,z,0.0f,0.0f,turn})PutF(data,v);
    Bytes body=Cat({Sub("NAME",name),Sub("DATA",data)});
    if(scale>0) {Bytes s;PutF(s,scale);body=Cat({body,Sub("XSCL",s)});}
    if(parent) {Bytes p;Put32(p,0x14);Put32(p,0);body=Cat({body,Sub("XESP",p)});}
    return Record("REFR",id,body);
}
Bytes CellRefs(std::uint32_t cellID,std::initializer_list<Bytes> refs) {
    return Group(0,4,{Group(0,5,{CellRecord(cellID,0,0,0),Group(cellID,6,{Group(cellID,9,refs)})})});
}
void CheckFarTrees(const Bytes& broken) {
    constexpr std::uint32_t world=0x3c,other=0x99,pine=0x400,shrub=0x401,stump=0x410,rock=0x411,cell=0x200,persistentCell=0x250;
    const Bytes base=Cat({Header({}),
        Group(Tag("STAT"),0,{StaticForm(stump,"Landscape\\Trees\\TreeStump01.nif"),StaticForm(rock,"Landscape\\Rocks\\Rock01.nif")}),
        Group(Tag("TREE"),0,{Flagged(TreeForm(pine,"TreePine","Landscape\\Trees\\TreePine01.nif",900),0x8000),TreeForm(shrub,"Shrub","Landscape\\Plants\\Shrub.nif",80)}),
        Group(Tag("WRLD"),0,{
            Worldspace(world,-100),
            Group(world,1,{
                Record("CELL",persistentCell,Sub("DATA",Bytes{0,0})),
                Group(persistentCell,6,{Group(persistentCell,8,{Flagged(Placed(0x600,pine,-9000,0,10),0x400)})}),
                CellRefs(cell,{
                    Placed(0x500,pine,100,200,300,1.5f,1.2f),Placed(0x501,shrub,0,0,0),Placed(0x502,pine,1,1,1),Placed(0x503,pine,2,2,2),
                    Placed(0x504,pine,3,3,3),Flagged(Placed(0x505,pine,4,4,4),0x800),Placed(0x506,stump,5,5,5),Placed(0x507,rock,6,6,6),
                    Placed(0x508,pine,7,7,7,0,0,true)})}),
            Worldspace(other,0),
            Group(other,1,{CellRefs(0x210,{Placed(0x509,pine,8,8,8)})})})});
    const Bytes patch=Cat({Header({"Base.esm"}),
        Group(Tag("TREE"),0,{TreeForm(shrub,nullptr,"Landscape\\Plants\\Shrub02.nif",80)}),
        Group(Tag("WRLD"),0,{
            Group(world,1,{CellRefs(cell,{Flagged(Record("REFR",0x502,{}),0x20),Placed(0x503,pine,5000,6000,7000),Placed(0x504,rock,3,3,3),Placed(0x01000700,pine,1,2,3)})})})});
    FarSourceRequest request;request.worldspace=world;request.worlds={{"base.esm",world}};
    const FarPluginBytes plugins[]{{"Base.esm",base},{"Broken.esp",broken},{"Patch.esp",patch}};
    FarTrees trees;FarTreeStats stats;std::string error;
    Require(ReadFarTreesFromMemory(plugins,request,{},trees,stats,error),"tree read: "+error);
    Require(stats.skippedFiles==1&&stats.files==3,"the broken plugin skipped");
    Require(trees.types.size()==2&&trees.types[0].key==FarFormKey(0,pine)&&trees.types[1].key==FarFormKey(0,shrub),"two tree types, by key");
    const auto& p=trees.types[0];const auto& s=trees.types[1];
    Require(p.editorId=="TreePine"&&p.model=="Landscape\\Trees\\TreePine01.nif"&&p.distantLod&&p.bounds[5]==900&&p.bounds[0]==-100,"a tree's name, model, distant LOD flag and bounds");
    Require(s.editorId=="Shrub"&&s.model=="Landscape\\Plants\\Shrub02.nif"&&!s.distantLod,"an override's model wins and keeps the earlier name");
    Require(p.refs==5&&s.refs==1&&trees.refs.size()==6,"five pines and a shrub placed ("+std::to_string(trees.refs.size())+")");
    const std::uint64_t keys[]{FarFormKey(0,0x500),FarFormKey(0,0x501),FarFormKey(0,0x503),FarFormKey(0,0x508),FarFormKey(0,0x600),FarFormKey(2,0x700)};
    for(std::size_t i=0;i<6;++i)Require(trees.refs[i].key==keys[i],"references by key, the patch's own under its own file (third in the load order)");
    const auto& first=trees.refs[0];
    Require(first.type==0&&first.position[0]==100&&first.position[2]==300&&first.rotation[2]==1.5f&&first.scale==1.2f&&first.world==0,"a reference's place, turn, scale and world");
    Require(trees.refs[1].type==1&&trees.refs[1].scale==1,"no XSCL: scale 1");
    Require(trees.refs[2].position[0]==5000&&trees.refs[2].position[2]==7000,"the later plugin's move wins");
    Require((trees.refs[3].flags&FarTreeRef::kEnableParent)&&(trees.refs[4].flags&FarTreeRef::kPersistent)&&trees.refs[4].position[0]==-9000,"an enable parent and a persistent reference");
    Require(stats.deleted==1&&stats.disabled==1&&stats.changedBase==1&&stats.overridden==1&&stats.persistent==1&&stats.parented==1,"deleted, disabled, turned into a rock, moved");
    Require(stats.treeForms==2&&stats.types==2&&stats.refs==6&&stats.staticForms==1&&stats.staticRefs==1&&stats.badRecords==0,"tree forms, statics in a trees folder and their references");
    {
        FarSourceRequest elsewhere=request;elsewhere.worlds={{"base.esm",other}};FarTrees only;FarTreeStats s2;
        Require(ReadFarTreesFromMemory(plugins,elsewhere,{},only,s2,error)&&only.refs.size()==1&&only.refs[0].key==FarFormKey(0,0x509),"each worldspace its own trees");
    }
    {
        std::stop_source stop;stop.request_stop();FarTrees none;FarTreeStats s3;
        Require(!ReadFarTreesFromMemory(plugins,request,stop.get_token(),none,s3,error),"a stopped read publishes nothing");
    }
    std::cout<<"Far trees: tree forms and overrides, references kept, moved, deleted, disabled or turned into other things, statics in trees folders, persistent and parented references, worldspaces, skipped file, stop: PASS\n";
}
Bytes RegionForm(std::uint32_t id,const char* editorId,std::uint32_t world,std::initializer_list<float> outline) {
    Bytes w;Put32(w,world);Bytes edge;Put32(edge,0);Bytes points;for(float v:outline)PutF(points,v);
    return Record("REGN",id,Cat({Sub("EDID",Text(editorId)),Sub("WNAM",w),Sub("RPLI",edge),Sub("RPLD",points)}));
}
void CheckFarAreas() {
    constexpr std::uint32_t G=0x101,world=0x3c,tundra=0x700,reach=0x701;
    auto land=[](std::uint32_t cellID,std::int32_t x,std::int32_t y,std::uint32_t landID) {
        return CellWithLand(CellRecord(cellID,x,y,0),cellID,Record("LAND",landID,Cat({Heights(1,0,0),Base(G,0),Base(G,1),Base(G,2),Base(G,3)})));
    };
    const Bytes base=Cat({Header({}),
        Group(Tag("LTEX"),0,{Texture(G,true)}),
        Group(Tag("REGN"),0,{RegionForm(tundra,"WeatherTundra",world,{0,0,1,0,1,1}),RegionForm(reach,"WeatherReach",world,{0,0,5,0,5,5})}),
        Group(Tag("WRLD"),0,{Worldspace(world,-100),Group(world,1,{land(0x200,0,0,0x300),land(0x201,2,0,0x301),land(0x202,3,3,0x302)})})});
    const Bytes patch=Cat({Header({"Base.esm"}),
        Group(Tag("REGN"),0,{RegionForm(tundra,"WeatherTundra",world,{-40960,-40960,10240,-40960,10240,40960,-40960,40960}),Flagged(Record("REGN",reach,{}),0x20)})});
    const FarPluginBytes plugins[]{{"Base.esm",base},{"Patch.esp",patch}};
    std::vector<FarLandTexture> textures;std::vector<FarRegion> regions;FarSourceStats stats;
    Require(ReadFarLandTexturesFromMemory(plugins,{},textures,stats,&regions)&&textures.size()==1,"landscape textures read with the regions");
    Require(regions.size()==1&&regions[0].key==FarFormKey(0,tundra)&&regions[0].editorId=="WeatherTundra"&&regions[0].world==FarFormKey(0,world),"a region's latest record, its worldspace; a deleted one gone");
    Require(regions[0].outlines.size()==1&&regions[0].outlines[0].size()==8&&regions[0].outlines[0][2]==10240,"the override's outline");
    {
        std::vector<FarLandTexture> only;FarSourceStats s;
        Require(ReadFarLandTexturesFromMemory(plugins,{},only,s)&&only.size()==1,"regions are read only when asked");
    }
    const float units=100;
    auto shapes=std::make_shared<WorldAreas>();shapes->units=units;
    shapes->sections={std::make_shared<const AreaShape>(regions[0].outlines,1024.0f,3*units)};
    FarSourceRequest request;request.worldspace=world;request.worlds={{"base.esm",world}};
    auto table=std::make_shared<MixTable>();table->push_back(MainLookOnly());SpeciesMix tall;tall.weight[4]=1;table->push_back(tall);request.mixes=table;
    request.areas.resize(1);request.areas[0].density[FarFormKey(0,G)]=0.5f;request.areas[0].mix[FarFormKey(0,G)]=1;request.areaShapes=shapes;
    FarSource source;std::string error;
    Require(BuildFarSourceFromMemory(plugins,request,{},source,stats,error),"far source with areas: "+error);
    const auto* inside=source.Find(0,0);const auto* outside=source.Find(3,3);const auto* border=source.Find(2,0);
    Require(inside&&outside&&border,"three cells");
    Require(inside->density.size()==FarGrassSamples&&std::all_of(inside->density.begin(),inside->density.end(),[](std::uint8_t d){return d==128;})&&
        inside->mix.size()==FarGrassSamples&&std::all_of(inside->mix.begin(),inside->mix.end(),[](std::uint8_t m){return m==1;}),"a cell wholly inside grows by the area's rule");
    Require(outside->density.empty()&&outside->mix.empty()&&outside->grass.size()==FarGrassSamples,"a cell wholly outside grows by the file's own rules");
    constexpr unsigned side=FarGrassQuadrantSide*FarGrassQuadrantSide;
    unsigned held=0,mismatched=0;
    for(unsigned q=0;q<4;++q)for(unsigned v=0;v<side;++v) {
        const float x=2*4096.0f+static_cast<float>((q&1)*16+v%FarGrassQuadrantSide)*128.0f,y=static_cast<float>((q>>1)*16+v/FarGrassQuadrantSide)*128.0f;
        const bool nearHeld=AreasAt(shapes.get(),x,y)==1;held+=nearHeld;
        const auto i=q*side+v;
        if(nearHeld!=(border->density[i]==128&&border->mix[i]==1)||(!nearHeld&&(border->density[i]!=255||border->mix[i]!=0)))++mismatched;
    }
    Require(mismatched==0,"each vertex across the border grows as near grass decides its spot ("+std::to_string(mismatched)+" differ)");
    Require(held>4*FarGrassQuadrantSide&&held<4*side-4*FarGrassQuadrantSide,"the border cell is held in part ("+std::to_string(held)+" of "+std::to_string(4*side)+" vertices)");
    FarSourceRequest none=request;none.areaShapes=nullptr;FarSource plain;
    Require(BuildFarSourceFromMemory(plugins,none,{},plain,stats,error)&&plain.Find(0,0)->density.empty()&&plain.Find(0,0)->mix.empty(),"no shapes: the file's own rules everywhere");
    std::cout<<"Far areas: regions read with their overrides and deletions, cells inside and outside, a border cell's vertices as near grass decides them: PASS\n";
}
}
void CheckFarSource() {
    constexpr std::uint32_t G=0x101,N=0x102,world=0x3c,other=0x99,child=0x50;
    const Bytes base=Cat({Header({}),
        Group(Tag("LTEX"),0,{Texture(G,true),Texture(N,false)}),
        Group(Tag("WRLD"),0,{
            Worldspace(world,-100),
            Group(world,1,{
                CellWithLand(CellRecord(0x200,0,0,0x02),0x200,Record("LAND",0x300,Cat({Heights(1,2,1),Base(G,0),Base(N,1),Alpha(G,1,0,0,0.5f)}))),
                CellWithLand(CellRecord(0x201,-1,2,0x02),0x201,Record("LAND",0x301,Cat({Heights(-3,0,0),Base(N,3)}),true)),
                CellWithLand(CellRecord(0x202,3,3,0x00),0x202,Record("LAND",0x302,Cat({Heights(5,0,0),Base(G,0)})))}),
            Worldspace(other,0),
            Group(other,1,{CellWithLand(CellRecord(0x210,0,0,0x02),0x210,Record("LAND",0x310,Cat({Heights(99,0,0),Base(G,0)})))}),
            Worldspace(child,-100),
            Group(child,1,{CellWithLand(CellRecord(0x220,0,0,0x00),0x220,Record("LAND",0x320,Cat({Heights(50,0,0)})))})})});
    const float ownWater=55;
    const Bytes patch=Cat({Header({"Base.esm"}),
        Group(Tag("LTEX"),0,{Texture(N,true)}),
        Group(Tag("WRLD"),0,{
            Group(world,1,{
                CellWithLand(CellRecord(0x200,0,0,0x02),0x200,Record("LAND",0x300,Cat({Heights(10,0,0),Base(N,2)}),true)),
                Group(0,4,{Group(0,5,{CellRecord(0x201,-1,2,0x02,&ownWater)})})})})});
    Bytes broken=Header({"Base.esm"});broken.push_back(0x47);
    FarSourceRequest request;request.worldspace=world;request.worlds={{"base.esm",world}};
    const FarPluginBytes plugins[]{{"Base.esm",base},{"Broken.esp",broken},{"Patch.esp",patch}};
    FarSource source;FarSourceStats stats;std::string error;
    Require(BuildFarSourceFromMemory(plugins,request,{},source,stats,error),"far source build: "+error);
    Require(source.cells.size()==3&&stats.landsReplaced==1&&stats.skippedFiles==1&&stats.filesWithWorld==2,"far source: three cells, one LAND override, the broken plugin skipped");
    Require(source.cells[0].x==-1&&source.cells[0].y==2&&source.cells[1].x==0&&source.cells[2].x==3,"far source cells sorted by coordinate");
    const auto region=source.Region(0,0,100000);
    Require(region.cells.size()==3,"region covers every cell in range");
    Require(Height(region,0,0)==80&&Height(region,2047,2047)==80,"the later plugin's LAND wins at 0,0");
    Require(Height(region,-4096,8192)==-24,"VHGT decodes as (offset + running sum) x 8");
    const auto* zero=source.Find(0,0);const auto* west=source.Find(-1,2);const auto* dry=source.Find(3,3);
    Require(zero&&west&&dry,"find by coordinate");
    Require(zero->hasWater&&zero->water==-100,"a flagged cell without XCLW takes the worldspace's default water");
    Require(west->hasWater&&west->water==55,"a cell's own XCLW wins");
    Require(!dry->hasWater,"an unflagged cell is dry land");
    constexpr unsigned q=FarGrassQuadrantSide*FarGrassQuadrantSide;
    Require(zero->grass.size()==FarGrassSamples&&zero->grass[0]==0&&zero->grass[2*q]==255&&zero->grass[3*q]==0,"the override's base texture paints its quadrant, through the overridden LTEX");
    Require(west->grass.size()==FarGrassSamples&&west->grass[3*q+100]==255,"an LTEX override reaches LAND from earlier files");
    Require(dry->grass.size()==FarGrassSamples&&dry->grass[0]==255,"base texture that grows");
    {
        FarSourceRequest only=request;FarSource first;FarSourceStats s;
        const FarPluginBytes baseOnly[]{{"Base.esm",base}};
        Require(BuildFarSourceFromMemory(baseOnly,only,{},first,s,error),error);
        const auto* c=first.Find(0,0);
        Require(c&&c->grass[q]==128&&c->grass[q+1]==0&&c->grass[0]==255,"alpha layer blend and rounding");
        Require(Height(first.Region(0,0,5000),0,0)==24&&Height(first.Region(0,0,5000),128,0)==32,"first row deltas");
        Require(first.Find(-1,2)->grass.empty(),"a cell with no grass anywhere keeps no mask");
    }
    {
        FarSourceRequest nested=request;nested.worldspace=child;nested.worlds={{"base.esm",child},{"base.esm",world}};
        FarSource built;FarSourceStats s;
        Require(BuildFarSourceFromMemory(plugins,nested,{},built,s,error),error);
        Require(built.cells.size()==3&&Height(built.Region(0,0,5000),100,100)==400&&built.Find(-1,2)!=nullptr,"child cells win over the parent's");
    }
    {
        FarSourceRequest missing=request;missing.worlds={{"base.esm",0x777}};FarSource none;FarSourceStats s;
        Require(!BuildFarSourceFromMemory(plugins,missing,{},none,s,error)&&!error.empty(),"a worldspace without LAND reports it");
    }
    {
        std::stop_source stop;stop.request_stop();FarSource stopped;FarSourceStats s;
        Require(!BuildFarSourceFromMemory(plugins,request,stop.get_token(),stopped,s,error),"a stopped build publishes nothing");
    }
    const FarPlacementSettings settings{0,9000,64,262144};
    const auto planned=BuildFarCandidates(source.Region(0,0,9000+4096),{2048,2048,0},settings);
    Require(planned.stats.accepted>0&&planned.stats.waterUnknown==0,"far roots from the in-game source");
    Require(planned.stats.ruleDensity==0,"without placement rules no root is thinned by them");
    {
        std::vector<FarLandTexture> textures;FarSourceStats s;
        Require(ReadFarLandTexturesFromMemory(plugins,{},textures,s)&&s.skippedFiles==1,"landscape textures read, the broken plugin skipped");
        Require(textures.size()==2&&textures[0].key==FarFormKey(0,G)&&textures[1].key==FarFormKey(0,N),"one entry a texture, keyed by its defining plugin");
        Require(textures[0].grassList&&textures[0].editorId.empty()&&textures[1].grassList&&textures[1].editorId=="t","the latest record's grass list; an EditorID kept when an override has none");
    }
    {
        FarSourceRequest ruled=request;ruled.groundDensity={{FarFormKey(0,G),0.5f}};
        FarSource thin;FarSourceStats s;
        const FarPluginBytes baseOnly[]{{"Base.esm",base}};
        Require(BuildFarSourceFromMemory(baseOnly,ruled,{},thin,s,error),error);
        const auto* c=thin.Find(0,0);
        Require(c&&c->grass[0]==255&&c->grass[q]==128&&c->density.size()==FarGrassSamples&&c->density[0]==128&&c->density[q]==128,"a rule's density is kept beside the mask, which it leaves alone");
        Require(thin.Find(3,3)->density[0]==128&&std::abs(thin.Region(0,0,5000).Sample(10,10)->grassDensity-128/255.0f)<1e-4f,"the density reaches the planner's samples");
        const auto sparse=BuildFarCandidates(thin.Region(0,0,9000+4096),{2048,2048,0},settings);
        Require(sparse.stats.ruleDensity>0&&sparse.stats.accepted>0,"half density leaves out some far roots and keeps others");
        FarSourceRequest none=request;none.groundDensity={{FarFormKey(0,N),0.0f}};
        FarSource bare;Require(BuildFarSourceFromMemory(plugins,none,{},bare,s,error),error);
        Require(bare.Find(-1,2)->grass.empty()&&bare.Find(3,3)->density.empty(),"density 0 grows nothing though the grass list says yes; full ground stores no density");
        FarSourceRequest mixed=request;mixed.groundMix={{FarFormKey(0,G),1}};
        auto table=std::make_shared<MixTable>();table->push_back(MainLookOnly());SpeciesMix tall;tall.weight[4]=1;table->push_back(tall);mixed.mixes=table;
        FarSource mixedSource;Require(BuildFarSourceFromMemory(baseOnly,mixed,{},mixedSource,s,error),error);
        const auto* m=mixedSource.Find(0,0);
        Require(m&&m->mix.size()==FarGrassSamples&&m->mix[0]==1&&!thin.Find(0,0)->mix.size(),"the mix is kept where its texture grows the grass; none without mixes");
        const auto species=BuildFarCandidates(mixedSource.Region(0,0,9000+4096),{2048,2048,0},settings);
        Require(species.stats.accepted>0&&std::any_of(species.roots.begin(),species.roots.end(),[](const Root& r){return r.species==4;}),"far roots on that ground grow its species");
    }
    std::cout<<"Far source: plugin overrides, compressed records, LTEX resolution, water, parent worldspace, skipped file, stop, placement rules, mixes: PASS\n";
    CheckFarTrees(broken);
    CheckFarAreas();
}
