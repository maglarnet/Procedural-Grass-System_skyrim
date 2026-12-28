// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "SurfaceShaders.h"
#include "GlossShaders.h"
#include "BloodShaders.h"
namespace NMN::Grass {
inline constexpr char ShaderSource[]=R"hlsl(
struct Blade {float3 root;float heading;float height;float width;float lean;float phase;float anchorDistance;float edge;uint windNow;uint windPrev;uint tint;uint press;uint pressPrev;uint gustShade;};
StructuredBuffer<Blade> NMN_Blades : register(t0);
ByteAddressBuffer NMN_DrawStats : register(t1);
struct Species {float4 dims;float4 style;float4 form;float4 appearance;float4 extra;float4 rootGreen;float4 tipGreen;float4 rootDry;float4 tipDry;float4 head;float4 headGreen;float4 headDry;};
StructuredBuffer<Species> NMN_Species : register(t2);
cbuffer NMN_Frame : register(b0) {
    row_major float4x4 View; row_major float4x4 Projection;
    float4 Adjust; float Time; float Lod; float DebugLod; float DebugScale;
    float4 LodDistances; float4 Camera;
    float4 LightDirection; float4 Sunlight; float4 Ambient;
    float4 Fog; float4 FogNear; float4 FogFar;
    float4 Appearance; float4 Wind;
    float4 Shape;
    row_major float4x4 ViewProjNow;
    row_major float4x4 ViewProjPrev;
    float4 PrevAdjust;
    float4 Motion;
    float4 Look;
    float4 Form; float4 Variation;
    float4 RootGreen; float4 TipGreen; float4 RootDry; float4 TipDry;
    float4 SpeciesOnly[4];
    float4 SurfaceSetup;
    float4 SkyLight;
    float4 Canopy;
    float4 AmbientLight[3];
    float4 Gloss;
    float4 Rounding;
};
struct Varying {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    float3 normal:TEXCOORD1;
    nointerpolation float3 tint:TEXCOORD2;
    nointerpolation uint species:TEXCOORD6;
    float3 relative:TEXCOORD3;
    float4 now:TEXCOORD4;
    float4 prev:TEXCOORD5;
};
struct Surface {float3 position;float3 normal;};
static const float TipLimit=2.3;
static float4 BladeForm;static float BladeCurvatureVariation,BladeCurvature;
static float4 BladeHead;
static float BladeCut;
float Level(float s) {return BladeHead.w>0.5?1-pow(saturate(1-s),1.6):s;}
float2 UnpackHalf2(uint v) {return float2(f16tof32(v),f16tof32(v>>16));}
float4 UnpackTint(uint t) {
    const uint t8=t>>8,t16=t>>16,t24=t>>24;
    return float4((float)(t-(t8<<8))/127.5-1.0,(float)(t8-(t16<<8))/127.5-1.0,(float)(t16-(t24<<8))/255.0,(float)(t24-((t24>>7)<<7))/127.0);
}
float Turn(float tip,float u) {u*=BladeCut;return tip*u*((1-BladeForm.x)+BladeForm.x*u);}
float3 ArcPoint(float2 direction,float tip,uint k,uint n) {
    float3 p=0;
    [branch] if(BladeHead.w>0.5) {
        [loop] for(uint j=0;j<k;++j) {
            const float below=Level((float)j/n),above=Level((j+1.0)/n);
            float s,c;sincos(Turn(tip,(below+above)*0.5),s,c);p+=float3(direction*s,c)*(above-below);
        }
    } else {
        const float step=1.0/n;
        [unroll(6)] for(uint j=0;j<6;++j) {
            if(j>=k)break;
            float s,c;sincos(Turn(tip,(j+0.5)*step),s,c);p+=float3(direction*s,c);
        }
        p*=step;
    }
    return p;
}
Surface BladeSurface(Blade blade,uint k,uint n,float side,float2 bend,float2 across) {
    float tip=length(bend);
    const float2 direction=tip>1e-5?bend/tip:float2(across.y,-across.x);
    tip=min(tip,TipLimit);
    const float scale=DebugLod>0.5?max(DebugScale,1):1;
    const float t=Level((float)k/n);
    const float3 p=ArcPoint(direction,tip,k,n)*blade.height;
    float s,c;sincos(Turn(tip,t),s,c);
    const float3 tangent=float3(direction*s,c);
    float3 w=float3(across,0);w-=dot(w,tangent)*tangent;
    const float wl=length(w);w=wl>1e-3?w/wl:float3(-direction.y,direction.x,0);
    [branch] if(BladeForm.w>0&&Shape.y<0.5) {
        const float turn=BladeForm.w*t*BladeCut*(0.5+frac(blade.phase*1.618))*(frac(blade.phase*0.159)<0.5?-1:1);
        float ts,tc;sincos(turn,ts,tc);w=w*tc+cross(tangent,w)*ts;
    }
    const float whole=saturate(t*BladeCut);
    float width=(1-(1-BladeForm.z)*pow(whole,BladeForm.y))*(0.9+0.2*whole)*blade.width*scale;
    float round=0.45*Rounding.x;
    [branch] if(BladeHead.w>0.5) {
        const float stem=blade.width*scale*BladeHead.z*(1-0.3*t);
        if(t<=BladeHead.x)width=stem;
        else {
            const float h=saturate((t-BladeHead.x)/max(1-BladeHead.x,1e-3));
            width=max(blade.width*scale*BladeHead.y*pow(saturate(sin(3.14159265*h)),0.7),stem*(1-h));
            round=0.85*Rounding.x;
        }
    }
    Surface o;
    o.position=float3(p.xy,p.z*scale)+w*side*width;
    o.normal=normalize(normalize(cross(w,tangent))+side*round*w);
    return o;
}
float3 Fold(float3 v,float2 fold) {
    const float angle=length(fold);
    if(angle<1e-4)return v;
    const float2 d=fold/angle;const float3 k=float3(-d.y,d.x,0);
    float s,c;sincos(angle,s,c);
    return v*c+cross(k,v)*s+k*dot(k,v)*(1-c);
}
float2 LeanAndPress(float2 press,float2 wind) {
    const float2 tilt=press+wind*Motion.z;
    const float angle=length(tilt);
    return angle>1.45?tilt*(1.45/angle):tilt;
}
float2 Kink(Blade blade,float2 press) {
    return float2((0.10+0.15*frac(blade.phase*0.7071+0.13))*blade.height,1-0.65*saturate(length(press)*2.5*Rounding.y));
}
float3 KinkFold(float3 v,float2 fold,float2 kink) {
    const float3 pivot=float3(0,0,kink.x);
    const float3 above=pivot+Fold(v-pivot,fold*(1-kink.y));
    return Fold(lerp(v,above,step(kink.x,v.z)),fold*kink.y);
}
float3 KinkNormal(float3 n,float3 v,float2 fold,float2 kink) {return Fold(n,fold*lerp(kink.y,1,step(kink.x,v.z)));}
Surface MorphSurface(Blade blade,uint k,uint n,float side,uint coarse,float blend,float2 bend,float2 across) {
    Surface full=BladeSurface(blade,k,n,side,bend,across);
    if(blend<=0)return full;
    const float t=(float)k/n;
    const uint interval=(uint)min(floor(t*coarse),(float)coarse-1);
    const Surface a=BladeSurface(blade,interval,coarse,side,bend,across);
    const Surface b=BladeSurface(blade,interval+1,coarse,side,bend,across);
    const float f=t*coarse-interval;
    full.position=lerp(full.position,lerp(a.position,b.position,f),blend);
    full.normal=lerp(full.normal,lerp(a.normal,b.normal,f),blend);
    return full;
}
float2 Bend(Blade blade,float2 heading,float2 wind,float clock) {
    float ratio=0;
    if(blade.height>1e-4) {
        const float edgeLean=1+0.6*(1-blade.edge);
        ratio=max(0.575+(blade.lean/blade.height/edgeLean-0.575)*2*BladeCurvatureVariation,0)*edgeLean;
    }
    const float2 rest=heading*ratio*(0.6+1.6*clamp(BladeCurvature,0,2));
    const float strength=length(wind);
    const float2 along=strength>1e-4?wind/strength:dot(Wind.xy,Wind.xy)>1e-6?normalize(Wind.xy):heading;
    const float2 aside=float2(-along.y,along.x);
    const float rate=1+0.35*frac(blade.phase*0.618);
    const float f1=sin(clock*3.0*rate+blade.phase),f2=sin(clock*7.3*rate+blade.phase*1.7);
    const float gust=min(f16tof32(blade.gustShade),2.0);
    const float amount=Motion.x*(0.3+strength+0.5*Wind.z)*(1+0.8*gust);
    const float shiver=Motion.x*gust*0.45*sin(clock*16.0*rate+blade.phase*2.3);
    return rest+wind+amount*(along*(0.7*f1+0.3*f2)+aside*(0.35*f2))+shiver*(0.5*along+aside);
}
)hlsl"
NMN_SURFACE_HLSL
NMN_GLOSS_HLSL
NMN_BLOOD_HLSL
R"hlsl(Varying VSMain(uint vertex:SV_VertexID,uint instance:SV_InstanceID) {
    uint instanceOffset=Lod>0.5?NMN_DrawStats.Load(0):0;
    if(Lod>1.5)instanceOffset+=NMN_DrawStats.Load(4);
    if(Lod>2.5)instanceOffset+=NMN_DrawStats.Load(8);
    Blade blade=NMN_Blades[instance+instanceOffset];
    const float cutIndex=floor(blade.edge*(1.0/512.0));blade.edge-=512.0*cutIndex;BladeCut=1.0-cutIndex/127.0;
    const float speciesIndex=min(floor(blade.edge*0.5),255.0);blade.edge-=2.0*speciesIndex;const uint species=(uint)speciesIndex;
    const Species sp=NMN_Species[species];
    BladeForm=sp.form;BladeCurvatureVariation=sp.style.z;BladeCurvature=sp.style.y;
    const float headed=1-step(sp.head.w,frac(blade.phase*2.7182818+0.31));
    BladeHead=float4(sp.head.xyz,headed*step(Lod,1.5)*step(0.999,BladeCut));
    const uint segments=Motion.w>0.5?3:Lod<0.5?6:Lod<2.5?3:2;
    if(Motion.w>0.5)blade.width=max(blade.width,Look.w);
    const uint triangleCorners[6]={0,1,2,2,1,3};
    const uint corner=triangleCorners[vertex%6];
    const uint k=vertex/6+corner/2;
    const float side=(corner&1)?1:-1;
    const float2 heading=float2(cos(blade.heading),sin(blade.heading));
    float2 across=float2(-heading.y,heading.x);
    if(Shape.y>0.5) {
        const float2 toCamera=normalize(Camera.xy-blade.root.xy+float2(1e-4,0));
        across=float2(-toCamera.y,toCamera.x);
    }
    const float d=blade.anchorDistance>=0?blade.anchorDistance:length(blade.root.xy-Camera.xy);
    const float boundary=Lod<0.5?LodDistances.x:Lod<1.5?LodDistances.y:Shape.z;
    float transitionStart=boundary*(1-LodDistances.w);
    if(Lod>0.5)transitionStart=max(transitionStart,LodDistances.x);
    const float blend=Lod<1.5?smoothstep(transitionStart,boundary,d):
        Lod<2.5&&Shape.z>LodDistances.y&&Shape.z<LodDistances.z?smoothstep(transitionStart,boundary,d):0;
    const uint coarse=Lod<1.5?3:2;
    const float2 windNow=Motion.w>0.5?float2(0,0):UnpackHalf2(blade.windNow);
    Surface surface=MorphSurface(blade,k,segments,side,coarse,blend,Bend(blade,heading,windNow,Time),across);
    const float2 pressed=UnpackHalf2(blade.press),pressNow=LeanAndPress(pressed,windNow),kink=Kink(blade,pressed);
    surface.normal=KinkNormal(surface.normal,surface.position,pressNow,kink);surface.position=KinkFold(surface.position,pressNow,kink);
    const float3 relative=blade.root-Adjust.xyz+surface.position;
    Varying o;
    o.position=mul(mul(float4(relative,1),View),Projection);
    o.uv=float2(side,Level((float)k/segments)*BladeCut);o.normal=surface.normal;
    o.relative=relative;
    o.now=mul(float4(relative,1),ViewProjNow);o.prev=o.now;
    [branch] if(Motion.y>0.5) {
        float3 position=surface.position;
        [branch] if(Lod<1.5) {
            const float2 pressedPrev=UnpackHalf2(blade.pressPrev);
            position=KinkFold(MorphSurface(blade,k,segments,side,coarse,blend,Bend(blade,heading,UnpackHalf2(blade.windPrev),PrevAdjust.w),across).position,LeanAndPress(pressedPrev,UnpackHalf2(blade.windPrev)),Kink(blade,pressedPrev));
        }
        o.prev=mul(float4(blade.root-PrevAdjust.xyz+position,1),ViewProjPrev);
    }
    const float variation=0.5+0.5*sin(blade.phase*2.17+sin(dot(blade.root.xy,float2(0.0011,0.0017))));
    const float4 tint=UnpackTint(blade.tint);const float2 patch=tint.xy;
    o.tint.x=saturate(sp.appearance.x+sp.appearance.w*0.32*patch.x+(variation-0.5)*0.24*sp.style.w);
    o.tint.y=(1+0.16*(variation-0.5)*sp.style.w)*(1+sp.appearance.w*0.07*patch.y);
    o.tint.z=saturate(f16tof32(blade.gustShade)*1.2+max(length(UnpackHalf2(blade.windNow))-0.9,0.0)*0.3)*Look.z;
    const float burnt=smoothstep(0.0,0.5,tint.z);
    o.tint.x=lerp(o.tint.x,1.0,burnt);o.tint.y*=1.0-0.85*burnt;o.tint.z=max(o.tint.z,0.6*burnt);
    if(blade.tint>=0x80000000u)o.tint=float3(-1,1,0);
    const uint tipShade=blade.gustShade>>24,rootShade=(blade.gustShade>>16)-(tipShade<<8);
    o.species=species+(uint)((1-step(0.002,tint.z))*256)+((uint)(saturate(tint.w)*127.0+0.5)<<9)+(rootShade<<16)+(tipShade<<24);
    o.tint.y+=2*(floor(saturate(blade.height/max(0.5*(sp.dims.x+sp.dims.y),1)*0.5)*15+0.5)+16*(floor((1-BladeCut)*15+0.5)+16*headed*step(0.999,BladeCut)));
    return o;
}
struct Output {float4 color:SV_Target0;float2 motion:SV_Target1;};
Output PSMain(Varying input,bool front:SV_IsFrontFace) {
    Output result;
    result.motion=Motion.y>0.5?float2(-0.5,0.5)*(input.now.xy/input.now.w-input.prev.xy/input.prev.w):float2(0,0);
    if(input.tint.x<-0.5) {result.color=float4(1,0.08,0.04,1);return result;}
    if(DebugLod>0.5) {result.color=float4(Lod<0.5?float3(0.15,0.8,0.2):Lod<1.5?float3(0.85,0.65,0.1):Lod<2.5?float3(0.2,0.45,0.95):float3(0.7,0.3,0.8),1);return result;}
    const float dry=input.tint.x;
    const Species sp=NMN_Species[input.species&255u];
    const float steps=floor(input.tint.y*0.5);
    const float brightness=input.tint.y-2*steps;
    const float cutCode=floor(steps*(1.0/16.0)),headed=step(15.5,cutCode),cutStep=cutCode-16*headed;
    const float meanLength=0.5*(sp.dims.x+sp.dims.y);
    const float bladeLength=(steps-16*cutCode)*(2.0/15.0)*meanLength;
    const float shown=max(1-cutStep*(1.0/15.0),0.05);
    const float up=saturate(input.uv.y/shown);
    const float3 tip=lerp(sp.tipGreen.rgb,sp.tipDry.rgb,dry);
    const float3 root=lerp(lerp(sp.rootGreen.rgb,sp.rootDry.rgb,dry),tip,saturate(Shape.w));
    float3 color=lerp(root,tip,up);
    color=lerp(color,lerp(sp.headGreen.rgb,sp.headDry.rgb,dry),headed*saturate((input.uv.y-sp.head.x)/0.04));
    const float rib=1-0.12*exp2(-abs(input.uv.x)*12);
    color*=rib*brightness*lerp(1-sp.appearance.y,1,sqrt(up));
    color=lerp(color,lerp(color,dot(color,float3(0.3,0.59,0.11)).xxx,0.4)*1.35,input.tint.z);
    const float markBits=(float)((input.species>>9)-((input.species>>16)<<7)),unburnt=(float)((input.species>>8)-((input.species>>9)<<1));
    float blood=0,fresh=0;
    [branch] if(unburnt*markBits>7.5) {
        const float level=floor(markBits*0.125),own=floor(frac(dry*71.3+brightness*37.7)*97.0);
        fresh=1-(markBits-8*level)*(1.0/7.0);
        blood=BloodMask(float2(input.uv.x*0.8+own*3.0,input.uv.y*bladeLength*0.3+own*7.0),level*(1.0/15.0)*(0.55+0.6*up));
        color=lerp(color,BloodColour(1-fresh),blood);BloodFilm=blood*fresh;
    }
    color*=WetShade(dry);
    float3 face=normalize(input.normal)*(front?-1:1);
    const float distance=length(input.relative);
    float3 tilt=0;float kept=1;
#if NMN_SURFACE
    {
        const float inHead=headed*step(sp.head.x,input.uv.y);
        const float tile=headed<0.5?1:inHead>0.5?2:3;
        const float v=headed<0.5?input.uv.y:inHead>0.5?(input.uv.y-sp.head.x)/max(1-sp.head.x,1e-3):input.uv.y/max(sp.head.x,1e-3);
        const float2 frame=float2(input.uv.x*0.5+0.5,input.uv.y);
        const float strength=SurfaceSetup.x*saturate(2-2*distance/max(SurfaceSetup.y,1));
        const SurfaceTerms s=SurfaceAt(NMN_SurfaceAtlas.Sample(NMN_SurfaceSampler,SurfaceUV(tile,float2(frame.x,v))),input.relative,face,frame,strength);
        tilt=s.tilt;color*=s.colour;kept=s.through;
    }
#endif
    color=ColourStrength(color);
    const float along=input.uv.y*bladeLength;
    const float3 lit3=normalize(face+tilt);
    const float3 normal=normalize(lerp(float3(0,0,1),face,lerp(0.55,0.3,saturate(distance/max(LodDistances.y,1))))+tilt);
    face=lit3;
    const float fieldShare=saturate(distance/max(Canopy.w,1));
    const float4 skyFacing=float4(lerp(lit3,normal,fieldShare),1);
    float3 sky=max(float3(dot(AmbientLight[0],skyFacing),dot(AmbientLight[1],skyFacing),dot(AmbientLight[2],skyFacing)),0);
    sky*=1-(front?Canopy.y*(1-0.5*input.uv.x*input.uv.x):0)*(1-fieldShare);
    const float deep=1-saturate(along/max(0.8*meanLength*shown,1));
    const float hidden=Canopy.x*deep*(1-0.7*saturate(lit3.z))*(1-fieldShare);
    const float3 skyLight=sky*lerp(1,saturate(color*(1+sp.appearance.z)),hidden);
    const float direct=saturate((dot(normal,LightDirection.xyz)+0.25)/1.25);
    const float through=saturate(-dot(face,LightDirection.xyz))*sp.appearance.z*kept*(1-0.8*blood);
    const float3 passed=saturate(color*color/max(dot(color,float3(0.2126,0.7152,0.0722)),1e-3));
    const float3 view=normalize(Camera.xyz-Adjust.xyz-input.relative);
    const float sheen=pow(saturate(dot(face,normalize(LightDirection.xyz+view))),18)*sp.extra.x*(1-0.6*dry)*saturate(up*3);
    const uint tipShade=input.species>>24,rootShade=(input.species>>16)-(tipShade<<8);
    const float sun=lerp((float)rootShade,(float)tipShade,saturate(input.uv.y))*(1.0/255.0);
    float3 lit=color*(skyLight+Sunlight.rgb*(direct*sun))+passed*Sunlight.rgb*(through*sun)+Sunlight.rgb*(sheen*sun*0.25);
    lit*=Appearance.y;
    const float3 shineNormal=normalize(lerp(lit3,normal,fieldShare));
    lit+=Shine(shineNormal,view,GlossVariance(shineNormal),sun,1-0.8*deep*(1-fieldShare),saturate(up*3)*(1-0.65*blood*(1-fresh)),saturate(distance/max(LodDistances.y,1)));
    const float ember=markBits*(1-unburnt)/127.0;
    lit+=float3(1.0,0.32,0.06)*(ember*ember*2.5*saturate(input.uv.y*1.6-0.5));
    if(FogNear.w>0) {
        const float f=saturate((input.position.w-Fog.x)/max(Fog.y-Fog.x,1));
        const float amount=min(pow(max(f,1e-5),max(Fog.z,0.01)),Fog.w)*FogNear.w;
        lit=lerp(lit,lerp(FogNear.rgb,FogFar.rgb,amount),amount)*FogFar.w;
    }
    result.color=float4(lit,Lod>2.5&&Wind.w>0?saturate(Wind.w):1);
    return result;
}
)hlsl";
}
