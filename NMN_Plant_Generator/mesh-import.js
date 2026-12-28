"use strict";
function readPalette(text){
 const palette=new Map();let current='';
 for(const line of text.split(/\r?\n/)){
  const [key,...args]=line.split('#')[0].trim().split(/\s+/);
  if(key==='newmtl')current=args.join(' ');
  if(key==='Kd'&&current&&args.length>=3){
   const values=args.slice(0,3).map(Number);
   if(!values.every(Number.isFinite))throw Error('Invalid diffuse colour in '+current);
   palette.set(current,hex(values));
  }
 }
 return palette;
}
function meshFaceNormal(tri){return cross(sub(tri[1].slice(0,3),tri[0].slice(0,3)),sub(tri[2].slice(0,3),tri[0].slice(0,3)))}
function thinMeshIslands(tris,budget){
 const parent=tris.map((_,i)=>i),owners=new Map();
 function root(i){
  while(parent[i]!==i){parent[i]=parent[parent[i]];i=parent[i]}
  return i;
 }
 tris.forEach((face,i)=>{
  for(const v of face){
   const key=v[9]+':'+v.slice(0,3).join(',');
   if(owners.has(key))parent[root(i)]=root(owners.get(key));
   else owners.set(key,i);
  }
 });
 const groups=new Map();
 tris.forEach((face,i)=>{
  const key=root(i);if(!groups.has(key))groups.set(key,[]);
  groups.get(key).push(face);
 });
 if(groups.size<4||Array.from(groups.values()).some(g=>g.length>Math.min(16,budget/3)))return null;
 const islands=Array.from(groups.values(),faces=>{
  const center=[0,0,0];let area=0;
  for(const face of faces){
   area+=Math.hypot(...meshFaceNormal(face));
   for(const v of face)for(let k=0;k<3;k++)center[k]+=v[k]/(3*faces.length);
  }
  return {faces,center,area,distance:Infinity};
 });
 const kept=[];
 let choice=islands.reduce((a,b)=>a.area>=b.area?a:b);
 while(choice){
  kept.push(...choice.faces);choice.distance=-1;
  let next=null;
  for(const g of islands){
   if(g.distance<0||g.faces.length>budget-kept.length)continue;
   const d=g.center.reduce((sum,x,k)=>sum+(x-choice.center[k])**2,0);
   g.distance=Math.min(g.distance,d);
   if(!next||g.distance>next.distance||g.distance===next.distance&&g.area>next.area)next=g;
  }
  choice=next;
 }
 return kept;
}
function meshLOD(tris,budget,adaptive=false){
 if(tris.length<=budget)return tris;
 if(adaptive){const cards=thinMeshIslands(tris,budget);if(cards)return cards}
 let best=null;const height=100;
 function cluster(steps){
  const cells=new Map(),cellKey=v=>[v[9],...v.slice(0,3).map(x=>Math.round(x*steps/height))].join(':');
  for(const face of tris)for(const v of face){const k=cellKey(v);let c=cells.get(k);if(!c){c=[0,0,0,0];cells.set(k,c)}for(let j=0;j<3;j++)c[j]+=v[j];c[3]++}
  const result=[],seen=new Set();
  for(const face of tris){
   const keys=face.map(cellKey);if(new Set(keys).size!==3)continue;
   const key=keys.slice().sort().join('|');if(seen.has(key))continue;seen.add(key);
   const tri=face.map((v,i)=>{const c=cells.get(keys[i]);return [...c.slice(0,3).map(x=>round(x/c[3])),...v.slice(3)]});
   if(Math.hypot(...meshFaceNormal(tri))>.0003)result.push(tri);
  }
  return result;
 }
 let upper=256;
 for(const steps of [128,80,50,32,24,18,14,11,9,7,6,5,4,3,2]){
  const result=cluster(steps);
  if(result.length<=budget&&adaptive&&result.length<budget*.95){
   let closest=result;
   for(let j=1;j<=6;j++){
    const candidate=cluster(steps+(upper-steps)*j/7);
    if(candidate.length<=budget&&candidate.length>closest.length)closest=candidate;
   }
   if(closest.length)return closest;
  }
  if(result.length>=1&&result.length<=budget)return result;
  if(result.length>budget)best=result;
  upper=steps;
 }
 return (best||tris).slice().sort((a,b)=>Math.hypot(...meshFaceNormal(b))-Math.hypot(...meshFaceNormal(a))).slice(0,budget);
}
function parseOBJ(text,name,axis,mtl='',atlas=null,options={}){
 const uvCoords=[],textured=!!(atlas&&options.textured),diffuse=atlas?diffuseOf(atlas):null;
 if(atlas&&new Set([...mtl.matchAll(/^\s*map_Kd[ \t]+(.+)$/gim)].map(m=>m[1].trim())).size>1)throw Error('This importer takes one shared diffuse atlas. Combine the colour images into a single UV atlas first.');
 const points=[],normals=[],faces=[],materials=[],labels=new Map(),palette=readPalette(mtl);
 let material='',group='Mesh',hasVertexColors=false;
 const rotate=a=>axis==='Y'?[a[0],-a[2],a[1]]:a;
 const index=(s,list)=>{const i=Number(s),at=i>0?i-1:list.length+i;if(!Number.isInteger(i)||i===0||at<0||at>=list.length)throw Error('Invalid vertex or normal index');return list[at]};
 for(const [lineNo,line] of text.split(/\r?\n/).entries()){
  const [k,...a]=line.split('#')[0].trim().split(/\s+/);
  try{
   if(k==='v'||k==='vn'){const vals=a.map(Number);if(vals.length<3||!vals.every(Number.isFinite))throw Error('Invalid coordinates');
    if(k==='v'&&(vals.length===6||vals.length===7))hasVertexColors=true;
    if(k==='vn')normals.push(unit(rotate(vals.slice(0,3))));
    else points.push([...rotate(vals.slice(0,3)),...(vals.length===6||vals.length===7?vals.slice(3,6).map(x=>Math.min(1,Math.max(0,x))):[1,1,1])]);
   }else if(k==='vt'&&atlas){
    const uv=a.slice(0,2).map(Number);if(uv.length!==2||!uv.every(Number.isFinite))throw Error('Invalid UV coordinates');
    uvCoords.push(uv);
   }else if(k==='usemtl')material=a.join(' ');
   else if(k==='o'||k==='g')group=a.join(' ')||'Mesh';
   else if(k==='f'){
    if(a.length<3||a.length>128)throw Error('Triangulate this face before importing');
    const corners=a.map(token=>{const [p,t,n]=token.split('/');if(atlas&&!t)throw Error('Missing UVs. Re-export the original mesh with UVs enabled using the updated Blender helper.');return {p:index(p,points),uv:atlas?index(t,uvCoords):null,n:n?index(n,normals):null}});
    const label=material||group;
    if(!labels.has(label)){
     if(labels.size>=64)throw Error('Combine the mesh into 64 or fewer materials');
     labels.set(label,materials.length);materials.push({name:label,color:atlas?'#ffffff':palette.get(label)||(hasVertexColors?'#ffffff':'#779451'),foliage:1,translucency:.5,branch:.45,flutter:.25});
    }
    const m=labels.get(label);
    const ref=corners.map(({p},i)=>cross(p.slice(0,3),corners[(i+1)%corners.length].p.slice(0,3))).reduce(add,[0,0,0]);
    if(corners.length>3&&corners.some(({p},i)=>{const b=corners[(i+1)%corners.length].p,c=corners[(i+2)%corners.length].p;return dot(cross(sub(b.slice(0,3),p.slice(0,3)),sub(c.slice(0,3),b.slice(0,3))),ref)<-1e-10}))throw Error('Concave polygon. Export with Triangulate Faces enabled');
    for(let j=1;j<corners.length-1;j++){
     const tri=[corners[0],corners[j],corners[j+1]],face=unit(meshFaceNormal(tri.map(v=>v.p)));
     if(!Math.hypot(...face))continue;
     const baked=atlas?bakeAtlasFace(diffuse,tri.map(q=>q.uv)):null;
     if(atlas&&!baked)continue;
     faces.push(tri.map(({p,n,uv},i)=>[...p.slice(0,3),...(n&&Math.hypot(...n)>.1?n:face),...(baked?baked[i]:p.slice(3)),m,...(textured?uv:[])]));
     if(faces.length>12000)throw Error('Simplify to 12,000 source triangles or fewer in Blender');
    }
   }
  }catch(e){throw Error('OBJ line '+(lineNo+1)+' · '+e.message)}
 }
 if(!faces.length)throw Error('No usable mesh faces in this OBJ.');
 const lo=[Infinity,Infinity,Infinity],hi=lo.map(x=>-x);
 for(const tri of faces)for(const v of tri)for(let j=0;j<3;j++){lo[j]=Math.min(lo[j],v[j]);hi[j]=Math.max(hi[j],v[j])}
 const h=hi[2]-lo[2];if(h<=1e-10)throw Error('Mesh has zero height. Try the other up axis.');
 const anchors=faces.flat().filter(v=>v[2]<=lo[2]+h*.01),center=[0,1].map(j=>anchors.reduce((s,v)=>s+v[j],0)/anchors.length);
 for(const tri of faces)for(const v of tri){v[0]=round((v[0]-center[0])*100/h);v[1]=round((v[1]-center[1])*100/h);v[2]=round((v[2]-lo[2])*100/h);for(let j=3;j<9;j++)v[j]=round(v[j]);for(let j=10;j<v.length;j++)v[j]=roundUV(v[j])}
 const near=meshLOD(faces,limits[0]),heavy=near.length>256;
 const midBudget=Math.min(limits[1],Math.max(64,Math.round(near.length/4)));
 const farBudget=Math.min(limits[2],Math.max(16,Math.round(near.length/16)));
 const mid=meshLOD(near,midBudget,heavy),far=meshLOD(mid,farBudget,heavy);
 let bottom=Infinity,top=-Infinity,reach=0;for(const tri of near)for(const v of tri){bottom=Math.min(bottom,v[2]);top=Math.max(top,v[2]);reach=Math.max(reach,Math.hypot(v[0],v[1]))}
 if(top-bottom<.001)throw Error('Reduction flattened this mesh. Simplify it in Blender first.');
 const levels=[near,mid,far].map(level=>level.map(tri=>tri.map(v=>[...v.slice(0,3).map((x,j)=>round((x-(j===2?bottom:0))*100/(top-bottom))),...v.slice(3)])));
 const d=blank();d.motion.stemSway=0;d.name=name.replace(/\.(?:obj|nif)$/i,'').slice(0,80);d.id=d.name.toLowerCase().replace(/[^a-z0-9]+/g,'_').replace(/^_|_$/g,'').slice(0,40)||'imported_plant';
 const nativeNif=/\.nif$/i.test(name);
 const sourceHeight=h*(top-bottom)/100;
 const height=options.height??(nativeNif?sourceHeight:Math.max(1,Math.min(48,Math.floor(120*(top-bottom)/(reach||1)))));
 if(nativeNif){
  if(height>200)throw Error('NIF height is '+round(height)+' units. Enter a height override of 200 or less to fit the plant format.');
  d.instance.scaleMin=d.instance.scaleMax=1;
 }
 d.params={type:'mesh',variants:1,height,sourceCount:faces.length,materials,levels};
 if(textured)d.params.texture={path:options.path||gamePathFromMTL(mtl),alpha:.5,complex:!!atlas.complex,preview:texturePreview(atlas)};
 d.params.fill=fillMatch(levelMatch(levels,textured?diffuse:null,.5));
 return d;
}
function roundUV(x){return Math.round(x*100000)/100000}
function checkTexture(t){
 if(t===undefined)return;
 if(typeof t?.path!=='string'||t.path.length>260||!Number.isFinite(t.alpha)||t.alpha<0||t.alpha>1||typeof t.complex!=='boolean'||typeof t.preview!=='string'||!t.preview.startsWith('data:image/png;base64,')||t.preview.length>4e6)throw Error('Invalid mesh texture.');
}
function checkMesh(p){
 checkTexture(p?.texture);const corner=p?.texture?12:10;
 if(p?.type!=='mesh'||p.variants!==1||!Number.isFinite(p.height)||p.height<=0||p.height>200||!Number.isInteger(p.sourceCount)||p.sourceCount<1||p.sourceCount>12000)throw Error('Invalid mesh dimensions.');
 if(!Array.isArray(p.materials)||!p.materials.length||p.materials.length>64||p.materials.some(m=>typeof m?.name!=='string'||!/^#[a-f0-9]{6}$/i.test(m.color)||!['foliage','translucency','branch','flutter'].every(k=>Number.isFinite(m[k])&&m[k]>=0&&m[k]<=1)))throw Error('Invalid mesh materials.');
 if(!Array.isArray(p.levels)||p.levels.length!==3||p.levels.some((l,i)=>!Array.isArray(l)||!l.length||l.length>limits[i]||l.some(t=>!Array.isArray(t)||t.length!==3||t.some(v=>!Array.isArray(v)||v.length!==corner||!v.every(Number.isFinite)||!Number.isInteger(v[9])||!p.materials[v[9]]))))throw Error('Invalid imported mesh geometry.');
 checkFill(p.fill);
}
const fillAuto=2.5,fillMost=3;
function checkFill(f){
 if(f===undefined)return;
 if(!f||typeof f!=='object'||!['mid','far'].every(k=>Number.isFinite(f[k])&&f[k]>=1&&f[k]<=fillMost))throw Error('Invalid distance fill.');
}
function sideColours(tris,image,cut=.5){
 const bins=new Float64Array(64),bin=(r,g,b)=>Math.min(3,r>>6)*16+Math.min(3,g>>6)*4+Math.min(3,b>>6);
 for(const t of tris){
  const c=cross(sub(t[1].slice(0,3),t[0].slice(0,3)),sub(t[2].slice(0,3),t[0].slice(0,3)));
  let side=0;for(let k=0;k<8;k++){const a=k*Math.PI/8;side+=Math.abs(c[0]*Math.cos(a)+c[1]*Math.sin(a))}
  side*=.5/8;
  if(!image){const m=[6,7,8].map(k=>Math.round(255*(t[0][k]+t[1][k]+t[2][k])/3));bins[bin(...m)]+=side;continue}
  const n=15,share=side/n;
  for(let i=0;i<5;i++)for(let j=0;j<5-i;j++){
   const w=[(i+1/3)/5,(j+1/3)/5];w.push(1-w[0]-w[1]);
   const u=w.reduce((s,q,k)=>s+q*t[k][10],0),v=w.reduce((s,q,k)=>s+q*t[k][11],0);
   const x=Math.min(image.width-1,Math.floor((u-Math.floor(u))*image.width));
   const y=Math.min(image.height-1,Math.max(0,image.height-1-Math.floor((v-Math.floor(v))*image.height)));
   const at=(y*image.width+x)*4;
   if(image.data[at+3]>=cut*255)bins[bin(image.data[at],image.data[at+1],image.data[at+2])]+=share;
  }
 }
 return bins;
}
function levelMatch(levels,image,cut){
 const dot=(a,b)=>a.reduce((s,x,i)=>s+x*b[i],0),near=sideColours(levels[0],image,cut);
 return [1,2].map(l=>{const b=sideColours(levels[l],image,cut),nb=dot(near,b),bb=dot(b,b);return {fit:bb>0&&nb>0?nb/bb:Infinity}});
}
function fillMatch([mid,far]){
 const fill=m=>Math.round(100*Math.min(fillAuto,Math.max(1,Math.sqrt(m.fit))))/100;
 return {mid:fill(mid),far:fill(far)};
}
function growLevels(o,fill){
 if(!fill)return o;
 for(const {lods} of o.variants)lods.forEach(({vertices:v,stride},l)=>{
  const s=l===1?fill.mid:l===2?fill.far:1;if(s===1)return;
  for(let i=0;i<v.length;i+=3*stride)for(let k=0;k<3;k++){
   const c=(v[i+k]+v[i+stride+k]+v[i+2*stride+k])/3;
   for(let j=0;j<3;j++){const at=i+j*stride+k,x=c+(v[at]-c)*s;v[at]=round(k===2?Math.max(Math.min(0,v[at]),x):x)}
  }
 });
 return o;
}
function importedPlant(d, repairMotion=true){
 const p=d.params;checkMesh(p);
 const colors=p.materials.map(m=>rgb(m.color)),textured=!!p.texture;
 const baked=[];
 const lods=p.levels.map((level,l)=>{const vertices=[];for(const face of level)for(const v of face){
  const m=p.materials[v[9]],h=Math.min(1,Math.max(0,v[2]/100)),tint=colors[v[9]];
  const colour=textured?tint:v.slice(6,9).map((x,i)=>x*tint[i]);
  const values=[...v.slice(0,3).map(x=>x*p.height/100),...unit(v.slice(3,6)),...colour,m.translucency,h*m.branch,h*h*m.flutter,(v[9]*.618034)%1,m.foliage].map(round);
  vertices.push(...values,...(textured?[roundUV(v[10]),roundUV(1-v[11]),0]:[.5,.5,0]));
  if(textured&&!l)baked.push(...values.slice(0,6),...v.slice(6,9).map((x,i)=>round(x*tint[i])),...values.slice(9),0,0,0);
 }return {stride:vertexSize,vertices}});
 if(repairMotion) stitchPlantMotion([{lods}]);
 const v=lods[0].vertices,{height,radius}=bounds(v);
 const out={format:'NMN_Plant',version:textured?3:2,id:d.id,name:d.name,author:d.author,license:d.license,generator:{...(repairMotion?{motionRevision:1}:{}),name:'NMN Plant Generator',version:textured?'0.7.0':'0.5.1',seed:d.seed,params:p},height,radius,instance:d.instance,motion:d.motion,far:farSample(textured?baked:v,radius),variants:[{lods}]};
 if(textured)out.texture={diffuse:p.texture.path,alpha:p.texture.alpha};
 return growLevels(bakeStemSway(out),p.fill);
}
let meshMaterial=0;
function meshPanel(root,group,input,range,p){
 group('Imported mesh');range(p,'height',['Plant height',.001,200,.001]);const note=document.createElement('p');note.className='note';note.textContent=p.sourceCount+' source triangles. Inspect the reduced silhouette at each LOD in Viewport.';root.append(note);
 if(p.texture){
  group('Texture in game');input(p.texture,'path','Game texture path','text');range(p.texture,'alpha',['Alpha cut-out',0,1,.01]);
  const t=document.createElement('p');t.className='note';
  t.textContent=(p.texture.complex?'Complex grass atlas: the lower half is its normal map, and the game reads it as Community Shaders does. ':'Plain texture. ')+'The path starts at textures\\, as in the NIF (for example textures\\plants\\nettle01.dds). The preview uses a small copy; the game loads the original, so the texture must be installed.';
  root.append(t);
 }
 fillPanel(root,group,range,p);
 const choice={value:Math.min(meshMaterial,p.materials.length-1)},picker=input(choice,'value','Material','select',p.materials.map((m,i)=>[i,m.name]),true);
 picker.onchange=()=>{meshMaterial=Number(picker.value);panel()};const m=p.materials[choice.value];
 input(m,'color','Colour multiplier','color');
 for(const [key,title] of [['foliage','Seasonal browning'],['translucency','Translucency'],['branch','Branch sway'],['flutter','Flutter']])range(m,key,[title,0,1,.01]);
}
function fillPanel(root,group,range,p){
 group('Distance fill');
 const f=p.fill?p.fill:{mid:1,far:1};
 const about=document.createElement('p');about.className='note';
 about.textContent='Grows each triangle of the middle level (past 2,500 units) and the far level (past 6,500 units) about its own centre, so the thin parts that the reduction and the distance remove still show and a field keeps its colour. Check LOD 1, LOD 2 or Auto in Viewport.';
 root.append(about);
 const sliders={};
 for(const [key,title] of [['mid','Middle level fill'],['far','Far level fill']]){
  const el=range(f,key,[title,1,fillMost,.01]);sliders[key]=el;
  el.oninput=()=>{f[key]=Number(el.value);el.nextSibling.textContent=el.value;p.fill=f;refresh();readout()};
 }
 const actions=document.createElement('div');actions.className='actions';actions.style.margin='8px 0';
 const match=document.createElement('button');match.type='button';match.textContent='Match near';match.disabled=true;
 match.title='Set each fill to give its level the near level\'s colours as closely as it can, at most '+fillAuto+'×.';
 actions.append(match);
 const note=document.createElement('p');note.className='note';note.textContent='Measuring…';
 root.append(actions,note);
 let shares=null;
 const pct=x=>Math.round(100*x)+'%';
 function readout(){
  if(!shares)return;
  const held=(m,s)=>pct(s*s/m.fit);
  note.textContent='Seen from the side, the middle level holds '+held(shares[0],1)+' of the near level\'s colour unfilled and '+held(shares[0],f.mid)+' at this fill; the far level '+held(shares[1],1)+' and '+held(shares[1],f.far)+'. 100% matches the near level.';
 }
 match.onclick=()=>{
  if(!shares)return;
  Object.assign(f,fillMatch(shares));p.fill=f;
  for(const key in sliders){sliders[key].value=f[key];sliders[key].nextSibling.textContent=sliders[key].value}
  refresh();readout();
 };
 const ready=image=>{shares=levelMatch(p.levels,image,p.texture?.alpha??.5);match.disabled=false;readout()};
 if(!p.texture){ready(null);return}
 const image=new Image();
 image.onload=()=>{
  const width=image.width,height=p.texture.complex?Math.max(1,image.height>>1):image.height;
  const c=document.createElement('canvas');c.width=width;c.height=height;
  const g=c.getContext('2d');g.drawImage(image,0,0);
  ready({width,height,data:g.getImageData(0,0,width,height).data});
 };
 image.onerror=()=>{note.textContent='The texture preview could not be read, so the levels were not measured.'};
 image.src=p.texture.preview;
}
