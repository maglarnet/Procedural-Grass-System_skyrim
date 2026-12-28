"use strict";

const newSpecimens = {
 calla: {
  name:'Red calla lily',
  parts:[
   ['stem',0,{label:'Flower stalk',length:37,width:.74,curve:1.4,color:'#497647',tipColor:'#7a9554'}],
   ['leaf',0,{label:'Basal leaves',count:4,arrangement:'ring',keepFar:2,tilt:43,curve:4,droop:.26,length:29,width:5.4,cup:.5,profile:[[.17,.92],[.36,1.24],[.8,.46]],color:'#284b38',tipColor:'#679357'}],
   ['spathe',1,{label:'Crimson spathe',length:17.5,width:9.8,curve:1.1,tilt:17,azimuth:320,overlap:.26,lip:.82,flare:.85,color:'#790f2b',tipColor:'#e53550'}],
   ['spadix',1,{label:'Golden spadix',length:12.6,width:1.1,tilt:14,azimuth:320,curve:.1,color:'#dc9829',tipColor:'#ffe27b'}]
  ]
 },
 poppy: {
  name:'Field poppy',
  parts:[
   ['stem',0,{label:'Wiry stem',length:43,curve:3.7,width:.37,color:'#476744'}],
   ['leaf',1,{label:'Stem leaves',count:3,start:.17,end:.53,length:9,width:1.65,tilt:61,color:'#486b50',tipColor:'#798b5a'}],
   ['flower',1,{label:'Scarlet corolla',arrangement:'tip',petals:4,length:10,width:6.6,curve:2.4,cup:.52,stalk:0,tilt:0,profile:[[.22,.46],[.63,1.18],[.88,1.12]],color:'#671530',tipColor:'#ff5b41'}],
   ['head',1,{label:'Dark centre',arrangement:'tip',length:4.2,width:2.35,curve:0,tilt:0,color:'#322135',tipColor:'#685142'}]
  ]
 },
 crocus: {
  name:'Violet crocus',
  parts:[
   ['stem',0,{label:'Short stalk',length:8,width:.58,curve:.2}],
   ['grass',0,{label:'Narrow basal leaves',count:7,length:18,width:.55,centerTilt:12,tilt:37,curve:2,tuftRadius:1.5,color:'#385c42',tipColor:'#899c6c'}],
   ['flower',1,{label:'Violet cup',arrangement:'tip',petals:6,length:5.8,width:2.7,curve:8,cup:.7,joined:0,stalk:0,tilt:0,profile:[[.2,.45],[.59,1],[.86,.81]],color:'#633478',tipColor:'#c49ce6'}],
   ['spadix',1,{label:'Saffron centre',arrangement:'tip',length:9.2,width:.65,curve:0,tilt:0,color:'#e38d18',tipColor:'#ffc965'}]
  ]
 },
 cattail: {
  name:'Marsh cattail',motion:{stiffness:2},
  parts:[
   ['grass',0,{label:'Sword leaves',count:8,length:62,width:1.65,tuftRadius:3.6,centerTilt:8,tilt:36,curve:7,color:'#426745',tipColor:'#879852'}],
   ['stem',0,{label:'Reed stalk',length:71,width:.58,curve:1.9,color:'#596a39'}],
   ['spadix',2,{label:'Brown flower spike',length:15,width:1.8,tilt:0,curve:0,color:'#5b3525',tipColor:'#976447'}],
   ['stem',3,{label:'Slender spike tip',arrangement:'tip',length:6,width:.24,curve:0,tilt:0,color:'#936e43',tipColor:'#ba9760'}]
  ]
 },
 buttercup: {
  name:'Meadow buttercup',
  parts:[
   ['stem',0,{label:'Flowering stem',length:24,curve:1.8,width:.32}],
   ['leaf',1,{label:'Lower leaves',count:3,start:.08,end:.46,length:6,width:1.8,tilt:60,curve:1.5,color:'#447640',tipColor:'#8ead56'}],
   ['stem',1,{label:'Forked stalks',arrangement:'tip',count:2,tilt:40,azimuth:18,length:9,width:.24,curve:.5,keepMid:2,keepFar:1}],
   ['flower',3,{label:'Yellow flower cups',petals:5,arrangement:'tip',length:4,width:2.2,cup:.7,curve:1.5,stalk:0,tilt:8,color:'#e4a21e',tipColor:'#ffe441'}],
   ['head',3,{label:'Pollen centres',length:1.5,width:1.05,curve:0,tilt:0,color:'#a89628',tipColor:'#e8ca3c'}]
  ]
 }
};
function collectionRecipe(key){
 const recipe=newSpecimens[key],doc=blank();doc.name=recipe.name;doc.id=recipe.name.toLowerCase().replaceAll(' ','_');
 if(recipe.habitat){doc.id=key;doc.params.variants=3}
 if(recipe.motion)Object.assign(doc.motion,recipe.motion);
 for(const [kind,parent,settings] of recipe.parts)newPart(doc,kind,parent,structuredClone(settings));
 return doc;
}

