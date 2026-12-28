"use strict";
function complexMark(r,g,b){const x=r/127.5-1,y=g/127.5-1,z=b/127.5-1;return Math.abs(Math.hypot(x,y,z)-1)<.03}
function markOf(image){const k=(image.height-1)*image.width*4;return complexMark(image.data[k],image.data[k+1],image.data[k+2])}
function decodeDiffuseDDS(buffer){
 if(buffer.byteLength<128)throw Error('Incomplete DDS header.');
 const d=new DataView(buffer),u=o=>d.getUint32(o,true);
 if(u(0)!==0x20534444||u(4)!==124)throw Error('Invalid DDS texture.');
 const width=u(16),height=u(12),tag=String.fromCharCode(...new Uint8Array(buffer,84,4));
 if(!width||!height||width>16384||height>16384)throw Error('Use a diffuse texture of at most 16384 texels a side.');
 let start=128,kind=tag;
 if(tag==='DX10'){
  if(buffer.byteLength<148)throw Error('Incomplete DDS DX10 header.');
  kind=({71:'DXT1',72:'DXT1',74:'DXT3',75:'DXT3',77:'DXT5',78:'DXT5',98:'BC7',99:'BC7',28:'RGBA',29:'RGBA',87:'BGRA',91:'BGRA'})[u(128)];start=148;
 }else if(!(u(80)&4)&&u(88)===32){
  kind=u(92)===0xff?'RGBA':u(92)===0xff0000?'BGRA':undefined;
 }
 if(kind==='BC7')return decodeBC7(buffer,start,width,height);
 if(kind==='RGBA'||kind==='BGRA'){
  if(width*height>16777216)throw Error('Use an uncompressed texture of at most 16 megapixels, or BC7.');
  if(start+width*height*4>buffer.byteLength)throw Error('Incomplete DDS colour data.');
  const data=new Uint8ClampedArray(buffer.slice(start,start+width*height*4));
  if(kind==='BGRA')for(let i=0;i<data.length;i+=4){const r=data[i+2];data[i+2]=data[i];data[i]=r}
  const image={width,height,data};image.complex=markOf(image);return image;
 }
 if(!['DXT1','DXT3','DXT5'].includes(kind))throw Error('This DDS format is not read here. Use BC1, BC2, BC3, BC7 or 32-bit RGBA, or convert it to PNG (texconv -ft png).');
 if(width*height>16777216)throw Error('Use a BC1 to BC3 texture of at most 16 megapixels, or BC7.');
 const bytes=kind==='DXT1'?8:16,bw=Math.ceil(width/4),bh=Math.ceil(height/4);
 if(start+bw*bh*bytes>buffer.byteLength)throw Error('Incomplete DDS colour data.');
 const data=new Uint8ClampedArray(width*height*4);
 const rgb565=n=>[(n>>11)*255/31,((n>>5)&63)*255/63,(n&31)*255/31];
 for(let by=0;by<bh;by++)for(let bx=0;bx<bw;bx++){
  const base=start+(by*bw+bx)*bytes,off=base+bytes-8;
  const a=d.getUint16(off,true),b=d.getUint16(off+2,true),table=[rgb565(a),rgb565(b)];
  const cut=kind==='DXT1'&&a<=b;
  table.push(table[0].map((x,i)=>cut?(x+table[1][i])/2:(2*x+table[1][i])/3));
  table.push(cut?[0,0,0]:table[1].map((x,i)=>(2*x+table[0][i])/3));
  const bits=u(off+4),alpha=[];
  if(kind==='DXT5'){
   const x=d.getUint8(base),y=d.getUint8(base+1),steps=x>y?7:5;alpha.push(x,y);
   for(let j=1;j<steps;j++)alpha.push(((steps-j)*x+j*y)/steps);
   if(steps===5)alpha.push(0,255);
  }
  for(let j=0;j<16;j++){
   const x=bx*4+j%4,y=by*4+(j>>2);if(x>=width||y>=height)continue;
   const index=(bits>>>(j*2))&3,pos=4*(y*width+x);data.set(table[index],pos);
   let opacity=cut&&index===3?0:255;
   if(kind==='DXT3')opacity=((d.getUint8(base+(j>>1))>>((j%2)*4))&15)*17;
   if(kind==='DXT5'){
    const bit=j*3;opacity=alpha[(d.getUint16(base+2+(bit>>3),true)>>(bit%8))&7];
   }
   data[pos+3]=opacity;
  }
 }
 const image={width,height,data};image.complex=markOf(image);return image;
}
function decodeBC7(buffer,start,width,height){
 const canvas=document.createElement('canvas');canvas.width=canvas.height=1;
 const gl=canvas.getContext('webgl2');if(!gl)throw Error('Reading BC7 needs WebGL 2. Convert the DDS to PNG instead (texconv -ft png).');
 if(!gl.getExtension('EXT_texture_compression_bptc'))throw Error('This browser cannot decode BC7. Convert the DDS to PNG instead (texconv -ft png).');
 const d=new DataView(buffer),count=Math.max(1,d.getUint32(28,true)),texture=gl.createTexture();
 gl.bindTexture(gl.TEXTURE_2D,texture);
 let offset=start,levels=0;
 for(let m=0;m<count;m++){
  const w=Math.max(1,width>>m),h=Math.max(1,height>>m),size=Math.ceil(w/4)*Math.ceil(h/4)*16;
  if(offset+size>buffer.byteLength)break;
  gl.compressedTexImage2D(gl.TEXTURE_2D,m,0x8E8C,w,h,0,new Uint8Array(buffer,offset,size));offset+=size;levels++;
 }
 if(!levels)throw Error('Incomplete DDS colour data.');
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAX_LEVEL,levels-1);
 gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST_MIPMAP_NEAREST);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
 const compile=(type,src)=>{const s=gl.createShader(type);gl.shaderSource(s,src);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(s));return s};
 const prog=gl.createProgram();
 gl.attachShader(prog,compile(gl.VERTEX_SHADER,'#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.-1.,0,1);}'));
 gl.attachShader(prog,compile(gl.FRAGMENT_SHADER,'#version 300 es\nprecision highp float;uniform highp sampler2D t;uniform int lod;uniform ivec2 origin;out vec4 o;void main(){o=texelFetch(t,ivec2(gl_FragCoord.xy)+origin,lod);}'));
 gl.linkProgram(prog);if(!gl.getProgramParameter(prog,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(prog));gl.useProgram(prog);
 const readTexels=(lod,x,y,w,h)=>{
  const target=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,target);gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,w,h);
  const fb=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,fb);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,target,0);
  gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,texture);gl.uniform1i(gl.getUniformLocation(prog,'t'),0);
  gl.uniform1i(gl.getUniformLocation(prog,'lod'),lod);gl.uniform2i(gl.getUniformLocation(prog,'origin'),x,y);
  gl.viewport(0,0,w,h);gl.drawArrays(gl.TRIANGLES,0,3);
  const out=new Uint8ClampedArray(w*h*4);gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,out);
  gl.deleteFramebuffer(fb);gl.deleteTexture(target);return out;
 };
 let lod=0;while(lod<levels-1&&(width>>lod)>2048)lod++;
 const w=Math.max(1,width>>lod),h=Math.max(1,height>>lod),data=readTexels(lod,0,0,w,h),mark=readTexels(0,0,height-1,1,1);
 gl.deleteTexture(texture);gl.getExtension('WEBGL_lose_context')?.loseContext();
 return {width:w,height:h,data,complex:complexMark(mark[0],mark[1],mark[2])};
}
async function loadDiffuseAtlas(file){
 if(!file)return null;if(file.size>160*1024*1024)throw Error('Diffuse texture exceeds 160 MB.');
 if(/\.dds$/i.test(file.name))return decodeDiffuseDDS(await file.arrayBuffer());
 const bitmap=await createImageBitmap(file,{premultiplyAlpha:'none',colorSpaceConversion:'none'});
 try{
  if(bitmap.width*bitmap.height>16777216)throw Error('Use a diffuse image of at most 16 megapixels.');
  const canvas=document.createElement('canvas');canvas.width=bitmap.width;canvas.height=bitmap.height;
  const ctx=canvas.getContext('2d',{willReadFrequently:true});ctx.drawImage(bitmap,0,0);
  const image=ctx.getImageData(0,0,canvas.width,canvas.height);
  return {width:image.width,height:image.height,data:image.data,complex:markOf(image)};
 }finally{bitmap.close()}
}
function texturePreview(image){
 const scale=Math.min(1,256/image.width),w=Math.max(1,Math.round(image.width*scale)),h=Math.max(1,Math.round(image.height*scale));
 const full=document.createElement('canvas');full.width=image.width;full.height=image.height;
 full.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(image.data),image.width,image.height),0,0);
 const small=document.createElement('canvas');small.width=w;small.height=h;
 const ctx=small.getContext('2d');ctx.imageSmoothingQuality='high';ctx.drawImage(full,0,0,w,h);
 return small.toDataURL('image/png');
}
function diffuseOf(image){
 if(!image.complex)return image;
 const h=Math.max(1,image.height>>1);
 return {width:image.width,height:h,data:image.data.subarray(0,image.width*h*4),complex:false};
}
function gamePathFromMTL(mtl){
 const m=/^\s*map_Kd[ \t]+(.+)$/im.exec(mtl||'');if(!m)return '';
 const path=m[1].trim().replace(/^"|"$/g,'').replace(/\//g,'\\');
 const at=path.toLowerCase().lastIndexOf('textures\\');
 return at>=0?path.slice(at):'';
}
function bakeAtlasFace(image,uv){
 const {width,height,data}=image,sums=Array.from({length:3},()=>[0,0,0,0]);
 const sample=w=>{
  const u=w.reduce((s,t,i)=>s+t*uv[i][0],0),v=w.reduce((s,t,i)=>s+t*uv[i][1],0);
  const x=Math.floor((u-Math.floor(u))*width),y=height-1-Math.floor((v-Math.floor(v))*height);
  const k=(y*width+x)*4,alpha=data[k+3]/255;if(alpha<.05)return;
  for(let j=0;j<3;j++){
   const weight=alpha*(w[j]**8+.00001);sums[j][3]+=weight;
   for(let c=0;c<3;c++)sums[j][c]+=weight*data[k+c]/255;
  }
 };
 const steps=8;
 for(let i=0;i<steps;i++)for(let j=0;j<steps-i;j++){
  const a=(i+1/3)/steps,b=(j+1/3)/steps;sample([a,b,1-a-b]);
 }
 return sums[0][3]?sums.map(row=>row.slice(0,3).map(v=>v/row[3])):null;
}
