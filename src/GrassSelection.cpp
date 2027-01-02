// SPDX-License-Identifier: GPL-3.0-only
#include "GrassSelection.h"
#include "GrassCulling.h"
#include "GrassPrograms.h"
#include "StateGuard.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <type_traits>

namespace NMN::Grass {
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT kSelectionSrvs=27;
bool Check(HRESULT result,const char* name,std::string& error) {
    if(SUCCEEDED(result))return true;
    error=std::string(name)+" failed (HRESULT "+std::to_string(static_cast<unsigned>(result))+")";return false;
}
void Name(ID3D11DeviceChild* resource,const char* name) {resource->SetPrivateData(WKPDID_D3DDebugObjectName,static_cast<UINT>(std::strlen(name)),name);}
bool ValidRoot(const GpuRoot& root,unsigned tiles,unsigned species=kMaxSpecies,float leastUp=kLeastUp,float tuft=0) {
    if(root.tile==~0u)return true;
    const auto& r=root.root;
    return root.tile<tiles&&Valid(r.position)&&Valid(r.normal)&&r.normal.z>=leastUp&&
        std::abs(r.normal.x*r.normal.x+r.normal.y*r.normal.y+r.normal.z*r.normal.z-1)<=0.02f&&
        std::isfinite(r.spread)&&r.spread>=0&&r.spread<=32&&std::isfinite(r.groundTime)&&std::isfinite(r.spawnTime)&&
        std::isfinite(r.edge)&&r.edge>=0&&r.edge<=1&&std::isfinite(r.scale)&&r.scale>=0.05f&&r.scale<=1.2501f*(1+tuft)&&OwnSpecies(r.species)<species&&UnderSpecies(r.species)<=species;
}
}
bool Selection::Structured(ID3D11Device* device,unsigned count,unsigned stride,bool writable,const char* name,Buffer& buffer,std::string& error) {
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=std::max(count,1u)*stride;desc.Usage=D3D11_USAGE_DEFAULT;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|(writable?D3D11_BIND_UNORDERED_ACCESS:0);
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=stride;
    if(!Check(device->CreateBuffer(&desc,nullptr,&buffer.buffer),name,error))return false;
    Name(buffer.buffer.Get(),name);
    if(!Check(device->CreateShaderResourceView(buffer.buffer.Get(),nullptr,&buffer.srv),name,error))return false;
    Name(buffer.srv.Get(),(std::string(name)+" SRV").c_str());
    if(writable) {
        if(!Check(device->CreateUnorderedAccessView(buffer.buffer.Get(),nullptr,&buffer.uav),name,error))return false;
        Name(buffer.uav.Get(),(std::string(name)+" UAV").c_str());
    }
    return true;
}
bool Selection::Raw(ID3D11Device* device,unsigned bytes,bool indirect,const char* name,Buffer& buffer,std::string& error,bool vertices) {
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE|(vertices?D3D11_BIND_VERTEX_BUFFER:0);
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS|(indirect?D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS:0);
    if(!Check(device->CreateBuffer(&desc,nullptr,&buffer.buffer),name,error))return false;
    Name(buffer.buffer.Get(),name);
    D3D11_UNORDERED_ACCESS_VIEW_DESC view{};view.Format=DXGI_FORMAT_R32_TYPELESS;view.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
    view.Buffer.NumElements=bytes/4;view.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_RAW;
    if(!Check(device->CreateUnorderedAccessView(buffer.buffer.Get(),&view,&buffer.uav),name,error))return false;
    Name(buffer.uav.Get(),(std::string(name)+" UAV").c_str());
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_TYPELESS;srv.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;
    srv.BufferEx.NumElements=bytes/4;srv.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;
    if(!Check(device->CreateShaderResourceView(buffer.buffer.Get(),&srv,&buffer.srv),name,error))return false;
    Name(buffer.srv.Get(),(std::string(name)+" SRV").c_str());return true;
}
bool Selection::Create(ID3D11Device* device,const Limits& limits,std::string& error,SelectionKind kind) {
    *this=Selection{};
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0||!limits.maxRoots||limits.maxRoots>1048576||!limits.maxTiles||limits.maxTiles>4096||!limits.maxBlades||limits.maxBlades>1048576||
       !(limits.nearEnd>0&&limits.middleEnd>limits.nearEnd&&limits.farEnd>limits.middleEnd&&limits.fourthStart>=limits.middleEnd&&limits.fourthStart<=limits.farEnd&&limits.heightMin>0&&limits.heightMax>=limits.heightMin&&limits.heightMax<=128&&
         limits.widthMin>0&&limits.widthMax>=limits.widthMin&&limits.widthMax<=4&&limits.farBlades>=1&&limits.nearBlades>=limits.farBlades&&limits.nearBlades<=32&&std::isfinite(limits.generatedRange)&&limits.generatedRange>0&&std::isfinite(limits.minDrawRange)&&limits.minDrawRange>=0&&limits.minDrawRange<limits.farEnd&&std::isfinite(limits.fadeInRange)&&limits.fadeInRange>=0&&std::isfinite(limits.clumpCoherence)&&limits.clumpCoherence>=0&&limits.clumpCoherence<=0.45f&&limits.tuftHeight>=0&&limits.tuftHeight<=kTuftMost)) {error="NMN: invalid GPU selection limits or device";return false;}
    limits_=limits;kind_=kind;
    const bool mesh=kind==SelectionKind::MeshPlants;
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    const char* entries[]{"CullTiles","Classify","ScanRoots","ScanGroups","BuildArguments","Expand","PlantCount","PlantArguments","PlantEmit","MeshCount","MeshArguments","MeshEmit"};
    for(unsigned i=0;i<12;++i) {
        const auto& code=programs->compute[i];
        if(!Check(device->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shaders_[i]),entries[i],error))return false;
        Name(shaders_[i].Get(),(std::string("NMN_Grass.")+entries[i]).c_str());
    }
    const unsigned groups=(limits.maxRoots+255)/256;
    const std::string prefix=mesh?"NMN_Grass.Mesh":"NMN_Grass.";
    if(!Structured(device,limits.maxRoots,sizeof(GpuRoot),false,(prefix+"Roots").c_str(),roots_,error)||
       !Structured(device,limits.maxTiles,sizeof(GpuTile),false,(prefix+"Tiles").c_str(),tiles_,error)||
       !Structured(device,limits.maxTiles,4,true,(prefix+"TileVisibility").c_str(),visibility_,error)||
       !Raw(device,sizeof(SelectionStats),false,(prefix+"SelectionStats").c_str(),stats_,error))return false;
    if(mesh) {
        if(!Structured(device,limits.maxRoots,4,true,"NMN_Grass.MeshSlots",meshSlots_,error)||
           !Raw(device,limits.maxRoots*kMeshInstanceBytes,false,"NMN_Grass.MeshInstances",meshInstances_,error,true)||
           !Structured(device,limits.maxRoots,16,true,"NMN_Grass.MeshMotion",plantMotion_,error))return false;
    }
    else if(!Structured(device,limits.maxRoots,16,true,"NMN_Grass.Counts",counts_,error)||
       !Structured(device,limits.maxRoots,16,true,"NMN_Grass.Prefix",prefix_,error)||
       !Structured(device,groups,16,true,"NMN_Grass.GroupSums",sums_,error)||
       !Structured(device,groups,16,true,"NMN_Grass.GroupOffsets",offsets_,error)||
       !Structured(device,limits.maxBlades,sizeof(Blade),true,"NMN_Grass.GeneratedBlades",blades_,error)||
       !Raw(device,64,true,"NMN_Grass.DrawArguments",arguments_,error))return false;
    if(!mesh) {
        SpeciesRow row;row.dims[0]=limits.heightMin;row.dims[1]=limits.heightMax;row.dims[2]=limits.widthMin;row.dims[3]=limits.widthMax;row.style[0]=limits.clumpCoherence;row.extra[1]=1;
        std::array<SpeciesRow,kMaxSpecies> rows;rows.fill(row);
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(rows);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(SpeciesRow);
        const D3D11_SUBRESOURCE_DATA initial{rows.data(),0,0};
        if(!Check(device->CreateBuffer(&desc,&initial,&defaultSpecies_.buffer),"NMN_Grass.DefaultSpecies",error)||
           !Check(device->CreateShaderResourceView(defaultSpecies_.buffer.Get(),nullptr,&defaultSpecies_.srv),"NMN_Grass.DefaultSpecies SRV",error))return false;
        Name(defaultSpecies_.buffer.Get(),"NMN_Grass.DefaultSpecies");
    }
    D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(SelectionConstants);cb.Usage=D3D11_USAGE_DYNAMIC;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;cb.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(!Check(device->CreateBuffer(&cb,nullptr,&constants_),"NMN selection constants",error))return false;
    D3D11_SAMPLER_DESC compare{};compare.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    compare.AddressU=compare.AddressV=compare.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;compare.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;compare.MaxLOD=D3D11_FLOAT32_MAX;
    if(!Check(device->CreateSamplerState(&compare,&shadowCompare_),"NMN shadow sampler",error))return false;
    D3D11_SAMPLER_DESC wrap{};wrap.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    wrap.AddressU=wrap.AddressV=wrap.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;wrap.ComparisonFunc=D3D11_COMPARISON_NEVER;wrap.MaxLOD=D3D11_FLOAT32_MAX;
    if(!Check(device->CreateSamplerState(&wrap,&pushSampler_),"NMN push sampler",error))return false;
    Name(constants_.Get(),"NMN_Grass.SelectionCB");return true;
}
bool Selection::CreateMeshBins(ID3D11Device* device,unsigned types,std::string& error) {
    meshCounts_={};meshArgs_={};meshOffsets_={};meshBins_=0;
    if(!types)return true;
    if(!Raw(device,types*4,false,"NMN_Grass.MeshCounts",meshCounts_,error)||
       !Raw(device,types*kMeshArgumentBytes,true,"NMN_Grass.MeshArguments",meshArgs_,error)||
       !Structured(device,types,4,true,"NMN_Grass.MeshOffsets",meshOffsets_,error)) {meshCounts_={};meshArgs_={};meshOffsets_={};return false;}
    meshBins_=types;return true;
}
bool Selection::CreatePlantBuffers(ID3D11Device* device,std::string& error) {
    const unsigned bins=kMaxSpecies*kPlantBinsPerPlant;
    return Raw(device,bins*4,false,"NMN_Grass.PlantCounts",plantCounts_,error)&&
        Structured(device,limits_.maxRoots,8,true,"NMN_Grass.PlantSlots",plantSlots_,error)&&
        Raw(device,bins*16,true,"NMN_Grass.PlantArguments",plantArgs_,error)&&
        Structured(device,bins,4,true,"NMN_Grass.PlantOffsets",plantOffsets_,error)&&
        Structured(device,kPlantCapacity,52,true,"NMN_Grass.PlantInstances",plantInstances_,error)&&
        Structured(device,limits_.maxRoots,16,true,"NMN_Grass.PlantMotion",plantMotion_,error);
}
bool Selection::Upload(ID3D11DeviceContext* context,const Snapshot& snapshot,std::string& error) {
    if(!context||!roots_.buffer||snapshot.roots.size()>limits_.maxRoots||snapshot.tiles.size()>limits_.maxTiles) {error="NMN: placement exceeds GPU storage";return false;}
    for(const auto& root:snapshot.roots)if(!ValidRoot(root,static_cast<unsigned>(snapshot.tiles.size()),RootSpecies(),RootLeastUp(),limits_.tuftHeight)) {error="NMN: invalid GPU placement";return false;}
    auto upload=[&](Buffer& buffer,const void* data,std::size_t bytes) {
        if(bytes) {D3D11_BOX box{0,0,0,static_cast<UINT>(bytes),1,1};context->UpdateSubresource(buffer.buffer.Get(),0,&box,data,0,0);++uploadCalls_;uploadedBytes_+=bytes;}
    };
    upload(roots_,snapshot.roots.data(),snapshot.roots.size()*sizeof(GpuRoot));
    upload(tiles_,snapshot.tiles.data(),snapshot.tiles.size()*sizeof(GpuTile));
    rootCount_=static_cast<unsigned>(snapshot.roots.size());tileCount_=static_cast<unsigned>(snapshot.tiles.size());
    if(kind_==SelectionKind::Grass) {
        slotSpecies_.resize(snapshot.roots.size());speciesRoots_.assign(kMaxSpecies,0);
        for(std::size_t i=0;i<snapshot.roots.size();++i) {
            const auto& root=snapshot.roots[i];slotSpecies_[i]=root.tile==~0u?kNoSpecies:static_cast<std::uint16_t>(OwnSpecies(root.root.species));
            if(slotSpecies_[i]!=kNoSpecies)++speciesRoots_[slotSpecies_[i]];
        }
    }
    return true;
}
void CountSpecies(Snapshot& snapshot) {
    snapshot.speciesRoots.assign(kMaxSpecies,0);
    for(const auto& root:snapshot.roots)if(root.tile!=~0u)++snapshot.speciesRoots[std::min(OwnSpecies(root.root.species),kMaxSpecies-1)];
}
bool ValidSnapshot(const Snapshot& snapshot) {
    const auto tiles=static_cast<unsigned>(snapshot.tiles.size());
    return std::all_of(snapshot.roots.begin(),snapshot.roots.end(),[&](const GpuRoot& root){return ValidRoot(root,tiles);});
}
bool Selection::Stage(ID3D11Device* device,Snapshot&& snapshot,bool validated,std::string& error) {
    if(!device||!roots_.buffer||snapshot.roots.size()>limits_.maxRoots||snapshot.tiles.size()>limits_.maxTiles) {error="NMN: staged placement exceeds GPU storage";return false;}
    if(!validated&&!ValidSnapshot(snapshot)) {error="NMN: invalid staged placement";return false;}
    if(!stageRoots_.buffer&&(!Structured(device,limits_.maxRoots,sizeof(GpuRoot),false,"NMN_Grass.StagedRoots",stageRoots_,error)||
        !Structured(device,limits_.maxTiles,sizeof(GpuTile),false,"NMN_Grass.StagedTiles",stageTiles_,error)))return false;
    staged_=std::move(snapshot);if(staged_.speciesRoots.empty())CountSpecies(staged_);
    stagedRootBytes_=stagedTileBytes_=0;staging_=true;return true;
}
bool Selection::ContinueStage(ID3D11DeviceContext* context,std::size_t budget,bool& swapped,std::string& error) {
    swapped=false;if(!staging_)return true;
    const auto tileCount=static_cast<unsigned>(staged_.tiles.size());
    auto slice=[&](Buffer& buffer,const auto& records,std::size_t& done)->bool {
        using Record=typename std::decay_t<decltype(records)>::value_type;
        const std::size_t total=records.size()*sizeof(Record);
        if(done>=total||budget==0)return true;
        const std::size_t first=done/sizeof(Record);
        const std::size_t count=std::min(records.size()-first,std::max<std::size_t>(budget/sizeof(Record),1));
        const UINT left=static_cast<UINT>(first*sizeof(Record)),right=static_cast<UINT>((first+count)*sizeof(Record));
        D3D11_BOX box{left,0,0,right,1,1};context->UpdateSubresource(buffer.buffer.Get(),0,&box,records.data()+first,0,0);
        ++uploadCalls_;uploadedBytes_+=right-left;done+=right-left;budget-=std::min<std::size_t>(budget,right-left);
        return true;
    };
    if(!slice(stageTiles_,staged_.tiles,stagedTileBytes_)||!slice(stageRoots_,staged_.roots,stagedRootBytes_))return false;
    if(stagedTileBytes_<staged_.tiles.size()*sizeof(GpuTile)||stagedRootBytes_<staged_.roots.size()*sizeof(GpuRoot))return true;
    std::swap(roots_,stageRoots_);std::swap(tiles_,stageTiles_);
    rootCount_=static_cast<unsigned>(staged_.roots.size());tileCount_=tileCount;
    speciesRoots_=std::move(staged_.speciesRoots);slotSpecies_.clear();
    staged_={};staging_=false;swapped=true;return true;
}
void Selection::CollectEventCounts(ID3D11DeviceContext* context) {
    for(auto& r:eventReadbacks_) {
        if(!r.pending)continue;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(context->Map(r.staging.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped)!=S_OK)continue;
        std::uint32_t counts[kEventCountBytes/4]{};std::memcpy(counts,mapped.pData,sizeof(counts));context->Unmap(r.staging.Get(),0);
        r.pending=false;
        eventTotals_.all+=counts[0];for(int k=0;k<5;++k)eventTotals_.kinds[k]+=counts[k+1];++eventTotals_.frames;
        if(counts[0]>kEventCapacity)eventTotals_.dropped+=counts[0]-kEventCapacity;
    }
}
bool Selection::Run(ID3D11DeviceContext* context,const View& view,std::string& error) {
    if(!context||!constants_) {error="NMN: GPU selection is unavailable";return false;}
    StateGuard restore(context);
    context->SetPredication(nullptr,FALSE);
    SelectionConstants cb{};std::memcpy(cb.view,view.view.data(),64);std::memcpy(cb.projection,view.projection.data(),64);
    cb.adjust[0]=view.adjust.x;cb.adjust[1]=view.adjust.y;cb.adjust[2]=view.adjust.z;
    cb.camera[0]=view.position.x;cb.camera[1]=view.position.y;cb.camera[2]=view.position.z;
    cb.camera[3]=view.time;
    cb.distances[0]=limits_.nearEnd;cb.distances[1]=limits_.middleEnd;cb.distances[2]=limits_.farEnd;cb.distances[3]=view.cull?1.0f:0.0f;
    cb.roots=rootCount_;cb.tiles=tileCount_;cb.groups=(rootCount_+255)/256;cb.capacity=limits_.maxBlades;
    cb.dimensions[0]=limits_.heightMin;cb.dimensions[1]=std::max(limits_.heightMax,species_?speciesMax_[0]:0.0f)*(1+limits_.tuftHeight);
    cb.dimensions[2]=limits_.widthMin;cb.dimensions[3]=std::max(limits_.widthMax,species_?speciesMax_[1]:0.0f)*(1+limits_.tuftHeight);
    cb.density[0]=limits_.nearBlades;cb.density[1]=limits_.farBlades;cb.density[2]=limits_.generatedRange;
    cb.density[3]=limits_.clumpCulling?1.0f:0.0f;const auto planes=BuildClipPlanes(view);std::memcpy(cb.planes,planes.data(),sizeof(cb.planes));
    cb.style[0]=limits_.clumpCoherence;
    cb.style[1]=limits_.minDrawRange;cb.style[2]=limits_.fadeInRange;cb.style[3]=limits_.fourthStart;
    cb.wind=wind_;std::copy_n(thinning_,4,cb.thinning);std::copy_n(nearThin_,4,cb.nearThin);std::copy_n(nearThinOn_,4,cb.nearThinOn);
    std::copy_n(handover_,4,cb.handover);std::copy_n(handoverWidth_,4,cb.handoverWidth);
    std::copy_n(objects_,4,cb.objects);std::copy_n(objectBand_,4,cb.objectBand);
    std::copy_n(contactA_,4,cb.contactA);std::copy_n(contactB_,4,cb.contactB);std::copy_n(contactC_,4,cb.contactC);std::copy_n(contactD_,4,cb.contactD);std::copy_n(contactOrigin_,4,cb.contactOrigin);std::copy_n(contactE_,4,cb.contactE);
    std::copy_n(frontsA_,4,cb.frontsA);std::copy_n(frontsB_,4,cb.frontsB);
    std::copy_n(burstA_,4,cb.burstA);std::copy_n(burstB_,4,cb.burstB);
    std::copy_n(honamiA_,4,cb.honamiA);std::copy_n(honamiB_,4,cb.honamiB);
    std::copy_n(buffetA_,4,cb.buffetA);std::copy_n(buffetB_,4,cb.buffetB);
    std::copy_n(pushA_,4,cb.pushA);std::copy_n(pushB_,4,cb.pushB);if(!pushNow_)cb.pushA[3]=0;
    std::copy_n(marksA_,4,cb.marksA);std::copy_n(marksT_,4,cb.marksT);
    std::copy_n(bloodA_,4,cb.bloodA);std::copy_n(bloodT_,4,cb.bloodT);
    std::copy_n(marksC_,4,cb.marksC);std::copy_n(marksD_,4,cb.marksD);std::copy_n(marksU_,4,cb.marksU);
    if(plantCount_&&!plantArgs_.buffer) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);
        if(!CreatePlantBuffers(device.Get(),error)) {plantArgs_={};return false;}
    }
    const bool plants=plantCount_>0&&plantArgs_.buffer;
    cb.plantSetup[0]=plants?plantCount_*kPlantBinsPerPlant:0;cb.plantSetup[1]=kPlantCapacity;cb.plantSetup[2]=plants?plantCount_:0;cb.plantSetup[3]=plants?1:0;
    if(eventsWanted_&&!events_.buffer) {
        ComPtr<ID3D11Device> device;context->GetDevice(&device);std::string ignored;
        bool made=Structured(device.Get(),kEventCapacity,kEventStride,true,"NMN_Grass.Events",events_,ignored)&&Raw(device.Get(),kEventCountBytes,false,"NMN_Grass.EventCount",eventCount_,ignored);
        for(auto& r:eventReadbacks_) {
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=kEventCountBytes;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            made=made&&SUCCEEDED(device->CreateBuffer(&desc,nullptr,&r.staging));
        }
        if(!made) {events_={};eventCount_={};eventsWanted_=false;for(auto& r:eventReadbacks_)r={};}
    }
    const bool events=EventsOn();
    if(events)CollectEventCounts(context);
    const bool freshCuts=events&&freshCuts_&&marksU_[1]!=0,freshBurns=events&&freshBurns_&&marksT_[3]!=0;
    cb.eventsSetup[0]=kEventCapacity;cb.eventsSetup[1]=freshCuts?1:0;cb.eventsSetup[2]=freshBurns?1:0;cb.eventsSetup[3]=events?1:0;
    const bool shadows=shadowMap_&&shadow_.light[3]>0.5f&&shadow_.texel[3]>0;
    std::memcpy(cb.shadowProj,shadow_.proj,sizeof(cb.shadowProj));std::copy_n(shadow_.texel,4,cb.shadowTexel);std::copy_n(shadow_.light,4,cb.shadowLight);
    cb.shadowExtra[0]=shadow_.reach;std::copy_n(shadow_.ends,3,cb.shadowExtra+1);if(!shadows)cb.shadowLight[3]=0;
    if(kind_==SelectionKind::MeshPlants) {
        if(meshBins_!=meshTypeCount_) {
            ComPtr<ID3D11Device> device;context->GetDevice(&device);
            if(!CreateMeshBins(device.Get(),meshTypeCount_,error))return false;
        }
        const bool on=meshBins_>0&&meshTypes_;
        cb.meshSetup[0]=on?meshBins_:0;cb.meshSetup[1]=limits_.maxRoots;cb.meshSetup[3]=on?1:0;
        cb.meshRange[0]=meshRange_;cb.meshRange[1]=meshRange_*0.8f;
    }
    if(plantMotion_.uav&&!motionCleared_) {const UINT none[4]{};context->ClearUnorderedAccessViewUint(plantMotion_.uav.Get(),none);motionCleared_=true;}
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(!Check(context->Map(constants_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Map selection constants",error))return false;
    std::memcpy(mapped.pData,&cb,sizeof(cb));context->Unmap(constants_.Get(),0);
    auto* constant=constants_.Get();context->CSSetConstantBuffers(0,1,&constant);
    if(kind_==SelectionKind::MeshPlants)return RunMeshPasses(context,cb,error);
    const UINT zero[4]{};context->ClearUnorderedAccessViewUint(stats_.uav.Get(),zero);
    if(events) {context->ClearUnorderedAccessViewUint(eventCount_.uav.Get(),zero);++eventSerial_;}
    auto pass=[&](unsigned shader,unsigned groups,std::initializer_list<std::pair<unsigned,ID3D11ShaderResourceView*>> reads,std::initializer_list<std::pair<unsigned,ID3D11UnorderedAccessView*>> writes) {
        ID3D11ShaderResourceView* srvs[kSelectionSrvs]{};for(auto [slot,resource]:reads)srvs[slot]=resource;
        ID3D11UnorderedAccessView* uavs[8]{};for(auto [slot,resource]:writes)uavs[slot]=resource;
        context->CSSetShaderResources(0,kSelectionSrvs,srvs);context->CSSetUnorderedAccessViews(0,8,uavs,nullptr);
        context->CSSetShader(shaders_[shader].Get(),nullptr,0);if(groups)context->Dispatch(groups,1,1);
        ID3D11ShaderResourceView* emptySrv[kSelectionSrvs]{};ID3D11UnorderedAccessView* emptyUav[8]{};
        context->CSSetUnorderedAccessViews(0,8,emptyUav,nullptr);context->CSSetShaderResources(0,kSelectionSrvs,emptySrv);
    };
    ID3D11SamplerState* savedSamplers[2]{};context->CSGetSamplers(0,2,savedSamplers);
    {ID3D11SamplerState* ours[2]{shadowCompare_.Get(),pushSampler_.Get()};context->CSSetSamplers(0,2,ours);}
    auto* pushNow=cb.pushA[3]>0.5f?pushNow_.Get():nullptr;auto* pushPrev=cb.pushA[3]>0.5f?pushPrev_.Get():nullptr;
    auto* shadowMap=shadows?shadowMap_.Get():nullptr;auto* shadowRest=shadows?shadowRest_.Get():nullptr;
    auto* burnBefore=burnBefore_.Get();auto* cutBefore=cutBefore_.Get();auto* cutVelocity=cutVelocity_.Get();
    auto* eventsUav=events?events_.uav.Get():nullptr;auto* eventCountUav=events?eventCount_.uav.Get():nullptr;
    auto* objectDepth=objectDepth_.Get();auto* objectTops=objectTops_.Get();
    pass(0,(tileCount_+63)/64,{{1,tiles_.srv.Get()}},{{0,visibility_.uav.Get()},{7,stats_.uav.Get()}});
    auto* speciesRows=species_?species_.Get():defaultSpecies_.srv.Get();
    auto* marksEnd=marksEnd_.Get();auto* marksStart=marksStart_.Get();auto* cutZero=cutZero_.Get();
    auto* bloodEnd=bloodEnd_.Get();auto* bloodMade=bloodMade_.Get();
    pass(1,cb.groups,{{0,roots_.srv.Get()},{2,visibility_.srv.Get()},{7,objectDepth},{8,objectTops},{11,speciesRows},{12,plantTable_.Get()},{15,marksEnd},{16,marksStart}},{{1,counts_.uav.Get()},{7,stats_.uav.Get()}});
    pass(2,cb.groups,{{3,counts_.srv.Get()}},{{2,prefix_.uav.Get()},{3,sums_.uav.Get()}});
    pass(3,1,{{5,sums_.srv.Get()}},{{4,offsets_.uav.Get()}});
    pass(4,1,{{5,sums_.srv.Get()},{6,offsets_.srv.Get()}},{{6,arguments_.uav.Get()},{7,stats_.uav.Get()}});
    pass(5,cb.groups,{{0,roots_.srv.Get()},{3,counts_.srv.Get()},{4,prefix_.srv.Get()},{5,sums_.srv.Get()},{6,offsets_.srv.Get()},{7,objectDepth},{8,objectTops},{9,contactCells_.Get()},{10,contactActive_.Get()},{11,speciesRows},{12,plantTable_.Get()},{15,marksEnd},{16,marksStart},{17,cutZero},{18,burnBefore},{19,cutBefore},{20,cutVelocity},{21,shadowMap},{1,shadowRest},{22,bloodEnd},{23,bloodMade},{25,pushNow},{26,pushPrev}},{{3,eventsUav},{4,eventCountUav},{5,blades_.uav.Get()},{7,stats_.uav.Get()}});
    if(plants) {
        context->ClearUnorderedAccessViewUint(plantCounts_.uav.Get(),zero);
        pass(6,cb.groups,{{0,roots_.srv.Get()},{2,visibility_.srv.Get()},{9,contactCells_.Get()},{10,contactActive_.Get()},{11,speciesRows},{12,plantTable_.Get()},{15,marksEnd},{16,marksStart},{17,cutZero},{18,burnBefore},{19,cutBefore},{20,cutVelocity},{24,contactMovers_.Get()}},{{0,plantCounts_.uav.Get()},{1,plantSlots_.uav.Get()},{3,eventsUav},{4,eventCountUav},{7,stats_.uav.Get()}});
        pass(7,1,{{12,plantTable_.Get()}},{{0,plantCounts_.uav.Get()},{2,plantArgs_.uav.Get()},{3,plantOffsets_.uav.Get()},{7,stats_.uav.Get()}});
        pass(8,cb.groups,{{0,roots_.srv.Get()},{9,contactCells_.Get()},{10,contactActive_.Get()},{12,plantTable_.Get()},{13,plantSlots_.srv.Get()},{14,plantOffsets_.srv.Get()},{15,marksEnd},{16,marksStart},{21,shadowMap},{1,shadowRest},{22,bloodEnd},{23,bloodMade},{25,pushNow},{26,pushPrev}},{{4,plantInstances_.uav.Get()},{5,plantMotion_.uav.Get()}});
    }
    if(events&&(freshCuts||freshBurns||(plants&&cb.contactOrigin[3]>0))) {
        auto& r=eventReadbacks_[nextReadback_];
        if(!r.pending) {context->CopyResource(r.staging.Get(),eventCount_.buffer.Get());r.pending=true;nextReadback_=(nextReadback_+1)%4;}
    }
    context->CSSetSamplers(0,2,savedSamplers);for(auto* s:savedSamplers)if(s)s->Release();
    return true;
}
bool Selection::RunMeshPasses(ID3D11DeviceContext* context,SelectionConstants& cb,std::string& error) {
    const UINT zero[4]{};context->ClearUnorderedAccessViewUint(stats_.uav.Get(),zero);
    if(!cb.meshSetup[3]) {error="NMN: mesh plants selection without a type table";return false;}
    context->ClearUnorderedAccessViewUint(meshCounts_.uav.Get(),zero);
    auto pass=[&](unsigned shader,unsigned groups,std::initializer_list<std::pair<unsigned,ID3D11ShaderResourceView*>> reads,std::initializer_list<std::pair<unsigned,ID3D11UnorderedAccessView*>> writes) {
        ID3D11ShaderResourceView* srvs[kSelectionSrvs]{};for(auto [slot,resource]:reads)srvs[slot]=resource;
        ID3D11UnorderedAccessView* uavs[8]{};for(auto [slot,resource]:writes)uavs[slot]=resource;
        context->CSSetShaderResources(0,kSelectionSrvs,srvs);context->CSSetUnorderedAccessViews(0,8,uavs,nullptr);
        context->CSSetShader(shaders_[shader].Get(),nullptr,0);if(groups)context->Dispatch(groups,1,1);
        ID3D11ShaderResourceView* emptySrv[kSelectionSrvs]{};ID3D11UnorderedAccessView* emptyUav[8]{};
        context->CSSetUnorderedAccessViews(0,8,emptyUav,nullptr);context->CSSetShaderResources(0,kSelectionSrvs,emptySrv);
    };
    auto* types=meshTypes_.Get();
    pass(0,(tileCount_+63)/64,{{1,tiles_.srv.Get()}},{{0,visibility_.uav.Get()},{7,stats_.uav.Get()}});
    pass(9,cb.groups,{{0,roots_.srv.Get()},{2,visibility_.srv.Get()},{12,types}},{{0,meshCounts_.uav.Get()},{1,meshSlots_.uav.Get()},{7,stats_.uav.Get()}});
    pass(10,1,{{12,types}},{{0,meshCounts_.uav.Get()},{2,meshArgs_.uav.Get()},{3,meshOffsets_.uav.Get()},{7,stats_.uav.Get()}});
    ID3D11SamplerState* savedSamplers[2]{};context->CSGetSamplers(0,2,savedSamplers);
    {ID3D11SamplerState* ours[2]{shadowCompare_.Get(),pushSampler_.Get()};context->CSSetSamplers(0,2,ours);}
    auto* shadowMap=cb.shadowLight[3]>0.5f?shadowMap_.Get():nullptr;auto* shadowRest=shadowMap?shadowRest_.Get():nullptr;
    auto* pushNow=cb.pushA[3]>0.5f?pushNow_.Get():nullptr;auto* pushPrev=cb.pushA[3]>0.5f?pushPrev_.Get():nullptr;
    pass(11,cb.groups,{{0,roots_.srv.Get()},{9,contactCells_.Get()},{10,contactActive_.Get()},{12,types},{13,meshSlots_.srv.Get()},{14,meshOffsets_.srv.Get()},{21,shadowMap},{1,shadowRest},{22,bloodEnd_.Get()},{23,bloodMade_.Get()},{25,pushNow},{26,pushPrev}},{{4,meshInstances_.uav.Get()},{5,plantMotion_.uav.Get()}});
    context->CSSetSamplers(0,2,savedSamplers);for(auto* s:savedSamplers)if(s)s->Release();
    return true;
}
bool Selection::UpdateRoots(ID3D11DeviceContext* context,std::span<const RootUpdate> updates,std::string& error) {
    return UpdatePlacement(context,updates,{},rootCount_,tileCount_,error);
}
bool Selection::UpdatePlacement(ID3D11DeviceContext* context,std::span<const RootUpdate> roots,std::span<const TileUpdate> tiles,unsigned rootSlots,unsigned tileSlots,std::string& error) {
    if(!context||!roots_.buffer||rootSlots<rootCount_||tileSlots<tileCount_||rootSlots>limits_.maxRoots||tileSlots>limits_.maxTiles) {error="NMN: invalid resident placement storage";return false;}
    for(const auto& update:roots)if(update.index>=rootSlots||!ValidRoot(update.value,tileSlots,RootSpecies(),RootLeastUp(),limits_.tuftHeight)) {error="NMN: invalid resident root record";return false;}
    auto finite=[](Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
    for(const auto& update:tiles)if(update.index>=tileSlots||!finite(update.value.minimum)||!finite(update.value.maximum)||update.value.minimum.x>update.value.maximum.x||update.value.minimum.y>update.value.maximum.y||update.value.minimum.z>update.value.maximum.z) {error="NMN: invalid resident tile record";return false;}
    auto initialized=[](const auto& records,unsigned oldCount,unsigned newCount) {
        if(newCount==oldCount)return true;
        std::vector<unsigned> appended;for(const auto& r:records)if(r.index>=oldCount)appended.push_back(r.index);
        std::sort(appended.begin(),appended.end());appended.erase(std::unique(appended.begin(),appended.end()),appended.end());
        return appended.size()==newCount-oldCount;
    };
    if(!initialized(roots,rootCount_,rootSlots)||!initialized(tiles,tileCount_,tileSlots)) {error="NMN: appended resident slots were not initialized";return false;}
    auto patch=[&]<class Update>(ID3D11Buffer* buffer,std::span<const Update> records) {
        if(records.empty())return;
        auto ordered=std::vector<Update>(records.begin(),records.end());
        std::stable_sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b){return a.index<b.index;});
        using Value=decltype(Update{}.value);
        std::vector<Value> values;values.reserve(ordered.size());
        unsigned begin=ordered.front().index;
        auto flush=[&] {
            const UINT first=begin*sizeof(Value);D3D11_BOX box{first,0,0,first+static_cast<UINT>(values.size()*sizeof(Value)),1,1};
            context->UpdateSubresource(buffer,0,&box,values.data(),0,0);values.clear();
            ++uploadCalls_;uploadedBytes_+=box.right-box.left;
        };
        for(const auto& record:ordered) {
            if(record.index<begin+values.size()) {values.back()=record.value;continue;}
            if(record.index!=begin+values.size()) {flush();begin=record.index;}
            values.push_back(record.value);
        }
        if(!values.empty())flush();
    };
    patch(roots_.buffer.Get(),roots);patch(tiles_.buffer.Get(),tiles);
    if(kind_==SelectionKind::Grass) {
        if(slotSpecies_.size()==rootCount_) {
            if(speciesRoots_.empty()&&!rootCount_)speciesRoots_.assign(kMaxSpecies,0);
            slotSpecies_.resize(rootSlots,kNoSpecies);
            if(!speciesRoots_.empty())for(const auto& update:roots) {
                auto& slot=slotSpecies_[update.index];if(slot!=kNoSpecies)--speciesRoots_[slot];
                slot=update.value.tile==~0u?kNoSpecies:static_cast<std::uint16_t>(OwnSpecies(update.value.root.species));
                if(slot!=kNoSpecies)++speciesRoots_[slot];
            }
        } else {slotSpecies_.clear();speciesRoots_.clear();}
    }
    rootCount_=rootSlots;tileCount_=tileSlots;
    return true;
}
}
