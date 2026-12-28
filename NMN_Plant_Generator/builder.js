"use strict";
const partKinds={stem:'Stem / branch',leaf:'Leaf group',flower:'Flower group',grass:'Grass clump',head:'Seed head',spathe:'Rolled spathe',spadix:'Rounded spike'};
const arrangements={tip:'At the tip',spiral:'Spiral',alternate:'Alternate',opposite:'Opposite pairs',ring:'Ring',basal:'Basal tuft'};
const radians=x=>x*Math.PI/180;
const blend=(a,b,t)=>a.map((x,i)=>x+(b[i]-x)*t);
const origin=[0,0,0],upAxis=[0,0,1];
function blank(){
 const doc=design('daisy');
 return {...doc,id:'new_plant',name:'New plant',params:{type:'assembly',variants:1,nextId:1,parts:[]}};
}
function newPart(doc,kind,parent=0,options={}){
 const p=doc.params,id=p.nextId++;
 const defaults={
  stem:{length:40,width:.55,count:1,tilt:0,curve:5,color:'#63814c'},
  leaf:{length:13,width:3,count:4,tilt:65,curve:3,color:'#426544',tipColor:'#9cad64'},
  flower:{length:7,width:2.5,count:1,tilt:12,curve:2,color:'#dfada3',tipColor:'#ffe9da',arrangement:'tip'},
  grass:{length:32,width:1.25,count:12,tilt:60,curve:7,color:'#4d6937',tipColor:'#a5b757',arrangement:'basal'},
  spathe:{length:17,width:6,lip:.7,overlap:.25,flare:.8,arrangement:'tip',tilt:0,color:'#923144',tipColor:'#df6981'},
  spadix:{length:12,width:1,arrangement:'tip',curve:0,tilt:0,color:'#c59238',tipColor:'#f4da77'},
  head:{length:6,width:1.3,count:1,tilt:10,color:'#936b41',tipColor:'#d6bb75',arrangement:'tip'}
 };
 const node={id,parent,kind,label:partKinds[kind],salt:0,arrangement:parent?'spiral':'basal',start:.22,end:.92,
  azimuth:0,count:1,length:12,width:2,tilt:25,curve:1,cup:.25,droop:0,twist:0,profile:[[.22,.55],[.5,1],[.8,.55]],
  petals:6,joined:0,stalk:2,tuftRadius:3,centerTilt:4,taper:1,keepMid:0,keepFar:0,retention:'normal',color:'#527249',tipColor:'#8da46a',...defaults[kind],...options};
 p.parts.push(node);return node;
}
function sampleRecipe(type){
 if(Object.hasOwn(newSpecimens,type))return collectionRecipe(type);
 if(type==='rose'){
  const doc=sampleRecipe('lily');doc.name='Garden rose';doc.id='garden_rose';
  Object.assign(doc.params.parts.find(n=>n.kind==='flower'),{label:'Layered rose',layered:true,layers:3,wrap:.68,openness:.62,petals:5,length:8,width:3.6,curve:1,cup:.65,stalk:.7,color:'#7f2038',tipColor:'#ed798c'});
  return doc;
 }
 const d=blank(),addP=(k,parent,opts)=>newPart(d,k,parent?.id||0,opts);
 const names={daisy:'Meadow daisy',bluebell:'Woodland bluebell',fern:'Lady fern',clover:'White clover',reed:'Marsh reed',lily:'Copper lily',foxglove:'Purple foxglove',grass:'Flowering fescue'};
 d.name=names[type];d.id=d.name.toLowerCase().replaceAll(' ','_');
 if(type==='fern'){
  const s=addP('stem',null,{label:'Arching fronds',keepMid:3,keepFar:2,retention:'high',count:3,tilt:44,length:34,curve:6,width:.35,arrangement:'ring'});
  addP('leaf',s,{label:'Paired pinnae',keepMid:4,keepFar:4,count:6,arrangement:'opposite',length:8,width:1.5,tilt:65,curve:1});return d;
 }
 if(type==='clover'){
  Object.assign(d.motion,{windScale:0,pressSquash:.85});
  const s=addP('stem',null,{label:'Clover stalks',keepMid:3,keepFar:3,count:3,arrangement:'ring',tilt:42,length:17,width:.27});
  addP('leaf',s,{label:'Three leaflets',keepMid:3,keepFar:3,count:3,arrangement:'tip',length:5,width:2.9,tilt:72,profile:[[.2,.35],[.64,1],[.88,.85]]});return d;
 }
 if(type==='grass'||type==='reed'){
  addP('grass',null,{label:'Basal blades',keepFar:5,length:type==='reed'?55:31,count:type==='reed'?7:13,tilt:66,curve:type==='reed'?8:6});
  const s=addP('stem',null,{label:'Flowering culms',count:type==='reed'?2:3,tilt:12,arrangement:'ring',length:type==='reed'?72:44,width:.34,curve:2});
  addP('head',s,{label:'Grain spikes',length:type==='reed'?11:5,width:type==='reed'?1.6:1,retention:'high'});
  if(type==='reed')d.motion.stiffness=2;
  return d;
 }
 const bells=['bluebell','foxglove'].includes(type);
 const s=addP('stem',null,{label:'Main stem',length:bells?56:42,curve:type==='foxglove'?1:bells?5:2,width:.48});
 addP('leaf',s,{label:'Stem leaves',count:4,length:bells?13:11,width:type==='lily'?1.8:2.4,...(['lily','bluebell'].includes(type)?{surface:5}:{})});
 addP('flower',s,{label:bells?'Hanging bells':'Terminal bloom',count:bells?3:1,arrangement:bells?'alternate':'tip',start:.48,end:.98,
  tilt:type==='foxglove'?108:bells?145:8,petals:type==='daisy'?12:bells?5:6,length:bells?7:9,width:type==='daisy'?1.8:type==='bluebell'?2.1:3.2,joined:bells?.72:0,stalk:bells?4:1,
  color:type==='lily'?'#ba6036':type==='foxglove'?'#984b81':bells?'#6c69ab':'#e6c65c',tipColor:type==='lily'?'#ffbd74':type==='foxglove'?'#e995bb':bells?'#c0b3ed':'#fff4d6',retention:'high'});
 if(type==='daisy')addP('head',s,{label:'Golden centre',stalk:0,length:1.5,width:2.4,tilt:0,curve:0,color:'#bd8236',tipColor:'#ffdb67'});
 return d;
}
function drawLayeredBloom(n, lod, length, center, axis, basis, phase, vertex, triangle) {
 const layers = n.layers, opening = n.openness, wrap = n.wrap;
 const indices = Array.from({length:layers}, (_,i)=>i);
 const active = lod === 0 ? indices : [...new Set([0, layers-1])];
 for (const layer of active) {
  const inward = layers===1 ? 0 : layer/(layers-1);
  const full = Math.max(3, Math.round(n.petals*(1-.42*inward)));
  const count = Math.min(full, lod===0 ? 16 : lod===1 ? 5 : (layer===0 ? 4 : 3));
  for (let j=0;j<count;j++) {
   const angle = phase*TAU + layer*2.39996 + j*TAU/count;
   const openness = (.15+.85*opening)*(1-.70*inward);
   const radius = length*(.90-.53*inward);
   const height = length*(.78-.34*openness+.12*inward);
   const profile = [[0,.15],...n.profile,[1,.68]];
   const widthAt = t=>{
    const k=profile.findIndex(([x])=>x>=t), a=profile[Math.max(0,k-1)], b=profile[k];
    return a[1]+(b[1]-a[1])*(t-a[0])/Math.max(.00001,b[0]-a[0]);
   };
   function point(t, side) {
    const theta=angle+wrap*(.55+1.40*inward)*t
      + side*widthAt(t)*Math.min(1.25,n.width/Math.max(radius,.2)*1.75);
    const r=length*(.13-.09*inward)+radius*(.28+.72*openness)*t
      +radius*.19*Math.sin(Math.PI*t);
    const z=length*.16*inward+height*t
      -length*(.32*openness+.18*n.droop)*t*t*t
      +length*.10*n.cup*Math.abs(side)*Math.sin(Math.PI*t)
      +n.curve*.12*t*t + Math.sin(radians(n.twist))*side*n.width*.32*t;
    return vertex(add(center,add(mul(along(basis,theta),r),mul(axis,z))),t,Math.abs(side),undefined,null,.5+.5*side);
   }
   const base=point(0,0), left=point(.72,-1), right=point(.72,1), tip=point(1,0);
   if (lod===2) {triangle(base,left,right);continue}
   if (lod===1) {triangle(base,left,right);triangle(left,tip,right);continue}
   const loL=point(.30,-1),loR=point(.30,1),mid=point(.64,0);
   const rimL=point(.93,-.72),rimR=point(.93,.72);
   triangle(base,loL,loR);triangle(loL,mid,loR);triangle(loL,left,mid);
   triangle(loR,mid,right);triangle(left,rimL,mid);triangle(mid,rimL,tip);
   triangle(mid,tip,rimR);triangle(mid,rimR,right);
  }
 }
}
function drawPlume(n,lod,path,tangent,phase,vertex,triangle){
 const full=n.sprays,visible=[full,Math.min(full,8),Math.min(full,4)][lod];
 const fullness=[1,1.45,2][lod],angle=phase*TAU;
 function feather(base,tip,side,width,t0,t1,flutter){
  const mid=blend(base,tip,.45),t=t0+.45*(t1-t0);
  const a=vertex(base,t0,0,t0),b=vertex(tip,t1,flutter,t1);
  const left=vertex(sub(mid,mul(side,width)),t,flutter*.5,t,null,0);
  const right=vertex(add(mid,mul(side,width)),t,flutter*.5,t,null,1);
  triangle(a,left,right);triangle(left,b,right);
 }
 const steps=[5,3,2][lod];
 for(let k=0;k<steps;k++){
  const t=k/steps,end=(k+1)/steps;
  feather(path(t),path(end),along(axes(tangent(t)),angle+k*.7),n.width*.13*(1-.65*t),t,end,0);
 }
 for(let k=0;k<visible;k++){
  const i=Math.round(k*(full-1)/(visible-1)),u=i/(full-1),t=.04+.83*u;
  const basis=axes(tangent(t)),a=angle+i*2.399963;
  const radial=along(basis,a),side=along(basis,a+Math.PI/2);
  const envelope=(.48+.65*Math.sin(Math.PI*(.12+.85*u)))*(1-.55*u);
  const end=Math.min(1,t+.27*(1-.45*u)),base=path(t);
  const extension=n.width*n.spread*envelope;
  const tip=add(path(end),mul(radial,extension));
  const width=n.width*.22*envelope*fullness;
  feather(base,tip,side,width,t,end,.24);
  const count=[n.spikelets,Math.min(n.spikelets,2),0][lod];
  for(let f=0;f<count;f++){
   const h=(f+1)/(count+1),sign=f%2?-1:1;
   const root=blend(base,tip,h),v=t+(end-t)*h;
   const tuft=add(blend(root,tip,.65),add(mul(side,sign*n.width*(.27+.16*(1-h))*envelope),mul(basis[2],n.length*.055)));
   feather(root,tuft,radial,width*.69,v,Math.min(1,v+.13),.42);
  }
 }
}
function seedOf(seed,...keys){let x=seed|0;for(const k of keys){x=Math.imul(x^k,0x45d9f3b);x^=x>>>16}return x>>>0}
function axes(z){
 const x=unit(cross(Math.abs(z[2])>.94?[0,1,0]:upAxis,z));return [x,cross(z,x),z];
}
function along(basis,angle){return add(mul(basis[0],Math.cos(angle)),mul(basis[1],Math.sin(angle)))}
function checkRecipe(p){
 if(p?.rootScale!==undefined&&(!Number.isInteger(p.rootScale)||p.rootScale<10||p.rootScale>400))throw Error('Whole plant scale must be 10–400%.');
 if(p?.type!=='assembly'||!Array.isArray(p.parts)||p.parts.length>48||!Number.isInteger(p.variants)||p.variants<1||p.variants>4)throw Error('Use up to 48 groups and one to four variants.');
 const parents=new Map(),ids=new Set([0]);let expanded=0,estimatedTriangles=0;
 for(const n of p.parts){
  if(!n||!Object.hasOwn(partKinds,n.kind)||!Number.isSafeInteger(n.id)||n.id<=0||n.id>=2**31||ids.has(n.id)||!ids.has(n.parent))throw Error('Each part needs a unique ID and an earlier parent.');
  if(!Object.hasOwn(arrangements,n.arrangement)||!['low','normal','high'].includes(n.retention)||typeof n.label!=='string'||n.label.length>100)throw Error('Invalid part settings.');
  if(!Number.isInteger(n.salt)||n.salt<0||n.salt>4294967295||![n.color,n.tipColor].every(v=>/^#[0-9a-f]{6}$/i.test(v)))throw Error('Invalid part seed or palette.');
  for(const [k,min,max] of parameterLimits)if(!Number.isFinite(n[k])||n[k]<min||n[k]>max)throw Error('Check '+n.label+' / '+k+'.');
  if(!Number.isInteger(n.count)||![n.petals,n.keepMid,n.keepFar].every(Number.isInteger)||(['spiral','alternate','opposite'].includes(n.arrangement)&&n.start>n.end))throw Error('Check count and attachment interval for '+n.label+'.');
  if(!Array.isArray(n.profile)||n.profile.length!==3||!n.profile.every((v,i)=>Array.isArray(v)&&v.length===2&&v.every(Number.isFinite)&&v[0]>0&&v[0]<1&&v[1]>=.05&&v[1]<=1.5&&(!i||v[0]>n.profile[i-1][0])))throw Error('Invalid outline handles.');
  if(n.comb!==undefined&&(!Number.isFinite(n.comb)||n.comb<0||n.comb>100))throw Error('Comb must be from 0 to 100%.');
  if(n.layered!==undefined && typeof n.layered!=='boolean')throw Error('Invalid layered bloom switch.');
  if(n.layered && (n.kind!=='flower'||!Number.isInteger(n.layers)||n.layers<1||n.layers>5||![n.wrap,n.openness].every(x=>Number.isFinite(x)&&x>=0&&x<=1)))throw Error('Check layered bloom controls.');
  if(n.plume!==undefined&&(typeof n.plume!=='boolean'||n.kind!=='head'))throw Error('Invalid plume setting.');
  if(n.plume&&(!Number.isInteger(n.sprays)||n.sprays<4||n.sprays>32||!Number.isInteger(n.spikelets)||n.spikelets<0||n.spikelets>6||!Number.isFinite(n.spread)||n.spread<.2||n.spread>2))throw Error('Check the plume settings.');
  if(n.kind==='spathe'&&![n.lip,n.overlap,n.flare].every(x=>Number.isFinite(x)&&x>=0&&x<=1))throw Error('Check the rolled spathe controls.');
  if(n.surface!==undefined&&!(Number.isInteger(n.surface)&&n.surface>=-1&&n.surface<surfaceSlots))throw Error('Check the surface of '+n.label+'.');
  const copies=(parents.get(n.parent)||1)*n.count;expanded+=copies;if(expanded>512)throw Error('More than 512 organs. Reduce a parent or child count.');
  estimatedTriangles+=copies*({stem:18,spathe:96,spadix:49,head:n.plume?10+2*n.sprays*(1+n.spikelets):10,grass:8,leaf:8,flower:n.layered?n.petals*n.layers*8+1:n.petals*11+1}[n.kind]);
  if(estimatedTriangles*p.variants>10000)throw Error('This assembly exceeds the live preview capacity. Reduce repeated groups or variants.');
  parents.set(n.id,copies);ids.add(n.id);
 }
 if(!Number.isSafeInteger(p.nextId)||p.nextId<=Math.max(...ids)||p.nextId>=2**31)throw Error('Invalid next part ID.');
}
const parameterLimits=[['count',1,32],['keepMid',0,32],['keepFar',0,32],['length',1,150],['width',.1,25],['tilt',0,180],['curve',-30,35],['start',0,1],['end',0,1],['azimuth',0,360],['cup',-1,2],['droop',-1,1],['twist',-90,90],['petals',3,16],['joined',0,.95],['stalk',0,30],['tuftRadius',0,25],['centerTilt',0,90],['taper',.25,3]];
function compileAssembly(p,seed,lod){
 const rootFactor=(p.rootScale??100)/100;
 const vertices=[],ranges=[],parents=new Map([[0,[{path:t=>origin,tangent:t=>upAxis,key:0}]]]);
 let phase=0,fol=1,trans=.55,baseColor,tipColor,tile=0;
 function v(pos,t=0,edge=0,branch=t,normal=null,u=.5){return {pos,c:blend(baseColor,tipColor,t),edge,branch,normal,u,t}}
 function triangle(a,b,c){
  const normal=cross(sub(b.pos,a.pos),sub(c.pos,a.pos));if(Math.hypot(...normal)<.00021)return;
  for(const q of [a,b,c])vertices.push(...[...mul(q.pos,rootFactor),...(q.normal||unit(normal)),...q.c,trans,q.branch,q.edge,phase,fol,Math.min(1,Math.max(0,q.u)),Math.min(1,Math.max(0,q.t))].map(round),tile);
 }
 function tube(path,tangent,width,segments,sides,isBranch){
  const ring=(t,i)=>{const n=along(axes(tangent(t)),i*TAU/sides);return v(add(path(t),mul(n,width*(1-.65*t))),t,0,isBranch?t:0,n,i/sides)};
  for(let j=0;j<segments;j++)for(let i=0;i<sides;i++){const a=ring(j/segments,i),b=ring(j/segments,i+1),c=ring((j+1)/segments,i),d=ring((j+1)/segments,i+1);triangle(a,b,c);triangle(b,d,c)}
 }
 function ribbon(path,side,lift,n,w,baseEdges=null){
  const widest=n.profile.reduce((a,b)=>a[1]>=b[1]?a:b);
  if(lod===2){triangle(v(path(0)),v(add(path(widest[0]),mul(side,w*widest[1])),widest[0],1,undefined,null,1),v(path(1),1));return}
  const points=lod===0?n.profile:[widest];let prev=baseEdges?.map((pos,i)=>v(pos,0,0,0,null,i?0:1))||null;
  for(const [t,factor] of points){
   const angle=radians(n.twist)*t,edgeDir=add(mul(side,Math.cos(angle)),mul(lift,Math.sin(angle)));
   const center=add(path(t),mul(lift,w*n.cup*factor)),left=v(add(center,mul(edgeDir,w*factor)),t,1,undefined,null,1),right=v(sub(center,mul(edgeDir,w*factor)),t,1,undefined,null,0);
   if(lod===0&&prev&&t===widest[0]){
    const mid=v(path(t),t,0);triangle(prev[0],prev[1],mid);triangle(prev[0],mid,left);triangle(prev[1],right,mid);
    prev=[left,right,mid];continue;
   }
   if(prev){if(prev[2]){triangle(prev[0],prev[2],left);triangle(prev[2],prev[1],left)}else triangle(prev[0],prev[1],left);triangle(prev[1],right,left)}else triangle(v(path(0)),right,left);
   prev=[left,right];
  }
  if(prev[2]){triangle(prev[0],prev[2],v(path(1),1));triangle(prev[2],prev[1],v(path(1),1))}else triangle(prev[0],prev[1],v(path(1),1));
 }
 for(const n of p.parts){
  const first=vertices.length/vertexSize,instances=[],bases=parents.get(n.parent),rank={low:.5,normal:1,high:1.5}[n.retention];
  const override=lod===1?n.keepMid:n.keepFar;
  const desired=lod===0?n.count:Math.min(n.count,override||Math.max(1,Math.round(n.count*(lod===1?.40:.18)*rank)));
  for(const base of bases)for(let slot=0;slot<desired;slot++){
   const i=desired===1?0:Math.round(slot*(n.count-1)/(desired-1)),fraction=n.count===1?0:i/(n.count-1);
   const key=seedOf(base.key,n.id,i),rand=rng(seedOf(seed,key,n.salt));
   const paired=n.arrangement==='opposite',place=paired?Math.floor(i/2)/Math.max(1,Math.ceil(n.count/2)-1):fraction;
   const t=n.arrangement==='tip'?1:n.arrangement==='basal'?0:n.arrangement==='ring'?n.start:n.start+(n.end-n.start)*place;
   const basis=axes(base.tangent(t)),a=radians(n.azimuth)+(n.arrangement==='opposite'?Math.floor(i/2)*2.4+(i%2)*Math.PI:n.arrangement==='alternate'?i*Math.PI:['tip','ring'].includes(n.arrangement)?TAU*i/n.count:i*2.39996)+(rand()-.5)*.23;
   const grass=n.kind==='grass',comb=grass?(n.comb||0)*.01:0;
   const bearing=radians(n.azimuth),offset=a-bearing;
   const aim=comb?bearing+Math.atan2(Math.sin(offset),Math.cos(offset))*(1-comb):a;
   const outward=along(basis,aim),side=along(basis,aim+Math.PI/2);
   const tilt=radians(grass?n.centerTilt+(n.tilt-n.centerTilt)*fraction:n.tilt);
   const length=n.length*(.94+.12*rand())*(grass?1-.24*fraction:1),dir=add(mul(basis[2],Math.cos(tilt)),mul(outward,Math.sin(tilt)));
   const start=add(base.path(t),mul(comb?along(basis,a):outward,grass?n.tuftRadius*fraction:0)),curve=n.curve;
   const path=s=>add(start,add(mul(dir,length*s),add(mul(outward,curve*s*s),mul(upAxis,-n.droop*length*s*s))));
   const tangent=s=>unit(add(mul(dir,length),add(mul(outward,2*curve*s),mul(upAxis,-2*n.droop*length*s))));
   phase=Math.min(.999,round(rand()));fol=['flower','head','spathe','spadix'].includes(n.kind)?0:1;trans=fol?.55:.78;baseColor=rgb(n.color);tipColor=rgb(n.tipColor);
   tile=Number.isInteger(n.surface)&&n.surface>=0?n.surface:surfaceForKind[n.kind];
   if(n.kind==='stem'){
    trans=.1;
    if(lod===2){triangle(v(start),v(add(path(.52),mul(side,n.width)),.52,0,n.parent ? .52 : 0,null,1),v(path(1),1,0,n.parent?1:0))}
    else tube(path,tangent,n.width,lod===0?3:1,3,!!n.parent);
   }else if(grass||n.kind==='leaf'){
    if(grass){const blade={...n,profile:n.profile.map(([t,w])=>[t,w*(1-t*.9)**n.taper])};ribbon(path,side,unit(cross(side,dir)),blade,n.width)}
    else ribbon(path,side,unit(cross(side,dir)),n,n.width);
   }else if(n.kind==='spathe'){
    rolledSpathe(n,lod,length,path,dir,side,v,triangle);
   }else if(n.kind==='spadix'){
    trans=.23;roundedSpike(n,lod,path,tangent,v,triangle);
   }else if(n.kind==='head'&&n.plume){
    drawPlume(n,lod,path,tangent,phase,v,triangle);
   }else if(n.kind==='head'){
    const middle=path(.45),sides=[5,3,2][lod];
    const around=lod===2?3:sides;
    for(let j=0;j<sides;j++){const r=k=>v(add(middle,mul(along(axes(dir),k*TAU/around),n.width)),.45,1,undefined,null,k/around),apex=(j+.5)/around;triangle(v(start,0,0,0,null,apex),r(j+1),r(j));triangle(r(j),r(j+1),v(path(1),1,0,1,null,apex))}
   }else{
    const basePos=add(start,mul(outward,n.stalk)),flowerBasis=axes(dir);
    if(n.stalk>.01){const save=baseColor,saveTile=tile;baseColor=rgb('#668050');fol=1;trans=.1;tile=surfaceForKind.stem;triangle(v(start),v(add(basePos,mul(side,.28)),1,undefined,undefined,null,1),v(sub(basePos,mul(side,.28)),1,undefined,undefined,null,0));baseColor=save;tile=saveTile;fol=0;trans=.78}
    if(n.layered){
      drawLayeredBloom(n,lod,length,basePos,dir,flowerBasis,phase,v,triangle);
      instances.push({key,path:s=>blend(start,add(basePos,mul(dir,length*.58)),s),tangent:()=>dir});continue;
     }
     const headPhase=phase;const petals=Math.min(n.petals,[16,7,3][lod]),joined=n.joined;
    const r0=n.width*.18,r1=n.width*(.5+joined*.7);
    const ring=(angle,r,h)=>add(basePos,add(mul(along(flowerBasis,angle),r),mul(dir,h)));
    for(let j=0;j<petals;j++){
     phase=joined?headPhase:Math.min(.999,round((headPhase+j*.618034)%1));
     const angle=j*TAU/petals,radial=along(flowerBasis,angle),lateral=along(flowerBasis,angle+Math.PI/2);
     const mid=joined?mul(add(ring(angle-Math.PI/petals,r1,length*joined),ring(angle+Math.PI/petals,r1,length*joined)),.5):basePos;
     if(joined){
      const left=ring(angle-Math.PI/petals,r1,length*joined),right=ring(angle+Math.PI/petals,r1,length*joined);
      if(lod===2){triangle(v(basePos),v(left,.6,1,undefined,null,0),v(right,.6,1,undefined,null,1))}
      else{const a=ring(angle-Math.PI/petals,r0,0),b=ring(angle+Math.PI/petals,r0,0);triangle(v(a,0,0,0,null,0),v(b,0,0,0,null,1),v(left,.65,0,undefined,null,0));triangle(v(b,0,0,0,null,1),v(right,.65,0,undefined,null,1),v(left,.65,0,undefined,null,0))}
     }
     const petalPath=s=>add(mid,add(mul(radial,length*(1-joined*.66)*s),mul(dir,(joined?length*(1-joined):n.curve)*s+(n.cup*n.width-n.droop*length)*s*s)));
     ribbon(petalPath,lateral,dir,n,n.width,joined?[ring(angle+Math.PI/petals,r1,length*joined),ring(angle-Math.PI/petals,r1,length*joined)]:null);
    }
    instances.push({key,path:s=>blend(start,add(basePos,mul(dir,length*joined)),s),tangent:()=>dir});continue;
   }
   instances.push({key,path,tangent});
  }
  parents.set(n.id,instances);ranges.push({id:n.id,first,count:vertices.length/vertexSize-first});
 }
 return {vertices,ranges};
}
function assemblyPlant(d, repairMotion=true){
 checkRecipe(d.params);
 const maps=[],variants=Array.from({length:d.params.variants},(_,vi)=>{
  maps[vi]=[];return {lods:[0,1,2].map(l=>{const mesh=compileAssembly(d.params,d.seed+9781*vi,l);maps[vi][l]=mesh.ranges;return {stride:vertexSize,vertices:mesh.vertices}})};
 });
 if(repairMotion) stitchPlantMotion(variants);
 const v=variants[0].lods[0].vertices,b=v.length?bounds(v):{height:0,radius:0};
 const o={format:'NMN_Plant',version:2,id:d.id,name:d.name,author:d.author,license:d.license,generator:{...(repairMotion?{motionRevision:1}:{}),name:'NMN Plant Generator',version:'0.6.0',seed:d.seed,params:structuredClone(d.params)},height:b.height,radius:b.radius,instance:{...d.instance},motion:{...d.motion},far:b.radius?farSample(v,b.radius):{color:'#000000',coverage:0},variants};
 Object.defineProperty(o,'partRanges',{value:maps});return bakeStemSway(o);
}
