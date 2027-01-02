// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SurfaceShaders.h"
#include "GlossShaders.h"
#include "BloodShaders.h"
#include "PlantSunShaders.h"
#include "PlantBendShaders.h"
namespace NMN::Grass {
inline constexpr char PlantSource[]=R"hlsl(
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
cbuffer NMN_PlantDraw : register(b1) {uint Bin;uint FirstVertex;uint PlantIndex;uint PlantLod;float PlantAlpha;float PlantTextured;float2 PlantSpare;};
struct PlantVertex {float3 position;float3 normal;float3 color;float translucency;float branch;float flutter;float phase;float foliage;float2 surface;};
struct PlantInstance {float3 position;uint seed;uint windNow;uint windPrev;uint pressNow;uint pressPrev;float scale;uint dither;uint tint;float gust;uint shade;};
struct PlantInfo {float4 shape;float4 motion;float4 instance;float4 extra;uint4 ranges[6];float4 bloom;};
StructuredBuffer<PlantVertex> Vertices : register(t0);
StructuredBuffer<PlantInstance> Instances : register(t1);
StructuredBuffer<uint> Offsets : register(t2);
StructuredBuffer<PlantInfo> Plants : register(t3);
struct Varying {
    float4 position:SV_Position;
    float3 albedo:TEXCOORD0;
    float3 normal:TEXCOORD1;
    float3 relative:TEXCOORD2;
    float4 now:TEXCOORD3;
    float4 prev:TEXCOORD4;
    float4 surface:TEXCOORD5;
    nointerpolation float4 dither:TEXCOORD6;
};
float2 UnpackHalf2(uint v) {return float2(f16tof32(v),f16tof32(v>>16));}
static const float FOLD_FULL=1.45;
)hlsl" NMN_SURFACE_HLSL NMN_GLOSS_HLSL NMN_PLANT_SUN_HLSL NMN_BLOOD_HLSL NMN_PLANT_BEND_HLSL R"hlsl(
float4 UnpackTint(uint t) {
    const uint t8=t>>8,t16=t>>16,t24=t>>24;
    return float4((float)(t-(t8<<8))/127.5-1.0,(float)(t8-(t16<<8))/127.5-1.0,(float)(t16-(t24<<8))/255.0,(float)(t24-((t24>>7)<<7))/127.0);
}
uint Xor(uint a,uint b) {return (a|b)-(a&b);}
uint Hash(uint n) {n=Xor(n,n>>16);n*=0x7feb352du;n=Xor(n,n>>15);n*=0x846ca68bu;return Xor(n,n>>16);}
float Random(uint n) {return (Hash(n)>>8)*(1.0/16777216.0);}
float3 Rotate(float3 v,float3 axis,float angle) {float s,c;sincos(angle,s,c);return v*c+cross(axis,v)*s+axis*dot(axis,v)*(1-c);}
float3 HueShift(float3 c,float shift) {
    const float hi=max(max(c.r,c.g),c.b),lo=min(min(c.r,c.g),c.b),d=hi-lo;
    if(d<1e-5)return c;
    const float h=c.r>=hi?(c.g-c.b)/d:c.g>=hi?2+(c.b-c.r)/d:4+(c.r-c.g)/d;
    const float3 wave=abs(frac(h/6+shift+float3(0,2.0/3.0,1.0/3.0))*6-3);
    return lo+d*saturate(wave-1);
}
void Move(inout float3 p,inout float3 n,PlantVertex v,PlantInfo info,float scale,float2 B,float2 F,float t,float gust,float span,float phase,float rate) {
    const float squash=saturate(length(F)/FOLD_FULL)*clamp(info.bloom.z,0.0,0.95);
    const float response=saturate(info.bloom.y)*(1.0-squash);
    B*=response;gust*=response;
    if(info.bloom.z>0.0)F=0;
    t=t*rate+phase;
    const float bend=length(B);const float W=saturate(bend/1.3);
    const float2 d=bend>1e-5?B/bend:float2(1,0);
    const float g=min(gust,1.5);
    const float leaf=sin(6.2831853*(info.motion.w*t+v.phase))*(1+g)+0.6*g*sin(6.2831853*(2.3*info.motion.w*t+v.phase*1.7));
    const float shake=max(W,0.35*g)*leaf;
    p+=n*(info.motion.z*scale*v.flutter*shake*(Knee(abs(shake),1.0,1.75)/max(abs(shake),1e-4)));
    const float s=info.motion.y*scale*v.branch*Knee(W*(1+0.8*g),1.0,1.3)*sin(6.2831853*(0.35*info.motion.w*t+v.phase));
    p+=float3(d*s,0.3*s);
    const float fold=length(F);
    StemBend(p,n,d*(bend/max(info.motion.x,0.002)),F*(min(fold,info.shape.w)/max(fold,1e-6)),info.shape.x*scale,span);
    if(squash>0.0) {const float h=1.0-squash;p.z*=h;n=normalize(float3(n.xy,n.z/max(h,0.05)));}
}
Varying PlantVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID) {
    const PlantInstance copy=Instances[Offsets[Bin]+instance];
    const PlantVertex v=Vertices[FirstVertex+vertex];
    const PlantInfo info=Plants[PlantIndex];
    const float yaw=Random(copy.seed+11u)*6.2831853;
    const float scale=lerp(info.instance.x,info.instance.y,Random(copy.seed+12u))*copy.scale;
    const float lean=Random(copy.seed+13u)*6.2831853,tilt=Random(copy.seed+14u)*info.instance.z;
    float ys,yc;sincos(yaw,ys,yc);
    float3 p=scale*float3(v.position.x*yc-v.position.y*ys,v.position.x*ys+v.position.y*yc,v.position.z);
    float3 n=float3(v.normal.x*yc-v.normal.y*ys,v.normal.x*ys+v.normal.y*yc,v.normal.z);
    float ls,lc;sincos(lean,ls,lc);const float3 tiltAxis=float3(lc,ls,0);
    p=Rotate(p,tiltAxis,tilt);n=Rotate(n,tiltAxis,tilt);
    float3 now=p,normal=n;
    const float span=0.25+0.2*Random(copy.seed+18u);
    const float phase=Random(copy.seed+19u)*8.0/max(info.motion.w,0.5),rate=0.88+0.24*Random(copy.seed+20u);
    Move(now,normal,v,info,scale,UnpackHalf2(copy.windNow),UnpackHalf2(copy.pressNow),Time,copy.gust,span,phase,rate);
    const float3 relative=copy.position-Adjust.xyz+now;
    Varying o;
    o.position=mul(mul(float4(relative,1),View),Projection);
    o.normal=normal;o.relative=relative;o.surface=float4(v.surface,v.translucency,saturate(now.z/max(info.shape.x*scale,1e-3)));o.dither=float4(UnpackHalf2(copy.dither),0,0);
    o.now=o.prev=float4(0,0,0,1);
    [branch] if(Motion.y>0.5) {
        o.now=mul(float4(relative,1),ViewProjNow);
        float3 before=p,beforeNormal=n;
        Move(before,beforeNormal,v,info,scale,UnpackHalf2(copy.windPrev),UnpackHalf2(copy.pressPrev),PrevAdjust.w,copy.gust,span,phase,rate);
        o.prev=mul(float4(copy.position-PrevAdjust.xyz+before,1),ViewProjPrev);
    }
    float3 c=HueShift(v.color,(Random(copy.seed+15u)*2-1)*info.instance.w)*(1+(Random(copy.seed+16u)*2-1)*info.extra.x);
    const float4 tint=UnpackTint(copy.tint);const float2 patch=tint.xy;
    const float dry=saturate(0.25+0.32*patch.x)*v.foliage*Look.x;
    c=lerp(c,dot(c,float3(0.3,0.59,0.11))*float3(1.2,1.0,0.55),dry*0.5)*(1+0.07*patch.y*v.foliage*Look.x);
    c=lerp(c,float3(0.06,0.05,0.045),0.9*smoothstep(0.0,0.5,tint.z));
    o.albedo=pow(saturate(c),2.2);
    const float field=floor(saturate(tint.w)*127.0+0.5)*(1-step(0.002,tint.z)),level=floor(field*0.125);
    o.dither.z=level*(1.0/15.0);o.dither.w=1-(field-8*level)*(1.0/7.0);
    const float2 spot=float2(dot(v.position,float3(0.42,0.17,0.21)),dot(v.position,float3(-0.15,0.39,0.27)))+Random(copy.seed+17u)*60;
    o.albedo=lerp(o.albedo,BloodColour(1-o.dither.w),step(0.5,level)*(1-PlantTextured)*BloodMask(spot,o.dither.z));
    if(DebugLod>0.5)o.albedo=PlantLod<0.5?float3(0.9,0.2,0.9):PlantLod<1.5?float3(0.9,0.9,0.2):float3(0.2,0.9,0.9);
    return o;
}
#ifdef NMN_PLANT_TEXTURE
Texture2D<float4> PlantTexture : register(t5);
SamplerState PlantSampler : register(s1);
float3x3 PlantFrame(float3 n,float3 p,float2 uv) {
    const float3 dp1=ddx_coarse(p),dp2=ddy_coarse(p);
    const float2 duv1=ddx_coarse(uv),duv2=ddy_coarse(uv);
    const float3 dp2perp=cross(dp2,n),dp1perp=cross(n,dp1);
    const float3 t=dp2perp*duv1.x+dp1perp*duv2.x;
    const float3 b=dp2perp*duv1.y+dp1perp*duv2.y;
    const float invmax=rsqrt(max(max(dot(t,t),dot(b,b)),1e-20));
    return float3x3(t*invmax,b*invmax,n);
}
float4 CutTexel(Varying input,out float complex) {
    float texWidth,texHeight;PlantTexture.GetDimensions(texWidth,texHeight);
    const float3 mark=PlantTexture.Load(int3(0,int(texHeight)-1,0)).xyz*2-1;
    complex=abs(length(mark)-1)<0.03?1:0;
    const float2 uv=float2(input.surface.x,input.surface.y*lerp(1,0.5,complex));
    const float4 texel=PlantTexture.Sample(PlantSampler,uv);
    const float2 dx=ddx_coarse(uv)*float2(texWidth,texHeight),dy=ddy_coarse(uv)*float2(texWidth,texHeight);
    const float level=0.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1e-8));
    if(texel.a*(1+max(level,0)*0.25)<PlantAlpha)discard;
    return texel;
}
#endif
// Both passes must discard exactly the same samples at LOD transitions and alpha cutouts.
void PlantDither(Varying input) {
    const float n=frac(52.9829189*frac(dot(input.position.xy,float2(0.06711056,0.00583715))));
    if(n<input.dither.x||n>=input.dither.y)discard;
}
void PlantDepthPS(Varying input) {
    PlantDither(input);
#ifdef NMN_PLANT_TEXTURE
    float complex;CutTexel(input,complex);
#endif
}
struct Output {float4 color:SV_Target0;float2 motion:SV_Target1;};
Output PlantPS(Varying input,bool front:SV_IsFrontFace) {
    Output result;
    PlantDither(input);
#ifdef NMN_PLANT_TEXTURE
    float complex;const float4 texel=CutTexel(input,complex);
    const float4 mappedTexel=PlantTexture.Sample(PlantSampler,float2(input.surface.x,0.5+input.surface.y*0.5));
    const float3 mapped=mappedTexel.xyz*2-1;
#endif
    result.motion=Motion.y>0.5?float2(-0.5,0.5)*(input.now.xy/input.now.w-input.prev.xy/input.prev.w):float2(0,0);
    if(DebugLod>0.5) {result.color=float4(input.albedo,1);return result;}
    float3 face=normalize(input.normal);
    face*=dot(face,Camera.xyz-Adjust.xyz-input.relative)<0?-1:1;
    const float distance=length(input.relative);
#ifdef NMN_PLANT_TEXTURE
    face=complex>0.5?normalize(mul(mapped,PlantFrame(face,-input.relative,input.surface.xy))):face;
    SurfaceTerms s;s.tilt=float3(0,0,0);s.colour=1;s.through=1;
    float3 albedo=TextureColourStrength(input.albedo*texel.rgb);
    float shineMask=complex>0.5?mappedTexel.a:1;
    [branch] if(input.dither.z>0.03) {
        const float blood=BloodMask(input.surface.xy*11.0+input.dither.z*40.0,input.dither.z);
        albedo=lerp(albedo,BloodColour(1-input.dither.w)*(0.6+1.2*saturate(dot(texel.rgb,float3(0.3,0.59,0.11)))),blood);
        shineMask=lerp(shineMask,0.35+0.65*input.dither.w,blood);BloodFilm=blood*input.dither.w;
    }
    albedo*=WetShade(0);
#else
    const float strength=SurfaceSetup.x*saturate(2-2*distance/max(SurfaceSetup.y,1));
    const SurfaceTerms s=SurfaceAt(NMN_SurfaceAtlas.Sample(NMN_SurfaceSampler,input.surface.xy),input.relative,face,input.surface.xy,strength);
    const float3 albedo=ColourStrength(input.albedo*s.colour)*WetShade(0);
    const float shineMask=1;
#endif
    const float3 normal=normalize(lerp(float3(0,0,1),face,lerp(0.85,0.4,saturate(distance/max(LodDistances.y,1))))+s.tilt);
    face=normalize(face+s.tilt);
    const float direct=saturate((dot(normal,LightDirection.xyz)+0.25)/1.25);
    const float through=saturate(-dot(face,LightDirection.xyz))*input.surface.z*s.through;
    const float sun=PlantSun(input.relative,input.position.w);
    const float fieldShare=saturate(distance/max(Canopy.w,1));
    const float4 skyFacing=float4(lerp(face,normal,fieldShare),1);
    const float3 sky=max(float3(dot(AmbientLight[0],skyFacing),dot(AmbientLight[1],skyFacing),dot(AmbientLight[2],skyFacing)),0);
    const float hidden=Canopy.x*(1-input.surface.w)*(1-0.7*saturate(face.z))*(1-fieldShare);
    const float3 skyLight=sky*lerp(1,saturate(albedo*(1+input.surface.z)),hidden);
    const float3 passed=saturate(albedo*albedo/max(dot(albedo,float3(0.2126,0.7152,0.0722)),1e-3));
    float3 lit=albedo*(skyLight+Sunlight.rgb*(direct*sun))+passed*Sunlight.rgb*(through*sun);
#ifndef NMN_PLANT_TEXTURE
    lit*=Appearance.y;
#endif
    const float3 shineNormal=normalize(lerp(face,normal,fieldShare));
    lit+=Shine(shineNormal,normalize(Camera.xyz-Adjust.xyz-input.relative),GlossVariance(shineNormal),sun,1-0.7*(1-input.surface.w)*(1-fieldShare),shineMask,saturate(distance/max(LodDistances.y,1)));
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
