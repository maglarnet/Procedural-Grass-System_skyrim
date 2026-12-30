"use strict";
const TAU=2*Math.PI, limits=[1000,250,63], round=n=>Math.round(n*1000)/1000, vertexSize=17;
const add=(a,b)=>a.map((v,i)=>v+b[i]), sub=(a,b)=>a.map((v,i)=>v-b[i]), mul=(a,s)=>a.map(v=>v*s);
const dot=(a,b)=>a.reduce((s,v,i)=>s+v*b[i],0), cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const unit=a=>mul(a,1/(Math.hypot(...a)||1)), rgb=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16)/255);
const hex=a=>'#'+a.map(x=>Math.round(Math.min(1,Math.max(0,x))*255).toString(16).padStart(2,'0')).join('');
function rng(seed){return ()=>{seed=(seed+0x6D2B79F5)|0;let t=Math.imul(seed^seed>>>15,1|seed);t=(t+Math.imul(t^t>>>7,61|t))^t;return ((t^t>>>14)>>>0)/4294967296}}
const presets={
 daisy:['Meadow daisy',48,13,5,13,'#789c4d','#fff3d5','#e9b640'],
 bluebell:['Woodland bluebell',52,12,5,5,'#527e4c','#9892e5','#c4b3f2'],
 fern:['Lady fern',44,18,8,4,'#658952','#a2bd63','#799b45'],
 clover:['White clover',22,9,4,5,'#598745','#a4c077','#dde4b1'],
 reed:['Marsh reed',91,26,6,3,'#829754','#bb8f58','#dec387']
};
function design(type){
 const [name,height,spread,leaves,parts,green,bloom,accent]=presets[type];
 return {id:name.toLowerCase().replaceAll(' ','_'),name,author:'',license:'CC0-1.0',seed:1234,
 params:{type,height,spread,leaves,parts,curve:.12,green,bloom,accent,showLeaves:true,showCrown:true,variants:1},
 motion:{stemSway:3,stiffness:1,branchAmplitude:2,flutterAmplitude:.6,flutterFrequency:6,foldLimitDegrees:80},
 instance:{scaleMin:.8,scaleMax:1.2,tiltMaxDegrees:6,hueJitter:.03,valueJitter:.12}};
}
function geometry(p,seed,lod){
 const random=rng(seed),H=p.height,R=p.spread,angle=random()*TAU,bend=H*p.curve*(.8+.4*random()),out=[];
 const green=rgb(p.green),flower=rgb(p.bloom),accent=rgb(p.accent);
 const radial=(a,r,z)=>[Math.cos(a)*r,Math.sin(a)*r,z];
 const stem=t=>radial(angle,bend*t*t,H*t);
 function vertex(pos,c,trans,branch,edge,phase,fol,n){return {pos,c,w:[trans,branch,edge,Math.min(.999,phase),fol],n}}
 function tri(a,b,c){
  const normal=unit(cross(sub(b.pos,a.pos),sub(c.pos,a.pos)));
  for(const q of [a,b,c])out.push(...[...q.pos,...(q.n||normal),...q.c,...q.w].map(round),.5,.5,0);
 }
 function stalk(path,rad,segments,sides){
  const rings=[];
  for(let j=0;j<=segments;j++){
   const t=j/segments,center=path(t),tangent=unit(sub(path(Math.min(1,t+.001)),path(Math.max(0,t-.001))));
   const u=unit(cross(tangent,[0,1,0])),v=cross(tangent,u);
   rings.push(Array.from({length:sides},(_,i)=>{
    const n=add(mul(u,Math.cos(i*TAU/sides)),mul(v,Math.sin(i*TAU/sides)));
    return vertex(add(center,mul(n,rad*(1-.5*t))),green,.1,0,0,0,1,n);
   }));
  }
  for(let j=0;j<segments;j++)for(let i=0;i<sides;i++){
   const k=(i+1)%sides,a=rings[j],b=rings[j+1];tri(a[i],a[k],b[i]);tri(a[k],b[k],b[i]);
  }
 }
 function blade(base,a,length,width,rise,arch,c,fol,phase,detail){
  const point=(f,w,z)=>add(add(base,radial(a,length*f,rise*f+z)),radial(a+Math.PI/2,width*w,0));
  const v=(f,w,z,e)=>vertex(point(f,w,z),mul(c,.79+.21*f),fol?.54:.82,f,e,phase,fol);
  const root=v(0,0,0,0),left=v(.52,1,arch,1),right=v(.52,-1,arch,1),tip=v(1,0,0,0);
  if(detail===0){tri(root,left,tip);return}
  if(detail===1){tri(root,left,right);tri(left,tip,right);return}
  const ridge=v(.52,0,arch+width*.24,0);tri(root,left,ridge);tri(root,ridge,right);tri(left,tip,ridge);tri(ridge,tip,right);
 }
 const keep=(i,total,n)=>Math.ceil((i+1)*n/total)>Math.ceil(i*n/total);
 const pathStem=(path,r)=>stalk(path,r,lod===0?4:1,lod===0?4:3);
 if(p.type==='fern'||p.type==='clover'){
  const count=p.parts;
  for(let i=0;i<count;i++){
   const a=angle+i*TAU/count+.18*(random()-.5),s=i===0?1:.71+.26*random(),phase=random();
   const end=radial(a,R*.82*s,H*s);
   const path=t=>add(mul(end,t),[0,0,H*.16*Math.sin(Math.PI*t)]);
   if(!keep(i,count,Math.min(count,[6,4,3][lod])))continue;
   if(lod===0)stalk(path,Math.max(.17,H*.009),2,3);
   else blade([0,0,0],a,R*.82*s,H*.014,H*s,H*.1,green,1,phase,0);
   if(p.type==='clover'&&p.showCrown){
    for(let j=0;j<3;j++)blade(end,a+j*TAU/3,R*.59,R*.25,H*.06,H*.09,flower,1,(phase+j*.29)%1,lod===0?2:lod===1?1:0);
   }
   if(p.type==='fern'&&p.showLeaves){
    const pairs=Math.min(p.leaves,[9,4,2][lod]);
    for(let k=0;k<pairs;k++){
     const t=.14+.82*(k+.5)/pairs,len=R*(1-.72*t);
     for(const side of [-1,1])blade(path(t),a+side*1.02,len,len*.17,H*.11,H*.055,k%2?green:flower,1,(phase+k*.13)%1,lod===0?1:0);
    }
   }else if(p.type==='clover'&&p.showLeaves&&lod<2)
    blade(path(.43),a+2,R*.44,R*.16,H*.17,H*.05,green,1,phase,lod===0?2:1);
  }
 }else{
  pathStem(stem,Math.max(.32,H*.012));
  for(let i=0;i<p.leaves;i++){
   const a=angle+i*2.39996+random()*.32,t=.1+.62*i/Math.max(1,p.leaves-1),s=.75+.25*random();
   if(p.showLeaves&&keep(i,p.leaves,Math.min(p.leaves,[12,6,2][lod])))
    blade(stem(t),a,R*s*(p.type==='reed'?1.4:1),R*(p.type==='reed'?.09:.19),H*.18,H*.10,green,1,random(),[2,1,0][lod]);else random();
  }
  if(p.showCrown){
   if(p.type==='daisy'){
    const count=Math.min(p.parts,[24,14,6][lod]),top=stem(1);
    for(let i=0;i<count;i++)blade(top,angle+i*TAU/count,R*.84,R*1.88/count,H*.035,H*.055,flower,0,(i*.618+angle/TAU)%1,lod===0?2:1-(lod===2));
    const sides=[10,6,2][lod],v=pos=>vertex(pos,accent,.35,0,0,0,0);
    if(lod===2){const q=Array.from({length:4},(_,i)=>v(add(top,radial(i*TAU/4,R*.22,H*.074))));tri(q[0],q[1],q[2]);tri(q[0],q[2],q[3])}
    else for(let i=0;i<sides;i++)tri(v(add(top,[0,0,H*.09])),v(add(top,radial(i*TAU/sides,R*.22,H*.045))),v(add(top,radial((i+1)*TAU/sides,R*.22,H*.045))));
   }else{
    const count=Math.min(p.parts,[10,5,2][lod]),sides=[6,4,3][lod];
    for(let j=0;j<count;j++){
     const t=count===1?1:.58+.42*j/(count-1),a=angle+j*2.4,bell=p.type==='bluebell',b=stem(t);
     const top=add(b,radial(a,bell?R*.46:R*.14,H*.04)),phase=(j*.618+angle/TAU)%1;
     if(bell)blade(b,a,R*.46,H*.012,H*.04,H*.04,green,1,phase,0);
     const tip=add(top,radial(a,bell?R*.27:R*.12,bell?-H*.16:H*.12));
     const ring=i=>vertex(add(tip,radial(i*TAU/sides,R*(bell?.30:.13),bell?0:-H*.065)),flower,.75,.8,1,phase,0);
     const crown=vertex(top,bell?accent:flower,.65,0,0,phase,0);
     for(let i=0;i<sides;i++){tri(crown,ring(i),ring(i+1));if(!bell&&lod<2)tri(ring(i),vertex(tip,accent,.5,1,0,phase,0),ring(i+1))}
    }
   }
  }
 }
 return {stride:vertexSize,vertices:out};
}
function bounds(v,stride=vertexSize){let height=-Infinity,radius=0,min=Infinity;for(let i=0;i<v.length;i+=stride){height=Math.max(height,v[i+2]);min=Math.min(min,v[i+2]);radius=Math.max(radius,Math.hypot(v[i],v[i+1]))}return {height:round(height),radius:round(radius),min}}
function farSample(v,r,stride=vertexSize){
 const size=160,depth=new Float32Array(size*size).fill(-Infinity),colors=new Float32Array(depth.length*3);
 for(let i=0;i<v.length;i+=3*stride){
  const pt=j=>[(v[j]/r+1)*size/2,(v[j+1]/r+1)*size/2,v[j+2]];
  const [a,b,c]=[i,i+stride,i+2*stride].map(pt);
  const area=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1]);if(Math.abs(area)<1e-8)continue;
  for(let y=Math.max(0,Math.floor(Math.min(a[1],b[1],c[1])));y<Math.min(size,Math.ceil(Math.max(a[1],b[1],c[1])));y++)
   for(let x=Math.max(0,Math.floor(Math.min(a[0],b[0],c[0])));x<Math.min(size,Math.ceil(Math.max(a[0],b[0],c[0])));x++){
    const u=((b[1]-c[1])*(x+.5-c[0])+(c[0]-b[0])*(y+.5-c[1]))/area,w=((c[1]-a[1])*(x+.5-c[0])+(a[0]-c[0])*(y+.5-c[1]))/area,k=1-u-w;
    if(Math.min(u,w,k)<0)continue;
    const z=u*a[2]+w*b[2]+k*c[2],idx=y*size+x;if(z<depth[idx])continue;depth[idx]=z;
    for(let n=0;n<3;n++)colors[idx*3+n]=(u*v[i+6+n]+w*v[i+stride+6+n]+k*v[i+2*stride+6+n])**2.2;
   }
 }
 let count=0,sum=[0,0,0];depth.forEach((z,i)=>{if(Number.isFinite(z)){count++;for(let j=0;j<3;j++)sum[j]+=colors[i*3+j]}});
 return {color:hex(sum.map(x=>(x/Math.max(count,1))**(1/2.2))),coverage:round(Math.min(1,count/(Math.PI*(size/2)**2)))};
}
function stitchPlantMotion(variants){
 for(const {lods} of variants) for(const {vertices:v,stride} of lods){
  const corners=new Map();
  for(let i=0;i<v.length;i+=stride){
   const key=v.slice(i,i+3).join(',');
   if(!corners.has(key)) corners.set(key,[]);
   corners.get(key).push(i);
  }
  for(const group of corners.values()){
   if(group.length<2) continue;
   const first=group[0], reference=v.slice(first+3,first+6);
   let sum=[0,0,0], branch=v[first+10], flutter=v[first+11];
   for(const i of group){
    const n=v.slice(i+3,i+6);
    sum=add(sum,mul(n,dot(n,reference)<0?-1:1));
    branch=Math.min(branch,v[i+10]);
    flutter=Math.min(flutter,v[i+11]);
   }
   const normal=unit(sum).map(round);
   for(const i of group){
    if(flutter>0) for(let k=0;k<3;k++) v[i+3+k]=normal[k];
    v[i+10]=branch;
    v[i+11]=flutter;
    v[i+12]=v[first+12];
   }
  }
 }
}
function makePlant(d, repairMotion=true){
 const variants=Array.from({length:d.params.variants},(_,i)=>({lods:[0,1,2].map(l=>geometry(d.params,d.seed+i*9781,l))}));
 if(repairMotion) stitchPlantMotion(variants);
 const v=variants[0].lods[0].vertices,{height,radius}=bounds(v);
 return bakeStemSway({format:'NMN_Plant',version:2,id:d.id,name:d.name,author:d.author,license:d.license,
 generator:{...(repairMotion?{motionRevision:1}:{}),name:'NMN Plant Generator',version:'0.1.0',seed:d.seed,params:{...d.params}},height,radius,instance:{...d.instance},motion:{...d.motion},far:farSample(v,radius),variants});
}
const motionRanges={stiffness:[.05,4],branchAmplitude:[0,Infinity],flutterAmplitude:[0,Infinity],flutterFrequency:[.5,15],foldLimitDegrees:[0,85]};
const instanceRanges={scaleMin:[.001,Infinity],scaleMax:[.001,Infinity],tiltMaxDegrees:[0,180],hueJitter:[0,1],valueJitter:[0,1]};
const texturePathPattern=/^textures[\\/][^:*?"<>|]+\.dds$/i;
function validTexturePath(path){return typeof path==='string'&&path.length<=260&&texturePathPattern.test(path)&&!/(^|[\\/])\.\.([\\/]|$)/.test(path)}
function validate(o){
 const errors=new Set(),bad=m=>errors.add(m),inRange=(x,min,max)=>Number.isFinite(x)&&x>=min&&x<=max;
 if(o?.format!=='NMN_Plant'||![1,2,3].includes(o.version))return ['Expected NMN_Plant format version 1, 2 or 3.'];
 const stride=o.version===1?14:vertexSize,textured=o.version===3;
 if(textured&&!validTexturePath(o.texture?.diffuse))bad('Give the texture\'s game path, as textures\\folder\\name.dds.');
 if(textured&&!inRange(o.texture?.alpha,0,1))bad('Set the texture\'s alpha cut-out between 0 and 1.');
 if(!textured&&o.texture!==undefined)bad('Only an NMN_Plant 3 file carries a texture.');
 if(typeof o.id!=='string'||!/^[a-z0-9_]{1,40}$/.test(o.id))bad('Use 1–40 lowercase letters, digits or underscores for the plant ID.');
 for(const k of ['name','author','license'])if(typeof o[k]!=='string')bad('Supply text for '+k+'.');
 if(!o.license?.length)bad('Choose a design license, or write your terms.');
 for(const [key,ranges] of [['motion',motionRanges],['instance',instanceRanges]])for(const [k,[a,b]] of Object.entries(ranges))if(!inRange(o[key]?.[k],a,b))bad('Check '+key+' / '+k+'.');
 if(o.motion?.windScale!==undefined&&!inRange(o.motion.windScale,0,1))bad('Invalid wind response.');
 if(o.motion?.pressSquash!==undefined&&!inRange(o.motion.pressSquash,0,.95))bad('Invalid squash amount.');
 if(o.instance?.scaleMin>o.instance?.scaleMax)bad('Minimum scale exceeds maximum scale.');
 if(!/^#[0-9a-f]{6}$/i.test(o.far?.color)||!inRange(o.far?.coverage,0,1))bad('Invalid far colour or coverage.');
 if(!Array.isArray(o.variants)||!inRange(o.variants.length,1,4))return [...errors,'A plant file holds one to four shapes.'];
 o.variants.forEach((variant,vi)=>{
  if(!Array.isArray(variant?.lods)||variant.lods.length!==3){bad('Every shape needs three LODs.');return}
  variant.lods.forEach((lod,l)=>{
   const tag=(o.variants.length>1?'Shape '+(vi+1)+', ':'')+'LOD '+l+' — ',v=lod?.vertices;
   if(lod?.stride!==stride||!Array.isArray(v)||!v.length||v.length%(3*stride)){bad(tag+'expected whole '+stride+'-value triangles.');return}
   if(v.length/(3*stride)>limits[l])bad(tag+'reduce leaves or crown count to fit '+limits[l]+' triangles.');
   if(!v.every(Number.isFinite)){bad(tag+'contains a non-finite coordinate or attribute.');return}
   const b=bounds(v,stride);if(b.height>200||b.radius>128.001)bad(tag+'reduce height, spread or curvature.');
   if(!l&&(b.min< -2||b.min>2))bad(tag+'root must touch the ground.');
   if(!vi&&!l&&(o.height!==b.height||o.radius!==b.radius))bad('Stored height or radius differs from the near geometry.');
   for(let i=0;i<v.length;i+=stride){
    if(Math.hypot(v[i],v[i+1])>128)bad(tag+'horizontal reach exceeds 128.');
    if(!inRange(Math.hypot(...v.slice(i+3,i+6)),.9,1.1))bad(tag+'invalid normal.');
    if(v.slice(i+6,i+14).some(n=>n<0||n>1)||v[i+12]>=1)bad(tag+'invalid colour or motion weight.');
    if(stride>14&&!textured&&(v[i+14]<0||v[i+14]>1||v[i+15]<0||v[i+15]>1||!Number.isInteger(v[i+16])||v[i+16]<0||v[i+16]>=surfaceSlots))bad(tag+'invalid surface coordinates or tile.');
    if(textured&&(Math.abs(v[i+14])>64||Math.abs(v[i+15])>64||v[i+16]!==0))bad(tag+'invalid texture coordinates.');
    if(i%(3*stride)===0){const [a,b,c]=[i,i+stride,i+2*stride].map(j=>v.slice(j,j+3));if(Math.hypot(...cross(sub(b,a),sub(c,a)))*.5<.0001)bad(tag+'triangle too small. Increase plant size or width.')}
   }
  });
 });
 return [...errors];
}

function bakeStemSway(o){
 const {stemSway:stem=0,...motion}=o.motion;
 o.motion=motion;
 if(motion.windScale===0){
  o.generator.restWind={stem,local:motion.branchAmplitude,flutter:motion.flutterAmplitude,stiffness:motion.stiffness};
  motion.stiffness=4;motion.branchAmplitude=0;motion.flutterAmplitude=0;
 }
 if(motion.pressSquash>0){
  o.generator.restFold=motion.foldLimitDegrees;
  motion.foldLimitDegrees=0;
 }
 if(!stem||motion.windScale===0)return o;
 const local=motion.branchAmplitude,total=stem+local;
 o.generator.sway={stem,local};
 motion.branchAmplitude=round(total);
 o.variants.forEach(({lods},index)=>{
  const top=Math.max(.001,bounds(lods[0].vertices).height);
  const phase=TAU*rng(o.generator.seed+9781*index)();
  const dx=Math.cos(phase),dy=Math.sin(phase);
  for(const {vertices:v,stride} of lods){
   for(let i=0;i<v.length;i+=stride){
    const h=Math.min(1,Math.max(0,v[i+2]/top));
    const a=stem*h,b=local*v[i+10],angle=TAU*v[i+12];
    const x=a*dx+b*Math.cos(angle),y=a*dy+b*Math.sin(angle);
    v[i+10]=round(Math.min(1,Math.hypot(x,y)/total));
    if(a>0)v[i+12]=round(1+Math.atan2(y,x)/TAU)%1;
   }
  }
 });
 return o;
}
