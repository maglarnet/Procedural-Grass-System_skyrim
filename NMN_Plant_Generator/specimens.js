"use strict";

const newSpecimens = {
 calla: {
  name:'Red calla lily',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stemSway:0},
  parts:[
   ['stem',0,{label:'Flower stalk',length:37,width:.74,curve:1.4,color:'#384c22',tipColor:'#7a9554'}],
   ['leaf',0,{label:'Basal leaves',arrangement:'ring',length:29,width:5.4,tilt:43,curve:4,cup:.5,droop:.26,profile:[[.17,.92],[.36,1.24],[.8,.46]],keepFar:2,color:'#30411d',tipColor:'#679357'}],
   ['spathe',1,{label:'Crimson spathe',azimuth:320,length:17.5,width:9.8,tilt:17,curve:1.1,color:'#530b1f',tipColor:'#d2484b',lip:.82,overlap:.26,flare:.85}],
   ['spadix',1,{label:'Golden spadix',azimuth:320,length:12.6,width:1.1,tilt:14,curve:.1,color:'#dc9829',tipColor:'#ffe27b'}]
  ]
 },
 poppy: {
  name:'Field poppy',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stiffness:2,branchAmplitude:0,flutterAmplitude:.1,flutterFrequency:2.8,foldLimitDegrees:65,stemSway:0},
  parts:[
   ['stem',0,{label:'Wiry stem',length:43,width:1,curve:3.7,color:'#476744'}],
   ['leaf',1,{label:'Stem leaves',start:.18,end:.9,count:7,length:12,width:1.9,tilt:61,droop:.6,color:'#486b50',tipColor:'#798b5a'}],
   ['flower',1,{label:'Scarlet corolla',length:10,width:6.6,tilt:0,curve:2.4,cup:.52,profile:[[.22,.46],[.617,.631],[.855,.384]],petals:4,stalk:0,color:'#671530',tipColor:'#e24161'}],
   ['head',1,{label:'Dark centre',length:4.2,width:2.35,tilt:0,curve:0,color:'#faf372',tipColor:'#9f9a33'}]
  ]
 },
 crocus: {
  name:'Violet crocus',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stiffness:1.85,branchAmplitude:1.4,flutterFrequency:1.7,stemSway:0},instance:{scaleMin:.83,scaleMax:1.4},
  parts:[
   ['stem',0,{label:'Short stalk',length:28.5,width:1.3,curve:-7}],
   ['grass',0,{label:'Narrow basal leaves',count:7,length:30.5,width:1.65,tilt:44,curve:2,tuftRadius:0,centerTilt:12,taper:.25,color:'#385c42',tipColor:'#899c6c'}],
   ['flower',1,{label:'Violet cup',length:5.8,width:2.7,tilt:0,curve:8,cup:.7,profile:[[.2,.45],[.59,1],[.86,.81]],stalk:0,color:'#633478',tipColor:'#c49ce6'}],
   ['spadix',1,{label:'Saffron centre',length:9.2,width:.65,color:'#e38d18',tipColor:'#ffc965'}]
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
  name:'Meadow buttercup',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stiffness:2.35,stemSway:0},
  parts:[
   ['stem',0,{label:'Flowering stem',length:24,width:.32,curve:4.5}],
   ['leaf',1,{label:'Lower leaves',start:.08,end:.95,count:8,length:2,width:1.55,tilt:60,cup:-.5,droop:.6,twist:72,profile:[[.22,.55],[.491,.735],[.8,.55]],color:'#447640',tipColor:'#8ead56'}],
   ['stem',1,{label:'Forked stalks',arrangement:'alternate',start:1,end:1,azimuth:18,length:1,width:.24,tilt:40,curve:0,keepMid:2,keepFar:1}],
   ['flower',3,{label:'Yellow flower cups',length:4,width:2.2,tilt:8,curve:1.5,cup:.7,petals:5,stalk:0,color:'#e4a21e',tipColor:'#ffe441'}],
   ['head',3,{label:'Pollen centres',length:1.5,width:1.05,tilt:0,curve:0,color:'#a89628',tipColor:'#e8ca3c'}]
  ]
 }
};
function collectionRecipe(key){
 const recipe=newSpecimens[key],doc=blank(),p=doc.params;doc.name=recipe.name;
 doc.id=recipe.id||(recipe.habitat?key:recipe.name.toLowerCase().replaceAll(' ','_'));
 for(const k of ['author','license'])if(recipe[k])doc[k]=recipe[k];
 if(recipe.author)doc.credit={author:recipe.author,license:recipe.license};
 for(const k of ['motion','instance'])Object.assign(doc[k],recipe[k]);
 for(const [kind,parent,settings] of recipe.parts)newPart(doc,kind,parent,structuredClone(settings));
 p.nextId=Math.max(p.nextId,...p.parts.map(n=>n.id+1));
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
