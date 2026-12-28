// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
namespace NMN::Grass {
inline constexpr unsigned kMaxSpecies=256;
struct SpeciesMix {
    std::array<float,kMaxSpecies> weight{};unsigned top=kMaxSpecies;
    void Trim() {top=kMaxSpecies;while(top>0&&!(weight[top-1]>0))--top;}
};
using MixTable=std::vector<SpeciesMix>;
inline SpeciesMix MainLookOnly() {SpeciesMix mix;mix.weight[0]=1;mix.top=1;return mix;}
inline SpeciesMix EmptyMix() {SpeciesMix mix;mix.top=0;return mix;}
struct MixPatches {float units=600,scatter=0.15f;std::bitset<kMaxSpecies> plants{};};
struct alignas(16) SpeciesRow {float dims[4]{},style[4]{},form[4]{},appearance[4]{},extra[4]{0,1,0,0},rootGreen[4]{},tipGreen[4]{},rootDry[4]{},tipDry[4]{},
    head[4]{0.78f,2.5f,0.4f,0},headGreen[4]{},headDry[4]{};};
static_assert(sizeof(SpeciesRow)==192);
namespace species_detail {
inline std::uint32_t Hash(std::uint32_t n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
inline float Unit(std::uint32_t n) {return static_cast<float>(Hash(n)>>8)/16777216.0f;}
inline std::uint32_t Bits(float v) {std::uint32_t b;std::memcpy(&b,&v,4);return b;}
inline float Lattice(int x,int y,std::uint32_t seed) {
    return Unit(static_cast<std::uint32_t>(x)*0x8da6b343u^static_cast<std::uint32_t>(y)*0xd8163841u^seed)*2-1;
}
inline float Noise(float x,float y,std::uint32_t seed) {
    const float fx=std::floor(x),fy=std::floor(y);const int ix=static_cast<int>(fx),iy=static_cast<int>(fy);
    const float u=x-fx,v=y-fy,su=u*u*(3-2*u),sv=v*v*(3-2*v);
    const float a=std::lerp(Lattice(ix,iy,seed),Lattice(ix+1,iy,seed),su),b=std::lerp(Lattice(ix,iy+1,seed),Lattice(ix+1,iy+1,seed),su);
    return std::lerp(a,b,sv);
}
}
struct PatchCellOf {std::uint32_t hash{};float x{},y{},inside{};};
inline PatchCellOf PatchCell(float x,float y,float units) {
    using namespace species_detail;
    const float size=std::max(units,1.0f),s=1.0f/size;
    float px=x*s,py=y*s;
    const float wx=0.7f*Noise(px*0.9f,py*0.9f,0x6A09E667u)+0.3f*Noise(px*2.3f+7.1f,py*2.3f+3.7f,0xBB67AE85u);
    const float wy=0.7f*Noise(px*0.9f+5.3f,py*0.9f+1.9f,0x3C6EF372u)+0.3f*Noise(px*2.3f+2.9f,py*2.3f+8.3f,0xA54FF53Au);
    px+=0.55f*wx;py+=0.55f*wy;
    const int cx=static_cast<int>(std::floor(px)),cy=static_cast<int>(std::floor(py));
    float best=1e30f,second=1e30f;PatchCellOf chosen;
    for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx) {
        const int gx=cx+dx,gy=cy+dy;
        const std::uint32_t h=Hash(static_cast<std::uint32_t>(gx)*0x9E3779B1u^Hash(static_cast<std::uint32_t>(gy)+0x632BE5ABu));
        const float fx=gx+0.5f+0.8f*(Unit(h^0x1B873593u)-0.5f),fy=gy+0.5f+0.8f*(Unit(h^0xCC9E2D51u)-0.5f);
        const float d=(fx-px)*(fx-px)+(fy-py)*(fy-py);
        if(d<best) {second=best;best=d;chosen={h,fx*size,fy*size};}
        else if(d<second)second=d;
    }
    chosen.inside=std::sqrt(second)-std::sqrt(best);
    return chosen;
}
inline float PatchUnit(float x,float y,float units) {return species_detail::Unit(PatchCell(x,y,units).hash^0x510E527Fu);}
inline constexpr float kTuftMost=0.6f;
struct TuftShape {float height=0,units=200;};
inline float TuftFactor(float x,float y,const TuftShape& tuft) {
    if(!(tuft.height>0))return 1;
    const auto cell=PatchCell(x,y,tuft.units);
    const float own=species_detail::Unit(cell.hash^0x1F83D9ABu)*2-1,in=std::clamp(cell.inside/0.52f,0.0f,1.0f);
    return 1+std::min(tuft.height,kTuftMost)*(0.7f*own+0.3f*(in*in*(3-2*in)*2-1));
}
inline unsigned PickSpecies(const SpeciesMix& mix,float x,float y,const MixPatches& patches) {
    using namespace species_detail;
    unsigned last=0,count=0;float total=0;
    for(unsigned s=0;s<mix.top;++s)if(mix.weight[s]>0) {last=s;++count;total+=mix.weight[s];}
    if(count<=1)return count?last:0;
    const std::uint32_t spot=Hash(Bits(x)*0x9E3779B1u^Hash(Bits(y)+0x7F4A7C15u));
    float u=patches.scatter>0&&Unit(spot^0x2545F491u)<patches.scatter?Unit(spot^0x9B05688Cu):PatchUnit(x,y,patches.units);
    u*=total;
    float sum=0;
    for(unsigned s=0;s<mix.top;++s)if(mix.weight[s]>0) {sum+=mix.weight[s];if(u<sum)return s;}
    return last;
}
inline constexpr unsigned kUnderShift=16;
inline unsigned OwnSpecies(std::uint32_t code) {return code&0xFFFFu;}
inline unsigned UnderSpecies(std::uint32_t code) {return code>>kUnderShift;}
inline std::uint32_t PickClump(const SpeciesMix& mix,float x,float y,const MixPatches& patches) {
    const unsigned own=PickSpecies(mix,x,y,patches);
    if(!patches.plants[own])return own;
    SpeciesMix grass=mix;bool any=false;
    for(unsigned s=0;s<grass.top;++s) {if(patches.plants[s])grass.weight[s]=0;any=any||grass.weight[s]>0;}
    return any?own|((PickSpecies(grass,x,y,patches)+1)<<kUnderShift):own;
}
inline void AddMix(SpeciesMix& into,const SpeciesMix& mix,float weight) {
    if(weight<=0)return;
    for(unsigned s=0;s<mix.top;++s)into.weight[s]+=mix.weight[s]*weight;
    into.top=std::max(into.top,mix.top);
}
}
