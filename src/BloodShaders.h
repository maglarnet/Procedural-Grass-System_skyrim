// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char BloodStampSource[]=R"hlsl(
struct Spatter {float x;float y;float dx;float dy;float reach;float strength;uint shed;uint made;uint seed;uint pad0;uint pad1;uint pad2;};
StructuredBuffer<Spatter> Spatters : register(t0);
RWTexture2D<uint> BloodEnd : register(u0);
RWTexture2D<uint> BloodMade : register(u1);
cbuffer NMN_Blood : register(b0) {uint Count;uint Texels;float Texel;float LifeTicks;};
uint Hash(uint n) {n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
float Random(uint n) {return (Hash(n)>>8)*(1.0/16777216.0);}
float Drop(float2 p,float2 at,float2 a,float r,float stretch) {
    const float2 d=p-at,q=float2(dot(d,a)/stretch,dot(d,float2(-a.y,a.x)));
    return saturate((r-length(q))/Texel+0.5);
}
[numthreads(8,8,1)] void StampBlood(uint3 group:SV_GroupID,uint3 lane:SV_GroupThreadID) {
    if(group.z>=Count)return;
    const Spatter s=Spatters[group.z];
    const float box=s.reach*1.15+2.0*Texel;
    const uint span=(uint)ceil(2.0*box/Texel)+1;
    const uint2 local=group.xy*8+lane.xy;
    if(any(local>=span))return;
    const int2 texel=(int2)floor((float2(s.x,s.y)-box)/Texel)+(int2)local;
    if(any(texel<0)||any(texel>=(int)Texels))return;
    const float2 p=((float2)texel+0.5)*Texel-float2(s.x,s.y),dir=float2(s.dx,s.dy);
    const float w=(float)(s.seed&1023u)*0.00614;
    float amount=0;
    [branch] if(dot(dir,dir)>0.25) {
        const float2 c=p-dir*(0.16*s.reach);
        const float a=atan2(c.y,c.x),edge=s.reach*0.21*(1.0+0.25*sin(3.0*a+w)+0.15*sin(5.0*a+2.1*w+1.3)+0.1*sin(9.0*a+3.7*w+2.9));
        amount=1.0-smoothstep(0.55*edge,edge+0.5*Texel,length(c));
        [loop] for(uint i=0;i<16;++i) {
            const uint n=s.seed+i*0x9e3779b9u;
            const float turn=(Random(n+1)+Random(n+2)-1.0)*0.75,t=0.22+0.78*pow(Random(n+3),1.3);
            float ts,tc;sincos(turn,ts,tc);
            const float2 along=float2(dir.x*tc-dir.y*ts,dir.x*ts+dir.y*tc);
            const float r=max(s.reach*lerp(0.075,0.028,t)*(0.7+0.8*Random(n+4)),0.45*Texel);
            amount=max(amount,Drop(p,along*(t*s.reach),along,r,1.0+1.4*t)*lerp(1.0,0.7,t));
        }
    } else {
        const float a=atan2(p.y,p.x),edge=s.reach*(0.82+0.09*sin(3.0*a+w)+0.06*sin(5.0*a+2.1*w+1.3)+0.04*sin(11.0*a+3.7*w+2.9));
        amount=1.0-smoothstep(0.6*edge,edge,length(p));
    }
    const int2 cell=(int2)round(p/Texel)+4096;
    amount*=s.strength*(0.8+0.2*Random((uint)cell.x*73856093u^(uint)cell.y*19349663u^s.seed));
    if(amount<0.04)return;
    InterlockedMax(BloodEnd[texel],s.shed+(uint)round(amount*LifeTicks));
    InterlockedMax(BloodMade[texel],s.made);
}
)hlsl";
}
#define NMN_BLOOD_HLSL R"hlsl(
float BloodHash(float2 p) {return frac(sin(dot(p,float2(127.1,311.7)))*43758.547);}
float BloodNoise(float2 p) {
    const float2 i=floor(p),f=p-i,u=f*f*(3-2*f);
    return lerp(lerp(BloodHash(i),BloodHash(i+float2(1,0)),u.x),lerp(BloodHash(i+float2(0,1)),BloodHash(i+float2(1,1)),u.x),u.y);
}
float BloodMask(float2 at,float amount) {
    const float n=0.65*BloodNoise(at)+0.35*BloodNoise(at*2.3+19.7),edge=lerp(0.05,0.92,saturate(amount));
    return 1-smoothstep(edge-0.05,edge+0.05,n);
}
float3 BloodColour(float dried) {return lerp(float3(0.155,0.005,0.005),float3(0.050,0.014,0.009),saturate(dried));}
)hlsl"
