"use strict";
const el=id=>document.getElementById(id);
const element=(tag,text)=>{const node=document.createElement(tag);if(text!==undefined)node.textContent=text;return node};
const fold=s=>s.toLowerCase();
const some=(n,one)=>n+' '+one+(n===1?'':'s');
const say=text=>{el('message').textContent=text};
let loading=false;
const landscapeCatalog=[...groundIndex.values()].map(g=>g.key);
const library=new Map(),sessionKeys=new Set(landscapeCatalog);

const works=new Map(),names=new Map();
let lastName='My grass';
function workFor(area,season){
 const id=placeId(area)+'|'+season;
 if(!works.has(id))works.set(id,{area,season,doc:area?newStyle(area):ruleDocument('[NMN_GrassRules]\r\nNMN_GrassListsGrow=0\r\n'),under:true,dirty:false,key:null});
 return works.get(id);
}
const placeName=area=>area?.name||'';
const isWhole=area=>!area||!!area.whole;
const nameOf=area=>names.get(placeName(area))??(isWhole(area)?'':lastName);
const hasRules=work=>readGrounds(work.doc).length>0||!!work.area?.whole&&work.dirty;
let work=workFor(null,'');
let selected=freshRow(resolveGround('LFieldGrass01')[0].key);
function freshRow(key){
 if(work.area?.mesh)return {key,index:null,section:'mesh',density:1,mix:[]};
 const own=!work.area||ownerOf(groundIndex.get(fold(key))?.name||key)===work.area;
 return {key,index:null,section:own?'':'area',density:1,mix:[]};
}
function candidates(){
 const rows=readGrounds(work.doc);
 if(work.area?.mesh){
  const own=rows.filter(r=>!isWild(r.key)),wild=rows.filter(r=>isWild(r.key));
  return rows.concat(meshList(work.area).filter(i=>!own.some(r=>namesTexture(r.key,i.key))).map(i=>({...freshRow(i.key),by:wild.find(r=>namesTexture(r.key,i.key))})));
 }
 const placed=new Set(rows.map(r=>fold(r.key)));
 return rows.concat([...sessionKeys].filter(k=>!placed.has(fold(k))).map(freshRow));
}
function filters(){
 const all=[...groundIndex.values()];
 for(const [id,title,values] of [['groundArea','All areas',['Shared','Regional','Custom',...new Set(all.map(g=>g.group).sort())]],['groundSource','All plugins',[...new Set(all.map(g=>g.source))]]]){
  const select=el(id),last=select.value;select.replaceChildren(new Option(title,''));
  for(const name of values)select.add(new Option(name,name));
  select.value=values.includes(last)?last:'';select.onchange=renderGrounds;
 }
}
function resetFilters(){for(const id of ['filterGround','groundArea','groundSource'])el(id).value=''}

