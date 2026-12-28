// SPDX-License-Identifier: GPL-3.0-only
#include "PlantFile.h"
#include "Json.h"
#include "SurfaceLayout.h"
#include <algorithm>
#include <cmath>
namespace NMN::Grass {
bool ValidTexturePath(std::string_view path) {
    if(path.size()<14||path.size()>260)return false;
    auto lower=[](char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;};
    const std::string_view head="textures";
    for(std::size_t i=0;i<head.size();++i)if(lower(path[i])!=head[i])return false;
    if(path[8]!='\\'&&path[8]!='/')return false;
    const std::string_view tail=".dds";
    for(std::size_t i=0;i<4;++i)if(lower(path[path.size()-4+i])!=tail[i])return false;
    for(char c:path)if(c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|'||static_cast<unsigned char>(c)<32)return false;
    for(std::size_t i=0;i+1<path.size();++i)
        if(path[i]=='.'&&path[i+1]=='.'&&(i==0||path[i-1]=='\\'||path[i-1]=='/')&&(i+2==path.size()||path[i+2]=='\\'||path[i+2]=='/'))return false;
    return true;
}
bool ValidPlantId(std::string_view id) {
    if(id.empty()||id.size()>40)return false;
    for(char c:id)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return false;
    return true;
}
namespace {
struct Checker {
    std::string& error;
    bool Fail(std::string why) {if(error.empty())error=std::move(why);return false;}
    const Json::Value* Object(const Json::Value& in,std::string_view key) {
        const auto* v=in.Find(key);if(!v||!v->IsObject()) {Fail("'"+std::string(key)+"' is missing or not an object");return nullptr;}return v;
    }
    bool Number(const Json::Value& in,std::string_view key,double lo,double hi,float& out) {
        const auto* v=in.Find(key);
        if(!v||!v->IsNumber()||!std::isfinite(v->number))return Fail("'"+std::string(key)+"' is missing or not a number");
        if(v->number<lo||v->number>hi)return Fail("'"+std::string(key)+"' is "+std::to_string(v->number)+", outside "+std::to_string(lo)+" to "+std::to_string(hi));
        out=static_cast<float>(v->number);return true;
    }
    bool Text(const Json::Value& in,std::string_view key,std::string& out) {
        const auto* v=in.Find(key);if(!v||!v->IsString())return Fail("'"+std::string(key)+"' is missing or not text");
        out=v->text;return true;
    }
};
bool HexColour(std::string_view text,float* out) {
    if(text.size()!=7||text[0]!='#')return false;
    for(int i=0;i<3;++i) {
        int value=0;
        for(int j=0;j<2;++j) {
            const char h=text[1+i*2+j];value<<=4;
            if(h>='0'&&h<='9')value|=h-'0';else if(h>='a'&&h<='f')value|=h-'a'+10;else if(h>='A'&&h<='F')value|=h-'A'+10;else return false;
        }
        out[i]=std::pow(value/255.0f,2.2f);
    }
    return true;
}
}
bool ReadPlant(std::string_view json,PlantAsset& out,std::string& error) {
    error.clear();
    Json::Value root;
    if(!Json::Parse(json,root,error)) {error="not JSON: "+error;return false;}
    Checker c{error};
    if(!root.IsObject())return c.Fail("not a JSON object");
    PlantAsset plant;
    std::string format;float version{};
    if(!c.Text(root,"format",format)||format!="NMN_Plant")return c.Fail("'format' must be \"NMN_Plant\"");
    if(!c.Number(root,"version",1,3,version))return false;
    if(version!=1&&version!=2&&version!=3)return c.Fail("'version' must be 1, 2 or 3");
    const unsigned stride=version>=2?17:14;
    const bool textured=version==3;
    if(textured) {
        const auto* texture=c.Object(root,"texture");if(!texture)return false;
        if(!c.Text(*texture,"diffuse",plant.texture))return false;
        if(!ValidTexturePath(plant.texture))return c.Fail("'texture.diffuse' must be a game path from textures\\ to a .dds, at most 260 characters, without '..'");
        if(!c.Number(*texture,"alpha",0,1,plant.alpha))return false;
    }
    if(!c.Text(root,"id",plant.id))return false;
    if(!ValidPlantId(plant.id))return c.Fail("'id' must be 1 to 40 lower-case letters, digits or underscores");
    c.Text(root,"name",plant.name);c.Text(root,"author",plant.author);c.Text(root,"license",plant.license);error.clear();
    const auto* instance=c.Object(root,"instance");const auto* motion=c.Object(root,"motion");const auto* far=c.Object(root,"far");
    if(!instance||!motion||!far)return false;
    if(!c.Number(*instance,"scaleMin",0.001,1000,plant.scaleMin)||!c.Number(*instance,"scaleMax",0.001,1000,plant.scaleMax)||
       !c.Number(*instance,"tiltMaxDegrees",0,180,plant.tiltMaxDegrees)||!c.Number(*instance,"hueJitter",0,1,plant.hueJitter)||
       !c.Number(*instance,"valueJitter",0,1,plant.valueJitter))return false;
    if(plant.scaleMin>plant.scaleMax)return c.Fail("'scaleMin' is above 'scaleMax'");
    if(!c.Number(*motion,"stiffness",0.05,4,plant.stiffness)||!c.Number(*motion,"branchAmplitude",0,1000,plant.branchAmplitude)||
       !c.Number(*motion,"flutterAmplitude",0,1000,plant.flutterAmplitude)||!c.Number(*motion,"flutterFrequency",0.5,15,plant.flutterFrequency)||
       !c.Number(*motion,"foldLimitDegrees",0,85,plant.foldLimitDegrees))return false;
    if(motion->Find("windScale")&&!c.Number(*motion,"windScale",0,1,plant.windScale))return false;
    if(motion->Find("pressSquash")&&!c.Number(*motion,"pressSquash",0,0.95,plant.pressSquash))return false;
    std::string farColour;
    if(!c.Text(*far,"color",farColour)||!HexColour(farColour,plant.farColor))return c.Fail("'far.color' must be #rrggbb");
    if(!c.Number(*far,"coverage",0,1,plant.farCoverage))return false;
    const auto* variants=root.Find("variants");
    if(!variants||!variants->IsArray()||variants->items.empty()||variants->items.size()>kMaxPlantVariants)return c.Fail("'variants' must hold 1 to 4 variants");
    for(std::size_t vi=0;vi<variants->items.size();++vi) {
        const auto& variant=variants->items[vi];
        const auto* lods=variant.IsObject()?variant.Find("lods"):nullptr;
        const std::string where="variant "+std::to_string(vi+1);
        if(!lods||!lods->IsArray()||lods->items.size()!=3)return c.Fail(where+" needs exactly 3 'lods'");
        std::array<std::vector<PlantVertex>,3> levels;
        for(unsigned l=0;l<3;++l) {
            const auto& lod=lods->items[l];const std::string at=where+", LOD "+std::to_string(l);
            float written{};
            if(!lod.IsObject()||!c.Number(lod,"stride",stride,stride,written))return c.Fail(at+": 'stride' must be "+std::to_string(stride)+" in a version "+std::to_string(static_cast<int>(version))+" file");
            const auto* list=lod.Find("vertices");
            if(!list||!list->IsArray()||list->items.empty()||list->items.size()%(3*stride))return c.Fail(at+": 'vertices' must hold whole triangles of "+std::to_string(stride)+" numbers a vertex");
            const auto triangles=list->items.size()/(3*stride);
            if(triangles>kPlantTriangles[l])return c.Fail(at+": "+std::to_string(triangles)+" triangles, over its "+std::to_string(kPlantTriangles[l]));
            auto& vertices=levels[l];vertices.resize(list->items.size()/stride);
            float lowest=1e30f;
            for(std::size_t n=0;n<vertices.size();++n) {
                float f[17];
                for(unsigned k=0;k<stride;++k) {
                    const auto& item=list->items[n*stride+k];
                    if(!item.IsNumber()||!std::isfinite(item.number))return c.Fail(at+": a vertex value is not a finite number");
                    f[k]=static_cast<float>(item.number);
                }
                auto& v=vertices[n];
                std::copy_n(f,3,v.position);
                const float length=std::sqrt(f[3]*f[3]+f[4]*f[4]+f[5]*f[5]);
                if(!(length>=0.9f&&length<=1.1f))return c.Fail(at+": a normal is not of unit length");
                for(int k=0;k<3;++k)v.normal[k]=f[3+k]/length;
                for(int k=6;k<14;++k)if(f[k]<0||f[k]>1)return c.Fail(at+": a colour or motion weight is outside 0 to 1");
                if(f[12]>=1)return c.Fail(at+": a phase is 1 or more");
                std::copy_n(f+6,3,v.color);v.translucency=f[9];v.branch=f[10];v.flutter=f[11];v.phase=f[12];v.foliage=f[13];
                if(textured) {
                    if(std::abs(f[14])>64||std::abs(f[15])>64||f[16]!=0)return c.Fail(at+": a texture coordinate is past 64 or its tile is not 0");
                    v.surface[0]=f[14];v.surface[1]=f[15];
                } else if(stride==17) {
                    if(f[14]<0||f[14]>1||f[15]<0||f[15]>1)return c.Fail(at+": a surface coordinate is outside 0 to 1");
                    if(f[16]<0||f[16]>static_cast<float>(kSurfaceTiles-1)||f[16]!=std::floor(f[16]))return c.Fail(at+": a surface tile is not a whole number from 0 to "+std::to_string(kSurfaceTiles-1));
                    SurfaceUV(static_cast<unsigned>(f[16]),f[14],f[15],v.surface);
                }
                if(f[2]>200||std::hypot(f[0],f[1])>128)return c.Fail(at+": a point is over 200 units high or 128 from the stem");
                lowest=std::min(lowest,f[2]);
            }
            for(std::size_t t=0;t<vertices.size();t+=3) {
                const auto& a=vertices[t].position;const auto& b=vertices[t+1].position;const auto& d=vertices[t+2].position;
                const float u[3]{b[0]-a[0],b[1]-a[1],b[2]-a[2]},w[3]{d[0]-a[0],d[1]-a[1],d[2]-a[2]};
                const float x=u[1]*w[2]-u[2]*w[1],y=u[2]*w[0]-u[0]*w[2],z=u[0]*w[1]-u[1]*w[0];
                if(0.5f*std::sqrt(x*x+y*y+z*z)<0.0001f)return c.Fail(at+": a triangle has almost no area");
            }
            if(l==0&&!(lowest>=-2&&lowest<=2))return c.Fail(where+", LOD 0: its lowest point must be within 2 units of the ground");
        }
        plant.variants.push_back(std::move(levels));
    }
    float height=0,radius=0;
    for(const auto& v:plant.variants[0][0]) {height=std::max(height,v.position[2]);radius=std::max(radius,std::hypot(v.position[0],v.position[1]));}
    plant.height=std::max(height,1.0f);plant.radius=std::max(radius,1.0f);
    {
        double sum[2][3]{},area[2]{};
        const auto& list=plant.variants[0][0];
        for(std::size_t t=0;t+2<list.size();t+=3) {
            const auto& a=list[t].position;const auto& b=list[t+1].position;const auto& d=list[t+2].position;
            const double u[3]{b[0]-a[0],b[1]-a[1],b[2]-a[2]},w[3]{d[0]-a[0],d[1]-a[1],d[2]-a[2]};
            const double x=u[1]*w[2]-u[2]*w[1],y=u[2]*w[0]-u[0]*w[2],z=u[0]*w[1]-u[1]*w[0];
            const double share=0.5*std::sqrt(x*x+y*y+z*z)/3;
            for(std::size_t k=t;k<t+3;++k) {
                const int bloom=list[k].foliage<0.5f||std::max(list[k].color[0],list[k].color[2])>1.5f*list[k].color[1]?1:0;
                for(int ch=0;ch<3;++ch)sum[bloom][ch]+=share*std::pow(static_cast<double>(list[k].color[ch]),2.2);
                area[bloom]+=share;
            }
        }
        const int pick=area[1]>0?1:0;
        plant.bloom=textured?1.0f:area[0]+area[1]>0?static_cast<float>(area[1]/(area[0]+area[1])):0.0f;
        for(int ch=0;ch<3;++ch) {
            plant.bitsColor[ch]=textured?std::pow(plant.farColor[ch],1.0f/2.2f):
                               area[pick]>0?static_cast<float>(sum[pick][ch]/area[pick]):plant.farColor[ch];
        }
    }
    out=std::move(plant);error.clear();return true;
}
PlantSet BuildPlantSet(std::vector<PlantAsset> plants,std::uint64_t revision,float stiffness) {
    PlantSet set;set.revision=revision;
    std::size_t total=0;for(const auto& plant:plants)for(const auto& variant:plant.variants)for(const auto& level:variant)total+=level.size();
    set.vertices.reserve(total);
    for(auto& plant:plants) {
        PlantRow row;
        row.shape[0]=plant.height;row.shape[1]=plant.radius;row.shape[2]=static_cast<float>(plant.variants.size());row.shape[3]=plant.foldLimitDegrees*(3.14159265f/180.0f);
        row.motion[0]=plant.stiffness*stiffness;row.motion[1]=plant.branchAmplitude;row.motion[2]=plant.flutterAmplitude;row.motion[3]=plant.flutterFrequency;
        row.instance[0]=plant.scaleMin;row.instance[1]=plant.scaleMax;row.instance[2]=plant.tiltMaxDegrees*(3.14159265f/180.0f);row.instance[3]=plant.hueJitter;
        row.extra[0]=plant.valueJitter;
        row.extra[1]=plant.bitsColor[0];row.extra[2]=plant.bitsColor[1];row.extra[3]=plant.bitsColor[2];
        row.bloom[0]=plant.bloom;row.bloom[1]=plant.windScale;row.bloom[2]=plant.pressSquash;
        for(std::size_t v=0;v<plant.variants.size();++v)for(unsigned l=0;l<3;++l) {
            const auto& list=plant.variants[v][l];const auto k=v*3+l;
            row.ranges[k*2]=static_cast<std::uint32_t>(set.vertices.size());row.ranges[k*2+1]=static_cast<std::uint32_t>(list.size());
            set.vertices.insert(set.vertices.end(),list.begin(),list.end());
        }
        set.rows.push_back(row);
        plant.variants={};
    }
    set.plants=std::move(plants);
    return set;
}
}
