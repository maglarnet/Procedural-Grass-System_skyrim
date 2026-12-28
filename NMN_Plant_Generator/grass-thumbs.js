"use strict";
async function specimenPhoto(lod,texture){
 const canvas=document.createElement('canvas'),size=112;
 canvas.width=canvas.height=size;
 const ctx=canvas.getContext('2d'),image=ctx.createImageData(size,size);
 let pixels=null;
 if(texture?.preview?.startsWith('data:image/png;base64,')){
  const img=new Image();img.src=texture.preview;
  try{
   await img.decode();
   const c=document.createElement('canvas');c.width=img.width;c.height=texture.complex?Math.max(1,img.height>>1):img.height;
   const t=c.getContext('2d');t.drawImage(img,0,0);pixels=t.getImageData(0,0,c.width,c.height);
  }catch{  }
 }
 const v=lod.vertices,points=[];
 let left=Infinity,top=Infinity,right=-Infinity,bottom=-Infinity;
 for(let i=0;i<v.length;i+=lod.stride){
  const depth=-.5*v[i]+.866*v[i+1],x=.866*v[i]+.5*v[i+1],y=-.91*v[i+2]+.4*depth;
  left=Math.min(left,x);right=Math.max(right,x);top=Math.min(top,y);bottom=Math.max(bottom,y);
  points.push({x,y,z:.91*depth+.4*v[i+2],i});
 }
 const scale=100/Math.max(.001,right-left,bottom-top);
 for(const p of points){p.x=56+(p.x-(right+left)/2)*scale;p.y=56+(p.y-(bottom+top)/2)*scale}
 const depths=new Float32Array(size*size).fill(-Infinity);
 for(let j=0;j<points.length;j+=3){
  const [a,b,c]=points.slice(j,j+3),det=(b.y-c.y)*(a.x-c.x)+(c.x-b.x)*(a.y-c.y);
  if(Math.abs(det)<1e-8)continue;
  const shade=.72+.28*Math.abs(.35*v[a.i+3]+.4*v[a.i+4]+.8*v[a.i+5]);
  for(let y=Math.floor(Math.min(a.y,b.y,c.y));y<=Math.ceil(Math.max(a.y,b.y,c.y));y++){
   for(let x=Math.floor(Math.min(a.x,b.x,c.x));x<=Math.ceil(Math.max(a.x,b.x,c.x));x++){
    const u=((b.y-c.y)*(x+.5-c.x)+(c.x-b.x)*(y+.5-c.y))/det;
    const w=((c.y-a.y)*(x+.5-c.x)+(a.x-c.x)*(y+.5-c.y))/det,h=1-u-w;
    if(Math.min(u,w,h)<0)continue;
    const at=y*size+x,z=u*a.z+w*b.z+h*c.z;
    if(z<depths[at])continue;
    const interp=k=>u*v[a.i+k]+w*v[b.i+k]+h*v[c.i+k];
    let texel=0;
    if(pixels){
     const tx=frac(interp(14)),ty=frac(interp(15));
     texel=4*(Math.floor(tx*pixels.width)+Math.floor(ty*pixels.height)*pixels.width);
     if(pixels.data[texel+3]/255<(texture.alpha??.5))continue;
    }
    depths[at]=z;
    for(let k=0;k<3;k++)image.data[4*at+k]=interp(6+k)*shade*(pixels?pixels.data[texel+k]:255);
    image.data[4*at+3]=255;
   }
  }
 }
 ctx.putImageData(image,0,0);return canvas.toDataURL();
}
