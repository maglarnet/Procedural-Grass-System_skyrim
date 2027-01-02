// SPDX-License-Identifier: GPL-3.0-only
#include "GrassPipeline.h"
#include "GrassPrograms.h"
#include "GrassSelectionShaders.h"
#include "Stereo.h"
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {Require(SUCCEEDED(hr),"optimization test HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
struct Gpu {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    explicit Gpu(D3D_DRIVER_TYPE driver) {HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));}
};
std::vector<std::uint8_t> Bytes(const Gpu& gpu,ID3D11Buffer* source,std::size_t count) {
    std::vector<std::uint8_t> out(count);if(!count)return out;
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(count);desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;HR(gpu.device->CreateBuffer(&desc,nullptr,&staging));
    const D3D11_BOX box{0,0,0,desc.ByteWidth,1,1};gpu.context->CopySubresourceRegion(staging.Get(),0,0,0,0,source,0,&box);
    D3D11_MAPPED_SUBRESOURCE mapped{};HR(gpu.context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
    std::memcpy(out.data(),mapped.pData,count);gpu.context->Unmap(staging.Get(),0);return out;
}
template<class T> std::vector<T> Read(const Gpu& gpu,ID3D11Buffer* source,std::size_t count) {
    const auto bytes=Bytes(gpu,source,count*sizeof(T));std::vector<T> out(count);if(count)std::memcpy(out.data(),bytes.data(),bytes.size());return out;
}
std::string Contents(ID3DBlob* blob) {return blob?std::string(static_cast<const char*>(blob->GetBufferPointer()),blob->GetBufferSize()):std::string{};}
struct Air {WindFrame wind;float frontsA[4]{1,0,0.8f,0.6f},frontsB[4]{0.35f,1,1.0f/520,1.0f/3200},burstA[4]{3,5,9,2},burstB[4]{1.0f/300,1.0f/400,1,0.9f},
    honamiA[4]{0,0,6,3},honamiB[4]{1.0f/90,1.0f/2600,0.8f,2},buffetA[4]{0,0,5,1},buffetB[4]{1.0f/700,0.7f,1.1f,1.05f};};
Air StormAir() {
    Air air;auto& w=air.wind;
    w.nowA[0]=0.2f;w.nowA[1]=260;w.nowA[2]=90;w.nowA[3]=0.4f;w.prevA[0]=0.2f;w.prevA[1]=240;w.prevA[2]=70;w.prevA[3]=0.38f;
    w.nowB[0]=40;w.nowB[1]=13;w.nowB[2]=0.7f;w.nowB[3]=60;w.prevB[0]=35;w.prevB[1]=12;w.prevB[2]=0.68f;w.prevB[3]=55;
    w.shape[0]=1;w.shape[1]=1.0f/(150*150);w.shape[2]=1.3f;w.shape[3]=1;w.scale[0]=1.0f/2500;w.scale[1]=1.0f/600;w.scale[2]=0.5f;w.scale[3]=0.45f;
    return air;
}
template<class T> void Blow(T& target,const Air& air) {
    target.SetWind(air.wind);target.SetFronts(air.frontsA,air.frontsB);target.SetBursts(air.burstA,air.burstB);target.SetHonami(air.honamiA,air.honamiB);target.SetBuffet(air.buffetA,air.buffetB);
}
Limits TierLimits() {
    Limits limits;limits.nearEnd=420;limits.middleEnd=640;limits.fourthStart=900;limits.farEnd=1500;limits.maxBlades=32768;limits.heightMin=40;limits.heightMax=60;return limits;
}
std::vector<Root> Field() {
    std::vector<Root> roots;
    for(unsigned i=0;i<900;++i)roots.push_back(Root{{static_cast<float>(i%30)*22-320+static_cast<float>(i%7),static_cast<float>(i/30)*40-20+static_cast<float>(i%5)*3,0},i*7919u+1});
    return roots;
}
View FieldView(bool reversed=false) {
    View view;view.position={0,-320,45};view.cull=true;view.view={1,0,0,0, 0,0,1,0, 0,1,0,0, 0,-45,320,1};
    const float n=1,f=4000;view.projection={1.2f,0,0,0, 0,1.8f,0,0, 0,0,reversed?n/(n-f):f/(f-n),1, 0,0,reversed?-n*f/(n-f):-n*f/(f-n),0};return view;
}
ComPtr<ID3DBlob> CompileSelection(const std::string& source,const char* entry) {
    ComPtr<ID3DBlob> code,said;
    const auto hr=D3DCompile(source.data(),source.size(),"Check.hlsl",nullptr,nullptr,entry,"cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_WARNINGS_ARE_ERRORS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&said);
    Require(SUCCEEDED(hr),"the reference selection compiles: "+Contents(said.Get()));return code;
}
// The programs every pipeline is made from, with one put in another's place while this lives.
struct Swapped {
    ComPtr<ID3DBlob>& place;ComPtr<ID3DBlob> kept;
    Swapped(ComPtr<ID3DBlob>& at,ComPtr<ID3DBlob> with):place(at),kept(at) {place=std::move(with);}
    ~Swapped() {place=kept;}
};
Programs& Shared() {std::string error;const auto* programs=PreparePrograms(error);Require(programs!=nullptr,error);return const_cast<Programs&>(*programs);}
ComPtr<ID3DBlob> WholeWindExpand() {
    std::string source=SelectionSource;const std::string asked="root.seed,lod<2,bendNow",always="root.seed,true,bendNow";
    const auto at=source.find(asked);Require(at!=std::string::npos,"Expand asks for the last frame's air by tier");
    source.replace(at,asked.size(),always);return CompileSelection(source,"Expand");
}
struct Target {
    static constexpr unsigned kWidth=384,kHeight=256;
    const Gpu& gpu;
    ComPtr<ID3D11Texture2D> colour,motion,depth;ComPtr<ID3D11RenderTargetView> colourView,motionView;ComPtr<ID3D11DepthStencilView> depthView;
    explicit Target(const Gpu& g,DXGI_FORMAT depthFormat=DXGI_FORMAT_D32_FLOAT):gpu(g) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=kWidth;desc.Height=kHeight;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;HR(g.device->CreateTexture2D(&desc,nullptr,&colour));HR(g.device->CreateRenderTargetView(colour.Get(),nullptr,&colourView));
        desc.Format=DXGI_FORMAT_R16G16_FLOAT;HR(g.device->CreateTexture2D(&desc,nullptr,&motion));HR(g.device->CreateRenderTargetView(motion.Get(),nullptr,&motionView));
        desc.Format=depthFormat;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;HR(g.device->CreateTexture2D(&desc,nullptr,&depth));HR(g.device->CreateDepthStencilView(depth.Get(),nullptr,&depthView));
    }
    void Clear(bool reversed=false) const {
        const float ground[4]{0.2f,0.25f,0.1f,0.5f},still[4]{};gpu.context->ClearRenderTargetView(colourView.Get(),ground);gpu.context->ClearRenderTargetView(motionView.Get(),still);
        gpu.context->ClearDepthStencilView(depthView.Get(),D3D11_CLEAR_DEPTH,reversed?0.0f:1.0f,0);
        const D3D11_VIEWPORT port{0,0,static_cast<float>(kWidth),static_cast<float>(kHeight),0,1};gpu.context->RSSetViewports(1,&port);
    }
    std::vector<std::uint8_t> Texels(ID3D11Texture2D* texture,unsigned size) const {
        D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> back;HR(gpu.device->CreateTexture2D(&desc,nullptr,&back));gpu.context->CopyResource(back.Get(),texture);
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(gpu.context->Map(back.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::vector<std::uint8_t> out(static_cast<std::size_t>(kWidth)*kHeight*size);
        for(unsigned y=0;y<kHeight;++y)std::memcpy(out.data()+static_cast<std::size_t>(y)*kWidth*size,static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(y)*mapped.RowPitch,static_cast<std::size_t>(kWidth)*size);
        gpu.context->Unmap(back.Get(),0);return out;
    }
    struct Picture {std::vector<std::uint8_t> colour,motion,depth;bool operator==(const Picture&) const=default;};
    Picture Take() const {return {Texels(colour.Get(),8),Texels(motion.Get(),4),Texels(depth.Get(),4)};}
};
unsigned Differing(const std::vector<std::uint8_t>& a,const std::vector<std::uint8_t>& b,unsigned size) {
    unsigned n=0;for(std::size_t i=0;i+size<=a.size();i+=size)n+=std::memcmp(a.data()+i,b.data()+i,size)!=0;return n;
}
Constants FieldConstants(const View& view,bool motion) {
    Constants c{};std::memcpy(c.view,view.view.data(),64);std::memcpy(c.projection,view.projection.data(),64);c.time=3.7f;c.prevAdjust[3]=3.68f;
    auto product=[&](float (&out)[16],float shift) {
        for(int i=0;i<4;++i)for(int j=0;j<4;++j) {float s=0;for(int k=0;k<4;++k)s+=(view.view[static_cast<std::size_t>(i*4+k)]+(i==3&&k==0?shift:0))*view.projection[static_cast<std::size_t>(k*4+j)];out[i*4+j]=s;}
    };
    product(c.viewProjNow,0);product(c.viewProjPrev,2.5f);c.motion[1]=motion?1.0f:0.0f;c.motion[2]=0.25f;return c;
}
// The first draw makes the selection, which forgets what was set before it; so each picture is a second draw, as every frame after the first is.
template<class Set> void DrawSecond(const Gpu& gpu,const Target& target,Pipeline& pipeline,const World& world,const View& view,const Constants& constants,Set&& set) {
    std::string error;
    for(int round=0;round<2;++round) {set();target.Clear();Require(pipeline.DrawGenerated(gpu.context.Get(),target.colourView.Get(),target.depthView.Get(),world,view,constants,false,error),error);}
}
void CheckExpandWind(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);std::string error;const auto limits=TierLimits();const auto view=FieldView();
    World world(limits);world.Reset(1);world.Insert(1,Field(),{});
    auto& programs=Shared();const auto whole=WholeWindExpand();
    struct Blades {SelectionStats stats;std::vector<Blade> all;};
    auto select=[&] {
        Selection selection;Require(selection.Create(gpu.device.Get(),limits,error),error);Require(selection.Upload(gpu.context.Get(),world.Capture(),error),error);
        Blow(selection,StormAir());Require(selection.Run(gpu.context.Get(),view,error),error);
        Blades out;out.stats=Read<SelectionStats>(gpu,selection.Statistics(),1)[0];
        out.all=Read<Blade>(gpu,selection.BladeBuffer(),out.stats.blades[0]+out.stats.blades[1]+out.stats.blades[2]+out.stats.blades[3]);return out;
    };
    const auto lean=select();const auto full=[&]{Swapped old(programs.compute[5],whole);return select();}();
    Require(std::memcmp(&lean.stats,&full.stats,sizeof(lean.stats))==0&&lean.all.size()==full.all.size(),"the same blades are picked");
    for(unsigned l=0;l<4;++l)Require(lean.stats.blades[l]>50,"the field has blades in every tier (tier "+std::to_string(l)+": "+std::to_string(lean.stats.blades[l])+")");
    const std::size_t close=lean.stats.blades[0]+lean.stats.blades[1];unsigned moving=0,left=0;
    for(std::size_t i=0;i<lean.all.size();++i) {
        auto a=lean.all[i];const auto& b=full.all[i];
        if(i<close)moving+=a.windPrev!=a.windNow;
        else {Require(a.windPrev==a.windNow,"a blade of the further tiers carries this frame's air twice");left+=b.windPrev!=b.windNow;a.windPrev=b.windPrev;}
        Require(std::memcmp(&a,&b,sizeof(a))==0,"blade "+std::to_string(i)+" is the one the whole calculation makes, bit for bit"+(i<close?"":", but for the last frame's air"));
    }
    Require(moving>close/2&&left>(lean.all.size()-close)/2,"the air moves between the two frames in both halves of the field");
    const Target target(gpu);const auto constants=FieldConstants(view,true);
    auto draw=[&] {
        Pipeline pipeline;Require(pipeline.Create(gpu.device.Get(),limits.maxBlades,error),error);pipeline.SetMotionTarget(target.motionView.Get());
        DrawSecond(gpu,target,pipeline,world,view,constants,[&]{Blow(pipeline,StormAir());});
        const auto stats=Read<SelectionStats>(gpu,pipeline.GrassSelection().Statistics(),1)[0];const auto drawn=Read<Blade>(gpu,pipeline.GrassSelection().BladeBuffer(),stats.blades[0]);
        Require(std::ranges::any_of(drawn,[](const Blade& b){return b.windNow&&b.windPrev!=b.windNow;}),"the drawn blades stand in the wind");return target.Take();
    };
    const auto leanPicture=draw();const auto fullPicture=[&]{Swapped old(programs.compute[5],whole);return draw();}();
    unsigned motion=0;for(std::size_t i=0;i<leanPicture.motion.size();i+=4)motion+=leanPicture.motion[i]||leanPicture.motion[i+1]||leanPicture.motion[i+2]||leanPicture.motion[i+3];
    Require(motion>500,"motion vectors are drawn ("+std::to_string(motion)+" pixels)");
    Require(leanPicture==fullPicture,"colour, motion vectors and depth are the whole calculation's, bit for bit ("+std::to_string(Differing(leanPicture.colour,fullPicture.colour,8))+", "+
        std::to_string(Differing(leanPicture.motion,fullPicture.motion,4))+", "+std::to_string(Differing(leanPicture.depth,fullPicture.depth,4))+" pixels apart)");
    std::cout<<"Expand: "<<lean.all.size()-close<<" further blades skip the last frame's air, "<<close<<" near ones keep it; blades and picture the same bit for bit: PASS\n";
}
// ---- the depth pass and the colour pass after it
// A cut-out leaf with its mips; `complex` is a complex grass atlas, colours over normals.
ComPtr<ID3D11ShaderResourceView> Leaf(const Gpu& gpu,bool complex) {
    std::vector<std::vector<std::uint32_t>> mips(1);unsigned side=64;
    for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x) {
        const unsigned row=complex?(y%(side/2))*2:y;const double v=std::sin(x*0.5+std::sin(row*0.2)*3)*std::cos(row*0.4+x*0.1);
        auto texel=static_cast<std::uint32_t>(std::clamp(v*400+150,0.0,255.0))<<24|(40+(x*7+row)%60)<<16|(120+(x+row*3)%90)<<8|(60+(x*5)%80);
        if(complex&&y>=side/2) {
            const double nx=0.4*std::sin(x*0.6),ny=0.4*std::cos(row*0.4),nz=std::sqrt(1-nx*nx-ny*ny);auto packed=[](double n){return static_cast<std::uint32_t>(n*127.5+128);};
            texel=200u<<24|packed(nz)<<16|packed(ny)<<8|packed(nx);
        }
        mips[0].push_back(texel);
    }
    for(unsigned s=side/2;s;s/=2) {
        std::vector<std::uint32_t> mip;const auto& up=mips.back();
        for(unsigned y=0;y<s;++y)for(unsigned x=0;x<s;++x) {std::uint32_t texel=0;for(unsigned k=0;k<32;k+=8) {unsigned sum=0;for(unsigned j=0;j<4;++j)sum+=(up[(y*2+j/2)*s*2+x*2+j%2]>>k)&255;texel|=(sum/4)<<k;}mip.push_back(texel);}
        mips.push_back(std::move(mip));
    }
    std::vector<D3D11_SUBRESOURCE_DATA> initial;for(std::size_t i=0;i<mips.size();++i)initial.push_back({mips[i].data(),static_cast<UINT>(side>>i)*4,0});
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=side;desc.MipLevels=static_cast<UINT>(mips.size());desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;HR(gpu.device->CreateTexture2D(&desc,initial.data(),&texture));ComPtr<ID3D11ShaderResourceView> view;HR(gpu.device->CreateShaderResourceView(texture.Get(),nullptr,&view));return view;
}
// Blades of two styles and three plants: one without a texture, one cut out of a plain one and one of a complex atlas.
struct Meadow {
    const Gpu& gpu;Limits limits;World world{limits};std::shared_ptr<const PlantSet> plants;ComPtr<ID3D11ShaderResourceView> plain,complex;
    explicit Meadow(const Gpu& g,const Limits& l=TierLimits()):gpu(g),limits(l),plain(Leaf(g,false)),complex(Leaf(g,true)) {
        auto roots=Field();for(std::size_t i=0;i<roots.size();++i)roots[i].species=i%7==3?1:i%7==5?2:i%11==4?3:i%5==0?4:0;
        world.Reset(3);world.Insert(3,roots,{});
        PlantAsset plant;plant.height=46;plant.radius=14;plant.foldLimitDegrees=80;plant.branchAmplitude=1.5f;plant.flutterAmplitude=0.6f;plant.flutterFrequency=1.3f;plant.scaleMin=0.8f;plant.scaleMax=1.3f;
        std::array<std::vector<PlantVertex>,3> lods;
        for(unsigned l=0;l<3;++l)for(unsigned card=0;card<6-l*2;++card) {
            const float turn=static_cast<float>(card)*1.05f,c=std::cos(turn),s=std::sin(turn);
            auto corner=[&](float x,float z) {
                PlantVertex v;v.position[0]=x*c;v.position[1]=x*s;v.position[2]=z;v.normal[0]=-s;v.normal[1]=c;v.normal[2]=0.2f;v.color[0]=0.5f;v.color[1]=0.7f;v.color[2]=0.3f;v.translucency=0.4f;
                v.branch=z/46;v.flutter=std::abs(x)/14;v.phase=turn;v.foliage=1;v.surface[0]=x<0?0.0f:1.0f;v.surface[1]=1-z/46;return v;
            };
            for(const auto& v:{corner(-14,0),corner(14,0),corner(14,46),corner(-14,0),corner(14,46),corner(-14,46)})lods[l].push_back(v);
        }
        plant.variants.push_back(lods);auto bare=plant,one=plant,two=plant;bare.id="bare";one.id="one";two.id="two";one.texture="textures\\one.dds";two.texture="textures\\two.dds";one.alpha=0.5f;two.alpha=0.45f;
        plants=std::make_shared<const PlantSet>(BuildPlantSet(std::vector<PlantAsset>{bare,one,two},1));
    }
    void Ready(Pipeline& pipeline,const Constants& constants,const Target& target) const {
        std::string error;Require(pipeline.Create(gpu.device.Get(),limits.maxBlades,error),error);
        std::array<SpeciesRow,4> rows;rows.fill(MakeSpeciesRow(constants,limits));for(unsigned p=0;p<3;++p)rows[p].extra[2]=static_cast<float>(p+1);rows[3].head[3]=0.8f;rows[3].dims[1]=70;
        pipeline.SetSpecies(rows);pipeline.SetPlants(plants);pipeline.SetPlantTextures({nullptr,plain.Get(),complex.Get()});pipeline.SetMotionTarget(target.motionView.Get());
    }
    void Pass(Pipeline& pipeline,const Target& target,const Constants& constants,const View& view,bool reversed,DrawPass pass) const {
        std::string error;if(pass!=DrawPass::ColourOnly) {Blow(pipeline,StormAir());target.Clear(reversed);}
        Require(pass==DrawPass::ColourOnly?pipeline.DrawSelected(gpu.context.Get(),target.colourView.Get(),target.depthView.Get(),view,constants,reversed,error):
            pipeline.DrawGenerated(gpu.context.Get(),target.colourView.Get(),target.depthView.Get(),world,view,constants,reversed,error,pass),error);
    }
};
template<class T> std::string NameOf(T* object) {
    char name[64]{};UINT size=sizeof(name)-1;return object&&SUCCEEDED(object->GetPrivateData(WKPDID_D3DDebugObjectName,&size,name))?std::string(name,size):std::string{};
}
// What one indirect draw was set up with.
struct Drawn {
    std::string vertex,pixel;D3D11_COMPARISON_FUNC test{};bool writes{};float motion{};
    bool Plant() const {return vertex=="NMN_Grass.PlantVS";}
};
Drawn Look(const Gpu& gpu) {
    Drawn out;auto* c=gpu.context.Get();
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;c->VSGetShader(&vs,nullptr,nullptr);c->PSGetShader(&ps,nullptr,nullptr);out.vertex=NameOf(vs.Get());out.pixel=NameOf(ps.Get());
    ComPtr<ID3D11DepthStencilState> state;UINT reference{};c->OMGetDepthStencilState(&state,&reference);Require(state!=nullptr,"a draw has a depth state of its own");
    D3D11_DEPTH_STENCIL_DESC desc{};state->GetDesc(&desc);Require(desc.DepthEnable!=FALSE,"every draw looks at the depth");out.test=desc.DepthFunc;out.writes=desc.DepthWriteMask==D3D11_DEPTH_WRITE_MASK_ALL;
    ComPtr<ID3D11Buffer> frame;c->VSGetConstantBuffers(0,1,&frame);const auto constants=Read<Constants>(gpu,frame.Get(),1);out.motion=constants[0].motion[1];
    return out;
}
// The test build of GrassPipeline calls this in place of DrawInstancedIndirect.
using ObserveDraw=std::function<void(const std::function<void()>&)>;
ObserveDraw observer;
struct Observe {
    explicit Observe(ObserveDraw callback) {observer=std::move(callback);}
    ~Observe() {observer={};}
};
template<class Run> std::vector<Drawn> Draws(const Gpu& gpu,Run&& run) {
    std::vector<Drawn> out;Observe watch([&](const auto& draw){out.push_back(Look(gpu));draw();});
    run();return out;
}
void CheckDepthSplit(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);const Meadow meadow(gpu);const Target fine(gpu),coarse(gpu,DXGI_FORMAT_D24_UNORM_S8_UINT);unsigned scenes=0,blades=0,leaves=0;
    for(const Target* to:{&fine,&coarse})for(const bool reversed:{false,true})for(const bool motion:{true,false}) {
        if(to==&coarse&&!motion)continue;
        const Target& target=*to;
        const auto view=FieldView(reversed);const auto constants=FieldConstants(view,motion);const auto loose=reversed?D3D11_COMPARISON_GREATER_EQUAL:D3D11_COMPARISON_LESS_EQUAL;
        Pipeline whole;meadow.Ready(whole,constants,target);for(int round=0;round<2;++round)meadow.Pass(whole,target,constants,view,reversed,DrawPass::Full);
        const auto full=target.Take();target.Clear(reversed);const auto empty=target.Take();
        Require(Differing(full.colour,empty.colour,8)>5000&&(Differing(full.motion,empty.motion,4)>5000)==motion,"the meadow is drawn, with motion vectors only when asked for");
        const auto stats=Read<SelectionStats>(gpu,whole.GrassSelection().Statistics(),1)[0];
        for(unsigned l=0;l<4;++l)Require(stats.blades[l]>50&&(l>2||stats.plants[l]>10),"blades and plants stand in every tier ("+std::to_string(l)+": "+std::to_string(stats.blades[l])+")");
        for(const unsigned tiers:{0u,1u,2u,3u}) {
            const std::string what=std::string(to==&fine?"32":"24")+" bit "+(reversed?"reversed":"forward")+" depth, "+(motion?"with":"without")+" motion, "+std::to_string(tiers)+" tiers early: ";
            Pipeline split;meadow.Ready(split,constants,target);split.SetDepthTiers(tiers);
            for(int round=0;round<2;++round) {
                const auto early=Draws(gpu,[&]{meadow.Pass(split,target,constants,view,reversed,DrawPass::DepthOnly);});const auto between=target.Take();
                const auto later=Draws(gpu,[&]{meadow.Pass(split,target,constants,view,reversed,DrawPass::ColourOnly);});
                Require(between.colour==empty.colour&&between.motion==empty.motion,what+"the depth pass draws no colour");
                Require((between.depth==empty.depth)==(tiers==0)&&early.empty()==(tiers==0),what+"with no tiers the depth pass draws nothing, else it does");
                unsigned grass=0,plants=0;
                for(const auto& d:early) {
                    Require(d.motion==0&&d.test==loose&&d.writes,what+"the depth pass writes depth and never works out the last frame");
                    if(d.Plant()) {++plants;Require(d.pixel=="NMN_Grass.PlantDepthPS"||d.pixel=="NMN_Grass.PlantDepthTexturedPS",what+"plants only have their holes cut ("+d.pixel+")");}
                    else {++grass;Require(d.pixel.empty(),what+"blades have no pixel shader at all ("+d.pixel+")");}
                }
                Require(grass==tiers&&(plants>=3)==(tiers>0),what+"the depth pass has its tiers of blades, and the plants ("+std::to_string(grass)+", "+std::to_string(plants)+")");
                unsigned tier=0;
                for(const auto& d:later) {
                    const bool equal=!d.Plant()&&tier++<tiers;if(!d.Plant())++blades;else ++leaves;
                    Require(d.motion==(motion?1.0f:0.0f)&&d.test==(equal?D3D11_COMPARISON_EQUAL:loose)&&d.writes==!equal,what+"colour goes only where the early depth is the blade's own, and the rest is drawn as ever (tier "+std::to_string(tier)+")");
                    Require(d.pixel!="NMN_Grass.PlantDepthPS"&&d.pixel!="NMN_Grass.PlantDepthTexturedPS"&&!d.pixel.empty(),what+"colour is drawn with the whole pixel shader");
                }
                Require(tier==4,what+"all four tiers of blades are coloured");
                if(round) {
                    const auto got=target.Take();
                    Require(got==full,what+"colour, motion vectors and depth are the single pass's, bit for bit ("+std::to_string(Differing(got.colour,full.colour,8))+", "+std::to_string(Differing(got.motion,full.motion,4))+", "+std::to_string(Differing(got.depth,full.depth,4))+" pixels apart)");
                }
            }
            ++scenes;
        }
    }
    std::cout<<"Depth pass: "<<scenes<<" scenes drawn in two passes as in one, bit for bit; near blades only where the depth equals ("<<blades<<" blade and "<<leaves<<" plant draws looked at): PASS\n";
}
// A pool that begins some way out, as the far one does, leaves out its early depth only when it has nothing in the tiers asked for.
void CheckEarlyTiers(D3D_DRIVER_TYPE driver) {
    auto pool=[](float begins) {Limits l;l.nearEnd=2500;l.middleEnd=6500;l.farEnd=24000;l.minDrawRange=begins;return l;};
    struct Case {float begins;unsigned asked,early;const char* what;};
    for(const auto& c:{Case{0,1,1,"the near pool"},{0,2,2,"the near pool"},{0,3,3,"the near pool"},{0,0,0,"no tiers"},{6400,1,0,"8000 units of terrain grass: the far pool begins at 6400, past the near tier"},
        {6400,2,2,"but 100 units inside the middle one"},{6400,3,3,"and in the far one"},{6499,2,2,"one unit inside"},{6500,2,0,"where the middle tier ends"},{8000,2,0,"10000 units of terrain grass"},{8000,3,3,"10000 units of terrain grass"},
        {2400,1,1,"3000 units of terrain grass: 100 units inside the near tier"},{2500,1,0,"where the near tier ends"},{400,1,1,"500 units of terrain grass"}})
        Require(EarlyTiers(pool(c.begins),c.asked)==c.early,std::string(c.what)+" ("+std::to_string(c.begins)+", "+std::to_string(c.asked)+" asked for): "+std::to_string(EarlyTiers(pool(c.begins),c.asked))+" early tiers");
    const Gpu gpu(driver);const Target target(gpu);const auto view=FieldView();const auto constants=FieldConstants(view,true);target.Clear();const auto empty=target.Take();unsigned overlaps=0;
    for(const float begins:{400.0f,560.0f,700.0f}) { // in the near tier, the middle one and the far one
        auto limits=TierLimits();limits.minDrawRange=begins;limits.fadeInRange=40;const Meadow meadow(gpu,limits);
        Pipeline whole;meadow.Ready(whole,constants,target);for(int round=0;round<2;++round)meadow.Pass(whole,target,constants,view,false,DrawPass::Full);const auto full=target.Take();
        const auto stats=Read<SelectionStats>(gpu,whole.GrassSelection().Statistics(),1)[0];
        Require((stats.blades[0]>0)==(begins<limits.nearEnd)&&(stats.blades[1]>0)==(begins<limits.middleEnd)&&stats.blades[2]>50,"the pool has blades from where it begins ("+std::to_string(stats.blades[0])+", "+std::to_string(stats.blades[1])+", "+std::to_string(stats.blades[2])+")");
        for(const unsigned tiers:{1u,2u,3u}) {
            const std::string what="a pool from "+std::to_string(begins)+", "+std::to_string(tiers)+" tiers early: ";const bool inside=begins<(tiers==1?limits.nearEnd:tiers==2?limits.middleEnd:limits.farEnd);
            Pipeline split;meadow.Ready(split,constants,target);split.SetDepthTiers(tiers);meadow.Pass(split,target,constants,view,false,DrawPass::DepthOnly);
            const auto early=Draws(gpu,[&]{meadow.Pass(split,target,constants,view,false,DrawPass::DepthOnly);});const auto between=target.Take();
            const auto grass=static_cast<unsigned>(std::ranges::count_if(early,[](const Drawn& d){return !d.Plant();})),plants=static_cast<unsigned>(early.size())-grass;
            Require(grass==(inside?tiers:0)&&(plants>0)==inside,what+"blades and plants "+(inside?"go in early":"wait for the colour pass")+" ("+std::to_string(grass)+", "+std::to_string(plants)+")");
            Require((Differing(between.depth,empty.depth,4)>50)==inside,what+std::to_string(Differing(between.depth,empty.depth,4))+" pixels of early depth");overlaps+=inside;
            meadow.Pass(split,target,constants,view,false,DrawPass::ColourOnly);Require(target.Take()==full,what+"the picture is the single pass's, bit for bit");
        }
    }
    Require(overlaps==6,"both kinds of pool were drawn");
    std::cout<<"Depth pass: a pool from 6400 units has early depth with the middle tier (to 6500) and none with the near one; left out only where it has nothing: PASS\n";
}
// The place of every vertex, as the rasterizer gets it, from both passes.
void CheckDepthPositions(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);const Meadow meadow(gpu);const Target target(gpu);auto* c=gpu.context.Get();const auto& programs=Shared();
    const D3D11_SO_DECLARATION_ENTRY entry{0,"SV_Position",0,0,4,0};const UINT stride=16;constexpr UINT kBytes=32u<<20;
    auto tap=[&](ID3DBlob* code) {ComPtr<ID3D11GeometryShader> made;HR(gpu.device->CreateGeometryShaderWithStreamOutput(code->GetBufferPointer(),code->GetBufferSize(),&entry,1,&stride,1,0,nullptr,&made));return made;};
    const auto grass=tap(programs.vertex.Get()),plant=tap(programs.plantVertex.Get());
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=kBytes;desc.BindFlags=D3D11_BIND_STREAM_OUTPUT;ComPtr<ID3D11Buffer> places;HR(gpu.device->CreateBuffer(&desc,nullptr,&places));
    const D3D11_QUERY_DESC asked{D3D11_QUERY_SO_STATISTICS,0};ComPtr<ID3D11Query> query;HR(gpu.device->CreateQuery(&asked,&query));
    struct Places {bool plant{};bool equal{};std::vector<std::uint32_t> bits;};
    std::size_t vertices[2]{};
    for(const bool stereo:{false,true})for(const bool reversed:{false,true}) {
        auto view=FieldView(reversed);
        View left=view,right=view;
        if(stereo) {
            left.view[12]=2.2f;right.view[12]=-2.2f;left.projection[8]=0.08f;right.projection[8]=-0.08f;
            Require(Stereo::Combine(left,right,view),"the eyes share a selection");
        }
        const Constants constants[]{FieldConstants(left,true),FieldConstants(right,true)};
        const float width=stereo?Target::kWidth*0.5f:Target::kWidth;
        const D3D11_VIEWPORT ports[]{{0,0,width,Target::kHeight,0,1},{width,0,width,Target::kHeight,0,1}};
        Pipeline pipeline;meadow.Ready(pipeline,constants[0],target);pipeline.SetDepthTiers(3);
        std::string error;
        auto submit=[&](DrawPass pass,unsigned eye,const Target& to,const D3D11_VIEWPORT& port) {
            auto* colour=to.colourView.Get();auto* depth=to.depthView.Get();
            if(pass==DrawPass::ColourOnly)Require(pipeline.DrawSelected(c,colour,depth,view,constants[eye],reversed,error,&port,eye!=0),error);
            else if(eye)Require(pipeline.DrawAgain(c,colour,depth,view,constants[eye],reversed,error,pass,&port),error);
            else {
                Blow(pipeline,StormAir());to.Clear(reversed);
                Require(pipeline.DrawGenerated(c,colour,depth,meadow.world,view,constants[eye],reversed,error,pass,&port),error);
            }
        };
        auto caught=[&](DrawPass pass,unsigned eye) {
            std::vector<Places> out;
            Observe watch([&](const auto& draw) {
                const auto state=Look(gpu);Places p;p.plant=state.Plant();p.equal=state.test==D3D11_COMPARISON_EQUAL;
                D3D11_VIEWPORT port{};UINT count=1;c->RSGetViewports(&count,&port);
                ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,&depth);
                Require(depth==target.depthView&&std::memcmp(&port,&ports[eye],sizeof(port))==0,"each draw uses its eye's viewport and depth target");
                const UINT start=0;ID3D11Buffer* to=places.Get();
                c->GSSetShader(p.plant?plant.Get():grass.Get(),nullptr,0);c->SOSetTargets(1,&to,&start);c->Begin(query.Get());draw();c->End(query.Get());to=nullptr;c->SOSetTargets(1,&to,&start);c->GSSetShader(nullptr,nullptr,0);
                D3D11_QUERY_DATA_SO_STATISTICS said{};HRESULT hr;
                while((hr=c->GetData(query.Get(),&said,sizeof(said),0))==S_FALSE)Sleep(0);
                HR(hr);
                Require(said.NumPrimitivesWritten==said.PrimitivesStorageNeeded,"every vertex fits the buffer");
                p.bits=Read<std::uint32_t>(gpu,places.Get(),static_cast<std::size_t>(said.NumPrimitivesWritten)*12);out.push_back(std::move(p));
            });
            submit(pass,eye,target,ports[eye]);return out;
        };
        const unsigned eyes=stereo?2:1;
        for(int round=0;round<2;++round)for(unsigned eye=0;eye<eyes;++eye)submit(DrawPass::Full,eye,target,ports[eye]);
        const auto whole=target.Take();
        std::vector<Places> early[2];
        for(unsigned eye=0;eye<eyes;++eye)early[eye]=caught(DrawPass::DepthOnly,eye);
        for(unsigned eye=0;eye<eyes;++eye) {
            const auto later=caught(DrawPass::ColourOnly,eye);
            std::size_t at=0,seen=0;unsigned tier=0;
            for(const auto& draw:later) {
                Require(draw.equal==(!draw.plant&&tier<3),"only this eye's three early tiers test equal");
                if(!draw.plant&&tier++==3)continue;
                Require(at<early[eye].size()&&early[eye][at].plant==draw.plant,"both passes submit the same early draws");
                const auto& bits=early[eye][at++].bits;
                Require(bits==draw.bits,"SV_Position agrees bit for bit for each eye");
                seen+=bits.size()/4;
            }
            Require(at==early[eye].size()&&tier==4&&seen>50000,"each eye has a full set of vertices");
            vertices[stereo]+=seen;
        }
        // Stream output inserts a geometry stage. Compare pictures with the game's
        // unmodified rasterization path, and use that stage only to read SV_Position.
        for(auto pass:{DrawPass::DepthOnly,DrawPass::ColourOnly})for(unsigned eye=0;eye<eyes;++eye)submit(pass,eye,target,ports[eye]);
        const auto split=target.Take();
        Require(split==whole,"single and split passes differ in colour, motion or depth ("+
            std::to_string(Differing(split.colour,whole.colour,8))+", "+std::to_string(Differing(split.motion,whole.motion,4))+", "+
            std::to_string(Differing(split.depth,whole.depth,4))+" pixels, "+std::to_string(eyes)+" eyes)");
        if(!stereo)continue;
        const Target other(gpu);other.Clear(reversed);
        for(unsigned trial=0;trial<3;++trial) {
            for(unsigned eye=0;eye<2;++eye)submit(DrawPass::DepthOnly,eye,target,ports[eye]);
            for(unsigned eye=0;eye<2;++eye) {
                const auto& to=trial==0&&eye==0?other:target;
                auto port=ports[eye];if(trial==1&&eye==1)port.Width-=1;
                const auto draws=Draws(gpu,[&]{submit(DrawPass::ColourOnly,eye,to,port);});
                const auto equal=std::ranges::count_if(draws,[](const Drawn& d){return d.test==D3D11_COMPARISON_EQUAL;});
                Require(equal==(trial==eye?0:3),"another target or viewport invalidates only the affected eye");
            }
        }
    }
    Require(vertices[0]==180540,"the meadow has 180540 vertices, got "+std::to_string(vertices[0]));
    std::cout<<"Depth pass: "<<vertices[0]<<" vertices of blades and plants, 0 ULP apart: PASS\n";
    std::cout<<"Stereo: "<<vertices[1]<<" vertices, 0 ULP apart, both eyes match single-pass colour, motion and depth bit for bit: PASS\n";
}
void CheckStereoPool(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);const Target target(gpu);const auto view=FieldView();auto limits=TierLimits();limits.minDrawRange=560;
    const Meadow meadow(gpu,limits);auto left=FieldConstants(view,true),right=left;right.view[12]-=4;
    const D3D11_VIEWPORT ports[]{{0,0,192,256,0,1},{192,0,192,256,0,1}};
    Pipeline pipeline;meadow.Ready(pipeline,left,target);pipeline.StagePlacement(limits,meadow.world.Capture(),false);
    auto* c=gpu.context.Get();auto* colour=target.colourView.Get();auto* depth=target.depthView.Get();std::string error;
    auto pass=[&](DrawPass p) {
        target.Clear();Blow(pipeline,StormAir());
        Require(pipeline.DrawStaged(c,colour,depth,view,left,false,error,p,&ports[0]),error);
        Require(pipeline.DrawAgain(c,colour,depth,view,right,false,error,p,&ports[1]),error);
    };
    pass(DrawPass::Full);pass(DrawPass::Full);const auto whole=target.Take();
    for(unsigned tiers:{1u,2u}) {
        pipeline.SetDepthTiers(tiers);
        const auto early=Draws(gpu,[&]{pass(DrawPass::DepthOnly);});
        Require(early.empty()==(tiers==1),"the staged pool begins in the middle tier");
        for(unsigned eye=0;eye<2;++eye) {
            const auto draws=Draws(gpu,[&]{Require(pipeline.DrawSelected(c,colour,depth,view,eye?right:left,false,error,&ports[eye],eye!=0),error);});
            Require(!draws.empty()&&std::ranges::count_if(draws,[](const Drawn& d){return d.test==D3D11_COMPARISON_EQUAL;})==(tiers==1?0:2),"both eyes respect the pool boundary");
        }
        Require(target.Take()==whole,"skipping early depth preserves both halves of the staged pool");
    }
    std::cout<<"Stereo: staged pool skips early depth only beyond the requested tiers: PASS\n";
}
void CheckDepthHolds(D3D_DRIVER_TYPE driver) {
    const Gpu gpu(driver);const Meadow meadow(gpu);const Target target(gpu),other(gpu);const auto view=FieldView();const auto constants=FieldConstants(view,true);
    auto& programs=Shared();
    auto early=[&] {
        Pipeline pipeline;meadow.Ready(pipeline,constants,target);pipeline.SetDepthTiers(3);for(int round=0;round<2;++round)meadow.Pass(pipeline,target,constants,view,false,DrawPass::DepthOnly);return target.Take().depth;
    };
    const auto lean=early();const auto whole=[&]{Swapped bare(programs.plantPixelDepth,programs.plantPixel),cut(programs.plantPixelDepthTextured,programs.plantPixelTextured);return early();}();
    const auto uncut=[&]{Swapped cut(programs.plantPixelDepthTextured,programs.plantPixelDepth);return early();}();
    Require(lean==whole,"the depth pass's own plant shader cuts the same holes as the whole one ("+std::to_string(Differing(lean,whole,4))+" pixels apart)");
    Require(Differing(lean,uncut,4)>500,"and there are holes to cut ("+std::to_string(Differing(lean,uncut,4))+" pixels)");
    // The early depth is one colour pass's, with the same constants, into the same place; anything else draws as ever.
    Pipeline pipeline;meadow.Ready(pipeline,constants,target);pipeline.SetDepthTiers(2);std::string error;
    auto equals=[&](const Target& to,const Constants& with,unsigned wide) {
        const D3D11_VIEWPORT port{0,0,static_cast<float>(wide),static_cast<float>(Target::kHeight),0,1};gpu.context->RSSetViewports(1,&port);
        unsigned n=0;for(const auto& d:Draws(gpu,[&]{meadow.Pass(pipeline,to,with,view,false,DrawPass::ColourOnly);}))n+=d.test==D3D11_COMPARISON_EQUAL;return n;
    };
    auto depth=[&]{meadow.Pass(pipeline,target,constants,view,false,DrawPass::DepthOnly);};depth();
    depth();Require(equals(target,constants,Target::kWidth)==2,"a colour pass after the depth pass trusts its two tiers");
    Require(equals(target,constants,Target::kWidth)==0,"a second colour pass trusts none");
    auto moved=constants;moved.time+=0.01f;depth();Require(equals(target,moved,Target::kWidth)==0,"nor does one with other constants");
    depth();other.Clear();Require(equals(other,constants,Target::kWidth)==0,"nor one into another depth buffer");
    depth();Require(equals(target,constants,Target::kWidth/2)==0,"nor one into another part of it");
    depth();meadow.Pass(pipeline,target,constants,view,false,DrawPass::Full);
    Require(equals(target,constants,Target::kWidth)==0,"a new selection invalidates the previous depth even with identical constants");
    depth();Require(equals(target,constants,Target::kWidth)==2,"and the next frame's is trusted again");
    std::cout<<"Depth pass: plants cut out by a shader of their own exactly as by the whole one; its depth is trusted once, for the same frame and target only: PASS\n";
}
}
namespace NMN::Grass {
void DrawIndirect(ID3D11DeviceContext* context,ID3D11Buffer* args,UINT offset) {
    auto draw=[&]{context->DrawInstancedIndirect(args,offset);};
    if(observer)observer(draw);else draw();
}
}
void CheckOptimized(D3D_DRIVER_TYPE driver) {
    CheckExpandWind(driver);CheckDepthSplit(driver);CheckEarlyTiers(driver);CheckDepthPositions(driver);CheckStereoPool(driver);CheckDepthHolds(driver);
}
