// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Keep the asynchronous mark and the pixel shaders in agreement, including the first draw.
#define NMN_PLANT_ATLAS_HLSL R"hlsl(
float PlantAtlas(Texture2D<float4> tex,float2 size) {
    const float3 mark=tex.Load(int3(0,int(size.y)-1,0)).xyz*2-1;
    float complex=mark.z>0.35 && abs(length(mark)-1.0)<0.05?1:0;
    // An atlas can have a clear corner. Check the lower half, skipping empty padding.
    [branch] if(complex<0.5 && size.y>=1.9*size.x) {
        uint used=0,normals=0;
        [unroll] for(int y=0;y<3;++y) {
            [unroll] for(int x=0;x<5;++x) {
                const float2 uv=float2(0.1+0.2*x,0.55+0.2*y);
                const float4 c=tex.Load(int3(int2(uv*size),0));
                if(max(c.r,max(c.g,c.b))>0.02 || c.a>0.05) {
                    const float3 n=c.xyz*2-1;
                    ++used;
                    if(n.z>0.35 && abs(length(n)-1.0)<0.15)++normals;
                }
            }
        }
        complex=used>0 && normals*2>=used?1:0;
    }
    return complex;
}
)hlsl"
