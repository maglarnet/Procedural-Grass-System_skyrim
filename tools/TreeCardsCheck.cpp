// SPDX-License-Identifier: GPL-3.0-only
#include "TreeCards.h"
#include "TreeCrowns.h"
#include "ContextSpy.h"
#include "Seasons.h"
#include "GrassPipeline.h"
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
using namespace NMN::Grass;
using Microsoft::WRL::ComPtr;
namespace {
void Require(bool condition,const std::string& message) {if(!condition)throw std::runtime_error(message);}
void HR(HRESULT hr) {if(FAILED(hr))throw std::runtime_error("D3D HRESULT "+std::to_string(static_cast<unsigned>(hr)));}
std::uint16_t Half(float v) {
    if(v==0)return 0;
    int exponent;const float m=std::frexp(v,&exponent);
    const auto mantissa=static_cast<std::uint16_t>((m*2-1)*1024+0.5f);
    return static_cast<std::uint16_t>(((exponent-1+15)<<10)|mantissa);
}
void DecodeBC3(const std::uint8_t* b,std::uint8_t out[16][4]) {
    float alpha[8]{static_cast<float>(b[0]),static_cast<float>(b[1])};
    if(b[0]>b[1])for(int k=2;k<8;++k)alpha[k]=((8-k)*b[0]+(k-1)*b[1])/7.0f;
    else {for(int k=2;k<6;++k)alpha[k]=((6-k)*b[0]+(k-1)*b[1])/5.0f;alpha[6]=0;alpha[7]=255;}
    std::uint64_t bits=0;for(int i=0;i<6;++i)bits|=std::uint64_t(b[2+i])<<(8*i);
    const std::uint16_t c0=static_cast<std::uint16_t>(b[8]|(b[9]<<8)),c1=static_cast<std::uint16_t>(b[10]|(b[11]<<8));
    auto expand=[](std::uint16_t v,float c[3]){const unsigned r=(v>>11)&31,g=(v>>5)&63,bl=v&31;c[0]=float((r<<3)|(r>>2));c[1]=float((g<<2)|(g>>4));c[2]=float((bl<<3)|(bl>>2));};
    float palette[4][3];expand(c0,palette[0]);expand(c1,palette[1]);
    for(int c=0;c<3;++c) {palette[2][c]=(2*palette[0][c]+palette[1][c])/3;palette[3][c]=(palette[0][c]+2*palette[1][c])/3;}
    std::uint32_t indices=0;for(int i=0;i<4;++i)indices|=std::uint32_t(b[12+i])<<(8*i);
    for(int i=0;i<16;++i) {
        const auto p=(indices>>(2*i))&3;
        for(int c=0;c<3;++c)out[i][c]=static_cast<std::uint8_t>(palette[p][c]+0.5f);
        out[i][3]=static_cast<std::uint8_t>(alpha[(bits>>(3*i))&7]+0.5f);
    }
}
std::vector<std::uint8_t> DecodeImage(const std::uint8_t* blocks,unsigned width,unsigned height) {
    std::vector<std::uint8_t> out(std::size_t(width)*height*4);
    const unsigned bw=(width+3)/4;
    for(unsigned by=0;by<(height+3)/4;++by)for(unsigned bx=0;bx<bw;++bx) {
        std::uint8_t block[16][4];DecodeBC3(blocks+(std::size_t(by)*bw+bx)*16,block);
        for(unsigned i=0;i<16;++i) {
            const unsigned x=bx*4+i%4,y=by*4+i/4;
            if(x<width&&y<height)std::memcpy(&out[(std::size_t(y)*width+x)*4],block[i],4);
        }
    }
    return out;
}
void CheckVertices() {
    constexpr std::uint64_t full=0x0003B00007650408ull;
    std::uint8_t vertex[32]{};
    const float p[4]{1,2,3,0};std::memcpy(vertex,p,16);
    const std::uint16_t uv[2]{Half(0.25f),Half(0.75f)};std::memcpy(vertex+16,uv,4);
    vertex[20]=255;vertex[21]=128;vertex[22]=128;
    vertex[28]=255;vertex[29]=0;vertex[30]=0;vertex[31]=128;
    const float rows[12]{0,-2,0,10, 2,0,0,0, 0,0,2,5};
    std::vector<CardVertex> out;std::string why;
    Require(ReadGameVertices(vertex,sizeof(vertex),full,1,rows,true,out,why)&&out.size()==1,"a full-precision vertex reads: "+why);
    const auto& v=out[0];
    Require(v.position[0]==6&&v.position[1]==2&&v.position[2]==11,"the vertex is placed by the shape's rows");
    Require(v.uv[0]==0.25f&&v.uv[1]==0.75f,"its UV (halves)");
    Require(std::abs(v.normal[0])<0.02f&&std::abs(v.normal[1]-1)<0.001f&&std::abs(v.normal[2])<0.02f,"its normal turned (and not scaled)");
    Require(v.color[0]==1&&v.color[1]==0&&std::abs(v.color[3]-128/255.0f)<1e-6f,"its colour when the shader asks for it");
    out.clear();ReadGameVertices(vertex,sizeof(vertex),full,1,rows,false,out,why);
    Require(out.size()==1&&out[0].color[1]==1&&out[0].color[3]==1,"white when it does not");
    constexpr std::uint64_t half=0x0003B00005430206ull;
    std::uint8_t halfBytes[24]{};const std::uint16_t hp[4]{Half(1),Half(2),Half(3),0};std::memcpy(halfBytes,hp,8);std::memcpy(halfBytes+8,uv,4);halfBytes[12]=128;halfBytes[13]=128;halfBytes[14]=255;
    const float identity[12]{1,0,0,0, 0,1,0,0, 0,0,1,0};
    out.clear();Require(ReadGameVertices(halfBytes,sizeof(halfBytes),half,1,identity,true,out,why)&&out[0].position[2]==3&&out[0].normal[2]>0.99f,"a half-precision vertex reads: "+why);
    constexpr std::uint64_t skinned=0x0007B0008765040Bull;
    std::uint8_t skin[44]{};std::memcpy(skin,vertex,32);
    out.clear();Require(ReadGameVertices(skin,sizeof(skin),skinned,1,identity,false,out,why)&&out[0].position[0]==1&&out[0].position[2]==3,"a skinned vertex reads: "+why);
    out.clear();Require(!ReadGameVertices(skin,40,skinned,1,identity,false,out,why)&&out.empty(),"a vertex past the data is refused");
    Require(!ReadGameVertices(vertex,sizeof(vertex),full&~(std::uint64_t(2)<<44),1,identity,false,out,why),"a layout without UV is refused");
}
void CheckFitAndCodec() {
    CardMesh mesh;mesh.vertices.resize(3);
    const float points[3][3]{{100,0,0},{-50,0,400},{0,0,-20}};
    for(int i=0;i<3;++i)std::memcpy(mesh.vertices[i].position,points[i],12);
    CardLayout layout;
    const auto fit=FitCard(mesh,layout);
    Require(fit.valid&&fit.radius==100&&fit.bottom==-20&&fit.top==400,"the card's reach and height");
    Require(std::abs(fit.unitsPerTexel-420.0f/248)<1e-4f&&fit.axis==64&&fit.base==252,"the taller of the two decides the scale; the axis in the middle, the bottom on the margin");
    Require(layout.Mips()==8&&layout.Width()==512&&layout.Height()==1024,"128 x 256 cells, 16 views in 4 x 4 (v0.2.22): 512 x 1024 in 8 levels");
    float towards[3],right[3];CardAxes(0,8,towards,right);
    Require(towards[0]==1&&right[1]==1,"view 0 looks from +X, its right +Y");
    CardAxes(2,8,towards,right);
    Require(std::abs(towards[1]-1)<1e-6f&&std::abs(right[0]+1)<1e-6f,"view 2 looks from +Y, its right -X");
    std::vector<std::uint8_t> image(8*8*4);
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
        auto* t=&image[(y*8+x)*4];
        if(x<4&&y<4) {t[0]=255;t[1]=0;t[2]=0;t[3]=255;}
        else if(x>=4&&y<4) {t[0]=t[1]=t[2]=255;t[3]=x%2?0:255;}
        else {t[0]=static_cast<std::uint8_t>(x*30);t[1]=static_cast<std::uint8_t>(x*20);t[2]=80;t[3]=static_cast<std::uint8_t>(x*36);}
    }
    const auto blocks=EncodeBC3(image.data(),8,8);
    Require(blocks.size()==4*16,"four blocks of 16 bytes");
    const auto back=DecodeImage(blocks.data(),8,8);
    int worst=0,worstAlpha=0;
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
        const std::size_t at=(y*8+x)*4;
        for(int c=0;c<3;++c)worst=std::max(worst,std::abs(int(back[at+c])-int(image[at+c])));
        worstAlpha=std::max(worstAlpha,std::abs(int(back[at+3])-int(image[at+3])));
        if(y<4)for(int c=0;c<4;++c)Require(back[at+c]==image[at+c],"solid red and white, alpha 0 and 255, come back exact");
    }
    Require(worst<=16&&worstAlpha<=12,"a gradient comes back close (colour within "+std::to_string(worst)+", alpha within "+std::to_string(worstAlpha)+")");
    const auto dds=MakeDdsBC3(8,8,2,std::vector<std::uint8_t>(80));
    std::uint32_t header[32];std::memcpy(header,dds.data(),128);
    Require(dds.size()==128+80&&header[0]==0x20534444&&header[1]==124&&header[3]==8&&header[4]==8&&header[7]==2&&header[21]==0x35545844,"a DDS: magic, size, height, width, levels, DXT5");
    CardLayout compact;compact.cellWidth=32;compact.cellHeight=64;compact.columns=2;compact.views=2;
    CardImage card;card.width=compact.Width();card.height=compact.Height();card.colour.assign(std::size_t(card.width)*card.height*4,0);card.normal.assign(card.colour.size(),128);
    auto texel=[&](std::vector<std::uint8_t>& v,unsigned x,unsigned y){return &v[(std::size_t(y)*card.width+x)*4];};
    auto* seed=texel(card.colour,5,5);seed[0]=200;seed[1]=100;seed[2]=50;seed[3]=255;
    SpreadIntoEmpty(card,compact);
    Require(texel(card.colour,6,6)[0]==200&&texel(card.colour,6,6)[3]==0,"the colour spreads into its empty neighbour, which stays empty");
    Require(texel(card.colour,30,60)[0]==200&&texel(card.colour,30,60)[1]==100,"past the passes the cell's mean fills it");
    Require(texel(card.colour,40,10)[0]==0&&texel(card.colour,40,10)[3]==0,"an empty cell takes nothing from its neighbour");
    const auto files=FinishCard(card,compact);
    std::size_t expected=128;
    for(unsigned w=compact.Width(),h=compact.Height(),m=0;m<compact.Mips();++m,w=std::max(w/2,1u),h=std::max(h/2,1u))expected+=std::size_t((w+3)/4)*((h+3)/4)*16;
    Require(files.colour.size()==expected&&files.normal.size()==expected,"each file holds every level ("+std::to_string(files.colour.size())+" of "+std::to_string(expected)+" bytes)");
}
void CheckBake(D3D_DRIVER_TYPE driver) {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    const std::uint32_t texels[4]{0xFF00FF00u,0x0000FF00u,0xFF00FF00u,0x0000FF00u};
    D3D11_TEXTURE2D_DESC t{};t.Width=2;t.Height=2;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_IMMUTABLE;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{texels,8,0};ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&t,&init,&texture));
    ComPtr<ID3D11ShaderResourceView> diffuse;HR(device->CreateShaderResourceView(texture.Get(),nullptr,&diffuse));
    CardMesh mesh;
    auto vertex=[](float y,float z,float u,float v){CardVertex c;c.position[1]=y;c.position[2]=z;c.uv[0]=u;c.uv[1]=v;c.normal[0]=1;c.normal[1]=c.normal[2]=0;return c;};
    mesh.vertices={vertex(-100,0,0,1),vertex(100,0,1,1),vertex(100,400,1,0),vertex(-100,400,0,0)};
    mesh.indices={0,1,2,0,2,3};
    for(auto& v:mesh.vertices)v.color[3]=0.2f;
    mesh.draws.push_back({0,6,diffuse.Get(),0.5f,true,false,false});
    CardLayout layout;layout.cellWidth=32;layout.cellHeight=64;layout.margin=2;
    const auto fit=FitCard(mesh,layout);
    Require(fit.valid&&std::abs(fit.unitsPerTexel-200.0f/28)<1e-4f,"the quad's fit");
    TreeCardBaker baker;std::string error;
    Require(baker.Bake(device.Get(),context.Get(),mesh,layout,fit,error),"the bake draws: "+error);
    CardImage image;
    Require(baker.Collect(context.Get(),image,true,error)&&!baker.Pending(),"the bake reads back: "+error);
    Require(image.width==128&&image.height==256,"the card's size");
    auto at=[&](const std::vector<std::uint8_t>& v,unsigned view,unsigned x,unsigned y){
        const unsigned cx=(view%layout.columns)*layout.cellWidth+x,cy=(view/layout.columns)*layout.cellHeight+y;return &v[(std::size_t(cy)*image.width+cx)*4];};
    const auto* front=at(image.colour,0,9,32);const auto* frontCut=at(image.colour,0,23,32);
    Require(front[3]==255&&front[1]>240&&front[0]<16&&frontCut[3]==0,"from the front: green where the texture is opaque, nothing where it is cut");
    const auto* frontNormal=at(image.normal,0,9,32);
    Require(std::abs(int(frontNormal[0])-128)<=2&&std::abs(int(frontNormal[1])-128)<=2&&frontNormal[2]>=253&&std::abs(int(frontNormal[3])-128)<=2,
        "its normal faces the camera, and it lies on the axis's plane (depth 0.5)");
    Require(at(image.colour,8,23,32)[3]==255&&at(image.colour,8,9,32)[3]==0,"from the back the card mirrors");
    Require(at(image.normal,8,23,32)[2]>=253,"a two-sided shape shows the camera its own side");
    auto covered=[&](unsigned view){unsigned n=0;for(unsigned y=0;y<layout.cellHeight;++y)for(unsigned x=0;x<layout.cellWidth;++x)n+=at(image.colour,view,x,y)[3]>0?1u:0u;return n;};
    const unsigned edge=covered(4),edgeBack=covered(12),slant=covered(14),whole=covered(0);
    Require(edge==0&&edgeBack==0,"edge on (views 4 and 12) the quad covers nothing ("+std::to_string(edge)+", "+std::to_string(edgeBack)+" texels)");
    Require(slant>whole/2&&slant<whole,"45 degrees off the front (view 14, the last row) it shows narrower ("+std::to_string(slant)+" of "+std::to_string(whole)+" texels)");
    Require(at(image.colour,0,9,4)[3]==0&&at(image.colour,0,9,8)[3]==255&&at(image.colour,0,9,61)[3]==255&&at(image.colour,0,9,63)[3]==0,
        "the quad stands on the bottom margin and reaches 400 units up");
    const auto files=FinishCard(image,layout);
    const auto level=DecodeImage(files.colour.data()+128,image.width,image.height);
    const auto* decoded=&level[(32*std::size_t(image.width)+9)*4];
    Require(decoded[3]==255&&decoded[1]>230,"the DDS's first level holds the card");
    mesh.draws[0].vertexAlpha=true;
    Require(baker.Bake(device.Get(),context.Get(),mesh,layout,fit,error)&&baker.Collect(context.Get(),image,true,error),"the second bake: "+error);
    unsigned drawn=0;for(std::size_t i=3;i<image.colour.size();i+=4)drawn+=image.colour[i]>0?1u:0u;
    Require(drawn==0,"vertex alpha as alpha cuts the quad ("+std::to_string(drawn)+" texels drawn)");
    mesh.draws[0].vertexAlpha=false;
    CardLayout raised=layout;raised.above=4;raised.aboveAngle=30;
    const auto raisedFit=FitCard(mesh,raised);
    const auto frame=CardFrameOf(raised,raisedFit,16);
    Require(raisedFit.valid&&std::abs(raisedFit.unitsPerTexel-(400*0.8660254f+200*0.5f)/60)<1e-3f,"from above the scale fits the quad's foreshortened height and its top ("+std::to_string(raisedFit.unitsPerTexel)+")");
    Require(std::abs(frame.towards[0]-0.8660254f)<1e-5f&&std::abs(frame.towards[2]-0.5f)<1e-5f&&std::abs(frame.up[0]+0.5f)<1e-5f&&std::abs(frame.right[1]-1)<1e-5f&&
        std::abs(frame.lo+50)<1e-3f&&std::abs(frame.centre-200)<1e-3f&&std::abs(frame.reach-(100*0.8660254f+100))<1e-3f,"the first view from above looks from +X, 30 degrees up");
    Require(baker.Bake(device.Get(),context.Get(),mesh,raised,raisedFit,error)&&baker.Collect(context.Get(),image,true,error),"the bake with views from above: "+error);
    Require(image.width==128&&image.height==320,"their cells follow the side views' (five rows)");
    unsigned sideRows=0,raisedRows=0,topRow=64,footRow=0;
    for(unsigned y=0;y<64;++y) {
        sideRows+=at(image.colour,0,9,y)[3]>0?1u:0u;
        if(at(image.colour,16,9,y)[3]>0) {++raisedRows;topRow=std::min(topRow,y);footRow=y;}
    }
    const float ratio=static_cast<float>(raisedRows)/static_cast<float>(std::max(sideRows,1u));
    Require(ratio>0.8f&&ratio<0.93f,"from 30 degrees up the quad shows cos 30 as tall ("+std::to_string(raisedRows)+" rows of "+std::to_string(sideRows)+")");
    const auto* tilted=at(image.normal,16,9,32);
    Require(std::abs(int(tilted[1])-64)<=4&&std::abs(int(tilted[2])-238)<=4,"its normal tilts down the cell ("+std::to_string(tilted[1])+", "+std::to_string(tilted[2])+")");
    Require(topRow<footRow&&at(image.normal,16,9,topRow)[3]>at(image.normal,16,9,footRow)[3]+100,"its top lies nearer the camera than its foot (depth "+
        std::to_string(at(image.normal,16,9,topRow)[3])+" and "+std::to_string(at(image.normal,16,9,footRow)[3])+")");
}
void CheckViewsAndMips() {
    CardLayout layout;
    float u0,u1,v0,v1;CardCorners(layout,u0,u1,v0,v1);
    Require(u0==4.0f/128&&u1==1-4.0f/128&&v0==4.0f/256&&v1==1-4.0f/256,"the quad leaves the cell's margins out");
    CardFit fit;fit.radius=100;fit.bottom=-20;fit.top=400;fit.unitsPerTexel=420.0f/248;fit.axis=64;fit.base=252;fit.valid=true;
    const auto shape=ShapeOf(fit,layout);
    Require(std::abs(shape.halfWidth-60*fit.unitsPerTexel)<1e-3f&&shape.low==-20&&std::abs(shape.high-(-20+248*fit.unitsPerTexel))<1e-3f,"the quad's size in the model's units");
    unsigned first,second;float blend;
    CardViews(8,1,0,0,first,second,blend);
    Require(first==0&&second==1&&blend<1e-4f,"a camera at +X of an unturned model sees view 0");
    CardViews(8,0,1,0,first,second,blend);
    Require(first==2&&blend<1e-4f,"at +Y view 2");
    CardViews(8,std::cos(0.3926991f),std::sin(0.3926991f),0,first,second,blend);
    Require(first==0&&second==1&&std::abs(blend-0.5f)<1e-3f,"halfway between views 0 and 1, both half");
    CardViews(8,-0.7071068f,-0.7071068f,0,first,second,blend);
    Require((first==5&&blend<1e-3f)||(first==4&&blend>0.999f),"at -X -Y view 5");
    CardViews(8,0,-1,1.5707963f,first,second,blend);
    Require((first==0&&blend<1e-3f)||(first==7&&blend>0.999f),"a model turned a quarter clockwise shows view 0 to a camera at -Y");
    CardViews(8,-1,0,1.5707963f,first,second,blend);
    Require((first==6&&blend<1e-3f)||(first==5&&blend>0.999f),"and view 6 to a camera at -X");
    CardLayout compact;compact.cellWidth=32;compact.cellHeight=64;compact.columns=2;compact.views=2;compact.margin=2;
    CardImage card;card.width=compact.Width();card.height=compact.Height();card.colour.assign(std::size_t(card.width)*card.height*4,0);card.normal.assign(card.colour.size(),128);
    std::uint32_t seed=12345;unsigned covered=0;
    for(unsigned y=0;y<64;++y)for(unsigned x=0;x<32;++x) {
        seed=seed*1664525u+1013904223u;
        if((seed>>8)%100<30) {auto* t=&card.colour[(std::size_t(y)*card.width+x)*4];t[0]=90;t[1]=140;t[2]=60;t[3]=255;++covered;}
    }
    const float share=covered/2048.0f;
    const auto files=FinishCard(card,compact);
    std::size_t offset=128;
    for(unsigned m=0,w=card.width,h=card.height;m<4;++m,w/=2,h/=2) {
        const auto level=DecodeImage(files.colour.data()+offset,w,h);
        offset+=std::size_t((w+3)/4)*((h+3)/4)*16;
        const unsigned cw=32>>m,ch=64>>m;unsigned kept=0,stray=0;
        for(unsigned y=0;y<ch;++y)for(unsigned x=0;x<cw;++x) {kept+=level[(std::size_t(y)*w+x)*4+3]>=128?1u:0u;stray+=level[(std::size_t(y)*w+cw+x)*4+3]>=128?1u:0u;}
        const float kept0=static_cast<float>(kept)/(cw*ch);
        Require(std::abs(kept0-share)<0.12f,"level "+std::to_string(m)+" keeps the cell's coverage ("+std::to_string(kept0)+" of "+std::to_string(share)+")");
        Require(stray==0,"the empty cell stays empty at level "+std::to_string(m));
    }
}
// D3D11 rejects the shadow SRV while the same texture is bound as the game's depth target.
struct BoundMap {
    ComPtr<ID3D11ShaderResourceView> view;ComPtr<ID3D11DepthStencilView> target;
    BoundMap(ID3D11Device* device,ID3D11DeviceContext* context) {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=32;desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_R32_TYPELESS;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&desc,nullptr,&texture));
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=DXGI_FORMAT_R32_FLOAT;srv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;srv.Texture2DArray.MipLevels=srv.Texture2DArray.ArraySize=1;HR(device->CreateShaderResourceView(texture.Get(),&srv,&view));
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};dsv.Format=DXGI_FORMAT_D32_FLOAT;dsv.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;dsv.Texture2DArray.ArraySize=1;HR(device->CreateDepthStencilView(texture.Get(),&dsv,&target));
        context->ClearDepthStencilView(target.Get(),D3D11_CLEAR_DEPTH,1,0);
    }
};
void CheckDraw(D3D_DRIVER_TYPE driver) {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    CardLayout layout;layout.cellWidth=32;layout.cellHeight=64;layout.margin=2;layout.views=8;
    CardImage card;card.width=layout.Width();card.height=layout.Height();card.colour.assign(std::size_t(card.width)*card.height*4,0);card.normal.assign(card.colour.size(),0);
    for(unsigned view=0;view<8;++view)for(unsigned y=2;y<62;++y)for(unsigned x=2;x<30;++x) {
        const std::size_t at=((std::size_t((view/4)*64+y))*card.width+(view%4)*32+x)*4;
        card.colour[at]=static_cast<std::uint8_t>(view*255/7);card.colour[at+1]=static_cast<std::uint8_t>(255-view*255/7);card.colour[at+2]=128;card.colour[at+3]=255;
        card.normal[at]=128;card.normal[at+1]=128;card.normal[at+2]=255;card.normal[at+3]=255;
    }
    const auto files=FinishCard(card,layout);
    Require(files.colour.size()==128+CardLevelBytes(layout),"a card file's levels are CardLevelBytes");
    CardFit fit;fit.radius=100;fit.bottom=0;fit.top=400;fit.unitsPerTexel=200.0f/28;fit.axis=16;fit.base=62;fit.valid=true;
    const CardShape shapes[1]{ShapeOf(fit,layout)};
    TreeCardRenderer renderer;std::string error;
    Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload: "+error);
    D3D11_TEXTURE2D_DESC t{};t.Width=t.Height=128;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,read;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&t,nullptr,&target));HR(device->CreateRenderTargetView(target.Get(),nullptr,&rtv));
    t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;HR(device->CreateTexture2D(&t,nullptr,&read));
    D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=128;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_D32_FLOAT;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depthTexture;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&d,nullptr,&depthTexture));HR(device->CreateDepthStencilView(depthTexture.Get(),nullptr,&dsv));
    const D3D11_VIEWPORT viewport{0,0,128,128,0,1};
    Constants constants;
    const float view[16]{0,0,1,0, -1,0,0,0, 0,1,0,0, 0,0,0,1};
    const float n=10,f=100000;const float projection[16]{1,0,0,0, 0,1,0,0, 0,0,f/(f-n),1, 0,0,-n*f/(f-n),0};
    std::memcpy(constants.view,view,64);std::memcpy(constants.projection,projection,64);
    constants.adjust[2]=200;constants.camera[2]=200;
    CardLight light;const float flat[3]{0.3f,0.35f,0.4f};
    const CardWind still;
    for(unsigned c=0;c<3;++c)light.ambient[c][3]=flat[c];
    auto draw=[&](float yaw,const CardHide& hidden,bool colour)->std::array<std::uint8_t,4> {
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=1000;tree.place[3]=yaw;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the tree uploads: "+error);
        Require(renderer.Draw(context.Get(),colour?rtv.Get():nullptr,nullptr,dsv.Get(),constants,light,still,hidden,DepthWay{},error,&viewport),"the cards draw: "+error);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::array<std::uint8_t,4> pixel;std::memcpy(pixel.data(),static_cast<const std::uint8_t*>(mapped.pData)+64*mapped.RowPitch+64*4,4);
        context->Unmap(read.Get(),0);
        return pixel;
    };
    const CardHide nowhere;
    CardHide over;over.across=1;over.Hide(0,0);
    auto expect=[](unsigned view,int channel){const float albedo[3]{view*255/7/255.0f,(255-view*255/7)/255.0f,128/255.0f};const float ambient[3]{0.3f,0.35f,0.4f};return albedo[channel]*ambient[channel]*255;};
    auto close=[&](const std::array<std::uint8_t,4>& p,unsigned view){for(int c=0;c<3;++c)if(std::abs(p[c]-expect(view,c))>6)return false;return true;};
    auto text=[](const std::array<std::uint8_t,4>& p){return std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2]);};
    auto pixel=draw(0,nowhere,true);
    Require(close(pixel,4),"the camera at an unturned model's -X sees view 4 ("+text(pixel)+")");
    pixel=draw(1.5707963f,nowhere,true);
    Require(close(pixel,6),"turned a quarter clockwise, view 6 ("+text(pixel)+")");
    for(unsigned c=0;c<3;++c)light.ambient[c][0]=-0.1f;
    pixel=draw(0,nowhere,true);
    for(unsigned c=0;c<3;++c)light.ambient[c][0]=0;
    {
        const float albedo[3]{4*255/7/255.0f,(255-4*255/7)/255.0f,128/255.0f};bool good=true;
        for(int c=0;c<3;++c)good=good&&std::abs(pixel[c]-albedo[c]*(flat[c]+0.1f)*255)<=6;
        Require(good,"the directional ambient is the game's, linear in the normal ("+text(pixel)+")");
    }
    light.brightness=2;pixel=draw(0,nowhere,true);light.brightness=1;
    Require(std::abs(pixel[0]-2*expect(4,0))<=10&&std::abs(pixel[1]-2*expect(4,1))<=10,"NMN_TreeCardBrightness scales the colour ("+text(pixel)+")");
    light.debug=true;pixel=draw(0,nowhere,true);light.debug=false;
    Require(pixel[0]>pixel[1]*4&&pixel[2]>pixel[1]*4,"NMN_TreeCardDebug draws the cards magenta ("+text(pixel)+")");
    pixel=draw(0,over,true);
    Require(pixel[0]==0&&pixel[1]==0&&pixel[2]==0,"a tree inside the game's cells is not drawn");
    CardHide wide;wide.x0=-20;wide.y0=-21;wide.across=32;wide.Hide(0,0);
    pixel=draw(0,wide,true);
    Require(pixel[0]==0&&pixel[1]==0&&pixel[2]==0,"the tree's own cell hidden deep in a wide grid, nothing");
    CardHide beside;beside.x0=-20;beside.y0=-21;beside.across=32;beside.Hide(1,0);beside.Hide(0,1);beside.Hide(-1,0);beside.Hide(0,-1);
    pixel=draw(0,beside,true);
    Require(close(pixel,4),"the cells round it hidden, the tree's card drawn ("+text(pixel)+")");
    pixel=draw(0,nowhere,false);
    Require(pixel[0]==0&&pixel[1]==0,"the depth pass leaves the colour");
    D3D11_TEXTURE2D_DESC r=d;r.BindFlags=0;r.Usage=D3D11_USAGE_STAGING;r.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> depthRead;HR(device->CreateTexture2D(&r,nullptr,&depthRead));context->CopyResource(depthRead.Get(),depthTexture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};HR(context->Map(depthRead.Get(),0,D3D11_MAP_READ,0,&mapped));
    float z;std::memcpy(&z,static_cast<const std::uint8_t*>(mapped.pData)+64*mapped.RowPitch+64*4,4);context->Unmap(depthRead.Get(),0);
    Require(z<0.999f&&z>0.98f,"and writes the card's depth ("+std::to_string(z)+")");
    const auto stats=renderer.TakeStats();
    Require(stats.colour.draws==8&&stats.depth.draws==9,"the draws are counted by pass ("+std::to_string(stats.colour.draws)+" colour, "+std::to_string(stats.depth.draws)+" depth)");
    Require(renderer.TakeStats().colour.draws==0,"taking the counts starts them again");
    auto drawnIn=[&](const CardHide& hidden,bool colour) {
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=1000;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the fading tree uploads: "+error);
        Require(renderer.Draw(context.Get(),colour?rtv.Get():nullptr,nullptr,dsv.Get(),constants,light,still,hidden,DepthWay{},error,&viewport),"the fading tree draws: "+error);
        unsigned drawn=0;
        if(colour) {
            context->CopyResource(read.Get(),target.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
            for(unsigned y=62;y<66;++y)for(unsigned x=62;x<66;++x)drawn+=static_cast<const std::uint8_t*>(m.pData)[y*m.RowPitch+x*4+1]>0?1:0;
            context->Unmap(read.Get(),0);
        } else {
            context->CopyResource(depthRead.Get(),depthTexture.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(depthRead.Get(),0,D3D11_MAP_READ,0,&m));
            for(unsigned y=62;y<66;++y)for(unsigned x=62;x<66;++x) {float at;std::memcpy(&at,static_cast<const std::uint8_t*>(m.pData)+y*m.RowPitch+x*4,4);drawn+=at<1?1:0;}
            context->Unmap(depthRead.Get(),0);
        }
        return drawn;
    };
    CardHide fading;fading.across=1;fading.Fade(0,0,8);
    CardHide fadingDeep;fadingDeep.x0=-20;fadingDeep.y0=-21;fadingDeep.across=32;fadingDeep.Fade(0,0,8);
    CardHide fadingTop;fadingTop.x0=-7;fadingTop.across=32;fadingTop.Fade(0,0,8);
    const unsigned fadedColour=drawnIn(fading,true),fadedDepth=drawnIn(fading,false),fadedDeep=drawnIn(fadingDeep,true),fadedTop=drawnIn(fadingTop,true);
    const unsigned full=drawnIn(nowhere,true);
    Require(fadedColour==7&&fadedDepth==7&&fadedDeep==7&&fadedTop==7&&full==16,"the handover's fade: level 8 keeps 7 of 16 pixels ("+std::to_string(fadedColour)+" colour, "+
        std::to_string(fadedDepth)+" depth, "+std::to_string(fadedDeep)+" deep in a wide grid, "+std::to_string(fadedTop)+" in a word's top bits), level 0 all ("+std::to_string(full)+")");
    auto lit=[&](unsigned x) {
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=1000;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the lit tree uploads: "+error);
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport),"the lit tree draws: "+error);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        const int green=static_cast<const std::uint8_t*>(m.pData)[64*m.RowPitch+x*4+1];
        context->Unmap(read.Get(),0);
        return green;
    };
    const float sunDirection[4]{constants.lightDirection[0],constants.lightDirection[1],constants.lightDirection[2],constants.lightDirection[3]};
    auto sunFrom=[&](float x,float y){constants.lightDirection[0]=x;constants.lightDirection[1]=y;constants.lightDirection[2]=0;};
    light.sun[0]=light.sun[1]=light.sun[2]=1;
    light.selfShadow=0;
    sunFrom(0,-1);light.crown=1;light.translucency=0;
    const int shapedLeft=lit(60),shapedRight=lit(68);
    light.crown=0;
    const int flatLeft=lit(60),flatRight=lit(68);
    Require(shapedRight>shapedLeft+40&&std::abs(flatRight-flatLeft)<=3,"the crown's shape lights the sun's side ("+std::to_string(shapedLeft)+" left, "+std::to_string(shapedRight)+
        " right; without it "+std::to_string(flatLeft)+", "+std::to_string(flatRight)+")");
    light.crown=0.5f;sunFrom(1,0);
    const int backDark=lit(64);light.translucency=1;const int backLit=lit(64);
    sunFrom(-1,0);
    const int frontLit=lit(64);light.translucency=0;const int frontDark=lit(64);
    Require(backLit>backDark+20&&std::abs(frontLit-frontDark)<=2,"the sun behind the crown shines through it ("+std::to_string(backDark)+" to "+std::to_string(backLit)+
        "); behind the camera, nothing ("+std::to_string(frontDark)+" to "+std::to_string(frontLit)+")");
    auto shadowMap=[&](float value) {
        std::vector<float> texels(32*32,value);
        D3D11_TEXTURE2D_DESC s{};s.Width=s.Height=32;s.MipLevels=s.ArraySize=1;s.Format=DXGI_FORMAT_R32_FLOAT;s.SampleDesc.Count=1;s.Usage=D3D11_USAGE_IMMUTABLE;s.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA init{texels.data(),32*4,0};ComPtr<ID3D11Texture2D> texture;HR(device->CreateTexture2D(&s,&init,&texture));
        D3D11_SHADER_RESOURCE_VIEW_DESC v{};v.Format=DXGI_FORMAT_R32_FLOAT;v.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;v.Texture2DArray.MipLevels=1;v.Texture2DArray.ArraySize=1;
        ComPtr<ID3D11ShaderResourceView> view;HR(device->CreateShaderResourceView(texture.Get(),&v,&view));
        return view;
    };
    const auto blocked=shadowMap(0),open=shadowMap(1);
    sunFrom(-0.7071068f,0);constants.lightDirection[2]=0.7071068f;
    light.crown=0;light.translucency=0;
    CardShadow shadow;shadow.proj[0][0]=1/4000.0f;shadow.proj[0][12]=0.25f;shadow.proj[0][5]=1/4000.0f;shadow.proj[0][13]=0.5f;shadow.proj[0][10]=-1/4000.0f;shadow.proj[0][14]=0.5f;shadow.proj[0][15]=1;
    shadow.texel[0]=1;shadow.texel[3]=1;std::copy_n(constants.lightDirection,3,shadow.light);shadow.light[3]=1;shadow.ends[0]=5000;shadow.reach=5250;
    auto shaded=[&](ID3D11ShaderResourceView* map,float end,ID3D11DepthStencilView* bound=nullptr) {
        shadow.map=map;shadow.ends[0]=end;shadow.reach=end*1.05f;
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=1000;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the shaded tree uploads: "+error);
        context->OMSetRenderTargets(0,nullptr,bound);
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport,false,&shadow),"the shaded tree draws: "+error);
        Require(ContextSpy(context.Get()).HasDepthTarget(bound),"the tree restores the game's depth target");
        context->OMSetRenderTargets(0,nullptr,nullptr);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        const int green=static_cast<const std::uint8_t*>(m.pData)[64*m.RowPitch+64*4+1];
        context->Unmap(read.Get(),0);
        return green;
    };
    const int inShade=shaded(blocked.Get(),5000),inSun=shaded(open.Get(),5000),pastShadows=shaded(blocked.Get(),500),noShadow=lit(64);
    Require(inSun>inShade+40&&std::abs(inSun-noShadow)<=2&&std::abs(pastShadows-noShadow)<=2,"the game's sun shadows: in shade "+std::to_string(inShade)+", in the sun "+
        std::to_string(inSun)+", past the cascade "+std::to_string(pastShadows)+", none given "+std::to_string(noShadow));
    const BoundMap game(device.Get(),context.Get());const int fromGame=shaded(game.view.Get(),5000),stillBound=shaded(game.view.Get(),5000,game.target.Get());
    Require(fromGame==inSun&&stillBound==inSun,"the game's own map is read though it is still bound for drawing ("+std::to_string(stillBound)+", "+std::to_string(fromGame)+" when it is not)");
    std::cout<<"Tree cards: render targets before shadow SRV, game DSV restored: PASS\n";
    std::copy_n(sunDirection,4,constants.lightDirection);light.sun[0]=light.sun[1]=light.sun[2]=0;light.crown=0.6f;light.translucency=0.6f;
    {
        CardImage deep=card;
        for(unsigned v=0;v<8;++v)for(unsigned y=2;y<62;++y)for(unsigned x=2;x<30;++x)deep.normal[((std::size_t((v/4)*64+y))*card.width+(v%4)*32+x)*4+3]=static_cast<std::uint8_t>(255-v*255/7);
        const auto deepFiles=FinishCard(deep,layout);
        const std::size_t top=CardLevelBytes(layout)-CardLevelBytes(layout,1);
        Require(renderer.SetCards(device.Get(),layout,1,deepFiles.colour.data()+128,deepFiles.normal.data()+128,shapes,error),"the deep card uploads: "+error);
        const auto wholeFront=draw(0,nowhere,true),wholeSide=draw(1.5707963f,nowhere,true);
        Require(renderer.SetCards(device.Get(),layout,1,deepFiles.colour.data()+128,deepFiles.normal.data()+128+top,shapes,error,1),"the half-size normals upload: "+error);
        const auto halfFront=draw(0,nowhere,true),halfSide=draw(1.5707963f,nowhere,true);
        auto same=[](const std::array<std::uint8_t,4>& a,const std::array<std::uint8_t,4>& b){for(int c=0;c<3;++c)if(std::abs(a[c]-b[c])>3)return false;return true;};
        auto inner=[&](unsigned v,const std::array<std::uint8_t,4>& p){const float want=std::clamp(0.55f+0.6f*(255-v*255/7)/255.0f,0.0f,1.0f);for(int c=0;c<3;++c)if(std::abs(p[c]-expect(v,c)*want)>6)return false;return true;};
        Require(same(wholeFront,halfFront)&&same(wholeSide,halfSide)&&inner(4,halfFront)&&inner(6,halfSide),"the normals at half size draw as whole (view 4 "+text(wholeFront)+" and "+text(halfFront)+
            ", view 6 "+text(wholeSide)+" and "+text(halfSide)+")");
        std::string refused;
        Require(!renderer.SetCards(device.Get(),layout,1,deepFiles.colour.data()+128,deepFiles.normal.data()+128,shapes,refused,layout.Mips())&&!refused.empty(),"a drop leaving no level is refused");
        Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload again: "+error);
    }
    {
        const CardSizing sizing;CardSizing low=sizing;low.least=32;CardSizing none=sizing;none.texelUnits=0;CardSizing capped=sizing;capped.most=256;CardSizing odd=sizing;odd.most=500;
        const unsigned tall=CardCellFor(sizing,4,401,3273),mid=CardCellFor(sizing,4,312,1554),shortTree=CardCellFor(sizing,4,150,600),wide=CardCellFor(sizing,4,1000,1000);
        const unsigned least=CardCellFor(sizing,4,60,300),lower=CardCellFor(low,4,60,300),off=CardCellFor(none,4,60,300),cap=CardCellFor(capped,4,401,3273),odds=CardCellFor(odd,4,401,3273);
        Require(tall==512&&mid==256&&shortTree==128&&wide==512&&least==128&&lower==64&&off==512&&cap==256&&odds==256,"each model's cell by its size ("+std::to_string(tall)+", "+std::to_string(mid)+", "+
            std::to_string(shortTree)+", "+std::to_string(wide)+", "+std::to_string(least)+", "+std::to_string(lower)+", "+std::to_string(off)+", "+std::to_string(cap)+", "+std::to_string(odds)+")");
    }
    {
        CardLayout half=layout;half.cellWidth=16;half.cellHeight=32;half.margin=2;
        CardImage red;red.width=half.Width();red.height=half.Height();red.colour.assign(std::size_t(red.width)*red.height*4,0);red.normal.assign(red.colour.size(),0);
        for(unsigned v=0;v<8;++v)for(unsigned y=2;y<30;++y)for(unsigned x=2;x<14;++x) {
            const std::size_t at=((std::size_t((v/4)*32+y))*red.width+(v%4)*16+x)*4;
            red.colour[at]=200;red.colour[at+1]=40;red.colour[at+2]=40;red.colour[at+3]=255;
            red.normal[at]=128;red.normal[at+1]=128;red.normal[at+2]=255;red.normal[at+3]=255;
        }
        const auto redFiles=FinishCard(red,half);
        CardFit halfFit=fit;halfFit.unitsPerTexel=200.0f/12;halfFit.axis=8;halfFit.base=30;
        const CardShape both[2]{shapes[0],ShapeOf(halfFit,half)};
        const std::size_t top=CardLevelBytes(half)-CardLevelBytes(half,1);
        const CardSet sets[2]{{layout,1,files.colour.data()+128,files.normal.data()+128,0},{half,1,redFiles.colour.data()+128,redFiles.normal.data()+128+top,1}};
        Require(renderer.SetCards(device.Get(),sets,both,error)&&renderer.Cards()==2,"two sets of cards upload: "+error);
        CardInstance trees[2];trees[0].place[0]=1000;trees[0].place[1]=300;trees[0].card=1;trees[0].set=1;trees[1].place[0]=1000;
        Require(renderer.SetInstances(device.Get(),trees,error)&&renderer.Instances()==2,"the two sets' trees upload: "+error);
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport),"the two sets draw: "+error);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        std::array<std::uint8_t,4> own,left;
        std::memcpy(own.data(),static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+64*4,4);std::memcpy(left.data(),static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+45*4,4);
        context->Unmap(read.Get(),0);
        const float want[3]{200/255.0f*0.3f*255,40/255.0f*0.35f*255,40/255.0f*0.4f*255};
        bool red0=true;for(int c=0;c<3;++c)red0=red0&&std::abs(left[c]-want[c])<=6;
        Require(close(own,4)&&red0,"each tree drawn from its own set (set 0's view 4 "+text(own)+", set 1's "+text(left)+")");
        Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload again: "+error);
    }
    auto farDraw=[&](float distance,float& z)->std::array<std::uint8_t,4> {
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=distance;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the far tree uploads: "+error);
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport),"the far tree draws: "+error);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        std::array<std::uint8_t,4> p;std::memcpy(p.data(),static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+64*4,4);context->Unmap(read.Get(),0);
        context->CopyResource(depthRead.Get(),depthTexture.Get());
        HR(context->Map(depthRead.Get(),0,D3D11_MAP_READ,0,&m));std::memcpy(&z,static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+64*4,4);context->Unmap(depthRead.Get(),0);
        return p;
    };
    light.brightness=4;
    float farZ=0;
    pixel=farDraw(20000,farZ);
    const float whole=4*expect(4,1);
    Require(pixel[1]>whole*0.15f&&pixel[1]<whole*0.8f,"soft edges: a tree under a pixel wide shows faded ("+text(pixel)+" of "+std::to_string(whole)+" whole)");
    Require(farZ==1,"and writes no depth, less than half covered ("+std::to_string(farZ)+")");
    light.soft=false;
    pixel=farDraw(20000,farZ);
    Require(pixel[1]==0||pixel[1]>whole*0.9f,"hard edges: whole or nothing ("+text(pixel)+")");
    light.soft=true;
    pixel=farDraw(1000,farZ);
    Require(std::abs(pixel[1]-whole)<=12&&farZ<0.999f,"soft edges leave a near card's inside whole ("+text(pixel)+", depth "+std::to_string(farZ)+")");
    light.brightness=1;
    auto rowCentres=[&](const CardWind& wind,float& top,float& bottom) {
        const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
        CardInstance tree;tree.place[0]=1000;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the swaying tree uploads: "+error);
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,wind,nowhere,DepthWay{},error,&viewport),"the swaying tree draws: "+error);
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        auto centre=[&](unsigned row) {
            const auto* line=static_cast<const std::uint8_t*>(m.pData)+row*m.RowPitch;double sum=0,weight=0;
            for(unsigned x=0;x<128;++x) {const double w=line[x*4+2];sum+=w*(x+0.5);weight+=w;}
            return weight>0?static_cast<float>(sum/weight):-1.0f;
        };
        top=centre(56);bottom=centre(75);context->Unmap(read.Get(),0);
    };
    float calmTop,calmBottom,stormTop,stormBottom;
    rowCentres(still,calmTop,calmBottom);
    CardWind storm;storm.lean=0.5f;storm.rock=0;storm.now.base[1]=storm.prev.base[1]=260;storm.stormSpeed=260;
    rowCentres(storm,stormTop,stormBottom);
    const auto shift=[](float a,float b){return std::to_string(a)+" to "+std::to_string(b);};
    Require(calmTop>0&&stormTop>0&&calmTop-stormTop>4.5f&&calmTop-stormTop<9,"sway: a storm leans the card's top downwind ("+shift(calmTop,stormTop)+")");
    Require(calmBottom>0&&std::abs(calmBottom-stormBottom)<1.5f,"sway: the card's root stays ("+shift(calmBottom,stormBottom)+")");
    storm.lean=0;rowCentres(storm,stormTop,stormBottom);
    Require(std::abs(calmTop-stormTop)<0.01f,"sway off: the card stands ("+shift(calmTop,stormTop)+")");
    CardWind still2;still2.calm=0.2f;still2.now.base[1]=still2.prev.base[1]=12;still2.stormSpeed=260;
    float lowest=1e9f,highest=-1e9f,rootMoved=0;
    for(unsigned i=0;i<8;++i) {
        still2.now.clock=still2.prev.clock=0.3f*i;float top,bottom;rowCentres(still2,top,bottom);
        lowest=std::min(lowest,top);highest=std::max(highest,top);rootMoved=std::max(rootMoved,std::abs(bottom-calmBottom));
    }
    Require(highest-lowest>4&&highest-lowest<12,"calm sway: the card rocks in still air ("+shift(lowest,highest)+")");
    Require(rootMoved<1.5f,"calm sway: its root stays ("+std::to_string(rootMoved)+" pixels)");
    {
        const float upt=fit.unitsPerTexel,c=0.70710678f;
        const float x4=3*upt,x5=-6*upt;
        const float qy=-x4,qx=x5/c+qy;
        const float t4=-qx,t5=-c*(qx+qy);
        CardImage leaf;leaf.width=layout.Width();leaf.height=layout.Height();leaf.colour.assign(std::size_t(leaf.width)*leaf.height*4,0);leaf.normal.assign(leaf.colour.size(),0);
        auto dot=[&](unsigned v,unsigned x0,float toward,bool red) {
            for(unsigned y=30;y<38;++y)for(unsigned x=x0;x<x0+8;++x) {
                const std::size_t at=((std::size_t((v/4)*64+y))*leaf.width+(v%4)*32+x)*4;
                leaf.colour[at]=red?255:0;leaf.colour[at+1]=0;leaf.colour[at+2]=red?0:255;leaf.colour[at+3]=255;
                leaf.normal[at]=128;leaf.normal[at+1]=128;leaf.normal[at+2]=255;leaf.normal[at+3]=static_cast<std::uint8_t>(std::lround((0.5f+0.5f*toward/fit.radius)*255));
            }
        };
        dot(4,15,t4,true);dot(5,6,t5,false);
        const auto leafFiles=FinishCard(leaf,layout);
        Require(renderer.SetCards(device.Get(),layout,1,leafFiles.colour.data()+128,leafFiles.normal.data()+128,shapes,error),"the leaf's card uploads: "+error);
        const float yaw=0.39269908f;
        const float wx=500+qx*std::cos(yaw)+qy*std::sin(yaw),wy=-qx*std::sin(yaw)+qy*std::cos(yaw);
        const float column=64-64*wy/wx,zLeaf=f/(f-n)*(1-n/wx),zFlat=f/(f-n)*(1-n/500);
        auto centres=[&](float& red,float& blue,float& z) {
            const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            CardInstance tree;tree.place[0]=500;tree.place[3]=yaw;
            Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the leaf's tree uploads: "+error);
            Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport),"the leaf's tree draws: "+error);
            context->CopyResource(read.Get(),target.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
            const auto* line=static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch;double r=0,rw=0,b=0,bw=0;
            for(unsigned x=0;x<128;++x) {r+=line[x*4]*(x+0.5);rw+=line[x*4];b+=line[x*4+2]*(x+0.5);bw+=line[x*4+2];}
            context->Unmap(read.Get(),0);
            red=rw>0?static_cast<float>(r/rw):-1.0f;blue=bw>0?static_cast<float>(b/bw):-1.0f;
            context->CopyResource(depthRead.Get(),depthTexture.Get());
            HR(context->Map(depthRead.Get(),0,D3D11_MAP_READ,0,&m));
            std::memcpy(&z,static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+static_cast<unsigned>(column)*4,4);context->Unmap(depthRead.Get(),0);
        };
        auto both=[](float red,float blue){return "red "+std::to_string(red)+", blue "+std::to_string(blue);};
        float red,blue,z;
        centres(red,blue,z);
        Require(red>0&&blue>0&&std::abs(red-blue)<1&&std::abs(red-column)<1.2f,"the depth-corrected views: both views' leaf falls on its own pixel ("+both(red,blue)+", at "+std::to_string(column)+")");
        Require(std::abs(z-zLeaf)<2e-4f,"and the leaf's own depth is written ("+std::to_string(z)+" for "+std::to_string(zLeaf)+", the flat card's "+std::to_string(zFlat)+")");
        light.pixelDepth=false;centres(red,blue,z);
        Require(std::abs(red-blue)<1&&std::abs(z-zFlat)<2e-4f,"NMN_TreeCardPixelDepth 0: the views still agree, the flat card's depth ("+both(red,blue)+", depth "+std::to_string(z)+")");
        light.parallax=false;centres(red,blue,z);
        Require(red-blue>6,"NMN_TreeCardParallax 0: flat views, their leaves apart ("+both(red,blue)+")");
        light.parallax=light.pixelDepth=true;
        Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload again: "+error);
    }
    {
        CardLayout raised=layout;raised.above=4;raised.aboveAngle=30;
        CardImage ring;ring.width=raised.Width();ring.height=raised.Height();ring.colour.assign(std::size_t(ring.width)*ring.height*4,0);ring.normal.assign(ring.colour.size(),0);
        for(unsigned v=0;v<raised.Cells();++v)for(unsigned y=2;y<62;++y)for(unsigned x=2;x<30;++x) {
            const std::size_t at=((std::size_t((v/4)*64+y))*ring.width+(v%4)*32+x)*4;
            const bool fromAbove=v>=raised.views;
            ring.colour[at]=fromAbove?0:255;ring.colour[at+1]=0;ring.colour[at+2]=fromAbove?255:0;ring.colour[at+3]=255;
            ring.normal[at]=128;ring.normal[at+1]=128;ring.normal[at+2]=255;ring.normal[at+3]=128;
        }
        const auto ringFiles=FinishCard(ring,raised);
        Require(renderer.SetCards(device.Get(),raised,1,ringFiles.colour.data()+128,ringFiles.normal.data()+128,shapes,error),"the card with views from above uploads: "+error);
        auto blueShare=[&](float upward,unsigned row) {
            const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            CardInstance tree;tree.place[0]=1000;tree.place[2]=-upward;
            Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the tree under the camera uploads: "+error);
            Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},error,&viewport),"the tree under the camera draws: "+error);
            context->CopyResource(read.Get(),target.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
            const auto* p=static_cast<const std::uint8_t*>(m.pData)+row*m.RowPitch+64*4;
            const float red=p[0]/0.3f,blue=p[2]/0.4f;context->Unmap(read.Get(),0);
            return red+blue>10?blue/(red+blue):-1.0f;
        };
        const float level=blueShare(0,64),halfway=blueShare(1000*std::tan(0.2617994f),81),steep=blueShare(700,108);
        light.parallax=false;const float flat=blueShare(1000*std::tan(0.2617994f),81);light.parallax=true;
        Require(level>=0&&level<0.05f&&halfway>0.4f&&halfway<0.6f&&steep>0.95f,"the views from above: none level with the crown ("+std::to_string(level)+"), half 15 degrees above it ("+
            std::to_string(halfway)+"), all at 35 ("+std::to_string(steep)+")");
        Require(flat>=0&&flat<0.05f,"without the depth-corrected views, the side views alone ("+std::to_string(flat)+")");
        Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload again: "+error);
    }
    {
        CardImage up=card;
        for(std::size_t i=0;i<up.normal.size();i+=4)if(up.colour[i+3]) {up.normal[i]=128;up.normal[i+1]=255;up.normal[i+2]=128;up.normal[i+3]=255;}
        const auto upFiles=FinishCard(up,layout);
        Require(renderer.SetCards(device.Get(),layout,1,upFiles.colour.data()+128,upFiles.normal.data()+128,shapes,error),"the card with normals up uploads: "+error);
        CardLight sunny=light;sunny.sun[0]=sunny.sun[1]=sunny.sun[2]=0.5f;sunny.crown=0;sunny.translucency=0;
        auto sunlit=[&](float x,float strength) {
            const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            CardInstance tree;tree.place[0]=1000;
            Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the sunlit tree uploads: "+error);
            Constants c=constants;c.lightDirection[0]=x;c.lightDirection[1]=0;c.lightDirection[2]=0.7071f;
            sunny.selfShadow=strength;
            Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),c,sunny,still,nowhere,DepthWay{},error,&viewport),"the sunlit tree draws: "+error);
            context->CopyResource(read.Get(),target.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
            std::array<std::uint8_t,4> p;std::memcpy(p.data(),static_cast<const std::uint8_t*>(m.pData)+64*m.RowPitch+64*4,4);
            context->Unmap(read.Get(),0);
            return p;
        };
        const auto behindOn=sunlit(0.7071f,1),behindOff=sunlit(0.7071f,0),frontOn=sunlit(-0.7071f,1),frontOff=sunlit(-0.7071f,0);
        Require(behindOff[1]>behindOn[1]+20&&behindOn[1]>0,"the card's own shade: the sun behind the tree, its leaves shade the camera's ("+text(behindOn)+" against "+text(behindOff)+" without)");
        Require(std::abs(frontOn[1]-frontOff[1])<=2&&frontOn[1]>behindOn[1]+20,"the card's own shade: the sun on the camera's side, the leaves it sees lit ("+text(frontOn)+" against "+text(frontOff)+" without)");
        Require(renderer.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,shapes,error),"the cards upload again: "+error);
    }
    {
        CardInstance tree;tree.place[0]=1000;
        Require(renderer.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the two eyes' tree uploads: "+error);
        const CardHide shown;
        const D3D11_VIEWPORT half[2]{{0,0,64,128,0,1},{64,0,64,128,0,1}};
        Constants eye[2]{constants,constants};eye[0].view[12]=60;eye[1].view[12]=-60;
        auto picture=[&](bool left,bool right) {
            const float clear[4]{};context->ClearRenderTargetView(rtv.Get(),clear);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);
            for(unsigned e=0;e<2;++e)if(e==0?left:right)Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),eye[e],light,still,shown,DepthWay{},error,&half[e]),"an eye's cards draw: "+error);
            context->CopyResource(read.Get(),target.Get());
            D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
            std::vector<std::uint8_t> out(128*128*4);
            for(unsigned y=0;y<128;++y)std::memcpy(out.data()+y*128*4,static_cast<const std::uint8_t*>(m.pData)+y*m.RowPitch,128*4);
            context->Unmap(read.Get(),0);
            return out;
        };
        const auto both=picture(true,true),leftOnly=picture(true,false),rightOnly=picture(false,true);
        unsigned drawn[2]{},wrong=0,spilled=0,differ=0;
        auto lit=[](const std::uint8_t* p) {return p[0]||p[1]||p[2];};
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<64;++x) {
            const std::size_t i=(std::size_t(y)*128+x)*4,j=i+64*4;
            drawn[0]+=lit(&both[i]);drawn[1]+=lit(&both[j]);
            wrong+=std::memcmp(&both[i],&leftOnly[i],4)!=0;wrong+=std::memcmp(&both[j],&rightOnly[j],4)!=0;
            spilled+=lit(&leftOnly[j]);spilled+=lit(&rightOnly[i]);
            differ+=std::memcmp(&both[i],&both[j],4)!=0;
        }
        Require(drawn[0]>50&&drawn[1]>50,"both eyes draw the tree ("+std::to_string(drawn[0])+" / "+std::to_string(drawn[1])+" pixels)");
        Require(spilled==0,"no eye's cards draw into the other eye's half");
        Require(differ>20,"the two eyes see the tree from different places");
        Require(wrong==0,"both eyes' cards in one target match each eye drawn alone ("+std::to_string(wrong)+" pixels differ)");
        std::cout<<"Tree cards in two eyes: "<<drawn[0]<<" / "<<drawn[1]<<" pixels, each half identical to that eye drawn alone: PASS\n";
    }
}
CardVertex CrownCorner(float x,float y,float z,float u,float v) {
    CardVertex c;c.position[0]=x;c.position[1]=y;c.position[2]=z;c.uv[0]=u;c.uv[1]=v;c.normal[0]=-1;c.normal[1]=c.normal[2]=0;return c;
}
void CrownSquare(CardMesh& mesh,float x,float y,float z,float side,bool split) {
    const float h=side*0.5f;const auto base=static_cast<std::uint32_t>(mesh.vertices.size());
    const CardVertex corners[4]{CrownCorner(x,y-h,z-h,0,1),CrownCorner(x,y+h,z-h,1,1),CrownCorner(x,y+h,z+h,1,0),CrownCorner(x,y-h,z+h,0,0)};
    if(!split) {
        mesh.vertices.insert(mesh.vertices.end(),corners,corners+4);
        for(std::uint32_t i:{0u,1u,2u,0u,2u,3u})mesh.indices.push_back(base+i);
    } else {
        for(int i:{0,1,2,0,2,3})mesh.vertices.push_back(corners[i]);
        for(std::uint32_t i=0;i<6;++i)mesh.indices.push_back(base+i);
    }
}
void CheckCrownData() {
    CardMesh mesh;
    CrownSquare(mesh,0,0,200,200,false);
    mesh.draws.push_back({0,6,nullptr,0,true,false,false,1});
    const auto leavesFirst=static_cast<std::uint32_t>(mesh.indices.size());
    for(int i=0;i<13;++i)CrownSquare(mesh,10,-300+i*50.0f,350,20,i==12);
    mesh.draws.push_back({leavesFirst,static_cast<std::uint32_t>(mesh.indices.size())-leavesFirst,nullptr,0.5f,true,true,false,0.8f});
    const std::string names[2]{"bark","leaf"};
    CrownModel crown;std::string why;
    Require(BuildCrown(mesh,names,7,crown,why),"the crown builds: "+why);
    Require(crown.draws.size()==2&&crown.textures.size()==2&&crown.textures[0]=="bark"&&crown.textures[1]=="leaf","crowns: a shape a draw, each its texture's name");
    const auto& trunk=crown.draws[0];const auto& leaves=crown.draws[1];
    Require(trunk.elementCount==0&&trunk.indexCount==6&&trunk.vertexCount==4,"crowns: the opaque trunk is kept whole");
    Require(leaves.elementCount==13&&leaves.indexCount==78&&leaves.vertexCount==54,"crowns: the leaves split into 13 elements, the split square welded by place ("+std::to_string(leaves.elementCount)+")");
    Require(leaves.flags==(kCrownTwoSided|kCrownTint)&&std::abs(leaves.alpha-0.5f)<1e-6f&&std::abs(leaves.materialAlpha-0.8f)<1e-6f,"crowns: the shape's flags and alpha");
    Require(std::abs(leaves.leaf-20)<1e-3f,"crowns: the leaves' median size ("+std::to_string(leaves.leaf)+")");
    std::uint32_t before=0;bool whole=true,marked=true,round=true,shuffled=false;float lastY=-1e9f;
    auto place=[&](const CrownVertex& v,int c){return crown.low[c]+v.position[c]/65535.0f*crown.size[c];};
    for(std::uint32_t k=0;k<leaves.elementCount;++k) {
        const auto& e=crown.elements[leaves.firstElement+k];
        whole=whole&&e.end==before+6;
        for(std::uint32_t i=before;i<e.end;++i) {
            const auto& v=crown.vertices[leaves.firstVertex+crown.indices[leaves.firstIndex+i]];
            marked=marked&&v.position[3]==k;
            for(int c=0;c<3;++c)round=round&&std::abs(place(v,c)-e.centre[c])<=10.05f;
        }
        shuffled=shuffled||e.centre[1]<lastY;lastY=e.centre[1];
        before=e.end;
    }
    Require(whole&&marked&&round,"crowns: each element's triangles together, marked with its rank, round its middle");
    Require(shuffled,"crowns: the elements are in a random order");
    const auto& first=crown.vertices[trunk.firstVertex];
    Require(std::abs(place(first,1)+100)<0.02f&&std::abs(place(first,2)-100)<0.02f&&first.uv[0]==0&&first.uv[1]==0x3C00&&first.normal[0]==-127,"crowns: a vertex's place, uv and normal");
    const auto file=WriteCrown(crown);
    CrownModel read;
    Require(ReadCrown(file,read,why)&&WriteCrown(read)==file,"crowns: the file reads back the same: "+why);
    Require(!ReadCrown(std::span<const std::uint8_t>(file.data(),file.size()-2),read,why),"crowns: a file cut short is refused");
    auto broken=file;
    const std::size_t indices=file.size()-crown.elements.size()*sizeof(CrownElement)-crown.indices.size()*2;
    broken[indices]=0xFF;broken[indices+1]=0x7F;
    Require(!ReadCrown(broken,read,why),"crowns: a shape naming a vertex it does not have is refused");
    std::vector<std::string> head;
    Require(ReadCrownNames(std::span<const std::uint8_t>(file.data(),80),head)&&head.size()==2&&head[1]=="leaf","crowns: the texture names from the file's head");
    CrownModel empty;
    Require(ReadCrown(WriteCrown(empty),read,why)&&read.Empty(),"crowns: an empty crown (none made) is a file too");
    Require(CrownTextureName("textures\\a.dds").size()==16&&CrownTextureName("textures\\a.dds")!=CrownTextureName("textures\\b.dds"),"crowns: a texture's name from its path");
    CrownTexture bc;bc.format=DXGI_FORMAT_BC3_UNORM;bc.width=16;bc.height=8;bc.mips=3;bc.levels.resize(176);
    for(std::size_t i=0;i<bc.levels.size();++i)bc.levels[i]=static_cast<std::uint8_t>(i*7);
    Require(CrownTextureBytes(bc)==176&&CrownLevelBytes(DXGI_FORMAT_BC1_UNORM,4,4)==8&&CrownLevelBytes(DXGI_FORMAT_R8G8B8A8_UNORM,4,4)==64&&CrownLevelBytes(DXGI_FORMAT_R16_FLOAT,4,4)==0,
        "crowns: a texture's level sizes by format");
    CrownTexture back;
    Require(ReadCrownDds(MakeCrownDds(bc),back,why)&&back.format==bc.format&&back.width==16&&back.height==8&&back.mips==3&&back.levels==bc.levels,"crowns: a BC3 texture's DDS reads back: "+why);
    auto dds=MakeCrownDds(bc);dds.pop_back();
    Require(!ReadCrownDds(dds,back,why),"crowns: a DDS whose levels are not its size is refused");
    {
        CardMesh twice;
        CrownSquare(twice,0,0,200,200,false);twice.draws.push_back({0,6,nullptr,0,true,false,false,1});
        const auto second=static_cast<std::uint32_t>(twice.indices.size());
        CrownSquare(twice,0,0,600,100,false);twice.draws.push_back({second,6,nullptr,0,true,false,false,1});
        const auto third=static_cast<std::uint32_t>(twice.indices.size());const auto copied=twice.vertices.size();
        CrownSquare(twice,0,0,200,200,true);twice.draws.push_back({third,6,nullptr,0,true,false,false,1});
        for(auto i=copied;i<twice.vertices.size();++i)twice.vertices[i].normal[2]=1;
        const std::string bark[3]{"bark","bark","bark"},moss[3]{"bark","bark","moss"};
        CrownModel model;std::uint64_t dropped=0;
        Require(BuildCrown(twice,bark,1,model,why),"repeats: the crown builds: "+why);
        const unsigned shapes=DropRepeatedShapes(model,dropped);
        Require(shapes==1&&dropped==2&&model.draws.size()==2,"repeats: the first copy dropped ("+std::to_string(shapes)+" shapes, "+std::to_string(dropped)+" triangles)");
        const auto& kept=model.draws[1];
        Require(model.draws[0].firstVertex==0&&model.draws[0].vertexCount==4&&kept.firstVertex==4&&kept.vertexCount==6&&kept.firstIndex==6&&model.vertices.size()==10&&model.indices.size()==12&&
            model.vertices[kept.firstVertex].normal[2]==127,"repeats: the arrays packed, the later copy (split, its own normals) kept");
        Require(BuildCrown(twice,moss,1,model,why)&&DropRepeatedShapes(model,dropped)==0&&model.draws.size()==3,"repeats: another texture is no repeat");
    }
    {
        std::vector<float> positions,uvs;std::vector<std::uint16_t> indices;
        const unsigned n=32;
        for(unsigned y=0;y<=n;++y)for(unsigned x=0;x<=n;++x) {positions.insert(positions.end(),{x*10.0f,y*10.0f,0.0f});uvs.insert(uvs.end(),{x/float(n),y/float(n)});}
        for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x) {
            const auto a=static_cast<std::uint16_t>(y*(n+1)+x),b=static_cast<std::uint16_t>(a+1),c=static_cast<std::uint16_t>(a+n+2),d=static_cast<std::uint16_t>(a+n+1);
            indices.insert(indices.end(),{a,b,c,a,c,d});
        }
        auto area=[&](const std::vector<std::uint16_t>& list) {
            double sum=0;
            for(std::size_t t=0;t+2<list.size();t+=3) {
                const float* p[3]{&positions[list[t]*3],&positions[list[t+1]*3],&positions[list[t+2]*3]};
                const double ux=p[1][0]-p[0][0],uy=p[1][1]-p[0][1],uz=p[1][2]-p[0][2],vx=p[2][0]-p[0][0],vy=p[2][1]-p[0][1],vz=p[2][2]-p[0][2];
                sum+=0.5*std::sqrt((uy*vz-uz*vy)*(uy*vz-uz*vy)+(uz*vx-ux*vz)*(uz*vx-ux*vz)+(ux*vy-uy*vx)*(ux*vy-uy*vx));
            }
            return sum;
        };
        const auto flat=SimplifyShape(positions,uvs,indices,5);
        bool fewer=true,kept=true,exact=true,valid=true;std::size_t last=indices.size();
        for(const auto& l:flat) {
            fewer=fewer&&l.indices.size()*100<last*85&&!l.indices.empty();last=l.indices.size();
            kept=kept&&std::abs(area(l.indices)-102400)<1024;exact=exact&&l.error<1e-3f;
            for(const auto i:l.indices)valid=valid&&i<positions.size()/3;
        }
        Require(flat.size()>=3&&fewer&&kept&&exact&&valid,"levels: a flat grid "+std::to_string(flat.size())+" levels, down to "+std::to_string(flat.empty()?0:flat.back().indices.size()/3)+
            " triangles, its area kept, its error nil");
        positions.clear();uvs.clear();indices.clear();
        for(unsigned j=0;j<=n;++j)for(unsigned i=0;i<=n;++i) {
            const float angle=6.2831853f*static_cast<float>(i%n)/n;
            positions.insert(positions.end(),{20*std::cos(angle),20*std::sin(angle),j*12.5f});uvs.insert(uvs.end(),{i/float(n),j/float(n)});
        }
        for(unsigned j=0;j<n;++j)for(unsigned i=0;i<n;++i) {
            const auto a=static_cast<std::uint16_t>(j*(n+1)+i),b=static_cast<std::uint16_t>(a+1),c=static_cast<std::uint16_t>(a+n+2),d=static_cast<std::uint16_t>(a+n+1);
            indices.insert(indices.end(),{a,b,c,a,c,d});
        }
        const auto tube=SimplifyShape(positions,uvs,indices,5);
        bool growing=true,seam=true;float error=0;last=indices.size();fewer=valid=true;float widest=0;
        for(const auto& l:tube) {
            fewer=fewer&&l.indices.size()*100<last*85;last=l.indices.size();
            growing=growing&&l.error>=error;error=l.error;
            for(std::size_t t=0;t+2<l.indices.size();t+=3) {
                float lo=2,hi=-1;
                for(int c=0;c<3;++c) {const auto i=l.indices[t+c];valid=valid&&i<positions.size()/3;if(i<positions.size()/3) {lo=std::min(lo,uvs[i*2]);hi=std::max(hi,uvs[i*2]);}}
                widest=std::max(widest,hi-lo);seam=seam&&hi-lo<0.9f;
            }
        }
        Require(tube.size()>=2&&fewer&&growing&&error>0&&valid&&seam,"levels: a tube "+std::to_string(tube.size())+" levels, down to "+std::to_string(tube.empty()?0:tube.back().indices.size()/3)+
            " triangles, the error growing to "+std::to_string(error)+", the widest triangle "+std::to_string(widest)+" of the uv round");
        Require(SimplifyShape(std::span<const float>(positions.data(),30),uvs,std::span<const std::uint16_t>(indices.data(),60),5).empty(),"levels: none for a shape under kSimplifyLeast triangles");
    }
}
void CheckCrownDraw(D3D_DRIVER_TYPE driver) {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    HR(D3D11CreateDevice(nullptr,driver,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
    CardMesh mesh;
    CrownSquare(mesh,0,0,200,200,false);
    mesh.draws.push_back({0,6,nullptr,0,true,false,false,1});
    const auto leavesFirst=static_cast<std::uint32_t>(mesh.indices.size());
    for(int i=0;i<64;++i)CrownSquare(mesh,0,-80+(i%8)*20.0f,420+(i/8)*20.0f,4,false);
    mesh.draws.push_back({leavesFirst,static_cast<std::uint32_t>(mesh.indices.size())-leavesFirst,nullptr,0.5f,true,false,false,1});
    const std::string names[2]{"white","white"};
    CrownModel crown;std::string error;
    Require(BuildCrown(mesh,names,3,crown,error),"the drawn crown builds: "+error);
    CrownTexture white;white.format=DXGI_FORMAT_R8G8B8A8_UNORM;white.width=white.height=4;white.mips=1;white.levels.assign(64,255);
    CardShape shape;shape.halfWidth=100;shape.low=100;shape.high=600;shape.reach=100;shape.top=600;shape.crowned=1;
    TreeCrownRenderer renderer;
    {
        std::vector<CrownModel> models{crown};std::unordered_map<std::string,CrownTexture> textures{{"white",white}};
        Require(renderer.Start(device.Get(),PrepareCrowns(std::move(models),std::move(textures),std::span<const CardShape>(&shape,1)),error),"the crowns start: "+error);
    }
    unsigned frames=0;
    while(!renderer.Ready()&&frames<10000) {Require(renderer.Upload(context.Get(),512,error),"the crowns upload: "+error);++frames;}
    Require(renderer.Ready()&&renderer.UploadFrames()>2&&renderer.Models()==1&&renderer.Textures()==1,"the crowns upload over frames ("+std::to_string(renderer.UploadFrames())+")");
    CardInstance tree;tree.place[0]=1000;
    renderer.SetTrees(PrepareCrownTrees(std::span<const CardInstance>(&tree,1)));
    D3D11_TEXTURE2D_DESC t{};t.Width=t.Height=128;t.MipLevels=t.ArraySize=1;t.Format=DXGI_FORMAT_R8G8B8A8_UNORM;t.SampleDesc.Count=1;t.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,read;ComPtr<ID3D11RenderTargetView> rtv;HR(device->CreateTexture2D(&t,nullptr,&target));HR(device->CreateRenderTargetView(target.Get(),nullptr,&rtv));
    t.BindFlags=0;t.Usage=D3D11_USAGE_STAGING;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;HR(device->CreateTexture2D(&t,nullptr,&read));
    D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=128;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_D32_FLOAT;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depthTexture;ComPtr<ID3D11DepthStencilView> dsv;HR(device->CreateTexture2D(&d,nullptr,&depthTexture));HR(device->CreateDepthStencilView(depthTexture.Get(),nullptr,&dsv));
    const D3D11_VIEWPORT viewport{0,0,128,128,0,1};
    Constants constants;
    const float view[16]{0,0,1,0, -1,0,0,0, 0,1,0,0, 0,0,0,1};
    const float n=10,f=100000;const float projection[16]{1,0,0,0, 0,1,0,0, 0,0,f/(f-n),1, 0,0,-n*f/(f-n),0};
    std::memcpy(constants.view,view,64);std::memcpy(constants.projection,projection,64);
    constants.adjust[2]=200;constants.camera[2]=200;
    CardLight light;const float flat[3]{0.3f,0.35f,0.4f};
    for(unsigned c=0;c<3;++c)light.ambient[c][3]=flat[c];
    const CardWind still;const CardHide nowhere;
    CrownRange range;range.end=4000;range.blend=100;range.leafPixels=0;
    auto clear=[&]{const float none[4]{};context->ClearRenderTargetView(rtv.Get(),none);context->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1,0);};
    auto drawCrown=[&](const CardHide& hidden,const CrownRange& r) {
        Require(renderer.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,hidden,DepthWay{},r,error,&viewport),"the crown draws: "+error);
    };
    auto readBack=[&](auto&& use) {
        context->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE m{};HR(context->Map(read.Get(),0,D3D11_MAP_READ,0,&m));
        use(static_cast<const std::uint8_t*>(m.pData),m.RowPitch);
        context->Unmap(read.Get(),0);
    };
    auto pixel=[&](unsigned x,unsigned y){std::array<std::uint8_t,4> p{};readBack([&](const std::uint8_t* data,UINT pitch){std::memcpy(p.data(),data+y*pitch+x*4,4);});return p;};
    auto drawnIn=[&]{unsigned drawn=0;readBack([&](const std::uint8_t* data,UINT pitch){for(unsigned y=62;y<66;++y)for(unsigned x=62;x<66;++x)drawn+=data[y*pitch+x*4+1]>0?1u:0u;});return drawn;};
    auto text=[](const std::array<std::uint8_t,4>& p){return std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2]);};
    clear();drawCrown(nowhere,range);
    auto p=pixel(64,64);
    bool lit=true;for(int c=0;c<3;++c)lit=lit&&std::abs(p[c]-255*flat[c]*0.85f)<=6;
    Require(lit,"a crown is lit as the cards ("+text(p)+")");
    const auto stats=renderer.TakeStats();
    Require(stats.trees==1&&stats.models==1&&stats.draws==2&&stats.passes.colour.draws==1&&stats.passes.depth.draws==1,"a crown draws its shapes, depth then colour ("+std::to_string(stats.draws)+" draws)");
    CardHide over;over.across=1;over.Hide(0,0);
    clear();drawCrown(over,range);
    p=pixel(64,64);Require(p[1]==0,"a crown in the game's cells is not drawn");
    CrownRange ended=range;ended.end=900;
    clear();drawCrown(nowhere,ended);
    p=pixel(64,64);Require(p[1]==0,"a crown past the crowns' end is not drawn");
    CrownRange half=range;half.end=1050;
    clear();drawCrown(nowhere,half);const unsigned crownHalf=drawnIn();
    CardLayout layout;layout.cellWidth=32;layout.cellHeight=64;layout.margin=2;layout.views=8;
    CardImage card;card.width=layout.Width();card.height=layout.Height();card.colour.assign(std::size_t(card.width)*card.height*4,0);card.normal.assign(card.colour.size(),0);
    for(std::size_t i=0;i<card.colour.size();i+=4) {card.colour[i]=card.colour[i+1]=card.colour[i+2]=200;card.colour[i+3]=255;card.normal[i]=card.normal[i+1]=128;card.normal[i+2]=card.normal[i+3]=255;}
    const auto files=FinishCard(card,layout);
    CardFit fit;fit.radius=100;fit.bottom=0;fit.top=400;fit.unitsPerTexel=200.0f/28;fit.axis=16;fit.base=62;fit.valid=true;
    CardShape cardShape=ShapeOf(fit,layout);cardShape.crowned=1;
    TreeCardRenderer cards;
    Require(cards.SetCards(device.Get(),layout,1,files.colour.data()+128,files.normal.data()+128,std::span<const CardShape>(&cardShape,1),error)&&
        cards.SetInstances(device.Get(),std::span<const CardInstance>(&tree,1),error),"the crowned card uploads: "+error);
    CardLight cardLight=light;cardLight.crownEnd=half.end;cardLight.crownBlend=half.blend;cardLight.parallax=false;
    auto drawCard=[&]{Require(cards.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,cardLight,still,nowhere,DepthWay{},error,&viewport),"the crowned card draws: "+error);};
    clear();drawCard();const unsigned cardHalf=drawnIn();
    clear();drawCard();drawCrown(nowhere,half);const unsigned both=drawnIn();
    cardLight.crownEnd=range.end;
    clear();drawCard();const unsigned cardGone=drawnIn();
    Require(crownHalf==8&&cardHalf==8&&both==16&&cardGone==0,"the band: the crown keeps "+std::to_string(crownHalf)+" of 16 pixels, its card "+std::to_string(cardHalf)+
        ", together "+std::to_string(both)+"; nearer, the card none ("+std::to_string(cardGone)+")");
    CrownRange pruned=range;pruned.leafPixels=3;pruned.leastShare=0.25f;
    renderer.TakeStats();
    clear();drawCrown(nowhere,pruned);
    const auto prunedStats=renderer.TakeStats();
    clear();drawCrown(nowhere,range);
    const auto fullStats=renderer.TakeStats();
    const double kept=static_cast<double>(prunedStats.indices)/static_cast<double>(std::max<std::uint64_t>(prunedStats.fullIndices,1));
    const double expected=(6.0+20*6.0)/(6.0+64*6.0);
    Require(std::abs(kept-expected)<1e-6&&fullStats.indices==fullStats.fullIndices,"pruning draws the elements kept ("+std::to_string(kept)+" of the triangles, "+std::to_string(expected)+" wanted)");
    CardInstance around[4]{};around[0].place[0]=1000;around[1].place[0]=-1000;around[2].place[1]=3000;around[3].place[0]=3000;
    renderer.SetTrees(PrepareCrownTrees(std::span<const CardInstance>(around,3)));
    renderer.TakeStats();clear();drawCrown(nowhere,range);
    const auto culled=renderer.TakeStats();
    Require(culled.trees==1&&culled.inRange==3&&culled.models==1&&culled.draws==2,"the crowns in the view alone: "+std::to_string(culled.trees)+" of "+std::to_string(culled.inRange)+" in range drawn");
    p=pixel(64,64);Require(p[1]>0,"the crown ahead still drawn");
    const CardInstance pair[2]{around[0],around[3]};
    renderer.SetTrees(PrepareCrownTrees(std::span<const CardInstance>(pair,2)));
    CrownRange banded=range;banded.leafPixels=0.2f;banded.leastShare=0.01f;
    renderer.TakeStats();clear();drawCrown(nowhere,banded);
    const auto bandStats=renderer.TakeStats();
    const double farPixels=4*64/std::sqrt(3000.0*3000+200*200),farShare=farPixels*farPixels/(0.2*0.2);
    const auto farKeep=static_cast<std::uint64_t>(std::min(64.0,std::ceil(1.15*farShare*64)+1));
    const std::uint64_t wanted=(6+64*6)+(6+farKeep*6);
    Require(farKeep<20&&bandStats.indices==wanted&&bandStats.fullIndices==2*(6+64*6)&&bandStats.draws==3,"the crowns pruned by bands: "+std::to_string(bandStats.indices)+" indices of "+
        std::to_string(bandStats.fullIndices)+" ("+std::to_string(wanted)+" wanted), "+std::to_string(bandStats.draws)+" draws");
    const std::string white1[1]{"white"};
    auto startOne=[&](TreeCrownRenderer& r,const CrownModel& model) {
        std::vector<CrownModel> models{model};std::unordered_map<std::string,CrownTexture> textures{{"white",white}};
        Require(r.Start(device.Get(),PrepareCrowns(std::move(models),std::move(textures),std::span<const CardShape>(&shape,1)),error),"a crown starts: "+error);
        while(!r.Ready())Require(r.Upload(context.Get(),1u<<20,error),"a crown uploads: "+error);
        r.SetTrees(PrepareCrownTrees(std::span<const CardInstance>(&tree,1)));
    };
    {
        CardMesh grid;
        const unsigned n=32;
        for(unsigned j=0;j<=n;++j)for(unsigned i=0;i<=n;++i)grid.vertices.push_back(CrownCorner(0,-100+i*200.0f/n,100+j*200.0f/n,i/float(n),1-j/float(n)));
        for(unsigned j=0;j<n;++j)for(unsigned i=0;i<n;++i) {const std::uint32_t a=j*(n+1)+i;for(std::uint32_t k:{a,a+1,a+n+2,a,a+n+2,a+n+1})grid.indices.push_back(k);}
        grid.draws.push_back({0,static_cast<std::uint32_t>(grid.indices.size()),nullptr,0,true,false,false,1});
        CrownModel gridCrown;
        Require(BuildCrown(grid,white1,5,gridCrown,error),"the grid crown builds: "+error);
        TreeCrownRenderer levels;startOne(levels,gridCrown);
        Require(levels.SimplifiedShapes()==1&&levels.Levels()>=3&&levels.RepeatedShapes()==0&&levels.Triangles()==2048,"the grid's levels made ("+std::to_string(levels.Levels())+")");
        CrownRange trunks=range;trunks.trunkPixels=1;
        levels.TakeStats();clear();
        Require(levels.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},trunks,error,&viewport),"the grid draws: "+error);
        const auto coarse=levels.TakeStats();p=pixel(64,64);
        trunks.trunkPixels=0;clear();
        Require(levels.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},trunks,error,&viewport),"the grid draws whole: "+error);
        const auto whole=levels.TakeStats();
        Require(coarse.indices*4<coarse.fullIndices&&coarse.fullIndices==2048*3&&whole.indices==whole.fullIndices&&whole.fullIndices==2048*3&&p[1]>0,"an opaque shape at its coarsest level within "
            "NMN_TreeCrownTrunkPixels ("+std::to_string(coarse.indices)+" of "+std::to_string(coarse.fullIndices)+" indices), whole at 0 ("+std::to_string(whole.indices)+"), the middle covered ("+text(p)+")");
        Require(coarse.cpuCalls==1&&coarse.cpuMs>0,"the CPU's time in the draw counted");
    }
    {
        CardMesh front;CrownSquare(front,-150,0,200,200,false);
        for(auto& v:front.vertices) {v.normal[0]=0;v.normal[2]=1;}
        front.draws.push_back({0,6,nullptr,0,true,false,false,1});
        CrownModel frontCrown;
        Require(BuildCrown(front,white1,9,frontCrown,error),"the square crown builds: "+error);
        TreeCrownRenderer shade;startOne(shade,frontCrown);
        CardLight sunny=light;sunny.sun[0]=sunny.sun[1]=sunny.sun[2]=0.5f;sunny.translucency=0;
        auto sunlit=[&](float x,float strength,bool sets) {
            Constants c=constants;c.lightDirection[0]=x;c.lightDirection[1]=0;c.lightDirection[2]=0.7071f;
            sunny.selfShadow=strength;clear();
            Require(shade.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),c,sunny,still,nowhere,DepthWay{},range,error,&viewport,false,nullptr,sets?cards.SetViews():std::span<const CardSetViews>{}),
                "the sunlit crown draws: "+error);
            return pixel(64,64);
        };
        const auto behindOn=sunlit(0.7071f,1,true),behindOff=sunlit(0.7071f,0,true),frontOn=sunlit(-0.7071f,1,true),frontOff=sunlit(-0.7071f,0,true),bare=sunlit(0.7071f,1,false);
        Require(behindOff[1]>behindOn[1]+20&&behindOn[1]>0,"the crown's own shade: the sun behind the tree, its card's leaves shade it ("+text(behindOn)+" against "+text(behindOff)+" without)");
        Require(std::abs(frontOn[1]-frontOff[1])<=2&&frontOn[1]>behindOn[1]+20,"the crown's own shade: the sun on the camera's side, lit ("+text(frontOn)+" against "+text(frontOff)+" without)");
        Require(std::abs(bare[1]-behindOff[1])<=2,"the crown's own shade: none without the cards' sets ("+text(bare)+")");
        const BoundMap game(device.Get(),context.Get());
        auto mapped=[&](ID3D11ShaderResourceView* map,ID3D11DepthStencilView* bound) {
            Constants c=constants;c.lightDirection[0]=-0.7071f;c.lightDirection[1]=0;c.lightDirection[2]=0.7071f;sunny.selfShadow=0;
            CardShadow shadow;shadow.map=map;shadow.proj[0][0]=shadow.proj[0][5]=1/4000.0f;shadow.proj[0][12]=0.25f;shadow.proj[0][13]=shadow.proj[0][14]=0.5f;shadow.proj[0][10]=-1/4000.0f;shadow.proj[0][15]=1;
            shadow.texel[0]=shadow.texel[3]=1;std::copy_n(c.lightDirection,3,shadow.light);shadow.light[3]=1;shadow.ends[0]=5000;shadow.reach=5250;
            clear();context->OMSetRenderTargets(0,nullptr,bound);
            Require(shade.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),c,sunny,still,nowhere,DepthWay{},range,error,&viewport,false,&shadow),"the crown under the game's map draws: "+error);
            Require(ContextSpy(context.Get()).HasDepthTarget(bound),"the crown restores the game's depth target");
            context->OMSetRenderTargets(0,nullptr,nullptr);
            return pixel(64,64);
        };
        const auto open=mapped(game.view.Get(),nullptr),stillBound=mapped(game.view.Get(),game.target.Get());
        context->ClearDepthStencilView(game.target.Get(),D3D11_CLEAR_DEPTH,0,0);const auto closed=mapped(game.view.Get(),nullptr);
        Require(open[1]>closed[1]+20&&stillBound==open,"the crown reads the game's own map though it is still bound for drawing ("+text(stillBound)+", "+text(open)+" when it is not, "+text(closed)+" in shade)");
        std::cout<<"Tree crowns: render targets before shadow SRV, game DSV restored: PASS\n";
    }
    {
        CardMesh leaf;CrownSquare(leaf,0,0,200,200,false);
        leaf.draws.push_back({0,6,nullptr,0.5f,true,false,false,1});
        const std::string striped[1]{"stripes"};
        CrownModel leafCrown;
        Require(BuildCrown(leaf,striped,11,leafCrown,error),"the striped leaf builds: "+error);
        CrownTexture stripes;stripes.format=DXGI_FORMAT_R8G8B8A8_UNORM;stripes.width=stripes.height=64;stripes.mips=7;
        for(unsigned level=0;level<7;++level) {
            const unsigned side=64u>>level;
            for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x) {
                const bool green=(x&1u)==0;
                for(std::uint8_t c:{std::uint8_t(green?0:255),std::uint8_t(green?255:0),std::uint8_t(0),std::uint8_t(green?255:0)})stripes.levels.push_back(c);
            }
        }
        TreeCrownRenderer striped1;
        {
            std::vector<CrownModel> models{leafCrown};std::unordered_map<std::string,CrownTexture> textures{{"stripes",stripes}};
            Require(striped1.Start(device.Get(),PrepareCrowns(std::move(models),std::move(textures),std::span<const CardShape>(&shape,1)),error),"the striped leaf starts: "+error);
        }
        while(!striped1.Ready())Require(striped1.Upload(context.Get(),1u<<20,error),"the striped leaf uploads: "+error);
        striped1.SetTrees(PrepareCrownTrees(std::span<const CardInstance>(&tree,1)));
        clear();
        Require(striped1.Draw(context.Get(),rtv.Get(),nullptr,dsv.Get(),constants,light,still,nowhere,DepthWay{},range,error,&viewport),"the striped leaf draws: "+error);
        unsigned drawn=0,reddest=0;
        readBack([&](const std::uint8_t* data,UINT pitch){for(unsigned y=56;y<72;++y)for(unsigned x=56;x<72;++x) {const auto* q=data+y*pitch+x*4;if(q[1]>0) {++drawn;reddest=std::max<unsigned>(reddest,q[0]);}}});
        Require(drawn>=16&&reddest<=2,"a leaf's colour weighted by its texels' alpha: no red from its transparent texels ("+std::to_string(drawn)+" pixels drawn, the reddest "+std::to_string(reddest)+")");
    }
}
void CheckSeasons() {
    const char* ini="[Settings]\r\n;5 - seasonal\r\nSeason Type = 5\r\nMorning Star = 1\r\nFrost Fall = 4\r\nEvening Star = 0\r\n\r\n"
        "[Winter]\r\nIgnore auto generated WIN formswap = false\r\nSkip Tree = true\r\nSkip Land Textures = true\r\nWorldspaces = Tamriel|DLC2SolstheimWorld\r\nTrees = true\r\n"
        "[Spring]\r\nTrees = false\r\n[Autumn]\r\nWorldspaces = Tamriel\r\n";
    auto s=ParseSeasonSettings(ini);
    Require(s.read&&s.type==5&&s.badLines==0,"seasons: the INI read whole");
    Require(SeasonFor(s,0)==Season::Winter&&SeasonFor(s,9)==Season::Autumn&&SeasonFor(s,11)==Season::None&&SeasonFor(s,5)==Season::Summer,
        "seasons: Season Type 5 follows the month (Morning Star winter, Frost Fall autumn, Evening Star none, Mid Year its default summer)");
    s.type=4;Require(SeasonFor(s,0)==Season::Autumn,"seasons: Season Type 4 is autumn all year");
    s.type=0;Require(SeasonFor(s,0)==Season::None,"seasons: Season Type 0 is none");
    Require(SeasonFor(SeasonSettings{},0)==Season::None,"seasons: no INI, no season");
    const SeasonSettings plain;
    Require(RulesSeasonFor(2,true,Season::Winter,plain,0)==Season::Spring&&RulesSeasonFor(kSeasonAlways,true,Season::Winter,plain,0)==Season::None,"rules' season: NMN_Season decides before all");
    Require(RulesSeasonFor(0,true,Season::Autumn,plain,0)==Season::Autumn&&RulesSeasonFor(0,true,Season::None,plain,0)==Season::None,"rules' season: Seasons of Skyrim's when it is loaded, none when it has none");
    Require(RulesSeasonFor(0,false,Season::None,plain,0)==Season::Winter&&RulesSeasonFor(0,false,Season::None,plain,3)==Season::Spring&&RulesSeasonFor(0,false,Season::None,plain,7)==Season::Summer&&
        RulesSeasonFor(0,false,Season::None,plain,8)==Season::Autumn&&RulesSeasonFor(0,false,Season::None,plain,11)==Season::Winter,"rules' season: by the month without it");
    Require(RulesFileName("",Season::Winter)=="GrassRules.Winter.ini"&&RulesFileName("",Season::Autumn)=="GrassRules.Autumn.ini"&&RulesFileName("",Season::None)=="GrassRules.ini","rules' season: its file's name");
    Require(RulesFileName("GrassOfSkyrim",Season::None)=="GrassOfSkyrim_GrassRules.ini"&&RulesFileName("GrassOfSkyrim",Season::Spring)=="GrassOfSkyrim_GrassRules.Spring.ini","rules preset: its files' names");
    Require(RulesPresetOf("GrassOfSkyrim_GrassRules.ini")=="GrassOfSkyrim"&&RulesPresetOf("Filler Grass_grassrules.WINTER.ini")=="Filler Grass"&&RulesPresetOf("My_Own_GrassRules.Autumn.ini")=="My_Own","rules preset: named by its files, in any case");
    for(const char* other:{"GrassRules.ini","GrassRules.Winter.ini","_GrassRules.ini","NMN_SurfaceAtlas.dds","Foo_GrassRules.ini.bak","Foo_GrassRules.Monday.ini","FooGrassRules.ini"})Require(RulesPresetOf(other).empty(),std::string("rules preset: none in ")+other);
    {
        std::map<std::string,std::string> disk{{"GrassRules.ini","a"},{"GrassRules.Winter.ini","b"},{"Lawn_GrassRules.ini","c"},{"Lawn_GrassRules.Winter.ini","d"},{"Snow_GrassRules.Winter.ini","e"}};
        auto choose=[&](const char* preset,Season season){return ChooseRules(preset,season,[&](const std::string& name){const auto it=disk.find(name);return it==disk.end()?std::string{}:it->second;});};
        const auto winter=choose("Lawn",Season::Winter),summer=choose("Lawn",Season::Summer);
        Require(winter.text=="d"&&winter.preset&&winter.season&&summer.text=="c"&&summer.preset&&!summer.season&&summer.file=="Lawn_GrassRules.ini","rules preset: its season's file, else its own");
        Require(choose("",Season::Winter).text=="b"&&choose("",Season::Summer).text=="a"&&choose("",Season::None).text=="a"&&!choose("",Season::None).preset,"rules preset: none, the plain files as before");
        const auto missing=choose("Gone",Season::Winter),half=choose("Snow",Season::Summer);
        Require(missing.text=="b"&&!missing.preset&&missing.season&&half.text=="a"&&!half.preset,"rules preset: one without a file for now leaves the plain files");
        disk={{"MeshRules.ini","m"},{"Lawn_MeshRules.ini","n"},{"Lawn_MeshRules.Winter.ini","o"},{"Lawn_GrassRules.ini","c"}};
        auto meshes=[&](const char* preset,Season season){return ChooseRules(preset,season,[&](const std::string& name){const auto it=disk.find(name);return it==disk.end()?std::string{}:it->second;},kMeshRules);};
        Require(RulesFileName("Lawn",Season::Winter,kMeshRules)=="Lawn_MeshRules.Winter.ini"&&RulesFileName("",Season::None,kMeshRules)=="MeshRules.ini"&&RulesPresetOf("Lawn_MeshRules.ini").empty(),"mesh rules: their files' names");
        Require(meshes("Lawn",Season::Winter).text=="o"&&meshes("Lawn",Season::Winter).season&&meshes("Lawn",Season::Summer).text=="n"&&meshes("Lawn",Season::Summer).preset&&
            meshes("Gone",Season::Winter).text=="m"&&!meshes("Gone",Season::Winter).preset&&meshes("",Season::None).text=="m","mesh rules: the grass mod's for the season, else its own, else the shared file");
        disk.clear();const auto none=choose("Lawn",Season::Winter);Require(none.file=="GrassRules.ini"&&none.text.empty()&&!none.preset&&!none.season,"rules preset: no file at all, GrassRules.ini's name and no text");
    }
    Require(s.skipAutoTrees&&s.skipAutoLand&&!s.ignoreAutoWinter,"seasons: winter's own formswap settings read");
    const auto marked=ParseSeasonSettings("\xEF\xBB\xBF[Settings]\r\nSeason Type = 1\r\n");
    Require(marked.type==1&&marked.badLines==0&&SeasonFor(marked,6)==Season::Winter,"seasons: an INI with a byte-order mark read whole");
    Require(SeasonOf(1)==Season::Winter&&SeasonOf(4)==Season::Autumn&&SeasonOf(0)==Season::None&&SeasonOf(5)==Season::None,
        "seasons: GetCurrentSeason's numbers as seasons");
    Require(SeasonSwapsTrees(s,Season::Winter,"tamriel")&&SeasonSwapsTrees(s,Season::Winter,"DLC2SolstheimWorld")&&!SeasonSwapsTrees(s,Season::Winter,"SovngardeWorld"),
        "seasons: winter swaps trees in its listed worldspaces alone");
    Require(!SeasonSwapsTrees(s,Season::Spring,"Tamriel")&&SeasonSwapsTrees(s,Season::Summer,"AnyWorld")&&!SeasonSwapsTrees(s,Season::None,"Tamriel"),
        "seasons: Trees = false swaps none; no list, every worldspace");
    Require(IsSeasonFile("Nature of the Wild Lands_AUT.ini",Season::Autumn)&&IsSeasonFile("x_aut.INI",Season::Autumn)&&!IsSeasonFile("x_WIN.ini",Season::Autumn)
        &&!IsSeasonFile("MainFormSwap_WIN.ini",Season::Winter)&&!IsSeasonFile("_AUT.ini",Season::Autumn)&&!IsSeasonFile("Serialization.ini",Season::Winter),
        "seasons: the swap files by suffix, Seasons of Skyrim's own winter formswap apart");
    unsigned bad=0;
    const auto swaps=ParseSeasonSwaps("[Statics]\r\nrock01|rock01snow\r\n[Trees]\r\n;alder\r\nalder01_summer|alder01AUT\r\n 0xA731C~Skyrim.esm | 0xA731D~Skyrim.esm \r\nlonely\r\n|empty\r\na|b|ignored\r\n[Flora]\r\nx|y\r\n","Trees",bad);
    Require(swaps.size()==3&&swaps[0].from=="alder01_summer"&&swaps[0].to=="alder01AUT"&&swaps[1].from=="0xA731C~Skyrim.esm"&&swaps[1].to=="0xA731D~Skyrim.esm"&&swaps[2].to=="b"&&bad==2,
        "seasons: the [Trees] lines alone, trimmed, the broken ones counted");
    unsigned landBad=0;
    const auto land=ParseSeasonSwaps("\xEF\xBB\xBF[LandTextures]\r\n;LDirt01|LSnow01\r\n0xC14~Skyrim.esm|0x89B~Skyrim.esm\r\n[Trees]\r\nt|u\r\n[landtextures]\r\nLTundra01|LTundra01AUT\r\n","LandTextures",landBad);
    Require(land.size()==2&&land[0].from=="0xC14~Skyrim.esm"&&land[0].to=="0x89B~Skyrim.esm"&&land[1].to=="LTundra01AUT"&&landBad==0,
        "seasons: the [LandTextures] lines, whichever case, after a byte-order mark");
    std::uint32_t id{};std::string plugin;
    Require(SplitFormId("0xA731C~Skyrim.esm",id,plugin)&&id==0xA731C&&plugin=="Skyrim.esm"&&SplitFormId("801~My Trees.esp",id,plugin)&&id==0x801&&plugin=="My Trees.esp",
        "seasons: 0xID~Plugin read, the 0x optional");
    Require(!SplitFormId("alder01AUT",id,plugin)&&!SplitFormId("0xZZ~Skyrim.esm",id,plugin)&&!SplitFormId("0x12~",id,plugin),"seasons: EditorIDs and broken IDs are not form IDs");
}
}
void CheckTreeCards(D3D_DRIVER_TYPE driver) {
    CheckVertices();
    CheckFitAndCodec();
    CheckBake(driver);
    CheckViewsAndMips();
    CheckDraw(driver);
    std::cout<<"Tree cards: game vertex layouts, fit, BC3 and DDS, spread, the bake from front, back and edge, views, coverage down the mips, the draw and its sway, its own shade: PASS\n";
    CheckCrownData();
    CheckCrownDraw(driver);
    std::cout<<"Tree crowns: elements found, welded and shuffled whole, the file and DDS read back, repeats dropped, levels of a grid and a tube, the upload over frames, lit as the cards, hidden and ended, the band shared with the card, pruning, in the view alone, pruned by bands, trunk levels, their own shade, leaf colour by alpha: PASS\n";
    CheckSeasons();
    std::cout<<"Seasons: Seasons of Skyrim's season by type and month, its worldspaces and trees, the swap files' names and [Trees] lines: PASS\n";
}
