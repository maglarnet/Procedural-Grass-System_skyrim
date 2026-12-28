// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GlossShaders.h"
#include "BloodShaders.h"
#include "PlantSunShaders.h"
#include "PlantBendShaders.h"
namespace NMN::Grass {
inline constexpr char MeshPlantSource[]=R"hlsl(
cbuffer NMN_Frame : register(b0) {
    row_major float4x4 View; row_major float4x4 Projection;
    float4 Adjust; float Time; float Lod; float DebugLod; float DebugScale;
    float4 LodDistances; float4 Camera;
    float4 LightDirection; float4 Sunlight; float4 Ambient;
    float4 Fog; float4 FogNear; float4 FogFar;
    float4 Appearance; float4 Wind;
    float4 Shape;
    row_major float4x4 ViewProjNow; row_major float4x4 ViewProjPrev;
    float4 PrevAdjust; float4 Motion; float4 Look;
    float4 GrassOnly[10];
    float4 SurfaceSetup;
    float4 SkyLight;
    float4 Canopy;
    float4 AmbientLight[3];
    float4 Gloss;
    float4 Rounding;
};
cbuffer NMN_MeshDraw : register(b1) {float4 LocalX;float4 LocalY;float4 LocalZ;float4 MeshInfo;float4 MeshMore;};
)hlsl" NMN_GLOSS_HLSL NMN_PLANT_SUN_HLSL NMN_BLOOD_HLSL NMN_PLANT_BEND_HLSL R"hlsl(
Texture2D<float4> MeshDiffuse : register(t5);
SamplerState MeshSampler : register(s1);
struct MeshIn {
    float3 position:POSITION;float2 uv:TEXCOORD0;float4 normal:NORMAL;float4 color:COLOR;
    float4 place:INSTANCE0;
    float4 look:INSTANCE1;
    uint4 motion:INSTANCE2;
    uint4 light:INSTANCE3;
};
struct MeshVarying {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    float3 normal:TEXCOORD1;
    float3 relative:TEXCOORD2;
    float4 now:TEXCOORD3;
    float4 prev:TEXCOORD4;
    float4 tint:TEXCOORD5;
};
float3 Placed(float3 local,float scale,float yaw) {
    float s,c;sincos(yaw,s,c);
    return scale*float3(local.x*c-local.y*s,local.x*s+local.y*c,local.z);
}
float2 UnpackHalf2(uint v) {return float2(f16tof32(v),f16tof32(v>>16));}
float3 Rotate(float3 v,float3 axis,float angle) {float s,c;sincos(angle,s,c);return v*c+cross(axis,v)*s+axis*dot(axis,v)*(1-c);}
void MeshMove(inout float3 p,inout float3 n,float height,float2 B,float2 F,float wave,float span) {
    const float fold=length(F);
    StemBend(p,n,B*((0.85+0.15*wave)/max(MeshMore.z,0.05)),F*(min(fold,1.2)/max(fold,1e-6)),max(height,1),span);
}
MeshVarying MeshVS(MeshIn v) {
    const float4 p4=float4(v.position,1);
    const float3 local=float3(dot(LocalX,p4),dot(LocalY,p4),dot(LocalZ,p4));
    const float3 n0=v.normal.xyz*2-1;
    const float3 nl=normalize(float3(dot(LocalX.xyz,n0),dot(LocalY.xyz,n0),dot(LocalZ.xyz,n0))+float3(0,0,1e-4));
    const float scale=v.look.x*v.look.w;
    const float3 p=Placed(local,scale,v.place.w);
    float s,c;sincos(v.place.w,s,c);
    const float3 n=MeshInfo.z>0.5?float3(nl.x*c-nl.y*s,nl.x*s+nl.y*c,nl.z):float3(0,0,1);
    const float height=MeshInfo.x*scale;
    const float wave=sin(6.2831853*(Time*100.0/max(MeshMore.x,1)+v.look.z));
    float3 now=p,normal=n;
    const float span=0.25+0.2*frac(v.look.z*7.31);
    MeshMove(now,normal,height,UnpackHalf2(v.motion.x),UnpackHalf2(v.motion.z),wave,span);
    const float3 relative=v.place.xyz+now-Adjust.xyz;
    MeshVarying o;
    o.position=mul(mul(float4(relative,1),View),Projection);
    o.uv=v.uv;o.normal=normal;o.relative=relative;
    o.now=mul(float4(relative,1),ViewProjNow);o.prev=o.now;
    [branch] if(Motion.y>0.5) {
        float3 before=p,beforeNormal=n;
        MeshMove(before,beforeNormal,height,UnpackHalf2(v.motion.y),UnpackHalf2(v.motion.w),wave,span);
        o.prev=mul(float4(v.place.xyz+before-PrevAdjust.xyz,1),ViewProjPrev);
    }
    o.tint=float4(v.look.y*(MeshInfo.w>0.5?v.color.rgb:float3(1,1,1)),(float)v.light.y);
    return o;
}
struct MeshOutput {float4 color:SV_Target0;float2 motion:SV_Target1;};
float3x3 TangentFrame(float3 n,float3 p,float2 uv) {
    const float3 dp1=ddx_coarse(p),dp2=ddy_coarse(p);
    const float2 duv1=ddx_coarse(uv),duv2=ddy_coarse(uv);
    const float3 dp2perp=cross(dp2,n),dp1perp=cross(n,dp1);
    const float3 t=dp2perp*duv1.x+dp1perp*duv2.x;
    const float3 b=dp2perp*duv1.y+dp1perp*duv2.y;
    const float invmax=rsqrt(max(max(dot(t,t),dot(b,b)),1e-20));
    return float3x3(t*invmax,b*invmax,n);
}
MeshOutput MeshPS(MeshVarying input) {
    float width,height;MeshDiffuse.GetDimensions(width,height);
    const float3 mark=MeshDiffuse.Load(int3(0,int(height)-1,0)).xyz*2-1;
    const float complex=abs(length(mark)-1)<0.03?1:0;
    const float4 texel=MeshDiffuse.Sample(MeshSampler,float2(input.uv.x,input.uv.y*lerp(1,0.5,complex)));
    const float4 mappedTexel=MeshDiffuse.Sample(MeshSampler,float2(input.uv.x,0.5+input.uv.y*0.5));
    const float3 mapped=mappedTexel.xyz*2-1;
    if(texel.a<MeshInfo.y)discard;
    MeshOutput result;
    result.motion=Motion.y>0.5?float2(-0.5,0.5)*(input.now.xy/input.now.w-input.prev.xy/input.prev.w):float2(0,0);
    float3 face=normalize(input.normal);
    face*=dot(face,Camera.xyz-Adjust.xyz-input.relative)<0?-1:1;
    const float3 bent=normalize(mul(mapped,TangentFrame(face,-input.relative,input.uv)));
    face=complex>0.5?bent:face;
    const float distance=length(input.relative);
    float3 albedo=TextureColourStrength(saturate(texel.rgb*input.tint.rgb));float shineMask=complex>0.5?mappedTexel.a:1;
    const float field=floor(input.tint.w+0.5);
    [branch] if(field>7.5) {
        const float level=floor(field*0.125),fresh=1-(field-8*level)*(1.0/7.0);
        const float blood=BloodMask(input.uv*11.0+level*2.7,level*(1.0/15.0));
        albedo=lerp(albedo,BloodColour(1-fresh)*(0.6+1.2*saturate(dot(texel.rgb,float3(0.3,0.59,0.11)))),blood);
        shineMask=lerp(shineMask,0.35+0.65*fresh,blood);BloodFilm=blood*fresh;
    }
    albedo*=WetShade(0);
    const float3 normal=normalize(lerp(float3(0,0,1),face,lerp(0.7,0.4,saturate(distance/max(LodDistances.y,1)))));
    const float sun=PlantSun(input.relative,input.position.w);
    const float direct=saturate((dot(normal,LightDirection.xyz)+0.25)/1.25)*sun;
    const float4 skyFacing=float4(face,1);
    const float3 sky=max(float3(dot(AmbientLight[0],skyFacing),dot(AmbientLight[1],skyFacing),dot(AmbientLight[2],skyFacing)),0);
    float3 lit=albedo*(sky+Sunlight.rgb*direct);
    const float distant=saturate(distance/max(LodDistances.y,1));
    const float3 shineNormal=normalize(lerp(face,normal,distant));
    lit+=Shine(shineNormal,normalize(Camera.xyz-Adjust.xyz-input.relative),GlossVariance(shineNormal),sun,1,shineMask,distant);
    if(FogNear.w>0) {
        const float f=saturate((input.position.w-Fog.x)/max(Fog.y-Fog.x,1));
        const float amount=min(pow(max(f,1e-5),max(Fog.z,0.01)),Fog.w)*FogNear.w;
        lit=lerp(lit,lerp(FogNear.rgb,FogFar.rgb,amount),amount)*FogFar.w;
    }
    result.color=float4(lit,1);
    return result;
}
)hlsl";
}
