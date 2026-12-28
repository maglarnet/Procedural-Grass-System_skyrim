'use strict';
function fieldPoints(entries,density,span,seed){
 const total=entries.reduce((s,e)=>s+e.weight,0);
 if(!total)return [];
 const rand=rng(seed),sites=[],mid=fieldSide/2-.5;
 for(let i=0;i<fieldSide*fieldSide;i++){
  const x=(i%fieldSide-mid+rand()-.5),y=(Math.floor(i/fieldSide)-mid+rand()-.5);
  const patches=Math.sin(x*.91+seed)+Math.cos(y*.83-seed)+Math.sin((x+y)*.54);
  sites.push({x,y,id:i,priority:rand(),rank:patches+3.4*rand()});
 }
 const visible=sites.sort((a,b)=>a.priority-b.priority).slice(0,Math.round(sites.length*density));
 visible.sort((a,b)=>a.rank-b.rank);
 let index=0,limit=entries[0].weight;
 return visible.map(({x,y,id},i)=>{
  const u=(i+.5)*total/visible.length;
  while(index+1<entries.length&&u>=limit)limit+=entries[++index].weight;
  const model=entries[index].model,ins=model.instance,r=rng((seed+Math.imul(id+1,9781))>>>0);
  const tuft=model.tuft?tuftFactor(span*x,span*y,model.tuft):1;
  return {index,vi:Math.floor(r()*model.variants.length),v:[span*x,span*y,TAU*r(),tuft*(ins.scaleMin+r()*(ins.scaleMax-ins.scaleMin)),TAU*r(),ins.tiltMaxDegrees*Math.PI/180*r(),(2*r()-1)*ins.hueJitter,(2*r()-1)*ins.valueJitter]};
 });
}
const showField=(()=>{
 const get=id=>document.getElementById(id),canvas=get('mixField'),empty=get('fieldEmpty');
 let field,seed=127,previous='',row,lib;
 function update(next,library){
  row=next;lib=library;
  try{
   const missing=[],entries=[],flat=[];
   for(const m of row.mix){
    if(m.weight<=0)continue;
    const asset=library.get(m.id.toLowerCase());
    if(!asset){missing.push(m.id);continue}
    if(!asset.model)asset.model=lookPlant(asset.settings);
    if(asset.model.version===3&&!asset.texture?.preview)flat.push(m.id);
    entries.push({kind:asset.kind,model:asset.model,texture:asset.texture,weight:m.weight});
   }
   const span=+get('fieldSpace').value;
   const points=fieldPoints(entries,row.density,span,seed);
   const count=points.length;
   if(get('grassUnderPlants').checked&&count){
    const grass=entries.map((e,index)=>({...e,index})).filter(e=>e.kind==='Grass');
    if(grass.length&&grass.length<entries.length){
     const layer=fieldPoints(grass,row.density,span,seed);
     for(let i=0;i<count;i++)if(entries[points[i].index].kind==='Plant'){
      const point=layer[i];point.index=grass[point.index].index;points.push(point);
     }
    }
   }
   const id=JSON.stringify([row.key,entries.map(e=>e.model.id||e.model.name)]);
   if(entries.length&&!field){
    field=viewport(canvas,()=>{},()=>{});
    field.state.grid=get('fieldGrid').checked;field.state.wind=+get('fieldWind').value;
    const settings=surfaceDefaults();settings.size=256;field.setAtlas(buildSurfaceAtlas(settings));
   }
   if(field){field.state.spacing=span;field.loadField(entries,points,id!==previous)}
   previous=id;
   canvas.hidden=!points.length;empty.hidden=!!points.length;
   empty.textContent=!row.density?'Density is zero.':!row.mix.length?'Add a plant or grass to preview the mix.':missing.length?'Load the matching specimen folders.':!entries.length?'Set a positive species weight.':'Density is too low for this sample.';
   get('fieldCount').textContent=count.toLocaleString()+' clumps'+(points.length>count?' · '+(points.length-count).toLocaleString()+' beneath plants':'');
   get('fieldInfo').textContent=[missing.length?'Preview excludes unloaded species · '+missing.join(', '):'',flat.length?'No texture preview · '+flat.join(', '):'',points.length?'Drag to orbit · Scroll to zoom · Approximate layout':''].filter(Boolean).join(' — ');
   for(const k of ['pauseField','frameField','shuffleField'])get(k).disabled=!points.length;
  }catch(err){
   canvas.hidden=true;empty.hidden=false;empty.textContent='Preview unavailable · '+err.message;
   get('fieldCount').textContent='';get('fieldInfo').textContent='Editing and export remain available.';
  }
 }
 get('pauseField').onclick=()=>{if(field){field.state.playing=!field.state.playing;get('pauseField').textContent=field.state.playing?'Pause':'Play'}};
 get('frameField').onclick=()=>field?.frame();
 get('shuffleField').onclick=()=>{seed+=127;update(row,lib)};
 get('fieldWind').oninput=e=>{get('windOut').value=e.target.value;if(field)field.state.wind=+e.target.value};
 get('fieldSpace').oninput=e=>{get('spaceOut').value=e.target.value;update(row,lib)};
 get('fieldGrid').onchange=e=>{if(field)field.state.grid=e.target.checked};
 get('expandField').onclick=e=>{
  const big=get('fieldBox').classList.toggle('largeField');
  e.currentTarget.textContent=big?'Close':'Expand';e.currentTarget.setAttribute('aria-pressed',String(big));
 };
 document.addEventListener('keydown',e=>{if(e.key==='Escape'&&get('fieldBox').classList.contains('largeField'))get('expandField').click()});
 return update;
})();
