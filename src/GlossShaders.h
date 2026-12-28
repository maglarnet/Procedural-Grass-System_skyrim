// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#define NMN_GLOSS_HLSL R"hlsl(
static float BloodFilm=0;
float WetShade(float porous) {return lerp(1.0,lerp(0.85,0.6,saturate(porous)),saturate(Gloss.z));}
float3 ColourStrengthBy(float3 colour,float strength) {
    const float grey=dot(colour,float3(0.2126,0.7152,0.0722));
    return max(grey+(colour-grey)*strength,0);
}
float3 ColourStrength(float3 colour) {return ColourStrengthBy(colour,Rounding.z);}
float3 TextureColourStrength(float3 colour) {return ColourStrengthBy(colour,Rounding.w);}
float GlossVariance(float3 n) {
    const float3 dx=ddx_coarse(n),dy=ddy_coarse(n);
    return min(dot(dx,dx)+dot(dy,dy),0.1);
}
float3 Shine(float3 n,float3 v,float variance,float sun,float open,float mask,float distant) {
    float rough=lerp(Gloss.y,Gloss.w,saturate(Gloss.z));
    rough=lerp(lerp(rough,0.22,BloodFilm),max(rough,0.6),saturate(distant));
    const float a2=min(rough*rough*rough*rough+variance,1.0),alpha=sqrt(a2);
    const float3 l=LightDirection.xyz,h=normalize(l+v);
    const float nl=saturate(dot(n,l)),nv=max(dot(n,v),1e-3),nh=saturate(dot(n,h)),lh=saturate(dot(l,h));
    const float d=nh*nh*(a2-1)+1;
    const float fresnel=0.04+0.96*exp2((-5.55473*lh-6.98316)*lh);
    const float sunShine=min(a2/max(d*d,1e-6)*fresnel*0.5/max(lerp(2*nl*nv,nl+nv,alpha),1e-4)*nl,8.0);
    const float3 r=reflect(-v,n);
    const float4 toward=float4(r,1);
    const float3 sky=max(float3(dot(AmbientLight[0],toward),dot(AmbientLight[1],toward),dot(AmbientLight[2],toward)),0);
    const float4 q=sqrt(alpha)*float4(-1,-0.0275,-0.572,0.022)+float4(1,0.0425,1.04,-0.04);
    const float a004=min(q.x*q.x,exp2(-9.28*nv))*q.x+q.y;
    const float2 ab=float2(-1.04,1.04)*a004+q.zw;
    const float skyShine=(0.04*ab.x+ab.y)*open*saturate(0.25+1.5*r.z);
    return Gloss.x*mask*(Sunlight.rgb*(sunShine*sun)+sky*skyShine);
}
)hlsl"
