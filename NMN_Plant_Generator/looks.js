"use strict";
const lookKeys=[
 ['NMN_HeightMinUnits','Shortest blade',8,128,1,24,'Blades'],['NMN_HeightMaxUnits','Tallest blade',8,128,1,56,'Blades'],
 ['NMN_WidthMinUnits','Narrowest blade',.1,4,.05,1,'Blades'],['NMN_WidthMaxUnits','Widest blade',.1,4,.05,2,'Blades'],
 ['NMN_ClumpCoherence','Shared heading in a clump',0,.45,.01,.3,'Clumps'],['NMN_ClumpSizeVariation','Clump size variation',0,.25,.01,.25,'Clumps'],
 ['NMN_RootSpreadUnits','Clump spread',0,32,.5,18,'Clumps'],
 ['NMN_TuftHeight','Tuft height',0,.6,.01,0,'Clumps'],['NMN_TuftUnits','Tuft width (units)',32,2000,4,200,'Clumps'],
 ['NMN_Curvature','Arch at rest (above 1 droops)',0,2,.01,.85,'Shape'],['NMN_CurvatureVariation','Arch variation',0,1,.01,.5,'Shape'],
 ['NMN_BendAtTip','Bend near the tip',0,1,.01,.65,'Shape'],['NMN_Taper','Taper (low = strap)',.1,1,.01,.5,'Shape'],
 ['NMN_TipWidth','Blunt tip',0,1,.01,0,'Shape'],['NMN_Twist','Twist (°)',0,180,1,0,'Shape'],
 ['NMN_SeedHeads','Blades with a seed head',0,1,.01,0,'Seed heads'],['NMN_HeadLength','Head length',.05,.5,.01,.22,'Seed heads'],
 ['NMN_HeadWidth','Head width',1,6,.05,2.5,'Seed heads'],['NMN_StemWidth','Stem width',.1,1,.01,.4,'Seed heads'],
 ['NMN_DryGrassMix','Dry share',0,1,.01,.55,'Colour'],['NMN_ColorPatches','Field patches',0,2,.01,1,'Colour'],
 ['NMN_ColorVariation','Blade-to-blade variation',0,2,.01,1,'Colour'],['NMN_RootShade','Darker roots',0,1,.01,.5,'Colour'],
 ['NMN_Sheen','Sheen',0,1,.01,.15,'Light'],['NMN_Translucency','Translucency',0,1,.01,.3,'Light'],
 ['NMN_Stiffness','Stiffness in the wind',.25,4,.05,1,'Wind']];
const tuftKeys=['NMN_TuftHeight','NMN_TuftUnits'];
const lookColours=[['NMN_RootColor','Root, green','#384c22'],['NMN_TipColor','Tip, green','#758d41'],['NMN_DryRootColor','Root, dry','#6f5d32'],
 ['NMN_DryTipColor','Tip, dry','#ac9865'],['NMN_HeadColor','Seed head','#968c50'],['NMN_DryHeadColor','Seed head, dry','#bea064']];
