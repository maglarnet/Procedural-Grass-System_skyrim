// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char MarksStampSource[]=R"hlsl(
struct Burn {float x;float y;float radius;float strength;uint start;uint seed;float pad0;float pad1;};
StructuredBuffer<Burn> Burns : register(t0);
RWTexture2D<uint> BurnEnd : register(u0);
RWTexture2D<uint> BurnStart : register(u1);
cbuffer NMN_Marks : register(b0) {uint BurnCount;uint Texels;float Texel;float RegrowTicks;};
uint Hash(uint n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
[numthreads(8,8,1)] void StampBurns(uint3 group:SV_GroupID,uint3 lane:SV_GroupThreadID) {
    if(group.z>=BurnCount)return;
    const Burn b=Burns[group.z];
    const float reach=b.radius*1.15+Texel;
    const uint span=(uint)ceil(2.0*reach/Texel)+1;
    const uint2 local=group.xy*8+lane.xy;
    if(any(local>=span))return;
    const int2 texel=(int2)floor((float2(b.x,b.y)-reach)/Texel)+(int2)local;
    if(any(texel<0)||any(texel>=(int)Texels))return;
    const float2 offset=((float2)texel+0.5)*Texel-float2(b.x,b.y);
    const float d=length(offset);
    const float angle=atan2(offset.y,offset.x);
    const float s=(float)(b.seed&1023u)*0.00614;
    const float edge=b.radius*(0.86+0.08*sin(3.0*angle+s)+0.05*sin(5.0*angle+2.1*s+1.3)+0.03*sin(11.0*angle+3.7*s+2.9));
    const float inner=1.0-smoothstep(0.45*edge,edge,d);
    const float speck=0.75+0.25*((Hash((uint)texel.x*73856093u^(uint)texel.y*19349663u^b.seed)>>8)*(1.0/16777216.0));
    const float amount=saturate(b.strength*inner*speck);
    if(amount<0.02)return;
    InterlockedMax(BurnEnd[texel],b.start+(uint)round(amount*RegrowTicks));
    InterlockedMax(BurnStart[texel],b.start);
}
)hlsl";
inline constexpr char MarksCutSource[]=R"hlsl(
struct Cut {float x0;float y0;float x1;float y1;float h0;float h1;float radius;uint start;float vx;float vy;};
StructuredBuffer<Cut> Cuts : register(t0);
RWTexture2D<uint> CutZero : register(u0);
RWTexture2D<uint> CutVelocity : register(u1);
cbuffer NMN_Marks : register(b0) {uint CutCount;uint Texels;float Texel;float Rate;};
[numthreads(8,8,1)] void StampCuts(uint3 group:SV_GroupID,uint3 lane:SV_GroupThreadID) {
    if(group.z>=CutCount)return;
    const Cut c=Cuts[group.z];
    const float2 a=float2(c.x0,c.y0),b=float2(c.x1,c.y1);
    const float2 low=min(a,b)-c.radius-Texel;
    const uint2 span=(uint2)ceil((max(a,b)+c.radius+Texel-low)/Texel)+1;
    const uint2 local=group.xy*8+lane.xy;
    if(any(local>=span))return;
    const int2 texel=(int2)floor(low/Texel)+(int2)local;
    if(any(texel<0)||any(texel>=(int)Texels))return;
    const float2 p=((float2)texel+0.5)*Texel;
    const float2 ab=b-a;const float t=saturate(dot(p-a,ab)/max(dot(ab,ab),1e-6));
    if(length(p-(a+ab*t))>c.radius)return;
    const float height=max(lerp(c.h0,c.h1,t),0.0);
    const float zero=(float)c.start-height/max(Rate,1e-9);
    InterlockedMax(CutZero[texel],zero<1.0?1u:(uint)zero);
    CutVelocity[texel]=f32tof16(c.vx)|(f32tof16(c.vy)<<16);
}
)hlsl";
}