function rolledSpathe(n,lod,length,path,dir,side,vertex,triangle){
 const face=unit(cross(side,dir));
 const ringSteps=[16,9,4][lod], rows=lod===0?[0,.30,.64,1]:lod===1?[0,.52,1]:[0,1];
 function position(t,u){
  const span=TAU*(1+n.overlap*(1-.68*t)-.13*t);
  const a=(u-.5)*span+Math.PI+.24*t+radians(n.twist)*t;
  const crest=Math.pow(Math.max(0,-Math.cos(a)),4);
  const height=t*length*(.44+.21*(1-Math.cos(a))*.5+n.lip*.55*crest);
  const radius=n.width*(.10+.38*t+.55*n.flare*t*t)*(1+.11*(u-.5));
  const offset=add(mul(face,Math.cos(a)*radius),mul(side,Math.sin(a)*radius*.83));
  const bend=(n.curve*(.5-crest)-n.width*.45*crest*t*t)*t*t;
  return add(path(0),add(offset,add(mul(dir,height),mul(face,bend))));
 }
 function surface(t,u){
  const eps=.001;
  const normal=unit(cross(sub(position(t,u+eps),position(t,u-eps)),sub(position(t+eps,u),position(t-eps,u))));
  return vertex(position(t,u),t,Math.min(1,t*t*.6+Math.abs(u-.5)*t*.6),t*.42,normal,u);
 }
 let prev;
 for(const t of rows){
  const row=Array.from({length:ringSteps+1},(_,i)=>surface(t,i/ringSteps));
  if(prev)for(let i=0;i<ringSteps;i++){triangle(prev[i],prev[i+1],row[i]);triangle(prev[i+1],row[i+1],row[i])}
  prev=row;
 }
}
function roundedSpike(n,lod,path,tangent,vertex,triangle){
 if(lod===2){
  const t=.64,basis=axes(tangent(t)),mid=path(t);
  for(const axis of basis.slice(0,2)){
   const left=vertex(sub(mid,mul(axis,n.width)),t,0,t*.42,null,0),right=vertex(add(mid,mul(axis,n.width)),t,0,t*.42,null,1);
   triangle(vertex(path(0)),left,right);triangle(left,vertex(path(1),1,0,.42),right);
  }
  return;
 }
 const sides=[7,5][lod],ts=lod===0?[0,.12,.70,.9]:[0,.78];
 function ring(t){const width=n.width*(t<.05?.66:t>.84?.69:1);return Array.from({length:sides+1},(_,i)=>{
  const normal=along(axes(tangent(t)),TAU*(i%sides)/sides);
  return vertex(add(path(t),mul(normal,width)),t,0,t*.42,normal,i/sides);
 })}
 let prev;for(const t of ts){const row=ring(t);for(let i=0;i<sides;i++){const j=i+1;
  if(prev){triangle(prev[i],prev[j],row[i]);triangle(prev[j],row[j],row[i])}

 }prev=row}
 for(let i=0;i<sides;i++)triangle(prev[i],prev[i+1],vertex(path(1),1,0,.42,tangent(1),(i+.5)/sides));
}
