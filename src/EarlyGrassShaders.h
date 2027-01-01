// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char EarlyGrassSource[]=R"(
Texture2D<float> DepthBefore : register(t0);
Texture2D<float> DepthAfter : register(t1);
cbuffer EarlyGrass : register(b0) { float4 EncodedNormal; };
struct EarlyTargets { float4 normal:SV_Target0;float4 snow:SV_Target1; };
float4 EarlyVS(uint id:SV_VertexID):SV_Position {
    const float2 uv=float2((id<<1)&2,id&2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
EarlyTargets EarlyPS(float4 position:SV_Position) {
    const int3 pixel=int3(position.xy,0);
    const float grass=DepthBefore.Load(pixel)!=DepthAfter.Load(pixel)?1.0:0.0;
    EarlyTargets o;o.normal=float4(EncodedNormal.xy,0,grass);o.snow=float4(0,0,0,grass);
    return o;
}
)";
}
