// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#define NMN_PLANT_SUN_HLSL R"hlsl(
cbuffer NMN_PlantShadow : register(b2) {
    row_major float4x4 PlantShadowProj[3];
    float4 PlantShadowTexel;
    float4 PlantShadowLight;
    float4 PlantShadowExtra;
};
Texture2DArray<float> PlantShadowMap : register(t6);
SamplerComparisonState PlantShadowCompare : register(s2);
float PlantSun(float3 p,float depth) {
    const float count=min(PlantShadowLight.w,3.0);
    float sun=1;
    [branch] if(count>0.5&&depth<PlantShadowExtra.x) {
        const float first=depth>PlantShadowExtra.y?(depth>PlantShadowExtra.z?2.0:1.0):0.0;
        float found=0;
        [unroll] for(int c=0;c<3;++c) {
            const float texel=c==0?PlantShadowTexel.x:(c==1?PlantShadowTexel.y:PlantShadowTexel.z);
            const float end=c==0?PlantShadowExtra.y:(c==1?PlantShadowExtra.z:PlantShadowExtra.w);
            [branch] if(found<0.5&&(float)c>=first&&(float)c<count&&depth<=end) {
                const float3 t=mul(float4(p+PlantShadowLight.xyz*(1.5*texel),1),PlantShadowProj[c]).xyz;
                if(t.x>0.01&&t.y>0.01&&t.x<0.99&&t.y<0.99&&t.z>0&&t.z<1) {
                    found=1;
                    float width,height,slices;PlantShadowMap.GetDimensions(width,height,slices);
                    const float2 step=float2(1/max(width,1.0),1/max(height,1.0));
                    float sum=0;
                    [unroll] for(int y=-1;y<=1;++y) {
                        [unroll] for(int x=-1;x<=1;++x) {
                            sum+=(x==0?2.0:1.0)*(y==0?2.0:1.0)*PlantShadowMap.SampleCmpLevelZero(PlantShadowCompare,float3(t.xy+float2(x,y)*step,(float)c),t.z-0.0002);
                        }
                    }
                    sun=sum*(1.0/16.0);
                }
            }
        }
        sun=lerp(1.0,sun,saturate(PlantShadowTexel.w));
    }
    return sun;
}
)hlsl"