const shareOf=name=>work.area?.mesh?meshIndex.has(meshFile(name+'.dds'))?shareIn(work.area,meshInfo(name+'.dds')):0:work.area?.ground[name]||0;
const percent=share=>(share<1?share:Math.round(share))+'%';
const areaGroups={
 own:{title:()=>"This area's own ground",note:'A mix here grows wherever this ground is painted.'},
 shared:{title:()=>'Shared ground',note:'A mix here grows in this area only.'},
 other:{title:()=>"Other areas' ground found here",note:'A mix here grows in this area only.'},
 everywhere:{title:()=>'Set for every area',note:'These rules change ground other areas use too.'},
 rest:{title:()=>'All other ground',note:'Little or none of it lies in this area. A mix here grows in this area only.'}
};
function areaGroup(row,name){
 if(work.area.mesh){
  const info=meshInfo(row.key),group=meshGroup(work.area,info);
  return work.area.city&&row.index===null&&!info.custom&&!row.by&&shareOf(name)<commonGround?'rest':group;
 }
 const owner=ownerOf(name);
 if(owner===work.area&&!row.section)return 'own';
 if(row.index!==null&&!row.section)return 'everywhere';
 if(row.index===null&&shareOf(name)<commonGround)return 'rest';
 return owner&&owner!==work.area?'other':'shared';
}
const groupText=group=>work.area?.mesh?meshGroupText(work.area,group):[areaGroups[group].title(),areaGroups[group].note];
function groundGroups(){
 const mesh=work.area?.mesh,groups=new Map((mesh?[...work.area.city?['own','shared']:Object.keys(meshKinds),customMeshes,'rest']:work.area?Object.keys(areaGroups):[]).map(k=>[k,[]]));
 for(const row of candidates()){
  const info=mesh?isWild(row.key)?undefined:meshInfo(row.key):groundIndex.get(fold(row.key)),name=info?.name||row.key,group=work.area?areaGroup(row,name):info?.group||'Custom';
  if(!groups.has(group))groups.set(group,[]);
  groups.get(group).push({row,name,info});
 }
 for(const list of groups.values())list.sort((a,b)=>shareOf(b.name)-shareOf(a.name)||(mesh?(a.row.index===null)-(b.row.index===null):a.name.localeCompare(b.name)));
 return groups;
}
function renderGrounds(){
 const filter=fold(el('filterGround').value.trim()),list=el('grounds'),area=el('groundArea').value,source=el('groundSource').value;
 const groups=groundGroups();let count=0;
 list.replaceChildren();
 const rank=g=>g.startsWith('Shared')?0:g==='Custom'||g.startsWith('Other')?2:1;
 const order=work.area?[...groups.keys()]:[...groups.keys()].sort((a,b)=>rank(a)-rank(b)||a.localeCompare(b));
 for(const group of order){
  const section=group.startsWith('Shared')?'Shared':group==='Custom'||group.startsWith('Other')?'Custom':'Regional';
  if(!work.area&&area&&area!==group&&area!==section||work.area&&group==='rest'&&!el('moreGround').checked&&!filter)continue;
  const [title,about]=work.area?groupText(group):[group];
  const entries=groups.get(group).filter(e=>fold([e.name,e.row.key,work.area?.mesh?[title,e.info?.model,e.info?.folder].join(' '):work.area?'':group].join(' ')).includes(filter)&&(work.area||!source||source===e.info?.source));
  if(!entries.length)continue;
  count+=entries.length;
  list.append(element('h3',title+' ('+entries.length+')'));
  if(about){const note=element('p',about);note.className='note';list.append(note)}
  for(const {row,name,info} of entries){
   const b=element('button'),label=element('span',name),share=shareOf(name);
   if(work.area?.mesh)label.append(element('small',row.by?'As '+row.by.key:[share?percent(share)+' of the city':'',info?.ground?'as '+info.ground:info?.model&&'on '+info.model].filter(Boolean).join(' · ')||'Your own rule'));
   else if(work.area)label.append(element('small',share?percent(share)+' of the area':'None of it lies here'));
   else if(name!==row.key)label.append(element('small',row.key));
   b.append(label);
   const rule=row.index!==null?row:row.by;
   if(rule)b.append(element('strong',rule.density?String(rule.density):'bare'));
   b.setAttribute('aria-pressed',String(fold(row.key)===fold(selected.key)&&row.index===selected.index));
   b.onclick=()=>{selected=row;render()};list.append(b);
  }
 }
 if(work.area?.mesh){
  const rules=readGrounds(work.doc),covered=work.area.city?meshList(work.area).filter(i=>rules.some(r=>namesTexture(r.key,i.key))).reduce((sum,i)=>sum+shareIn(work.area,i),0):0;
  el('groundCount').textContent=!rules.length?'No rules yet. The most common textures are first in each group.':work.area.city?'Your rules cover '+Math.min(100,Math.round(covered))+'% of what shows from above in '+work.area.name+'.':some(rules.length,'rule')+' · '+count+' textures';
 }else if(work.area){
  const mixed=new Set(readGrounds(work.doc).map(r=>groundIndex.get(fold(r.key))?.name));
  const covered=[...mixed].reduce((sum,name)=>sum+shareOf(name),0);
  el('groundCount').textContent=mixed.size?'Your rules cover '+Math.min(100,Math.round(covered))+'% of the area.':'No rules yet. The most common ground is first in each group.';
 }else el('groundCount').textContent=count+' entries · '+groundIndex.size+' known textures';
}
filters();
el('moreGround').onchange=renderGrounds;
el('scanGrounds').onchange=async e=>{
 const input=e.target,files=[...input.files];input.disabled=true;
 let records=0;const warnings=[];
 for(const file of files){
  try{const rows=await scanLandscapes(file);
   for(const [name,key] of rows){
    const old=groundIndex.get(fold(key));
    if(old)sessionKeys.delete(old.key);
    registerGround(name,key);sessionKeys.add(key);
   }
   records+=rows.length;
  }catch(err){warnings.push(file.name+' · '+err.message)}
 }
 landscapeCatalog.splice(0,landscapeCatalog.length,...[...groundIndex.values()].map(g=>g.key));
 for(const w of works.values())expandGrounds(w.doc);
 filters();resetFilters();select(selected.key);render();input.value='';input.disabled=false;
 el('scanNote').textContent=[records+' LTEX records read from '+files.length+' files. Catalog additions last until you close this page.',...warnings].join(' ');
};
el('meshLog').onchange=async e=>{
 const file=e.target.files[0];if(!file)return;
 try{
  const found=readMeshLog(await file.text());let added=0;
  for(const [path,model] of found)if(registerMesh(path,model))added++;
  select(selected.key);render();
  say(found.length?'The log lists '+some(found.length,'mesh texture')+', '+added+' of them new. They are under "'+customMeshes+'".'
   :'No mesh textures in '+file.name+'. Set NMN_MeshRulesLog=1 in the grass mod\'s mesh file, visit the place in the game, then choose NMN_GrassSystem.log.');
 }catch(err){say(err.message)}finally{e.target.value=''}
};
function select(key){
 const groups=[...groundGroups().values()].flat();
 selected=(key&&groups.find(e=>fold(e.row.key)===fold(key))||groups[0]).row;
}
function commit(){writeGround(work.doc,selected);work.dirty=true;render()}

