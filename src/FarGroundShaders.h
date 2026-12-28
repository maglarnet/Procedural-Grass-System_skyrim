// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GlossShaders.h"
namespace NMN::Grass {
inline constexpr char GroundSource[]=R"hlsl(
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
    float4 Form; float4 Variation;
    float4 RootGreen; float4 TipGreen; float4 RootDry; float4 TipDry;
    float4 FrameUnused[7];
    float4 AmbientLight[3];
    float4 Gloss;
    float4 Rounding;
};
)hlsl" NMN_GLOSS_HLSL R"hlsl(
cbuffer NMN_Ground : register(b1) {
    row_major float4x4 InverseViewProjection;
    float4 Map;
    float4 Range;
    float4 Screen;
    float4 Grass;
    float4 WindA;
    float4 WindB;
    float4 FrontsA;
    float4 FrontsB;
    float4 Paint;
    float4 Port;
    float4 Tufts;
    float4 TuftSize;
};
Texture2D<float> SceneDepth : register(t0);
Texture2D<float2> GroundMap : register(t1);
Texture2D<uint> MixMap : register(t2);
struct GroundSpecies {float4 rootGreen;float4 tipGreen;float4 rootDry;float4 tipDry;};
StructuredBuffer<uint2> GroundMixes : register(t3);
StructuredBuffer<GroundSpecies> GroundSpeciesRows : register(t4);
SamplerState Linear : register(s0);
float4 GroundVS(uint id:SV_VertexID):SV_Position {
    const float2 p=float2((id<<1)&2,id&2);
    return float4(p*float2(2,-2)+float2(-1,1),0,1);
}
uint Xor(uint a,uint b) {return (a|b)-(a&b);}
uint Hash(uint n) { n=Xor(n,n>>16); n*=0x7feb352du; n=Xor(n,n>>15); n*=0x846ca68bu; return Xor(n,n>>16); }
float Lattice2(int x,int y,uint seed) {return (float)(Hash(Xor(Xor((uint)x*0x8da6b343u,(uint)y*0xd8163841u),seed))>>8)*(2.0/16777216.0)-1.0;}
float Fade5(float t) {return t*t*t*(t*(t*6.0-15.0)+10.0);}
float Lattice(int x,int y,int z,uint seed) {return (float)(Hash(Xor(Xor(Xor((uint)x*0x8da6b343u,(uint)y*0xd8163841u),(uint)z*0xcb1ab31fu),seed))>>8)*(2.0/16777216.0)-1.0;}
float ValueNoise(float x,float y,float z,uint seed) {
    const float fx=floor(x),fy=floor(y),fz=floor(z);const int ix=(int)fx,iy=(int)fy,iz=(int)fz;
    const float ux=Fade5(x-fx),uy=Fade5(y-fy),uz=Fade5(z-fz);
    const float x00=lerp(Lattice(ix,iy,iz,seed),Lattice(ix+1,iy,iz,seed),ux),x10=lerp(Lattice(ix,iy+1,iz,seed),Lattice(ix+1,iy+1,iz,seed),ux);
    const float x01=lerp(Lattice(ix,iy,iz+1,seed),Lattice(ix+1,iy,iz+1,seed),ux),x11=lerp(Lattice(ix,iy+1,iz+1,seed),Lattice(ix+1,iy+1,iz+1,seed),ux);
    return lerp(lerp(x00,x10,uy),lerp(x01,x11,uy),uz);
}
static const uint FrontSeed=7u*5u+3u;
float FrontSet(float2 q,float2 dir,float time,uint seed) {
    const float along=dot(q,dir)*FrontsB.z,across=dot(q,float2(-dir.y,dir.x))*FrontsB.w;
    const float n=ValueNoise(along,across,time,seed)*0.75+ValueNoise(along*2.1+5.3,across*1.7+1.9,time*1.6+0.7,seed+1u)*0.25;
    const float s=saturate(n*1.6+0.15);
    return s*s;
}
float GustFront(float2 q,float time) {
    float f=0;
    [branch] if(FrontsB.y>0) {
        f=FrontSet(q,FrontsA.xy,time,FrontSeed);
        [branch] if(FrontsB.x>0.001)f=lerp(f,FrontSet(q,FrontsA.zw,time,FrontSeed+7u),FrontsB.x);
    }
    return f*FrontsB.y;
}
float Noise2(float2 p,uint seed) {
    const float2 i=floor(p),f=p-i,u=f*f*(3-2*f);const int x=(int)i.x,y=(int)i.y;
    return lerp(lerp(Lattice2(x,y,seed),Lattice2(x+1,y,seed),u.x),lerp(Lattice2(x,y+1,seed),Lattice2(x+1,y+1,seed),u.x),u.y);
}
float3 Noise2Slope(float2 p,uint seed) {
    const float2 i=floor(p),f=p-i,u=f*f*(3-2*f),du=6*f*(1-f);const int x=(int)i.x,y=(int)i.y;
    const float a=Lattice2(x,y,seed),b=Lattice2(x+1,y,seed),c=Lattice2(x,y+1,seed),d=Lattice2(x+1,y+1,seed);
    return float3(lerp(lerp(a,b,u.x),lerp(c,d,u.x),u.y),du.x*lerp(b-a,d-c,u.y),du.y*lerp(c-a,d-b,u.x));
}
float Unit(uint n) {return (float)(Hash(n)>>8)*(1.0/16777216.0);}
float PatchUnit(float2 p) {
    const float wx=0.7*Noise2(p*0.9,0x6A09E667u)+0.3*Noise2(p*2.3+float2(7.1,3.7),0xBB67AE85u);
    const float wy=0.7*Noise2(p*0.9+float2(5.3,1.9),0x3C6EF372u)+0.3*Noise2(p*2.3+float2(2.9,8.3),0xA54FF53Au);
    const float2 q=p+0.55*float2(wx,wy);
    const float2 c=floor(q);float best=1e30;uint chosen=0;
    [unroll] for(int dy=-1;dy<=1;++dy)[unroll] for(int dx=-1;dx<=1;++dx) {
        const int gx=(int)c.x+dx,gy=(int)c.y+dy;
        const uint h=Hash(Xor((uint)gx*0x9E3779B1u,Hash((uint)gy+0x632BE5ABu)));
        const float fx=gx+0.5+0.8*(Unit(Xor(h,0x1B873593u))-0.5),fy=gy+0.5+0.8*(Unit(Xor(h,0xCC9E2D51u))-0.5);
        const float d=(fx-q.x)*(fx-q.x)+(fy-q.y)*(fy-q.y);
        chosen=d<best?h:chosen;best=min(best,d);
    }
    return Unit(Xor(chosen,0x510E527Fu));
}
uint PickSpecies(uint mix,float u) {
    const uint2 head=GroundMixes[mix];
    u*=asfloat(GroundMixes[head.x+head.y-1].y);
    uint i=0;
    [unroll] for(uint s=128;s>0;s>>=1)i+=i+s<head.y&&u>=asfloat(GroundMixes[head.x+i+s-1].y)?s:0;
    return GroundMixes[head.x+i].x;
}
GroundSpecies SpeciesPaint(uint mix,float u) {return GroundSpeciesRows[mix>0?PickSpecies(mix,u):0];}
GroundSpecies MixPaint(GroundSpecies a,GroundSpecies b,float w) {
    GroundSpecies o;o.rootGreen=lerp(a.rootGreen,b.rootGreen,w);o.tipGreen=lerp(a.tipGreen,b.tipGreen,w);
    o.rootDry=lerp(a.rootDry,b.rootDry,w);o.tipDry=lerp(a.tipDry,b.tipDry,w);return o;
}
GroundSpecies BlendedPaint(float2 at,float u) {
    const float2 p=clamp(at,0.0,Map.w-2);const float2 cell=floor(p),f=p-cell;const int2 c=(int2)cell;
    const uint m00=MixMap.Load(int3(c,0)),m10=MixMap.Load(int3(c+int2(1,0),0)),m01=MixMap.Load(int3(c+int2(0,1),0)),m11=MixMap.Load(int3(c+int2(1,1),0));
    GroundSpecies result=SpeciesPaint(m00,u);
    [branch] if(m00==m10&&m00==m01&&m00==m11) {}
    else result=MixPaint(MixPaint(result,SpeciesPaint(m10,u),f.x),MixPaint(SpeciesPaint(m01,u),SpeciesPaint(m11,u),f.x),f.y);
    return result;
}
)hlsl" R"hlsl(
float Wander(float2 at) {return 0.5*Noise2(at*(1.0/700.0),21u)+0.25*Noise2(at*(1.0/230.0),22u);}
float Thickness(float2 at,float fine) {
    return saturate(0.62+0.55*Noise2(at*(1.0/900.0)+31.7,41u)+0.3*Noise2(at*(1.0/260.0),42u)+0.2*fine*Noise2(at*(1.0/90.0),43u));
}
float2 MixWander(float2 at) {
    return 1.2*float2(Noise2(at*(1.0/300.0),51u),Noise2(at*(1.0/300.0)+float2(19.3,4.1),52u))
          +0.45*float2(Noise2(at*(1.0/110.0),53u),Noise2(at*(1.0/110.0)+float2(7.9,13.7),54u));
}
float2 ColourPatch(float2 at) {
    return float2(0.65*Noise2(at*(1.0/1400.0),11u)+0.35*Noise2(at*(1.0/430.0)+17.3,12u),Noise2(at*(1.0/900.0)+5.1,13u));
}
void FieldColours(GroundSpecies paint,float2 patch,float clumps,float thin,out float3 root,out float3 tip,out float dry) {
    const float rows=step(0.5,Paint.z);
    dry=saturate(lerp(Appearance.x,paint.rootGreen.w,rows)+Look.x*0.32*patch.x+0.08*clumps+0.12*Grass.z*(1-thin));
    root=lerp(lerp(RootGreen.rgb,paint.rootGreen.rgb,rows),lerp(RootDry.rgb,paint.rootDry.rgb,rows),dry);
    tip=lerp(lerp(TipGreen.rgb,paint.tipGreen.rgb,rows),lerp(TipDry.rgb,paint.tipDry.rgb,rows),dry);
    root=lerp(root,tip,saturate(Shape.w));
}
float3 Gusted(float3 color,float2 at,out float front) {
    front=0;
    [branch] if(WindB.w>0&&FrontsB.y>0) {
        front=GustFront(at-WindA.zw,WindB.x);
        const float speed=length(WindA.xy)*(1+front);
        const float q=speed*speed*WindB.y;
        const float bend=WindB.z*q/(1+q)*(1+0.5*front);
        const float pale=saturate(front*1.2+max(bend-0.9,0.0)*0.3)*WindB.w;
        color=lerp(color,lerp(color,dot(color,float3(0.3,0.59,0.11)).xxx,0.4)*1.35,pale);
    }
    return color;
}
float3 FieldLight(float3 color,float3 field,float upright,float3 v) {
    color=ColourStrength(color);
    const float3 light=LightDirection.xyz;
    const float direct=saturate((0.9*dot(field,light)+0.25)/1.25);
    const float through=0.3*sqrt(saturate(1-light.z*light.z))*Appearance.w;
    const float4 skyFacing=float4(field,1);
    const float3 sky=max(float3(dot(AmbientLight[0],skyFacing),dot(AmbientLight[1],skyFacing),dot(AmbientLight[2],skyFacing)),0)*lerp(0.75,1.0,upright);
    const float3 passed=saturate(color*color/max(dot(color,float3(0.2126,0.7152,0.0722)),1e-3));
    float3 lit=color*(sky+Sunlight.rgb*direct)+passed*Sunlight.rgb*through;
    lit*=Appearance.y;
    return lit+Shine(field,v,0,1,1,1,1);
}
float3 Fogged(float3 lit,float viewDepth) {
    [branch] if(FogNear.w>0) {
        const float f=saturate((viewDepth-Fog.x)/max(Fog.y-Fog.x,1));
        const float amount=min(pow(max(f,1e-5),max(Fog.z,0.01)),Fog.w)*FogNear.w;
        lit=lerp(lit,lerp(FogNear.rgb,FogFar.rgb,amount),amount)*FogFar.w;
    }
    return lit;
}
float4 GroundPS(float4 position:SV_Position):SV_Target {
    const float depth=SceneDepth.Load(int3((int2)position.xy,0));
    const float2 ndc=float2((position.x-Port.x)*Screen.x*2-1,1-(position.y-Port.y)*Screen.y*2);
    const float4 h=mul(float4(ndc,depth,1),InverseViewProjection);
    const float3 relative=h.xyz/h.w;
    const float3 world=relative+Adjust.xyz;
    const float footprint=max(length(ddx(world.xy)),length(ddy(world.xy)));
    if(abs(depth-Screen.z)<1e-7)discard;
    const float d=length(world.xy-Camera.xy);
    const float start=saturate((d-Range.x)/max(Range.y-Range.x,1.0));
    if(start<=0)discard;
    const float2 t=(world.xy-Map.xy)*Map.z;
    if(any(t<1)||any(t>Map.w-2))discard;
    const float2 g=GroundMap.SampleLevel(Linear,(t+0.5)/Map.w,0);
    const float land=g.x*131072.0-65536.0;
    const float tolerance=Range.z+Range.w*d;
    const float ground=saturate(2-abs(world.z-land)/tolerance);
    if(start*ground<=0.004)discard;
    const float2 east=GroundMap.SampleLevel(Linear,(t+float2(2.0,0.5))/Map.w,0),west=GroundMap.SampleLevel(Linear,(t+float2(-1.0,0.5))/Map.w,0);
    const float2 north=GroundMap.SampleLevel(Linear,(t+float2(0.5,2.0))/Map.w,0),south=GroundMap.SampleLevel(Linear,(t+float2(0.5,-1.0))/Map.w,0);
    const float3 slope=normalize(float3(-(east.x-west.x)*(131072.0/384.0),-(north.x-south.x)*(131072.0/384.0),1));
    const float weight=0.4*g.y+0.15*(east.y+west.y+north.y+south.y);
    const float wander=Wander(world.xy);
    const float steep=smoothstep(0.70,0.82,slope.z);
    const float near2=saturate(110.0/(4*footprint)-0.5);
    const float thin=Thickness(world.xy,near2);
    const float down=saturate(-relative.z/max(length(relative),1.0));
    const float breakup=lerp(1.0,lerp(0.3,1.0,thin)*lerp(1.0,0.65,smoothstep(0.06,0.45,down)),Grass.z);
    float coverage=start*ground*steep*breakup*smoothstep(Grass.x,Grass.y,weight+0.35*wander);
    if(coverage<=0.004)discard;
    if(Screen.w>1.5)return float4(1,0,1,coverage);
    GroundSpecies paint=GroundSpeciesRows[0];
    [branch] if(Paint.y>0.5) {
        paint=BlendedPaint(t+MixWander(world.xy),PatchUnit(world.xy*Paint.x));
    }
    const float rows=step(0.5,Paint.z);
    coverage*=lerp(1.0,paint.tipGreen.w,rows);
    const float2 patch=ColourPatch(world.xy);
    const float near1=saturate(320.0/(4*footprint)-0.5);
    const float3 wide=near1*Noise2Slope(world.xy*(1.0/320.0),31u),small2=0.7*near2*Noise2Slope(world.xy*(1.0/110.0),32u);
    const float clumps=wide.x+small2.x;
    float3 root,tip;float dry;
    FieldColours(paint,patch,clumps,thin,root,tip,dry);
    float3 color=lerp(root,tip,lerp(0.85,0.5,smoothstep(0.06,0.45,down)))*0.97*(1+Look.x*0.07*patch.y)*lerp(1-Appearance.z,1,0.7071)*(1+0.14*clumps);
    float front;color=Gusted(color,world.xy,front);
    color*=WetShade(dry);
    const float3 field=normalize(lerp(float3(0,0,1),slope,0.65)-float3(Port.z*(0.45*wide.yz+0.45*small2.yz),0));
    float3 lit=FieldLight(color,field,slope.z,normalize(Camera.xyz-Adjust.xyz-relative));
    lit=Fogged(lit,1/max(h.w,1e-9));
    return float4(lit,coverage);
}
)hlsl" R"hlsl(
cbuffer NMN_TuftBatch : register(b2) {uint4 Batch;};
StructuredBuffer<float2> TuftTiles : register(t6);
struct Tuft {float4 foot;float4 root;float4 tip;float2 lean;uint seed;uint unused;};
StructuredBuffer<Tuft> TuftRows : register(t5);
RWStructuredBuffer<Tuft> TuftRowsOut : register(u0);
struct TuftOut {float4 position:SV_Position;float3 color:TEXCOORD0;float2 depth:TEXCOORD1;nointerpolation float fade:TEXCOORD2;};
float2 MapLoad(float2 t) {return GroundMap.Load(int3((int2)clamp(t,0.0,Map.w-1),0));}
float4 TuftClip(float3 at) {return mul(mul(float4(at-Adjust.xyz,1),View),Projection);}
float2 DrawnOver(float3 at,float2 climb,float tolerance) {
    const float4 clip=TuftClip(at);
    const float2 ndc=clip.xy/max(clip.w,1.0);
    if(clip.w<=1||abs(ndc.x)>=1||abs(ndc.y)>=1)return 0;
    const float2 pixel=floor(Port.xy+(ndc*float2(0.5,-0.5)+0.5)/Screen.xy);
    const float2 centre=((pixel+0.5-Port.xy)*Screen.xy*2-1)*float2(1,-1);
    const float seen=SceneDepth.Load(int3((int2)pixel,0));
    const float4 p=mul(float4(centre,seen,1),InverseViewProjection);
    const float3 drawn=p.xyz/p.w+Adjust.xyz;
    const float off=drawn.z-at.z-dot(climb,drawn.xy-at.xy);
    return abs(seen-Screen.z)>1e-7&&abs(off)<tolerance&&length(drawn.xy-at.xy)<2500?float2(off,1):float2(0,0);
}
float SceneBefore(float3 at) {
    const float4 clip=TuftClip(at);
    const float2 ndc=clip.xy/max(clip.w,1.0);
    if(clip.w<=1||abs(ndc.x)>=1||abs(ndc.y)>=1)return -1;
    const float seen=SceneDepth.Load(int3((int2)floor(Port.xy+(ndc*float2(0.5,-0.5)+0.5)/Screen.xy),0)),own=clip.z/clip.w;
    return (Screen.z>0.5?own-seen:seen-own)>0?1:0;
}
Tuft PlaceTuft(uint tile,uint index) {
    Tuft o;o.foot=0;o.root=0;o.tip=0;o.lean=0;o.seed=0;o.unused=0;
    const float2 corner=TuftTiles[Batch.x+tile];
    const uint seed=Hash(Xor((uint)(int)(corner.x*(1.0/4096.0))*0x9E3779B1u,Hash((uint)(int)(corner.y*(1.0/4096.0))+0x51ED270Bu)));
    const uint spot=(index*2353u+seed)&4095u;
    const uint own=Hash(seed+spot*0x2545F491u);o.seed=own;
    const float2 at=corner+(float2((float)(spot&63u),(float)(spot>>6))+0.5+0.9*(float2(Unit(Xor(own,0x1B873593u)),Unit(Xor(own,0xCC9E2D51u)))-0.5))*64;
    const float d=length(at-Camera.xy);
    const float far1=24000.0/max(d,24000.0);
    const float wanted=TuftSize.x*1024*far1*far1*smoothstep(Tufts.x,Tufts.y,d)*(1-smoothstep(Tufts.z,Tufts.w,d));
    const float grown=saturate((wanted-(float)index)/128.0);
    if(grown<=0)return o;
    const float2 t=(at-Map.xy)*Map.z;
    if(any(t<2)||any(t>Map.w-3))return o;
    const float2 base=floor(t),f=t-base;
    const float2 a=MapLoad(base),b=MapLoad(base+float2(1,0)),c=MapLoad(base+float2(0,1)),e=MapLoad(base+float2(1,1));
    const float2 g=lerp(lerp(a,b,f.x),lerp(c,e,f.x),f.y);
    const float2 east=MapLoad(base+float2(2,0)),west=MapLoad(base+float2(-1,0)),north=MapLoad(base+float2(0,2)),south=MapLoad(base+float2(0,-1));
    const float3 slope=normalize(float3(-(east.x-west.x)*(131072.0/384.0),-(north.x-south.x)*(131072.0/384.0),1));
    const float weight=0.4*g.y+0.15*(east.y+west.y+north.y+south.y);
    const float thin=Thickness(at,1);
    float cover=smoothstep(0.70,0.82,slope.z)*smoothstep(Grass.x,Grass.y,weight+0.35*Wander(at))*lerp(1.0,lerp(0.3,1.0,thin),saturate(Grass.z));
    if(cover<=Unit(Xor(own,0x3C6EF372u)))return o;
    GroundSpecies paint=GroundSpeciesRows[0];
    [branch] if(Paint.y>0.5)paint=SpeciesPaint(MixMap.Load(int3((int2)clamp(t+MixWander(at)+0.5,0.0,Map.w-1),0)),PatchUnit(at*Paint.x));
    const float rows=step(0.5,Paint.z);
    if(lerp(1.0,paint.tipGreen.w,rows)<=Unit(Xor(own,0xA54FF53Au)))return o;
    const float land=g.x*131072.0-65536.0,tolerance=Range.z+Range.w*d;
    const float2 climb=-slope.xy/slope.z;
    float z=land;
    float2 over=DrawnOver(float3(at,z),climb,tolerance);z+=over.x;
    [branch] if(over.y<0.5) {
        float low=land-tolerance,high=land+tolerance;
        const float bottom=SceneBefore(float3(at,low)),top=SceneBefore(float3(at,high));
        if(bottom>-0.5&&bottom<0.5)return o;
        [branch] if(top<0.5) {
            [unroll] for(uint k=0;k<6;++k) {
                const float middle=(low+high)*0.5;
                if(SceneBefore(float3(at,middle))>0.5)low=middle;else high=middle;
            }
            z=(low+high)*0.5;
        }
    }
    z+=DrawnOver(float3(at,z),climb,tolerance).x;
    const float4 foot=TuftClip(float3(at,z));
    if(foot.w<=1)return o;
    const float pixelWidth=TuftSize.y*foot.w;
    if(abs(foot.x)>foot.w*1.02+200)return o;
    const float height=(rows>0.5&&paint.rootDry.w>0?paint.rootDry.w:60)*(0.85+0.4*Unit(Xor(own,0x9B05688Cu)));
    const float own2=0.2*height,drawnWide=max(own2,0.8*pixelWidth);
    const float clumps=Noise2(at*(1.0/320.0),31u)+0.7*Noise2(at*(1.0/110.0),32u);
    const float2 patch=ColourPatch(at);
    float3 root,tip;float dry;
    FieldColours(paint,patch,clumps,thin,root,tip,dry);
    const float shade=0.97*(1+Look.x*0.07*patch.y)*(1+0.14*clumps)*WetShade(dry);
    float front,again;
    const float3 tipColour=Gusted(tip,at,front)*shade,rootColour=Gusted(root,at,again)*0.8*lerp(1-Appearance.z,1,0.35)*shade;
    const float2 toward=(Camera.xy-at)/max(d,1.0);
    const float3 field=normalize(lerp(float3(0,0,1),slope,0.65)+float3(float2(-toward.y,toward.x)*(Unit(Xor(own,0x1F83D9ABu))-0.5)*0.7,0));
    const float3 v=normalize(Camera.xyz-float3(at,z));
    o.foot=float4(at,z,height);
    o.root=float4(Fogged(FieldLight(rootColour,field,slope.z,v),foot.w),drawnWide*grown);
    o.tip=float4(Fogged(FieldLight(tipColour,field,slope.z,v),foot.w),(1-smoothstep(Tufts.z,Tufts.w,d))*own2/drawnWide);
    o.lean=WindA.xy/max(length(WindA.xy),1e-3)*height*(0.12+0.35*saturate(front));
    return o;
}
[numthreads(64,1,1)] void TuftCS(uint3 id:SV_DispatchThreadID) {
    if(id.x>=Batch.w)return;
    const uint tile=id.x/Batch.y;
    TuftRowsOut[Batch.z+id.x]=PlaceTuft(tile,id.x-tile*Batch.y);
}
TuftOut TuftVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID) {
    TuftOut o;o.position=float4(2,2,2,1);o.color=0;o.depth=float2(0,1);o.fade=0;
    const Tuft tuft=TuftRows[instance];
    if(tuft.tip.w<=0)return o;
    const uint blade=vertex/3u,point1=vertex-blade*3u;
    const uint mine=Hash(tuft.seed+blade*0x632BE5ABu);
    const float r0=Unit(mine),r1=Unit(Xor(mine,0x510E527Fu)),r2=Unit(Xor(mine,0x6A09E667u));
    const float tall=point1==2u?1.0:0.0,wide=tuft.root.w;
    const float2 toward=normalize(Camera.xy-tuft.foot.xy),side=float2(-toward.y,toward.x);
    const float across=((float)blade-1)*(1.5+0.6*r1)*wide+(point1==0u?-wide:point1==1u?wide:(r2-0.5)*2*wide);
    const float4 clip=TuftClip(float3(tuft.foot.xy+side*across+tall*tuft.lean,tuft.foot.z-6+tall*(tuft.foot.w*(0.8+0.3*r0)+6)));
    o.color=(tall>0.5?tuft.tip.rgb:tuft.root.rgb)*(0.85+0.3*r1);
    o.position=float4(clip.xy,clip.w*saturate(clip.w/(Tufts.w*1.25)),clip.w);
    o.depth=clip.zw;
    o.fade=tuft.tip.w;
    return o;
}
float4 TuftPS(TuftOut i):SV_Target {
    const float scene=SceneDepth.Load(int3((int2)i.position.xy,0)),own=i.depth.x/i.depth.y;
    if((Screen.z>0.5?own-scene:scene-own)>0)discard;
    return float4(i.color,i.fade);
}
)hlsl";
}
