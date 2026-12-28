// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#define NMN_PLANT_BEND_HLSL R"hlsl(
float Knee(float x,float knee,float limit) {const float over=max(x-knee,0.0),room=limit-knee;return min(x,knee)+room*over/(over+room);}
static const float PLANT_BEND_SCALE=2.553,PLANT_BEND_KNEE=1.4,PLANT_BEND_LIMIT=2.2,PLANT_BEND_TOP=0.65;
static const float PLANT_PRESS_TOP=1.75,PLANT_TURN_LIMIT=2.3;
float2 StemAngle(float2 wind,float2 press,float span,float limit,float u) {
    const float2 a=wind*(u*((1-PLANT_BEND_TOP)+PLANT_BEND_TOP*u))+press*smoothstep(0.0,span,u);
    return a*(min(length(a),limit)/max(length(a),1e-6));
}
float3 StemTangent(float2 a) {const float l=length(a);float s,c;sincos(l,s,c);return float3(a*(s/max(l,1e-6)),c);}
void StemBend(inout float3 p,inout float3 n,float2 lean,float2 fold,float H,float span) {
    const float height=max(H,1e-3);
    const float k=length(lean),f=length(fold);
    const float2 wind=lean*(Knee(k*PLANT_BEND_SCALE,PLANT_BEND_KNEE,PLANT_BEND_LIMIT)/max(k,1e-6));
    const float2 press=fold*(min(f/(1-0.5*span),PLANT_PRESS_TOP)/max(f,1e-6));
    const float limit=lerp(PLANT_TURN_LIMIT,PLANT_PRESS_TOP,saturate(f*2.0));
    const float s=clamp(p.z,0.0,height),low=min(s,span*height);
    const float lowStride=low*0.5,highStride=(s-low)*0.5;
    float3 spine=0;
    [unroll] for(uint i=0;i<2;++i) {
        spine+=lowStride*StemTangent(StemAngle(wind,press,span,limit,((float)i+0.5)*lowStride/height));
        spine+=highStride*StemTangent(StemAngle(wind,press,span,limit,(low+((float)i+0.5)*highStride)/height));
    }
    const float2 a=StemAngle(wind,press,span,limit,s/height);
    const float l=length(a);float st,ct;sincos(l,st,ct);
    const float2 dir=l>1e-6?a/l:float2(1,0);
    spine+=(p.z-s)*float3(dir*st,ct);
    const float3 axis=float3(-dir.y,dir.x,0),offset=float3(p.xy,0);
    p=spine+offset*ct+cross(axis,offset)*st+axis*dot(axis,offset)*(1-ct);
    n=n*ct+cross(axis,n)*st+axis*dot(axis,n)*(1-ct);
}
)hlsl"
