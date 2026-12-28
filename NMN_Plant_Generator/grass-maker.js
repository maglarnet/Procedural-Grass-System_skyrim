"use strict";
const el=id=>document.getElementById(id);
const element=(tag,text)=>{const node=document.createElement(tag);if(text!==undefined)node.textContent=text;return node};
const fold=s=>s.toLowerCase();
let doc=ruleDocument('[NMN_GrassRules]\r\nNMN_GrassListsGrow=0\r\n'),dirty=false,loading=false;
const landscapeCatalog=[...groundIndex.values()].map(g=>g.key);
let selected={key:resolveGround('LFieldGrass01')[0].key,index:null,density:1,mix:[]};
const library=new Map(),sessionKeys=new Set(landscapeCatalog);
function candidates(){
 const rows=readGrounds(doc),placed=new Set(rows.map(r=>fold(r.key)));
 return rows.concat([...sessionKeys].filter(k=>!placed.has(fold(k))).map(key=>({key,index:null,density:1,mix:[]})));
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
function renderGrounds(){
 const filter=fold(el('filterGround').value.trim()),list=el('grounds'),area=el('groundArea').value,source=el('groundSource').value;
 list.replaceChildren();const groups=new Map();let count=0;
 for(const r of candidates()){
  const info=groundIndex.get(fold(r.key)),group=info?.group||'Custom',name=info?.name||r.key;
  const section=group.startsWith('Shared')?'Shared':(!info||group.startsWith('Other'))?'Custom':'Regional';
  if(area&&area!==group&&area!==section||source&&source!==info?.source||!fold([name,r.key,group].join(' ')).includes(filter))continue;
  if(!groups.has(group))groups.set(group,[]);
  groups.get(group).push({r,name});count++;
 }
 el('groundCount').textContent=count+' entries · '+groundIndex.size+' known textures';
 const rank=g=>g.startsWith('Shared')?0:g==='Custom'||g.startsWith('Other')?2:1;
 for(const group of [...groups.keys()].sort((a,b)=>rank(a)-rank(b)||a.localeCompare(b))){
  const entries=groups.get(group);list.append(element('h3',group+' ('+entries.length+')'));
  for(const {r,name} of entries.sort((a,b)=>a.name.localeCompare(b.name))){
   const b=element('button'),label=element('span',name);
   if(name!==r.key)label.append(element('small',r.key));b.append(label);
   if(r.index!==null)b.append(element('strong',String(r.density)));
   b.setAttribute('aria-pressed',String(fold(r.key)===fold(selected.key)&&r.index===selected.index));
   b.onclick=()=>{selected=r;render()};list.append(b);
  }
 }
}
filters();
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
 const previous=selected.key;expandGrounds(doc);
 selected=candidates().find(r=>fold(r.key)===fold(previous))||candidates()[0];
 filters();resetFilters();render();input.value='';input.disabled=false;
 el('scanNote').textContent=[records+' LTEX records read from '+files.length+' files. Catalog additions last until you close this page.',...warnings].join(' ');
};
function commit(){writeGround(doc,selected);dirty=true;render()}
el('grassUnderPlants').onchange=()=>{dirty=true;updateField()};
function updateField(row=selected){showField(row,library)}
function renderMix(){
 updateField();
 const info=groundIndex.get(fold(selected.key));
 el('selectedGround').textContent=info?.name||selected.key;
 el('groundInfo').textContent=info?info.group+' · '+info.key:'Custom rule · original key retained';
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
 el('mixNote').textContent=selected.mix.length?'Weights set each species’ share of the mix.':'Choose a specimen to add it to this texture.';
}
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
 const message=cards.childElementCount?'':counts[activeKind]?'No matching specimens.':plantTab?'Load your Plants folder to browse plant JSON files.':'Load your GrassLooks folder to browse grass INI files.';
 el('catalogStatus').textContent=[message,reports[activeKind]].filter(Boolean).join('\n');
}
function render(){renderGrounds();renderMix();renderCards()}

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

