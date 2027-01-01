// SPDX-License-Identifier: GPL-3.0-only
#include "TreeCrowns.h"
#include "GrassPipeline.h"
#include "GrassCulling.h"
#include "GrassPrograms.h"
#include "StateGuard.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <queue>
#include <random>
#include <thread>
namespace NMN::Grass {
namespace {
std::uint16_t ToHalf(float v) {
    std::uint32_t bits;std::memcpy(&bits,&v,4);
    const std::uint32_t sign=(bits>>16)&0x8000u,biased=(bits>>23)&0xFFu,mantissa=bits&0x7FFFFFu;
    if(biased==0xFFu)return static_cast<std::uint16_t>(sign|0x7BFFu);
    const int exponent=static_cast<int>(biased)-127+15;
    if(exponent<=0)return static_cast<std::uint16_t>(sign);
    if(exponent>=31)return static_cast<std::uint16_t>(sign|0x7BFFu);
    std::uint32_t half=sign|(static_cast<std::uint32_t>(exponent)<<10)|(mantissa>>13);
    const std::uint32_t rest=mantissa&0x1FFFu;
    if(rest>0x1000u||(rest==0x1000u&&(half&1u)))++half;
    if((half&0x7FFFu)>0x7BFFu)half=sign|0x7BFFu;
    return static_cast<std::uint16_t>(half);
}
std::int8_t ToSnorm(float v) {return static_cast<std::int8_t>(std::lround(std::clamp(v,-1.0f,1.0f)*127.0f));}
std::uint8_t ToUnorm(float v) {return static_cast<std::uint8_t>(std::lround(std::clamp(v,0.0f,1.0f)*255.0f));}
struct Joins {
    std::vector<std::uint32_t> parent;
    explicit Joins(std::size_t n):parent(n) {std::iota(parent.begin(),parent.end(),0u);}
    std::uint32_t Find(std::uint32_t x) {while(parent[x]!=x) {parent[x]=parent[parent[x]];x=parent[x];}return x;}
    void Join(std::uint32_t a,std::uint32_t b) {a=Find(a);b=Find(b);if(a!=b)parent[std::max(a,b)]=std::min(a,b);}
};
struct Place {
    std::uint32_t bits[3]{};
    bool operator==(const Place& other) const {return bits[0]==other.bits[0]&&bits[1]==other.bits[1]&&bits[2]==other.bits[2];}
};
struct PlaceHash {std::size_t operator()(const Place& p) const {return (static_cast<std::size_t>(p.bits[0])*73856093u)^(static_cast<std::size_t>(p.bits[1])*19349663u)^(static_cast<std::size_t>(p.bits[2])*83492791u);}};
constexpr std::uint32_t kCrownMagic=0x434E4D4Eu;
constexpr std::size_t kHeaderWords=13;
template<class T> void Put(std::vector<std::uint8_t>& out,const T& value) {const auto* b=reinterpret_cast<const std::uint8_t*>(&value);out.insert(out.end(),b,b+sizeof(T));}
template<class T> void PutAll(std::vector<std::uint8_t>& out,const std::vector<T>& values) {
    const auto* b=reinterpret_cast<const std::uint8_t*>(values.data());out.insert(out.end(),b,b+values.size()*sizeof(T));
}
struct Reader {
    std::span<const std::uint8_t> bytes;std::size_t at{};
    template<class T> bool Get(T& value) {if(bytes.size()-at<sizeof(T))return false;std::memcpy(&value,bytes.data()+at,sizeof(T));at+=sizeof(T);return true;}
    template<class T> bool GetAll(std::vector<T>& values,std::size_t count) {
        if(count>(bytes.size()-at)/sizeof(T))return false;
        values.resize(count);std::memcpy(values.data(),bytes.data()+at,count*sizeof(T));at+=count*sizeof(T);return true;
    }
};
bool ReadHead(Reader& r,CrownModel& out,std::uint32_t counts[5]) {
    std::uint32_t magic{},format{};
    if(!r.Get(magic)||!r.Get(format)||magic!=kCrownMagic||format!=kCrownFormat)return false;
    for(auto& v:out.low)if(!r.Get(v))return false;
    for(auto& v:out.size)if(!r.Get(v))return false;
    for(unsigned i=0;i<5;++i)if(!r.Get(counts[i]))return false;
    if(counts[0]>65536)return false;
    out.textures.clear();
    for(std::uint32_t i=0;i<counts[0];++i) {
        std::uint16_t length{};if(!r.Get(length)||r.bytes.size()-r.at<length)return false;
        out.textures.emplace_back(reinterpret_cast<const char*>(r.bytes.data()+r.at),length);r.at+=length;
    }
    return true;
}
unsigned BlockBytes(std::uint32_t format) {
    switch(format) {
    case DXGI_FORMAT_BC1_UNORM:case DXGI_FORMAT_BC1_UNORM_SRGB:case DXGI_FORMAT_BC4_UNORM:case DXGI_FORMAT_BC4_SNORM:return 8;
    case DXGI_FORMAT_BC2_UNORM:case DXGI_FORMAT_BC2_UNORM_SRGB:case DXGI_FORMAT_BC3_UNORM:case DXGI_FORMAT_BC3_UNORM_SRGB:
    case DXGI_FORMAT_BC5_UNORM:case DXGI_FORMAT_BC5_SNORM:case DXGI_FORMAT_BC6H_UF16:case DXGI_FORMAT_BC6H_SF16:
    case DXGI_FORMAT_BC7_UNORM:case DXGI_FORMAT_BC7_UNORM_SRGB:return 16;
    default:return 0;
    }
}
bool WholeTexels(std::uint32_t format) {
    switch(format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:case DXGI_FORMAT_B8G8R8A8_UNORM:case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:return true;
    default:return false;
    }
}
UINT RowPitch(std::uint32_t format,unsigned width) {const unsigned block=BlockBytes(format);return block?((width+3)/4)*block:width*4;}
}
bool BuildCrown(const CardMesh& mesh,std::span<const std::string> textures,std::uint32_t seed,CrownModel& out,std::string& why) {
    out=CrownModel{};
    if(mesh.draws.empty()||mesh.vertices.empty()) {why="nothing to keep";return false;}
    if(textures.size()!=mesh.draws.size()) {why="not a texture for each shape";return false;}
    float lo[3]{std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()},hi[3]{-lo[0],-lo[1],-lo[2]};
    for(const auto& d:mesh.draws) {
        if(d.indexCount%3||std::size_t(d.firstIndex)+d.indexCount>mesh.indices.size()) {why="a shape's triangles lie past the mesh's";return false;}
        for(std::uint32_t k=d.firstIndex;k<d.firstIndex+d.indexCount;++k) {
            const auto index=mesh.indices[k];
            if(index>=mesh.vertices.size()) {why="a shape names a vertex the mesh does not have";return false;}
            for(int c=0;c<3;++c) {lo[c]=std::min(lo[c],mesh.vertices[index].position[c]);hi[c]=std::max(hi[c],mesh.vertices[index].position[c]);}
        }
    }
    if(!(hi[0]>=lo[0])) {why="no triangles";return false;}
    for(int c=0;c<3;++c) {out.low[c]=lo[c];out.size[c]=std::max(hi[c]-lo[c],1e-3f);}
    auto vertex=[&](const CardVertex& v,std::uint16_t element) {
        CrownVertex o;
        for(int c=0;c<3;++c)o.position[c]=static_cast<std::uint16_t>(std::lround(std::clamp((v.position[c]-out.low[c])/out.size[c],0.0f,1.0f)*65535.0f));
        o.position[3]=element;
        o.uv[0]=ToHalf(v.uv[0]);o.uv[1]=ToHalf(v.uv[1]);
        for(int c=0;c<3;++c)o.normal[c]=ToSnorm(v.normal[c]);
        for(int c=0;c<4;++c)o.color[c]=ToUnorm(v.color[c]);
        return o;
    };
    for(std::size_t di=0;di<mesh.draws.size();++di) {
        const auto& d=mesh.draws[di];
        if(!d.indexCount)continue;
        std::uint32_t first=std::numeric_limits<std::uint32_t>::max(),last=0;
        for(std::uint32_t k=d.firstIndex;k<d.firstIndex+d.indexCount;++k) {first=std::min(first,mesh.indices[k]);last=std::max(last,mesh.indices[k]);}
        if(last-first>=65536) {why="a shape spans more than 65536 vertices";return false;}
        const std::uint32_t count=last-first+1,triangles=d.indexCount/3;
        CrownDraw cd;
        cd.firstVertex=static_cast<std::uint32_t>(out.vertices.size());cd.vertexCount=count;cd.firstIndex=static_cast<std::uint32_t>(out.indices.size());cd.indexCount=d.indexCount;
        const auto name=std::find(out.textures.begin(),out.textures.end(),textures[di]);
        cd.texture=static_cast<std::uint32_t>(name-out.textures.begin());if(name==out.textures.end())out.textures.push_back(textures[di]);
        cd.flags=(d.twoSided?kCrownTwoSided:0u)|(d.tint?kCrownTint:0u)|(d.vertexAlpha?kCrownVertexAlpha:0u);
        cd.alpha=d.alpha;cd.materialAlpha=d.materialAlpha;
        auto local=[&](std::uint32_t k){return mesh.indices[d.firstIndex+k]-first;};
        std::vector<std::uint16_t> rankOf(count,0);
        std::vector<std::int32_t> elementOf;std::vector<std::uint32_t> sizes;
        if(d.alpha>0&&triangles>=8) {
            Joins joins(count);
            std::vector<std::uint8_t> used(count,0);
            for(std::uint32_t t=0;t<triangles;++t) {
                const auto a=local(t*3),b=local(t*3+1),c=local(t*3+2);
                joins.Join(a,b);joins.Join(a,c);used[a]=used[b]=used[c]=1;
            }
            std::unordered_map<Place,std::uint32_t,PlaceHash> places;places.reserve(count);
            for(std::uint32_t v=0;v<count;++v) {
                if(!used[v])continue;
                Place p;std::memcpy(p.bits,mesh.vertices[first+v].position,12);
                const auto [it,added]=places.try_emplace(p,v);
                if(!added)joins.Join(v,it->second);
            }
            std::vector<std::int32_t> idOfRoot(count,-1);elementOf.assign(triangles,0);
            for(std::uint32_t t=0;t<triangles;++t) {
                const auto root=joins.Find(local(t*3));
                if(idOfRoot[root]<0) {idOfRoot[root]=static_cast<std::int32_t>(sizes.size());sizes.push_back(0);}
                elementOf[t]=idOfRoot[root];++sizes[static_cast<std::size_t>(idOfRoot[root])];
            }
        }
        const std::size_t elements=sizes.size();
        const std::uint32_t largest=sizes.empty()?triangles:*std::max_element(sizes.begin(),sizes.end());
        if(elements>=8&&largest*2<=triangles) {
            std::vector<std::uint32_t> order(elements),rank(elements);std::iota(order.begin(),order.end(),0u);
            std::mt19937 random(seed^(static_cast<std::uint32_t>(di)*0x9E3779B9u));std::shuffle(order.begin(),order.end(),random);
            for(std::uint32_t k=0;k<elements;++k)rank[order[k]]=k;
            std::vector<std::uint32_t> start(elements+1,0);
            for(std::uint32_t t=0;t<triangles;++t)++start[rank[static_cast<std::size_t>(elementOf[t])]+1];
            for(std::size_t k=0;k<elements;++k)start[k+1]+=start[k];
            std::vector<std::uint32_t> sorted(triangles),fill(start.begin(),start.end()-1);
            for(std::uint32_t t=0;t<triangles;++t)sorted[fill[rank[static_cast<std::size_t>(elementOf[t])]]++]=t;
            cd.firstElement=static_cast<std::uint32_t>(out.elements.size());cd.elementCount=static_cast<std::uint32_t>(elements);
            std::vector<float> extents;extents.reserve(elements);
            for(std::size_t k=0;k<elements;++k) {
                float elo[3]{std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()},ehi[3]{-elo[0],-elo[1],-elo[2]};
                for(std::uint32_t s=start[k];s<start[k+1];++s)
                    for(int corner=0;corner<3;++corner) {
                        const auto v=local(sorted[s]*3+corner);
                        out.indices.push_back(static_cast<std::uint16_t>(v));rankOf[v]=static_cast<std::uint16_t>(k);
                        for(int c=0;c<3;++c) {elo[c]=std::min(elo[c],mesh.vertices[first+v].position[c]);ehi[c]=std::max(ehi[c],mesh.vertices[first+v].position[c]);}
                    }
                CrownElement e;for(int c=0;c<3;++c)e.centre[c]=(elo[c]+ehi[c])*0.5f;
                e.end=static_cast<std::uint32_t>(out.indices.size()-cd.firstIndex);
                out.elements.push_back(e);
                extents.push_back(std::max({ehi[0]-elo[0],ehi[1]-elo[1],ehi[2]-elo[2]}));
            }
            std::nth_element(extents.begin(),extents.begin()+static_cast<std::ptrdiff_t>(extents.size()/2),extents.end());
            cd.leaf=extents[extents.size()/2];
        } else
            for(std::uint32_t k=0;k<d.indexCount;++k)out.indices.push_back(static_cast<std::uint16_t>(local(k)));
        for(std::uint32_t v=0;v<count;++v)out.vertices.push_back(vertex(mesh.vertices[first+v],rankOf[v]));
        out.draws.push_back(cd);
    }
    if(out.draws.empty()) {why="no triangles";return false;}
    return true;
}
namespace {
float FromHalf(std::uint16_t h) {
    const std::uint32_t sign=(h&0x8000u)<<16,exponent=(h>>10)&0x1Fu,mantissa=h&0x3FFu;
    if(!exponent) {const float v=std::ldexp(static_cast<float>(mantissa),-24);return sign?-v:v;}
    const std::uint32_t bits=exponent==31?(sign|0x7F800000u|(mantissa<<13)):(sign|((exponent+112)<<23)|(mantissa<<13));
    float f;std::memcpy(&f,&bits,4);return f;
}
using TriangleKey=std::array<std::uint16_t,15>;
TriangleKey KeyOf(const CrownVertex& a,const CrownVertex& b,const CrownVertex& c) {
    std::array<std::array<std::uint16_t,5>,3> corners{{{a.position[0],a.position[1],a.position[2],a.uv[0],a.uv[1]},
        {b.position[0],b.position[1],b.position[2],b.uv[0],b.uv[1]},{c.position[0],c.position[1],c.position[2],c.uv[0],c.uv[1]}}};
    const std::size_t least=corners[1]<corners[0]?(corners[2]<corners[1]?2:1):(corners[2]<corners[0]?2:0);
    TriangleKey key{};
    for(std::size_t k=0;k<3;++k)std::copy(corners[(least+k)%3].begin(),corners[(least+k)%3].end(),key.begin()+k*5);
    return key;
}
struct Quadric {
    double a2{},ab{},ac{},ad{},b2{},bc{},bd{},c2{},cd{},d2{},weight{};
    void AddPlane(double a,double b,double c,double d,double w) {
        a2+=w*a*a;ab+=w*a*b;ac+=w*a*c;ad+=w*a*d;b2+=w*b*b;bc+=w*b*c;bd+=w*b*d;c2+=w*c*c;cd+=w*c*d;d2+=w*d*d;weight+=w;
    }
    void Add(const Quadric& o) {a2+=o.a2;ab+=o.ab;ac+=o.ac;ad+=o.ad;b2+=o.b2;bc+=o.bc;bd+=o.bd;c2+=o.c2;cd+=o.cd;d2+=o.d2;weight+=o.weight;}
    double At(const std::array<double,3>& p) const {
        const double x=p[0],y=p[1],z=p[2];
        return x*x*a2+2*x*y*ab+2*x*z*ac+2*x*ad+y*y*b2+2*y*z*bc+2*y*bd+z*z*c2+2*z*cd+d2;
    }
};
std::array<double,3> Minus(const std::array<double,3>& a,const std::array<double,3>& b) {return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
std::array<double,3> Cross(const std::array<double,3>& a,const std::array<double,3>& b) {return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double Dot(const std::array<double,3>& a,const std::array<double,3>& b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
}
unsigned DropRepeatedShapes(CrownModel& model,std::uint64_t& triangles) {
    triangles=0;
    const std::size_t n=model.draws.size();
    if(n<2)return 0;
    std::vector<std::vector<TriangleKey>> keys(n);std::vector<std::uint64_t> hashes(n,0);
    for(std::size_t i=0;i<n;++i) {
        const auto& d=model.draws[i];
        if(!d.indexCount||std::size_t(d.firstVertex)+d.vertexCount>model.vertices.size()||std::size_t(d.firstIndex)+d.indexCount>model.indices.size())continue;
        auto& k=keys[i];k.reserve(d.indexCount/3);
        bool inside=true;
        for(std::uint32_t t=0;t+2<d.indexCount&&inside;t+=3) {
            const std::uint32_t a=model.indices[d.firstIndex+t],b=model.indices[d.firstIndex+t+1],c=model.indices[d.firstIndex+t+2];
            inside=a<d.vertexCount&&b<d.vertexCount&&c<d.vertexCount;
            if(inside)k.push_back(KeyOf(model.vertices[d.firstVertex+a],model.vertices[d.firstVertex+b],model.vertices[d.firstVertex+c]));
        }
        if(!inside) {k.clear();continue;}
        std::sort(k.begin(),k.end());
        std::uint64_t h=1469598103934665603ull;
        for(const auto& key:k)for(const auto v:key) {h^=v;h*=1099511628211ull;}
        hashes[i]=h;
    }
    std::vector<std::uint8_t> drop(n,0);unsigned dropped=0;
    for(std::size_t i=0;i<n;++i) {
        if(keys[i].empty())continue;
        const auto& a=model.draws[i];
        for(std::size_t j=i+1;j<n&&!drop[i];++j) {
            const auto& b=model.draws[j];
            if(drop[j]||hashes[j]!=hashes[i]||keys[j].size()!=keys[i].size()||a.texture!=b.texture||a.flags!=b.flags||a.alpha!=b.alpha||a.materialAlpha!=b.materialAlpha)continue;
            if(keys[j]==keys[i]) {drop[i]=1;++dropped;triangles+=a.indexCount/3;}
        }
    }
    if(!dropped)return 0;
    std::vector<CrownDraw> draws;std::vector<CrownVertex> vertices;std::vector<std::uint16_t> indices;std::vector<CrownElement> elements;
    for(std::size_t i=0;i<n;++i) {
        if(drop[i])continue;
        CrownDraw d=model.draws[i];
        const auto vertexFrom=model.vertices.begin()+d.firstVertex;const auto indexFrom=model.indices.begin()+d.firstIndex;const auto elementFrom=model.elements.begin()+d.firstElement;
        d.firstVertex=static_cast<std::uint32_t>(vertices.size());vertices.insert(vertices.end(),vertexFrom,vertexFrom+d.vertexCount);
        d.firstIndex=static_cast<std::uint32_t>(indices.size());indices.insert(indices.end(),indexFrom,indexFrom+d.indexCount);
        d.firstElement=static_cast<std::uint32_t>(elements.size());elements.insert(elements.end(),elementFrom,elementFrom+d.elementCount);
        draws.push_back(d);
    }
    model.draws=std::move(draws);model.vertices=std::move(vertices);model.indices=std::move(indices);model.elements=std::move(elements);
    return dropped;
}
std::vector<ShapeLevel> SimplifyShape(std::span<const float> positions,std::span<const float> uvs,std::span<const std::uint16_t> indices,unsigned levels) {
    std::vector<ShapeLevel> out;
    const std::size_t vertexCount=positions.size()/3,triangleCount=indices.size()/3;
    if(!levels||triangleCount<kSimplifyLeast||vertexCount>65536||uvs.size()<vertexCount*2)return out;
    for(const auto i:indices)if(i>=vertexCount)return out;
    std::vector<std::uint32_t> placeOf(vertexCount);std::vector<std::array<double,3>> at;
    {
        std::unordered_map<Place,std::uint32_t,PlaceHash> map;map.reserve(vertexCount);
        for(std::size_t v=0;v<vertexCount;++v) {
            Place p;std::memcpy(p.bits,&positions[v*3],12);
            const auto [it,added]=map.try_emplace(p,static_cast<std::uint32_t>(at.size()));
            if(added)at.push_back({positions[v*3],positions[v*3+1],positions[v*3+2]});
            placeOf[v]=it->second;
        }
    }
    const std::size_t places=at.size();
    std::vector<std::uint32_t> wedgeStart(places+1,0),wedges(vertexCount);
    for(std::size_t v=0;v<vertexCount;++v)++wedgeStart[placeOf[v]+1];
    for(std::size_t p=0;p<places;++p)wedgeStart[p+1]+=wedgeStart[p];
    {
        std::vector<std::uint32_t> fill(wedgeStart.begin(),wedgeStart.end()-1);
        for(std::size_t v=0;v<vertexCount;++v)wedges[fill[placeOf[v]]++]=static_cast<std::uint32_t>(v);
    }
    std::vector<std::array<std::uint32_t,3>> corner(triangleCount);std::vector<std::uint8_t> alive(triangleCount,0);
    std::vector<Quadric> quadric(places);std::vector<std::vector<std::uint32_t>> around(places);
    std::vector<std::array<double,3>> faceNormal(triangleCount);
    std::size_t live=0;
    for(std::size_t t=0;t<triangleCount;++t) {
        for(int c=0;c<3;++c)corner[t][c]=placeOf[indices[t*3+c]];
        const auto& [a,b,c]=corner[t];
        if(a==b||b==c||a==c)continue;
        const auto n=Cross(Minus(at[b],at[a]),Minus(at[c],at[a]));
        const double length=std::sqrt(Dot(n,n));
        if(!(length>0))continue;
        const std::array<double,3> unit{n[0]/length,n[1]/length,n[2]/length};
        faceNormal[t]=unit;
        const double d=-Dot(unit,at[a]),area=0.5*length;
        for(const auto p:corner[t]) {quadric[p].AddPlane(unit[0],unit[1],unit[2],d,area);around[p].push_back(static_cast<std::uint32_t>(t));}
        alive[t]=1;++live;
    }
    if(live<kSimplifyLeast)return out;
    auto edgeKey=[](std::uint32_t a,std::uint32_t b){return a<b?(std::uint64_t(a)<<32|b):(std::uint64_t(b)<<32|a);};
    struct EdgeUse {std::uint32_t count{},triangle{},low{},high{};bool seam{};};
    std::unordered_map<std::uint64_t,EdgeUse> edges;edges.reserve(live*2);
    auto sameUv=[&](std::uint32_t a,std::uint32_t b){return uvs[a*2]==uvs[b*2]&&uvs[a*2+1]==uvs[b*2+1];};
    for(std::size_t t=0;t<triangleCount;++t) {
        if(!alive[t])continue;
        for(int c=0;c<3;++c) {
            const std::uint32_t pa=corner[t][c],pb=corner[t][(c+1)%3],va=indices[t*3+c],vb=indices[t*3+(c+1)%3];
            const std::uint32_t low=pa<pb?va:vb,high=pa<pb?vb:va;
            auto& e=edges[edgeKey(pa,pb)];
            if(!e.count++) {e.triangle=static_cast<std::uint32_t>(t);e.low=low;e.high=high;}
            else if(!e.seam)e.seam=!sameUv(e.low,low)||!sameUv(e.high,high);
        }
    }
    for(const auto& [key,e]:edges) {
        if(e.count!=1&&!e.seam)continue;
        const auto a=static_cast<std::uint32_t>(key>>32),b=static_cast<std::uint32_t>(key&0xFFFFFFFFu);
        const auto edge=Minus(at[b],at[a]);
        auto across=Cross(edge,faceNormal[e.triangle]);
        const double length=std::sqrt(Dot(across,across)),weight=Dot(edge,edge);
        if(!(length>0))continue;
        for(auto& v:across)v/=length;
        const double d=-Dot(across,at[a]);
        quadric[a].AddPlane(across[0],across[1],across[2],d,weight);quadric[b].AddPlane(across[0],across[1],across[2],d,weight);
    }
    struct Entry {double cost;std::uint32_t from,to,fromStamp,toStamp;bool operator>(const Entry& o) const {return cost>o.cost;}};
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> heap;
    std::vector<std::uint32_t> stamp(places,0);std::vector<std::uint8_t> placeAlive(places,1);
    auto push=[&](std::uint32_t a,std::uint32_t b) {
        Quadric q=quadric[a];q.Add(quadric[b]);
        const double toB=q.At(at[b]),toA=q.At(at[a]);
        if(toB<=toA)heap.push({std::max(toB,0.0),a,b,stamp[a],stamp[b]});
        else heap.push({std::max(toA,0.0),b,a,stamp[b],stamp[a]});
    };
    for(const auto& [key,e]:edges)push(static_cast<std::uint32_t>(key>>32),static_cast<std::uint32_t>(key&0xFFFFFFFFu));
    edges.clear();
    std::size_t lastCount=triangleCount;double error=0;
    auto level=[&]() {
        ShapeLevel l;l.error=static_cast<float>(error);
        Joins joins(places);
        for(std::size_t t=0;t<triangleCount;++t)if(alive[t]) {joins.Join(corner[t][0],corner[t][1]);joins.Join(corner[t][0],corner[t][2]);}
        std::vector<std::array<double,6>> bounds(places,std::array<double,6>{1e300,1e300,1e300,-1e300,-1e300,-1e300});
        for(std::size_t t=0;t<triangleCount;++t) {
            if(!alive[t])continue;
            auto& b=bounds[joins.Find(corner[t][0])];
            for(const auto p:corner[t])for(int c=0;c<3;++c) {b[c]=std::min(b[c],at[p][c]);b[c+3]=std::max(b[c+3],at[p][c]);}
        }
        for(std::size_t t=0;t<triangleCount;++t) {
            if(!alive[t])continue;
            const auto& b=bounds[joins.Find(corner[t][0])];
            if(std::max({b[3]-b[0],b[4]-b[1],b[5]-b[2]})*0.5<error)continue;
            for(int c=0;c<3;++c) {
                const std::uint32_t own=indices[t*3+c],place=corner[t][c];
                std::uint32_t pick=own;
                if(placeOf[own]!=place) {
                    double nearest=std::numeric_limits<double>::max();
                    for(std::uint32_t w=wedgeStart[place];w<wedgeStart[place+1];++w) {
                        const std::uint32_t v=wedges[w];
                        const double du=uvs[v*2]-uvs[own*2],dv=uvs[v*2+1]-uvs[own*2+1],d2=du*du+dv*dv;
                        if(d2<nearest) {nearest=d2;pick=v;}
                    }
                }
                l.indices.push_back(static_cast<std::uint16_t>(pick));
            }
        }
        const std::size_t count=l.indices.size()/3;
        if(count*100>=lastCount*85)return false;
        lastCount=count;out.push_back(std::move(l));
        return true;
    };
    std::size_t target=live>>1;
    std::vector<std::uint32_t> nearby;
    while(out.size()<levels&&live>8&&!heap.empty()) {
        const Entry e=heap.top();heap.pop();
        if(!placeAlive[e.from]||!placeAlive[e.to]||stamp[e.from]!=e.fromStamp||stamp[e.to]!=e.toStamp)continue;
        bool joined=false,flips=false;
        for(const auto t:around[e.from]) {
            if(!alive[t])continue;
            const auto& c=corner[t];
            if(c[0]!=e.from&&c[1]!=e.from&&c[2]!=e.from)continue;
            if(c[0]==e.to||c[1]==e.to||c[2]==e.to) {joined=true;continue;}
            std::array<std::array<double,3>,3> p{at[c[0]],at[c[1]],at[c[2]]};
            const auto before=Cross(Minus(p[1],p[0]),Minus(p[2],p[0]));
            for(int k=0;k<3;++k)if(c[k]==e.from)p[k]=at[e.to];
            const auto after=Cross(Minus(p[1],p[0]),Minus(p[2],p[0]));
            if(Dot(before,after)<=0.25*std::sqrt(Dot(before,before)*Dot(after,after))) {flips=true;break;}
        }
        if(!joined||flips)continue;
        for(const auto t:around[e.from]) {
            if(!alive[t])continue;
            auto& c=corner[t];
            if(c[0]!=e.from&&c[1]!=e.from&&c[2]!=e.from)continue;
            if(c[0]==e.to||c[1]==e.to||c[2]==e.to) {alive[t]=0;--live;continue;}
            for(auto& k:c)if(k==e.from)k=e.to;
            around[e.to].push_back(t);
        }
        around[e.from]=std::vector<std::uint32_t>{};
        quadric[e.to].Add(quadric[e.from]);placeAlive[e.from]=0;++stamp[e.from];++stamp[e.to];
        error=std::max(error,std::sqrt(e.cost/std::max(quadric[e.to].weight,1e-12)));
        auto& list=around[e.to];nearby.clear();
        std::size_t kept=0;
        for(const auto t:list) {
            const auto& c=corner[t];
            if(!alive[t]||(c[0]!=e.to&&c[1]!=e.to&&c[2]!=e.to))continue;
            list[kept++]=t;
            for(const auto p:c)if(p!=e.to)nearby.push_back(p);
        }
        list.resize(kept);
        std::sort(list.begin(),list.end());list.erase(std::unique(list.begin(),list.end()),list.end());
        std::sort(nearby.begin(),nearby.end());nearby.erase(std::unique(nearby.begin(),nearby.end()),nearby.end());
        for(const auto p:nearby)push(e.to,p);
        if(live<=target) {level();target=live>>1;}
    }
    if(out.size()<levels)level();
    return out;
}
std::vector<std::uint8_t> WriteCrown(const CrownModel& model) {
    std::vector<std::uint8_t> out;out.reserve(64+model.Bytes());
    Put(out,kCrownMagic);Put(out,kCrownFormat);
    for(float v:model.low)Put(out,v);
    for(float v:model.size)Put(out,v);
    Put(out,static_cast<std::uint32_t>(model.textures.size()));Put(out,static_cast<std::uint32_t>(model.draws.size()));
    Put(out,static_cast<std::uint32_t>(model.vertices.size()));Put(out,static_cast<std::uint32_t>(model.indices.size()));Put(out,static_cast<std::uint32_t>(model.elements.size()));
    for(const auto& name:model.textures) {
        const auto length=static_cast<std::uint16_t>(std::min<std::size_t>(name.size(),65535));Put(out,length);out.insert(out.end(),name.begin(),name.begin()+length);
    }
    PutAll(out,model.draws);PutAll(out,model.vertices);PutAll(out,model.indices);PutAll(out,model.elements);
    return out;
}
bool ReadCrown(std::span<const std::uint8_t> bytes,CrownModel& out,std::string& why) {
    out=CrownModel{};
    Reader r{bytes};std::uint32_t counts[5]{};
    if(!ReadHead(r,out,counts)) {why="not a crown file of format "+std::to_string(kCrownFormat);return false;}
    if(!r.GetAll(out.draws,counts[1])||!r.GetAll(out.vertices,counts[2])||!r.GetAll(out.indices,counts[3])||!r.GetAll(out.elements,counts[4])) {why="the file ends early";return false;}
    if(r.at!=bytes.size()) {why="the file runs on past its crown";return false;}
    for(const auto& d:out.draws) {
        const bool inside=std::size_t(d.firstVertex)+d.vertexCount<=out.vertices.size()&&d.vertexCount<=65536&&std::size_t(d.firstIndex)+d.indexCount<=out.indices.size()&&
            std::size_t(d.firstElement)+d.elementCount<=out.elements.size()&&d.texture<out.textures.size()&&d.indexCount%3==0;
        if(!inside) {why="a shape lies past the file's arrays";return false;}
        for(std::uint32_t k=d.firstIndex;k<d.firstIndex+d.indexCount;++k)if(out.indices[k]>=d.vertexCount) {why="a shape names a vertex it does not have";return false;}
        std::uint32_t before=0;
        for(std::uint32_t e=d.firstElement;e<d.firstElement+d.elementCount;++e) {
            if(out.elements[e].end<=before||out.elements[e].end>d.indexCount) {why="a shape's elements are out of order";return false;}
            before=out.elements[e].end;
        }
        if(d.elementCount&&before!=d.indexCount) {why="a shape's elements do not cover it";return false;}
    }
    return true;
}
bool ReadCrownNames(std::span<const std::uint8_t> head,std::vector<std::string>& names) {
    Reader r{head};CrownModel model;std::uint32_t counts[5]{};
    if(!ReadHead(r,model,counts))return false;
    names=std::move(model.textures);
    return true;
}
std::string CrownTextureName(std::string_view path) {
    std::uint64_t hash=14695981039346656037ull;
    for(unsigned char c:path)hash=(hash^c)*1099511628211ull;
    char text[17];
    for(int i=15;i>=0;--i) {text[i]="0123456789abcdef"[hash&15];hash>>=4;}
    text[16]=0;
    return text;
}
std::size_t CrownLevelBytes(std::uint32_t format,unsigned width,unsigned height) {
    if(const unsigned block=BlockBytes(format))return std::size_t((width+3)/4)*((height+3)/4)*block;
    return WholeTexels(format)?std::size_t(width)*height*4:0;
}
std::size_t CrownTextureBytes(const CrownTexture& texture) {
    std::size_t bytes=0;
    for(unsigned w=texture.width,h=texture.height,m=0;m<texture.mips;++m,w=std::max(w/2,1u),h=std::max(h/2,1u))bytes+=CrownLevelBytes(texture.format,w,h);
    return bytes;
}
std::vector<std::uint8_t> MakeCrownDds(const CrownTexture& texture) {
    std::uint32_t header[37]{};
    header[0]=0x20534444;header[1]=124;header[2]=0x1|0x2|0x4|0x1000|0x20000|0x80000;header[3]=texture.height;header[4]=texture.width;
    header[5]=static_cast<std::uint32_t>(CrownLevelBytes(texture.format,texture.width,texture.height));header[7]=texture.mips;
    header[19]=32;header[20]=0x4;header[21]=0x30315844;
    header[27]=0x1000|0x400000|0x8;
    header[32]=texture.format;header[33]=3;header[35]=1;
    std::vector<std::uint8_t> out(sizeof(header));std::memcpy(out.data(),header,sizeof(header));
    out.insert(out.end(),texture.levels.begin(),texture.levels.end());
    return out;
}
bool ReadCrownDds(std::span<const std::uint8_t> bytes,CrownTexture& out,std::string& why) {
    out=CrownTexture{};
    std::uint32_t header[37]{};
    if(bytes.size()<sizeof(header)) {why="too short for a DDS file";return false;}
    std::memcpy(header,bytes.data(),sizeof(header));
    if(header[0]!=0x20534444||header[1]!=124||header[21]!=0x30315844||header[33]!=3||header[35]!=1) {why="not a 2D DDS file with the DX10 header";return false;}
    out.format=header[32];out.width=header[4];out.height=header[3];out.mips=std::max(header[7],1u);
    if(!CrownLevelBytes(out.format,1,1)||!out.width||!out.height||out.width>16384||out.height>16384||out.mips>15) {why="a format or size the crowns do not take";return false;}
    if(bytes.size()-sizeof(header)!=CrownTextureBytes(out)) {why="its levels are not the file's size";return false;}
    out.levels.assign(bytes.begin()+sizeof(header),bytes.end());
    return true;
}
namespace {
struct CrownDrawData {float low[4]{},size[4]{},look[4]{},more[4]{},shape[4]{},card[4]{};};
static_assert(sizeof(CrownDrawData)==96);
float PrunedShare(float leaf,float nearest,float projection,float width,const CrownRange& range) {
    if(range.leafPixels<=0)return 1;
    const float pixels=leaf*std::abs(projection)*width*0.5f/std::max(nearest,1.0f);
    return std::clamp(pixels*pixels/(range.leafPixels*range.leafPixels),std::clamp(range.leastShare,1e-3f,1.0f),1.0f);
}
std::uint32_t KeptIndices(const CrownModel& model,const CrownDraw& d,float nearest,float projection,float width,const CrownRange& range) {
    const float share=PrunedShare(d.leaf,nearest,projection,width,range);
    const auto keep=static_cast<std::uint32_t>(std::min<double>(d.elementCount,std::ceil(1.15*share*d.elementCount)+1));
    return keep<d.elementCount?model.elements[d.firstElement+keep-1].end:d.indexCount;
}
unsigned CellLevel(const CardHide& hidden,int x,int y) {
    const int i=x-hidden.x0,j=y-hidden.y0;
    if(i<0||j<0||i>=static_cast<int>(hidden.across)||j>=static_cast<int>(hidden.across))return 0;
    const unsigned at=static_cast<unsigned>(j)*hidden.across+static_cast<unsigned>(i);
    return (hidden.levels[at>>3]>>((at&7)*4))&15u;
}
}
void TreeCrownRenderer::Reset() {
    vs_.Reset();ps_.Reset();layout_.Reset();frame_.Reset();draw_.Reset();prune_.Reset();vertices_.Reset();indices_.Reset();elements_.Reset();drawData_.Reset();drawIds_.Reset();instances_.Reset();
    elementsView_.Reset();drawDataView_.Reset();clampSampler_.Reset();shadowSampler_.Reset();wrapSampler_.Reset();raster_.Reset();
    depth_[0].Reset();depth_[1].Reset();depthRead_[0].Reset();depthRead_[1].Reset();blend_.Reset();
    for(auto& t:timers_)t={};
    nextTimer_=0;device_=nullptr;instanceCapacity_=0;
    data_.reset();views_.clear();vertexDone_=indexDone_=elementDone_=0;textureDone_=0;
    started_=ready_=false;uploadFrames_=0;uploadWorstMs_=0;
    batches_.clear();selected_.clear();selectedValid_=false;
    visible_.clear();runs_.clear();bands_.clear();seen_.clear();order_.clear();gatheredSelection_=~0u;
}
bool TreeCrownRenderer::Create(ID3D11Device* device,std::string& error) {
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree crown draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(device==device_&&vs_)return true;
    const auto* programs=PreparePrograms(error);if(!programs)return false;
    if(failed(device->CreateVertexShader(programs->crownVertex->GetBufferPointer(),programs->crownVertex->GetBufferSize(),nullptr,&vs_),"vertex shader")||
       failed(device->CreatePixelShader(programs->crownPixel->GetBufferPointer(),programs->crownPixel->GetBufferSize(),nullptr,&ps_),"pixel shader"))return false;
    const D3D11_INPUT_ELEMENT_DESC elements[]{
        {"POSITION",0,DXGI_FORMAT_R16G16B16A16_UNORM,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R16G16_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R8G8B8A8_SNORM,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",4,DXGI_FORMAT_R32G32B32A32_FLOAT,1,0,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",5,DXGI_FORMAT_R32G32B32A32_FLOAT,1,16,D3D11_INPUT_PER_INSTANCE_DATA,1},
        {"TEXCOORD",6,DXGI_FORMAT_R32_UINT,2,0,D3D11_INPUT_PER_INSTANCE_DATA,0}};
    if(failed(device->CreateInputLayout(elements,static_cast<UINT>(std::size(elements)),programs->crownVertex->GetBufferPointer(),programs->crownVertex->GetBufferSize(),&layout_),"input layout"))return false;
    D3D11_BUFFER_DESC buffer{};buffer.ByteWidth=sizeof(Constants);buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    if(failed(device->CreateBuffer(&buffer,nullptr,&frame_),"frame constants"))return false;
    buffer.ByteWidth=kCardDrawFloats*sizeof(float);
    if(failed(device->CreateBuffer(&buffer,nullptr,&draw_),"draw constants"))return false;
    buffer.ByteWidth=16;
    if(failed(device->CreateBuffer(&buffer,nullptr,&prune_),"prune constants"))return false;
    D3D11_SAMPLER_DESC sampler{};sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
    if(failed(device->CreateSamplerState(&sampler,&clampSampler_),"sampler"))return false;
    sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    if(failed(device->CreateSamplerState(&sampler,&wrapSampler_),"wrapping sampler"))return false;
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
std::unique_ptr<CrownUpload> PrepareCrowns(std::vector<CrownModel> models,std::unordered_map<std::string,CrownTexture> textures,std::span<const CardShape> shapes) {
    const auto began=std::chrono::steady_clock::now();
    auto out=std::make_unique<CrownUpload>();
    std::unordered_map<std::string,unsigned> textureIndex;
    for(auto& [name,data]:textures) {
        if(!CrownLevelBytes(data.format,1,1)||CrownTextureBytes(data)!=data.levels.size())continue;
        textureIndex.emplace(name,static_cast<unsigned>(out->textures.size()));out->textureBytes+=data.levels.size();
        out->textures.push_back({name,std::move(data)});
    }
    out->models.resize(models.size());
    for(std::size_t i=0;i<models.size();++i) {
        auto& m=out->models[i];m.data=std::move(models[i]);
        bool whole=!m.data.Empty()&&i<shapes.size();
        for(const auto& name:m.data.textures) {
            const auto it=textureIndex.find(name);
            m.textures.push_back(it==textureIndex.end()?~0u:it->second);whole=whole&&it!=textureIndex.end();
        }
        if(!whole) {m.data=CrownModel{};m.textures.clear();continue;}
        m.crowned=true;++out->crowned;
        std::uint64_t repeated=0;out->repeatedShapes+=DropRepeatedShapes(m.data,repeated);out->repeatedTriangles+=repeated;
        for(const auto& d:m.data.draws)out->triangles+=d.indexCount/3;
    }
    {
        std::vector<std::vector<std::vector<ShapeLevel>>> made(out->models.size());
        std::atomic<std::size_t> next{0};
        auto work=[&]() {
            std::vector<float> positions,uvs;
            for(std::size_t i=next++;i<out->models.size();i=next++) {
                const auto& m=out->models[i];
                if(!m.crowned)continue;
                const auto& data=m.data;
                made[i].resize(data.draws.size());
                for(std::size_t k=0;k<data.draws.size();++k) {
                    const auto& d=data.draws[k];
                    if(d.alpha>0||d.elementCount||d.indexCount/3<kSimplifyLeast)continue;
                    positions.resize(std::size_t(d.vertexCount)*3);uvs.resize(std::size_t(d.vertexCount)*2);
                    for(std::uint32_t v=0;v<d.vertexCount;++v) {
                        const auto& x=data.vertices[d.firstVertex+v];
                        for(int c=0;c<3;++c)positions[v*3+c]=data.low[c]+static_cast<float>(x.position[c])*(1.0f/65535.0f)*data.size[c];
                        uvs[v*2]=FromHalf(x.uv[0]);uvs[v*2+1]=FromHalf(x.uv[1]);
                    }
                    made[i][k]=SimplifyShape(positions,uvs,std::span<const std::uint16_t>(data.indices).subspan(d.firstIndex,d.indexCount),5);
                }
            }
        };
        const unsigned workers=std::clamp(std::thread::hardware_concurrency(),2u,9u)-1;
        std::vector<std::thread> threads;
        for(unsigned w=1;w<workers;++w)threads.emplace_back(work);
        work();
        for(auto& t:threads)t.join();
        for(std::size_t i=0;i<out->models.size();++i) {
            auto& m=out->models[i];
            if(!m.crowned)continue;
            m.levels.resize(m.data.draws.size());
            for(std::size_t k=0;k<made[i].size();++k) {
                if(!made[i][k].empty())++out->simplifiedShapes;
                for(auto& l:made[i][k]) {
                    m.levels[k].push_back({static_cast<std::uint32_t>(m.data.indices.size()),static_cast<std::uint32_t>(l.indices.size()),l.error});
                    m.data.indices.insert(m.data.indices.end(),l.indices.begin(),l.indices.end());++out->levels;
                }
            }
        }
    }
    std::vector<CrownDrawData> drawData;
    for(std::size_t i=0;i<out->models.size();++i) {
        auto& m=out->models[i];
        if(!m.crowned)continue;
        m.vertexBase=static_cast<unsigned>(out->vertices.size()/sizeof(CrownVertex));m.indexBase=static_cast<unsigned>(out->indices.size()/2);
        m.elementBase=static_cast<unsigned>(out->elements.size()/16);m.drawBase=static_cast<unsigned>(drawData.size());
        auto append=[](std::vector<std::uint8_t>& to,const auto& values){const auto* b=reinterpret_cast<const std::uint8_t*>(values.data());to.insert(to.end(),b,b+values.size()*sizeof(values[0]));};
        append(out->vertices,m.data.vertices);append(out->indices,m.data.indices);
        for(const auto& e:m.data.elements) {const float centre[4]{e.centre[0],e.centre[1],e.centre[2],0};out->elements.insert(out->elements.end(),reinterpret_cast<const std::uint8_t*>(centre),reinterpret_cast<const std::uint8_t*>(centre)+16);}
        const auto& s=shapes[i];
        for(const auto& d:m.data.draws) {
            CrownDrawData c;
            for(int k=0;k<3;++k) {c.low[k]=m.data.low[k];c.size[k]=m.data.size[k];}
            c.low[3]=static_cast<float>(m.elementBase+d.firstElement);c.size[3]=static_cast<float>(d.elementCount);
            c.look[0]=d.alpha;c.look[1]=d.materialAlpha;c.look[2]=d.leaf;c.look[3]=d.flags&kCrownTwoSided?1.0f:0.0f;
            c.more[0]=d.flags&kCrownTint?1.0f:0.0f;c.more[1]=d.flags&kCrownVertexAlpha?1.0f:0.0f;
            c.shape[0]=s.reach;c.shape[1]=s.low;c.shape[2]=s.top;c.shape[3]=s.high;
            c.card[0]=s.halfWidth;
            out->drawIds.push_back(static_cast<std::uint32_t>(drawData.size()));drawData.push_back(c);
        }
        m.data.vertices=std::vector<CrownVertex>{};m.data.indices=std::vector<std::uint16_t>{};
    }
    if(out->elements.empty())out->elements.resize(16,0);
    if(out->indices.size()&3)out->indices.resize((out->indices.size()+3)&~std::size_t(3),0);
    out->drawData.resize(drawData.size()*sizeof(CrownDrawData));if(!drawData.empty())std::memcpy(out->drawData.data(),drawData.data(),out->drawData.size());
    out->meshBytes=out->vertices.size()+out->indices.size()+out->elements.size();
    out->milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
    return out;
}
std::shared_ptr<const CrownTrees> PrepareCrownTrees(std::span<const CardInstance> trees) {
    auto out=std::make_shared<CrownTrees>();out->trees.reserve(trees.size());
    for(const auto& c:trees) {
        CrownTree t;std::copy_n(c.place,4,t.place);t.scale=c.scale;t.card=c.card;t.slice=c.slice;t.set=c.set;
        const auto x=static_cast<std::int64_t>(std::floor(t.place[0]/4096.0f)),y=static_cast<std::int64_t>(std::floor(t.place[1]/4096.0f));
        out->cells[(x<<32)^(y&0xFFFFFFFF)].push_back(static_cast<unsigned>(out->trees.size()));
        out->trees.push_back(t);
    }
    return out;
}
bool TreeCrownRenderer::Start(ID3D11Device* device,std::unique_ptr<CrownUpload> upload,std::string& error) {
    if(!device||!upload) {error="NMN tree crown draw: no device or crowns";return false;}
    auto trees=std::move(trees_);
    Reset();
    trees_=std::move(trees);treesChanged_=true;
    if(!Create(device,error))return false;
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree crown draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(!upload->crowned||upload->drawIds.empty()) {error="NMN tree crown draw: no crown whole (each needs its textures)";return false;}
    D3D11_BUFFER_DESC desc{};desc.Usage=D3D11_USAGE_DEFAULT;
    desc.ByteWidth=static_cast<UINT>(upload->vertices.size());desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    if(failed(device->CreateBuffer(&desc,nullptr,&vertices_),"vertex buffer"))return false;
    desc.ByteWidth=static_cast<UINT>(upload->indices.size());desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
    if(failed(device->CreateBuffer(&desc,nullptr,&indices_),"index buffer"))return false;
    desc.ByteWidth=static_cast<UINT>(upload->elements.size());desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;desc.StructureByteStride=16;
    if(failed(device->CreateBuffer(&desc,nullptr,&elements_),"elements")||failed(device->CreateShaderResourceView(elements_.Get(),nullptr,&elementsView_),"elements view"))return false;
    desc.Usage=D3D11_USAGE_IMMUTABLE;desc.ByteWidth=static_cast<UINT>(upload->drawData.size());desc.StructureByteStride=sizeof(CrownDrawData);
    D3D11_SUBRESOURCE_DATA initial{upload->drawData.data(),0,0};
    if(failed(device->CreateBuffer(&desc,&initial,&drawData_),"shapes")||failed(device->CreateShaderResourceView(drawData_.Get(),nullptr,&drawDataView_),"shapes view"))return false;
    D3D11_BUFFER_DESC ids{};ids.Usage=D3D11_USAGE_IMMUTABLE;ids.ByteWidth=static_cast<UINT>(upload->drawIds.size()*4);ids.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    initial.pSysMem=upload->drawIds.data();
    if(failed(device->CreateBuffer(&ids,&initial,&drawIds_),"shape indices"))return false;
    views_.assign(upload->textures.size(),nullptr);
    data_=std::move(upload);started_=true;
    return true;
}
bool TreeCrownRenderer::Upload(ID3D11DeviceContext* context,std::size_t budget,std::string& error) {
    if(!started_||ready_)return true;
    if(!context||!device_) {error="NMN tree crown upload: no context";return false;}
    const auto began=std::chrono::steady_clock::now();
    auto stream=[&](ID3D11Buffer* buffer,const std::vector<std::uint8_t>& bytes,std::size_t& done) {
        while(done<bytes.size()&&budget>0) {
            const std::size_t count=std::min(bytes.size()-done,budget);
            const D3D11_BOX box{static_cast<UINT>(done),0,0,static_cast<UINT>(done+count),1,1};
            context->UpdateSubresource(buffer,0,&box,bytes.data()+done,0,0);
            done+=count;budget-=count;
        }
    };
    auto& u=*data_;
    stream(vertices_.Get(),u.vertices,vertexDone_);stream(indices_.Get(),u.indices,indexDone_);stream(elements_.Get(),u.elements,elementDone_);
    const bool buffers=vertexDone_==u.vertices.size()&&indexDone_==u.indices.size()&&elementDone_==u.elements.size();
    bool first=true;
    while(buffers&&textureDone_<u.textures.size()&&(first||budget>0)) {
        auto& t=u.textures[textureDone_];const auto& d=t.data;
        D3D11_TEXTURE2D_DESC desc{};desc.Width=d.width;desc.Height=d.height;desc.MipLevels=d.mips;desc.ArraySize=1;desc.Format=static_cast<DXGI_FORMAT>(d.format);
        desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        std::vector<D3D11_SUBRESOURCE_DATA> levels(d.mips);std::size_t offset=0;
        for(unsigned w=d.width,h=d.height,m=0;m<d.mips;++m,w=std::max(w/2,1u),h=std::max(h/2,1u)) {
            levels[m]={d.levels.data()+offset,RowPitch(d.format,w),0};offset+=CrownLevelBytes(d.format,w,h);
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        HRESULT hr=device_->CreateTexture2D(&desc,levels.data(),&texture);
        if(SUCCEEDED(hr))hr=device_->CreateShaderResourceView(texture.Get(),nullptr,&views_[textureDone_]);
        if(FAILED(hr)) {error="NMN tree crown upload: texture "+t.name+" ("+std::to_string(d.width)+"x"+std::to_string(d.height)+", format "+std::to_string(d.format)+") failed ("+std::to_string(static_cast<unsigned>(hr))+")";return false;}
        budget-=std::min(budget,d.levels.size());first=false;
        t.data.levels=std::vector<std::uint8_t>{};++textureDone_;
    }
    ++uploadFrames_;uploadWorstMs_=std::max(uploadWorstMs_,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count());
    if(buffers&&textureDone_==u.textures.size()) {
        u.vertices=std::vector<std::uint8_t>{};u.indices=std::vector<std::uint8_t>{};u.elements=std::vector<std::uint8_t>{};u.drawData=std::vector<std::uint8_t>{};
        ready_=true;selectedValid_=false;
    }
    return true;
}
void TreeCrownRenderer::SetTrees(std::shared_ptr<const CrownTrees> trees) {
    trees_=std::move(trees);treesChanged_=true;selectedValid_=false;
}
void TreeCrownRenderer::Select(const float camera[3],const CardHide& hidden,const CrownRange& range) {
    batches_.clear();selected_.clear();
    std::copy_n(camera,3,selectedAt_);selectedHidden_=hidden;selectedRange_=range;selectedValid_=true;treesChanged_=false;
    if(range.end<=0||!trees_||trees_->trees.empty()||!data_)return;
    const auto& models=data_->models;
    struct Pick {unsigned model,tree;};
    std::vector<Pick> picks;
    const int reach=static_cast<int>(std::ceil(range.end/4096.0f))+1;
    const int cx=static_cast<int>(std::floor(camera[0]/4096.0f)),cy=static_cast<int>(std::floor(camera[1]/4096.0f));
    for(int x=cx-reach;x<=cx+reach;++x)for(int y=cy-reach;y<=cy+reach;++y) {
        const auto it=trees_->cells.find((static_cast<std::int64_t>(x)<<32)^(static_cast<std::int64_t>(y)&0xFFFFFFFF));
        if(it==trees_->cells.end()||CellLevel(hidden,x,y)>=15)continue;
        for(const unsigned i:it->second) {
            const auto& t=trees_->trees[i];
            const float card=t.card;
            if(!(card>=0)||card>=static_cast<float>(models.size()))continue;
            const auto model=static_cast<unsigned>(card);
            if(!models[model].crowned||!(t.scale>0))continue;
            const float dx=t.place[0]-camera[0],dy=t.place[1]-camera[1];
            if(dx*dx+dy*dy>=range.end*range.end)continue;
            picks.push_back({model,i});
        }
    }
    std::sort(picks.begin(),picks.end(),[](const Pick& a,const Pick& b){return a.model!=b.model?a.model<b.model:a.tree<b.tree;});
    selected_.reserve(picks.size());
    for(const auto& p:picks) {
        if(batches_.empty()||batches_.back().model!=p.model)batches_.push_back({p.model,static_cast<unsigned>(selected_.size()),0});
        ++batches_.back().count;selected_.push_back(trees_->trees[p.tree]);
    }
}
void TreeCrownRenderer::Gather(const Constants& constants,const CardWind& wind) {
    visible_.clear();runs_.clear();bands_.clear();
    const auto planes=BuildClipPlanes(constants.view,constants.projection);
    float lengths[6]{};
    for(unsigned k=0;k<6;++k)lengths[k]=std::sqrt(planes[k][0]*planes[k][0]+planes[k][1]*planes[k][1]+planes[k][2]*planes[k][2]);
    const float lean=std::max(wind.lean,0.0f),slope=lean+1.35f*std::max(lean*std::max(wind.rock,0.0f),std::max(wind.calm,0.0f));
    const float* camera=constants.camera;const float* adjust=constants.adjust;
    for(const auto& batch:batches_) {
        const auto& d=data_->models[batch.model].data;
        const float cx=d.low[0]+0.5f*d.size[0],cy=d.low[1]+0.5f*d.size[1],cz=d.low[2]+0.5f*d.size[2];
        const float top=std::max(std::abs(d.low[2]),std::abs(d.low[2]+d.size[2]));
        const float radius=0.5f*std::sqrt(d.size[0]*d.size[0]+d.size[1]*d.size[1]+d.size[2]*d.size[2])+std::hypot(cx,cy)+slope*top;
        seen_.clear();
        for(unsigned i=batch.first;i<batch.first+batch.count;++i) {
            const auto& t=selected_[i];
            const float r=radius*t.scale,x=t.place[0]-adjust[0],y=t.place[1]-adjust[1],z=t.place[2]+cz*t.scale-adjust[2];
            bool inside=true;
            for(unsigned k=0;k<6&&inside;++k)inside=planes[k][0]*x+planes[k][1]*y+planes[k][2]*z+planes[k][3]>=-r*lengths[k];
            if(!inside)continue;
            const float dx=t.place[0]-camera[0],dy=t.place[1]-camera[1],dz=t.place[2]-camera[2];
            seen_.push_back({std::max(std::sqrt(dx*dx+dy*dy+dz*dz),1.0f)/t.scale,i});
        }
        if(seen_.empty())continue;
        std::sort(seen_.begin(),seen_.end(),[](const Seen& a,const Seen& b){return a.key<b.key;});
        Run run{batch.model,static_cast<unsigned>(visible_.size()),static_cast<unsigned>(seen_.size()),static_cast<unsigned>(bands_.size()),0};
        for(const auto& s:seen_) {
            if(!run.bandCount||s.key>bands_.back().nearest*kCrownBand) {bands_.push_back({static_cast<unsigned>(visible_.size()),0,s.key});++run.bandCount;}
            ++bands_.back().count;visible_.push_back(selected_[s.tree]);
        }
        runs_.push_back(run);
    }
    order_.resize(runs_.size());std::iota(order_.begin(),order_.end(),0u);
    std::stable_sort(order_.begin(),order_.end(),[&](unsigned a,unsigned b){return visible_[runs_[a].first].set<visible_[runs_[b].first].set;});
}
void TreeCrownRenderer::CollectTimers(ID3D11DeviceContext* context) {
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
        auto& pass=t.depthOnly?stats_.passes.depth:stats_.passes.colour;
        ++pass.timed;pass.ms+=ms;pass.worstMs=std::max(pass.worstMs,ms);
        pass.primitives+=static_cast<double>(statistics.IAPrimitives);pass.shown+=static_cast<double>(statistics.CPrimitives);pass.pixels+=static_cast<double>(statistics.PSInvocations);
    }
}
CrownStats TreeCrownRenderer::TakeStats() {
    std::lock_guard lock(statsMutex_);
    auto taken=stats_;stats_.passes={};stats_.indices=stats_.fullIndices=0;stats_.cpuMs=stats_.cpuWorstMs=0;stats_.cpuCalls=0;
    return taken;
}
bool TreeCrownRenderer::Draw(ID3D11DeviceContext* context,ID3D11RenderTargetView* color,ID3D11RenderTargetView* motion,ID3D11DepthStencilView* depth,const Constants& constants,
    const CardLight& light,const CardWind& wind,const CardHide& hidden,DepthWay way,const CrownRange& range,std::string& error,const D3D11_VIEWPORT* viewport,
    bool depthDrawn,const CardShadow* shadow,std::span<const CardSetViews> cardSets) {
    if(!ready_)return true;
    if(!context||!depth) {error="NMN tree crown draw: no context or depth";return false;}
    struct Clock {
        TreeCrownRenderer& owner;std::chrono::steady_clock::time_point began=std::chrono::steady_clock::now();
        ~Clock() {
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
            std::lock_guard lock(owner.statsMutex_);owner.stats_.cpuMs+=ms;owner.stats_.cpuWorstMs=std::max(owner.stats_.cpuWorstMs,ms);++owner.stats_.cpuCalls;
        }
    } clock{*this};
    CollectTimers(context);
    const float* camera=constants.camera;
    const float moved=std::hypot(camera[0]-selectedAt_[0],camera[1]-selectedAt_[1],camera[2]-selectedAt_[2]);
    if(!selectedValid_||treesChanged_||moved>128||std::memcmp(&hidden,&selectedHidden_,sizeof(CardHide))!=0||range.end!=selectedRange_.end||range.blend!=selectedRange_.blend) {
        Select(camera,hidden,range);++selection_;
    }
    if(gatheredSelection_!=selection_||std::memcmp(gatheredView_,constants.view,sizeof(gatheredView_))!=0||
       std::memcmp(gatheredProjection_,constants.projection,sizeof(gatheredProjection_))!=0||std::memcmp(gatheredAdjust_,constants.adjust,sizeof(gatheredAdjust_))!=0) {
        Gather(constants,wind);
        std::memcpy(gatheredView_,constants.view,sizeof(gatheredView_));std::memcpy(gatheredProjection_,constants.projection,sizeof(gatheredProjection_));
        std::memcpy(gatheredAdjust_,constants.adjust,sizeof(gatheredAdjust_));gatheredSelection_=selection_;
    }
    if(visible_.empty()) {std::lock_guard lock(statsMutex_);stats_.trees=0;stats_.inRange=static_cast<unsigned>(selected_.size());stats_.models=0;stats_.draws=0;return true;}
    auto failed=[&](HRESULT hr,const char* what){if(SUCCEEDED(hr))return false;error=std::string("NMN tree crown draw: ")+what+" failed ("+std::to_string(static_cast<unsigned>(hr))+")";return true;};
    if(visible_.size()>instanceCapacity_) {
        instances_.Reset();instanceCapacity_=0;
        const auto capacity=static_cast<unsigned>(visible_.size()+visible_.size()/2+256);
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=capacity*sizeof(CrownTree);desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(failed(device_->CreateBuffer(&desc,nullptr,&instances_),"trees"))return false;
        instanceCapacity_=capacity;
    }
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(failed(context->Map(instances_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"map trees"))return false;
        std::memcpy(mapped.pData,visible_.data(),visible_.size()*sizeof(CrownTree));context->Unmap(instances_.Get(),0);
    }
    StateGuard guard(context);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(failed(context->Map(frame_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"map frame constants"))return false;
    std::memcpy(mapped.pData,&constants,sizeof(Constants));context->Unmap(frame_.Get(),0);
    if(viewport)context->RSSetViewports(1,viewport);
    D3D11_VIEWPORT bound{};UINT bounds=1;context->RSGetViewports(&bounds,&bound);
    float draw[kCardDrawFloats]{};
    CardLight own=light;own.crownEnd=range.end;own.crownBlend=range.blend;
    const bool shaded=FillCardDraw(draw,own,wind,hidden,shadow,bounds?&bound:nullptr);
    const float selfShadow=draw[194];
    {
        const float values[4]{range.leafPixels>0?1.0f:0.0f,std::max(range.leafPixels,0.0f),std::clamp(range.leastShare,1e-3f,1.0f),0};
        if(failed(context->Map(prune_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"map prune constants"))return false;
        std::memcpy(mapped.pData,values,sizeof(values));context->Unmap(prune_.Get(),0);
    }
    context->SetPredication(nullptr,FALSE);
    const float factors[4]{};context->OMSetBlendState(blend_.Get(),factors,~0u);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(layout_.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(),nullptr,0);context->PSSetShader(ps_.Get(),nullptr,0);
    context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
    ID3D11Buffer* buffers[3]{frame_.Get(),draw_.Get(),prune_.Get()};context->VSSetConstantBuffers(0,3,buffers);context->PSSetConstantBuffers(0,3,buffers);
    ID3D11ShaderResourceView* vertexViews[2]{drawDataView_.Get(),elementsView_.Get()};context->VSSetShaderResources(2,2,vertexViews);
    ID3D11SamplerState* samplers[3]{clampSampler_.Get(),shadowSampler_.Get(),wrapSampler_.Get()};context->PSSetSamplers(0,3,samplers);
    {
        ID3D11Buffer* vb=vertices_.Get();const UINT stride=sizeof(CrownVertex),offset=0;context->IASetVertexBuffers(0,1,&vb,&stride,&offset);
    }
    context->IASetIndexBuffer(indices_.Get(),DXGI_FORMAT_R16_UINT,0);
    const float projection=constants.projection[0],width=bounds?bound.Width:0.0f;
    const float pixelsPerUnit=std::abs(projection)*width*0.5f;
    unsigned draws=0;std::uint64_t drawn=0,full=0;
    auto put=[&]() {
        if(FAILED(context->Map(draw_.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) {error="NMN tree crown draw: map draw constants failed";return false;}
        std::memcpy(mapped.pData,draw,sizeof(draw));context->Unmap(draw_.Get(),0);
        return true;
    };
    auto issue=[&](bool withColour) {
        draw[3]=withColour?0.0f:1.0f;draw[194]=0;
        if(!put())return false;
        ID3D11RenderTargetView* targets[2]{color,motion};
        context->OMSetRenderTargets(withColour?(motion?2:1):0,withColour?targets:nullptr,depth);
        ID3D11ShaderResourceView* pixelViews[4]{nullptr,nullptr,shaded?shadow->map:nullptr,nullptr};context->PSSetShaderResources(0,4,pixelViews);
        context->OMSetDepthStencilState((withColour?depthRead_:depth_)[way.tests?1:0].Get(),0);
        auto& timer=timers_[nextTimer_];
        const bool timed=timer.disjoint&&!timer.pending;
        if(timed) {context->Begin(timer.disjoint.Get());context->End(timer.begin.Get());context->Begin(timer.statistics.Get());}
        ID3D11ShaderResourceView* diffuse=nullptr;draws=0;drawn=full=0;
        const bool bySet=withColour&&selfShadow>0&&!cardSets.empty()&&order_.size()==runs_.size();
        float boundSet=-1;
        for(std::size_t r=0;r<runs_.size();++r) {
            const auto& run=runs_[bySet?order_[r]:r];
            const auto& m=data_->models[run.model];
            if(bySet&&visible_[run.first].set!=boundSet) {
                boundSet=visible_[run.first].set;
                const auto s=static_cast<std::size_t>(std::max(boundSet,0.0f));
                const bool has=boundSet>=0&&s<cardSets.size()&&cardSets[s].colour&&cardSets[s].normal;
                if(has)FillCardSet(draw,cardSets[s].layout);
                draw[194]=has?selfShadow:0.0f;
                if(!put())return false;
                ID3D11ShaderResourceView* cards[2]{has?cardSets[s].colour:nullptr,has?cardSets[s].normal:nullptr};context->PSSetShaderResources(0,2,cards);
            }
            for(std::size_t k=0;k<m.data.draws.size();++k) {
                const auto& d=m.data.draws[k];
                const unsigned texture=d.texture<m.textures.size()?m.textures[d.texture]:~0u;
                if(texture>=views_.size()||!views_[texture])continue;
                if(views_[texture].Get()!=diffuse) {diffuse=views_[texture].Get();context->PSSetShaderResources(3,1,&diffuse);}
                auto trees=[&](unsigned first,unsigned count,std::uint32_t start,std::uint32_t indices) {
                    full+=std::uint64_t(d.indexCount)*count;
                    if(!count||!indices)return;
                    ID3D11Buffer* streams[2]{instances_.Get(),drawIds_.Get()};const UINT strides[2]{sizeof(CrownTree),4};
                    const UINT offsets[2]{first*static_cast<UINT>(sizeof(CrownTree)),(m.drawBase+static_cast<UINT>(k))*4};
                    context->IASetVertexBuffers(1,2,streams,strides,offsets);
                    context->DrawIndexedInstanced(indices,count,m.indexBase+start,static_cast<INT>(m.vertexBase+d.firstVertex),0);
                    ++draws;drawn+=std::uint64_t(indices)*count;
                };
                const std::vector<CrownLevel>* levels=range.trunkPixels>0&&k<m.levels.size()&&!m.levels[k].empty()?&m.levels[k]:nullptr;
                const bool pruned=d.elementCount&&range.leafPixels>0;
                if(!pruned&&!levels) {trees(run.first,run.count,d.firstIndex,d.indexCount);continue;}
                unsigned first=run.first,count=0;std::uint32_t heldStart=0,heldCount=0;
                for(unsigned b=run.bandFirst;b<run.bandFirst+run.bandCount;++b) {
                    const auto& band=bands_[b];
                    std::uint32_t start=d.firstIndex,indices=d.indexCount;
                    if(pruned)indices=KeptIndices(m.data,d,band.nearest,projection,width,range);
                    else
                        for(const auto& level:*levels) {
                            if(level.error*pixelsPerUnit>range.trunkPixels*std::max(band.nearest,1.0f))break;
                            start=level.firstIndex;indices=level.indexCount;
                        }
                    if(count&&(start!=heldStart||indices!=heldCount)) {trees(first,count,heldStart,heldCount);first=band.first;count=0;}
                    heldStart=start;heldCount=indices;count+=band.count;
                }
                trees(first,count,heldStart,heldCount);
            }
        }
        if(timed) {
            context->End(timer.statistics.Get());context->End(timer.end.Get());context->End(timer.disjoint.Get());
            timer.pending=true;timer.depthOnly=!withColour;nextTimer_=(nextTimer_+1)%static_cast<unsigned>(timers_.size());
        }
        std::lock_guard lock(statsMutex_);
        ++(withColour?stats_.passes.colour:stats_.passes.depth).draws;
        if(withColour||!color) {stats_.indices+=drawn;stats_.fullIndices+=full;}
        return true;
    };
    if((!color||!depthDrawn)&&!issue(false))return false;
    if(color&&!issue(true))return false;
    std::lock_guard lock(statsMutex_);
    stats_.trees=static_cast<unsigned>(visible_.size());stats_.inRange=static_cast<unsigned>(selected_.size());stats_.models=static_cast<unsigned>(runs_.size());stats_.draws=draws;
    return true;
}
}
