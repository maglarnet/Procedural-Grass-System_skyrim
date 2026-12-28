// SPDX-License-Identifier: GPL-3.0-only
#include "GrassAreas.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
namespace NMN::Grass {
namespace {
double Winding(const AreaOutline& outline) {
    double sum=0;const std::size_t n=outline.size()/2;
    for(std::size_t i=0;i<n;++i) {const std::size_t j=(i+1)%n;sum+=double(outline[2*i])*outline[2*j+1]-double(outline[2*j])*outline[2*i+1];}
    return sum;
}
bool InOutline(const AreaOutline& outline,float x,float y) {
    bool inside=false;const std::size_t n=outline.size()/2;
    for(std::size_t i=0,j=n-1;i<n;j=i++) {
        const double xi=outline[2*i],yi=outline[2*i+1],xj=outline[2*j],yj=outline[2*j+1];
        if((yi>y)!=(yj>y)&&x<xi+(y-yi)*(xj-xi)/(yj-yi))inside=!inside;
    }
    return inside;
}
float SegmentDistance(float px,float py,float ax,float ay,float bx,float by) {
    const double dx=double(bx)-ax,dy=double(by)-ay,length=dx*dx+dy*dy;
    double t=length>0?((double(px)-ax)*dx+(double(py)-ay)*dy)/length:0;t=std::clamp(t,0.0,1.0);
    const double ex=ax+t*dx-px,ey=ay+t*dy-py;
    return static_cast<float>(std::sqrt(ex*ex+ey*ey));
}
std::optional<float> Crossing(float ax,float ay,float bx,float by,float cx,float cy,float dx,float dy) {
    const double rx=double(bx)-ax,ry=double(by)-ay,sx=double(dx)-cx,sy=double(dy)-cy;
    const double across=rx*sy-ry*sx;
    if(std::abs(across)<1e-9)return {};
    const double qx=double(cx)-ax,qy=double(cy)-ay;
    const double t=(qx*sy-qy*sx)/across,u=(qx*ry-qy*rx)/across;
    if(t<=0||t>=1||u<0||u>1)return {};
    return static_cast<float>(t);
}
}
AreaShape::AreaShape(std::vector<AreaOutline> outlines,float blend,float reach) {
    blend_=std::isfinite(blend)?std::max(blend,0.0f):0.0f;
    reach_=blend_>0&&std::isfinite(reach)?std::max(reach,0.0f):0.0f;
    for(auto& outline:outlines) {
        if(outline.size()%2)outline.pop_back();
        if(outline.size()>=8&&outline[0]==outline[outline.size()-2]&&outline[1]==outline.back())outline.resize(outline.size()-2);
        if(outline.size()<6)continue;
        Box box{std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::lowest(),std::numeric_limits<float>::lowest()};
        bool finite=true;
        for(std::size_t i=0;i<outline.size();i+=2) {
            const float x=outline[i],y=outline[i+1];
            if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>4e6f||std::abs(y)>4e6f) {finite=false;break;}
            box={std::min(box.x0,x),std::min(box.y0,y),std::max(box.x1,x),std::max(box.y1,y)};
        }
        if(!finite||!(box.x1>box.x0)||!(box.y1>box.y0))continue;
        outlines_.push_back(std::move(outline));boxes_.push_back(box);
    }
    if(outlines_.empty())return;
    for(std::size_t k=0;k<outlines_.size();++k) {
        const auto& outline=outlines_[k];const std::size_t n=outline.size()/2;
        const float turn=Winding(outline)>=0?1.0f:-1.0f;
        for(std::size_t i=0;i<n;++i) {
            const std::size_t j=(i+1)%n;
            const float ax=outline[2*i],ay=outline[2*i+1],bx=outline[2*j],by=outline[2*j+1];
            const float length=std::hypot(bx-ax,by-ay);
            if(!(length>0))continue;
            const float nx=turn*(by-ay)/length,ny=-turn*(bx-ax)/length;
            std::vector<float> cuts{0,1};
            const Box span{std::min(ax,bx),std::min(ay,by),std::max(ax,bx),std::max(ay,by)};
            for(std::size_t m=0;m<outlines_.size();++m) {
                if(m==k)continue;
                const auto& box=boxes_[m];
                if(box.x0>span.x1||box.x1<span.x0||box.y0>span.y1||box.y1<span.y0)continue;
                const auto& other=outlines_[m];const std::size_t on=other.size()/2;
                for(std::size_t p=0;p<on;++p) {
                    const std::size_t q=(p+1)%on;
                    if(const auto t=Crossing(ax,ay,bx,by,other[2*p],other[2*p+1],other[2*q],other[2*q+1]))cuts.push_back(*t);
                }
            }
            std::sort(cuts.begin(),cuts.end());
            for(std::size_t c=0;c+1<cuts.size();++c) {
                const float t0=cuts[c],t1=cuts[c+1];
                if(t1-t0<1e-6f)continue;
                const float mid=(t0+t1)*0.5f,ox=ax+(bx-ax)*mid+nx,oy=ay+(by-ay)*mid+ny;
                bool covered=false;
                for(std::size_t m=0;m<outlines_.size()&&!covered;++m) {
                    const auto& box=boxes_[m];
                    covered=m!=k&&ox>=box.x0&&ox<=box.x1&&oy>=box.y0&&oy<=box.y1&&InOutline(outlines_[m],ox,oy);
                }
                if(!covered)boundary_.push_back({ax+(bx-ax)*t0,ay+(by-ay)*t0,ax+(bx-ax)*t1,ay+(by-ay)*t1});
            }
        }
    }
    Box all=boxes_.front();
    for(const auto& box:boxes_)all={std::min(all.x0,box.x0),std::min(all.y0,box.y0),std::max(all.x1,box.x1),std::max(all.y1,box.y1)};
    const float pad=blend_*0.5f+reach_+kCell;
    cellX0_=static_cast<std::int32_t>(std::floor((all.x0-pad)/kCell));cellY0_=static_cast<std::int32_t>(std::floor((all.y0-pad)/kCell));
    cellsX_=static_cast<std::int32_t>(std::floor((all.x1+pad)/kCell))-cellX0_+1;cellsY_=static_cast<std::int32_t>(std::floor((all.y1+pad)/kCell))-cellY0_+1;
    if(cellsX_<=0||cellsY_<=0||std::int64_t(cellsX_)*cellsY_>4000000) {outlines_.clear();boxes_.clear();boundary_.clear();cellsX_=cellsY_=0;return;}
    const std::size_t cells=static_cast<std::size_t>(cellsX_)*static_cast<std::size_t>(cellsY_);
    standing_.assign(cells,2);uniform_.assign(cells,2);near_.assign(cells,{});
    const float half=kCell*0.70710678f,nearReach=half+blend_*0.5f,standReach=nearReach+reach_;
    for(std::uint32_t e=0;e<boundary_.size();++e) {
        const auto& edge=boundary_[e];
        const auto x0=static_cast<std::int32_t>(std::floor((std::min(edge.ax,edge.bx)-standReach)/kCell)),x1=static_cast<std::int32_t>(std::floor((std::max(edge.ax,edge.bx)+standReach)/kCell));
        const auto y0=static_cast<std::int32_t>(std::floor((std::min(edge.ay,edge.by)-standReach)/kCell)),y1=static_cast<std::int32_t>(std::floor((std::max(edge.ay,edge.by)+standReach)/kCell));
        for(std::int32_t cy=y0;cy<=y1;++cy)for(std::int32_t cx=x0;cx<=x1;++cx) {
            const int index=Index(cx,cy);if(index<0)continue;
            const float d=SegmentDistance((static_cast<float>(cx)+0.5f)*kCell,(static_cast<float>(cy)+0.5f)*kCell,edge.ax,edge.ay,edge.bx,edge.by);
            if(d<=standReach)standing_[static_cast<std::size_t>(index)]=-1;
            if(d<=nearReach) {uniform_[static_cast<std::size_t>(index)]=-1;near_[static_cast<std::size_t>(index)].push_back(e);}
        }
    }
    for(std::int32_t cy=0;cy<cellsY_;++cy)for(std::int32_t cx=0;cx<cellsX_;++cx) {
        const auto index=static_cast<std::size_t>(cy)*static_cast<std::size_t>(cellsX_)+static_cast<std::size_t>(cx);
        if(standing_[index]!=2&&uniform_[index]!=2)continue;
        const auto side=static_cast<std::int8_t>(Inside((static_cast<float>(cellX0_+cx)+0.5f)*kCell,(static_cast<float>(cellY0_+cy)+0.5f)*kCell)?1:0);
        if(standing_[index]==2)standing_[index]=side;
        if(uniform_[index]==2)uniform_[index]=side;
    }
}
int AreaShape::Index(std::int32_t cellX,std::int32_t cellY) const {
    const std::int64_t x=std::int64_t(cellX)-cellX0_,y=std::int64_t(cellY)-cellY0_;
    if(x<0||y<0||x>=cellsX_||y>=cellsY_)return -1;
    return static_cast<int>(y*cellsX_+x);
}
bool AreaShape::Inside(float x,float y) const {
    for(std::size_t i=0;i<outlines_.size();++i) {
        const auto& box=boxes_[i];
        if(x>=box.x0&&x<=box.x1&&y>=box.y0&&y<=box.y1&&InOutline(outlines_[i],x,y))return true;
    }
    return false;
}
float AreaShape::Membership(float x,float y) const {
    if(!std::isfinite(x)||!std::isfinite(y))return 0;
    const int index=Index(static_cast<std::int32_t>(std::floor(x/kCell)),static_cast<std::int32_t>(std::floor(y/kCell)));
    if(index<0)return 0;
    const auto uniform=uniform_[static_cast<std::size_t>(index)];
    if(uniform>=0)return uniform;
    const bool inside=Inside(x,y);
    if(blend_<=0)return inside?1.0f:0.0f;
    float nearest=std::numeric_limits<float>::max();
    for(const auto e:near_[static_cast<std::size_t>(index)]) {const auto& edge=boundary_[e];nearest=std::min(nearest,SegmentDistance(x,y,edge.ax,edge.ay,edge.bx,edge.by));}
    return std::clamp(0.5f+(inside?nearest:-nearest)/blend_,0.0f,1.0f);
}
int AreaShape::Standing(float x,float y) const {
    if(!std::isfinite(x)||!std::isfinite(y))return 0;
    return CellStanding(static_cast<std::int32_t>(std::floor(x/kCell)),static_cast<std::int32_t>(std::floor(y/kCell)));
}
int AreaShape::CellStanding(std::int32_t cellX,std::int32_t cellY) const {
    const int index=Index(cellX,cellY);
    return index<0?0:standing_[static_cast<std::size_t>(index)];
}
std::size_t AreaShape::CellsInside() const {return static_cast<std::size_t>(std::count(standing_.begin(),standing_.end(),std::int8_t{1}));}
bool AreaHolds(const AreaShape& shape,unsigned section,float x,float y,float units) {
    const int standing=shape.Standing(x,y);
    if(standing>=0)return standing==1;
    if(shape.Blend()<=0)return shape.Inside(x,y);
    const auto drift=PatchCell(x,y,units);
    const float membership=shape.Membership(drift.x,drift.y);
    if(membership>=1)return true;
    if(membership<=0)return false;
    using namespace species_detail;
    return Unit(drift.hash^Hash(section*0x9E3779B1u+0x85EBCA6Bu))<membership;
}
std::uint64_t AreasAt(const WorldAreas* areas,float x,float y) {
    if(!areas)return 0;
    std::uint64_t held=0;
    for(unsigned s=0;s<areas->sections.size()&&s<kMaxAreas;++s)
        if(const auto& shape=areas->sections[s];shape&&AreaHolds(*shape,s,x,y,areas->units))held|=std::uint64_t{1}<<s;
    return held;
}
}
