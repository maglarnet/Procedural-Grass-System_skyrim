// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#define NMN_SURFACE_HLSL R"hlsl(
Texture2D<float4> NMN_SurfaceAtlas : register(t4);
SamplerState NMN_SurfaceSampler : register(s0);
float2 SurfaceUV(float tile,float2 surface) {
    const float row=floor(tile*0.25+0.001);
    return (float2(tile-row*4,row)+(1.0/32.0)+saturate(surface)*(30.0/32.0))*0.25;
}
struct SurfaceTerms {float3 tilt;float colour;float through;};
SurfaceTerms SurfaceAt(float4 texel,float3 relative,float3 normal,float2 frame,float strength) {
    const float3 dp1=ddx_coarse(relative),dp2=-ddy_coarse(relative);
    const float2 du1=ddx_coarse(frame),du2=-ddy_coarse(frame);
    const float3 p2=cross(dp2,normal),p1=cross(normal,dp1);
    float3 t=p2*du1.x+p1*du2.x,b=p2*du1.y+p1*du2.y;
    t*=rsqrt(max(dot(t,t),1e-20));b*=rsqrt(max(dot(b,b),1e-20));
    const float2 lean=(texel.xy*255.0-128.0)*(strength/127.0);
    const float k=min(strength,1.0);
    SurfaceTerms s;
    s.tilt=t*lean.x+b*lean.y;s.colour=lerp(1.0,texel.z*(255.0/128.0),k);s.through=lerp(1.0,texel.w,k);
    return s;
}
)hlsl"
