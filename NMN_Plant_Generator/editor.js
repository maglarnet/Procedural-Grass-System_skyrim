"use strict";
const $=id=>document.getElementById(id);
let d=sampleRecipe('calla'),plant,errors=[],tab='Shape',view,viewError='';
let mode='plant',look=presetLook('Meadow'),savedLook=JSON.stringify(look);
let surfaces=surfaceDefaults(),atlas=null,surfaceSlot=1,surfacePreview='plant',savedSurfaces=JSON.stringify(surfaces),atlasPending=null;
function rebuildAtlas(slot=-1){atlas=buildSurfaceAtlas(surfaces,slot>=0?atlas:null,slot);view?.setAtlas(atlas)}
function scheduleAtlas(slot,after){
 if(atlasPending){if(atlasPending.slot!==slot)atlasPending.slot=-1;atlasPending.after=after;return}
 atlasPending={slot,after};requestAnimationFrame(()=>{const job=atlasPending;atlasPending=null;rebuildAtlas(job.slot);job.after?.()});
}
function asVersion1(variants){return variants.map(v=>({lods:v.lods.map(l=>{const out=[];for(let i=0;i<l.vertices.length;i+=vertexSize)out.push(...l.vertices.slice(i,i+14));return {stride:14,vertices:out}})}))}
const sameGeometry=(built,o)=>JSON.stringify(o.version===1?asVersion1(built):built)===JSON.stringify(o.variants);
const specs={height:['Stem height',8,180,1],spread:['Spread',3,60,.5],curve:['Stem curve',0,.6,.01],leaves:['Leaf count',1,16,1],parts:['Crown count',1,24,1],variants:['Shapes',1,4,1]};
const motionUI={stemSway:['Stem sway',0,15,.1],stiffness:['Stiffness',.05,4,.05],branchAmplitude:['Branch sway',0,15,.1],flutterAmplitude:['Edge flutter',0,5,.05],flutterFrequency:['Motion rate (Hz)',.5,15,.1],foldLimitDegrees:['Fold limit (°)',0,85,1]};
const instanceUI={scaleMin:['Minimum scale',.1,3,.01],scaleMax:['Maximum scale',.1,3,.01],tiltMaxDegrees:['Tilt limit (°)',0,45,1],hueJitter:['Hue jitter',0,1,.01],valueJitter:['Value jitter',0,1,.01]};
function licenseRow(input,obj){
 const select=input({license:''},'license','Design license','select',[],true);
 licensePicker(select,obj.license,(text,field)=>{if(mode==='plant'&&d.params.type==='assembly')remember(field);obj.license=text;refresh()});
}
function showStatus(msg='',error=false){$('status').textContent=[viewError,...errors,msg].filter(Boolean).join('\n');$('status').className='feedback'+(error||errors.length||viewError?' error':'')}
function refresh(){
 const asLook=mode==='look'||(mode==='surface'&&surfacePreview==='look');
 if(asLook){try{errors=validateLook(look);plant=lookPlant(look);if(look.splitHeads)errors.push(...validate(plant))}catch(e){errors=[e.message];plant=lookPlant(blankLook())}}
 else try{plant=d.params.type==='mesh'?importedPlant(d):d.params.type==='assembly'?assemblyPlant(d):makePlant(d);errors=d.params.type==='assembly'&&!d.params.parts.length?['Add a part to begin your plant.']:validate(plant)}catch(e){const empty=blank();plant=assemblyPlant(empty);errors=[e.message]}
 if(mode==='look'){
  $('export').textContent=look.splitHeads?'↓ Export split plant':'↓ Export look';
  if($('splitHint'))$('splitHint').textContent=look.splitHeads?'Exports '+plant.id+'.json to use in Plants. Edit the name, author and license in File.':'Single heads export as a GrassLooks INI.';
 }
 view?.load(plant);view?.setTexture(!asLook&&d.params.type==='mesh'?d.params.texture||null:null);$('stageName').textContent=asLook?look.name:d.name;$('budget').replaceChildren();
 limits.forEach((limit,i)=>{
 const n=Math.max(...plant.variants.map(v=>v.lods[i].vertices.length/(3*vertexSize))),box=document.createElement('div');box.className='meter'+(n>limit?' over':'');
 box.innerHTML='<div class="budgetLabel">LOD '+i+'</div><strong>'+n+'</strong> <em>/ '+limit+'</em><div class="bar"><b style="width:'+Math.min(100,n/limit*100)+'%"></b></div>';$('budget').append(box);
 });treeUI();if(mode==='surface'){showStatus('Ready to export · NMN_SurfaceAtlas.dds · '+surfaces.size+' × '+surfaces.size);return}
 showStatus(errors.length?'':mode==='look'&&look.splitHeads?'Plant JSON · '+plant.id+'.json · use in Plants/':mode==='look'?'Ready to export · '+look.name+'.ini · clumps up to '+plant.height+' units tall':'Ready to export · '+plant.height+' units tall · '+plant.radius+' units radius');
}
function thumbnail(canvas,type,vertices=null){
 canvas.width=110;canvas.height=120;const ctx=canvas.getContext('2d'),v=vertices||compileAssembly(sampleRecipe(type).params,1234,0).vertices,faces=[];
 const p=j=>[v[j]*.86+v[j+1]*.5,v[j+2]*.91-(v[j+1]*.86-v[j]*.5)*.4,v[j+1]*.86-v[j]*.5+v[j+2]*.35];
 let xmin=Infinity,xmax=-Infinity,ymin=Infinity,ymax=-Infinity;
 for(let i=0;i<v.length;i+=3*vertexSize){const pts=[i,i+vertexSize,i+2*vertexSize].map(p);for(const [x,y] of pts){xmin=Math.min(xmin,x);xmax=Math.max(xmax,x);ymin=Math.min(ymin,y);ymax=Math.max(ymax,y)}faces.push({pts,c:hex(v.slice(i+6,i+9).map(x=>x*.86)),z:pts.reduce((s,p)=>s+p[2],0)})}
 const s=Math.min(92/(xmax-xmin),106/(ymax-ymin));ctx.translate(55,62);ctx.scale(s,-s);ctx.translate(-(xmax+xmin)/2,-(ymax+ymin)/2);
 for(const {pts,c} of faces.sort((a,b)=>a.z-b.z)){ctx.beginPath();pts.forEach(([x,y],i)=>i?ctx.lineTo(x,y):ctx.moveTo(x,y));ctx.closePath();ctx.fillStyle=c;ctx.fill();ctx.lineWidth=.14/s;ctx.strokeStyle=c;ctx.stroke()}
}
function presetsUI(){
 $('presets').replaceChildren();
 $('habitatLabel').hidden=mode==='surface';
 const filter=$('habitat').value;
 if(mode==='surface'){surfaceDefs.forEach((def,slot)=>{if(!slot)return;
  const b=document.createElement('button');b.className='preset';b.dataset.type=String(slot);b.title=def.note;
  b.innerHTML='<canvas aria-hidden="true" class="tileThumb"></canvas><span><span class="specNo">TILE '+slot+'</span><strong>'+def.name+'</strong></span>';
  if(atlas)paintSurfaceTile(b.firstChild,slot,atlas,surfacePreviewColour[def.key],true);b.onclick=()=>{surfaceSlot=slot;tab='Surface';applyDesign()};$('presets').append(b);
 });return}
 if(mode==='look'){for(const name of Object.keys(lookPresets)){
  if(filter&&filter!==(habitatLooks[name]||'Original library'))continue;
  const b=document.createElement('button');b.className='preset';b.dataset.type=name;b.title=lookPresets[name].blurb||'The mod\'s own grass.';
  b.innerHTML='<canvas aria-hidden="true"></canvas><span><span class="specNo">GRASS LOOK</span><strong>'+name.replace(/^NMN_/,'').replaceAll('_',' ')+'</strong></span>';
  thumbnail(b.firstChild,null,lookClump(presetLook(name),0x5bd1e995,0).vertices);b.onclick=()=>replaceLook(presetLook(name));$('presets').append(b);
 }return}
 for(const type of recipes){
 if(filter&&filter!==(habitatPlants[type]||'Original library'))continue;
 const b=document.createElement('button');b.className='preset';b.dataset.type=type;b.innerHTML='<canvas aria-hidden="true"></canvas><span><span class="specNo">'+type.toUpperCase()+'</span><strong>'+sampleRecipe(type).name+'</strong></span>';
 thumbnail(b.firstChild,type);b.onclick=()=>replaceDesign(sampleRecipe(type));$('presets').append(b);
}}
function applyDesign(){for(const b of $('presets').children)b.setAttribute('aria-pressed',String(mode==='surface'?b.dataset.type===String(surfaceSlot):mode==='look'?b.dataset.type===look.name:d.params.type==='assembly'&&sampleRecipe(b.dataset.type).id===d.id));refresh();view?.frame();panel()}
function replaceLook(next,clean=true){
 if(JSON.stringify(look)!==savedLook&&!confirm('Replace the current look? Export first to keep a copy.'))return false;
 look=next;savedLook=clean?JSON.stringify(look):'';tab='Look';applyDesign();return true;
}
function setMode(next){
 if(mode===next)return;mode=next;tab={look:'Look',plant:'Shape',surface:'Surface'}[mode];
 for(const [id,m] of [['modePlant','plant'],['modeLook','look'],['modeSurface','surface']])$(id).setAttribute('aria-pressed',String(mode===m));
 $('newPlant').textContent={look:'＋ New look',plant:'＋ New plant',surface:'↺ Reset atlas'}[mode];$('export').innerHTML={look:'↓ &nbsp; Export look',plant:'↓ &nbsp; Export plant',surface:'↓ &nbsp; Export atlas'}[mode];
 presetsUI();applyDesign();
}
const vs={};
function panel(){
 const root=$('controls');root.replaceChildren();$('tabs').replaceChildren();
 for(const name of {look:['Look','Viewport','File'],plant:['Shape','Motion','Field variation','Viewport','File'],surface:['Surface','Viewport','File']}[mode]){const b=document.createElement('button');b.textContent=name;b.setAttribute('aria-pressed',String(name===tab));b.onclick=()=>{tab=name;panel()};$('tabs').append(b)}
 function group(name){const e=document.createElement('h3');e.className='group';e.textContent=name;root.append(e)}
 function input(obj,key,title,type,opts=[],scene=false){
  const label=document.createElement('label');label.className='row';const text=document.createElement('span');text.textContent=title;label.append(text);
  const el=document.createElement(type==='select'?'select':'input');label.append(el);root.append(label);
  if(type==='select')for(const [v,n] of opts){el.add(new Option(n,v))}
  else el.type=type;
  if(type==='range'||type==='number'){[el.min,el.max,el.step]=opts}
  if(type==='checkbox')el.checked=obj[key];else el.value=obj[key];if(type==='text'&&obj===look&&key==='name')el.maxLength=64;
  el.dataset.key=key;
  let output;if(type==='range'){output=document.createElement('output');output.textContent=el.value;label.append(output)}
  el.oninput=()=>{
   if(type==='number'&&(!el.validity.valid||el.value==='')){el.reportValidity();return}
   if(!scene&&mode==='plant'&&d.params.type==='assembly')remember(el);
   obj[key]=type==='checkbox'?el.checked:['number','range'].includes(type)?Number(el.value):el.value;
   if(output)output.textContent=el.value;if(!scene)refresh();else if(key==='human')view?.frame();
  };return el;
 }
 const range=(o,k,s,scene=false)=>input(o,k,s[0],'range',s.slice(1),scene);
 const p=d.params,q=view?.state||vs;
 if(mode==='surface'&&tab==='Surface'){surfacePanel(root,group,input,range)}
 else if(mode==='surface'&&tab==='File'){surfaceFilePanel(root,group,input)}
 else if(mode==='look'&&tab==='Look'){lookPanel(root,group,input,range)}
 else if(mode==='look'&&tab==='File'){
  group('Export details');input(look,'name','Look name','text');
  const n=document.createElement('p');n.className='note';
  if(look.splitHeads){
   input(look,'author','Author','text');licenseRow(input,look);
   n.textContent='Save the JSON in Data/SKSE/Plugins/NMN_GrassSystem/Plants/. Use its filename without .json in GrassRules.ini. Import the JSON here to edit the split again.';
  }else n.textContent='Exports '+look.name+'.ini. Place it in Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks/, then grow it everywhere with NMN_GrassLook='+look.name+' in NMN_GrassSystem.ini, or on chosen ground with a rule such as Skyrim.esm|0x024E30 = 1.0 : '+look.name+' 60, Meadow 40 in GrassRules.ini.';
  root.append(n);
 }
 else if(tab==='Shape'&&p.type==='mesh'){meshPanel(root,group,input,range,p)}else if(tab==='Shape'&&p.type==='assembly'){editParts(root,group,input,range)}else if(tab==='Shape'){
  group('Structure');range(p,'height',specs.height);range(p,'spread',specs.spread);
  if(!['clover','fern'].includes(p.type))range(p,'curve',specs.curve);
  if(p.type!=='clover')range(p,'leaves',[p.type==='fern'?'Pinnae pairs':'Leaf count',...specs.leaves.slice(1)]);
  range(p,'parts',[{daisy:'Petal count',fern:'Frond count',clover:'Stalk count',bluebell:'Bell count',reed:'Seed heads'}[p.type],...specs.parts.slice(1)]);
  input(p,'showLeaves','Show leaves','checkbox');if(p.type!=='fern')input(p,'showCrown',p.type==='clover'?'Leaf clusters':'Flower / seed heads','checkbox');
  group('Palette');input(p,'green','Stem & leaves','color');input(p,'bloom',p.type==='fern'||p.type==='clover'?'Leaf colour':'Flower colour','color');if(!['fern','clover'].includes(p.type))input(p,'accent','Accent colour','color');
  group('Generation');input(d,'seed','Seed','number',[0,4294967295,1]);
 }else if(tab==='Motion'){
  group('Wind');
  const wind=range(d.motion,'windScale',['Wind response',0,1,.05]);
  if(d.motion.windScale===undefined){wind.value=1;wind.nextElementSibling.textContent='1'}
  const windControls=Object.entries(motionUI).filter(([k])=>k!=='foldLimitDegrees').map(([k,s])=>range(d.motion,k,s));
  const syncWind=()=>{for(const control of windControls)control.disabled=Number(wind.value)===0};
  wind.addEventListener('input',syncWind);syncWind();
  group('Press');
  const style=input({style:d.motion.pressSquash>0?'squash':'bend'},'style','Press behavior','select',[['bend','Bend'],['squash','Squash']],true);
  style.oninput=()=>{
   if(p.type==='assembly')remember();
   d.motion.pressSquash=style.value==='squash'?.85:0;
   refresh();panel();
  };
  if(d.motion.pressSquash>0)range(d.motion,'pressSquash',['Squash amount',.05,.95,.05]);
  else range(d.motion,'foldLimitDegrees',motionUI.foldLimitDegrees);
  const hint=document.createElement('p');hint.className='note';
  hint.textContent='Wind response 0 stops all wind motion. Squash compresses height while keeping the footprint. Both need plugin support in game. Older plugins use maximum stiffness for zero wind and disable sideways folding for Squash.';
  root.append(hint);
 }else if(tab==='Field variation'){
  group('Field variation');for(const [k,s] of Object.entries(instanceUI))range(d.instance,k,s);
 }else if(tab==='Viewport'){
  group('Viewport');input(q,'lod','Detail level','select',[['0','LOD 0 · near'],['1','LOD 1 · mid'],['2','LOD 2 · far'],['auto','Auto · camera distance']],true);
  input(q,'human','128-unit figure','checkbox',[],true);input(q,'grid','10-unit grid','checkbox',[],true);
  const spacing=range(q,'spacing',['Field spacing (0 auto)',0,100,1],true);
  spacing.title='Preview only, in units between clumps. Zero restores automatic spacing.';
  spacing.addEventListener('input',()=>{view?.arrange();if(q.field)view?.frame()});
  group('Light & wind');range(q,'heading',['Wind bearing (°)',0,360,1],true);range(q,'sun',['Sun bearing (°)',0,360,1],true);range(q,'elevation',['Sun elevation (°)',0,90,1],true);input(q,'sky','Sky colour','color',[],true);
  const note=document.createElement('p');note.className='note';note.textContent='Drag to orbit. Scroll to zoom. Auto switches at 2,500 and 6,500 units and fades to ground tint beyond 16,000.';root.append(note);
 }else{
  group('Export details');for(const [k,n] of [['id','Plant ID'],['name','Display name'],['author','Author']])input(d,k,n,'text');licenseRow(input,d);
  if(d.credit){const n=document.createElement('p');n.className='note';n.id='creditNote';n.textContent='This began as a design by '+d.credit.author+' under '+d.credit.license+'. If you share a changed version, credit them and keep that license.';root.append(n)}
  group('Far ground');const info=document.createElement('p');info.className='note';info.textContent=plant.far.color+' · '+(plant.far.coverage*100).toFixed(1)+'% coverage from above.';root.append(info);
 }
}
function tuftControls(root,input,width){
 const height=root.querySelector('[data-key=NMN_TuftHeight]'),own=input(look,'ownTufts','Save tufts in this look','checkbox');
 const hint=document.createElement('p');hint.id='tuftHint';hint.className='note';root.append(hint);
 const sync=()=>{
  height.disabled=own.disabled=look.splitHeads;width.disabled=look.splitHeads||!look.NMN_TuftHeight;
  hint.textContent=look.splitHeads?'A split look is exported as a plant, and plants have no tufts.':
   !look.ownTufts?'The tuft keys are left out of the file, so this look follows NMN_TuftHeight in NMN_GrassSystem.ini.':
   look.NMN_TuftHeight?'Neighbouring tufts stand taller or shorter. Press Field to see them. 0.5 at 200 units gives clear mounds and dips.':
   'This look stays even, whatever NMN_GrassSystem.ini says.';
 };
 const setHeight=height.oninput,setOwn=own.oninput;
 height.oninput=()=>{own.checked=look.ownTufts=true;setHeight();sync()};
 own.oninput=()=>{if(!own.checked){height.value=0;setHeight()}setOwn();sync()};
 sync();return sync;
}
function lookPanel(root,group,input,range){
 let current='',share,syncTufts=()=>{};
 for(const [k,label,min,max,step,,g] of lookKeys){
  if(g!==current){group(g);current=g;if(g==='Colour')for(const [c,name] of lookColours.slice(0,4))input(look,c,name,'color');if(g==='Seed heads'){const n=document.createElement('p');n.className='note';n.textContent='Split adds two shorter side heads to each flowering stem. At a distance the three merge into one plume.';root.append(n)}}
  const control=range(look,k,[label,min,max,step]);if(k==='NMN_SeedHeads')share=control;
  if(k==='NMN_TuftUnits')syncTufts=tuftControls(root,input,control);
  if(k==='NMN_StemWidth'){
   const toggle=input(look,'splitHeads','Split into three','checkbox');
   const angle=range(look,'splitAngle',['Side angle (°)',5,65,1]);
   angle.disabled=!look.splitHeads;
   const hint=document.createElement('p');hint.id='splitHint';hint.className='note';root.append(hint);
   const update=toggle.oninput;
   toggle.oninput=()=>{
    if(toggle.checked&&!look.NMN_SeedHeads){share.value=.5;share.oninput()}
    angle.disabled=!toggle.checked;update();syncTufts();
   };
   hint.textContent=look.splitHeads?'Export as plant JSON. Edit the author and license in File.':'Single heads export as a GrassLooks INI.';
  }
  if(k==='NMN_StemWidth')for(const [c,name] of lookColours.slice(4))input(look,c,name,'color');
 }
}
function download(blob,name){const url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),2000)}
function replaceSurfaces(next){
 if(JSON.stringify(surfaces)!==savedSurfaces&&!confirm('Replace the current atlas settings? Save them in File first to keep a copy.'))return false;
 surfaces=next;savedSurfaces=JSON.stringify(surfaces);rebuildAtlas();presetsUI();applyDesign();return true;
}
function surfacePanel(root,group,input,range){
 const def=surfaceDefs[surfaceSlot],t=surfaces.tiles[def.key],note=text=>{const e=document.createElement('p');e.className='note';e.textContent=text;root.append(e);return e};
 group('Tile '+surfaceSlot+' · '+def.name);note(def.note);
 const canvas=document.createElement('canvas');canvas.className='surfacePreview';canvas.setAttribute('aria-label','The tile lit from the upper left, and against the sun.');root.append(canvas);
 const paint=()=>{paintSurfaceTile(canvas,surfaceSlot,atlas,surfacePreviewColour[def.key]);const thumb=$('presets').querySelector('[data-type="'+surfaceSlot+'"] canvas');if(thumb)paintSurfaceTile(thumb,surfaceSlot,atlas,surfacePreviewColour[def.key],true)};
 paint();note('Left: lit from the upper left. Right: against the sun, where veins block the light. The organ\'s base is at the top, its tip at the bottom, its midline down the middle.');
 const slider=(k,label,min,max,step)=>range(t,k,[label,min,max,step],true).addEventListener('input',()=>scheduleAtlas(surfaceSlot,paint));
 for(const [k,label,min,max,step] of def.params)slider(k,label,min,max,step);
 group('Relief, colour and light');for(const [k,label,min,max,step] of surfaceCommon)slider(k,label,min,max,step);
 const actions=document.createElement('div');actions.className='partActions';root.append(actions);
 const reset=document.createElement('button');reset.textContent='Reset this tile';reset.onclick=()=>{surfaces.tiles[def.key]=surfaceDefaults().tiles[def.key];rebuildAtlas(surfaceSlot);panel()};actions.append(reset);
 group('Viewport');const show=input({show:surfacePreview},'show','Show the atlas on','select',[['plant','The current plant · '+d.name],['look','The current grass look · '+look.name]],true);
 show.oninput=()=>{surfacePreview=show.value;refresh();view?.frame()};
}
function surfaceFilePanel(root,group,input){
 group('Atlas');const size=input(surfaces,'size','Texture size','select',[[256,'256 · tiles of 64'],[512,'512 · tiles of 128'],[1024,'1024 · tiles of 256 (default)'],[2048,'2048 · tiles of 512'],[4096,'4096 · tiles of 1024']],true);
 size.oninput=()=>{surfaces.size=Number(size.value);rebuildAtlas();presetsUI();applyDesign()};
 const n=document.createElement('p');n.className='note';
 n.textContent='Export atlas writes NMN_SurfaceAtlas.dds (uncompressed, with mips). Place it in Data/SKSE/Plugins/NMN_GrassSystem/. The mod reads it at start; NMN_SurfaceDetail in NMN_GrassSystem.ini sets its strength (0 off). BC7 works too (texconv -f BC7_UNORM); BC5 and BC1 do not, they lose the colour and light channels.';
 root.append(n);
 group('Settings');const m=document.createElement('p');m.className='note';m.textContent='The atlas is made from these settings. Save them to edit the atlas later: Import reads them back.';root.append(m);
 const actions=document.createElement('div');actions.className='partActions';root.append(actions);
 const save=document.createElement('button');save.textContent='Save settings';save.onclick=()=>{download(new Blob([JSON.stringify(surfaces,null,1)+'\n'],{type:'application/json'}),'NMN_SurfaceAtlas.json');savedSurfaces=JSON.stringify(surfaces);showStatus('Saved NMN_SurfaceAtlas.json')};actions.append(save);
}
function oneShape(next){next.params.variants=1;return next}
const shapesNote=o=>o.variants.length>1?' · it held '+o.variants.length+' shapes, and exports with the first alone':'';
function restore(o){
 const errs=validate(o);if(errs.length)throw Error(errs.join('\n'));
 const g=o.generator,p=g?.params;
 const motion={...o.motion,stemSway:0};
 if(g?.restWind&&motion.windScale===0){
  const w=g.restWind;
  if(![w.stem,w.local,w.flutter,w.stiffness].every(Number.isFinite)||w.stem<0||w.stem>15||w.local<0||w.local>15||w.flutter<0||w.flutter>5||w.stiffness<.05||w.stiffness>4)throw Error('Invalid saved wind settings.');
  Object.assign(motion,{stemSway:w.stem,branchAmplitude:w.local,flutterAmplitude:w.flutter,stiffness:w.stiffness});
 }
 if(g?.restFold!==undefined&&motion.pressSquash>0){
  if(!Number.isFinite(g.restFold)||g.restFold<0||g.restFold>85)throw Error('Invalid saved fold angle.');
  motion.foldLimitDegrees=g.restFold;
 }
 if(g?.sway){
  const {stem,local}=g.sway;
  if(!Number.isFinite(stem)||stem<=0||stem>15||!Number.isFinite(local)||local<0||local>15||round(stem+local)!==motion.branchAmplitude)throw Error('Invalid saved stem or branch sway.');
  Object.assign(motion,{stemSway:stem,branchAmplitude:local});
 }
 if(g?.name==='NMN Plant Generator'&&['0.5.1','0.7.0'].includes(g.version)&&p?.type==='mesh'){
  if(!Number.isInteger(g.seed)||!validLicense(o.license))throw Error('Invalid mesh metadata.');
  const next={...blank(),id:o.id,name:o.name,author:o.author,license:o.license,seed:g.seed,params:p,motion,instance:o.instance};
  if(!sameGeometry(importedPlant(next,g.motionRevision===1).variants,o))throw Error('Mesh recipe differs from stored geometry.');
  return next;
 }
 if(g?.name==='NMN Plant Generator'&&['0.2.0','0.3.0','0.4.0','0.6.0'].includes(g.version)){
  checkRecipe(p);
  if(!Number.isInteger(g.seed)||g.seed<0||g.seed>4294967295||!validLicense(o.license))throw Error('Invalid seed or design license.');
  const next={...blank(),id:o.id,name:o.name,author:o.author,license:o.license,seed:g.seed,params:structuredClone(p),motion,instance:{...o.instance}};
  const built=assemblyPlant(next,g.motionRevision===1);if(!sameGeometry(built.variants,o))throw Error('Geometry differs from its recipe.');
  return oneShape(next);
 }
 if(g?.name!=='NMN Plant Generator'||g.version!=='0.1.0'||!Object.hasOwn(presets,p?.type))throw Error('This file needs generator settings from NMN Plant Generator 0.1.0.');
 if(!Number.isInteger(g.seed)||g.seed<0||g.seed>4294967295)throw Error('Invalid generator seed.');
 const next=design(p.type);
 function readRanges(source,target,ranges){
  for(const [key,[title,min,max,step]] of Object.entries(ranges)){
   const x=source[key];if(!Number.isFinite(x)||x<min||x>max||Math.abs(Math.round((x-min)/step)-(x-min)/step)>1e-6)throw Error('Unsupported editor value for '+title+'.');
   target[key]=x;
  }
 }
 for(const key of ['windScale','pressSquash'])if(motion[key]!==undefined)next.motion[key]=motion[key];
 readRanges(p,next.params,specs);readRanges(motion,next.motion,motionUI);readRanges(o.instance,next.instance,instanceUI);
 for(const key of ['green','bloom','accent']){if(!/^#[a-f0-9]{6}$/i.test(p[key]))throw Error('Invalid generator palette.');next.params[key]=p[key]}
 for(const key of ['showLeaves','showCrown']){if(typeof p[key]!=='boolean')throw Error('Invalid part toggle.');next.params[key]=p[key]}
 if(!validLicense(o.license))throw Error('Unsupported design license.');
 Object.assign(next,{id:o.id,name:o.name,author:o.author,license:o.license,seed:g.seed});
 const rebuilt=makePlant(next,g.motionRevision===1);if(!sameGeometry(rebuilt.variants,o))throw Error('Stored geometry differs from the generator settings. The current design was kept.');
 return oneShape(next);
}
$('file').onchange=async e=>{const file=e.target.files[0];if(!file)return;try{
 if(file.size>8e6)throw Error('File exceeds the supported plant size.');
 if(/\.ini$/i.test(file.name)){const name=file.name.replace(/\.ini$/i,''),next=parseLookIni(await file.text(),validLookName(name)?name:'Imported look');setMode('look');if(replaceLook(next))showStatus('Imported '+file.name);return}
 const json=JSON.parse(await file.text());
 if(json?.format==='NMN_SurfaceAtlas'){const next=checkSurfaces(json);setMode('surface');if(replaceSurfaces(next))showStatus('Imported '+file.name);return}
 if(json?.generator?.params?.type==='splitLook'){
  const saved=json.generator.params.look,v=saved&&{NMN_TuftHeight:0,NMN_TuftUnits:200,ownTufts:false,...saved};
  if(!v?.splitHeads||!validLicense(v.license)||typeof v.author!=='string')throw Error('Invalid split look settings.');
  const issues=[...validate(json),...validateLook(v)];if(issues.length)throw Error(issues.join(' '));
  const rebuilt=lookPlant(v,json.variants.length);
  if(json.id!==rebuilt.id||JSON.stringify(json.variants)!==JSON.stringify(rebuilt.variants))throw Error('Split geometry differs from the saved recipe.');
  setMode('look');if(replaceLook(v))showStatus('Imported '+file.name+shapesNote(json));return;
 }
 const next=restore(json);setMode('plant');if(replaceDesign(next))showStatus('Imported '+file.name+shapesNote(json))}catch(err){showStatus('Import failed · '+err.message,true)}finally{e.target.value=''}};
$('export').onclick=()=>{
 if(mode==='surface'){download(new Blob([surfaceDDS(atlas)],{type:'application/octet-stream'}),'NMN_SurfaceAtlas.dds');showStatus('Exported NMN_SurfaceAtlas.dds · '+surfaces.size+' × '+surfaces.size+'. Save the settings in File to edit it again.');return}
 refresh();if(errors.length){showStatus('Export blocked. Fix the issues above.',true);return}
 if(mode==='look'&&look.splitHeads){
  download(new Blob([JSON.stringify(plant)+'\n'],{type:'application/json'}),plant.id+'.json');
  savedLook=JSON.stringify(look);showStatus('Exported '+plant.id+'.json · place in Plants/');return;
 }
 if(mode==='look'){const blob=new Blob([lookIni(look)],{type:'text/plain'}),url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download=look.name+'.ini';a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);savedLook=JSON.stringify(look);showStatus('Exported '+a.download);return}
 const blob=new Blob([JSON.stringify(plant,null,0)+'\n'],{type:'application/json'}),url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download=d.id+'.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);saved=JSON.stringify(d);showStatus('Exported '+a.download)};
try{view=viewport($('view'),(dist,counts)=>{$('viewInfo').textContent=dist.toLocaleString()+' UNITS  /  '+(counts.some(Boolean)?counts.map((n,i)=>n?'LOD '+i:'').filter(Boolean).join(' + '):'FAR GROUND')},id=>{if(id&&lookup(id))selectPart(id)})}catch(e){viewError=e.message}
for(const key of ['wind','press'])$(key).oninput=e=>{const v=+e.target.value;if(view)view.state[key]=v;$(key+'V').value=v.toFixed(2)};
for(const k of ['field','single'])$(k).onclick=()=>{if(view){view.state.field=k==='field';view.frame()}for(const t of ['field','single'])$(t).setAttribute('aria-pressed',String(t===k))};
$('frame').onclick=()=>view?.frame();$('play').onclick=()=>{if(view){view.state.playing=!view.state.playing;$('play').textContent=view.state.playing?'Ⅱ':'▶';$('play').setAttribute('aria-label',view.state.playing?'Pause motion':'Play motion')}};
$('modePlant').onclick=()=>setMode('plant');$('modeLook').onclick=()=>setMode('look');$('modeSurface').onclick=()=>setMode('surface');
libraryToggle('generator',$('library'));
rebuildAtlas();wireBuilder();presetsUI();saved=JSON.stringify(d);applyDesign();

let textureFolder=null, inspectedFile=null, inspectedNif=null;
function inspectNif(file){
 if(file!==inspectedFile){
  inspectedFile=file;
  inspectedNif=file.size>8e6?Promise.reject(Error('Use a mesh below 8 MB.')):file.arrayBuffer().then(readPlantNIF);
 }
 return inspectedNif;
}
function textureMatch(nif){
 const path=nif.textures[0],key=path&&nifTextureKey(path);
 if(!path)return {message:'No diffuse path was found in the NIF. Select a texture override to add one.'};
 if(nif.textures.length>1)return {message:'This NIF references multiple diffuse textures. Textured import requires a shared atlas.'};
 if(!textureFolder)return {message:path+' · Choose the textures folder to load this DDS automatically.'};
 const file=findNifTexture(textureFolder.paths,key);
 if(file===undefined)return {message:path+' · Missing from the selected folder. Choose its textures folder or the DDS override.'};
 return file?{file,message:'Matched '+file.webkitRelativePath}:{message:path+' · Multiple files match. Select the DDS for the active mod as the override.'};
}
async function showNifMatch(){
 const file=$('objFile').files[0],label=$('nifMatch');
 label.textContent='';
 $('singleHeightRow').hidden=!file||!(/\.nif$/i.test(file.name));
 $('singleHeight').disabled=$('singleHeightRow').hidden;
 if($('singleHeightRow').hidden)return;
 try{
  const nif=await inspectNif(file);
  if(file===$('objFile').files[0])label.textContent=textureMatch(nif).message;
 }catch(err){if(file===$('objFile').files[0])label.textContent=err.message}
}
$('objFile').onchange=showNifMatch;
$('nifFolder').onchange=e=>{
 const files=e.target.files;if(!files.length)return;
 textureFolder=indexNifTextures(files);
 $('nifFolderInfo').textContent=(files[0].webkitRelativePath.split('/')[0]||'Selection')+' · '+files.length+' files selected · '+textureFolder.count+' DDS files indexed.';
 showNifMatch();
};
const importHint=' For a mesh by someone else, choose what its author allows.',meshLicense=licensePicker($('meshLicense'),closedLicense,()=>{},importHint);
$('meshOpen').onclick=()=>{$('meshError').textContent='';$('meshDialog').showModal()};
$('meshCancel').onclick=()=>$('meshDialog').close();
$('meshForm').onsubmit=async e=>{
 e.preventDefault();const obj=$('objFile').files[0],mtl=$('mtlFile').files[0];if(!obj)return;
 try{
  const isNif=/\.nif$/i.test(obj.name);
  if(obj.size>8e6||(mtl&&mtl.size>2e6))throw Error('Use a mesh below 8 MB and an MTL below 2 MB.');
  const nif=isNif?await inspectNif(obj):null;
  const match=nif?textureMatch(nif):null;
  const geometryOnly=$('textureUse').value==='none';
  const textureFile=geometryOnly?null:($('atlasFile').files[0]||match?.file);
  if(!geometryOnly&&nif?.textures.length===1&&textureFolder&&!textureFile)throw Error(match.message);
  const atlas=await loadDiffuseAtlas(textureFile);
  if(nif&&atlas&&nif.textures.length>1)throw Error('This mesh uses multiple diffuse textures. Import one shape at a time or combine the textures into one atlas first.');
  const mtlText=nif?(nif.textures.length===1?'map_Kd '+nif.textures[0]:''):mtl?await mtl.text():'';

  const textured=!!atlas&&$('textureUse').value==='game';
  const path=$('texturePath').value.trim().replace(/\//g,'\\')||gamePathFromMTL(mtlText);
  const next=parseOBJ(nif?nif.geometry:await obj.text(),obj.name,nif?'Z':$('objAxis').value,mtlText,atlas,{textured,path,height:isNif&&$('singleHeight').value?$('singleHeight').valueAsNumber:undefined});
  next.license=meshLicense();if(!validLicense(next.license))throw Error('Write your terms, or choose a license.');
  const issues=validate(importedPlant(next)).filter(m=>!(textured&&/texture's game path/.test(m)));if(issues.length)throw Error(issues.join(' '));
  const previous=mode;setMode('plant');meshMaterial=0;
  const how=textured?' · texture drawn in game'+(atlas.complex?' (complex grass atlas: its normal map read as Community Shaders reads it)':'')+(validTexturePath(next.params.texture.path)?'.':'. Give its game path in Shape before exporting.'):atlas?' · diffuse atlas baked into vertex colours.':/^\s*map_Kd\s+/im.test(mtlText)?' · only material colours were imported. Select the diffuse atlas for texture colours.':' · choose a material in Shape to edit its colour.';
  if(replaceDesign(next)){showStatus('Imported '+obj.name+how);$('meshForm').reset();$('singleHeightRow').hidden=true;$('nifMatch').textContent='';inspectedFile=null;inspectedNif=null;$('meshDialog').close()}
  else setMode(previous);
 }catch(err){$('meshError').textContent=err.message}
};

$('habitat').onchange=()=>{presetsUI();applyDesign()};