function go(area,season){
 work.key=selected.key;work=workFor(area,season);
 el('grassUnderPlants').checked=area?workFor(null,'').under:work.under;
 el('moreGround').checked=false;resetFilters();select(work.key||(area?null:resolveGround('LFieldGrass01')[0].key));say('');render();
}
el('season').append(new Option('All year',''),...grassSeasons.map(s=>new Option(s,s)));
el('season').onchange=e=>go(work.area,e.target.value);
const opened={presets:[],meshes:[],styles:[]};
const seasonal=(name,season)=>name+(season?' ('+season+')':'');
function starts(){
 const list=[],area=work.area,year=work.season&&works.get(placeId(area)+'|');
 const copy=doc=>({...doc,lines:doc.lines.slice()});
 if(year&&hasRules(year))list.push({label:'The all-year rules, as they are now',make:()=>({doc:copy(year.doc),under:year.under,name:nameOf(area)})});
 if(area?.mesh){
  const whole=opened.meshes.map(p=>({...p,label:seasonal(p.name||'MeshRules',p.season),doc:()=>({...ruleDocument(p.text),area:wholeMeshes})}));
  for(const p of opened.presets)if(!opened.meshes.some(m=>fold(m.name)===fold(p.name))&&ruleDocument(p.text).lines.some(isMeshRules))
   whole.push({...p,label:seasonal(p.name||'GrassRules',p.season),doc:()=>meshPart(ruleDocument(p.text))});
  if(!area.whole){
   for(const w of works.values())if(w.area?.whole&&readGrounds(w.doc).length)
    list.push({label:area.name+' in '+seasonal(nameOf(null)||'your whole grass mod',w.season)+', as it is now',make:()=>({doc:cutMeshes(w.doc,area),name:nameOf(null)||undefined})});
   for(const s of opened.styles)if(s.area===area)list.push({label:seasonal(s.name,s.season),make:()=>({doc:{...ruleDocument(s.text),area},name:s.name})});
  }
  for(const p of whole)list.push(area.whole?{label:p.label,make:()=>({doc:p.doc(),name:p.name})}:{label:area.name+' in '+p.label,make:()=>({doc:cutMeshes(p.doc(),area),name:p.name||undefined})});
  return list;
 }
 if(area)for(const w of works.values())if(!w.area&&hasRules(w))
  list.push({label:area.name+' in '+(nameOf(null)||'your whole grass mod')+(w.season?' ('+w.season+')':'')+', as it is now',make:()=>({...cutArea(w.doc,area),name:nameOf(null)||undefined})});
 for(const s of opened.styles)if(s.area===area)list.push({label:s.name+(s.season?' ('+s.season+')':''),make:()=>({doc:asStyle(ruleDocument(s.text),area),name:s.name})});
 for(const p of opened.presets)list.push({label:(area?area.name+' in ':'')+(p.name||'GrassRules')+(p.season?' ('+p.season+')':''),
  make:()=>{const whole=ruleDocument(p.text);return area?{...cutArea(whole,area),name:p.name||undefined}:{doc:expandGrounds(whole),under:readUnderPlants(whole),name:p.name}}});
 return list;
}
const asStyle=(doc,area)=>{doc.area=area;return expandGrounds(doc)};
const where=w=>seasonal(w.area?.whole?'the whole grass mod\'s meshes':w.area?.name||'the whole grass mod',w.season);
function start({doc,under,unread,name},text){
 if(work.dirty&&hasRules(work)&&!confirm('Replace your unexported rules for '+where(work)+'?'))return false;
 work.doc=doc;work.dirty=false;
 if(under!==undefined){work.under=under;el('grassUnderPlants').checked=under}
 if(name!==undefined)names.set(placeName(work.area),name);
 resetFilters();select(null);render();
 const everywhere=work.area&&!work.area.mesh?groundGroups().get('everywhere').length:0;
 say([text,unread?some(unread,'rule')+' for ground named by its texture file could not be placed and stayed out.':'',everywhere?'See Set for every area in the list: '+some(everywhere,'rule')+' there would change ground in other areas too.':''].filter(Boolean).join(' '));
 return true;
}
el('startFrom').onchange=e=>{
 const pick=starts()[e.target.value];e.target.value='';
 if(pick)start(pick.make(),'Started '+where(work)+' from '+pick.label+'.');
};
function renderPlaces(){
 const used=new Set([...works.values()].filter(hasRules).map(w=>placeId(w.area)));
 for(const [box,list] of [['places',[null,...grassAreas]],['meshPlaces',meshPlaces]])el(box).replaceChildren(...list.map(area=>{
  const name=placeId(area),b=element('button',placeName(area)||'Whole grass mod');
  b.type='button';b.setAttribute('aria-pressed',String(area===work.area));
  if(used.has(name)){b.className='hasRules';b.title='Has rules'}
  b.onclick=()=>{if(area!==work.area)go(area,work.season)};
  return b;
 }));
 el('season').value=work.season;
 const list=starts(),box=el('startFrom');
 box.replaceChildren(new Option('Start from…',''),...list.map((s,i)=>new Option(s.label,i)));box.hidden=!list.length;
 const mesh=work.area?.mesh;
 el('placeNote').textContent=mesh?work.area.whole?'The meshes of a whole grass mod: roofs, cliffs, ruins and everything inside the walled cities. They are saved as a file of their own beside its ground rules.'
   :(work.area.city?'A style for '+work.area.name+', inside the walls, where the ground is made of meshes.':'A style for roofs, cliffs, ruins, logs and other objects all over the world.')+' Players pick it in the game under Which grass grows → '+work.area.name+', over any grass mod. Textures without a rule grow as their grass mod has them.'
  :work.area?'A style for '+work.area.what+'. Players pick it in the game under Which grass grows → '+work.area.name+', over any grass mod. Ground without a rule grows as their grass mod has it.'
  :'Rules for the whole world. Only ground with a rule grows grass. Pick an area to make a style for that area alone.';
 el('groundTitle').textContent=mesh?'Textures · '+(work.area.name||'All meshes'):work.area?'Ground · '+work.area.name:'Landscape textures';
 el('wholeFilters').hidden=el('underBox').hidden=!!work.area;
 el('moreGroundLabel').hidden=mesh?!work.area.city:!work.area;el('spread').hidden=!work.area||mesh;
 el('moreGroundLabel').lastChild.data=mesh?' Show small and rare textures':' Show every landscape texture';
 el('scanBox').hidden=!!mesh;el('meshLogBox').hidden=!mesh;el('meshSettings').hidden=!work.area?.whole;
 el('groundKey').placeholder=mesh?'Texture file, such as Thatch0?.dds':'Full EditorID or plugin|FormID';
 if(work.area?.whole)renderMeshSettings();
 el('densityNote').textContent=(mesh?'0 keeps this texture bare on every mesh. ':'0 leaves the ground bare. ')+'1 uses full density. '+(mesh?work.area.whole?'Textures without a rule grow nothing, unless they are ground textures too.':'Textures without a rule grow as the grass mod has them.':work.area?'Ground without a rule grows as the grass mod has it.':'Only assigned rules grow grass.');
}
el('grassUnderPlants').onchange=e=>{work.under=e.target.checked;work.dirty=true;updateField()};
function updateField(row=selected){showField(row,library)}
function renderMix(){
 updateField();
 const mesh=work.area?.mesh,info=mesh?isWild(selected.key)?undefined:meshInfo(selected.key):groundIndex.get(fold(selected.key)),name=info?.name||selected.key,area=work.area;
 el('selectedGround').textContent=name;
 const about=info?info.group+' · '+info.key:'Custom rule · original key retained',group=area&&areaGroup(selected,name);
 if(mesh)el('groundInfo').textContent=[shareOf(name)?percent(shareOf(name))+' of what shows from above in '+area.name:'',area.city&&group!=='rest'?groupText(group)[1].replace(/\.$/,''):'',
  info?.model?'For example on '+info.model+'.nif':'',info?.ground?'Without a rule it grows what the ground '+info.ground+' grows':'',info?.folder?info.folder+'\\'+info.key:selected.key].filter(Boolean).join(' · ');
 else el('groundInfo').textContent=area?[shareOf(name)?percent(shareOf(name))+' of the area':'',areaGroups[group].note,info?.key].filter(Boolean).join(' · '):about;
 el('keepToArea').hidden=group!=='everywhere';
 if(area)el('keepToArea').textContent='Use this rule in '+area.name+' only';
 el('density').value=selected.density;
 el('deleteRule').disabled=selected.index===null;
 const mix=el('mix');mix.replaceChildren();
 const total=selected.mix.reduce((s,m)=>s+m.weight,0);
 for(const [i,m] of selected.mix.entries()){
  const row=element('div'),asset=library.get(fold(m.id)),label=element('span',asset?.name||m.id);
  if(!asset||asset.name!==m.id)label.append(element('small',asset?m.id:'Outside loaded library'));
  const input=element('input');input.type='number';input.min='0';input.step='any';input.value=m.weight;input.setAttribute('aria-label','Weight for '+m.id);
  input.oninput=()=>{if(input.value&&input.checkValidity())updateField({...selected,mix:selected.mix.map((item,j)=>j===i?{...item,weight:+input.value}:item)})};
  input.onchange=()=>{if(!input.value||!input.checkValidity()){input.value=m.weight;return}m.weight=Number(input.value);commit()};
  const remove=element('button','×');remove.setAttribute('aria-label','Remove '+m.id);remove.onclick=()=>{selected.mix.splice(i,1);commit()};
  row.append(label,input,element('small',(total?100*m.weight/total:0).toFixed(0)+'%'),remove);mix.append(row);
 }
 el('mixNote').textContent=selected.mix.length?'Weights set each species’ share of the mix.':selected.index===null&&selected.by?'This texture grows as the rule '+selected.by.key+' says. Choose a specimen to give it a mix of its own.':area&&!area.whole&&selected.index===null?'This '+(mesh?'texture':'ground')+' grows as the grass mod has it. Choose a specimen to change it.':'Choose a specimen to add it to this texture.';
 el('spreadApply').disabled=selected.index===null;
 if(area&&!mesh){
  const box=el('spreadTo'),last=box.value;
  box.replaceChildren(new Option("all of this area's own ground",'own'),new Option('all shared ground listed','shared'),new Option('both','both'));
  box.value=last||'own';
 }
}
el('keepToArea').onclick=()=>{
 work.doc.lines.splice(selected.index,1);selected={...selected,index:null,section:'area'};commit();
};
el('spreadApply').onclick=()=>{
 const to=el('spreadTo').value,groups=groundGroups(),{density,mix}=selected,key=selected.key;
 const listed=['own','shared'].filter(g=>to===g||to==='both').flatMap(g=>groups.get(g)).filter(e=>fold(e.row.key)!==fold(key));
 const targets=listed.filter(e=>!/path/i.test(e.name)).map(e=>({key:e.row.key,section:e.row.section}));
 const rows=()=>readGrounds(work.doc),same=(r,t)=>fold(r.key)===fold(t.key)&&r.section===t.section;
 const replaced=targets.filter(t=>rows().some(r=>same(r,t)&&ruleText({...r,key:''})!==ruleText({key:'',density,mix}))).length;
 if(replaced&&!confirm('This replaces the rules of '+some(replaced,'other texture')+'. Go on?'))return;
 for(const t of targets)writeGround(work.doc,{key:t.key,section:t.section,index:rows().find(r=>same(r,t))?.index??null,density,mix:mix.map(m=>({...m}))});
 work.dirty=true;select(key);render();say('Used this mix on '+some(targets.length,'more texture')+'.'+(targets.length<listed.length?' Paths were left as they are.':''));
};
const specimenTabs={Plant:el('plantsTab'),Grass:el('grassTab')};
const searches={Plant:'',Grass:''},reports={Plant:'',Grass:''},positions={Plant:0,Grass:0};
let activeKind='Plant';
function selectKind(kind){
 searches[activeKind]=el('filterSpecies').value;
 positions[activeKind]=el('cards').scrollTop;
 activeKind=kind;
 el('filterSpecies').value=searches[kind];
 renderCards();
 el('cards').scrollTop=positions[kind];
}
for(const [kind,button] of Object.entries(specimenTabs)){
 button.onclick=()=>selectKind(kind);
 button.onkeydown=e=>{
  if(!['ArrowLeft','ArrowRight','Home','End'].includes(e.key))return;
  e.preventDefault();
  const next=e.key==='Home'?'Plant':e.key==='End'?'Grass':kind==='Plant'?'Grass':'Plant';
  selectKind(next);specimenTabs[next].focus();
 };
}
function renderCards(){
 const counts={Plant:0,Grass:0};
 for(const a of library.values())counts[a.kind]++;
 for(const [kind,button] of Object.entries(specimenTabs)){
  button.textContent=(kind==='Plant'?'Plants':'Grass')+' ('+counts[kind]+')';
  button.setAttribute('aria-selected',String(kind===activeKind));button.tabIndex=kind===activeKind?0:-1;
 }
 el('speciesPanel').setAttribute('aria-labelledby',specimenTabs[activeKind].id);
 const plantTab=activeKind==='Plant';
 el('filterSpecies').placeholder=plantTab?'Find a plant…':'Find grass…';
 el('filterSpecies').setAttribute('aria-label',plantTab?'Search plants':'Search grass');
 const filter=fold(el('filterSpecies').value),cards=el('cards');cards.replaceChildren();
 for(const a of [...library.values()].sort((a,b)=>a.name.localeCompare(b.name))){
  if(a.kind!==activeKind||!fold(a.name+' '+a.id).includes(filter))continue;
  const added=selected.mix.some(m=>fold(m.id)===fold(a.id)),b=element('button'),img=element('img');img.src=a.photo;img.alt='';
  b.title=a.id;b.disabled=added;b.append(img,element('strong',a.name),element('small',added?'Added':a.kind+' · Add'));
  b.onclick=()=>{selected.mix.push({id:a.id,weight:1});commit()};cards.append(b);
 }
 const message=cards.childElementCount?'':counts[activeKind]?'No matching specimens.':plantTab?'Open your grass mod folder, or load a Plants folder, to browse plant JSON files.':'Open your grass mod folder, or load a GrassLooks folder, to browse grass INI files.';
 el('catalogStatus').textContent=[message,reports[activeKind]].filter(Boolean).join('\n');
}
function render(){renderPlaces();renderGrounds();renderMix();renderCards()}

