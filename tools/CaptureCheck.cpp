// SPDX-License-Identifier: GPL-3.0-only
#include "HeightCapture.h"
#include "FarObjects.h"
#include "FarGround.h"
#include "GrassSpecies.h"
#include "StateGuard.h"
#include <wrl/client.h>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {if(FAILED(hr))throw std::runtime_error("D3D HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
// Readbacks are never waited for, so the test asks again until they are in. On a busy computer the software device takes its time: give it half a minute, not a number of tries.
void Arrive(ID3D11DeviceContext* context,HeightCapture& capture,std::vector<CaptureResult>& results) {
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    for(;;) {
        context->Flush();capture.Collect(context,results);
        if(!results.empty()||std::chrono::steady_clock::now()>=until)return;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
std::uint16_t Half(float value) {
    if(value==0)return 0;
    std::uint32_t bits;std::memcpy(&bits,&value,4);
    const std::uint32_t sign=(bits>>16)&0x8000;const int exponent=static_cast<int>((bits>>23)&0xFF)-127+15;const std::uint32_t mantissa=(bits>>13)&0x3FF;
    return static_cast<std::uint16_t>(sign|(static_cast<std::uint32_t>(exponent)<<10)|mantissa);
}
ComPtr<ID3D11Buffer> Buffer(ID3D11Device* device,const void* data,std::size_t bytes,UINT bind) {
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(bytes);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=bind;
    D3D11_SUBRESOURCE_DATA init{data,0,0};ComPtr<ID3D11Buffer> buffer;HR(device->CreateBuffer(&desc,&init,&buffer));return buffer;
}
std::array<float,12> Rows(float scale,float rotate,float tx,float ty,float tz) {
    const float c=std::cos(rotate)*scale,s=std::sin(rotate)*scale;
    return {c,-s,0,tx, s,c,0,ty, 0,0,scale,tz};
}
constexpr std::uint64_t kVertex=1<<0,kUV=1<<1,kNormal=1<<3,kTangent=1<<4,kColors=1<<5,kSkinned=1<<6,kLandData=1<<7,kFull=0x400;
std::uint64_t Desc(unsigned position,std::uint64_t flags,bool fullFlag=false) {
    std::uint64_t desc=0;unsigned offset=position;
    for(unsigned a=1;a<9;++a)if(flags&(1ull<<a)) {desc|=static_cast<std::uint64_t>(offset/4)<<(4*a+4);offset+=a==6?12:a==7?8:4;}
    return desc|(offset/4)|((flags|(fullFlag?kFull:0))<<44);
}
constexpr std::uint64_t kSeenInGame=0x0003B00007650408;
constexpr std::uint64_t kRedrawnLand=(0xBBull<<44)|(8ull<<32)|(7ull<<24)|(6ull<<20)|(5ull<<16)|(4ull<<8)|10;
void CheckVertexDesc() {
    const auto seen=DecodeVertexDesc(kSeenInGame);
    Require(seen.valid&&seen.stride==32&&seen.fullPrecision,"the game's 32-byte description without the full-precision flag has float positions");
    Require(Desc(16,kVertex|kUV|kNormal|kTangent|kColors)==kSeenInGame,"the test's packing matches the game's");
    const auto half=DecodeVertexDesc(Desc(8,kVertex|kUV|kNormal|kTangent|kColors));
    Require(half.valid&&half.stride==24&&!half.fullPrecision,"8 bytes of position are halves, stride 24");
    const auto full=DecodeVertexDesc(Desc(16,kVertex|kUV|kNormal|kTangent,true));
    Require(full.valid&&full.stride==28&&full.fullPrecision,"the full-precision flag with 16 bytes of position, stride 28");
    Require(!DecodeVertexDesc((Desc(8,kVertex|kUV|kNormal|kTangent|kColors)&~0xFull)|8).valid,"a size field that disagrees with the attributes is refused");
    Require(!DecodeVertexDesc(Desc(8,kVertex|kUV|kNormal|kTangent,true)).valid,"the full-precision flag with 8 bytes of position is refused");
    Require(!DecodeVertexDesc(Desc(0,kUV|kNormal|kTangent|kColors)).valid,"a description without positions is refused");
    Require(!DecodeVertexDesc(Desc(8,kVertex|kUV|kNormal|kTangent|kColors|kSkinned)).valid,"a skinned description is refused");
    Require(DecodeVertexDesc(Desc(8,kVertex|kUV|kNormal|kTangent|kColors)|0x40).valid,"the dynamic size field (bits 4-7) changes nothing");
    const auto land=DecodeVertexDesc(kRedrawnLand);
    Require(land.valid&&land.stride==40&&land.fullPrecision,"the landscape's 40-byte description, eight bytes of layer weights among them (v0.2.64)");
    Require(Desc(16,kVertex|kUV|kNormal|kTangent|kColors|kLandData)==kRedrawnLand,"the test's packing matches it");
    Require(seen.uvOffset==16&&seen.colorOffset==28,"the uv and the vertex colour's places in the game's 32-byte layout");
    Require(half.uvOffset==8&&half.colorOffset==20,"and in the 24-byte half layout");
    Require(full.uvOffset==16&&full.colorOffset==~0u,"no colour place where the vertex has none");
}
void CheckCoarsen() {
    std::vector<float> tops(64,SceneTops::kEmpty);
    tops[0]=5;tops[3*8+2]=9;tops[1*8+6]=-3;tops[7*8+7]=1;
    const auto coarse=CoarsenTops(tops,8,4);
    Require(coarse.size()==4&&coarse[0]==9&&coarse[1]==-3&&coarse[2]==SceneTops::kEmpty&&coarse[3]==1,"coarsening keeps each block's highest, row 0 at the lowest y");
    Require(CoarsenTops(tops,8,3).empty()&&CoarsenTops(std::span(tops).first(60),8,4).empty(),"coarsening refuses sizes that do not fit");
    Require(CoarsenTops(std::vector<float>(static_cast<std::size_t>(SceneTops::kSize)*SceneTops::kSize,1),SceneTops::kSize,SceneTops::kSize/FarObjectMap::kCellTexels).size()==static_cast<std::size_t>(FarObjectMap::kCellTexels)*FarObjectMap::kCellTexels,"a capture tile coarsens to one cell of the far map");
}
void CheckGroundMap() {
    Require(std::abs(GroundMap::Height(GroundMap::Pack(-1234.5f,0.5f))+1234.5f)<=2&&std::abs(GroundMap::Weight(GroundMap::Pack(0,0.5f))-0.5f)<0.001f,"ground texels pack height and weight");
    FarSource source;source.worldspace=0x3C;
    auto cell=[](int x,int y,float offset,bool grass,bool water,float level) {
        FarSourceCell c;c.x=x;c.y=y;c.offset=offset;c.hasWater=water;c.water=level;
        if(grass)c.grass.assign(FarGrassSamples,255);
        return c;
    };
    source.cells.push_back(cell(0,0,10,true,false,0));
    source.cells.back().deltas[1]=2;
    source.cells.push_back(cell(0,1,0,true,true,100));
    source.cells.push_back(cell(1,0,0,false,false,0));
    const auto map=BuildGroundMap(source,-32,-32);
    Require(map.texels.size()==static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize&&map.cells==3&&map.grassCells==2,"the map holds the source's cells");
    auto at=[&](unsigned x,unsigned y){return map.texels[static_cast<std::size_t>(y)*GroundMap::kSize+x];};
    Require(std::abs(GroundMap::Height(at(1024,1024))-80)<=2&&GroundMap::Weight(at(1024,1024))==1,"cell (0, 0): its height and full grass");
    Require(std::abs(GroundMap::Height(at(1025,1024))-96)<=2&&std::abs(GroundMap::Height(at(1025,1025))-80)<=2,"heights follow the VHGT deltas");
    Require(GroundMap::Weight(at(1024,1056))==0,"grass under water does not count");
    Require(GroundMap::Weight(at(1056,1024))==0&&GroundMap::Weight(at(1200,1200))==0,"no grass where no texture carries it, or no cell is");
}
void CheckFarGround(ID3D11Device* device,ID3D11DeviceContext* context) {
    constexpr unsigned size=64;
    std::vector<float> depth(size*size);
    for(unsigned j=0;j<size;++j)for(unsigned i=0;i<size;++i) {
        const float x=32000+16000*((i+0.5f)/size*2-1);
        const float z=x>=26000&&x<=28000?3000.0f:0.0f;
        depth[j*size+i]=j==0?1.0f:(z+10000)/20000;
    }
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=size;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{depth.data(),size*4,0};ComPtr<ID3D11Texture2D> depthTexture;HR(device->CreateTexture2D(&desc,&init,&depthTexture));
    ComPtr<ID3D11ShaderResourceView> depthView;HR(device->CreateShaderResourceView(depthTexture.Get(),nullptr,&depthView));
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;HR(device->CreateTexture2D(&desc,nullptr,&target));ComPtr<ID3D11RenderTargetView> targetView;HR(device->CreateRenderTargetView(target.Get(),nullptr,&targetView));
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ComPtr<ID3D11Texture2D> staging;HR(device->CreateTexture2D(&desc,nullptr,&staging));
    FarGround ground;std::string error;Require(ground.Create(device,error),error);
    GroundMap map;map.originX=map.originY=-32;map.texels.resize(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize);
    for(unsigned y=0;y<GroundMap::kSize;++y)for(unsigned x=0;x<GroundMap::kSize;++x)
        map.texels[static_cast<std::size_t>(y)*GroundMap::kSize+x]=GroundMap::Pack(0,-131072.0f+128.0f*x>=40000?0.0f:1.0f);
    ground.Stage(std::move(map));
    bool swapped=false;unsigned frames=0;while(!swapped&&frames<64) {ground.Continue(context,swapped);++frames;}
    Require(swapped&&ground.Ready()&&frames==8,"the grass map uploads in 2 MiB slices and swaps in");
    View view;view.view={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    view.projection={1/16000.0f,0,0,0, 0,1/16000.0f,0,0, 0,0,1/20000.0f,0, -2,0,0.5f,1};
    Constants constants;
    auto run=[&](int mode,bool reversed=false) {
        const float black[4]{0,0,0,1};context->ClearRenderTargetView(targetView.Get(),black);
        Require(ground.Draw(context,targetView.Get(),depthView.Get(),view,constants,mode,reversed,error),error);
        context->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::vector<std::uint32_t> pixels(size*size);
        for(unsigned j=0;j<size;++j)std::memcpy(pixels.data()+j*size,static_cast<const std::uint8_t*>(mapped.pData)+j*mapped.RowPitch,size*4);
        context->Unmap(staging.Get(),0);return pixels;
    };
    auto red=[&](const std::vector<std::uint32_t>& p,unsigned i,unsigned j){return p[j*size+i]&0xFF;};
    ground.SetBreakup(1);
    const auto broken=run(2);
    unsigned least=255,most=0;
    for(unsigned j=8;j<56;++j)for(unsigned i=28;i<40;++i) {least=std::min(least,red(broken,i,j));most=std::max(most,red(broken,i,j));}
    Require(least<most&&least>=40&&most<=255,"breakup thins the paint in patches, never to nothing (least "+std::to_string(least)+", most "+std::to_string(most)+")");
    Require(red(broken,56,32)==0&&red(broken,22,32)==0,"breakup paints nothing where the paint does not belong");
    ground.SetBreakup(0);
    const auto magenta=run(2);
    Require(red(magenta,28,32)==255,"grass ground at 30,000 units is painted in full");
    Require(red(magenta,56,32)==0,"ground without grass is left alone");
    Require(red(magenta,22,32)==0,"an object standing 3,000 units up is left alone");
    Require(red(magenta,28,0)==0,"the sky is left alone");
    Require(red(magenta,2,32)>40&&red(magenta,2,32)<120,"the paint ramps in from 16,000 units (31% at 17,250)");
    const auto grass=run(1);const auto pixel=grass[32*size+28];
    const unsigned r=pixel&0xFF,g=(pixel>>8)&0xFF,b=(pixel>>16)&0xFF;
    Require(g>0&&g>b&&!(r==255&&b==255),"in grass mode the ground takes the grass's colour (got "+std::to_string(r)+", "+std::to_string(g)+", "+std::to_string(b)+")");
    {
        GroundMap mixed;mixed.originX=mixed.originY=-32;mixed.texels.resize(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize);
        for(unsigned y=0;y<GroundMap::kSize;++y)for(unsigned x=0;x<GroundMap::kSize;++x)
            mixed.texels[static_cast<std::size_t>(y)*GroundMap::kSize+x]=GroundMap::Pack(0,-131072.0f+128.0f*x>=40000?0.0f:1.0f);
        mixed.mixes.assign(mixed.texels.size(),1);
        ground.Stage(std::move(mixed));bool done=false;for(unsigned f=0;f<64&&!done;++f)ground.Continue(context,done);
        MixTable mixes{MainLookOnly()};SpeciesMix allRed;allRed.weight[1]=1;mixes.push_back(allRed);SpeciesMix half;half.weight[1]=0.5f;half.weight[2]=0.5f;mixes.push_back(half);
        GroundSpeciesPaint rows[3]{};
        auto fill=[](GroundSpeciesPaint& row,float r,float g,float b){for(float* c:{row.rootGreen,row.tipGreen,row.rootDry,row.tipDry}){c[0]=r;c[1]=g;c[2]=b;}row.rootGreen[3]=0;row.tipGreen[3]=1;};
        fill(rows[0],0.02f,0.3f,0.02f);fill(rows[1],0.6f,0.02f,0.02f);fill(rows[2],0.02f,0.02f,0.6f);
        ground.SetPaint(std::make_shared<const MixTable>(mixes),rows,600);
        const auto red1=run(1);const auto q=red1[32*size+28];
        Require((q&0xFF)>((q>>8)&0xFF)+20,"ground growing mix 1 paints species 1's colour ("+std::to_string(q&0xFF)+", "+std::to_string((q>>8)&0xFF)+")");
        MixTable high{MainLookOnly()};SpeciesMix last;last.weight[1]=1e-6f;last.weight[255]=1;last.Trim();high.push_back(last);
        std::vector<GroundSpeciesPaint> many(256,rows[1]);many[255]=rows[2];
        ground.SetPaint(std::make_shared<const MixTable>(high),many,600);
        const auto blue255=run(1);const auto z=blue255[32*size+28];
        Require(((z>>16)&0xFF)>(z&0xFF)+20,"ground growing species 255 paints its colour ("+std::to_string(z&0xFF)+", "+std::to_string((z>>16)&0xFF)+")");
        GroundMap both;both.originX=both.originY=-32;both.texels=std::vector<std::uint32_t>(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize,GroundMap::Pack(0,1));
        both.mixes.assign(both.texels.size(),2);
        ground.Stage(std::move(both));done=false;for(unsigned f=0;f<64&&!done;++f)ground.Continue(context,done);
        ground.SetPaint(std::make_shared<const MixTable>(mixes),rows,1500);
        const auto split=run(1);unsigned reds=0,blues=0;
        for(unsigned j=4;j<60;++j)for(unsigned i=4;i<60;++i) {const auto c=split[j*size+i];const unsigned r=c&0xFF,bl=(c>>16)&0xFF;reds+=r>bl+20;blues+=bl>r+20;}
        Require(reds>40&&blues>40,"a half-and-half mix paints both species, in drifts ("+std::to_string(reds)+" red, "+std::to_string(blues)+" blue)");
        SpeciesMix allBlue;allBlue.weight[2]=1;mixes.push_back(allBlue);
        GroundMap edge;edge.originX=edge.originY=-32;edge.texels=std::vector<std::uint32_t>(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize,GroundMap::Pack(0,1));
        edge.mixes.resize(edge.texels.size());
        for(unsigned y=0;y<GroundMap::kSize;++y)for(unsigned x=0;x<GroundMap::kSize;++x)edge.mixes[static_cast<std::size_t>(y)*GroundMap::kSize+x]=static_cast<std::uint8_t>(x<1261?1:3);
        ground.Stage(std::move(edge));done=false;for(unsigned f=0;f<64&&!done;++f)ground.Continue(context,done);
        ground.SetPaint(std::make_shared<const MixTable>(mixes),rows,600);
        const auto bordered=run(1);
        auto isRed=[&](unsigned i,unsigned j){const auto c=bordered[j*size+i];return (c&0xFF)>((c>>16)&0xFF)+20;};
        auto isBlue=[&](unsigned i,unsigned j){const auto c=bordered[j*size+i];return ((c>>16)&0xFF)>(c&0xFF)+20;};
        unsigned redRows=0,blueRows=0;bool sidesWhole=true;
        for(unsigned j=8;j<56;++j) {redRows+=isRed(28,j)?1u:0u;blueRows+=isBlue(28,j)?1u:0u;sidesWhole=sidesWhole&&isRed(26,j)&&isBlue(30,j);}
        Require(redRows>0&&blueRows>0,"where one mix gives way to another the edge wanders across the texels ("+std::to_string(redRows)+" red rows, "+std::to_string(blueRows)+" blue)");
        Require(sidesWhole,"a few texels from the edge each side keeps its own mix");
        unsigned blended=0;
        for(unsigned j=8;j<56;++j) {const auto c=bordered[j*size+28];const unsigned r=c&0xFF,bl=(c>>16)&0xFF;blended+=r>30&&bl>30?1u:0u;}
        Require(blended>0,"across the edge the two mixes blend ("+std::to_string(blended)+" rows carry both)");
    }
    {
        GroundMap meadow;meadow.originX=meadow.originY=-32;meadow.texels.assign(static_cast<std::size_t>(GroundMap::kSize)*GroundMap::kSize,GroundMap::Pack(0,1));
        ground.Stage(std::move(meadow));bool done=false;for(unsigned f=0;f<64&&!done;++f)ground.Continue(context,done);
        GroundSpeciesPaint row{};for(float* c:{row.rootGreen,row.tipGreen,row.rootDry,row.tipDry}) {c[0]=0.1f;c[1]=0.6f;c[2]=0.1f;}
        row.rootGreen[3]=0;row.tipGreen[3]=1;row.rootDry[3]=60;ground.SetPaint(nullptr,{&row,1},600);
        constexpr float zoom=60,least=15,most=400000;const float a=most/(most-least);
        auto look=[&](float surface,bool wall,float tufts,bool reversed=false,std::vector<std::uint32_t>* image=nullptr) {
            for(unsigned j=0;j<size;++j)for(unsigned i=0;i<size;++i) {
                const float down=-(1-2*(j+0.5f)/size)/zoom;
                float w=down>0?40/down:1e9f;if(wall&&i<size/2)w=10000;
                const float forward=w>300000?1.0f:a-least*a/w;
                depth[j*size+i]=reversed?1-forward:forward;
            }
            context->UpdateSubresource(depthTexture.Get(),0,nullptr,depth.data(),size*4,0);
            view=View{};view.view={0,0,1,0, -1,0,0,0, 0,1,0,0, 0,0,0,1};
            view.projection={zoom,0,0,0, 0,zoom,0,0, 0,0,reversed?1-a:a,1, 0,0,reversed?least*a:-least*a,0};
            view.position={0,0,surface+40};view.adjust=view.position;
            for(float* c:{constants.adjust,constants.camera}) {c[0]=0;c[1]=0;c[2]=surface+40;}
            std::memcpy(constants.view,view.view.data(),64);std::memcpy(constants.projection,view.projection.data(),64);
            ground.SetRelief(1,tufts,60000);const auto pixels=run(1,reversed);const auto why=ground.TakeTuftError();Require(why.empty(),why);
            if(image)*image=pixels;
            std::array<unsigned,2> above{};for(unsigned j=0;j<size/2-1;++j)for(unsigned i=0;i<size;++i)above[i<size/2?0:1]+=(pixels[j*size+i]&0xFFFFFF)?1u:0u;
            return above;
        };
        const auto bare=look(0,false,0);const unsigned noneDrawn=ground.TuftsDrawn();
        const auto grown=look(0,false,1);const unsigned drawn=ground.TuftsDrawn();
        Require(bare[0]+bare[1]==0&&noneDrawn==0,"without tufts nothing is painted over the horizon");
        Require(grown[0]>10&&grown[1]>10&&drawn>1000,"tufts stand over the horizon on both sides ("+std::to_string(grown[0])+" and "+std::to_string(grown[1])+" pixels, "+std::to_string(drawn)+" tufts)");
        const auto hidden=look(0,true,1);
        Require(hidden[0]==0&&hidden[1]>10,"tufts behind an object stay behind it ("+std::to_string(hidden[0])+", "+std::to_string(hidden[1])+")");
        const auto raised=look(60,false,1);
        Require(raised[0]+raised[1]>(grown[0]+grown[1])/2,"tufts stand on the ground the scene drew, 60 units over the map's ("+std::to_string(raised[0]+raised[1])+" of "+std::to_string(grown[0]+grown[1])+")");
        for(float* c:{row.rootGreen,row.rootDry}) {c[0]=0.7f;c[1]=0.2f;c[2]=0.7f;}
        ground.SetPaint(nullptr,{&row,1},600);
        std::vector<std::uint32_t> forwardImage,reversedImage;
        look(0,false,1,false,&forwardImage);look(0,false,1,true,&reversedImage);
        unsigned covered=0,differ=0;
        for(std::size_t p=0;p<forwardImage.size();++p) {
            covered+=(forwardImage[p]&0xFFFFFF)?1u:0u;
            for(unsigned shift=0;shift<24;shift+=8)
                if(std::abs(static_cast<int>((forwardImage[p]>>shift)&0xFF)-static_cast<int>((reversedImage[p]>>shift)&0xFF))>6) {++differ;break;}
        }
        Require(covered>200&&differ*200<=covered,"reversed depth draws the tufts as forward depth does ("+std::to_string(differ)+" of "+std::to_string(covered)+" pixels differ)");
        const auto hiddenReversed=look(0,true,1,true);
        Require(hiddenReversed[0]==0&&hiddenReversed[1]>10,"with reversed depth tufts behind an object stay behind it ("+std::to_string(hiddenReversed[0])+", "+std::to_string(hiddenReversed[1])+")");
        std::cout<<"Far tufts, forward against reversed depth: "<<differ<<" of "<<covered<<" pixels differ\n";
    }
    std::cout<<"Far ground: grass map, sliced upload, depth to world, ground and grass tests, sky, ramp, grass colour, paint per mix, tufts, tufts in reversed depth: PASS\n";
}
}
void CheckCapture(D3D_DRIVER_TYPE driver) {
    CheckVertexDesc();CheckCoarsen();CheckGroundMap();
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    if(FAILED(D3D11CreateDevice(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_DEBUG,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context)))
        HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    auto messages=[&]{
        std::string text;ComPtr<ID3D11InfoQueue> queue;
        if(SUCCEEDED(device.As(&queue))) {
            for(UINT64 i=0;i<queue->GetNumStoredMessages()&&i<8;++i) {
                SIZE_T size=0;queue->GetMessage(i,nullptr,&size);std::vector<char> buffer(size);auto* m=reinterpret_cast<D3D11_MESSAGE*>(buffer.data());
                if(SUCCEEDED(queue->GetMessage(i,m,&size)))text+="\n  "+std::string(m->pDescription,m->DescriptionByteLength);
            }
        }
        return text+"\n  removed reason "+std::to_string(static_cast<unsigned long>(device->GetDeviceRemovedReason()));
    };
    HeightCapture capture;std::string error;Require(capture.Create(device.Get(),error),error);
    constexpr float base=10;
    const std::uint16_t quad[6]{0,1,2,0,2,3};
    const auto quadIndices=Buffer(device.Get(),quad,sizeof(quad),D3D11_BIND_INDEX_BUFFER);
    const auto fullLayout=DecodeVertexDesc(kSeenInGame);
    auto fullQuad=[&](float x0,float y0,float x1,float y1,float z) {
        struct Vertex {float p[4];std::uint8_t rest[16];};static_assert(sizeof(Vertex)==32);
        const float corners[4][2]{{x0,y0},{x1,y0},{x1,y1},{x0,y1}};
        Vertex v[4]{};for(int i=0;i<4;++i) {v[i].p[0]=corners[i][0];v[i].p[1]=corners[i][1];v[i].p[2]=z;v[i].p[3]=7;std::memset(v[i].rest,0xCD,16);}
        CaptureMesh mesh;mesh.vertices=Buffer(device.Get(),v,sizeof(v),D3D11_BIND_VERTEX_BUFFER);mesh.indices=quadIndices;
        mesh.stride=fullLayout.stride;mesh.halfPositions=!fullLayout.fullPrecision;mesh.indexCount=6;mesh.rows=Rows(1,0,0,0,-base);return mesh;
    };
    std::vector<CaptureMesh> meshes;
    meshes.push_back(fullQuad(1000,1000,1500,1500,100));meshes.back().rule=1;
    meshes.push_back(fullQuad(1200,1200,1400,1400,200));meshes.back().rule=7;
    meshes.push_back(fullQuad(900,900,1600,1600,50));meshes.back().rule=254;
    {
        const auto layout=DecodeVertexDesc(Desc(8,kVertex|kUV|kNormal|kTangent|kColors));
        struct Vertex {std::uint16_t p[4];std::uint8_t rest[16];};static_assert(sizeof(Vertex)==24);
        const float corners[4][2]{{0,0},{400,0},{400,100},{0,100}};
        Vertex v[4]{};for(int i=0;i<4;++i) {v[i].p[0]=Half(corners[i][0]);v[i].p[1]=Half(corners[i][1]);v[i].p[2]=Half(25);v[i].p[3]=Half(1);std::memset(v[i].rest,0xCD,16);}
        CaptureMesh mesh;mesh.vertices=Buffer(device.Get(),v,sizeof(v),D3D11_BIND_VERTEX_BUFFER);mesh.indices=quadIndices;
        mesh.stride=layout.stride;mesh.indexCount=6;mesh.halfPositions=!layout.fullPrecision;
        mesh.rows=Rows(2,1.5707963f,2600,1000,10-base);meshes.push_back(std::move(mesh));
    }
    for(unsigned i=0;i<HeightCapture::kDrawsPerStep+88;++i)meshes.push_back(fullQuad(3800,3800,3816,3816,30+static_cast<float>(i%5)));
    Require(capture.CanBegin(),"a new capture can begin");
    capture.Begin(0,0,base,std::move(meshes));
    Require(capture.Busy()&&!capture.CanBegin(),"a capture in progress takes the tile");
    const D3D11_VIEWPORT gameViewport{3,4,100,50,0,1};context->RSSetViewports(1,&gameViewport);
    const float gameVertices[12]{};const auto gameVertexBuffer=Buffer(device.Get(),gameVertices,sizeof(gameVertices),D3D11_BIND_VERTEX_BUFFER);
    ID3D11Buffer* gameBuffer=gameVertexBuffer.Get();UINT gameStride=12,gameOffset=4;context->IASetVertexBuffers(0,1,&gameBuffer,&gameStride,&gameOffset);
    context->IASetIndexBuffer(quadIndices.Get(),DXGI_FORMAT_R32_UINT,8);
    unsigned steps=0,drawn=0;
    while(capture.Busy()&&steps<10) {StateGuard guard(context.Get());drawn+=capture.Step(context.Get());++steps;}
    Require(!capture.Busy()&&steps==2&&drawn==4+HeightCapture::kDrawsPerStep+88,"the capture draws every mesh in kDrawsPerStep steps");
    {
        D3D11_VIEWPORT viewport{};UINT count=1;context->RSGetViewports(&count,&viewport);
        ID3D11Buffer* vb=nullptr;UINT stride=0,offset=0;context->IAGetVertexBuffers(0,1,&vb,&stride,&offset);
        ID3D11Buffer* ib=nullptr;DXGI_FORMAT format{};UINT ibOffset=0;context->IAGetIndexBuffer(&ib,&format,&ibOffset);
        const bool restored=count==1&&viewport.TopLeftX==3&&viewport.Width==100&&vb==gameBuffer&&stride==12&&offset==4&&ib==quadIndices.Get()&&format==DXGI_FORMAT_R32_UINT&&ibOffset==8;
        if(vb)vb->Release();if(ib)ib->Release();
        Require(restored,"the state guard restores viewport, vertex and index buffers");
    }
    std::vector<CaptureResult> results;
    Arrive(context.Get(),capture,results);
    Require(results.size()==1&&results[0].cellX==0&&results[0].cellY==0&&results[0].tops.size()==SceneTops::kSize*SceneTops::kSize,"the tile is read back (results "+std::to_string(results.size())+", last Map "+std::to_string(static_cast<unsigned long>(capture.LastMapResult()))+", in flight "+std::to_string(capture.InFlight())+")"+messages());
    Require(capture.CanBegin()&&capture.InFlight()==0,"its readback texture is free again");
    Require(results[0].rules.size()==results[0].tops.size(),"each texel's rule is read back with its height");
    SceneTops tops;tops.SetTile({0,0},std::move(results[0].tops),std::move(results[0].rules),0);
    std::vector<float> neighbour(static_cast<std::size_t>(SceneTops::kSize)*SceneTops::kSize,SceneTops::kEmpty);
    tops.SetTile({0,1},neighbour,0);tops.SetTile({1,0},neighbour,0);tops.SetTile({1,1},neighbour,0);tops.SetTile({-1,0},neighbour,0);tops.SetTile({0,-1},neighbour,0);tops.SetTile({-1,-1},neighbour,0);tops.SetTile({1,-1},neighbour,0);tops.SetTile({-1,1},neighbour,0);
    auto same=[](float a,float b){return std::abs(a-b)<0.01f;};
    Require(same(tops.Top(1100,1100),100),"a full-precision mesh's height is read back absolute");
    Require(same(tops.Top(1300,1300),200),"the highest surface wins where meshes overlap");
    Require(same(tops.Top(950,950),50)&&same(tops.Top(1050,1450),100),"a lower mesh drawn later stays under a higher one");
    Require(tops.Top(2000,2000)==SceneTops::kEmpty&&tops.Top(1300,2500)==SceneTops::kEmpty,"nothing drawn reads empty");
    Require(same(tops.Top(2500,1400),60),"half positions in the game's 24-byte layout, scaled and rotated, land where they stand");
    Require(tops.Top(2700,1400)==SceneTops::kEmpty&&tops.Top(2500,1900)==SceneTops::kEmpty&&tops.Top(2300,1400)==SceneTops::kEmpty,"the rotated strip ends where it should");
    Require(tops.Top(3808,3808)>=30&&tops.Top(3808,3808)<=34,"the meshes of the second step are drawn too");
    {
        auto rule=[&](float x,float y){const auto s=tops.SurfaceAt(x,y);return s?static_cast<int>(s->rule):-1;};
        Require(rule(1100,1100)==1&&rule(1300,1300)==7&&rule(950,950)==254&&rule(1050,1450)==1,"the winning surface's rule is read back: the highest, whatever the draw order");
        Require(rule(2000,2000)==0&&rule(2500,1400)==0&&rule(3808,3808)==0,"no rule where nothing was drawn or the mesh has none");
        const auto on=tops.HeightOn(1100,1100,1),off=tops.HeightOn(1100,1100,7),edge=tops.HeightOn(1001,1100,1);
        Require(on&&same(*on,100)&&!off&&!edge,"a rule's height between texel centres, none for another rule or across the mesh's edge");
    }
    {
        Require(capture.CreateShared(device.Get(),4,error)&&capture.SharedView()&&capture.SharedSlices()==4,error);
        std::vector<CaptureMesh> mixed;
        mixed.push_back(fullQuad(1200,1200,1400,1400,300));mixed.back().plant=true;
        mixed.push_back(fullQuad(1000,1000,1500,1500,100));
        for(unsigned i=0;i<HeightCapture::kDrawsPerStep+88;++i)mixed.push_back(fullQuad(3000,3000,3100,3100,200));
        capture.Begin(0,0,base,std::move(mixed),2);
        unsigned sharedSteps=0;int written=-1,writtenAt=-1;
        while(capture.Busy()&&sharedSteps<10) {StateGuard guard(context.Get());capture.Step(context.Get());++sharedSteps;if(const int s=capture.TakeSharedSlice();s>=0) {written=s;writtenAt=static_cast<int>(sharedSteps);}}
        Require(written==2&&writtenAt==2&&sharedSteps==3,"the solid meshes are copied into slice 2 once drawn (step "+std::to_string(writtenAt)+"), the tree after ("+std::to_string(sharedSteps)+" steps)");
        auto readSlice=[&](unsigned slice) {
            D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=HeightCapture::kSize;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_R32_FLOAT;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> staging;HR(device->CreateTexture2D(&desc,nullptr,&staging));
            context->CopySubresourceRegion(staging.Get(),0,0,0,0,capture.SharedTexture(),D3D11CalcSubresource(0,slice,1),nullptr);
            D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
            std::vector<float> texels(static_cast<std::size_t>(HeightCapture::kSize)*HeightCapture::kSize);
            for(unsigned row=0;row<HeightCapture::kSize;++row)std::memcpy(texels.data()+static_cast<std::size_t>(row)*HeightCapture::kSize,static_cast<const std::uint8_t*>(mapped.pData)+static_cast<std::size_t>(row)*mapped.RowPitch,HeightCapture::kSize*sizeof(float));
            context->Unmap(staging.Get(),0);return texels;
        };
        auto at=[](const std::vector<float>& t,float x,float y){return t[static_cast<std::size_t>(y/8)*HeightCapture::kSize+static_cast<std::size_t>(x/8)];};
        const auto slice=readSlice(2);
        Require(same(at(slice,1300,1300),100)&&same(at(slice,1100,1100),100),"the shared slice holds the rock without the tree's crown over it, absolute");
        Require(same(at(slice,3050,3050),200),"and the solid meshes of every step before the copy");
        Require(at(slice,2000,2000)<-1e29f,"-1e30 where nothing was drawn");
        Require(same(at(slice,1100,1500-8),100)&&at(slice,1100,1500+8)<-1e29f,"row 0 at the cell's lowest y");
        std::vector<CaptureResult> own;
        Arrive(context.Get(),capture,own);
        Require(own.size()==1,"the grass's own copy is read back");
        SceneTops mine;mine.SetTile({0,0},std::move(own[0].tops),std::move(own[0].rules),0);
        Require(same(mine.Top(1300,1300),300)&&same(mine.Top(1100,1100),100),"the grass's own copy keeps the tree");
        std::vector<CaptureMesh> other;other.push_back(fullQuad(0,0,4096,4096,700));
        capture.Begin(0,0,base,std::move(other));
        while(capture.Busy()) {StateGuard guard(context.Get());capture.Step(context.Get());}
        Require(capture.TakeSharedSlice()<0&&same(at(readSlice(2),1300,1300),100),"a capture without a slice leaves the slices alone");
        own.clear();Arrive(context.Get(),capture,own);
        {
            struct Vertex {float p[4];std::uint8_t rest[24];};static_assert(sizeof(Vertex)==40);
            const auto layout=DecodeVertexDesc(kRedrawnLand);
            auto slope=[](float x,float y){return 100+0.25f*x-0.125f*y;};
            Vertex v[4]{};const float corners[4][2]{{0,0},{4096,0},{4096,4096},{0,4096}};
            for(int i=0;i<4;++i) {v[i].p[0]=corners[i][0];v[i].p[1]=corners[i][1];v[i].p[2]=slope(corners[i][0],corners[i][1]);std::memset(v[i].rest,0xCD,24);}
            CaptureMesh ground;ground.vertices=Buffer(device.Get(),v,sizeof(v),D3D11_BIND_VERTEX_BUFFER);ground.indices=quadIndices;
            ground.stride=layout.stride;ground.halfPositions=!layout.fullPrecision;ground.indexCount=6;ground.rows=Rows(1,0,0,0,-base);ground.land=true;ground.rule=SceneTops::kLandRule;
            std::vector<CaptureMesh> cell;cell.push_back(std::move(ground));
            cell.push_back(fullQuad(1000,1000,1200,1200,1000));cell.back().rule=5;
            cell.push_back(fullQuad(3000,3000,3200,3200,10));
            capture.Begin(0,0,base,std::move(cell),1);
            while(capture.Busy()) {StateGuard guard(context.Get());capture.Step(context.Get());}
            Require(capture.TakeSharedSlice()==1,"the slice is written");const auto shared=readSlice(1);
            Require(same(at(shared,1100,1100),1000)&&same(at(shared,3100,3100),10)&&at(shared,2000,2000)<-1e29f,"the shared slice holds the objects without the redrawn ground");
            own.clear();Arrive(context.Get(),capture,own);
            Require(own.size()==1,"the tile with redrawn ground is read back");
            SceneTops redrawn;redrawn.SetTile({0,0},std::move(own[0].tops),std::move(own[0].rules),0);
            Require(redrawn.HasLand({0,0})&&redrawn.Top(2000,2000)==SceneTops::kEmpty&&redrawn.Top(3100,3100)==SceneTops::kEmpty&&same(redrawn.Top(1100,1100),1000)&&redrawn.SurfaceAt(1100,1100)->rule==5,"the tops hold what stands on the ground, not the ground nor what lies buried");
            for(const float x:{3.0f,700.0f,2047.0f,3100.0f,4093.0f})for(const float y:{3.0f,900.0f,3100.0f,4093.0f}) {
                const auto land=redrawn.LandAt(x,y);
                Require(land&&!land->covered&&std::abs(land->height-slope(x,y))<0.05f&&std::abs(land->gx-0.25f)<0.01f&&std::abs(land->gy+0.125f)<0.01f,"the ground is read back where it was drawn, with its slope");
            }
            const auto under=redrawn.LandAt(1100,1100);
            Require(under&&under->covered&&std::abs(under->height-slope(1100,1100))<16,"under the rock it is filled from round it");
            own.clear();
        }
        {
            constexpr unsigned kTexels=64;std::vector<std::uint32_t> image(kTexels*kTexels);
            for(unsigned y=0;y<kTexels;++y)for(unsigned x=0;x<kTexels;++x)image[y*kTexels+x]=x<kTexels/2?0x00FFFFFFu:0x99FFFFFFu;
            D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=kTexels;desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA init{image.data(),kTexels*4,0};ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&desc,&init,&texture));
            ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(texture.Get(),nullptr,&view));
            struct Vertex {float p[4];std::uint16_t uv[2];std::uint8_t normal[4],tangent[4],colour[4];};static_assert(sizeof(Vertex)==32);
            auto cutQuad=[&](float x0,float y0,float x1,float y1,float z,bool fixed,bool vertexAlpha,float threshold) {
                const float corners[4][2]{{x0,y0},{x1,y0},{x1,y1},{x0,y1}};const float us[4]{0,1,1,0},vs[4]{0,0,1,1};
                Vertex v[4]{};
                for(int i=0;i<4;++i) {
                    v[i].p[0]=corners[i][0];v[i].p[1]=corners[i][1];v[i].p[2]=z;v[i].p[3]=1;
                    v[i].uv[0]=Half(fixed?0.75f:us[i]);v[i].uv[1]=Half(fixed?0.5f:vs[i]);std::memset(v[i].colour,0,4);
                }
                CaptureMesh mesh;mesh.vertices=Buffer(device.Get(),v,sizeof(v),D3D11_BIND_VERTEX_BUFFER);mesh.indices=quadIndices;
                mesh.stride=fullLayout.stride;mesh.indexCount=6;mesh.rows=Rows(1,0,0,0,-base);mesh.rule=9;
                mesh.cutout=true;mesh.texture=view;mesh.uvOffset=fullLayout.uvOffset;mesh.colorOffset=vertexAlpha?fullLayout.colorOffset:~0u;mesh.threshold=threshold;
                return mesh;
            };
            std::vector<CaptureMesh> cut;
            cut.push_back(cutQuad(2000,2000,2500,2500,300,false,false,0.5f));
            cut.push_back(fullQuad(2000,2000,2500,2500,100));cut.back().rule=1;
            cut.push_back(cutQuad(3000,2000,3200,2200,300,true,true,0.5f));
            cut.push_back(cutQuad(3400,2000,3600,2200,300,true,false,0.5f));
            cut.push_back(cutQuad(3000,2600,3200,2800,300,true,false,0.7f));
            capture.Begin(0,0,base,std::move(cut),1);
            int cutSlice=-1;
            while(capture.Busy()) {StateGuard guard(context.Get());capture.Step(context.Get());if(const int s=capture.TakeSharedSlice();s>=0)cutSlice=s;}
            const auto shared=readSlice(1);
            Require(cutSlice==1&&same(at(shared,2400,2200),100)&&at(shared,3500,2100)<-1e29f,"cut-out shapes stay out of the shared slice: NMN_Particles' tiles as before");
            std::vector<CaptureResult> cutOwn;
            Arrive(context.Get(),capture,cutOwn);
            Require(cutOwn.size()==1,"the cut-outs' tile is read back"+messages());
            SceneTops cutTops;cutTops.SetTile({0,0},std::move(cutOwn[0].tops),std::move(cutOwn[0].rules),0);
            auto surface=[&](float x,float y){const auto s=cutTops.SurfaceAt(x,y);return s?*s:SceneTops::Surface{};};
            Require(same(surface(2400,2200).height,300)&&surface(2400,2200).rule==9,"a cut-out is drawn, with its rule, where its alpha passes");
            Require(same(surface(2100,2200).height,100)&&surface(2100,2200).rule==1,"and the rock under it shows where its alpha fails");
            Require(surface(3100,2100).height==SceneTops::kEmpty,"the vertex colour's alpha counts where the shape uses it");
            Require(same(surface(3500,2100).height,300),"and not where it doesn't");
            Require(surface(3100,2700).height==SceneTops::kEmpty,"an alpha under the shape's threshold is open");
        }
        capture.ReleaseShared();Require(!capture.SharedView()&&capture.SharedSlices()==0,"the shared tiles go when no reader wants them");
    }
    CheckFarGround(device.Get(),context.Get());
    std::cout<<(driver==D3D_DRIVER_TYPE_WARP?"WARP":"Hardware")<<": scene capture (vertex descriptions, full and half positions in the game's layouts, rotation, scale, highest wins, "<<steps<<" steps, guarded state, readback): PASS\n";
}
