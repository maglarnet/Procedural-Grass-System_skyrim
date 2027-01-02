// SPDX-License-Identifier: GPL-3.0-only
#include "TreeCards.h"
#include "GrassPipeline.h"
#include "GrassPrograms.h"
#include "GrassWorld.h"
#include "StateGuard.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
namespace NMN::Grass {
namespace {
constexpr float kTwoPi=6.28318530718f;
constexpr unsigned kDrawFloats=kCardDrawFloats;
constexpr float kMaxCardSets=16;
std::uint8_t Byte(float v) {return static_cast<std::uint8_t>(std::clamp(v,0.0f,255.0f)+0.5f);}
float Unpack(std::uint8_t v) {return v/255.0f*2-1;}
std::uint8_t Pack(float v) {return Byte((v*0.5f+0.5f)*255.0f);}
void Normalize(float n[3]) {
    const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
    if(length>1e-6f) {n[0]/=length;n[1]/=length;n[2]/=length;}else {n[0]=n[1]=0;n[2]=1;}
}
struct Level {unsigned width{},height{};std::vector<std::uint8_t> colour,normal;};
Level Halve(const Level& from) {
    Level to;to.width=std::max(from.width/2,1u);to.height=std::max(from.height/2,1u);
    to.colour.assign(std::size_t(to.width)*to.height*4,0);to.normal.assign(to.colour.size(),0);
    for(unsigned y=0;y<to.height;++y)for(unsigned x=0;x<to.width;++x) {
        float weight=0,alpha=0,rgb[3]{},plain[3]{},n[3]{},nPlain[3]{},depth=0,depthPlain=0;
        for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx) {
            const unsigned sx=std::min(x*2+dx,from.width-1),sy=std::min(y*2+dy,from.height-1);
            const std::size_t at=(std::size_t(sy)*from.width+sx)*4;
            const float a=from.colour[at+3]/255.0f;
            alpha+=a;weight+=a;
            for(int c=0;c<3;++c) {rgb[c]+=from.colour[at+c]*a;plain[c]+=from.colour[at+c];const float v=Unpack(from.normal[at+c]);n[c]+=v*a;nPlain[c]+=v;}
            depth+=from.normal[at+3]*a;depthPlain+=from.normal[at+3];
        }
        const std::size_t at=(std::size_t(y)*to.width+x)*4;
        const bool covered=weight>1e-4f;
        for(int c=0;c<3;++c)to.colour[at+c]=Byte(covered?rgb[c]/weight:plain[c]/4);
        to.colour[at+3]=Byte(alpha/4*255.0f);
        float normal[3]{covered?n[0]:nPlain[0],covered?n[1]:nPlain[1],covered?n[2]:nPlain[2]};Normalize(normal);
        for(int c=0;c<3;++c)to.normal[at+c]=Pack(normal[c]);
        to.normal[at+3]=Byte(covered?depth/weight:depthPlain/4);
    }
    return to;
}
float KeptShare(const Level& level,unsigned x0,unsigned y0,unsigned width,unsigned height,float scale) {
    unsigned kept=0;
    for(unsigned y=y0;y<y0+height;++y)for(unsigned x=x0;x<x0+width;++x)kept+=level.colour[(std::size_t(y)*level.width+x)*4+3]*scale>=127.5f?1u:0u;
    return static_cast<float>(kept)/static_cast<float>(width*height);
}
void KeepCoverage(Level& level,const CardLayout& layout,unsigned mip,const std::vector<float>& shares) {
    const unsigned cw=std::max(layout.cellWidth>>mip,1u),ch=std::max(layout.cellHeight>>mip,1u);
    for(unsigned cell=0;cell<layout.Cells();++cell) {
        const unsigned x0=(cell%layout.columns)*cw,y0=(cell/layout.columns)*ch;
        if(shares[cell]<=0||x0+cw>level.width||y0+ch>level.height)continue;
        float low=0,high=255;
        for(int i=0;i<24;++i) {const float middle=(low+high)*0.5f;(KeptShare(level,x0,y0,cw,ch,middle)>=shares[cell]?high:low)=middle;}
        for(unsigned y=y0;y<y0+ch;++y)for(unsigned x=x0;x<x0+cw;++x) {
            auto& a=level.colour[(std::size_t(y)*level.width+x)*4+3];a=Byte(a*high);
        }
    }
}
std::uint16_t To565(const float c[3]) {
    const auto r=static_cast<unsigned>(std::clamp(c[0],0.0f,255.0f)*31.0f/255.0f+0.5f),g=static_cast<unsigned>(std::clamp(c[1],0.0f,255.0f)*63.0f/255.0f+0.5f),
        b=static_cast<unsigned>(std::clamp(c[2],0.0f,255.0f)*31.0f/255.0f+0.5f);
    return static_cast<std::uint16_t>((r<<11)|(g<<5)|b);
}
void From565(std::uint16_t v,float c[3]) {
    const unsigned r=(v>>11)&31,g=(v>>5)&63,b=v&31;
    c[0]=static_cast<float>((r<<3)|(r>>2));c[1]=static_cast<float>((g<<2)|(g>>4));c[2]=static_cast<float>((b<<3)|(b>>2));
}
void ColourBlock(const std::uint8_t block[16][4],std::uint8_t out[8]) {
    float mean[3]{};for(int i=0;i<16;++i)for(int c=0;c<3;++c)mean[c]+=block[i][c]/16.0f;
    float cov[6]{};
    for(int i=0;i<16;++i) {
        const float d[3]{block[i][0]-mean[0],block[i][1]-mean[1],block[i][2]-mean[2]};
        cov[0]+=d[0]*d[0];cov[1]+=d[0]*d[1];cov[2]+=d[0]*d[2];cov[3]+=d[1]*d[1];cov[4]+=d[1]*d[2];cov[5]+=d[2]*d[2];
    }
    float axis[3]{1,1,1};
    for(int k=0;k<8;++k) {
        const float next[3]{cov[0]*axis[0]+cov[1]*axis[1]+cov[2]*axis[2],cov[1]*axis[0]+cov[3]*axis[1]+cov[4]*axis[2],cov[2]*axis[0]+cov[4]*axis[1]+cov[5]*axis[2]};
        const float length=std::sqrt(next[0]*next[0]+next[1]*next[1]+next[2]*next[2]);
        if(length<1e-6f)break;
        for(int c=0;c<3;++c)axis[c]=next[c]/length;
    }
    float lo=std::numeric_limits<float>::max(),hi=-lo;
    for(int i=0;i<16;++i) {
        const float t=(block[i][0]-mean[0])*axis[0]+(block[i][1]-mean[1])*axis[1]+(block[i][2]-mean[2])*axis[2];
        lo=std::min(lo,t);hi=std::max(hi,t);
    }
    float e0[3],e1[3];for(int c=0;c<3;++c) {e0[c]=mean[c]+axis[c]*hi;e1[c]=mean[c]+axis[c]*lo;}
    std::uint16_t c0=To565(e0),c1=To565(e1);
    if(c0<c1)std::swap(c0,c1);
    float palette[4][3];From565(c0,palette[0]);From565(c1,palette[1]);
    for(int c=0;c<3;++c) {palette[2][c]=(2*palette[0][c]+palette[1][c])/3;palette[3][c]=(palette[0][c]+2*palette[1][c])/3;}
    std::uint32_t indices=0;
    if(c0!=c1)
        for(int i=0;i<16;++i) {
            int best=0;float bestError=std::numeric_limits<float>::max();
            for(int p=0;p<4;++p) {
                float e=0;for(int c=0;c<3;++c) {const float d=block[i][c]-palette[p][c];e+=d*d;}
                if(e<bestError) {bestError=e;best=p;}
            }
            indices|=static_cast<std::uint32_t>(best)<<(2*i);
        }
    out[0]=static_cast<std::uint8_t>(c0&0xFF);out[1]=static_cast<std::uint8_t>(c0>>8);out[2]=static_cast<std::uint8_t>(c1&0xFF);out[3]=static_cast<std::uint8_t>(c1>>8);
    for(int b=0;b<4;++b)out[4+b]=static_cast<std::uint8_t>(indices>>(8*b));
}
void AlphaBlock(const std::uint8_t block[16][4],std::uint8_t out[8]) {
    std::uint8_t a0=0,a1=255;for(int i=0;i<16;++i) {a0=std::max(a0,block[i][3]);a1=std::min(a1,block[i][3]);}
    out[0]=a0;out[1]=a1;
    std::uint64_t indices=0;
    if(a0>a1) {
        float levels[8]{static_cast<float>(a0),static_cast<float>(a1)};
        for(int k=2;k<8;++k)levels[k]=((8-k)*a0+(k-1)*a1)/7.0f;
        for(int i=0;i<16;++i) {
            int best=0;float bestError=std::numeric_limits<float>::max();
            for(int k=0;k<8;++k) {const float e=std::abs(block[i][3]-levels[k]);if(e<bestError) {bestError=e;best=k;}}
            indices|=static_cast<std::uint64_t>(best)<<(3*i);
        }
    }
    for(int b=0;b<6;++b)out[2+b]=static_cast<std::uint8_t>(indices>>(8*b));
}
}
bool ReadGameVertices(const std::uint8_t* data,std::size_t size,std::uint64_t desc,std::uint32_t count,const float rows[12],bool colours,std::vector<CardVertex>& out,std::string& why) {
    enum : unsigned {Vertex=1<<0,UV=1<<1,Normal=1<<3,Colors=1<<5};
    const auto flags=static_cast<unsigned>((desc>>44)&0xFFF);
    const unsigned stride=static_cast<unsigned>(desc&0xF)*4;
    auto offset=[&](unsigned attribute){return static_cast<unsigned>((desc>>(4*attribute+4))&0xF)*4;};
    if(!(flags&Vertex)||!(flags&UV)||!stride) {why="the layout has no position or no UV";return false;}
    unsigned position=stride;
    for(unsigned attribute=1;attribute<9;++attribute)if(flags&(1u<<attribute))position=std::min(position,offset(attribute));
    if(position!=8&&position!=16) {why="the position takes "+std::to_string(position)+" bytes";return false;}
    if(!data||std::size_t(count)*stride>size) {why="the vertices read past the data ("+std::to_string(count)+" x "+std::to_string(stride)+" bytes, "+std::to_string(size)+" held)";return false;}
    const unsigned uvAt=offset(1),normalAt=offset(3),colourAt=offset(5);
    if(uvAt+4>stride||((flags&Normal)&&normalAt+4>stride)||((flags&Colors)&&colourAt+4>stride)) {why="an attribute lies past the vertex";return false;}
    out.reserve(out.size()+count);
    for(std::uint32_t i=0;i<count;++i) {
        const std::uint8_t* v=data+std::size_t(i)*stride;
        float p[3];
        if(position==16)std::memcpy(p,v,12);
        else for(int c=0;c<3;++c) {std::uint16_t h;std::memcpy(&h,v+2*c,2);p[c]=HalfToFloat(h);}
        CardVertex cv;
        for(int r=0;r<3;++r)cv.position[r]=rows[r*4]*p[0]+rows[r*4+1]*p[1]+rows[r*4+2]*p[2]+rows[r*4+3];
        std::uint16_t uv[2];std::memcpy(uv,v+uvAt,4);cv.uv[0]=HalfToFloat(uv[0]);cv.uv[1]=HalfToFloat(uv[1]);
        if(flags&Normal) {
            const float n[3]{Unpack(v[normalAt]),Unpack(v[normalAt+1]),Unpack(v[normalAt+2])};
            for(int r=0;r<3;++r)cv.normal[r]=rows[r*4]*n[0]+rows[r*4+1]*n[1]+rows[r*4+2]*n[2];
            Normalize(cv.normal);
        }
        if(colours&&(flags&Colors))for(int c=0;c<4;++c)cv.color[c]=v[colourAt+c]/255.0f;
        out.push_back(cv);
    }
    return true;
}
unsigned CardLayout::Mips() const {
    unsigned mips=1;for(unsigned w=std::min(cellWidth,cellHeight);w>1;w/=2)++mips;
    return mips;
}
unsigned CardCellFor(const CardSizing& sizing,unsigned margin,float radius,float height) {
    const unsigned most=std::bit_floor(std::max(sizing.most,4u)),least=std::min(std::bit_floor(std::max(sizing.least,4u)),most);
    if(!(sizing.texelUnits>0)||!(radius>0)||!(height>0)||!std::isfinite(radius)||!std::isfinite(height))return most;
    const float m=static_cast<float>(margin);
    const float need=std::max(height/sizing.texelUnits+2*m,2*(2*radius/sizing.texelUnits+2*m));
    const float power=std::clamp(std::round(std::log2(std::max(need,1.0f))),std::log2(static_cast<float>(least)),std::log2(static_cast<float>(most)));
    return static_cast<unsigned>(std::exp2(power)+0.5f);
}
CardFit FitCard(const CardMesh& mesh,const CardLayout& layout) {
    CardFit fit;
    float radius=0,bottom=std::numeric_limits<float>::max(),top=-bottom;
    for(const auto& v:mesh.vertices) {
        radius=std::max(radius,std::sqrt(v.position[0]*v.position[0]+v.position[1]*v.position[1]));
        bottom=std::min(bottom,v.position[2]);top=std::max(top,v.position[2]);
    }
    const float usableWidth=static_cast<float>(layout.cellWidth)-2.0f*layout.margin,usableHeight=static_cast<float>(layout.cellHeight)-2.0f*layout.margin;
    if(mesh.vertices.empty()||!(top>bottom)||!(radius>0)||!std::isfinite(radius)||!std::isfinite(top-bottom)||usableWidth<1||usableHeight<1)return fit;
    fit.radius=radius;fit.bottom=bottom;fit.top=top;
    fit.unitsPerTexel=std::max(2*radius/usableWidth,(top-bottom)/usableHeight);
    if(layout.above>0) {
        const float e=std::clamp(layout.aboveAngle,0.0f,90.0f)*kTwoPi/360;
        fit.unitsPerTexel=std::max(fit.unitsPerTexel,((top-bottom)*std::cos(e)+2*radius*std::sin(e))/usableHeight);
    }
    fit.axis=layout.cellWidth*0.5f;fit.base=static_cast<float>(layout.cellHeight-layout.margin);
    fit.valid=true;
    return fit;
}
void CardAxes(unsigned view,unsigned views,float towards[3],float right[3]) {
    const float angle=kTwoPi*static_cast<float>(view)/static_cast<float>(std::max(views,1u));
    const float c=std::cos(angle),s=std::sin(angle);
    towards[0]=c;towards[1]=s;towards[2]=0;right[0]=-s;right[1]=c;right[2]=0;
}
CardFrame CardFrameOf(const CardLayout& layout,const CardFit& fit,unsigned cell) {
    CardFrame f;
    const bool raised=cell>=layout.views;
    const unsigned count=std::max(raised?layout.above:layout.views,1u),k=raised?cell-layout.views:cell;
    const float angle=kTwoPi*static_cast<float>(k)/static_cast<float>(count),c=std::cos(angle),s=std::sin(angle);
    const float e=raised?std::clamp(layout.aboveAngle,0.0f,90.0f)*kTwoPi/360:0.0f,ce=std::cos(e),se=std::sin(e);
    f.towards[0]=c*ce;f.towards[1]=s*ce;f.towards[2]=se;
    f.right[0]=-s;f.right[1]=c;f.right[2]=0;
    f.up[0]=-c*se;f.up[1]=-s*se;f.up[2]=ce;
    f.centre=(fit.bottom+fit.top)*0.5f;
    f.lo=raised?fit.bottom*ce-fit.radius*se:fit.bottom;
    f.reach=raised?fit.radius*ce+(fit.top-fit.bottom)*0.5f*se:fit.radius;
    return f;
}
void SpreadIntoEmpty(CardImage& image,const CardLayout& layout) {
    constexpr unsigned kPasses=16;
    const unsigned W=image.width;
    std::vector<std::uint8_t> filled(std::size_t(image.width)*image.height,0);
    for(std::size_t i=0;i<filled.size();++i)filled[i]=image.colour[i*4+3]>0?1:0;
    for(unsigned cell=0;cell<layout.Cells();++cell) {
        const unsigned x0=(cell%layout.columns)*layout.cellWidth,y0=(cell/layout.columns)*layout.cellHeight;
        const unsigned x1=std::min(x0+layout.cellWidth,image.width),y1=std::min(y0+layout.cellHeight,image.height);
        std::vector<std::size_t> next;
        for(unsigned pass=0;pass<kPasses;++pass) {
            next.clear();
            for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x) {
                const std::size_t at=std::size_t(y)*W+x;
                if(filled[at])continue;
                bool any=false;
                for(int dy=-1;dy<=1&&!any;++dy)for(int dx=-1;dx<=1;++dx) {
                    const int nx=static_cast<int>(x)+dx,ny=static_cast<int>(y)+dy;
                    if(nx<static_cast<int>(x0)||ny<static_cast<int>(y0)||nx>=static_cast<int>(x1)||ny>=static_cast<int>(y1))continue;
                    if(filled[std::size_t(ny)*W+nx]==1) {any=true;break;}
                }
                if(any)next.push_back(at);
            }
            if(next.empty())break;
            for(const auto at:next) {
                const unsigned x=static_cast<unsigned>(at%W),y=static_cast<unsigned>(at/W);
                float rgb[3]{},n[4]{};unsigned count=0;
                for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
                    const int nx=static_cast<int>(x)+dx,ny=static_cast<int>(y)+dy;
                    if(nx<static_cast<int>(x0)||ny<static_cast<int>(y0)||nx>=static_cast<int>(x1)||ny>=static_cast<int>(y1))continue;
                    const std::size_t from=std::size_t(ny)*W+nx;
                    if(filled[from]!=1)continue;
                    for(int c=0;c<3;++c)rgb[c]+=image.colour[from*4+c];
                    for(int c=0;c<4;++c)n[c]+=image.normal[from*4+c];
                    ++count;
                }
                for(int c=0;c<3;++c)image.colour[at*4+c]=Byte(rgb[c]/count);
                for(int c=0;c<4;++c)image.normal[at*4+c]=Byte(n[c]/count);
            }
            for(const auto at:next)filled[at]=1;
        }
        float rgb[3]{},n[4]{};unsigned count=0;
        for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x) {
            const std::size_t at=std::size_t(y)*W+x;
            if(image.colour[at*4+3]==0)continue;
            for(int c=0;c<3;++c)rgb[c]+=image.colour[at*4+c];
            for(int c=0;c<4;++c)n[c]+=image.normal[at*4+c];
            ++count;
        }
        if(!count) {rgb[0]=rgb[1]=rgb[2]=0;n[0]=n[1]=127.5f;n[2]=255;n[3]=0;count=1;}
        for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x) {
            const std::size_t at=std::size_t(y)*W+x;
            if(filled[at])continue;
            for(int c=0;c<3;++c)image.colour[at*4+c]=Byte(rgb[c]/count);
            for(int c=0;c<4;++c)image.normal[at*4+c]=Byte(n[c]/count);
        }
    }
}
std::vector<std::uint8_t> EncodeBC3(const std::uint8_t* rgba,unsigned width,unsigned height) {
    const unsigned bw=(width+3)/4,bh=(height+3)/4;
    std::vector<std::uint8_t> out(std::size_t(bw)*bh*16);
    std::uint8_t block[16][4];
    for(unsigned by=0;by<bh;++by)for(unsigned bx=0;bx<bw;++bx) {
        for(unsigned i=0;i<16;++i) {
            const unsigned x=std::min(bx*4+i%4,width-1),y=std::min(by*4+i/4,height-1);
            std::memcpy(block[i],rgba+(std::size_t(y)*width+x)*4,4);
        }
        std::uint8_t* o=out.data()+(std::size_t(by)*bw+bx)*16;
        AlphaBlock(block,o);ColourBlock(block,o+8);
    }
    return out;
}
std::vector<std::uint8_t> MakeDdsBC3(unsigned width,unsigned height,unsigned mips,const std::vector<std::uint8_t>& levels) {
    std::uint32_t header[32]{};
    header[0]=0x20534444;
    header[1]=124;
    header[2]=0x1|0x2|0x4|0x1000|0x20000|0x80000;
    header[3]=height;header[4]=width;
    header[5]=((width+3)/4)*((height+3)/4)*16;
    header[7]=mips;
    header[19]=32;header[20]=0x4;
    header[21]=0x35545844;
    header[27]=0x1000|0x400000|0x8;
    std::vector<std::uint8_t> out(sizeof(header)+levels.size());
    std::memcpy(out.data(),header,sizeof(header));
    if(!levels.empty())std::memcpy(out.data()+sizeof(header),levels.data(),levels.size());
    return out;
}
CardFiles FinishCard(CardImage image,const CardLayout& layout) {
    SpreadIntoEmpty(image,layout);
    const unsigned mips=layout.Mips();
    Level level;level.width=image.width;level.height=image.height;level.colour=std::move(image.colour);level.normal=std::move(image.normal);
    std::vector<std::uint8_t> colour,normal;
    std::vector<float> shares(layout.Cells());
    for(unsigned cell=0;cell<layout.Cells();++cell) {
        const unsigned x0=(cell%layout.columns)*layout.cellWidth,y0=(cell/layout.columns)*layout.cellHeight;
        shares[cell]=x0+layout.cellWidth<=level.width&&y0+layout.cellHeight<=level.height?KeptShare(level,x0,y0,layout.cellWidth,layout.cellHeight,1):0.0f;
    }
    for(unsigned m=0;m<mips;++m) {
        if(m>0)level=Halve(level);
        std::vector<std::uint8_t> kept;
        if(m>0) {Level scaled;scaled.width=level.width;scaled.height=level.height;scaled.colour=level.colour;KeepCoverage(scaled,layout,m,shares);kept=std::move(scaled.colour);}
        const auto& alpha=m>0?kept:level.colour;
        auto c=EncodeBC3(alpha.data(),level.width,level.height),n=EncodeBC3(level.normal.data(),level.width,level.height);
        colour.insert(colour.end(),c.begin(),c.end());normal.insert(normal.end(),n.begin(),n.end());
    }
    CardFiles files;
    files.colour=MakeDdsBC3(image.width,image.height,mips,colour);files.normal=MakeDdsBC3(image.width,image.height,mips,normal);
    return files;
}
bool TreeCardBaker::Create(ID3D11Device* device,const CardLayout& layout,std::string& error) {
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree cards: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(device!=device_) {
        const auto* programs=PreparePrograms(error);if(!programs)return false;
        vs_.Reset();ps_.Reset();downVs_.Reset();downPs_.Reset();layout_.Reset();
        if(failed(device->CreateVertexShader(programs->cardVertex->GetBufferPointer(),programs->cardVertex->GetBufferSize(),nullptr,&vs_),"vertex shader")||
           failed(device->CreatePixelShader(programs->cardPixel->GetBufferPointer(),programs->cardPixel->GetBufferSize(),nullptr,&ps_),"pixel shader")||
           failed(device->CreateVertexShader(programs->cardDownVertex->GetBufferPointer(),programs->cardDownVertex->GetBufferSize(),nullptr,&downVs_),"averaging vertex shader")||
           failed(device->CreatePixelShader(programs->cardDownPixel->GetBufferPointer(),programs->cardDownPixel->GetBufferSize(),nullptr,&downPs_),"averaging pixel shader"))return false;
        const D3D11_INPUT_ELEMENT_DESC elements[4]{
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,20,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,32,D3D11_INPUT_PER_VERTEX_DATA,0}};
        if(failed(device->CreateInputLayout(elements,4,programs->cardVertex->GetBufferPointer(),programs->cardVertex->GetBufferSize(),&layout_),"input layout"))return false;
        D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=96;buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(failed(device->CreateBuffer(&buffer,nullptr,&constants_),"constants"))return false;
        D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if(failed(device->CreateSamplerState(&sampler,&sampler_),"sampler"))return false;
        D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
        if(failed(device->CreateRasterizerState(&raster,&raster_),"rasteriser state"))return false;
        D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=D3D11_COMPARISON_LESS;
        if(failed(device->CreateDepthStencilState(&depth,&depthState_),"depth state"))return false;
        D3D11_BLEND_DESC blend{};blend.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        blend.RenderTarget[0].SrcBlend=blend.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_ONE;blend.RenderTarget[0].DestBlend=blend.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_ZERO;
        blend.RenderTarget[0].BlendOp=blend.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
        if(failed(device->CreateBlendState(&blend,&blend_),"blend state"))return false;
        device_=device;width_=height_=0;
    }
    if(layout.supersample!=4) {error="NMN tree cards: the bake takes 4 x 4 samples a texel (asked "+std::to_string(layout.supersample)+")";return false;}
    const unsigned width=layout.Width(),height=layout.Height();
    if(width!=width_||height!=height_||layout.cellHeight!=rowHeight_) {
        colour_.Reset();normal_.Reset();depth_.Reset();colourCard_.Reset();normalCard_.Reset();colourRead_.Reset();normalRead_.Reset();
        colourTarget_.Reset();normalTarget_.Reset();colourCardTarget_.Reset();normalCardTarget_.Reset();depthTarget_.Reset();colourSamples_.Reset();normalSamples_.Reset();width_=height_=rowHeight_=0;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=width*4;desc.Height=layout.cellHeight*4;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(failed(device->CreateTexture2D(&desc,nullptr,&colour_),"colour samples")||failed(device->CreateTexture2D(&desc,nullptr,&normal_),"normal samples")||
           failed(device->CreateRenderTargetView(colour_.Get(),nullptr,&colourTarget_),"colour samples' target")||failed(device->CreateRenderTargetView(normal_.Get(),nullptr,&normalTarget_),"normal samples' target")||
           failed(device->CreateShaderResourceView(colour_.Get(),nullptr,&colourSamples_),"colour samples' view")||failed(device->CreateShaderResourceView(normal_.Get(),nullptr,&normalSamples_),"normal samples' view"))return false;
        desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        if(failed(device->CreateTexture2D(&desc,nullptr,&depth_),"depth")||failed(device->CreateDepthStencilView(depth_.Get(),nullptr,&depthTarget_),"depth view"))return false;
        desc.Width=width;desc.Height=height;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(failed(device->CreateTexture2D(&desc,nullptr,&colourCard_),"colour card")||failed(device->CreateTexture2D(&desc,nullptr,&normalCard_),"normal card")||
           failed(device->CreateRenderTargetView(colourCard_.Get(),nullptr,&colourCardTarget_),"colour card's target")||failed(device->CreateRenderTargetView(normalCard_.Get(),nullptr,&normalCardTarget_),"normal card's target"))return false;
        desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(failed(device->CreateTexture2D(&desc,nullptr,&colourRead_),"colour readback")||failed(device->CreateTexture2D(&desc,nullptr,&normalRead_),"normal readback"))return false;
        width_=width;height_=height;rowHeight_=layout.cellHeight;
    }
    return true;
}
bool TreeCardBaker::Bake(ID3D11Device* device,ID3D11DeviceContext* context,const CardMesh& mesh,const CardLayout& layout,const CardFit& fit,std::string& error) {
    if(pending_) {error="NMN tree cards: a bake is still being read";return false;}
    if(!device||!context||!fit.valid||mesh.vertices.empty()||mesh.indices.empty()) {error="NMN tree cards: nothing to bake";return false;}
    if(!Create(device,layout,error))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=static_cast<UINT>(mesh.vertices.size()*sizeof(CardVertex));buffer.Usage=D3D11_USAGE_IMMUTABLE;buffer.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{mesh.vertices.data(),0,0};
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices,indices;
    if(FAILED(device->CreateBuffer(&buffer,&data,&vertices))) {error="NMN tree cards: the vertex buffer failed";return false;}
    buffer.ByteWidth=static_cast<UINT>(mesh.indices.size()*sizeof(std::uint32_t));buffer.BindFlags=D3D11_BIND_INDEX_BUFFER;data.pSysMem=mesh.indices.data();
    if(FAILED(device->CreateBuffer(&buffer,&data,&indices))) {error="NMN tree cards: the index buffer failed";return false;}
    const float clearColour[4]{0,0,0,0},clearNormal[4]{0.5f,0.5f,1,0};
    context->OMSetDepthStencilState(depthState_.Get(),0);context->OMSetBlendState(blend_.Get(),nullptr,0xFFFFFFFF);context->RSSetState(raster_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11Buffer* vb=vertices.Get();const UINT stride=sizeof(CardVertex),offset=0;context->IASetVertexBuffers(0,1,&vb,&stride,&offset);
    context->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    auto* cb=constants_.Get();context->VSSetConstantBuffers(0,1,&cb);context->PSSetConstantBuffers(0,1,&cb);
    auto* sampler=sampler_.Get();context->PSSetSamplers(0,1,&sampler);
    auto put=[&](const float* values,std::size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(context->Map(constants_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN tree cards: Map constants failed";return false;}
        std::memcpy(mapped.pData,values,bytes);context->Unmap(constants_.Get(),0);
        return true;
    };
    constexpr float ss=4;
    ID3D11ShaderResourceView* none[2]{};
    for(unsigned row=0;row<layout.Rows();++row) {
        context->ClearRenderTargetView(colourTarget_.Get(),clearColour);context->ClearRenderTargetView(normalTarget_.Get(),clearNormal);
        context->ClearDepthStencilView(depthTarget_.Get(),D3D11_CLEAR_DEPTH,1,0);
        ID3D11RenderTargetView* targets[2]{colourTarget_.Get(),normalTarget_.Get()};
        context->OMSetRenderTargets(2,targets,depthTarget_.Get());
        context->IASetInputLayout(layout_.Get());
        context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
        for(unsigned column=0;column<layout.columns;++column) {
            const unsigned view=row*layout.columns+column;if(view>=layout.Cells())break;
            const D3D11_VIEWPORT viewport{static_cast<float>(column*layout.cellWidth)*ss,0,static_cast<float>(layout.cellWidth)*ss,static_cast<float>(layout.cellHeight)*ss,0,1};
            context->RSSetViewports(1,&viewport);
            const auto f=CardFrameOf(layout,fit,view);
            for(const auto& draw:mesh.draws) {
                if(!draw.diffuse||!draw.indexCount)continue;
                const float values[24]{f.right[0],f.right[1],f.right[2],1/fit.unitsPerTexel, f.towards[0],f.towards[1],f.towards[2],1/std::max(f.reach,1e-3f),
                    fit.axis,fit.base,static_cast<float>(layout.cellWidth),static_cast<float>(layout.cellHeight), f.lo,draw.alpha,draw.twoSided?1.0f:0.0f,0,
                    draw.tint?1.0f:0.0f,draw.vertexAlpha?1.0f:0.0f,draw.materialAlpha,0, f.up[0],f.up[1],f.up[2],f.centre};
                if(!put(values,sizeof(values)))return false;
                auto* diffuse=draw.diffuse;context->PSSetShaderResources(0,1,&diffuse);
                context->DrawIndexed(draw.indexCount,draw.firstIndex,0);
            }
        }
        context->PSSetShaderResources(0,1,none);
        const float down[4]{0,static_cast<float>(row*layout.cellHeight),0,0};
        if(!put(down,sizeof(down)))return false;
        ID3D11RenderTargetView* cards[2]{colourCardTarget_.Get(),normalCardTarget_.Get()};
        context->OMSetRenderTargets(2,cards,nullptr);
        const D3D11_VIEWPORT place{0,static_cast<float>(row*layout.cellHeight),static_cast<float>(width_),static_cast<float>(layout.cellHeight),0,1};context->RSSetViewports(1,&place);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(downVs_.Get(),nullptr,0);context->PSSetShader(downPs_.Get(),nullptr,0);
        ID3D11ShaderResourceView* samples[2]{colourSamples_.Get(),normalSamples_.Get()};context->PSSetShaderResources(0,2,samples);
        context->Draw(3,0);
        context->PSSetShaderResources(0,2,none);
        context->OMSetRenderTargets(0,nullptr,nullptr);
    }
    ID3D11Buffer* noBuffer=nullptr;const UINT zero=0;context->IASetVertexBuffers(0,1,&noBuffer,&zero,&zero);context->IASetIndexBuffer(nullptr,DXGI_FORMAT_R32_UINT,0);
    context->CopyResource(colourRead_.Get(),colourCard_.Get());context->CopyResource(normalRead_.Get(),normalCard_.Get());
    pending_=true;pendingLayout_=layout;
    return true;
}
bool TreeCardBaker::Collect(ID3D11DeviceContext* context,CardImage& out,bool wait,std::string& error) {
    if(!pending_||!context)return false;
    const UINT flags=wait?0:D3D11_MAP_FLAG_DO_NOT_WAIT;
    D3D11_MAPPED_SUBRESOURCE colour{},normal{};
    HRESULT hr=context->Map(colourRead_.Get(),0,D3D11_MAP_READ,flags,&colour);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return false;
    if(FAILED(hr)) {pending_=false;error="NMN tree cards: reading the colour back failed ("+std::to_string(static_cast<unsigned>(hr))+")";return false;}
    hr=context->Map(normalRead_.Get(),0,D3D11_MAP_READ,flags,&normal);
    if(hr==DXGI_ERROR_WAS_STILL_DRAWING) {context->Unmap(colourRead_.Get(),0);return false;}
    if(FAILED(hr)) {context->Unmap(colourRead_.Get(),0);pending_=false;error="NMN tree cards: reading the normals back failed ("+std::to_string(static_cast<unsigned>(hr))+")";return false;}
    const auto& layout=pendingLayout_;
    out.width=layout.Width();out.height=layout.Height();
    out.colour.resize(std::size_t(out.width)*out.height*4);out.normal.resize(out.colour.size());
    for(unsigned y=0;y<out.height;++y) {
        std::memcpy(&out.colour[std::size_t(y)*out.width*4],static_cast<const std::uint8_t*>(colour.pData)+std::size_t(y)*colour.RowPitch,std::size_t(out.width)*4);
        std::memcpy(&out.normal[std::size_t(y)*out.width*4],static_cast<const std::uint8_t*>(normal.pData)+std::size_t(y)*normal.RowPitch,std::size_t(out.width)*4);
    }
    context->Unmap(normalRead_.Get(),0);context->Unmap(colourRead_.Get(),0);
    pending_=false;
    return true;
}
std::size_t CardLevelBytes(const CardLayout& layout,unsigned from) {
    std::size_t bytes=0;
    for(unsigned w=layout.Width(),h=layout.Height(),m=0;m<layout.Mips();++m,w=std::max(w/2,1u),h=std::max(h/2,1u))if(m>=from)bytes+=std::size_t((w+3)/4)*((h+3)/4)*16;
    return bytes;
}
CardShape ShapeOf(const CardFit& fit,const CardLayout& layout) {
    CardShape shape;
    const float margin=static_cast<float>(layout.margin);
    shape.halfWidth=(fit.axis-margin)*fit.unitsPerTexel;
    shape.low=fit.bottom;
    shape.high=fit.bottom+(fit.base-margin)*fit.unitsPerTexel;
    shape.reach=fit.radius;shape.top=fit.top;
    return shape;
}
void CardCorners(const CardLayout& layout,float& u0,float& u1,float& v0,float& v1) {
    u0=static_cast<float>(layout.margin)/static_cast<float>(layout.cellWidth);u1=1-u0;
    v0=static_cast<float>(layout.margin)/static_cast<float>(layout.cellHeight);v1=1-v0;
}
void CardViews(unsigned views,float towardsX,float towardsY,float yaw,unsigned& first,unsigned& second,float& blend) {
    const float c=std::cos(yaw),s=std::sin(yaw);
    float angle=std::atan2(s*towardsX+c*towardsY,c*towardsX-s*towardsY);
    if(angle<0)angle+=kTwoPi;
    const float f=angle*static_cast<float>(views)/kTwoPi;
    float k=std::floor(f);blend=f-k;
    if(k>=static_cast<float>(views))k-=static_cast<float>(views);
    first=static_cast<unsigned>(k);second=first+1>=views?0:first+1;
}
bool FillCardDraw(float* draw,const CardLight& light,const CardWind& wind,const CardHide& hidden,const CardShadow* shadow,const D3D11_VIEWPORT* bound) {
    static_assert(sizeof(hidden.levels)==128*sizeof(float));
    draw[8]=static_cast<float>(hidden.x0)*4096.0f;draw[9]=static_cast<float>(hidden.y0)*4096.0f;draw[10]=static_cast<float>(std::min(hidden.across,32u));
    draw[11]=bound?bound->Width:0.0f;
    std::memcpy(draw+32,hidden.levels,sizeof(hidden.levels));
    draw[12]=light.brightness;draw[13]=light.debug?1.0f:0.0f;
    draw[14]=light.soft?1.0f:0.0f;draw[15]=light.soft?std::max(light.minWidth,0.0f):0.0f;
    std::copy_n(light.sun,4,draw+16);
    for(unsigned i=0;i<3;++i)std::copy_n(light.ambient[i],4,draw+20+i*4);
    auto air=[](const CardAir& a,float* at) {at[0]=a.base[0];at[1]=a.base[1];at[2]=a.gust;at[3]=a.clock;at[4]=a.drift[0];at[5]=a.drift[1];at[6]=a.gustTime;at[7]=0;};
    air(wind.now,draw+160);air(wind.prev,draw+168);
    draw[176]=wind.fronts[0];draw[177]=wind.fronts[1];draw[178]=std::max(wind.frontStrength,0.0f);
    draw[180]=1/std::max(wind.gustSize,1.0f);draw[181]=1/std::max(wind.frontLength,1.0f);draw[182]=1/std::max(wind.frontWidth,1.0f);draw[183]=1/std::max(wind.stormSpeed,1.0f);
    draw[184]=std::max(wind.lean,0.0f);draw[185]=std::max(wind.rock,0.0f);draw[186]=std::max(wind.frequency,0.0f);draw[187]=wind.lean>0||wind.calm>0?1.0f:0.0f;
    draw[188]=std::max(wind.calm,0.0f);
    draw[192]=std::clamp(light.crown,0.0f,1.0f);draw[193]=std::max(light.translucency,0.0f);draw[194]=std::clamp(light.selfShadow,0.0f,1.0f);
    const bool shaded=shadow&&shadow->map&&shadow->light[3]>0.5f&&shadow->texel[3]>0;
    if(shaded) {
        std::memcpy(draw+196,shadow->proj,sizeof(shadow->proj));std::copy_n(shadow->texel,4,draw+244);std::copy_n(shadow->light,4,draw+248);
        draw[252]=shadow->reach;std::copy_n(shadow->ends,3,draw+253);
    }
    const bool pixelDepth=light.parallax&&light.pixelDepth;
    draw[256]=light.parallax?1.0f:0.0f;draw[257]=pixelDepth?1.0f:0.0f;draw[258]=bound?bound->MinDepth:0.0f;draw[259]=bound?bound->MaxDepth:1.0f;
    const bool crowns=light.crownEnd>0;
    draw[264]=crowns?1.0f:0.0f;draw[265]=crowns?light.crownEnd:0.0f;draw[266]=1/std::max(light.crownBlend,1.0f);
    return shaded;
}
void FillCardSet(float* draw,const CardLayout& layout) {
    draw[0]=static_cast<float>(layout.columns);draw[1]=static_cast<float>(layout.Rows());draw[2]=static_cast<float>(layout.views);
    CardCorners(layout,draw[4],draw[5],draw[6],draw[7]);
    const float raised=std::clamp(layout.aboveAngle,0.0f,90.0f)*kTwoPi/360;
    draw[260]=static_cast<float>(layout.above);draw[261]=std::sin(raised);draw[262]=std::cos(raised);draw[263]=raised;
}
void TreeCardRenderer::Reset() {
    views_.clear();
    vs_.Reset();ps_.Reset();psDepth_[0].Reset();psDepth_[1].Reset();frame_.Reset();draw_.Reset();trees_.Reset();shapes_.Reset();shapesView_.Reset();sets_.clear();ranges_.clear();
    sampler_.Reset();shadowSampler_.Reset();raster_.Reset();depth_[0].Reset();depth_[1].Reset();depthRead_[0].Reset();depthRead_[1].Reset();blend_.Reset();
    for(auto& t:timers_)t={};
    nextTimer_=0;
    device_=nullptr;count_=cards_=0;
}
bool TreeCardRenderer::Create(ID3D11Device* device,std::string& error) {
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree card draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(device==device_&&vs_)return true;
    Reset();
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    if(failed(device->CreateVertexShader(programs->cardDrawVertex->GetBufferPointer(),programs->cardDrawVertex->GetBufferSize(),nullptr,&vs_),"vertex shader")||
       failed(device->CreatePixelShader(programs->cardDrawPixel->GetBufferPointer(),programs->cardDrawPixel->GetBufferSize(),nullptr,&ps_),"pixel shader"))return false;
    for(unsigned r=0;r<2;++r) {
        const auto& blob=programs->cardDrawPixelDepth[r];
        if(failed(device->CreatePixelShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&psDepth_[r]),"pixel depth shader"))return false;
    }
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=sizeof(Constants);buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&frame_),"frame constants"))return false;
    buffer.ByteWidth=kDrawFloats*sizeof(float);
    if(failed(device->CreateBuffer(&buffer,nullptr,&draw_),"draw constants"))return false;
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
    if(failed(device->CreateSamplerState(&sampler,&sampler_),"sampler"))return false;
    D3D11_SAMPLER_DESC compare{};compare.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    compare.AddressU=compare.AddressV=compare.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;compare.ComparisonFunc=D3D11_COMPARISON_LESS_EQUAL;compare.MaxLOD=D3D11_FLOAT32_MAX;
    if(failed(device->CreateSamplerState(&compare,&shadowSampler_),"shadow sampler"))return false;
    D3D11_RASTERIZER_DESC raster{};raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;raster.DepthClipEnable=TRUE;
    if(failed(device->CreateRasterizerState(&raster,&raster_),"rasteriser state"))return false;
    for(unsigned r=0;r<2;++r) {
        D3D11_DEPTH_STENCIL_DESC depth{};depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=r?D3D11_COMPARISON_GREATER_EQUAL:D3D11_COMPARISON_LESS_EQUAL;
        if(failed(device->CreateDepthStencilState(&depth,&depth_[r]),"depth state"))return false;
        depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        if(failed(device->CreateDepthStencilState(&depth,&depthRead_[r]),"depth test state"))return false;
    }
    D3D11_BLEND_DESC blend{};blend.IndependentBlendEnable=TRUE;blend.RenderTarget[0].RenderTargetWriteMask=7;blend.RenderTarget[1].RenderTargetWriteMask=3;
    for(unsigned i=0;i<2;++i) {
        auto& target=blend.RenderTarget[i];target.BlendEnable=TRUE;
        target.SrcBlend=D3D11_BLEND_SRC_ALPHA;target.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOp=D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha=D3D11_BLEND_ZERO;target.DestBlendAlpha=D3D11_BLEND_ONE;target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    }
    if(failed(device->CreateBlendState(&blend,&blend_),"blend state"))return false;
    for(auto& t:timers_) {
        D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT,0},stamp{D3D11_QUERY_TIMESTAMP,0},statistics{D3D11_QUERY_PIPELINE_STATISTICS,0};
        if(FAILED(device->CreateQuery(&disjoint,&t.disjoint))||FAILED(device->CreateQuery(&stamp,&t.begin))||FAILED(device->CreateQuery(&stamp,&t.end))||
           FAILED(device->CreateQuery(&statistics,&t.statistics)))t={};
    }
    device_=device;
    return true;
}
void TreeCardRenderer::CollectTimers(ID3D11DeviceContext* context) {
    for(auto& t:timers_) {
        if(!t.pending)continue;
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};UINT64 begin{},end{};D3D11_QUERY_DATA_PIPELINE_STATISTICS statistics{};
        if(context->GetData(t.disjoint.Get(),&clock,sizeof(clock),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.begin.Get(),&begin,sizeof(begin),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
           context->GetData(t.statistics.Get(),&statistics,sizeof(statistics),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
        t.pending=false;
        if(clock.Disjoint||!clock.Frequency||end<begin)continue;
        const double ms=static_cast<double>(end-begin)*1000.0/static_cast<double>(clock.Frequency);
        std::lock_guard lock(statsMutex_);
        auto& pass=t.depthOnly?stats_.depth:stats_.colour;
        ++pass.timed;pass.ms+=ms;pass.worstMs=std::max(pass.worstMs,ms);
        pass.primitives+=static_cast<double>(statistics.IAPrimitives);pass.shown+=static_cast<double>(statistics.CPrimitives);pass.pixels+=static_cast<double>(statistics.PSInvocations);
    }
}
CardDrawStats TreeCardRenderer::TakeStats() {
    std::lock_guard lock(statsMutex_);
    const auto taken=stats_;stats_={};
    return taken;
}
bool TreeCardRenderer::SetCards(ID3D11Device* device,std::span<const CardSet> sets,std::span<const CardShape> shapes,std::string& error) {
    if(!device||sets.empty()) {error="NMN tree card draw: no device or cards";return false;}
    std::size_t total=0;
    for(const auto& set:sets) {
        if(!set.colours||!set.normals||set.count==0||set.count>D3D11_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION) {error="NMN tree card draw: a set of "+std::to_string(set.count)+" cards";return false;}
        if(set.normalDrop>=set.layout.Mips()) {error="NMN tree card draw: "+std::to_string(set.normalDrop)+" normal levels dropped of "+std::to_string(set.layout.Mips());return false;}
        total+=set.count;
    }
    if(shapes.size()!=total) {error="NMN tree card draw: "+std::to_string(total)+" cards ("+std::to_string(shapes.size())+" shapes)";return false;}
    if(!Create(device,error))return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree card draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    auto make=[&](const CardSet& set,const std::uint8_t* cards,unsigned first,const char* what,Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>& view) {
        const auto& layout=set.layout;const unsigned count=set.count;
        const unsigned mips=layout.Mips()-first;const std::size_t bytes=CardLevelBytes(layout,first);
        D3D11_TEXTURE2D_DESC t{};t.Width=std::max(layout.Width()>>first,1u);t.Height=std::max(layout.Height()>>first,1u);t.MipLevels=mips;t.ArraySize=count;
        t.Format=DXGI_FORMAT_BC3_UNORM;t.SampleDesc.Count=1;t.Usage=D3D11_USAGE_IMMUTABLE;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        std::vector<D3D11_SUBRESOURCE_DATA> data(std::size_t(count)*mips);
        for(unsigned slice=0;slice<count;++slice) {
            std::size_t offset=std::size_t(slice)*bytes;
            for(unsigned w=t.Width,h=t.Height,m=0;m<mips;++m,w=std::max(w/2,1u),h=std::max(h/2,1u)) {
                const UINT pitch=((w+3)/4)*16;
                data[std::size_t(slice)*mips+m]={cards+offset,pitch,0};
                offset+=std::size_t(pitch)*((h+3)/4);
            }
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        if(failed(device->CreateTexture2D(&t,data.data(),&texture),what))return false;
        return !failed(device->CreateShaderResourceView(texture.Get(),nullptr,&view),what);
    };
    sets_.clear();views_.clear();shapes_.Reset();shapesView_.Reset();cards_=0;
    std::vector<Set> made;
    for(const auto& set:sets) {
        Set m;m.layout=set.layout;m.count=set.count;
        if(!make(set,set.colours,0,"colour cards",m.colour)||!make(set,set.normals,set.normalDrop,"normal cards",m.normal))return false;
        made.push_back(std::move(m));
    }
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(sizeof(CardShape)*total);desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(CardShape);
    const D3D11_SUBRESOURCE_DATA initial{shapes.data(),0,0};
    if(failed(device->CreateBuffer(&desc,&initial,&shapes_),"card shapes")||failed(device->CreateShaderResourceView(shapes_.Get(),nullptr,&shapesView_),"card shapes view"))return false;
    sets_=std::move(made);cards_=static_cast<unsigned>(total);
    views_.clear();for(const auto& s:sets_)views_.push_back({s.layout,s.colour.Get(),s.normal.Get()});
    return true;
}
bool TreeCardRenderer::SetInstances(ID3D11Device* device,std::span<const CardInstance> instances,std::string& error) {
    if(!device) {error="NMN tree card draw: no device";return false;}
    if(!Create(device,error))return false;
    trees_.Reset();ranges_.clear();count_=0;
    if(instances.empty())return true;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree card draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    auto bySet=[](const CardInstance& a,const CardInstance& b){return a.set<b.set;};
    std::vector<CardInstance> sorted;
    if(!std::is_sorted(instances.begin(),instances.end(),bySet)) {sorted.assign(instances.begin(),instances.end());std::stable_sort(sorted.begin(),sorted.end(),bySet);instances=sorted;}
    D3D11_BUFFER_DESC desc{};desc.ByteWidth=static_cast<UINT>(sizeof(CardInstance)*instances.size());desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=sizeof(CardInstance);
    const D3D11_SUBRESOURCE_DATA initial{instances.data(),0,0};
    if(failed(device->CreateBuffer(&desc,&initial,&trees_),"trees"))return false;
    for(std::size_t first=0;first<instances.size();) {
        const float set=instances[first].set;std::size_t last=first;
        while(last<instances.size()&&instances[last].set==set)++last;
        if(set>=0&&set<kMaxCardSets&&set==std::floor(set)) {
            const auto index=static_cast<std::size_t>(set);
            if(ranges_.size()<=index)ranges_.resize(index+1);
            auto& range=ranges_[index];range.first=static_cast<unsigned>(first);range.count=static_cast<unsigned>(last-first);
            D3D11_SHADER_RESOURCE_VIEW_DESC view{};view.Format=DXGI_FORMAT_UNKNOWN;view.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
            view.Buffer.FirstElement=range.first;view.Buffer.NumElements=range.count;
            if(failed(device->CreateShaderResourceView(trees_.Get(),&view,&range.view),"trees view"))return false;
        }
        first=last;
    }
    count_=static_cast<unsigned>(instances.size());
    return true;
}
bool TreeCardRenderer::Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion,ID3D11DepthStencilView* depth,const Constants& constants,
    const CardLight& light,const CardWind& wind,const CardHide& hidden,DepthWay way,std::string& error,const D3D11_VIEWPORT* viewport,bool depthDrawn,const CardShadow* shadow) {
    if(!Ready()||!shapesView_)return true;
    if(!context||!depth) {error="NMN tree card draw: no context or depth";return false;}
    CollectTimers(context);
    StateGuard guard(context);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(context->Map(frame_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN tree card draw: map frame constants failed";return false;}
    std::memcpy(mapped.pData,&constants,sizeof(Constants));context->Unmap(frame_.Get(),0);
    if(viewport)context->RSSetViewports(1,viewport);
    D3D11_VIEWPORT bound{};UINT bounds=1;context->RSGetViewports(&bounds,&bound);
    float draw[kDrawFloats]{};
    const bool shaded=FillCardDraw(draw,light,wind,hidden,shadow,bounds?&bound:nullptr);
    const bool pixelDepth=light.parallax&&light.pixelDepth;
    context->SetPredication(nullptr,FALSE);
    const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader((pixelDepth?psDepth_[way.values?1:0]:ps_).Get(),nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    ID3D11Buffer* buffers[2]{frame_.Get(),draw_.Get()};context->VSSetConstantBuffers(0,2,buffers);context->PSSetConstantBuffers(0,2,buffers);
    ID3D11ShaderResourceView* vertexViews[2]{nullptr,shapesView_.Get()};context->VSSetShaderResources(0,2,vertexViews);
    ID3D11SamplerState* samplers[2]{sampler_.Get(),shadowSampler_.Get()};context->PSSetSamplers(0,2,samplers);
    auto issue=[&](bool withColour) {
        draw[3]=withColour?0.0f:1.0f;
        ID3D11RenderTargetView* targets[2]{color,motion};
        context->OMSetRenderTargets(withColour?(motion?2:1):0,withColour?targets:nullptr,depth);
        // The game may still have the shadow map bound as its depth target until we bind ours.
        ID3D11ShaderResourceView* pixelViews[3]{nullptr,nullptr,shaded?shadow->map:nullptr};context->PSSetShaderResources(0,3,pixelViews);
        context->OMSetDepthStencilState((withColour?depthRead_:depth_)[way.tests?1:0].Get(),0);
        auto& timer=timers_[nextTimer_];
        const bool timed=timer.disjoint&&!timer.pending;
        if(timed) {context->Begin(timer.disjoint.Get());context->End(timer.begin.Get());context->Begin(timer.statistics.Get());}
        for(std::size_t s=0;s<sets_.size()&&s<ranges_.size();++s) {
            const auto& set=sets_[s];const auto& range=ranges_[s];
            if(!range.count||!range.view||!set.colour||!set.normal)continue;
            FillCardSet(draw,set.layout);
            if(FAILED(context->Map(draw_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN tree card draw: map draw constants failed";return false;}
            std::memcpy(mapped.pData,draw,sizeof(draw));context->Unmap(draw_.Get(),0);
            ID3D11ShaderResourceView* trees=range.view.Get();context->VSSetShaderResources(0,1,&trees);
            ID3D11ShaderResourceView* cards[2]{set.colour.Get(),set.normal.Get()};context->PSSetShaderResources(0,2,cards);
            context->DrawInstanced(4,range.count,0,0);
        }
        if(timed) {
            context->End(timer.statistics.Get());context->End(timer.end.Get());context->End(timer.disjoint.Get());
            timer.pending=true;timer.depthOnly=!withColour;nextTimer_=(nextTimer_+1)%static_cast<unsigned>(timers_.size());
        }
        {std::lock_guard lock(statsMutex_);++(withColour?stats_.colour:stats_.depth).draws;}
        return true;
    };
    if((!color||!depthDrawn)&&!issue(false))return false;
    return !color||issue(true);
}
}
