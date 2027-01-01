// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "GrassWorld.h"
#include <algorithm>
#include <cmath>

// Skyrim VR draws both eyes side by side into one target. The grass is selected once, from a view that
// holds both eyes' frusta, and drawn once for each eye into its half.
// Matrices are row-major and take row vectors: view = [p - adjust, 1] * View.
namespace NMN::Grass::Stereo {
// Where the eye stands, relative to its view's adjust.
inline Vec3 EyeCentre(const View& v) {
    const auto& m=v.view;
    return {-(m[12]*m[0]+m[13]*m[1]+m[14]*m[2]),-(m[12]*m[4]+m[13]*m[5]+m[14]*m[6]),-(m[12]*m[8]+m[13]*m[9]+m[14]*m[10])};
}
// Moves a view matrix, or a view-projection, to another origin: the new one takes points relative to adjust - shift.
inline void Shift(std::array<float,16>& m,Vec3 shift) {
    for(int c=0;c<4;++c)m[12+c]+=shift.x*m[c]+shift.y*m[4+c]+shift.z*m[8+c];
}
// Puts the right eye on the left eye's adjust, so that one set of world-relative data serves both.
inline void ShareAdjust(View& right,const View& left) {
    const Vec3 now{left.adjust.x-right.adjust.x,left.adjust.y-right.adjust.y,left.adjust.z-right.adjust.z};
    const Vec3 before{left.previousAdjust.x-right.previousAdjust.x,left.previousAdjust.y-right.previousAdjust.y,left.previousAdjust.z-right.previousAdjust.z};
    Shift(right.view,now);Shift(right.viewProjNow,now);Shift(right.viewProjPrev,before);
    right.adjust=left.adjust;right.previousAdjust=left.previousAdjust;
}
// A symmetric view that sees everything either eye sees. Both eyes must share one adjust.
// It stands behind the point between the eyes, far enough back that each eye is inside its frustum.
inline bool Combine(const View& left,const View& right,View& both) {
    const auto& l=left.view;
    const float forward=left.projection[11]<0?-1.0f:1.0f;
    float tanX=0,tanY=0;
    for(const View* eye:{&left,&right}) {
        const auto& p=eye->projection;const auto& m=eye->view;
        if(std::abs(p[0])<1e-6f||std::abs(p[5])<1e-6f||std::abs(p[11])<0.5f)return false;
        for(int corner=0;corner<4;++corner) {
            const float nx=corner&1?1.0f:-1.0f,ny=corner&2?1.0f:-1.0f;
            const float d[3]{(nx*p[11]-p[8])/p[0]*forward,(ny*p[11]-p[9])/p[5]*forward,forward};
            float world[3],mine[3];
            for(int r=0;r<3;++r)world[r]=d[0]*m[r*4]+d[1]*m[r*4+1]+d[2]*m[r*4+2];
            for(int c=0;c<3;++c)mine[c]=world[0]*l[c]+world[1]*l[4+c]+world[2]*l[8+c];
            if(mine[2]*forward<=1e-4f)return false;
            tanX=std::max(tanX,std::abs(mine[0]/mine[2]));tanY=std::max(tanY,std::abs(mine[1]/mine[2]));
        }
    }
    if(!(tanX>0&&tanY>0)||!std::isfinite(tanX)||!std::isfinite(tanY))return false;
    tanX*=1.02f;tanY*=1.02f;
    const Vec3 a=EyeCentre(left),b=EyeCentre(right);
    const float apart=std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));
    if(!std::isfinite(apart)||apart>64)return false;
    const float back=apart*0.5f/std::min(tanX,tanY);
    const Vec3 centre{(a.x+b.x)*0.5f-back*forward*l[2],(a.y+b.y)*0.5f-back*forward*l[6],(a.z+b.z)*0.5f-back*forward*l[10]};
    both=left;
    for(int c=0;c<3;++c)both.view[12+c]=-(centre.x*l[c]+centre.y*l[4+c]+centre.z*l[8+c]);
    auto& p=both.projection;
    p[0]=(p[0]<0?-1.0f:1.0f)/tanX;p[5]=(p[5]<0?-1.0f:1.0f)/tanY;
    p[1]=p[4]=p[8]=p[9]=p[12]=p[13]=0;
    both.position={left.adjust.x+(a.x+b.x)*0.5f,left.adjust.y+(a.y+b.y)*0.5f,left.adjust.z+(a.z+b.z)*0.5f};
    return true;
}
}
