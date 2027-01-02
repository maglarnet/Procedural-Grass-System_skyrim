// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char SelectionSource[]=R"hlsl(
struct Root { float3 position; uint seed; float3 normal; float spread; float groundTime; float spawnTime; float edge; float scale; uint species; uint tile; };
struct Species {float4 dims;float4 style;float4 form;float4 appearance;float4 extra;float4 rootGreen;float4 tipGreen;float4 rootDry;float4 tipDry;float4 head;float4 headGreen;float4 headDry;};

struct Tile { float3 minimum; uint reserved; float3 maximum; uint count; };
struct Blade {float3 root;float heading;float height;float width;float lean;float phase;float anchorDistance;float edge;uint windNow;uint windPrev;uint tint;uint press;uint pressPrev;uint gustShade;};
cbuffer NMN_Selection : register(b0) {
    row_major float4x4 View; row_major float4x4 Projection;
    float4 Adjust; float4 Camera; float4 Distances;
    uint RootCount; uint TileCount; uint GroupCount; uint Capacity;
    float4 Dimensions; float4 Density;
    float4 Planes[6];
    float4 Style;
    float4 WindNowA; float4 WindNowB; float4 WindPrevA; float4 WindPrevB;
    float4 WindShape; float4 WindScale;
    float4 Thinning;
    float4 NearThinA;
    float4 NearThinB;
    float4 ObjectsA;
    float4 ObjectsB;
    float4 ContactA;
    float4 ContactB;
    float4 ContactC;
    float4 ContactD;
    uint4 ContactOrigin;
    float4 ContactE;
    float4 FrontsA;
    float4 FrontsB;
    uint4 PlantSetup;
    float4 MarksA;
    uint4 MarksT;
    float4 MarksC;
    float4 MarksD;
    uint4 MarksU;
    uint4 EventsSetup;
    row_major float4x4 ShadowProj[3];
    float4 ShadowTexel; float4 ShadowLight; float4 ShadowExtra;
    float4 HandoverA; float4 HandoverB;
    uint4 MeshSetup; float4 MeshRange;
    float4 BloodA; uint4 BloodT;
    float4 BurstA; float4 BurstB;
    float4 HonamiA; float4 HonamiB;
    float4 BuffetA; float4 BuffetB;
    float4 PushA; float4 PushB;
};
StructuredBuffer<Root> Roots : register(t0);
StructuredBuffer<Tile> Tiles : register(t1);
StructuredBuffer<uint> Visible : register(t2);
StructuredBuffer<uint4> Counts : register(t3);
StructuredBuffer<uint4> Prefix : register(t4);
StructuredBuffer<uint4> Sums : register(t5);
StructuredBuffer<uint4> Offsets : register(t6);
RWStructuredBuffer<uint> OutVisible : register(u0);
RWStructuredBuffer<uint4> OutCounts : register(u1);
RWStructuredBuffer<uint4> OutPrefix : register(u2);
RWStructuredBuffer<uint4> OutSums : register(u3);
RWStructuredBuffer<uint4> OutOffsets : register(u4);
RWStructuredBuffer<Blade> OutBlades : register(u5);
RWByteAddressBuffer Arguments : register(u6);
RWByteAddressBuffer Stats : register(u7);
Texture2D<float> ObjectDepth : register(t7);
Texture2D<float> ObjectTops : register(t8);
struct FieldCell {float Floor;float Ground;uint Lean;float Age;float Held;};
StructuredBuffer<FieldCell> FieldCells : register(t9);
Texture2D<uint> FieldActive : register(t10);
struct Mover {float4 box;float4 velocity;};
StructuredBuffer<Mover> Movers : register(t24);
Texture2D<float4> PushNow : register(t25);
Texture2D<float4> PushPrev : register(t26);
SamplerState PushSampler : register(s1);
StructuredBuffer<Species> SpeciesRows : register(t11);
Texture2D<uint> MarksEnd : register(t15);
Texture2D<uint> MarksStart : register(t16);
Texture2D<uint> MarksCut : register(t17);
Texture2D<uint> MarksEndBefore : register(t18);
Texture2D<uint> MarksCutBefore : register(t19);
Texture2D<uint> MarksCutVelocity : register(t20);
struct GrassEvent {float3 position;uint kind;float4 size;float3 colour;uint seed;float3 velocity;float reserved;};
Texture2D<uint> BloodEnd : register(t22);
Texture2D<uint> BloodMade : register(t23);
// The passes sampling shadows never read Tiles, so they can use its slot.
Texture2DArray<float> SunShadowRest : register(t1);
Texture2DArray<float> SunShadowMap : register(t21);
SamplerComparisonState SunShadowCompare : register(s0);
RWStructuredBuffer<GrassEvent> Events : register(u3);
RWByteAddressBuffer EventCount : register(u4);
uint Hash(uint n) { n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; return n^(n>>16); }
float Random(uint n) {return (Hash(n)>>8)*(1.0/16777216.0);}
float RootRank(uint seed) {return (float)(Hash(seed^0xA511E9B3u)>>8)*(1.0/16777216.0);}
float NearScale(float2 p) {const float r=NearThinA.z/max(length(p-NearThinA.xy),1.0);return r*r;}
float NearFade(Root root) {
    if(NearThinB.y<0.5||root.spawnTime<0)return 1;
    const float s=NearScale(root.position.xy);
    return saturate((s-RootRank(root.seed))/(NearThinA.w*s));
}
float BirthFade(Root root) {
    if(root.spawnTime<0)return 1;
    const float f=saturate((Camera.w-root.spawnTime)/1.5);
    return f*f*(3-2*f);
}
float NearCoverage(float s,float band) {
    const float whole=s*(1-band);if(whole>=1)return 1;
    const float top=min(s,1.0);
    return whole+(top-whole)*(s-(whole+top)*0.5)/(band*s);
}
static const uint GustSeed=7u;
static const uint TurbulenceSeed=7u*3u+11u;
float Fade5(float t) {return t*t*t*(t*(t*6.0-15.0)+10.0);}
float FadeSlope(float t) {return 30.0*t*t*(t-1.0)*(t-1.0);}
float Lattice(int x,int y,int z,uint seed) {
    const uint h=Hash(((uint)x*0x8da6b343u)^((uint)y*0xd8163841u)^((uint)z*0xcb1ab31fu)^seed);
    return (float)(h>>8)*(2.0/16777216.0)-1.0;
}
float ValueNoise(float x,float y,float z,uint seed) {
    const float fx=floor(x),fy=floor(y),fz=floor(z);const int ix=(int)fx,iy=(int)fy,iz=(int)fz;
    const float ux=Fade5(x-fx),uy=Fade5(y-fy),uz=Fade5(z-fz);
    const float x00=lerp(Lattice(ix,iy,iz,seed),Lattice(ix+1,iy,iz,seed),ux),x10=lerp(Lattice(ix,iy+1,iz,seed),Lattice(ix+1,iy+1,iz,seed),ux);
    const float x01=lerp(Lattice(ix,iy,iz+1,seed),Lattice(ix+1,iy,iz+1,seed),ux),x11=lerp(Lattice(ix,iy+1,iz+1,seed),Lattice(ix+1,iy+1,iz+1,seed),ux);
    return lerp(lerp(x00,x10,uy),lerp(x01,x11,uy),uz);
}
float3 ValueNoiseGrad(float x,float y,float z,uint seed) {
    const float fx=floor(x),fy=floor(y),fz=floor(z);const int ix=(int)fx,iy=(int)fy,iz=(int)fz;
    const float tx=x-fx,ty=y-fy,tz=z-fz;const float ux=Fade5(tx),uy=Fade5(ty),uz=Fade5(tz);
    const float c000=Lattice(ix,iy,iz,seed),c100=Lattice(ix+1,iy,iz,seed),c010=Lattice(ix,iy+1,iz,seed),c110=Lattice(ix+1,iy+1,iz,seed);
    const float c001=Lattice(ix,iy,iz+1,seed),c101=Lattice(ix+1,iy,iz+1,seed),c011=Lattice(ix,iy+1,iz+1,seed),c111=Lattice(ix+1,iy+1,iz+1,seed);
    const float x00=lerp(c000,c100,ux),x10=lerp(c010,c110,ux),x01=lerp(c001,c101,ux),x11=lerp(c011,c111,ux);
    const float n=lerp(lerp(x00,x10,uy),lerp(x01,x11,uy),uz);
    const float dux=lerp(lerp(c100-c000,c110-c010,uy),lerp(c101-c001,c111-c011,uy),uz);
    const float duy=lerp(x10-x00,x11-x01,uz);
    return float3(n,FadeSlope(tx)*dux,FadeSlope(ty)*duy);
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
float2 WindAt(float3 p,float4 a,float4 b,float gustAmplitude,float front) {
    const float gx=(p.x-b.x)*WindScale.x,gy=(p.y-b.y)*WindScale.x;
    const float gn=ValueNoise(gx,gy,b.z,GustSeed)*0.7+ValueNoise(gx*2.3,gy*2.3+3.5,b.z*2.3+0.5,GustSeed+1u)*0.3;
    float2 v=a.yz*(1.0+gustAmplitude*clamp(gn,-1.0,1.0)+front);
    if(b.w>0.0) {
        const float3 g=ValueNoiseGrad((p.x-b.x)*WindScale.y,(p.y-b.y)*WindScale.y,p.z*WindScale.y+a.w,TurbulenceSeed);
        v+=b.w*0.5*float2(g.z,-g.y);
    }
    return v;
}
float2 WindBend(float2 air) {
    const float speed=length(air);const float q=speed*speed*WindShape.y*WindShape.x;
    return speed>1e-3?air*(WindShape.z*q/(1.0+q)/speed):float2(0,0);
}
uint PackHalf2(float2 v) {return f32tof16(v.x)|(f32tof16(v.y)<<16);}
float2 UnpackHalf2(uint v) {return float2(f16tof32(v&0xFFFF),f16tof32(v>>16));}
)hlsl"
R"hlsl(
static const uint BurstSeed=7u*9u+5u;
float GustBurst(float2 q) {
    const float2 dir=FrontsA.xy;
    const float across=dot(q,float2(-dir.y,dir.x))*BurstB.y;
    const float along=dot(q,dir)*BurstB.x+0.35*ValueNoise(across*0.7,0.5,0.25,BurstSeed+2u);
    const float band=floor(along),s=1-(along-band);const int n=(int)band;
    const float there=saturate((BurstB.w-(Lattice(n,0,0,BurstSeed)*0.5+0.5))*8);
    const float patch=saturate(ValueNoise(across,band*1.37,0.5,BurstSeed+1u)*2.2+0.6);
    const float strength=(0.55+0.225*(Lattice(n,1,0,BurstSeed)+1))*there*patch;
    const float e=max(s-0.08,0)*3;
    return strength*smoothstep(0,0.08,s)*exp(-1.6*e)*cos(2.6*e);
}
static const uint HonamiSeed=7u*13u+1u;
float Honami(float2 crests,float2 packets) {
    const float2 dir=FrontsA.xy,side=float2(-dir.y,dir.x);
    const float packet=saturate(ValueNoise(dot(packets,dir)*HonamiB.y,dot(packets,side)*HonamiB.y*0.6,HonamiB.w,HonamiSeed)*2.6-0.6);
    float wave=0;
    [branch] if(packet>0) {
        const float across=dot(crests,side)*HonamiB.x;
        const float along=dot(crests,dir)*HonamiB.x+0.6*ValueNoise(across*0.2,0.5,HonamiB.w*0.5,HonamiSeed+1u);
        const float c=0.5+0.5*cos(6.2831853*along);
        wave=packet*c*c*c;
    }
    return wave;
}
static const uint BuffetSeed=7u*17u+3u;
float Buffet(float2 q,float time) {
    const float s=saturate(ValueNoise(q.x*BuffetB.x,q.y*BuffetB.x,time,BuffetSeed)*2.5-0.3);
    return s*s*(3-2*s);
}
void AirBend(float3 at,uint seed,out float2 bendNow,out float2 bendPrev,out float gust) {
    const float frontNow=GustFront(at.xy-WindNowB.xy,WindNowB.z*0.5),frontPrev=GustFront(at.xy-WindPrevB.xy,WindPrevB.z*0.5);
    float burstNow=0,burstPrev=0;
    [branch] if(BurstB.z>0) {
        const float take=BurstB.z*(0.75+0.5*Random(seed+31u));
        burstNow=max(GustBurst(at.xy-BurstA.xy)*take,-0.5);burstPrev=max(GustBurst(at.xy-BurstA.zw)*take,-0.5);
    }
    float waveNow=0,wavePrev=0;
    [branch] if(HonamiB.z>0) {
        waveNow=Honami(at.xy-HonamiA.xy,at.xy-WindNowB.xy)*HonamiB.z;wavePrev=Honami(at.xy-HonamiA.zw,at.xy-WindPrevB.xy)*HonamiB.z;
    }
    [branch] if(BuffetB.y>0) {
        waveNow+=Buffet(at.xy-BuffetA.xy,BuffetB.z)*BuffetB.y;wavePrev+=Buffet(at.xy-BuffetA.zw,BuffetB.w)*BuffetB.y;
    }
    bendNow=WindBend(WindAt(at,WindNowA,WindNowB,WindScale.z,frontNow+burstNow+waveNow))*(1+0.5*frontNow+0.35*burstNow+0.35*waveNow);
    bendPrev=WindBend(WindAt(at,WindPrevA,WindPrevB,WindScale.w,frontPrev+burstPrev+wavePrev))*(1+0.5*frontPrev+0.35*burstPrev+0.35*wavePrev);
    gust=frontNow+max(burstNow,0)+waveNow;
}
float Lattice2(int x,int y,uint seed) {return (float)(Hash(((uint)x*0x8da6b343u)^((uint)y*0xd8163841u)^seed)>>8)*(2.0/16777216.0)-1.0;}
float Noise2(float2 p,uint seed) {
    const float2 i=floor(p),f=p-i,u=f*f*(3-2*f);const int x=(int)i.x,y=(int)i.y;
    return lerp(lerp(Lattice2(x,y,seed),Lattice2(x+1,y,seed),u.x),lerp(Lattice2(x,y+1,seed),Lattice2(x+1,y+1,seed),u.x),u.y);
}
float2 ClumpPatch(float2 p) {
    return float2(0.65*Noise2(p*(1.0/1400.0),11u)+0.35*Noise2(p*(1.0/430.0)+17.3,12u),Noise2(p*(1.0/900.0)+5.1,13u));
}
float2 BurnAt(float2 p) {
    float2 burn=float2(0,0);
    const int2 texel=(int2)floor((p-MarksA.xy)*MarksA.z);
    [branch] if(MarksT.w!=0&&all(texel>=0)&&all(texel<(int)MarksA.w)) {
        const uint end=MarksEnd.Load(int3(texel,0));
        [branch] if(end>MarksT.x) {
            const uint start=MarksStart.Load(int3(texel,0));
            burn.x=min(1.0,(float)(end-MarksT.x)/(float)MarksT.y);
            burn.y=start<=MarksT.x?saturate(1.0-(float)(MarksT.x-start)/(float)MarksT.z):0.0;
        }
    }
    return burn;
}
float Char(float left) {return smoothstep(0.0,0.5,left);}
uint PackTint(float2 patch,float2 burn,bool marked) {
    const uint4 b=(uint4)round(float4(saturate(patch*0.5+0.5)*255.0,saturate(burn.x)*255.0,saturate(burn.y)*127.0));
    return b.x|(b.y<<8)|(b.z<<16)|(b.z!=0?b.w<<24:0u)|(marked?0x80000000u:0u);
}
uint BloodOn(float2 p,uint seed) {
    uint field=0;
    [branch] if(BloodT.w!=0) {
        const float2 at=(p-BloodA.xy)*BloodA.z+float2(Random(seed+21u),Random(seed+22u))-0.5;
        const int2 texel=(int2)floor(at);
        [branch] if(all(texel>=0)&&all(texel<(int)BloodA.w)) {
            const uint end=BloodEnd.Load(int3(texel,0));
            [branch] if(end>BloodT.x) {
                const uint made=BloodMade.Load(int3(texel,0));
                const float2 rim=min(at,BloodA.w-at)*(1.0/(256.0*BloodA.z));
                const float left=min(1.0,1.6*(float)(end-BloodT.x)/(float)BloodT.y)*saturate(min(rim.x,rim.y));
                const float dried=BloodT.z>made?saturate((float)(BloodT.z-made)/(float)BloodT.w):0.0;
                const uint level=(uint)min(floor(saturate(left*(0.35+1.3*Random(seed+23u)))*15.0+Random(seed+24u)),15.0);
                const uint dry=(uint)min(floor(dried*7.0+Random(seed+25u)),7.0);
                field=level!=0?level*8+dry:0;
            }
        }
    }
    return field;
}
uint Bloodied(uint tint,float2 p,uint seed) {return (tint&0x00FF0000u)!=0?tint:tint|(BloodOn(p,seed)<<24);}
float TintChar(uint tint) {return Char((float)((tint>>16)&255u)/255.0);}
float CutAt(float2 p) {
    float cap=1e9;
    const int2 texel=(int2)floor((p-MarksC.xy)*MarksC.z);
    [branch] if(MarksU.y!=0&&all(texel>=0)&&all(texel<(int)MarksC.w)) {
        const uint zero=MarksCut.Load(int3(texel,0));
        if(zero!=0)cap=MarksD.x*(float)(MarksU.x>zero?MarksU.x-zero:0u);
    }
    return cap;
}
)hlsl"
R"hlsl(
void Emit(float3 position,uint kind,float4 size,float3 colour,uint seed,float3 velocity) {
    uint slot,ignored;EventCount.InterlockedAdd(0,1,slot);EventCount.InterlockedAdd(kind*4,1,ignored);
    [branch] if(slot<EventsSetup.x) {
        GrassEvent e;e.position=position;e.kind=kind;e.size=size;e.colour=colour;e.seed=seed;e.velocity=velocity;e.reserved=0;
        Events[slot]=e;
    }
}
float BurnBefore(float2 p) {
    float left=0;
    const int2 texel=(int2)floor((p-MarksA.xy)*MarksA.z);
    [branch] if(MarksT.w!=0&&all(texel>=0)&&all(texel<(int)MarksA.w)) {
        const uint end=MarksEndBefore.Load(int3(texel,0));
        if(end>MarksT.x)left=min(1.0,(float)(end-MarksT.x)/(float)MarksT.y);
    }
    return left;
}
float CutBefore(float2 p) {
    float cap=1e9;
    const int2 texel=(int2)floor((p-MarksC.xy)*MarksC.z);
    [branch] if(MarksU.y!=0&&all(texel>=0)&&all(texel<(int)MarksC.w)) {
        const uint zero=MarksCutBefore.Load(int3(texel,0));
        if(zero!=0)cap=MarksD.x*(float)(MarksU.x>zero?MarksU.x-zero:0u);
    }
    return cap;
}
float3 CutVelocityAt(float2 p) {
    float2 v=0;
    const int2 texel=(int2)floor((p-MarksC.xy)*MarksC.z);
    [branch] if(all(texel>=0)&&all(texel<(int)MarksC.w))v=UnpackHalf2(MarksCutVelocity.Load(int3(texel,0)));
    return float3(v,0);
}
float3 GrassColour(Species sp,uint tint,float along) {
    const float2 patch=float2((float)(tint&255u),(float)((tint>>8)&255u))*(1.0/127.5)-1.0;
    const float dry=saturate(sp.appearance.x+sp.appearance.w*0.32*patch.x);
    const float3 tip=lerp(sp.tipGreen.rgb,sp.tipDry.rgb,dry);
    const float3 root=lerp(sp.rootGreen.rgb,sp.rootDry.rgb,dry);
    return lerp(root,tip,saturate(along))*(1+sp.appearance.w*0.07*patch.y);
}
int ShadowCascade(float3 p,out float lift) {
    const float3 rel=p-Adjust.xyz;
    const uint count=(uint)min(ShadowLight.w,3.0);
    const float depth=mul(mul(float4(rel,1),View),Projection).w;
    const uint first=depth>ShadowExtra.y?(depth>ShadowExtra.z?2u:1u):0u;
    int chosen=-1;lift=0;
    [unroll] for(uint c=0;c<3;++c) {
        const float texel=c==0?ShadowTexel.x:c==1?ShadowTexel.y:ShadowTexel.z;
        const float end=c==0?ShadowExtra.y:c==1?ShadowExtra.z:ShadowExtra.w;
        [branch] if(chosen<0&&c>=first&&c<count&&depth<=end) {
            const float3 t=mul(float4(rel+ShadowLight.xyz*(1.5*texel),1),ShadowProj[c]).xyz;
            if(all(t.xy>0.01)&&all(t.xy<0.99)&&t.z>0&&t.z<1) {chosen=(int)c;lift=1.5*texel;}
        }
    }
    return chosen;
}
float SunIn(float3 p,uint c,float lift) {
    const float3 t=mul(float4(p-Adjust.xyz+ShadowLight.xyz*lift,1),ShadowProj[c]).xyz;
    float lit;
    [branch] if(c==0)lit=SunShadowMap.SampleCmpLevelZero(SunShadowCompare,float3(t.xy,0),t.z-0.0002);
    else lit=SunShadowRest.SampleCmpLevelZero(SunShadowCompare,float3(t.xy,(float)c),t.z-0.0002);
    return lerp(1.0,lit,ShadowTexel.w);
}
uint BladeShade(Blade b,uint c,float lift) {
    const float root=SunIn(b.root+float3(0,0,0.2*b.height),c,lift),tip=SunIn(b.root+float3(0,0,0.95*b.height),c,lift);
    return (uint)(root*255.0+0.5)|((uint)(tip*255.0+0.5)<<8);
}
bool TileVisible(Tile tile) {
    if(Distances.w<0.5) return true;
    uint outside=63;
    for(uint c=0;c<8;++c) {
        float3 p=float3((c&1)?tile.maximum.x:tile.minimum.x,(c&2)?tile.maximum.y:tile.minimum.y,(c&4)?tile.maximum.z:tile.minimum.z)-Adjust.xyz;
        float4 clip=mul(mul(float4(p,1),View),Projection);
        uint bits=0;
        if(clip.x < -clip.w)bits|=1; if(clip.x > clip.w)bits|=2;
        if(clip.y < -clip.w)bits|=4; if(clip.y > clip.w)bits|=8;
        if(clip.z < 0)bits|=16; if(clip.z > clip.w)bits|=32;
        outside &= bits;
    }
    return outside==0;
}
[numthreads(64,1,1)] void CullTiles(uint3 thread:SV_DispatchThreadID) {
    if(thread.x>=TileCount)return;
    uint visible=Tiles[thread.x].count&&TileVisible(Tiles[thread.x])?1:0;
    OutVisible[thread.x]=visible;
    if(visible) {uint ignored; Stats.InterlockedAdd(20,1,ignored);}
}
float HandoverWidth(float distance) {
    if(HandoverA.w<0.5)return 1;
    if(distance<=HandoverA.y)return lerp(HandoverB.x,HandoverB.y,saturate((distance-HandoverA.x)/max(HandoverA.y-HandoverA.x,1.0)));
    return lerp(HandoverB.y,1.0,saturate((distance-HandoverA.y)/max(HandoverA.z-HandoverA.y,1.0)));
}
float SteepBlades(float up) {return up<0.70710678?0.70710678/max(up,0.17364818):1.0;}
float BladeCount(float distance) {
    const float end=NearThinB.y>0.5?Density.z:Distances.z;
    float base=lerp(Density.x,Density.y,saturate((min(distance,Style.w)-Distances.x)/max(end-Distances.x,1.0)));
    return distance>=Style.w&&Style.w<Distances.z?lerp(base,2.0,saturate((distance-Style.w)/(Distances.z-Style.w))):base;
}
bool ClumpVisible(Root root) {
    float horizontal=Dimensions.y*1.75+Dimensions.w*45*(Thinning.w>0.5?max(Thinning.z,1.0):1.0)*(HandoverA.w>0.5?max(max(HandoverB.x,HandoverB.y),1.0):1.0)+32;
    float3 center=root.position-Adjust.xyz+float3(0,0,Dimensions.y*2+2);
    float3 extent=float3(horizontal,horizontal,Dimensions.y*2.5+38);
    [unroll] for(uint plane=0;plane<6;++plane) {
        float radius=dot(abs(Planes[plane].xyz),extent);
        if(dot(Planes[plane],float4(center,1)) < -radius-0.0001*(1+radius))return false;
    }
    return true;
}
bool UnderObject(float3 p) {
    const float2 t=(p.xy-ObjectsA.xy)*ObjectsA.z;
    if(any(t<0)||any(t>=ObjectsB.w))return false;
    const int3 texel=int3((int2)t,0);
    const float above=max((0.5-ObjectDepth.Load(texel))*65536.0+ObjectsB.x,ObjectTops.Load(texel))-p.z;
    return above>ObjectsB.y&&above<=ObjectsB.z;
}
static const float PlantRange=16000,PlantBlend=0.15;
struct PlantInfo {float4 shape;float4 motion;float4 instance;float4 extra;uint4 ranges[6];float4 bloom;};
struct PlantInstance {float3 position;uint seed;uint windNow;uint windPrev;uint pressNow;uint pressPrev;float scale;uint dither;uint tint;float gust;uint shade;};
StructuredBuffer<PlantInfo> Plants : register(t12);
StructuredBuffer<uint2> PlantSlotsIn : register(t13);
StructuredBuffer<uint> PlantOffsetsIn : register(t14);
RWByteAddressBuffer PlantCounts : register(u0);
RWStructuredBuffer<uint2> PlantSlots : register(u1);
RWByteAddressBuffer PlantArgs : register(u2);
RWStructuredBuffer<uint> PlantOffsets : register(u3);
RWStructuredBuffer<PlantInstance> PlantInstances : register(u4);
uint PlantOf(Root root) {
    if(PlantSetup.w<0.5||length(root.position.xy-Camera.xy)>=PlantRange)return 0;
    const float code=SpeciesRows[min(root.species&0xFFFFu,255u)].extra.z;
    const uint plant=code>0.5?(uint)(code+0.5):0;
    return plant<=PlantSetup.z?plant:0;
}
bool PlantVisible(Root root,PlantInfo info) {
    if(!(Distances.w>0.5&&Density.w>0.5))return true;
    const float reach=info.shape.y*info.instance.y+info.shape.x*info.instance.y*0.8+16;
    const float3 center=root.position-Adjust.xyz+float3(0,0,info.shape.x*info.instance.y*0.5);
    const float3 extent=float3(reach,reach,info.shape.x*info.instance.y*0.6+16);
    [unroll] for(uint plane=0;plane<6;++plane) {
        const float radius=dot(abs(Planes[plane].xyz),extent);
        if(dot(Planes[plane],float4(center,1)) < -radius-0.0001*(1+radius))return false;
    }
    return true;
}
groupshared uint RejectedClumps;
groupshared uint AcceptedClumps;
groupshared uint ObjectRoots;
[numthreads(256,1,1)] void Classify(uint3 thread:SV_DispatchThreadID,uint lane:SV_GroupIndex) {
    bool detailed=Distances.w>0.5&&Density.w>0.5;
    if(lane==0) {RejectedClumps=0;AcceptedClumps=0;ObjectRoots=0;}GroupMemoryBarrierWithGroupSync();
    uint i=thread.x;uint4 counts=0;
    if(i<RootCount) {
        Root root=Roots[i];
        if(root.tile<TileCount) {
            float d=length(root.position.xy-Camera.xy);
            bool under=false;
            [branch] if(ObjectsA.w>0.5&&Visible[root.tile]&&d>=Style.y&&d<Distances.z) {under=UnderObject(root.position);if(under)InterlockedAdd(ObjectRoots,1);}
            if(Visible[root.tile]&&d>=Style.y&&d<Distances.z&&(root.spawnTime<0||d<Density.z)&&NearFade(root)>0&&!(under&&ObjectsA.w<1.5)&&(PlantOf(root)==0||(root.species>>16)>0)) {
                bool visible=true;[branch] if(detailed)visible=ClumpVisible(root);
                if(visible) {
                    uint lod=d<Distances.x?0:d<Distances.y?1:d<Style.w?2:3;uint n=(uint)ceil(BladeCount(d)*SteepBlades(root.normal.z)*(1.0-0.55*Char(BurnAt(root.position.xy).x)));
                    counts=lod==0?uint4(n,0,0,0):lod==1?uint4(0,n,0,0):lod==2?uint4(0,0,n,0):uint4(0,0,0,n);
                    InterlockedAdd(AcceptedClumps,1);
                } else {InterlockedAdd(RejectedClumps,1);}
            }
        }
        OutCounts[i]=counts;
    }
    GroupMemoryBarrierWithGroupSync();
    if(lane==0) {uint ignored;Stats.InterlockedAdd(16,AcceptedClumps,ignored);if(detailed&&RejectedClumps)Stats.InterlockedAdd(160,RejectedClumps,ignored);if(ObjectRoots)Stats.InterlockedAdd(184,ObjectRoots,ignored);}
}
groupshared uint4 Scan[256];
uint4 InclusiveScan(uint lane,uint4 value) {
    Scan[lane]=value;GroupMemoryBarrierWithGroupSync();
    for(uint offset=1;offset<256;offset*=2) {
        uint4 previous=lane>=offset?Scan[lane-offset]:uint4(0,0,0,0);
        GroupMemoryBarrierWithGroupSync();
        Scan[lane]+=previous;GroupMemoryBarrierWithGroupSync();
    }
    return Scan[lane];
}
[numthreads(256,1,1)] void ScanRoots(uint3 thread:SV_DispatchThreadID,uint lane:SV_GroupIndex,uint3 group:SV_GroupID) {
    uint4 value=thread.x<RootCount?Counts[thread.x]:uint4(0,0,0,0);
    uint4 inclusive=InclusiveScan(lane,value);
    if(thread.x<RootCount)OutPrefix[thread.x]=inclusive-value;
    if(lane==255)OutSums[group.x]=inclusive;
}
[numthreads(256,1,1)] void ScanGroups(uint lane:SV_GroupIndex) {
    uint chunk=(GroupCount+255)/256;
    uint begin=lane*chunk,end=min(begin+chunk,GroupCount);
    uint4 value=0;
    for(uint groupIndex=begin;groupIndex<end;++groupIndex)value+=Sums[groupIndex];
    uint4 prefix=InclusiveScan(lane,value)-value;
    for(uint outputIndex=begin;outputIndex<end;++outputIndex) {OutOffsets[outputIndex]=prefix;prefix+=Sums[outputIndex];}
}
uint4 Totals() {if(GroupCount==0)return uint4(0,0,0,0);return Sums[GroupCount-1]+Offsets[GroupCount-1];}
uint4 Quotas(uint4 totals) {
    if(totals.x+totals.y+totals.z+totals.w<=Capacity)return totals;
    uint4 q=uint4(0,min(totals.y,Capacity/4),min(totals.z,Capacity/8),min(totals.w,Capacity/16));
    uint left=Capacity-q.y-q.z-q.w;
    q.x=min(totals.x,left);left-=q.x;
    uint extra=min(totals.y-q.y,left);q.y+=extra;left-=extra;
    extra=min(totals.z-q.z,left);q.z+=extra;left-=extra;
    q.w+=min(totals.w-q.w,left);return q;
}
[numthreads(1,1,1)] void BuildArguments() {
    uint4 total=Totals();uint4 quotas=Quotas(total);
    Arguments.Store4(0,uint4(36,quotas.x,0,0));
    Arguments.Store4(16,uint4(18,quotas.y,0,0));
    Arguments.Store4(32,uint4(18,quotas.z,0,0));
    Arguments.Store4(48,uint4(12,quotas.w,0,0));
    Stats.Store4(0,quotas);
    Stats.Store(180,total.x+total.y+total.z+total.w-quotas.x-quotas.y-quotas.z-quotas.w);
    Stats.Store(24,RootCount);Stats.Store(28,TileCount);
    Stats.Store4(164,total);
}
)hlsl"
R"hlsl(
static const float FIELD_HEALED=1.0e6;
static const float WAVE_LEAN=2.0;
static const float FRONT_TRAIL_DIP=0.5,SHOUT_DIP=1.0;
static const float SWAY_TOUCH=64.0;
static const float FOLD_LIMIT=1.45;
uint2 FieldTexel(int2 cell) {return ((uint2)clamp(cell,0,(int)ContactOrigin.z-1)+ContactOrigin.xy)%ContactOrigin.z;}
float TrailTipTo(float age,float held,float kept) {
    const float fatigue=saturate(held/max(ContactE.w,0.01));
    const float duration=max(ContactE.x,0.01)*(1+3*fatigue);
    const float rest=1-smoothstep(0.6,1.0,age/duration);
    return acos(saturate(1-(1-kept)*rest));
}
float TrailTip(float age,float held) {return TrailTipTo(age,held,ContactE.y);}
void ContactAt(float3 p,float height,float2 heading,out float2 foldNow,out float2 foldPrev,out float2 swayNow,out float2 swayPrev) {
    foldNow=0;foldPrev=0;swayNow=0;swayPrev=0;
    float angleNow=0,anglePrev=0;
    float heldAt[4]={height,height,height,height};
    const float2 uv=(p.xy-ContactB.xy-ContactA.xy)/ContactA.z+0.5;
    [branch] if(ContactB.w>0.5&&height>1&&all(uv>0)&&all(uv<1)) {
        const int texels=(int)ContactOrigin.z;
        const float2 cellCoord=uv*(float)texels;
        const int2 base=(int2)floor(cellCoord-0.5);
        const float2 within=cellCoord-0.5-(float2)base;
        const uint2 low=FieldTexel(base)/8,high=FieldTexel(base+1)/8;
        const uint pressed=FieldActive.Load(int3(low,0))|FieldActive.Load(int3(uint2(high.x,low.y),0))|FieldActive.Load(int3(uint2(low.x,high.y),0))|FieldActive.Load(int3(high,0));
        [branch] if(pressed!=0) {
            [unroll] for(uint i=0;i<4;++i) {
                const int2 corner=int2(i&1u,i>>1u);const int2 cell=base+corner;
                const float2 w2=1.0-abs((float2)corner-within);const float weight=w2.x*w2.y;
                if(all(cell>=0)&&all(cell<texels)) {
                    const uint2 texel=FieldTexel(cell);
                    const FieldCell c=FieldCells[texel.y*(uint)texels+texel.x];
                    if(c.Floor<FIELD_HEALED) {
                        const float2 lean=UnpackHalf2(c.Lean);const float strength=length(lean);
                        const bool front=strength>WAVE_LEAN-0.5;
                        const float mark=front?c.Ground-c.Floor:0.0;
                        const bool shout=mark>0.75*SHOUT_DIP;
                        const float shoutKeep=saturate(mark-SHOUT_DIP);
                        const bool frontTrail=front&&(shout?shoutKeep<0.999:mark>0.5*FRONT_TRAIL_DIP);
                        const float frontStrength=front?saturate(strength-WAVE_LEAN):1.0;
                        float2 dir=lerp(heading,strength>1e-4?lean/strength:heading,saturate(strength*4));
                        dir=dot(dir,dir)>1e-6?normalize(dir):heading;
                        const float ageNow=c.Age,agePrev=max(c.Age-ContactC.w,0.0);
                        const float heldNow=clamp(c.Floor+ContactC.y*ageNow-ContactC.x-p.z,0.0,height);
                        const float heldPrev=clamp(c.Floor+ContactC.y*agePrev-ContactC.x-p.z,0.0,height);
                        heldAt[i]=heldNow;
                        const bool touched=c.Floor-ContactC.x<p.z+height;
                        const bool trail=touched&&(shout?frontTrail:ContactE.y<0.999&&(!front||frontTrail));
                        const float kept=shout?1.0-frontStrength*(1.0-shoutKeep):ContactE.y,trailScale=shout?1.0:frontStrength;
                        const float trailNow=trail?TrailTipTo(ageNow,c.Held,kept)*trailScale:0,trailPrev=trail?TrailTipTo(agePrev,c.Held,kept)*trailScale:0;
                        const float lay=ContactC.z*frontStrength;
                        const float pressNow=shout?acos(saturate(1.0-frontStrength*(1.0-heldNow/height)))*ContactC.z:acos(heldNow/height)*lay;
                        const float pressPrev=shout?acos(saturate(1.0-frontStrength*(1.0-heldPrev/height)))*ContactC.z:acos(heldPrev/height)*lay;
                        const float tipNow=min(max(pressNow,trailNow),FOLD_LIMIT),tipPrev=min(max(pressPrev,trailPrev),FOLD_LIMIT);
                        angleNow+=tipNow*weight;anglePrev+=tipPrev*weight;
                        foldNow+=dir*(tipNow*weight);foldPrev+=dir*(tipPrev*weight);
                        if(c.Floor-c.Ground<SWAY_TOUCH&&ContactD.z>0&&(front||PushA.w<0.5)) {
                            const float energyNow=saturate(1.0-ageNow/ContactD.z),energyPrev=saturate(1.0-agePrev/ContactD.z);
                            const float scale=-ContactD.x/height*saturate(height/32.0)*weight*(front&&!frontTrail?1.0+3.0*frontStrength:1.0);
                            swayNow+=dir*(scale*energyNow*sin(6.2831853*ContactD.y*(1.0-energyNow)));
                            swayPrev+=dir*(scale*energyPrev*sin(6.2831853*ContactD.y*(1.0-energyPrev)));
                        }
                    }
                }
            }
        }
    }
    foldNow=angleNow>1e-4?(dot(foldNow,foldNow)>1e-8?normalize(foldNow):heading)*angleNow:0;
    foldPrev=anglePrev>1e-4?(dot(foldPrev,foldPrev)>1e-8?normalize(foldPrev):heading)*anglePrev:0;
    [branch] if(ContactE.z>0&&angleNow>1e-4) {
        const int texels=(int)ContactOrigin.z;
        const float2 cellCoord=((p.xy-ContactB.xy-ContactA.xy)/ContactA.z+0.5)*(float)texels;
        const float2 within=frac(cellCoord-0.5);
        const float2 rise=float2(lerp(heldAt[1]-heldAt[0],heldAt[3]-heldAt[2],within.y),lerp(heldAt[2]-heldAt[0],heldAt[3]-heldAt[1],within.x));
        const float slope=length(rise);
        if(slope>1e-3) {
            const float2 lean=rise/slope*(asin(saturate(ContactE.z/height))*saturate(slope/(height*0.25)));
            foldNow+=lean;foldPrev+=lean;
            const float now=length(foldNow),prev=length(foldPrev);
            if(now>FOLD_LIMIT)foldNow*=FOLD_LIMIT/now;
            if(prev>FOLD_LIMIT)foldPrev*=FOLD_LIMIT/prev;
        }
    }
}
float4 PushAt(float2 p) {
    const float2 rel=p-ContactB.xy;
    const float edge=PushB.x-max(abs(rel.x),abs(rel.y));
    float4 push=0;
    [branch] if(PushA.w>0.5&&ContactB.w>0.5&&edge>0) {
        const float2 uv=rel*PushA.z+PushA.xy;
        push=float4(PushNow.SampleLevel(PushSampler,uv,0).xy,PushPrev.SampleLevel(PushSampler,uv,0).xy)*saturate(edge/64.0);
    }
    return push;
}
)hlsl"
R"hlsl(
Blade MakeBlade(float3 position,uint seed,uint clump,float blades,float farFade,float distance,float growth,float edge,float scale,float widthBoost,float2 bendNow,float2 bendPrev,uint tint,bool contact,float gust,uint species,float4 dims,float coherence,float stiffness,bool events,float4 push) {
    uint phase=Hash(seed)>>8;int delta=(int)(Hash(clump+7)>>8)-(int)phase;
    if(delta>8388608)delta-=16777216;if(delta < -8388608)delta+=16777216;
    Blade blade;blade.root=position;blade.heading=((float)phase+(float)delta*coherence)*(6.2831853/16777216.0);
    blade.height=lerp(dims.x,dims.y,Random(seed+1))*growth*scale;
    blade.height*=1.0-0.55*TintChar(tint);
    float cutLevel=0,whole=blade.height,lost=0;
    [branch] if(MarksU.y!=0) {
        const float jitter=0.85+0.3*Random(seed+11);
        const float cap=CutAt(position.xy)*jitter;
        if(cap<blade.height&&blade.height>1e-3) {const float kept=clamp(cap/blade.height,0.06,1.0);cutLevel=round((1-kept)*127);blade.height*=1-cutLevel/127;}
        [branch] if(events&&EventsSetup.y!=0)lost=min(whole,CutBefore(position.xy)*jitter)-blade.height;
    }
    float outerWidth=Style.w<Distances.z&&distance>=Style.w?3.0+9.0*saturate((distance-Style.w)/(Distances.z-Style.w)):1.0;
    blade.width=lerp(dims.z,dims.w,Random(seed+2))*min(Density.x/blades,2.0)*outerWidth*farFade*growth*scale*widthBoost;
    blade.lean=blade.height*(0.3+Random(seed+3)*0.55)*(1+0.6*(1-edge));blade.phase=Random(seed+4)*6.2831853;
    blade.anchorDistance=distance;blade.edge=edge+2.0*(float)species+512.0*cutLevel;
    [branch] if(lost>0.5) {
        const float share=lost/max(whole,1e-3);
        Emit(position+float3(0,0,blade.height),1,float4(lost,blade.width,blade.heading,share),GrassColour(SpeciesRows[species],tint,(blade.height+0.5*lost)/max(whole,1e-3)),seed,CutVelocityAt(position.xy));
    }
    const float give=(0.7+0.6*Random(seed+7))*lerp(0.75,1.15,saturate(blade.height/max(dims.y,1.0)))/max(stiffness,0.01);
    blade.press=0;blade.pressPrev=0;blade.gustShade=f32tof16(gust)|0xFFFF0000u;
    [branch] if(contact) {
        float2 foldNow,foldPrev,swayNow,swayPrev;
        ContactAt(position,blade.height,float2(cos(blade.heading),sin(blade.heading)),foldNow,foldPrev,swayNow,swayPrev);
        if(any(foldNow!=0)||any(foldPrev!=0)||any(swayNow!=0)) {
            [branch] if(PushB.z>0) {
                float turnSin,turnCos;sincos((Random(seed+14)*2-1)*0.61*PushB.z,turnSin,turnCos);
                const float depth=Random(seed+15)<0.15*PushB.z?0.55:1-0.15*saturate(PushB.z)*Random(seed+16);
                foldNow=float2(foldNow.x*turnCos-foldNow.y*turnSin,foldNow.x*turnSin+foldNow.y*turnCos)*depth;
                foldPrev=float2(foldPrev.x*turnCos-foldPrev.y*turnSin,foldPrev.x*turnSin+foldPrev.y*turnCos)*depth;
            }
            const float heldNow=length(foldNow)/FOLD_LIMIT,heldPrev=length(foldPrev)/FOLD_LIMIT;
            bendNow=bendNow*(1-ContactD.w*heldNow)+swayNow/give;bendPrev=bendPrev*(1-ContactD.w*heldPrev)+swayPrev/give;
            uint ignored;Stats.InterlockedAdd(188,1,ignored);
        }
        [branch] if(any(push!=0)) {
            const float share=(0.75+0.5*Random(seed+13))*saturate(blade.height/16.0);
            foldNow+=push.xy*share;foldPrev+=push.zw*share;
        }
        blade.press=PackHalf2(foldNow);blade.pressPrev=PackHalf2(foldPrev);
    }
    blade.windNow=PackHalf2(bendNow*give);blade.windPrev=PackHalf2(bendPrev*give);blade.tint=Bloodied(tint,position.xy,seed);return blade;
}
[numthreads(256,1,1)] void Expand(uint3 thread:SV_DispatchThreadID) {
    uint i=thread.x;if(i>=RootCount)return;
    uint4 counts=Counts[i];if(!any(counts))return;
    uint lod=counts.x?0:counts.y?1:counts.z?2:3;
    uint4 totals=Totals();uint4 quotas=Quotas(totals);
    uint requested=Prefix[i][lod]+Offsets[i/256][lod];
    uint output=requested,count=counts[lod];
    float widthBoost=1;
    if(quotas[lod]<totals[lod]) {
        float ratio=(float)quotas[lod]/(float)totals[lod];
        output=min(quotas[lod],(uint)floor((float)requested*ratio));
        uint end=min(quotas[lod],(uint)floor((float)(requested+count)*ratio));
        count=end-output;
        widthBoost=min(1.5,sqrt((float)totals[lod]/max((float)quotas[lod],1.0)));
    }
    if(!count)return;
    uint base=lod==0?0:lod==1?quotas.x:lod==2?quotas.x+quotas.y:quotas.x+quotas.y+quotas.z;
    Root root=Roots[i];
    float d=length(root.position.xy-Camera.xy);
    const uint underGrass=root.species>>16;
    const uint species=min(underGrass>0&&PlantOf(root)>0?underGrass-1:root.species&0xFFFFu,255u);
    const Species sp=SpeciesRows[species];
    if(Thinning.w>0.5) {
        const float weight=d<=Thinning.x?1.0:(Thinning.x/d)*(Thinning.x/d);
        widthBoost*=min(Thinning.z,1.0/max(min(1.0,Thinning.y*weight),1e-3));
    }
    if(root.spawnTime<0)widthBoost*=HandoverWidth(d);
    [branch] if(NearThinB.y>0.5&&root.spawnTime>=0) {
        const float s=NearScale(root.position.xy);
        widthBoost*=saturate((s-RootRank(root.seed))/(NearThinA.w*s))*min(NearThinB.x,1.0/max(NearCoverage(s,NearThinA.w),1e-3));
    }
    float blades=BladeCount(d);
    const float clumpBlades=blades*SteepBlades(root.normal.z);
    float farFade=saturate((Distances.z-d)/(Distances.z*(lod==3?0.05:0.15)));
    if(Style.z>0)farFade*=saturate((d-Style.y)/Style.z);
    float growth=1;
    if(root.spawnTime>=0) {
        float birth=saturate((Camera.w-root.spawnTime)/0.35);growth=birth*birth*(3-2*birth);
        farFade*=saturate((Density.z-d)/(Density.z*0.2));
        widthBoost*=BirthFade(root);
    }
    float age=saturate((Camera.w-root.groundTime)/0.35);
    float radius=root.spread*age*age*(3-2*age)*0.70710678;
    const bool marked=ObjectsA.w>1.5&&UnderObject(root.position);
    const float2 burn=BurnAt(root.position.xy);
    const uint tint=PackTint(ClumpPatch(root.position.xy),burn,marked);
    const bool events=EventsSetup.w!=0;
    [branch] if(events&&EventsSetup.z!=0) {
        const float taken=burn.x-BurnBefore(root.position.xy);
        if(taken>0.1)Emit(root.position,2,float4(sp.dims.y*growth*root.scale,root.spread,(float)count,taken),GrassColour(sp,tint,0.5),root.seed,float3(0,0,0));
    }
    float2 bendNow=0,bendPrev=0;float gust=0;
    [branch] if(WindShape.w>0.5) {
        AirBend(root.position+float3(0,0,sp.dims.y*0.5),root.seed,bendNow,bendPrev,gust);
    }
    if(output==0) {
        Blade probe=MakeBlade(root.position,root.seed,root.seed,blades,farFade,d,growth,root.edge,root.scale,widthBoost,bendNow,bendPrev,tint,false,gust,species,sp.dims,sp.style.x,sp.extra.y,false,float4(0,0,0,0));
        Stats.Store4(32+lod*32,asuint(float4(probe.height,probe.width,Camera.w,root.spawnTime)));
        Stats.Store4(48+lod*32,asuint(float4(root.position,d)));
    }
    const bool contact=ContactB.w>0.5&&lod==0&&length(root.position.xy-ContactB.xy)<ContactA.z*0.5+64;
    float4 push=0;
    [branch] if(contact&&PushA.w>0.5)push=PushAt(root.position.xy);
    float lift=0;int cascade=-1;
    [branch] if(ShadowLight.w>0.5&&d<ShadowExtra.x)cascade=ShadowCascade(root.position+float3(0,0,sp.dims.y*0.5),lift);
    for(uint b=0;b<count;++b) {
        const uint seed=root.seed+b*0x9e3779b9u;
        float3 position=root.position;
        [branch] if(radius>0) {
            const float2 offset=float2(Random(seed+5)*2-1,Random(seed+6)*2-1)*radius;
            position+=float3(offset,-dot(root.normal.xy,offset)/max(root.normal.z,0.17364818));
        }
        Blade made=MakeBlade(position,seed,root.seed,blades,farFade*saturate(clumpBlades-b),d,growth,root.edge,root.scale,widthBoost,bendNow,bendPrev,tint,contact,gust,species,sp.dims,sp.style.x,sp.extra.y,events,push);
        [branch] if(cascade>=0)made.gustShade=(made.gustShade-((made.gustShade>>16)<<16))|(BladeShade(made,(uint)cascade,lift)<<16);
        OutBlades[base+output+b]=made;
    }
}
)hlsl"
R"hlsl(
bool PressedNow(float3 p,float height) {
    const float2 uv=(p.xy-ContactB.xy-ContactA.xy)/ContactA.z+0.5;
    if(!(ContactB.w>0.5&&ContactOrigin.w>0&&all(uv>0)&&all(uv<1)))return false;
    const int texels=(int)ContactOrigin.z;
    const uint2 texel=FieldTexel((int2)floor(uv*(float)texels));
    if(FieldActive.Load(int3(texel/8,0))==0)return false;
    const FieldCell c=FieldCells[texel.y*(uint)texels+texel.x];
    const float step=max(ContactC.w,0.0);
    return c.Floor<FIELD_HEALED&&c.Age<=0&&c.Held>0&&c.Held<=step*1.001+1e-5&&length(UnpackHalf2(c.Lean))<WAVE_LEAN-0.5&&c.Floor-ContactC.x<p.z+height;
}
bool MoverAt(float2 p,out float2 velocity) {
    velocity=0;float best=1e30;
    const uint count=min(ContactOrigin.w,64u);
    for(uint i=0;i<count;++i) {
        const Mover m=Movers[i];
        if(any(p<m.box.xy-4)||any(p>m.box.zw+4))continue;
        const float2 centre=0.5*(m.box.xy+m.box.zw);const float d=dot(p-centre,p-centre);
        if(d<best) {best=d;velocity=m.velocity.xy;}
    }
    return best<1e30;
}
RWStructuredBuffer<uint4> PlantMotion : register(u5);
static const float PLANT_EASE_DOWN=5.0,PLANT_EASE_UP=2.2,PLANT_EASE_DAMPING=0.45,PLANT_EASE_STALE=0.25;
static const float PLANT_TAP_SHARE=0.5,PLANT_TAP_REACH=24.0;
float2 PlantHeading(uint seed) {float s,c;sincos(Random(seed+21u)*6.2831853,s,c);return float2(c,s);}
void PlantContact(uint slot,uint seed,float3 root,float height,float radius,out float2 foldNow,out float2 foldPrev,out float2 swayNow,out float2 swayPrev) {
    const float2 heading=PlantHeading(seed);
    ContactAt(root,height,heading,foldNow,foldPrev,swayNow,swayPrev);
    [branch] if(PushB.w>0) {
        float2 target=foldNow;float angle=length(foldNow);
        const float reach=min(radius*PLANT_TAP_SHARE,PLANT_TAP_REACH);
        [branch] if(reach>1.0) {
            [loop] for(uint k=0;k<4;++k) {
                const float2 offset=(k==0?heading:k==1?float2(-heading.y,heading.x):k==2?-heading:float2(heading.y,-heading.x))*reach;
                float2 now,prev,ignoredNow,ignoredPrev;
                ContactAt(root+float3(offset,0),height,heading,now,prev,ignoredNow,ignoredPrev);
                target+=now;angle+=length(now);
            }
            angle*=0.2;
            target=angle>1e-4?(dot(target,target)>1e-8?normalize(target):heading)*angle:0;
        }
        const uint4 state=PlantMotion[slot];
        const float dt=Camera.w-asfloat(state.y);
        const bool live=state.x==seed&&dt>=0&&dt<=PLANT_EASE_STALE;
        float2 fold=live?UnpackHalf2(state.z):target,rate=live?UnpackHalf2(state.w):0;
        const float2 before=fold;
        const uint steps=live?min((uint)ceil(dt*120.0),4u):0u;
        const float h=steps>0?dt/(float)steps:0.0;
        const float pace=6.2831853/PushB.w;
        [loop] for(uint s=0;s<steps;++s) {
            const bool pressing=dot(target,target)>dot(fold,fold)+1e-4;
            const float omega=pace*(pressing?PLANT_EASE_DOWN:PLANT_EASE_UP),zeta=pressing?1.0:PLANT_EASE_DAMPING;
            rate=(rate+h*omega*omega*(target-fold))/(1+2*zeta*omega*h+omega*omega*h*h);
            fold+=h*rate;
        }
        foldNow=fold;foldPrev=steps>0||!live?before:fold-rate*max(ContactC.w,0.0);
        PlantMotion[slot]=uint4(seed,asuint(Camera.w),PackHalf2(fold),PackHalf2(rate));
    }
}
static const float PLANT_BRUSH_SHARE=0.8,PLANT_BRUSH_REACH=40.0,PLANT_RUSTLE_RATE=4.0,PLANT_RUSTLE_MOST=1.5;
float4 PlantBrush(float2 root,float radius,float2 heading,out float rustle) {
    float4 sum=0;float2 weight=0;
    const float reach=min(radius*PLANT_BRUSH_SHARE,PLANT_BRUSH_REACH);
    const float2 diagonal=float2(heading.x-heading.y,heading.x+heading.y)*0.70710678;
    [loop] for(uint k=0;k<5;++k) {
        const float2 offset=k==0?float2(0,0):(k==1?diagonal:k==2?float2(-diagonal.y,diagonal.x):k==3?-diagonal:float2(diagonal.y,-diagonal.x))*reach;
        const float4 push=PushAt(root+offset);
        const float2 w=float2(length(push.xy),length(push.zw))+0.02;
        sum+=push*w.xxyy;weight+=w;
    }
    const float4 brush=sum/weight.xxyy*PushB.y;
    rustle=saturate(length(brush.xy-brush.zw)/max(ContactC.w,1.0/240.0)/PLANT_RUSTLE_RATE)*PLANT_RUSTLE_MOST;
    return brush;
}
float PlantNext(float d,uint lod) {
    if(lod>=2)return 0;
    const float boundary=lod==0?Distances.x:Distances.y;
    return saturate((d-boundary*(1-PlantBlend))/(boundary*PlantBlend));
}
uint PlantSlot(uint plant,uint variant,uint lod) {
    const uint bin=(plant-1)*12+variant*3+lod;
    uint slot;PlantCounts.InterlockedAdd(bin*4,1,slot);
    uint ignored;Stats.InterlockedAdd(192+lod*4,1,ignored);
    return (bin<<20)|min(slot,0xFFFFFu);
}
[numthreads(256,1,1)] void PlantCount(uint3 thread:SV_DispatchThreadID) {
    const uint i=thread.x;if(i>=RootCount)return;
    uint2 codes=0xFFFFFFFFu;
    const Root root=Roots[i];
    const uint plant=root.tile<TileCount?PlantOf(root):0;
    [branch] if(plant>0) {
        const PlantInfo info=Plants[plant-1];
        const float d=length(root.position.xy-Camera.xy);
        bool under=false;
        [branch] if(ObjectsA.w>0.5&&Visible[root.tile])under=UnderObject(root.position);
        const float pick=Random(root.seed^0x5BD1E995u),burnNow=BurnAt(root.position.xy).x;
        const bool cutNow=CutAt(root.position.xy)<info.shape.x*0.6,burntNow=pick<0.9*Char(burnNow);
        const bool burnt=burntNow||cutNow;
        [branch] if(EventsSetup.w!=0&&(EventsSetup.y!=0||EventsSetup.z!=0)&&Visible[root.tile]&&d<Distances.z) {
            const bool cutWas=EventsSetup.y!=0?CutBefore(root.position.xy)<info.shape.x*0.6:cutNow;
            const float burnWas=EventsSetup.z!=0?BurnBefore(root.position.xy):burnNow;
            const bool burntWas=pick<0.9*Char(burnWas);
            if(!cutWas&&!burntWas) {
                if(cutNow)Emit(root.position,3,float4(info.shape.x,info.shape.y,0,1),info.extra.yzw,root.seed,CutVelocityAt(root.position.xy));
                else if(burntNow)Emit(root.position,4,float4(info.shape.x,info.shape.y,0,burnNow-burnWas),info.extra.yzw,root.seed,float3(0,0,0));
            }
        }
        [branch] if(EventsSetup.w!=0&&!burnt&&Visible[root.tile]&&d<Distances.z&&PressedNow(root.position,info.shape.x)) {
            float2 velocity;
            if(MoverAt(root.position.xy,velocity))Emit(root.position,5,float4(info.shape.x,info.shape.y,length(velocity),info.bloom.x),info.extra.yzw,root.seed,float3(velocity,0));
        }
        if(Visible[root.tile]&&!under&&!burnt&&d>=Style.y&&d<Distances.z&&(root.spawnTime<0||d<Density.z)&&NearFade(root)>0&&PlantVisible(root,info)) {
            const uint variant=Hash(root.seed^0x68E31DA4u)%max((uint)(info.shape.z+0.5),1u);
            const uint lod=d<Distances.x?0:d<Distances.y?1:2;
            const float next=PlantNext(d,lod);
            if(next<1)codes.x=PlantSlot(plant,variant,lod);
            if(next>0)codes.y=PlantSlot(plant,variant,lod+1);
        }
    }
    PlantSlots[i]=codes;
}
[numthreads(256,1,1)] void PlantArguments(uint lane:SV_GroupIndex) {
    const uint share=(PlantSetup.x+255)/256,begin=lane*share,end=min(begin+share,PlantSetup.x);
    uint4 sum=0;for(uint b=begin;b<end;++b)sum.x+=PlantCounts.Load(b*4);
    uint offset=min(InclusiveScan(lane,sum).x-sum.x,PlantSetup.y);
    for(uint bin=begin;bin<end;++bin) {
        const uint count=PlantCounts.Load(bin*4);
        const uint kept=offset<PlantSetup.y?min(count,PlantSetup.y-offset):0;
        const uint k=bin%12;const uint4 r=Plants[bin/12].ranges[k>>1];
        PlantArgs.Store4(bin*16,uint4((k&1)?r.w:r.y,kept,0,0));
        PlantOffsets[bin]=offset;offset+=kept;
        if(kept<count) {uint ignored;Stats.InterlockedAdd(204,count-kept,ignored);}
    }
}
[numthreads(256,1,1)] void PlantEmit(uint3 thread:SV_DispatchThreadID) {
    const uint i=thread.x;if(i>=RootCount)return;
    const uint2 codes=PlantSlotsIn[i];if(codes.x==0xFFFFFFFFu&&codes.y==0xFFFFFFFFu)return;
    const uint bin=(codes.x!=0xFFFFFFFFu?codes.x:codes.y)>>20;
    const Root root=Roots[i];const PlantInfo info=Plants[bin/12];
    const float d=length(root.position.xy-Camera.xy);
    float scale=NearFade(root);
    if(root.spawnTime>=0) {const float birth=saturate((Camera.w-root.spawnTime)/0.35);scale*=birth*birth*(3-2*birth)*BirthFade(root);scale*=saturate((Density.z-d)/(Density.z*0.2));}
    if(Style.z>0)scale*=saturate((d-Style.y)/Style.z);
    float2 bendNow=0,bendPrev=0;float gust=0;
    [branch] if(WindShape.w>0.5) {
        AirBend(root.position+float3(0,0,info.shape.x*0.5),root.seed,bendNow,bendPrev,gust);
    }
    float2 foldNow=0,foldPrev=0;
    [branch] if(ContactB.w>0.5&&length(root.position.xy-ContactB.xy)<ContactA.z*0.5+64) {
        float2 swayNow,swayPrev;
        PlantContact(i,root.seed,root.position,max(info.shape.x,8.0),info.shape.y,foldNow,foldPrev,swayNow,swayPrev);
        float rustle;const float4 brush=PlantBrush(root.position.xy,info.shape.y,PlantHeading(root.seed),rustle);
        bendNow+=swayNow+brush.xy;bendPrev+=swayPrev+brush.zw;gust+=rustle;
    }
    PlantInstance o;
    o.position=root.position;o.seed=root.seed;
    o.windNow=PackHalf2(bendNow);o.windPrev=PackHalf2(bendPrev);o.pressNow=PackHalf2(foldNow);o.pressPrev=PackHalf2(foldPrev);
    o.scale=scale;o.tint=Bloodied(PackTint(ClumpPatch(root.position.xy),BurnAt(root.position.xy),false),root.position.xy,root.seed);o.gust=gust;
    o.shade=255u;
    const uint lod=d<Distances.x?0:d<Distances.y?1:2;const float next=PlantNext(d,lod);
    [unroll] for(uint k=0;k<2;++k) {
        const uint code=k==0?codes.x:codes.y;if(code==0xFFFFFFFFu)continue;
        const uint index=PlantOffsetsIn[code>>20]+(code&0xFFFFFu);if(index>=PlantSetup.y)continue;
        o.dither=k==0?PackHalf2(float2(0,1-next)):PackHalf2(float2(1-next,1.001));
        PlantInstances[index]=o;
    }
}
)hlsl"
R"hlsl(
struct MeshType {float4 shape;uint4 draw;};
StructuredBuffer<MeshType> MeshTypes : register(t12);
StructuredBuffer<uint> MeshSlotsIn : register(t13);
StructuredBuffer<uint> MeshOffsetsIn : register(t14);
RWByteAddressBuffer MeshCounts : register(u0);
RWStructuredBuffer<uint> MeshSlots : register(u1);
RWByteAddressBuffer MeshArgs : register(u2);
RWStructuredBuffer<uint> MeshOffsets : register(u3);
RWByteAddressBuffer MeshInstances : register(u4);
float MeshLargest(Root root,MeshType type) {return root.scale*(1+type.shape.z);}
bool MeshVisible(Root root,MeshType type) {
    if(Distances.w<0.5)return true;
    const float size=MeshLargest(root,type),h=type.shape.x*size,reach=type.shape.y*size+h*0.15+8;
    const float3 center=root.position-Adjust.xyz+float3(0,0,h*0.5);
    const float3 extent=float3(reach,reach,h*0.5+16);
    [unroll] for(uint plane=0;plane<6;++plane) {
        const float radius=dot(abs(Planes[plane].xyz),extent);
        if(dot(Planes[plane],float4(center,1)) < -radius-0.0001*(1+radius))return false;
    }
    return true;
}
[numthreads(256,1,1)] void MeshCount(uint3 thread:SV_DispatchThreadID) {
    const uint i=thread.x;if(i>=RootCount)return;
    uint code=0xFFFFFFFFu;
    const Root root=Roots[i];
    [branch] if(MeshSetup.w!=0&&root.tile<TileCount&&root.species<MeshSetup.x&&Visible[root.tile]!=0) {
        const MeshType type=MeshTypes[root.species];
        if(type.draw.y!=0&&length(root.position.xy-Camera.xy)<MeshRange.x&&MeshVisible(root,type)) {
            MeshCounts.InterlockedAdd(root.species*4,1,code);
            uint ignored;Stats.InterlockedAdd(192,1,ignored);
        }
    }
    MeshSlots[i]=code;
}
[numthreads(1,1,1)] void MeshArguments() {
    uint offset=0;
    for(uint t=0;t<MeshSetup.x;++t) {
        const uint count=MeshCounts.Load(t*4);
        const uint kept=offset<MeshSetup.y?min(count,MeshSetup.y-offset):0;
        MeshArgs.Store4(t*20,uint4(MeshTypes[t].draw.x,kept,0,0));MeshArgs.Store(t*20+16,offset);
        MeshOffsets[t]=offset;offset+=kept;
        if(kept<count) {uint ignored;Stats.InterlockedAdd(204,count-kept,ignored);}
    }
}
[numthreads(256,1,1)] void MeshEmit(uint3 thread:SV_DispatchThreadID) {
    const uint i=thread.x;if(i>=RootCount)return;
    const uint slot=MeshSlotsIn[i];if(slot==0xFFFFFFFFu)return;
    const Root root=Roots[i];
    const uint index=MeshOffsetsIn[root.species]+slot;if(index>=MeshSetup.y)return;
    const MeshType type=MeshTypes[root.species];
    const float d=length(root.position.xy-Camera.xy);
    const float t=saturate((MeshRange.x-d)/max(MeshRange.x-MeshRange.y,1.0));
    const float fade=t*t*(3-2*t)*BirthFade(root);
    const float yaw=Random(root.seed+101u)*6.2831853;
    const float size=root.scale*(1+type.shape.z*(Random(root.seed+102u)*2-1));
    const float tint=1+type.shape.w*(Random(root.seed+103u)-0.5)*0.6;
    const float phase=Random(root.seed+104u);
    const float h=max(type.shape.x*size,8.0);
    float2 bendNow=0,bendPrev=0;
    [branch] if(WindShape.w>0.5) {
        float gust;AirBend(root.position+float3(0,0,h*0.5),root.seed,bendNow,bendPrev,gust);
    }
    float2 foldNow=0,foldPrev=0;
    [branch] if(ContactB.w>0.5&&length(root.position.xy-ContactB.xy)<ContactA.z*0.5+64) {
        float2 swayNow,swayPrev;
        PlantContact(i,root.seed,root.position,h,type.shape.y*size,foldNow,foldPrev,swayNow,swayPrev);
        float rustle;const float4 brush=PlantBrush(root.position.xy,type.shape.y*size,PlantHeading(root.seed),rustle);
        bendNow+=swayNow+brush.xy;bendPrev+=swayPrev+brush.zw;
    }
    const uint shade=255u;
    MeshInstances.Store4(index*64,asuint(float4(root.position,yaw)));
    MeshInstances.Store4(index*64+16,asuint(float4(size,tint,phase,fade)));
    MeshInstances.Store4(index*64+32,uint4(PackHalf2(bendNow),PackHalf2(bendPrev),PackHalf2(foldNow),PackHalf2(foldPrev)));
    MeshInstances.Store4(index*64+48,uint4(shade,BloodOn(root.position.xy,root.seed),0,0));
}
)hlsl";
}