el('deleteRule').onclick=()=>{if(selected.index===null)return;doc.lines.splice(selected.index,1);sessionKeys.add(selected.key);selected={key:selected.key,index:null,density:1,mix:[]};dirty=true;render()};
el('filterGround').oninput=renderGrounds;el('filterSpecies').oninput=renderCards;
el('newGround').onsubmit=e=>{
 e.preventDefault();let key=el('groundKey').value.trim();
 if(!key||/[?*=;\r\n\[\]]/.test(key)||key.startsWith('#')){el('message').textContent='Use the full EditorID or plugin and FormID.';return}
 const matches=resolveGround(key);
 if(matches.length>1){el('message').textContent='Select the matching plugin in the list.';return}
 key=matches[0]?.key||key;
 resetFilters();
 selected=candidates().find(r=>fold(r.key)===fold(key))||{key,index:null,density:1,mix:[]};
 sessionKeys.add(selected.key);el('groundKey').value='';el('filterGround').value='';if(selected.index===null)commit();else render();
};
el('importRules').onchange=async e=>{
 const file=e.target.files[0];if(!file)return;
 try{
  const data=new Uint8Array(await file.arrayBuffer());const text=new TextDecoder('utf-8',{fatal:true,ignoreBOM:true}).decode(data);
  const next=ruleDocument(text);
  if(!next.lines.some(l=>l.split(';')[0].trim().toLowerCase()===rulesSection))throw Error('Missing [NMN_GrassRules] section.');
  if(dirty&&!confirm('Replace your unexported placement rules?'))return;
  doc=expandGrounds(next);el('grassUnderPlants').checked=readUnderPlants(doc);resetFilters();dirty=false;sessionKeys.clear();landscapeCatalog.forEach(k=>sessionKeys.add(k));
  selected=candidates()[0];el('filterGround').value='';el('message').textContent='Opened '+file.name;render();
 }catch(err){el('message').textContent=err.message}finally{e.target.value=''}
};
el('exportRules').onclick=()=>{
 const invalid=readGrounds(doc).find(r=>r.mix.length&&r.mix.every(m=>m.weight===0));
 if(invalid){el('message').textContent='Give at least one species a positive weight on '+invalid.key;return}
 const url=URL.createObjectURL(new Blob([exportGrounds(explicitRules(doc,el('grassUnderPlants').checked))],{type:'text/plain'}));
 const link=element('a');link.href=url;link.download='GrassRules.ini';link.click();setTimeout(()=>URL.revokeObjectURL(url),2000);
 const custom=readGrounds(doc).filter(r=>!groundIndex.has(fold(r.key))).length;
 dirty=false;el('message').textContent='Exported GrassRules.ini'+(custom?' · '+custom+' custom rules kept their original keys.':'');
};
async function loadFolder(input,kind){
 if(loading)return;loading=true;el('plantsFolder').disabled=el('looksFolder').disabled=true;
 const files=Array.from(input.files).filter(f=>fold(f.name).endsWith(kind==='Plant'?'.json':'.ini'));
 const seen=new Set(),errors=[];let count=0;
 try{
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
    const photo=await specimenPhoto(lod,texture);library.set(key,{id,name,kind,photo,model,settings,texture});seen.add(key);count++;
   }catch(err){errors.push(file.name+' — '+err.message)}
  }
 }finally{loading=false;input.value='';el('plantsFolder').disabled=el('looksFolder').disabled=false}
 reports[kind]=[count+' loaded',...errors].join('\n');
 if(kind===activeKind)el('filterSpecies').value='';
 searches[kind]='';positions[kind]=0;
 selectKind(kind);el('cards').scrollTop=0;renderMix();
}
el('plantsFolder').onchange=e=>loadFolder(e.target,'Plant');el('looksFolder').onchange=e=>loadFolder(e.target,'Grass');
libraryToggle('maker',el('rulesLayout'));
window.addEventListener('beforeunload',e=>{if(dirty){e.preventDefault();e.returnValue=''}});
render();