function stepDensity(direction){
 const input=el('density');
 const current=input.value&&input.checkValidity()?input.valueAsNumber:selected.density;
 const next=Math.max(0,Math.min(1,Number((current+direction*.1).toFixed(12))));
 input.value=next;
 if(selected.density!==next){selected.density=next;commit()}
}
el('densityUp').onclick=()=>stepDensity(1);
el('densityDown').onclick=()=>stepDensity(-1);
el('density').onkeydown=e=>{
 if(e.key==='ArrowDown'||e.key==='ArrowUp'){
  e.preventDefault();stepDensity(e.key==='ArrowDown'?-1:1);
 }
};
el('density').oninput=e=>{if(e.target.value&&e.target.checkValidity())updateField({...selected,density:+e.target.value})};
el('density').onchange=e=>{if(!e.target.value||!e.target.checkValidity()){renderMix();return}selected.density=Number(e.target.value);commit()};

el('deleteRule').onclick=()=>{if(selected.index===null)return;work.doc.lines.splice(selected.index,1);if(!work.area?.mesh)sessionKeys.add(selected.key);work.dirty=true;select(selected.key);render()};
el('filterGround').oninput=renderGrounds;el('filterSpecies').oninput=renderCards;
el('newGround').onsubmit=e=>{
 e.preventDefault();let key=el('groundKey').value.trim();
 if(work.area?.mesh){
  if(!/[*?]$|\.dds$/i.test(key))key+='.dds';
  if(/[|=;:\r\n\[\]]/.test(key)||key.startsWith('#')||/^[*?.]*$/.test(key)){say('Use a texture\'s file name, such as Roof01.dds. * and ? stand for any characters.');return}
  if(!isWild(key))registerMesh(key);
  resetFilters();el('groundKey').value='';
  selected=candidates().find(r=>fold(r.key)===fold(key)||!isWild(key)&&!isWild(r.key)&&namesTexture(r.key,key))||freshRow(key);
  if(selected.index===null&&isWild(key))commit();else render();
  return;
 }
 if(!key||/[?*=;\r\n\[\]]/.test(key)||key.startsWith('#')){say('Use the full EditorID or plugin and FormID.');return}
 const matches=resolveGround(key);
 if(matches.length>1){say('Select the matching plugin in the list.');return}
 key=matches[0]?.key||key;
 resetFilters();
 selected=candidates().find(r=>fold(r.key)===fold(key))||freshRow(key);
 sessionKeys.add(selected.key);el('groundKey').value='';el('filterGround').value='';if(selected.index===null)commit();else render();
};
el('importRules').onchange=async e=>{
 const file=e.target.files[0];if(!file)return;
 try{
  const data=new Uint8Array(await file.arrayBuffer());const text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);
  const doc=ruleDocument(text),{name,season,meshes}=fileParts(file.name);
  const ground=doc.lines.some(l=>{const raw=l.split(';',1)[0].trim().toLowerCase();return raw===rulesSection||raw.startsWith('[nmn_area')});
  if(doc.lines.some(isMeshRules)&&(!ground||work.area?.mesh)){
   const place=meshes||ground&&work.area.whole?wholeMeshes:work.area?.mesh&&!work.area.whole?work.area:meshPlaceOf(doc),part=ground?meshPart(doc):{...doc,area:wholeMeshes};
   if(meshes&&work.area?.mesh&&!work.area.whole){start({doc:cutMeshes(part,work.area),name:name||undefined},'Took '+work.area.name+' from '+file.name+'.');return}
   if(work.area!==place||work.season!==season)go(place,season);
   start(place.whole?{doc:{...part,area:place},name}:ground?{doc:cutMeshes(part,place),name:name||undefined}:{doc:{...doc,area:place},name},(ground?'Took '+where(work)+' from ':'Opened ')+file.name+'.');
   return;
  }
  const area=styleArea(doc);
  if(!area&&!doc.lines.some(l=>l.split(';')[0].trim().toLowerCase()===rulesSection))throw Error('Missing [NMN_GrassRules] or [NMN_MeshRules] section.');
  if(work.area?.mesh&&!area)go(null,season);
  if(area){
   if(work.area!==area||work.season!==season)go(area,season);
   start({doc:asStyle(doc,area),name},'Opened '+file.name+', a style for '+area.name+'.');
  }else if(work.area)start({...cutArea(doc,work.area),name:name||undefined},'Took '+work.area.name+' from '+file.name+'. The other areas in it are not opened.');
  else{
   if(work.season!==season)go(null,season);
   start({doc:expandGrounds(doc),under:readUnderPlants(doc),name},'Opened '+file.name+'.');
  }
 }catch(err){say(err.message)}finally{e.target.value=''}
};
async function loadSpecies(files,kind){
 const seen=new Set(),errors=[];let count=0;
 for(const file of files){
  try{
   let id,name,lod,texture,model,settings;
   const text=await file.text();
   if(kind==='Plant'){
    const p=JSON.parse(text.replace(/^\uFEFF/,'')),issues=validate(p);
    if(issues.length)throw Error(issues[0]);model=p;id=p.id;name=p.name||id;lod=p.variants[0].lods[0];texture=p.version===3?p.generator?.params?.texture:null;
   }else{
    id=file.name.slice(0,-4);if(!validLookName(id))throw Error('Unsupported grass look name.');
    const look=parseLookIni(text,id),issues=validateLook(look);if(issues.length)throw Error(issues[0]);
    settings=look;name=id;lod=lookClump(look,0x5bd1e995,0);
   }
   const key=fold(id);
   if(seen.has(key)||library.has(key)&&library.get(key).kind!==kind)throw Error('Duplicate species identifier '+id);
   const photo=await specimenPhoto(lod,texture);library.set(key,{id,name,kind,photo,model,settings,texture,file});seen.add(key);count++;
  }catch(err){errors.push(file.name+' — '+err.message)}
 }
 reports[kind]=[count+' loaded',...errors].join('\n');
 if(kind===activeKind)el('filterSpecies').value='';
 searches[kind]='';positions[kind]=0;
 return count;
}
const isSpecies=(file,kind)=>fold(file.name).endsWith(kind==='Plant'?'.json':'.ini');
async function reading(input,read){
 if(loading)return;loading=true;
 const inputs=['modFolder','plantsFolder','looksFolder'].map(el);inputs.forEach(i=>i.disabled=true);
 try{await read([...input.files])}catch(err){say(err.message)}finally{loading=false;input.value='';inputs.forEach(i=>i.disabled=false)}
}
const loadFolder=(input,kind)=>reading(input,async files=>{
 await loadSpecies(files.filter(f=>isSpecies(f,kind)),kind);
 selectKind(kind);el('cards').scrollTop=0;renderMix();
});
el('plantsFolder').onchange=e=>loadFolder(e.target,'Plant');el('looksFolder').onchange=e=>loadFolder(e.target,'Grass');
function modFiles(files){
 const list=files.map(file=>({file,path:(file.webkitRelativePath||file.name).split('/')}));let root=null;
 for(const {path} of list){
  const at=path.findIndex((part,i)=>i<path.length-1&&/^(plants|grasslooks|areas)$/i.test(part));
  if(at<0&&!/(^|_)(grass|mesh)rules(\.\w+)?\.ini$/i.test(path.at(-1)))continue;
  const folder=path.slice(0,at<0?-1:at),mods=fold(folder.at(-1)||'')==='nmn_grasssystem';
  if(!root||mods&&!root.mods||mods===root.mods&&folder.length<root.folder.length)root={folder,mods};
 }
 if(!root)return null;
 const start=root.folder.join('/'),inside=list.filter(({path})=>path.slice(0,root.folder.length).join('/')===start).map(({file,path})=>({file,path:path.slice(root.folder.length)}));
 const under=(folder,depth)=>inside.filter(({path})=>path.length===depth&&fold(path[0])===folder);
 return {plants:under('plants',2).map(f=>f.file),looks:under('grasslooks',2).map(f=>f.file),styles:under('areas',3).filter(f=>/\.ini$/i.test(f.path[2])),
  presets:inside.filter(({path})=>path.length===1&&/(^|_)grassrules(\.\w+)?\.ini$/i.test(path[0])).map(f=>f.file),
  meshes:inside.filter(({path})=>path.length===1&&/(^|_)meshrules(\.\w+)?\.ini$/i.test(path[0])).map(f=>f.file)};
}
el('modFolder').onchange=e=>reading(e.target,async files=>{
 const mod=modFiles(files);
 if(!mod)throw Error('No Plants, GrassLooks or Areas folder and no GrassRules.ini in there. Choose SKSE\\Plugins\\NMN_GrassSystem in your grass mod.');
 say('Reading '+(mod.plants.length+mod.looks.length)+' plants and grasses…');
 const plants=await loadSpecies(mod.plants.filter(f=>isSpecies(f,'Plant')),'Plant'),looks=await loadSpecies(mod.looks.filter(f=>isSpecies(f,'Grass')),'Grass');
 opened.presets=await Promise.all(mod.presets.map(async f=>({...fileParts(f.name),text:await f.text()})));
 opened.meshes=await Promise.all(mod.meshes.map(async f=>({...fileParts(f.name),text:await f.text()})));
 const unknown=new Set();opened.styles=[];
 for(const {file,path} of mod.styles){
  const text=await file.text();let area=areaNamed(path[1]);
  if(!area&&validLookName(path[1])&&meshPart(ruleDocument(text))&&!ruleDocument(text).lines.some(l=>/^\s*\[nmn_(grassrules|area)/i.test(l))){area={name:path[1],mesh:true};meshPlaces.push(area)}
  if(area)opened.styles.push({area,...fileParts(file.name),text});else unknown.add(path[1]);
 }
 const byName=(a,b)=>a.name.localeCompare(b.name)||a.season.localeCompare(b.season);for(const list of [opened.presets,opened.meshes,opened.styles])list.sort(byName);
 render();
 say('Read '+plants+' plants, '+looks+' grass looks, '+some(opened.presets.length,'grass mod')+', '+some(opened.meshes.length,'mesh file')+' and '+some(opened.styles.length,'style')+' for areas, cities and meshes.'+(opened.presets.length+opened.meshes.length+opened.styles.length?' Open one with Start from.':'')
  +(unknown.size?' This page has no area named '+[...unknown].join(', ')+'.':''));
});
const meshSettings=[['meshFollow','NMN_MeshesFollowGround',1],['meshCity','NMN_CityMeshesOnly',1],['meshLogOn','NMN_MeshRulesLog',0],['meshSlope','NMN_MeshMaxSlope',45],['meshEdge','NMN_MeshEdgeFalloffUnits',48]];
function renderMeshSettings(){
 for(const [id,key,usual] of meshSettings){const value=readSetting(work.doc,key,usual),input=el(id);if(input.type==='checkbox')input.checked=value!==0;else input.value=value}
 el('meshBare').value=blacklistLines(work.doc).map(([,raw])=>raw).join('\n');
}
function meshSettingChanged(change){change();work.dirty=true;select(selected.key);render()}
for(const [id,key] of meshSettings)el(id).onchange=e=>{
 if(e.target.type==='checkbox')meshSettingChanged(()=>writeSetting(work.doc,key,e.target.checked?1:0));
 else if(!e.target.value||!e.target.checkValidity())renderMeshSettings();
 else meshSettingChanged(()=>writeSetting(work.doc,key,+e.target.value));
};
el('meshBare').onchange=e=>meshSettingChanged(()=>writeBlacklist(work.doc,e.target.value.split('\n').map(l=>l.split(';',1)[0].trim()).filter(l=>l&&!l.startsWith('#')&&!l.startsWith('[')&&!l.includes('='))));
libraryToggle('maker',el('rulesLayout'));
window.addEventListener('beforeunload',e=>{if([...works.values()].some(w=>w.dirty)){e.preventDefault();e.returnValue=''}});
select(selected.key);render();
