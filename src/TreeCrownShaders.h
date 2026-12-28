// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char TreeCrownSource[]=R"hlsl(
cbuffer NMN_CrownDraw : register(b2) {float4 CrownPrune;};
struct CrownDrawData {float4 low;float4 size;float4 look;float4 more;float4 shape;float4 card;};
struct CrownVarying {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    float3 normal:TEXCOORD1;
    float4 color:TEXCOORD2;
    float3 relative:TEXCOORD3;
    float4 now:TEXCOORD4;
    float4 prev:TEXCOORD5;
    float4 crown:TEXCOORD6;
    nointerpolation float4 look:TEXCOORD7;
    float3 local:TEXCOORD8;
    nointerpolation float4 cardShape:TEXCOORD9;
    nointerpolation float4 cardMore:TEXCOORD10;
};
#ifndef NMN_CARD_PIXEL
StructuredBuffer<CrownDrawData> CrownDraws : register(t2);
StructuredBuffer<float4> CrownElements : register(t3);
struct CrownIn {float4 position:POSITION;float2 uv:TEXCOORD0;float4 normal:NORMAL;float4 color:COLOR;float4 place:TEXCOORD4;float4 more:TEXCOORD5;uint draw:TEXCOORD6;};
float CrownCellLevel(float2 root) {
    const float2 cell=(root-CardHidden.xy)*(1.0/4096.0);
    float level=0;
    if(cell.x>=0&&cell.y>=0&&cell.x<CardHidden.z&&cell.y<CardHidden.z) {
        const uint at=(uint)cell.y*(uint)CardHidden.z+(uint)cell.x;
        const uint4 words=CardCells[at>>5];
        const uint lane=(at>>3)-(at>>5)*4;
        const uint word=lane==0?words.x:(lane==1?words.y:(lane==2?words.z:words.w));
        const uint shift=(at-(at>>3)*8)*4;
        level=(float)(word&(15u<<shift))/(float)(1u<<shift);
    }
    return level;
}
CrownVarying CrownVS(CrownIn v) {
    CrownVarying o=(CrownVarying)0;
    const CrownDrawData d=CrownDraws[v.draw];
    const float3 root=v.place.xyz;const float scale=v.more.x;
    const float2 toCamera=Camera.xy-root.xy;
    const float reach=length(toCamera);
    const float level=CrownCellLevel(root.xy);
    const float share=saturate((CardCrown.y-reach)*CardCrown.z);
    if(level>14.5||share<=0||CardCrown.x<0.5) {o.position=float4(2,2,2,1);return o;}
    float3 p=d.low.xyz+v.position.xyz*d.size.xyz;
    [branch] if(d.size.w>0.5&&CrownPrune.x>0.5) {
        const float element=floor(v.position.w*65535+0.5);
        const float rank=(element+0.5)/d.size.w;
        const float pixels=d.look.z*scale*abs(Projection[0][0])*CardHidden.w*0.5/max(length(Camera.xyz-root),1);
        const float f=clamp(pixels*pixels/max(CrownPrune.y*CrownPrune.y,1e-6),CrownPrune.z,1);
        const float grow=saturate((1.15*f-rank)/(0.15*f));
        const float3 centre=CrownElements[(uint)d.low.w+(uint)element].xyz;
        p=centre+(p-centre)*(grow*rsqrt(f));
    }
    float s,c;sincos(v.place.w,s,c);
    const float3 m=float3(c*p.x+s*p.y,-s*p.x+c*p.y,p.z)*scale;
    const float3 n=v.normal.xyz;
    o.normal=float3(c*n.x+s*n.y,-s*n.x+c*n.y,n.z);
    const float4 rootClip=mul(mul(float4(root-Adjust.xyz,1),View),Projection);
    const float tallPixels=(d.shape.w-d.shape.y)*scale*abs(Projection[0][0])*CardHidden.w*0.5/max(rootClip.w,1e-3);
    float2 leanNow=0,leanPrev=0;
    [branch] if(CardSway.w>0.5&&rootClip.w>1&&abs(rootClip.x)<1.3*rootClip.w&&tallPixels*max(CardSway.x,CardSwayCalm.x)>0.1) {
        const float seed=CardSeed(root.xy);
        leanNow=CardLean(root.xy,d.shape.w*scale,CardAirNow,CardDriftNow,seed);
        leanPrev=leanNow;
        [branch] if(Motion.y>0.5)leanPrev=CardLean(root.xy,d.shape.w*scale,CardAirPrev,CardDriftPrev,seed);
    }
    o.relative=root+m+float3(leanNow*max(m.z,0),0)-Adjust.xyz;
    o.position=mul(mul(float4(o.relative,1),View),Projection);
    o.now=mul(float4(o.relative,1),ViewProjNow);
    o.prev=mul(float4(root+m+float3(leanPrev*max(m.z,0),0)-PrevAdjust.xyz,1),ViewProjPrev);
    o.uv=v.uv;
    o.color=float4(d.more.x>0.5?v.color.rgb:float3(1,1,1),(d.more.y>0.5?v.color.a:1)*d.look.y);
    const float radius=max(d.shape.x,1),halfHeight=max((d.shape.z-d.shape.y)*0.5,1);
    const float2 across=m.xy/max(scale*radius,1e-3);
    const float2 towards=reach>1?toCamera/reach:float2(1,0);
    o.crown=float4(across,(p.z-d.shape.y-halfHeight)/halfHeight*(radius/halfHeight),0.5+0.5*clamp(dot(across,towards),-1,1));
    o.look=float4(d.look.x,d.look.w,share,1-level*(1.0/15.0));
    o.local=m;
    o.cardShape=float4(d.card.x,d.shape.y,d.shape.w,max(d.shape.x,1))*scale;
    o.cardMore=float4(v.place.w,v.more.z,(d.shape.y+d.shape.z)*0.5*scale,(d.shape.z-d.shape.y)*0.5*scale);
    return o;
}
)hlsl"
R"hlsl(#else
Texture2D<float4> CrownDiffuse : register(t3);
SamplerState CrownSampler : register(s2);
struct CrownOutput {float4 color:SV_Target0;float4 motion:SV_Target1;};
float4 CrownLeafLevel(float2 uv,float level,float weight) {
    float width,height,levels;CrownDiffuse.GetDimensions(level,width,height,levels);
    const float2 size=float2(width,height),p=uv*size-0.5,base=floor(p),f=p-base;
    float4 sum=0;
    [unroll] for(int j=0;j<4;++j) {
        const float2 o=float2(j==1||j==3?1:0,j>=2?1:0);
        float2 t=base+o;t-=size*floor(t/size);
        const float4 c=CrownDiffuse.Load(int3(t,level));
        const float2 b=o>0.5?f:1-f;
        const float a=b.x*b.y*weight*c.a;
        sum+=float4(c.rgb*a,a);
    }
    return sum;
}
float3 CrownLeafColour(float2 uv,float lod,float3 straight) {
    float width,height,levels;CrownDiffuse.GetDimensions(0,width,height,levels);
    const float last=max(levels-1,0),at=clamp(lod,0,last),first=floor(at);
    const float4 sum=CrownLeafLevel(uv,first,1-(at-first))+CrownLeafLevel(uv,min(first+1,last),at-first);
    return sum.w>1e-4?sum.rgb/sum.w:straight;
}
CrownOutput CrownPS(CrownVarying input) {
    float width,height;CrownDiffuse.GetDimensions(width,height);
    const float2 dx=ddx_coarse(input.uv)*float2(width,height),dy=ddy_coarse(input.uv)*float2(width,height);
    const float lod=0.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1e-8));
    const float4 texel=CrownDiffuse.SampleLevel(CrownSampler,input.uv,lod);
    float opacity=1;
    [branch] if(input.look.x>0) {
        const float a=texel.a*input.color.a*(1+max(lod,0)*0.25);
        const float edge=max(abs(ddx_coarse(a))+abs(ddy_coarse(a)),1e-3);
        opacity=CardLook.z>0.5?saturate((a-input.look.x)/edge+0.5):(a>=input.look.x?1:0);
    }
    const float dither=CardDither(input.position.xy);
    if(opacity<(CardGrid.w>0.5?0.5:0.004)||dither>=input.look.w||dither>=input.look.z)discard;
    const float3 view=normalize(Camera.xyz-Adjust.xyz-input.relative);
    float3 normal=normalize(input.normal+float3(0,0,1e-5));
    normal=dot(normal,view)<0?-normal:normal;
    const float3 crownNormal=normalize(input.crown.xyz+float3(0,0,1e-4));
    const float leafy=input.look.x>0?1.0:0.0;
    const float3 lightNormal=normalize(lerp(normal,crownNormal,CardShade.x*leafy)+float3(0,0,1e-4));
    const float depth=input.crown.w;
    const float inner=saturate(0.55+0.6*depth);
    const float along=input.position.w;
    float sun=1;
    [branch] if(CardGrid.w<0.5&&CardShadowLight.w>0.5&&along<CardShadowEnds.x)sun=CardSunAt(input.relative,along);
    float self=1;
    [branch] if(CardGrid.w<0.5&&CardShade.z>0) {
        float colourWidth,colourHeight,colourSlices,normalWidth,normalHeight,normalSlices;
        CardColour.GetDimensions(colourWidth,colourHeight,colourSlices);CardNormal.GetDimensions(normalWidth,normalHeight,normalSlices);
        const float4 extent=input.cardShape;
        const float texel=(extent.z-extent.y)/max(colourHeight/CardGrid.y*(CardCorners.w-CardCorners.z),1);
        const float pixel=along*2/max(abs(Projection[0][0])*CardHidden.w,1e-3);
        const float level=max(log2(max(pixel,1e-3)/max(texel,1e-3)),0)+1;
        const float4 above=float4(0,0,input.cardMore.z,extent.w*CardAbove.z+input.cardMore.w*CardAbove.y);
        self=CardSelfShade(input.local,LightDirection.xyz,input.cardMore.x,extent,above,input.cardMore.y,level,level-log2(colourWidth/max(normalWidth,1)),texel);
    }
    const float direct=saturate((dot(lightNormal,LightDirection.xyz)+0.25)/1.25)*sun*self;
    const float4 facing=float4(lightNormal,1);
    const float3 ambient=max(float3(dot(CardAmbient[0],facing),dot(CardAmbient[1],facing),dot(CardAmbient[2],facing)),0);
    float3 colour=texel.rgb;
    [branch] if(CardGrid.w<0.5&&leafy>0)colour=CrownLeafColour(input.uv,lod,texel.rgb);
    const float3 surface=lerp(saturate(colour*input.color.rgb)*CardLook.x,float3(0.1,0.9,0.9),CardLook.y);
    const float against=saturate(-dot(view,LightDirection.xyz));
    const float rim=1-saturate(dot(crownNormal,view));
    const float behind=saturate(-dot(normal,LightDirection.xyz));
    const float through=CardShade.y*(against*against*against*lerp(0.3,1,rim)+0.3*behind)*(1-0.4*depth)*sun*leafy;
    const float3 passed=saturate(surface*surface/max(dot(surface,float3(0.2126,0.7152,0.0722)),1e-3));
    float3 lit=surface*(ambient+CardSun.rgb*direct)*inner+passed*CardSun.rgb*through;
    if(FogNear.w>0) {
        const float f=saturate((along-Fog.x)/max(Fog.y-Fog.x,1));
        const float amount=min(pow(max(f,1e-5),max(Fog.z,0.01)),Fog.w)*FogNear.w;
        lit=lerp(lit,lerp(FogNear.rgb,FogFar.rgb,amount),amount)*FogFar.w;
    }
    CrownOutput result;
    result.color=float4(lit,opacity);
    result.motion=float4(Motion.y>0.5?float2(-0.5,0.5)*(input.now.xy/input.now.w-input.prev.xy/input.prev.w):float2(0,0),0,opacity);
    return result;
}
#endif
)hlsl";
}