function blankLook(name='My look'){const v={name,splitHeads:false,splitAngle:29,ownTufts:false,author:"",license:closedLicense};for(const [k,,,,,def] of lookKeys)v[k]=def;for(const [k,,def] of lookColours)v[k]=def;return v}
function presetLook(name){const v={...blankLook(name),license:'CC-BY-SA-4.0',...structuredClone(lookPresets[name])};delete v.blurb;v.name=name;return v}
function validLookName(name){return typeof name==='string'&&name.length>=1&&name.length<=64&&/^[A-Za-z0-9 _-]+$/.test(name)&&name.trim()===name}
function validateLook(v){
 const errors=[];
 if(typeof v.splitHeads!=='boolean'||!Number.isFinite(v.splitAngle)||v.splitAngle<5||v.splitAngle>65)errors.push('Choose a split angle between 5 and 65 degrees.');
 if(v.splitHeads&&v.NMN_SeedHeads===0)errors.push('Raise Blades with a seed head above zero to use the split.');
 if(!validLookName(v.name))errors.push('Use 1–64 letters, digits, spaces, - or _ for the look name, with no space at either end.');
 for(const [k,label,min,max] of lookKeys)if(!Number.isFinite(v[k])||v[k]<min||v[k]>max)errors.push(label+' must be from '+min+' to '+max+'.');
 if(v.NMN_HeightMaxUnits<v.NMN_HeightMinUnits)errors.push('The tallest blade is shorter than the shortest.');
 if(v.NMN_WidthMaxUnits<v.NMN_WidthMinUnits)errors.push('The widest blade is narrower than the narrowest.');
 for(const [k,label] of lookColours)if(!/^#[0-9a-f]{6}$/i.test(v[k]))errors.push(label+' is not a colour.');
 return errors;
}
function hash32(n){n>>>=0;n=(n^(n>>>16))>>>0;n=Math.imul(n,0x7feb352d)>>>0;n=(n^(n>>>15))>>>0;n=Math.imul(n,0x846ca68b)>>>0;return (n^(n>>>16))>>>0}
const draw=n=>(hash32(n)>>>8)/16777216;
const frac=x=>x-Math.floor(x),clamp01=x=>Math.min(1,Math.max(0,x));
function tuftNoise(x,y,seed){
 const lattice=(i,j)=>draw(Math.imul(i,0x8da6b343)^Math.imul(j,0xd8163841)^seed)*2-1,mix=(a,b,t)=>a+(b-a)*t;
 const ix=Math.floor(x),iy=Math.floor(y),fx=x-ix,fy=y-iy,sx=fx*fx*(3-2*fx),sy=fy*fy*(3-2*fy);
 return mix(mix(lattice(ix,iy),lattice(ix+1,iy),sx),mix(lattice(ix,iy+1),lattice(ix+1,iy+1),sx),sy);
}
function tuftFactor(x,y,tuft){
 if(!(tuft?.height>0))return 1;
 let px=x/Math.max(tuft.units,1),py=y/Math.max(tuft.units,1);
 const wx=.7*tuftNoise(px*.9,py*.9,0x6A09E667)+.3*tuftNoise(px*2.3+7.1,py*2.3+3.7,0xBB67AE85);
 const wy=.7*tuftNoise(px*.9+5.3,py*.9+1.9,0x3C6EF372)+.3*tuftNoise(px*2.3+2.9,py*2.3+8.3,0xA54FF53A);
 px+=.55*wx;py+=.55*wy;
 let best=Infinity,second=Infinity,cell=0;
 for(let j=-1;j<=1;j++)for(let i=-1;i<=1;i++){
  const gx=Math.floor(px)+i,gy=Math.floor(py)+j,h=hash32(Math.imul(gx,0x9E3779B1)^hash32(gy+0x632BE5AB));
  const dx=gx+.5+.8*(draw(h^0x1B873593)-.5)-px,dy=gy+.5+.8*(draw(h^0xCC9E2D51)-.5)-py,d=dx*dx+dy*dy;
  if(d<best){second=best;best=d;cell=h}else if(d<second)second=d;
 }
 const own=draw(cell^0x1F83D9AB)*2-1,inside=clamp01((Math.sqrt(second)-Math.sqrt(best))/.52);
 return 1+Math.min(tuft.height,.6)*(.7*own+.3*(inside*inside*(3-2*inside)*2-1));
}
function lookClump(v,clumpSeed,lod){
 const segments=[6,3,2][lod],blades=[16,8,4][lod],out=[],linear=h=>rgb(h).map(c=>c**2.2);
 const pal={root:linear(v.NMN_RootColor),tip:linear(v.NMN_TipColor),dryRoot:linear(v.NMN_DryRootColor),dryTip:linear(v.NMN_DryTipColor),head:linear(v.NMN_HeadColor),dryHead:linear(v.NMN_DryHeadColor)};
 const bendAtTip=v.NMN_BendAtTip,exponent=1/v.NMN_Taper,twist=v.NMN_Twist*Math.PI/180;
 const turn=(tip,u)=>tip*u*((1-bendAtTip)+bendAtTip*u);
 const clumpPhase=hash32(clumpSeed+7)>>>8,radius=v.NMN_RootSpreadUnits*.70710678;
 for(let b=0;b<blades;b++){
  const s=(clumpSeed+Math.imul(b,0x9e3779b9))>>>0,phase=hash32(s)>>>8;
  let delta=clumpPhase-phase;if(delta>8388608)delta-=16777216;if(delta<-8388608)delta+=16777216;
  const heading=(phase+delta*v.NMN_ClumpCoherence)*(TAU/16777216),dir=[Math.cos(heading),Math.sin(heading)];
  const height=v.NMN_HeightMinUnits+(v.NMN_HeightMaxUnits-v.NMN_HeightMinUnits)*draw(s+1);
  const width=(v.NMN_WidthMinUnits+(v.NMN_WidthMaxUnits-v.NMN_WidthMinUnits)*draw(s+2))*Math.min(16/blades,2);
  const lean=height*(.3+draw(s+3)*.55),bladePhase=draw(s+4)*TAU;
  const base=[(draw(s+5)*2-1)*radius,(draw(s+6)*2-1)*radius,0];
  const headed=v.NMN_SeedHeads>0&&frac(bladePhase*2.7182818+.31)<v.NMN_SeedHeads&&(lod<2||v.splitHeads);
  const headStart=1-v.NMN_HeadLength,fork=headed&&v.splitHeads,level=x=>fork?headStart*x:headed?1-Math.pow(1-x,1.6):x;
  const ratio=Math.max(.575+(lean/height-.575)*2*v.NMN_CurvatureVariation,0)*(.6+1.6*Math.min(2,Math.max(0,v.NMN_Curvature)));
  const tip=Math.min(ratio,2.3),across=[-dir[1],dir[0]];
  const variation=.5+.5*Math.sin(bladePhase*2.17);
  const dry=clamp01(v.NMN_DryGrassMix+(variation-.5)*.24*v.NMN_ColorVariation);
  const brightness=1+.16*(variation-.5)*v.NMN_ColorVariation;
  const twistSign=frac(bladePhase*.159)<.5?-1:1,twistAmount=.5+frac(bladePhase*1.618);
  function arc(k){let p=[0,0,0];for(let j=0;j<k;j++){const lo=level(j/segments),hi=level((j+1)/segments),a=turn(tip,(lo+hi)/2);p=add(p,mul([dir[0]*Math.sin(a),dir[1]*Math.sin(a),Math.cos(a)],hi-lo))}return p}
  const rows=[];
  for(let k=0;k<=segments;k++){
   const t=level(k/segments),a=turn(tip,t),tangent=[dir[0]*Math.sin(a),dir[1]*Math.sin(a),Math.cos(a)];
   let w=[across[0],across[1],0];w=sub(w,mul(tangent,dot(w,tangent)));w=unit(w);
   if(twist>0){const r=twist*t*twistAmount*twistSign,c=Math.cos(r),sn=Math.sin(r);w=add(mul(w,c),mul(cross(tangent,w),sn))}
   let half=(1-(1-v.NMN_TipWidth)*Math.pow(t,exponent))*(.9+.2*t)*width,round=.45;
   if(headed){const stem=width*v.NMN_StemWidth*(1-.3*t);if(t<=headStart)half=stem;else{const h=clamp01((t-headStart)/Math.max(1-headStart,.001));half=Math.max(width*v.NMN_HeadWidth*Math.pow(Math.max(0,Math.sin(Math.PI*h)),.7),stem*(1-h));round=.85}}
   const centre=add(base,mul(arc(k),height)),face=unit(cross(w,tangent));
   const rootC=blend(blend(pal.root,pal.dryRoot,dry),blend(pal.tip,pal.dryTip,dry),0),tipC=blend(pal.tip,pal.dryTip,dry);
   let c=blend(rootC,tipC,t).map(x=>x*brightness*(1-v.NMN_RootShade+v.NMN_RootShade*Math.sqrt(t)));
   let foliage=1;
   if(headed&&t>headStart){c=blend(c,blend(pal.head,pal.dryHead,dry),clamp01((t-headStart)/.04));foliage=0}
   const srgb=c.map(x=>Math.min(1,Math.max(0,x))**(1/2.2));
   const surface=headed?(t>headStart?[2,clamp01((t-headStart)/Math.max(1-headStart,.001))]:[3,clamp01(t/Math.max(headStart,.001))]):[1,t];
   const vert=side=>({pos:add(centre,mul(w,side*half)),n:unit(add(face,mul(w,side*round))),c:srgb,f:t,fol:foliage,u:.5+.5*side,v:surface[1],tile:surface[0]});
   rows.push([vert(-1),vert(1)]);
  }
  const ph=Math.min(.999,frac(bladePhase/TAU)),tri=(a,b,c)=>{
   if(Math.hypot(...cross(sub(b.pos,a.pos),sub(c.pos,a.pos)))*.5<.00012)return;
   for(const q of [a,b,c])out.push(...[...q.pos,...q.n,...q.c,v.NMN_Translucency,0,q.f,ph,q.fol,q.u,q.v].map(round),q.tile);
  };
  for(let k=0;k<segments;k++){const [l0,r0]=rows[k],[l1,r1]=rows[k+1];tri(l0,r0,l1);tri(r0,r1,l1)}
  if(fork){
   const joint=rows[segments],origin=mul(add(joint[0].pos,joint[1].pos),.5);
   const axis=unit(sub(joint[1].pos,joint[0].pos)),a=turn(tip,headStart);
   const along=[dir[0]*Math.sin(a),dir[1]*Math.sin(a),Math.cos(a)],normal=unit(cross(axis,along));
   const colour=blend(pal.head,pal.dryHead,dry).map(x=>clamp01(x*brightness)**(1/2.2));
   const steps=[5,3,2][lod],length=height*v.NMN_HeadLength;
   for(const side of lod===2?[0]:[0,-1,1]){
    const angle=side*v.splitAngle*Math.PI/180,scale=side?.76+.14*draw(s+10+side):1;
    const direction=add(mul(along,Math.cos(angle)),mul(axis,Math.sin(angle)));
    const lateral=add(mul(axis,Math.cos(angle)),mul(along,-Math.sin(angle)));
    const reach=scale*length,halfWidth=Math.min(reach*(lod===2?.35:.19),width*v.NMN_HeadWidth*(lod===2?1:side?.45:.60));
    let prev=joint.map(q=>({...q,tile:2,v:0,fol:0}));
    for(let j=1;j<=steps;j++){
     const h=j/steps,centre=add(origin,mul(direction,reach*h));
     const w=j===steps?0:halfWidth*Math.sin(Math.PI*h)**.78;
     const next=[-1,1].map(sign=>({pos:add(centre,mul(lateral,w*sign)),n:unit(add(normal,mul(lateral,.72*sign))),
      c:colour,f:headStart+v.NMN_HeadLength*h*scale,fol:0,u:j===steps?.5:(1+sign)/2,v:h,tile:2}));
     tri(prev[0],prev[1],next[0]);if(w)tri(prev[1],next[1],next[0]);prev=next;
    }
   }
  }
 }
 return {stride:vertexSize,vertices:out};
}
function lookPlant(v,clumps=v.splitHeads?1:3){
 const variants=Array.from({length:clumps},(_,i)=>i).map(i=>({lods:[0,1,2].map(l=>lookClump(v,0x5bd1e995+i*7919,l))}));
 const verts=variants[0].lods[0].vertices,b=verts.length?bounds(verts):{height:1,radius:1};
 const result={format:'NMN_Look',name:v.name,height:b.height,radius:Math.max(8,v.NMN_RootSpreadUnits),
  instance:{scaleMin:1-v.NMN_ClumpSizeVariation,scaleMax:1+v.NMN_ClumpSizeVariation,tiltMaxDegrees:3,hueJitter:.01,valueJitter:.04+.06*v.NMN_ColorPatches},
  motion:{stiffness:v.NMN_Stiffness,branchAmplitude:0,flutterAmplitude:.5,flutterFrequency:3,foldLimitDegrees:80},
  far:verts.length?farSample(verts,b.radius):{color:'#000000',coverage:0},generator:{seed:1234},variants};
 if(v.ownTufts&&!v.splitHeads)result.tuft={height:v.NMN_TuftHeight,units:v.NMN_TuftUnits};
 if(v.splitHeads){
  stitchPlantMotion(variants);
  Object.assign(result,{format:'NMN_Plant',version:2,id:'nmn_'+v.name.toLowerCase().replace(/[^a-z0-9]+/g,'_').slice(0,30)+'_split',
   author:v.author,license:v.license,radius:b.radius});
  result.motion.flutterAmplitude=0;
  Object.assign(result.generator,{name:'NMN Plant Generator',version:'0.8.7',motionRevision:1,params:{type:'splitLook',look:structuredClone(v)}});
 }
 return result;
}
const fmt=x=>String(Math.round(x*1000)/1000);
const iniColour=h=>rgb(h).map(c=>Math.round(c*255)).join(',');
function lookIni(v){
 const lines=['; NMN Grass System look: '+v.name+'. Made with the NMN Plant Generator 0.8.26.',
  '; Choose it with NMN_GrassLook='+v.name+', or mix it in with a rule. Default.ini says what each key does.','[NMN_GrassLook]'];
 const write=(...groups)=>{for(const [k,,,,,,group] of lookKeys)if(groups.includes(group)&&(v.ownTufts||!tuftKeys.includes(k)))lines.push(k+'='+fmt(v[k]))};
 write('Blades','Clumps','Shape');
 for(const [k] of lookColours.slice(0,4))lines.push(k+'='+iniColour(v[k]));
 write('Colour','Light');write('Seed heads');
 for(const [k] of lookColours.slice(4))lines.push(k+'='+iniColour(v[k]));
 write('Wind');
 return lines.join('\r\n')+'\r\n';
}
function parseLookIni(text,name){
 const v=blankLook(name);let section=false,seen=0;
 for(let line of text.replace(/^﻿/,'').split(/\r?\n/)){
  line=line.trim();if(!line||line.startsWith('#'))continue;
  line=line.split(';')[0].trim();if(!line)continue;
  if(line.startsWith('[')){section=line.toLowerCase()==='[nmn_grasslook]';continue}
  const eq=line.indexOf('=');if(!section||eq<0)continue;
  const key=line.slice(0,eq).trim(),value=line.slice(eq+1).trim();
  const number=lookKeys.find(([k])=>k.toLowerCase()===key.toLowerCase()),colour=lookColours.find(([k])=>k.toLowerCase()===key.toLowerCase());
  if(number){const x=Number(value);if(Number.isFinite(x)){v[number[0]]=x;seen++;if(tuftKeys.includes(number[0]))v.ownTufts=true}}
  else if(colour){const m=value.match(/^\s*(\d{1,3})\s*,\s*(\d{1,3})\s*,\s*(\d{1,3})\s*$/),h=value.match(/^#?([0-9a-f]{6})$/i);
   if(m)v[colour[0]]=hex([m[1],m[2],m[3]].map(x=>Math.min(255,Number(x))/255));else if(h)v[colour[0]]='#'+h[1].toLowerCase();seen++}
 }
 if(!seen)throw Error('No [NMN_GrassLook] keys found in this file.');
 return v;
}
