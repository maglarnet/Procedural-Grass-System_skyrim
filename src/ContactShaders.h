// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char ContactUpdateSource[]=R"hlsl(
static const float FIELD_HEALED=1.0e6;
static const uint TILE_CELLS=8;
static const float EDGE_RISE=96.0;
static const uint MAX_BOXES=64;
static const uint MAX_WAVES=32;
static const float WAVE_LEAN=2.0;
static const float FRONT_TRAIL_DIP=0.5,SHOUT_DIP=1.0;
struct FieldCell {float Floor;float Ground;uint Lean;float Age;float Held;};
uint PackLean(float2 lean) {return f32tof16(lean.x)|(f32tof16(lean.y)<<16);}
float2 UnpackLean(uint packed) {return float2(f16tof32(packed&0xFFFF),f16tof32(packed>>16));}
cbuffer FieldUpdate : register(b0) {
    float2 PosOffset; uint2 ArrayOrigin; int2 ValidMargin; float TimeDelta; uint BoxCount;
    float HealRate; float EdgeSoftness; float MinFootprint; float WakeSpread; uint Texels; float CellSize; uint WaveCount; float UpdatePad;
};
struct Box {float2 MinExtent;float2 MaxExtent;uint IndexStart;uint IndexEnd;float2 Motion;float GroundZ;float WidthScale;float FootprintCap;float Lay;};
struct Wave {float2 Origin;float GroundZ;float Strength;float2 Slope;float2 Band;float2 Axis;float Width;float Spread;float2 Fade;float Trail;float Keep;};
StructuredBuffer<Box> Boxes : register(t0);
StructuredBuffer<float4> Shapes : register(t1);
StructuredBuffer<uint> Tiles : register(t2);
StructuredBuffer<Wave> Waves : register(t3);
RWStructuredBuffer<FieldCell> Cells : register(u0);
RWTexture2D<uint> Active : register(u1);
static const float LEAN_RESPONSE=10.0;
groupshared Box SharedBoxes[MAX_BOXES];
groupshared Wave SharedWaves[MAX_WAVES];
groupshared uint TilePressed;
[numthreads(8,8,1)] void ContactUpdate(uint3 groupId:SV_GroupID,uint3 local:SV_GroupThreadID,uint groupIndex:SV_GroupIndex) {
    const uint entry=Tiles[groupId.x];
    const uint2 tile=uint2(entry&0xFF,(entry>>8)&0xFF);
    const bool settle=((entry>>16)&1)!=0;
    const uint boxCount=min(BoxCount,MAX_BOXES);
    const uint waveCount=min(WaveCount,MAX_WAVES);
    if(groupIndex<boxCount)SharedBoxes[groupIndex]=Boxes[groupIndex];
    if(groupIndex<waveCount)SharedWaves[groupIndex]=Waves[groupIndex];
    if(groupIndex==0)TilePressed=0;
    GroupMemoryBarrierWithGroupSync();
    const uint2 texel=tile*TILE_CELLS+local.xy;
    const uint index=texel.y*Texels+texel.x;
    const int size=(int)Texels;
    const int2 cell=(int2)((texel+(uint)size-ArrayOrigin)%(uint)size);
    const float2 centre=(float2(cell)+0.5-(float)size*0.5)*CellSize+PosOffset;
    const int2 validMin=max(int2(0,0),ValidMargin);
    const int2 validMax=int2(size-1,size-1)+min(int2(0,0),ValidMargin);
    const bool valid=all(cell>=validMin)&&all(cell<=validMax);
    FieldCell c;c.Floor=FIELD_HEALED;c.Ground=0.0;c.Lean=0;c.Age=0.0;c.Held=0.0;
    bool fresh=true;float healed=FIELD_HEALED;
    if(valid) {
        c=Cells[index];fresh=c.Floor>=FIELD_HEALED;
        c.Age+=max(TimeDelta,0.0);
        healed=min(c.Floor+max(HealRate,0.0)*c.Age,FIELD_HEALED);
    }
    float pressZ=FIELD_HEALED;float pressGround=0.0;float2 leanSum=0.0;float maskSum=0.0;
    const float minFootprint=max(MinFootprint,2.0);
    for(uint i=0;i<boxCount;++i) {
        const Box box=SharedBoxes[i];
        if(any(centre<box.MinExtent)||any(centre>box.MaxExtent))continue;
        const float2 sweep=box.Motion;const float sweepLengthSq=dot(sweep,sweep);
        for(uint j=box.IndexStart;j<box.IndexEnd;++j) {
            const float4 shape=Shapes[j];const float radius=shape.w;
            const float footprint=clamp(radius*box.WidthScale,minFootprint,max(box.FootprintCap,minFootprint));
            const float2 start=shape.xy-sweep;
            const float t=sweepLengthSq>1e-4?saturate(dot(centre-start,sweep)/sweepLengthSq):1.0;
            const float2 closest=start+sweep*t;
            const float dist=distance(closest,centre);
            if(dist<footprint) {
                const float feather=max(footprint*saturate(EdgeSoftness),4.5);
                const float mask=1.0-smoothstep(footprint-feather,footprint,dist);
                const float candidate=box.GroundZ+(1.0-mask)*max(radius,EDGE_RISE);
                if(candidate<pressZ) {pressZ=candidate;pressGround=box.GroundZ;}
                const float reach=saturate(dist/footprint);
                const float2 outward=dist>1e-3?(centre-closest)/dist:0.0;
                float2 direction=outward*reach;
                if(sweepLengthSq>1e-4) {
                    const float2 along=sweep*rsqrt(sweepLengthSq)+outward*(max(WakeSpread,0.0)*reach);
                    direction=along*rsqrt(max(dot(along,along),1e-6));
                }
                leanSum+=direction*mask*box.Lay;maskSum+=mask;
            }
        }
    }
    float waveStrength=0.0;float waveGround=0.0;float2 waveDirection=0.0;float waveMark=0.0;
    for(uint w=0;w<waveCount;++w) {
        const Wave wave=SharedWaves[w];
        const float2 rel=centre-wave.Origin;const float dist=length(rel);
        const bool cone=dot(wave.Axis,wave.Axis)>0.25;
        const float along=cone?dot(rel,wave.Axis):dist;
        const float lateral=cone?abs(dot(rel,float2(-wave.Axis.y,wave.Axis.x))):0.0;
        const bool inside=along>=wave.Band.x&&along<=wave.Band.y&&lateral<=wave.Width+max(along,0.0)*wave.Spread;
        const float strength=inside?wave.Strength*(1.0-smoothstep(wave.Fade.x,wave.Fade.y,dist)):0.0;
        if(strength>waveStrength) {
            waveStrength=strength;waveGround=wave.GroundZ+dot(wave.Slope,rel);
            waveDirection=dist>1e-3?rel/dist:(cone?wave.Axis:float2(1,0));
            waveMark=wave.Keep>=0.0?SHOUT_DIP+(wave.Trail>0.5?saturate(wave.Keep):1.0):(wave.Trail>0.5?FRONT_TRAIL_DIP:0.0);
        }
    }
    const bool front=waveStrength>0.02&&waveGround-waveMark<=healed&&!(pressZ<=waveGround);
    if(front) {
        const float2 previous=UnpackLean(c.Lean);const float previousLength=length(previous);
        const bool previousFront=!fresh&&c.Age<1.0&&previousLength>WAVE_LEAN-0.5;
        const float previousStrength=previousFront?saturate(previousLength-WAVE_LEAN):0.0;
        float mark=waveMark;
        if(previousFront) {
            const float was=c.Ground-c.Floor;
            if(was>0.75*SHOUT_DIP)mark=mark>0.75*SHOUT_DIP?min(mark,was):was;
            else if(was>0.5*FRONT_TRAIL_DIP&&mark<0.5*FRONT_TRAIL_DIP)mark=FRONT_TRAIL_DIP;
        }
        c.Floor=waveGround-mark;c.Ground=waveGround;
        c.Lean=PackLean(waveDirection*(WAVE_LEAN+max(waveStrength,previousStrength)));
        c.Held=!fresh&&c.Age<=2.0*max(TimeDelta,0.0)+0.05?c.Held+max(TimeDelta,0.0):max(TimeDelta,0.0);
        c.Age=0.0;
    }
    else if(pressZ<FIELD_HEALED&&pressZ<=healed) {
        c.Floor=pressZ;c.Ground=pressGround;
        const float2 pressLean=leanSum/max(maskSum,1.0);
        const float2 previous=UnpackLean(c.Lean);
        const bool wasFront=length(previous)>WAVE_LEAN-0.5;
        c.Lean=PackLean(fresh||wasFront?pressLean:lerp(previous,pressLean,saturate(TimeDelta*LEAN_RESPONSE)));
        c.Held=!fresh&&c.Age<=2.0*max(TimeDelta,0.0)+0.05?c.Held+max(TimeDelta,0.0):max(TimeDelta,0.0);
        c.Age=0.0;
    } else if(settle) {c.Floor=FIELD_HEALED;c.Ground=0.0;c.Lean=0;c.Age=0.0;c.Held=0.0;}
    Cells[index]=c;
    if(c.Floor<FIELD_HEALED)InterlockedOr(TilePressed,1u);
    GroupMemoryBarrierWithGroupSync();
    if(groupIndex==0)Active[tile]=TilePressed;
}
)hlsl";
inline constexpr char PushUpdateSource[]=R"hlsl(
static const uint MAX_PUSH_BOXES=64;
struct PushBox {float2 MinExtent;float2 MaxExtent;uint IndexStart;uint IndexEnd;float2 Velocity;float GroundZ;float WidthScale;float FootprintCap;float Strength;};
cbuffer PushUpdate : register(b0) {
    float2 PosOffset; uint2 WindowTexel;
    int2 Shift; float TimeDelta; uint BoxCount;
    uint Texels; float CellSize; uint Reset; uint Steps;
    float Stiffness; float Damping; float HoldStiffness; float HoldDamping;
    float Coupling; float Angle; float MaxAngle; float Reach;
    float BowSeconds; float BowMax; float MinFootprint; float Height;
    float SpeedFull; float Still; float2 PushPad;
};
StructuredBuffer<PushBox> PushBoxes : register(t0);
StructuredBuffer<float4> Shapes : register(t1);
Texture2D<float4> PushBefore : register(t2);
RWTexture2D<float4> PushAfter : register(u0);
groupshared PushBox SharedPush[MAX_PUSH_BOXES];
bool WasHeld(int2 local) {const int2 before=local+Shift;return Reset==0&&all(before>=0)&&all(before<(int)Texels);}
[numthreads(8,8,1)] void PushUpdate(uint3 thread:SV_DispatchThreadID,uint groupIndex:SV_GroupIndex) {
    const uint boxCount=min(BoxCount,MAX_PUSH_BOXES);
    if(groupIndex<boxCount)SharedPush[groupIndex]=PushBoxes[groupIndex];
    GroupMemoryBarrierWithGroupSync();
    if(any(thread.xy>=Texels))return;
    const int n=(int)Texels;
    const uint2 texel=thread.xy;
    const int2 local=(int2)((texel+Texels-WindowTexel)%Texels);
    const float2 centre=((float2)local+0.5)*CellSize+PosOffset;
    float4 state=0;
    if(WasHeld(local))state=PushBefore.Load(int3(texel,0));
    float2 around=0;
    [unroll] for(uint k=0;k<4;++k) {
        const int2 offset=k==0?int2(1,0):k==1?int2(-1,0):k==2?int2(0,1):int2(0,-1);
        const int2 next=local+offset;
        const bool inside=all(next>=0)&&all(next<n)&&WasHeld(next);
        const float2 there=PushBefore.Load(int3((uint2)((int2)(texel+Texels)+offset)%Texels,0)).xy;
        around+=inside?there:state.xy;
    }
    around*=0.25;
    float2 target=0;float most=0,hold=0;
    const float least=max(MinFootprint,2.0);
    for(uint i=0;i<boxCount;++i) {
        const PushBox box=SharedPush[i];
        if(any(centre<box.MinExtent)||any(centre>box.MaxExtent))continue;
        const float speed=length(box.Velocity);
        const float2 forward=speed>1.0?box.Velocity/speed:float2(0,0);
        const float moving=saturate(speed/max(SpeedFull,1.0));
        const float2 bow=forward*min(speed*BowSeconds,BowMax);
        const float bowSq=dot(bow,bow);
        for(uint j=box.IndexStart;j<box.IndexEnd;++j) {
            const float4 shape=Shapes[j];
            const float footprint=clamp(shape.w*box.WidthScale,least,max(box.FootprintCap,least));
            const float radius=footprint+max(Reach,0.0);
            const float along=bowSq>1e-4?saturate(dot(centre-shape.xy,bow)/bowSq):0.0;
            const float2 rel=centre-(shape.xy+bow*along);
            const float dist=length(rel);
            if(dist>=radius)continue;
            const float high=saturate(1.0-max(shape.z-shape.w-box.GroundZ,0.0)/max(Height,1.0));
            const float mask=(1.0-smoothstep(footprint*0.4,radius,dist))*high;
            float2 direction=(dist>1e-3?rel/dist:forward)+forward*(0.6*moving);
            const float lengthSq=dot(direction,direction);
            direction=lengthSq>1e-6?direction*rsqrt(lengthSq):float2(0,0);
            const float strength=mask*box.Strength*lerp(Still,1.0,moving);
            target+=direction*strength;most=max(most,strength);hold=max(hold,mask);
        }
    }
    const float total=length(target);
    if(total>most&&total>1e-6)target*=most/total;
    target*=Angle;
    const float lean=length(target);
    if(lean>MaxAngle)target*=MaxAngle/lean;
    const float stiffness=lerp(Stiffness,HoldStiffness,hold),damping=lerp(Damping,HoldDamping,hold);
    const uint steps=clamp(Steps,1u,8u);
    const float dt=max(TimeDelta,0.0)/(float)steps;
    float2 d=state.xy,v=state.zw;
    for(uint s=0;s<steps;++s) {
        const float2 force=stiffness*(target-d)+Coupling*(around-d);
        v=(v+dt*force)/(1.0+dt*damping);
        d+=dt*v;
    }
    if(dot(d,d)<1e-6&&dot(v,v)<1e-4) {d=0;v=0;}
    PushAfter[texel]=float4(d,v);
}
)hlsl";
}
