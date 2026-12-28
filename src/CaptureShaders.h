// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char CaptureSource[]=R"(
cbuffer Capture : register(b0) { float4 tile; };
struct VSIn { float3 position : POSITION; float4 row0 : ROW0; float4 row1 : ROW1; float4 row2 : ROW2; };
struct VSOut { float4 clip : SV_Position; float height : HEIGHT; };
VSOut CaptureVS(VSIn input) {
    const float4 p = float4(input.position, 1);
    const float3 w = float3(dot(input.row0, p), dot(input.row1, p), dot(input.row2, p));
    VSOut output;
    output.clip = float4(w.x * tile.x * 2 - 1, 1 - w.y * tile.x * 2, 0.5 - w.z * tile.y, 1);
    output.height = w.z;
    return output;
}
float CapturePS(VSOut input) : SV_Target { return input.height; }
struct RuleIn { float3 position : POSITION; float4 row0 : ROW0; float4 row1 : ROW1; float4 row2 : ROW2; uint rule : RULE; };
struct RuleOut { float4 clip : SV_Position; float height : HEIGHT; nointerpolation uint rule : RULE; };
RuleOut CaptureRuleVS(RuleIn input) {
    const float4 p = float4(input.position, 1);
    const float3 w = float3(dot(input.row0, p), dot(input.row1, p), dot(input.row2, p));
    RuleOut output;
    output.clip = float4(w.x * tile.x * 2 - 1, 1 - w.y * tile.x * 2, 0.5 - w.z * tile.y, 1);
    output.height = w.z + tile.z;
    output.rule = input.rule;
    return output;
}
struct RuleTargets { float height : SV_Target0; uint rule : SV_Target1; };
RuleTargets CaptureRulePS(RuleOut input) { RuleTargets o; o.height = input.height; o.rule = input.rule; return o; }
Texture2D<float4> CutoutTexture : register(t0);
SamplerState CutoutSampler : register(s0);
struct CutIn { float3 position : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR0; float4 row0 : ROW0; float4 row1 : ROW1; float4 row2 : ROW2; uint rule : RULE; float threshold : THRESHOLD; };
struct CutOut { float4 clip : SV_Position; float height : HEIGHT; nointerpolation uint rule : RULE; float2 uv : TEXCOORD0; float alpha : ALPHA; nointerpolation float threshold : THRESHOLD; };
CutOut CaptureCutoutVS(CutIn input) {
    const float4 p = float4(input.position, 1);
    const float3 w = float3(dot(input.row0, p), dot(input.row1, p), dot(input.row2, p));
    CutOut output;
    output.clip = float4(w.x * tile.x * 2 - 1, 1 - w.y * tile.x * 2, 0.5 - w.z * tile.y, 1);
    output.height = w.z + tile.z;
    output.rule = input.rule;
    output.uv = input.uv;
    output.alpha = input.color.a;
    output.threshold = input.threshold;
    return output;
}
RuleTargets CaptureCutoutPS(CutOut input) {
    const float alpha = CutoutTexture.Sample(CutoutSampler, input.uv).a * input.alpha;
    if (alpha < input.threshold) discard;
    RuleTargets o; o.height = input.height; o.rule = input.rule; return o;
}
)";
}
