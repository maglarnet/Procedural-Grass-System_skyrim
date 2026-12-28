// SPDX-License-Identifier: GPL-3.0-only
#pragma once
namespace NMN::Grass {
inline constexpr char TreeCardSource[]=R"hlsl(
cbuffer NMN_CardBake : register(b0) {float4 Right;float4 Toward;float4 Cell;float4 Fit;float4 Shade;float4 Up;};
Texture2D<float4> CardDiffuse : register(t0);
SamplerState CardSampler : register(s0);
struct CardIn {float3 position:POSITION;float2 uv:TEXCOORD0;float3 normal:NORMAL;float4 color:COLOR;};
struct CardVarying {
    float4 position:SV_Position;
    float2 uv:TEXCOORD0;
    float3 normal:TEXCOORD1;
    float4 color:TEXCOORD2;
    float toward:TEXCOORD3;
};
CardVarying CardVS(CardIn v) {
    CardVarying o;
    const float x=Cell.x+dot(v.position,Right.xyz)*Right.w;
    const float y=Cell.y-(dot(v.position,Up.xyz)-Fit.x)*Right.w;
    const float toward=clamp(dot(v.position-float3(0,0,Up.w),Toward.xyz)*Toward.w,-1,1);
    o.position=float4(x/Cell.z*2-1,1-y/Cell.w*2,0.5-0.5*toward,1);
    o.uv=v.uv;o.normal=v.normal;
    o.color=float4(Shade.x>0.5?v.color.rgb:float3(1,1,1),(Shade.y>0.5?v.color.a:1)*Shade.z);
    o.toward=toward;
    return o;
}
struct CardTargets {float4 colour:SV_Target0;float4 normal:SV_Target1;};
CardTargets CardPS(CardVarying p) {
    const float4 c=CardDiffuse.SampleLevel(CardSampler,p.uv,0)*p.color;
    if(c.a<Fit.y)discard;
    const float3 n=normalize(p.normal);
    float3 card=float3(dot(n,Right.xyz),dot(n,Up.xyz),dot(n,Toward.xyz));
    if(Fit.z>0.5)card=card.z<0?-card:card;
    CardTargets t;
    t.colour=float4(saturate(c.rgb),1);
    t.normal=float4(card*0.5+0.5,0.5+0.5*p.toward);
    return t;
}
)hlsl";
inline constexpr char TreeCardDownSource[]=R"hlsl(
struct CardTargets {float4 colour:SV_Target0;float4 normal:SV_Target1;};
cbuffer NMN_CardDown : register(b0) {float4 DownRow;};
Texture2D<float4> BakedColour : register(t0);
Texture2D<float4> BakedNormal : register(t1);
float4 DownVS(uint id:SV_VertexID):SV_Position {
    const float2 uv=float2((id<<1)&2,id&2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
CardTargets DownPS(float4 position:SV_Position) {
    const int2 base=int2(position.xy-DownRow.xy)*4;
    float covered=0,depth=0;float3 rgb=0,n=0;
    [unroll] for(int y=0;y<4;++y) {
        [unroll] for(int x=0;x<4;++x) {
            const float4 c=BakedColour.Load(int3(base+int2(x,y),0));
            const float4 m=BakedNormal.Load(int3(base+int2(x,y),0));
            const float w=c.a>0.5?1:0;
            covered+=w;rgb+=c.rgb*w;n+=(m.xyz*2-1)*w;depth+=m.w*w;
        }
    }
    CardTargets t;
    t.colour=covered>0?float4(rgb/max(covered,1),covered/16):float4(0,0,0,0);
    t.normal=covered>0?float4(normalize(n+float3(0,0,1e-4))*0.5+0.5,depth/max(covered,1)):float4(0.5,0.5,1,0);
    return t;
}
)hlsl";
inline constexpr char TreeCardDrawSource[]=R"hlsl(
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
    float4 GrassOnly[10];
    float4 SurfaceSetup;
    float4 SkyLight;
    float4 Canopy;
};
cbuffer NMN_CardDraw : register(b1) {
    float4 CardGrid;
    float4 CardCorners;
    float4 CardHidden;
    float4 CardLook;
    float4 CardSun;
    float4 CardAmbient[3];
    uint4 CardCells[32];
    float4 CardAirNow; float4 CardDriftNow; float4 CardAirPrev; float4 CardDriftPrev;
    float4 CardFronts;
    float4 CardWindScale;
    float4 CardSway;
    float4 CardSwayCalm;
    float4 CardShade;
    row_major float4x4 CardShadowProj[3];
    float4 CardShadowTexel; float4 CardShadowLight; float4 CardShadowEnds;
    float4 CardParallax;
    float4 CardAbove;
    float4 CardCrown;
};
#ifndef NMN_CARD_DEPTH
#define NMN_CARD_DEPTH 0
#endif
struct CardVarying {
#if NMN_CARD_DEPTH>0
    centroid float4 position:SV_Position;
#else
    float4 position:SV_Position;
#endif
    float4 uv:TEXCOORD0;
    nointerpolation float4 frame:TEXCOORD1;
    nointerpolation float4 card:TEXCOORD2;
    float3 relative:TEXCOORD3;
    float4 now:TEXCOORD4;
    float4 prev:TEXCOORD5;
    float4 crown:TEXCOORD6;
    nointerpolation float4 leaf:TEXCOORD7;
    nointerpolation float4 root:TEXCOORD8;
    nointerpolation float4 extent:TEXCOORD9;
    nointerpolation float4 cells:TEXCOORD10;
    nointerpolation float4 frameAbove:TEXCOORD11;
    nointerpolation float4 cellsAbove:TEXCOORD12;
    nointerpolation float4 above:TEXCOORD13;
};
float CardAngle(float2 d) {
    const float ax=abs(d.x),ay=abs(d.y);
    const float a=min(ax,ay)/max(max(ax,ay),1e-6);
    const float s=a*a;
    float r=((-0.0464964749*s+0.15931422)*s-0.327622764)*s*a+a;
    r=ay>ax?1.5707963-r:r;
    r=d.x<0?3.1415927-r:r;
    r=d.y<0?6.2831853-r:r;
    return r;
}
float2 CardCellOf(float view) {
    const float row=floor((view+0.5)/CardGrid.x);
    return float2(view-row*CardGrid.x,row);
}
float2 CardCell(float view,float2 corner) {
    return (CardCellOf(view)+float2(lerp(CardCorners.x,CardCorners.y,corner.x),lerp(CardCorners.z,CardCorners.w,corner.y)))/CardGrid.xy;
}
#ifndef NMN_CARD_PIXEL
struct CardTree {float4 place;float4 more;};
StructuredBuffer<CardTree> CardTrees : register(t0);
struct CardShape {float4 extent;float4 crown;};
StructuredBuffer<CardShape> CardShapes : register(t1);
uint Xor(uint a,uint b) {return (a|b)-(a&b);}
uint Hash(uint n) { n=Xor(n,n>>16); n*=0x7feb352du; n=Xor(n,n>>15); n*=0x846ca68bu; return Xor(n,n>>16); }
float Fade5(float t) {return t*t*t*(t*(t*6.0-15.0)+10.0);}
float Lattice(int x,int y,int z,uint seed) {return (float)(Hash(Xor(Xor(Xor((uint)x*0x8da6b343u,(uint)y*0xd8163841u),(uint)z*0xcb1ab31fu),seed))>>8)*(2.0/16777216.0)-1.0;}
float ValueNoise(float x,float y,float z,uint seed) {
    const float fx=floor(x),fy=floor(y),fz=floor(z);const int ix=(int)fx,iy=(int)fy,iz=(int)fz;
    const float ux=Fade5(x-fx),uy=Fade5(y-fy),uz=Fade5(z-fz);
    const float x00=lerp(Lattice(ix,iy,iz,seed),Lattice(ix+1,iy,iz,seed),ux),x10=lerp(Lattice(ix,iy+1,iz,seed),Lattice(ix+1,iy+1,iz,seed),ux);
    const float x01=lerp(Lattice(ix,iy,iz+1,seed),Lattice(ix+1,iy,iz+1,seed),ux),x11=lerp(Lattice(ix,iy+1,iz+1,seed),Lattice(ix+1,iy+1,iz+1,seed),ux);
    return lerp(lerp(x00,x10,uy),lerp(x01,x11,uy),uz);
}
static const uint GustSeed=7u;
static const uint FrontSeed=7u*5u+3u;
float FrontSet(float2 q,float2 dir,float time,uint seed) {
    const float along=dot(q,dir)*CardWindScale.y,across=dot(q,float2(-dir.y,dir.x))*CardWindScale.z;
    const float n=ValueNoise(along,across,time,seed)*0.75+ValueNoise(along*2.1+5.3,across*1.7+1.9,time*1.6+0.7,seed+1u)*0.25;
    const float s=saturate(n*1.6+0.15);
    return s*s;
}
float GustFront(float2 q,float time) {
    float f=0;
    [branch] if(CardFronts.z>0)f=FrontSet(q,CardFronts.xy,time,FrontSeed)*CardFronts.z;
    return f;
}
float CardSeed(float2 root) {return (float)(Hash(Xor(asuint(root.x),Hash(asuint(root.y))))>>8)*(1.0/16777216.0);}
float2 CardLean(float2 root,float height,float4 air,float4 drift,float seed) {
    const float2 p=root-drift.xy;
    const float gx=p.x*CardWindScale.x,gy=p.y*CardWindScale.x;
    const float gn=ValueNoise(gx,gy,drift.z,GustSeed)*0.7+ValueNoise(gx*2.3,gy*2.3+3.5,drift.z*2.3+0.5,GustSeed+1u)*0.3;
    const float2 v=air.xy*(1.0+air.z*clamp(gn,-1.0,1.0)+GustFront(p,drift.z*0.5));
    const float speed=length(v);
    const float s=speed*CardWindScale.w,q=2*s*s;
    const float lean=CardSway.x*q/(1+q);
    const float2 along=speed>1e-3?v/max(speed,1e-3):float2(0.7071,0.7071);
    const float k=floor(CardSway.z*clamp(sqrt(1500/max(height,100)),0.5,2)*(0.85+0.3*seed)*3600+0.5);
    const float turn=air.w*(1.0/3600.0);
    const float rock=sin(6.2831853*(frac(k*turn)+seed));
    const float aside=sin(6.2831853*(frac(floor(k*1.37+0.5)*turn)+seed*3.1));
    const float swing=max(lean*CardSway.y,CardSwayCalm.x);
    return along*(lean+swing*rock)+float2(-along.y,along.x)*(swing*0.35*aside);
}
)hlsl"
R"hlsl(#ifndef NMN_CROWN
CardVarying CardDrawVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID) {
    CardVarying o=(CardVarying)0;
    const CardTree tree=CardTrees[instance];
    const CardShape model=CardShapes[(uint)tree.more.y];
    const float4 shape=model.extent;
    const float3 root=tree.place.xyz;
    const float2 toCamera=Camera.xy-root.xy;
    const float reach=length(toCamera);
    const float2 cell=(root.xy-CardHidden.xy)*(1.0/4096.0);
    float level=0;
    if(cell.x>=0&&cell.y>=0&&cell.x<CardHidden.z&&cell.y<CardHidden.z) {
        const uint at=(uint)cell.y*(uint)CardHidden.z+(uint)cell.x;
        const uint4 words=CardCells[at>>5];
        const uint lane=(at>>3)-(at>>5)*4;
        const uint word=lane==0?words.x:(lane==1?words.y:(lane==2?words.z:words.w));
        const uint shift=(at-(at>>3)*8)*4;
        level=(float)(word&(15u<<shift))/(float)(1u<<shift);
    }
    const float crownShare=CardCrown.x>0.5&&model.crown.y>0.5?saturate((CardCrown.y-reach)*CardCrown.z):0;
    if(level>14.5||reach<1||crownShare>=1) {o.position=float4(2,2,2,1);return o;}
    const float2 towards=toCamera/reach;
    const float2 corner=float2((float)(vertex&1),(float)(vertex>>1));
    const float scale=tree.more.x;
    const float4 rootClip=mul(mul(float4(root-Adjust.xyz,1),View),Projection);
    const float across=shape.x*scale*abs(Projection[0][0])*CardHidden.w/max(rootClip.w,1e-3);
    const float widen=CardLook.z>0.5&&rootClip.w>1&&across<CardLook.w?min(CardLook.w/max(across,1e-3),64):1;
    const float tallPixels=(shape.z-shape.y)*scale*abs(Projection[0][0])*CardHidden.w*0.5/max(rootClip.w,1e-3);
    float2 leanNow=0,leanPrev=0;
    [branch] if(CardSway.w>0.5&&rootClip.w>1&&abs(rootClip.x)<1.3*rootClip.w&&tallPixels*max(CardSway.x,CardSwayCalm.x)>0.1) {
        const float seed=CardSeed(root.xy);
        leanNow=CardLean(root.xy,shape.z*scale,CardAirNow,CardDriftNow,seed);
        leanPrev=leanNow;
        [branch] if(Motion.y>0.5)leanPrev=CardLean(root.xy,shape.z*scale,CardAirPrev,CardDriftPrev,seed);
    }
    const float radius=max(shape.w,1)*scale,low=shape.y*scale,high=shape.z*scale;
    const float parallax=CardParallax.x>0.5&&widen<=1?1.0:0.0;
    float forward=0,top=high,bottom=low;
    if(parallax>0.5&&CardParallax.y>0.5) {
        forward=min(radius,0.5*reach);
        const float rise=Camera.z-root.z,shrink=(reach-forward)/(reach+radius);
        top=max(high,rise+(high-rise)*shrink);bottom=min(low,rise+(low-rise)*shrink);
    }
    const float x=lerp(-shape.x,shape.x,corner.x)*scale*widen,z=lerp(top,bottom,corner.y);
    const float down=(high-z)/max(high-low,1e-3);
    const float3 standing=root+float3(towards*forward-float2(towards.y,-towards.x)*x,z);
    const float3 world=standing+float3(leanNow*max(z,0),0);
    o.relative=world-Adjust.xyz;
    o.position=mul(mul(float4(o.relative,1),View),Projection);
    o.now=mul(float4(o.relative,1),ViewProjNow);
    o.prev=mul(float4(standing+float3(leanPrev*max(z,0),0)-PrevAdjust.xyz,1),ViewProjPrev);
    float s,c;sincos(tree.place.w,s,c);
    const float2 side=float2(c*towards.x-s*towards.y,s*towards.x+c*towards.y);
    const float f=CardAngle(side)*(CardGrid.z/6.2831853);
    float first=floor(f);const float share=f-first;
    first=first>=CardGrid.z?first-CardGrid.z:first;
    const float second=first+1>=CardGrid.z?0:first+1;
    o.uv=float4(CardCell(first,float2(corner.x,down)),CardCell(second,float2(corner.x,down)));
    float s0,c0,s1,c1;
    sincos(6.2831853*first/CardGrid.z-tree.place.w,s0,c0);sincos(6.2831853*second/CardGrid.z-tree.place.w,s1,c1);
    o.frame=float4(c0,s0,c1,s1);
    o.card=float4(tree.more.z,share,1/widen,1-level*(1.0/15.0));
    const float halfHeight=max((model.crown.x-shape.y)*0.5,1);
    const float crownUp=(z/max(scale,1e-6)-shape.y-halfHeight)/halfHeight*(max(shape.w,1)/halfHeight);
    o.crown=float4(lerp(-shape.x,shape.x,corner.x)/max(shape.w,1),crownUp,towards.x,towards.y);
    o.leaf=float4(leanNow,parallax,crownShare);
    o.root=float4(root-Adjust.xyz,tree.place.w);
    o.extent=float4(shape.x*scale,low,high,radius);
    o.cells=float4(CardCellOf(first),CardCellOf(second));
    const float middle=(shape.y+model.crown.x)*0.5*scale;
    float lift=0,firstAbove=0,secondAbove=0,shareAbove=0;
    [branch] if(parallax>0.5&&CardAbove.x>0.5) {
        const float upward=Camera.z-(root.z+middle);
        lift=upward>0?saturate(CardAngle(float2(reach,upward))/max(CardAbove.w,1e-3)):0;
        const float g=CardAngle(side)*(CardAbove.x/6.2831853);
        firstAbove=floor(g);shareAbove=g-firstAbove;
        firstAbove=firstAbove>=CardAbove.x?firstAbove-CardAbove.x:firstAbove;
        secondAbove=firstAbove+1>=CardAbove.x?0:firstAbove+1;
    }
    float s2,c2,s3,c3;
    sincos(6.2831853*firstAbove/max(CardAbove.x,1)-tree.place.w,s2,c2);sincos(6.2831853*secondAbove/max(CardAbove.x,1)-tree.place.w,s3,c3);
    o.frameAbove=float4(c2,s2,c3,s3);
    o.cellsAbove=float4(CardCellOf(CardGrid.z+firstAbove),CardCellOf(CardGrid.z+secondAbove));
    o.above=float4(shareAbove,lift,middle,radius*CardAbove.z+(model.crown.x-shape.y)*0.5*scale*CardAbove.y);
    return o;
}
#endif
)hlsl"
R"hlsl(#else
Texture2DArray<float4> CardColour : register(t0);
Texture2DArray<float4> CardNormal : register(t1);
Texture2DArray<float> CardSunShadow : register(t2);
SamplerState CardSampler : register(s0);
SamplerComparisonState CardShadowCompare : register(s1);
float CardSunAt(float3 p,float depth) {
    const float count=min(CardShadowLight.w,3.0);
    const float first=depth>CardShadowEnds.y?(depth>CardShadowEnds.z?2.0:1.0):0.0;
    float sun=1,found=0,last=CardShadowEnds.y;
    [unroll] for(int c=0;c<3;++c) {
        const float texel=c==0?CardShadowTexel.x:(c==1?CardShadowTexel.y:CardShadowTexel.z);
        const float end=c==0?CardShadowEnds.y:(c==1?CardShadowEnds.z:CardShadowEnds.w);
        last=(float)c<count?end:last;
        [branch] if(found<0.5&&(float)c>=first&&(float)c<count&&depth<=end) {
            const float3 t=mul(float4(p+CardShadowLight.xyz*(1.5*texel),1),CardShadowProj[c]).xyz;
            if(t.x>0.01&&t.y>0.01&&t.x<0.99&&t.y<0.99&&t.z>0&&t.z<1) {found=1;sun=CardSunShadow.SampleCmpLevelZero(CardShadowCompare,float3(t.xy,(float)c),t.z-0.0002);}
        }
    }
    return lerp(1.0,sun,CardShadowTexel.w*saturate((last-depth)/max(0.15*last,1)));
}
struct CardView {float3 w,u,r;float2 cell;float centre,lo,reach;};
CardView CardSideView(float2 t,float2 cell,float4 extent) {
    CardView v;v.w=float3(t,0);v.u=float3(0,0,1);v.r=float3(-t.y,t.x,0);v.cell=cell;v.centre=0;v.lo=extent.y;v.reach=extent.w;
    return v;
}
CardView CardRaisedView(float2 t,float2 cell,float4 extent,float4 above) {
    CardView v;v.w=float3(t*CardAbove.z,CardAbove.y);v.u=float3(-t*CardAbove.y,CardAbove.z);v.r=float3(-t.y,t.x,0);v.cell=cell;
    v.centre=above.z;v.lo=extent.y*CardAbove.z-extent.w*CardAbove.y;v.reach=above.w;
    return v;
}
float3 CardWorldNormal(float3 n,CardView v) {return n.x*v.r+n.y*v.u+n.z*v.w;}
float CardDither(float2 pixel) {
    const float2 p=floor(pixel);
    const float2 h=floor(p*0.5);
    const float2 a=p-2*h;
    const float2 b=h-2*floor(h*0.5);
    return (4*(2*abs(a.x-a.y)+a.y)+2*abs(b.x-b.y)+b.y+0.5)*(1.0/16.0);
}
float2 CardViewUV(float3 q,CardView v,float4 extent,out float inside) {
    const float span=max(extent.z-extent.y,1e-3);
    const float2 share=float2((dot(q,v.r)+extent.x)/max(2*extent.x,1e-3),(v.lo+span-dot(q,v.u))/span);
    inside=share.x>=0&&share.x<=1&&share.y>=0&&share.y<=1?1.0:0.0;
    const float2 s=saturate(share);
    return (v.cell+float2(lerp(CardCorners.x,CardCorners.y,s.x),lerp(CardCorners.z,CardCorners.w,s.y)))/CardGrid.xy;
}
float2 CardParallaxUV(float3 p,float3 d,CardView v,float4 extent,float slice,float lod,out float3 hit,out float inside) {
    const float along=min(dot(d,v.w),-0.05*length(d));
    const float ahead=dot(p-float3(0,0,v.centre),v.w);
    float onPlane;
    const float a=CardNormal.SampleLevel(CardSampler,float3(CardViewUV(p-d*(ahead/along),v,extent,onPlane),slice),lod).a;
    const float depth=a>0.02?(a*2-1)*v.reach:0;
    hit=p+d*((depth-ahead)/along);
    return CardViewUV(hit,v,extent,inside);
}
void CardRead(float3 p,float3 d,CardView v,float4 extent,float slice,float lod,float lodNormal,out float4 colour,out float4 normal,out float3 hit) {
    float inside;
    const float2 uv=CardParallaxUV(p,d,v,extent,slice,lodNormal,hit,inside);
    colour=CardColour.SampleLevel(CardSampler,float3(uv,slice),lod);colour.a*=inside;
    normal=CardNormal.SampleLevel(CardSampler,float3(uv,slice),lodNormal);
}
float CardShadeView(float3 q,CardView v,float4 extent,float slice,float lod,float lodNormal,float bias,float soft) {
    float inside;
    const float2 uv=CardViewUV(q,v,extent,inside);
    const float a=CardNormal.SampleLevel(CardSampler,float3(uv,slice),lodNormal).a;
    const float cover=saturate(CardColour.SampleLevel(CardSampler,float3(uv,slice),lod).a)*inside*(a>0.02?1.0:0.0);
    const float own=dot(q-float3(0,0,v.centre),v.w);
    return cover*saturate(((a*2-1)*v.reach-own-bias)/soft);
}
float CardSelfShade(float3 q,float3 sun,float turn,float4 extent,float4 above,float slice,float lod,float lodNormal,float texel) {
    float s,c;sincos(turn,s,c);
    const float2 side=float2(c*sun.x-s*sun.y,s*sun.x+c*sun.y);
    const float reach=max(extent.w,1);
    const float bias=0.05*reach+2*texel*exp2(lod),soft=0.2*reach;
    const float f=CardAngle(side)*(CardGrid.z/6.2831853);
    float first=floor(f);const float share=f-first;
    first=first>=CardGrid.z?first-CardGrid.z:first;
    const float second=first+1>=CardGrid.z?0:first+1;
    const float lift=CardAbove.x>0.5&&sun.z>0?saturate(CardAngle(float2(length(sun.xy),sun.z))/max(CardAbove.w,1e-3)):0;
    float shade=0;
    [branch] if(lift<0.999) {
        float s0,c0,s1,c1;
        sincos(6.2831853*first/CardGrid.z-turn,s0,c0);sincos(6.2831853*second/CardGrid.z-turn,s1,c1);
        shade=(1-share)*CardShadeView(q,CardSideView(float2(c0,s0),CardCellOf(first),extent),extent,slice,lod,lodNormal,bias,soft)+
            share*CardShadeView(q,CardSideView(float2(c1,s1),CardCellOf(second),extent),extent,slice,lod,lodNormal,bias,soft);
    }
    [branch] if(lift>0.001) {
        const float g=CardAngle(side)*(CardAbove.x/6.2831853);
        float firstAbove=floor(g);const float shareAbove=g-firstAbove;
        firstAbove=firstAbove>=CardAbove.x?firstAbove-CardAbove.x:firstAbove;
        const float secondAbove=firstAbove+1>=CardAbove.x?0:firstAbove+1;
        float s2,c2,s3,c3;
        sincos(6.2831853*firstAbove/CardAbove.x-turn,s2,c2);sincos(6.2831853*secondAbove/CardAbove.x-turn,s3,c3);
        const float raised=(1-shareAbove)*CardShadeView(q,CardRaisedView(float2(c2,s2),CardCellOf(CardGrid.z+firstAbove),extent,above),extent,slice,lod,lodNormal,bias,soft)+
            shareAbove*CardShadeView(q,CardRaisedView(float2(c3,s3),CardCellOf(CardGrid.z+secondAbove),extent,above),extent,slice,lod,lodNormal,bias,soft);
        shade=lerp(shade,raised,lift);
    }
    return 1-CardShade.z*saturate(shade);
}
)hlsl"
R"hlsl(#ifndef NMN_CROWN
struct CardOutput {
    float4 color:SV_Target0;float4 motion:SV_Target1;
#if NMN_CARD_DEPTH==1
    float depth:SV_DepthGreaterEqual;
#elif NMN_CARD_DEPTH==2
    float depth:SV_DepthLessEqual;
#endif
};
CardOutput CardDrawPS(CardVarying input) {
    const float slice=input.card.x;
    float colourWidth,colourHeight,colourSlices,normalWidth,normalHeight,normalSlices;
    CardColour.GetDimensions(colourWidth,colourHeight,colourSlices);CardNormal.GetDimensions(normalWidth,normalHeight,normalSlices);
    const float2 dx=ddx_coarse(input.uv.xy)*float2(colourWidth,colourHeight),dy=ddy_coarse(input.uv.xy)*float2(colourWidth,colourHeight);
    const float lod=0.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1e-8));
    const float lodNormal=lod-log2(colourWidth/max(normalWidth,1));
    const CardView v0=CardSideView(input.frame.xy,input.cells.xy,input.extent),v1=CardSideView(input.frame.zw,input.cells.zw,input.extent);
    const CardView v2=CardRaisedView(input.frameAbove.xy,input.cellsAbove.xy,input.extent,input.above);
    const CardView v3=CardRaisedView(input.frameAbove.zw,input.cellsAbove.zw,input.extent,input.above);
    const float t=input.card.y,lift=input.above.y;
    float4 c0=0,c1=0,c2=0,c3=0,n0=0,n1=0,n2=0,n3=0;float3 hit0=0,hit1=0,hit2=0,hit3=0;
    [branch] if(input.leaf.z>0.5) {
        float3 p=input.relative-input.root.xyz;p.xy-=input.leaf.xy*p.z;
        float3 e=Camera.xyz-Adjust.xyz-input.root.xyz;e.xy-=input.leaf.xy*e.z;
        const float3 d=p-e;
        [branch] if(lift<0.999) {
            CardRead(p,d,v0,input.extent,slice,lod,lodNormal,c0,n0,hit0);
            CardRead(p,d,v1,input.extent,slice,lod,lodNormal,c1,n1,hit1);
        }
        [branch] if(lift>0.001) {
            CardRead(p,d,v2,input.extent,slice,lod,lodNormal,c2,n2,hit2);
            CardRead(p,d,v3,input.extent,slice,lod,lodNormal,c3,n3,hit3);
        }
    } else {
        c0=CardColour.SampleLevel(CardSampler,float3(input.uv.xy,slice),lod);c1=CardColour.SampleLevel(CardSampler,float3(input.uv.zw,slice),lod);
        n0=CardNormal.SampleLevel(CardSampler,float3(input.uv.xy,slice),lodNormal);n1=CardNormal.SampleLevel(CardSampler,float3(input.uv.zw,slice),lodNormal);
    }
    const float w0=(1-t)*(1-lift),w1=t*(1-lift),w2=(1-input.above.x)*lift,w3=input.above.x*lift;
    const float a=c0.a*w0+c1.a*w1+c2.a*w2+c3.a*w3;
    const float edge=max(abs(ddx_coarse(a))+abs(ddy_coarse(a)),1e-3);
    const float opacity=CardLook.z>0.5?saturate((a-0.5)/edge+0.5)*input.card.z:(a>=0.5?1:0);
    const float dither=CardDither(input.position.xy);
    if(opacity<(CardGrid.w>0.5?0.5:0.004)||dither>=input.card.w||dither<input.leaf.w)discard;
    const float a0=c0.a*w0,a1=c1.a*w1,a2=c2.a*w2,a3=c3.a*w3;
    const float weight=max(a0+a1+a2+a3,1e-4);
    const float3 albedo=saturate((c0.rgb*a0+c1.rgb*a1+c2.rgb*a2+c3.rgb*a3)/weight);
    const float3 normal=normalize(CardWorldNormal(n0.xyz*2-1,v0)*a0+CardWorldNormal(n1.xyz*2-1,v1)*a1+CardWorldNormal(n2.xyz*2-1,v2)*a2+CardWorldNormal(n3.xyz*2-1,v3)*a3+float3(0,0,1e-4));
    const float depth=(n0.a*a0+n1.a*a1+n2.a*a2+n3.a*a3)/weight;
    const float inner=saturate(0.55+0.6*depth);
    const float3 toward=float3(input.crown.z,input.crown.w,0);
    const float3 crownNormal=normalize(float3(-toward.y,toward.x,0)*input.crown.x+float3(0,0,input.crown.y)+toward*(depth*2-1)+float3(0,0,1e-4));
    const float3 lightNormal=normalize(lerp(normal,crownNormal,CardShade.x)+float3(0,0,1e-4));
    float3 leaf=input.relative+toward*((depth*2-1)*input.extent.w);
    float along=input.position.w,written=input.position.z;
    [branch] if(input.leaf.z>0.5) {
        float3 h=(hit0*a0+hit1*a1+hit2*a2+hit3*a3)/weight;h.xy+=input.leaf.xy*max(h.z,0);
        leaf=input.root.xyz+h;
        const float4 clip=mul(mul(float4(leaf,1),View),Projection);
        along=clip.w;
        written=CardParallax.z+(CardParallax.w-CardParallax.z)*clip.z/clip.w;
    }
    float sun=1;
    [branch] if(CardGrid.w<0.5&&CardShadowLight.w>0.5&&along<CardShadowEnds.x)sun=CardSunAt(leaf,along);
    float self=1;
    [branch] if(CardGrid.w<0.5&&CardShade.z>0) {
        float3 q=leaf-input.root.xyz;q.xy-=input.leaf.xy*max(q.z,0);
        const float texel=(input.extent.z-input.extent.y)/max(colourHeight/CardGrid.y*(CardCorners.w-CardCorners.z),1);
        const float level=max(lod,0)+1;
        self=CardSelfShade(q,LightDirection.xyz,input.root.w,input.extent,input.above,slice,level,level-log2(colourWidth/max(normalWidth,1)),texel);
    }
    const float direct=saturate((dot(lightNormal,LightDirection.xyz)+0.25)/1.25)*sun*self;
    const float4 facing=float4(lightNormal,1);
    const float3 ambient=max(float3(dot(CardAmbient[0],facing),dot(CardAmbient[1],facing),dot(CardAmbient[2],facing)),0);
    const float3 surface=lerp(albedo*CardLook.x,float3(0.9,0.1,0.9),CardLook.y);
    const float3 view=normalize(Camera.xyz-Adjust.xyz-leaf);
    const float against=saturate(-dot(view,LightDirection.xyz));
    const float rim=1-saturate(dot(crownNormal,view));
    const float behind=saturate(-dot(normal,LightDirection.xyz));
    const float through=CardShade.y*(against*against*against*lerp(0.3,1,rim)+0.3*behind)*(1-0.4*depth)*sun;
    const float3 passed=saturate(surface*surface/max(dot(surface,float3(0.2126,0.7152,0.0722)),1e-3));
    float3 lit=surface*(ambient+CardSun.rgb*direct)*inner+passed*CardSun.rgb*through;
    if(FogNear.w>0) {
        const float f=saturate((along-Fog.x)/max(Fog.y-Fog.x,1));
        const float amount=min(pow(max(f,1e-5),max(Fog.z,0.01)),Fog.w)*FogNear.w;
        lit=lerp(lit,lerp(FogNear.rgb,FogFar.rgb,amount),amount)*FogFar.w;
    }
    CardOutput result;
    result.color=float4(lit,opacity);
    result.motion=float4(Motion.y>0.5?float2(-0.5,0.5)*(input.now.xy/input.now.w-input.prev.xy/input.prev.w):float2(0,0),0,opacity);
#if NMN_CARD_DEPTH==1
    result.depth=max(written,input.position.z);
#elif NMN_CARD_DEPTH==2
    result.depth=min(written,input.position.z);
#endif
    return result;
}
#endif
#endif
)hlsl";
}
