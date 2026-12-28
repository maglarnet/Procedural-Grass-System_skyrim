"use strict";
function readPlantNIF(buffer){
 const bytes=new Uint8Array(buffer), view=new DataView(buffer), decoder=new TextDecoder();
 function fail(message){throw Error('NIF: '+message)}
 function reader(start,end){
  let at=start;
  function take(n){if(n<0||at+n>end)fail('truncated or invalid block.');const p=at;at+=n;return p}
  const u8=()=>view.getUint8(take(1)),u16=()=>view.getUint16(take(2),true),u32=()=>view.getUint32(take(4),true);
  const i32=()=>view.getInt32(take(4),true),f32=()=>view.getFloat32(take(4),true);
  function str(n){const p=take(n);return decoder.decode(bytes.subarray(p,p+n)).replace(/\0+$/,'')}
  return {take,u8,u16,u32,i32,f32,str,string:()=>str(u32()),pos:()=>at};
 }
 function list(n,fn,max=65536){if(n>max)fail('table exceeds the import limit.');return Array.from({length:n},()=>fn())}
 const nl=bytes.subarray(0,100).indexOf(10);
 if(nl<0||!decoder.decode(bytes.subarray(0,nl)).startsWith('Gamebryo File Format'))fail('expected a Gamebryo NIF.');
 const r=reader(nl+1,bytes.length);
 if(r.u32()!==0x14020007||r.u8()!==1||r.u32()!==12)fail('use a Skyrim SE/AE static NIF.');
 const count=r.u32();if(r.u32()!==100)fail('only Skyrim SE/AE stream 100 is supported.');
 for(let i=0;i<3;i++)r.take(r.u8());
 const types=list(r.u16(),r.string), indices=list(count,r.u16), sizes=list(count,r.u32);
 const stringCount=r.u32();r.u32();const strings=list(stringCount,r.string);
 r.take(4*r.u32());
 const blocks=sizes.map((size,i)=>{const start=r.take(size);return {type:types[indices[i]],open:()=>reader(start,start+size)}});
 const roots=list(r.u32(),r.i32),lines=[],maps=new Set(),active=new Set();
 let points=0,uvs=0,normals=0,faces=0,visits=0;
 function net(b){const name=strings[b.i32()]||'';b.take(b.u32()*4);b.i32();return name}
 function half(h){const s=h&32768?-1:1,e=(h>>10)&31,m=h&1023;return e===31?NaN:s*(e?1+m/1024:m/1024)*2**(e?e-15:-14)}
 function material(ref){
  const block=blocks[ref],m={offset:[0,0],scale:[1,1]};
  if(block?.type!=='BSLightingShaderProperty')return m;
  const b=block.open();b.u32();net(b);b.take(8);
  m.offset=list(2,b.f32);m.scale=list(2,b.f32);
  const tex=blocks[b.i32()];
  if(tex?.type==='BSShaderTextureSet'){
   const t=tex.open();if(t.u32()){const path=t.string().replace(/\//g,'\\');if(path)maps.add(/^textures\\/i.test(path)?path:'textures\\'+path)}
  }
  return m;
 }
 function visit(id,parent){
  if(id===-1)return;
  const block=blocks[id];if(!block||active.has(id)||active.size>128||++visits>65536)fail('invalid scene hierarchy.');
  const node=['NiNode','BSFadeNode','BSLeafAnimNode','BSOrderedNode','BSMultiBoundNode'].includes(block.type);
  if(!node&&!['BSTriShape','BSLODTriShape'].includes(block.type))fail('unsupported scene object '+block.type+'. Use a static BSTriShape mesh.');
  active.add(id);
  const b=block.open(),name=net(b);b.u32();
  const t=list(3,b.f32),rot=list(9,b.f32),s=b.f32();b.i32();
  function transform(v,direction){
   const q=t.map((x,j)=>(direction?0:x)+(direction?Math.sign(s):s)*(rot[3*j]*v[0]+rot[3*j+1]*v[1]+rot[3*j+2]*v[2]));
   return parent(q,direction);
  }
  if(node){for(const child of list(b.u32(),b.i32))visit(child,transform)}
  else{
   b.take(16);if(b.i32()!==-1)fail('skinned shapes need a static mesh export.');
   const mat=material(b.i32());b.i32();
   const lo=b.u32(),flags=b.u32()>>>12,stride=(lo&15)*4;
   const triangles=b.u16(),nv=b.u16(),size=b.u32();
   if(!(flags&1)||flags&64||stride<16||size!==stride*nv+6*triangles)fail('unsupported vertex layout.');
   if((faces+=triangles)>12000||points+nv>100000)fail('simplify the mesh to 12,000 triangles or fewer.');
   const base=points,uvBase=uvs,nBase=normals;
   const uv=((lo>>>8)&15)*4,n=((lo>>>16)&15)*4,c=((lo>>>24)&15)*4;
   for(const [flag,off] of [[2,uv],[8,n],[32,c]])if(flags&flag && (off<16||off+4>stride))fail('invalid vertex attribute offset.');
   lines.push('g '+(name||'Shape').replace(/[\r\n#]/g,' ')+' '+id);
   for(let j=0;j<nv;j++){
    const p=b.take(stride),v=transform([0,4,8].map(k=>view.getFloat32(p+k,true)),false);
    if(flags&32)v.push(...[0,1,2].map(k=>bytes[p+c+k]/255));
    lines.push('v '+v.join(' '));points++;
    if(flags&2){
     const u=half(view.getUint16(p+uv,true))*mat.scale[0]+mat.offset[0],w=half(view.getUint16(p+uv+2,true))*mat.scale[1]+mat.offset[1];
     lines.push('vt '+u+' '+(1-w));uvs++;
    }
    if(flags&8){lines.push('vn '+transform([0,1,2].map(k=>bytes[p+n+k]/127.5-1),true).join(' '));normals++}
   }
   for(let j=0;j<triangles;j++){
    const corners=list(3,b.u16).map(k=>{if(k>=nv)fail('invalid triangle index.');return (base+k+1)+'/'+(flags&2?uvBase+k+1:'')+'/'+(flags&8?nBase+k+1:'')});
    lines.push('f '+corners.join(' '));
   }
  }
  active.delete(id);
 }
 for(const root of roots)visit(root,v=>v);
 if(!faces)fail('no static triangles found.');
 return {geometry:lines.join('\n'),textures:[...maps]};
}

function nifTextureKey(path){
 const parts=path.trim().replace(/\\/g,'/').toLowerCase().split('/').filter(Boolean);
 const root=parts.lastIndexOf('textures');
 return root<0?'':parts.slice(root).join('/');
}
function indexNifTextures(files){
 const paths=new Map();
 let count=0;
 for(const file of files){
  const relative=(file.webkitRelativePath||file.name).replace(/\\/g,'/').toLowerCase();
  if(!relative.endsWith('.dds'))continue;
  const key=nifTextureKey(relative)||relative;
  paths.set(key,paths.has(key)?null:file);
  count++;
 }
 return {paths,count};
}

function findNifTexture(paths,key){
 const parts=key.split('/');
 for(let i=0;i<parts.length;i++){
  const suffix=parts.slice(i).join('/');
  if(paths.has(suffix))return paths.get(suffix);
 }
 return undefined;
}
