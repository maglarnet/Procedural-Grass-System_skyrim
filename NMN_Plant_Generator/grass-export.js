"use strict";
const shippedSpecies=new Set(('Autumn,Curly,Default,DryStalks,Lawn,Meadow,Reeds,Sedge,Steppe,Storybook,Wheat,'
 +'copper_lily,field_poppy,flowering_fescue,garden_rose,lady_fern,marsh_cattail,marsh_reed,meadow_buttercup,meadow_daisy,purple_foxglove,red_calla_lily,violet_crocus,white_clover,woodland_bluebell').toLowerCase().split(','));
function asShipped(look){
 const name=Object.keys(lookPresets).find(n=>fold(n)===fold(look.name)),preset=presetLook(name);
 const tufts=v=>v.ownTufts&&v.NMN_TuftHeight?v.NMN_TuftHeight+' '+v.NMN_TuftUnits:'';
 return tufts(look)===tufts(preset)&&lookKeys.every(([k])=>tuftKeys.includes(k)||Math.abs(look[k]-preset[k])<1e-4)
  &&lookColours.every(([k])=>[1,3,5].every(i=>Math.abs(parseInt(look[k].slice(i,i+2),16)-parseInt(preset[k].slice(i,i+2),16))<=1));
}
const exporting=new Map();
const ticked=()=>[...exporting].filter(([,on])=>on).map(([w])=>w);
const pathOf=w=>rulesPath(w.area,nameOf(w.area).trim(),w.season);
function exportPlan(list,pack){
 const files=list.map(w=>({path:pathOf(w),text:()=>fileText(w)})),notes=[],ids=new Map();
 for(const w of list)for(const id of speciesIn(w.doc))ids.set(fold(id),id);
 const missing=[],shipped=[],changed=[],ask=[],textures=new Set();
 for(const [key,id] of [...ids].sort((a,b)=>a[0].localeCompare(b[0]))){
  const asset=library.get(key);
  if(shippedSpecies.has(key)){shipped.push(id);if(asset?.settings&&!asShipped(asset.settings))changed.push(id);continue}
  if(!asset){missing.push(id);continue}
  if(asset.model?.texture)textures.add(asset.model.texture.diffuse);
  const {license,author}=asset.model||{};
  if(pack&&license&&!openLicenses.has(license))ask.push(id+(author?' by '+author:'')+(license===closedLicense?'':' ('+license.slice(0,maxTerms)+')'));
  if(pack)files.push({path:modFolder+(asset.kind==='Plant'?'Plants/':'GrassLooks/')+asset.file.name,file:asset.file});
 }
 if(shipped.length)notes.push('Not packed, since they come with NMN Grass System: '+shipped.join(', ')+'.');
 if(changed.length)notes.push('Yours differ from the ones that come with NMN Grass System, and players see the original: '+changed.join(', ')+'. To keep your version, save it under a new name in the Plant Generator and use that.');
 if(missing.length)notes.push((pack?'Could not be packed, since they are not in the library: ':'Not in the library: ')+missing.join(', ')+'. Open the folder that has them, or players need to have them already.');
 if(ask.length)notes.push('Not free to share. Unless they are yours, ask the author first: '+ask.join(', ')+'.');
 if(textures.size)notes.push('Some plants use a texture from another mod. Players need it installed: '+[...textures].sort().join(', ')+'.');
 const same=list.filter(w=>(w.area?.whole?opened.meshes:w.area?opened.styles.filter(s=>s.area===w.area):opened.presets).some(s=>s.season===w.season&&fold(s.name)===fold(nameOf(w.area).trim())));
 if(same.length)notes.push('Takes the place of a file in the grass mod you opened: '+same.map(w=>pathOf(w).slice(modFolder.length).replaceAll('/','\\')).join(', ')+'. Give it another name to have both.');
 const ground=list.filter(w=>!w.area),meshes=list.filter(w=>w.area?.whole),mod=nameOf(null).trim(),meshName=(mod?mod+'_':'')+'MeshRules.ini';
 if(ground.length&&!meshes.length&&opened.meshes.some(m=>fold(m.name)===fold(mod)))
  notes.push(meshName+' in the grass mod you opened is not in this zip. To pack it, choose Meshes → Whole grass mod, take it in Start from, and tick it here.');
 if(ground.some(w=>w.doc.lines.some(isMeshRules))&&(meshes.length||opened.meshes.some(m=>fold(m.name)===fold(mod))))
  notes.push('The mesh rules inside '+pathOf(ground[0]).split('/').pop()+' are not used any more, since '+meshName+' takes their place.');
 if(meshes.length&&mod&&!ground.length)notes.push(meshName+' belongs to the grass mod '+mod+', so players need '+mod+'_GrassRules.ini too.');
 if(meshes.length&&!mod)notes.push('MeshRules.ini without a name serves every grass mod that brings no mesh rules. Give it your grass mod\'s name to keep it to that one.');
 for(const w of list)if(w.season&&!list.some(o=>o.area===w.area&&!o.season&&nameOf(o.area)===nameOf(w.area)))
  notes.push(where(w)+' has no all-year file in this zip. In the other seasons the game finds none unless you have already installed one with the same name.');
 return {files,notes};
}
function exportProblem(list){
 if(!list.length)return exporting.size?'Tick what to export.':'There are no rules yet. Give a ground texture a plant or a grass first.';
 for(const w of list){
  const name=nameOf(w.area).trim();
  if(!isWhole(w.area)&&!name)return 'Give the '+w.area.name+' style a name.';
  if(name&&!validLookName(name))return 'Use up to 64 letters, digits, spaces, - or _ in the name "'+name+'".';
  const zero=readGrounds(w.doc).find(r=>r.mix.length&&r.mix.every(m=>!m.weight));
  if(zero)return 'Give at least one species a weight above 0 on '+(groundIndex.get(fold(zero.key))?.name||zero.key)+' in '+where(w)+'.';
 }
 return '';
}
function renderFiles(){
 const list=ticked(),problem=exportProblem(list),plan=exportPlan(list,el('exportPack').checked);
 el('exportFiles').replaceChildren(...plan.files.map(f=>element('li',f.path.replaceAll('/','\\'))));
 el('exportNotes').textContent=plan.notes.join('\n');
 el('exportDone').textContent=problem;el('exportDone').className=problem?'error':'';
 el('exportZip').disabled=!!problem;el('exportIni').disabled=!!problem||list.length!==1;
}
function renderRows(){
 const rows=[...exporting.keys()].map(w=>{
  const row=element('div'),tick=element('input'),label=element('label'),name=element('input');
  tick.type='checkbox';tick.checked=exporting.get(w);tick.onchange=()=>{exporting.set(w,tick.checked);renderFiles()};
  label.append(tick,' '+seasonal(w.area?.whole?'Whole grass mod, meshes':w.area?w.area.name:'Whole grass mod',w.season));
  name.value=nameOf(w.area);name.maxLength=64;name.dataset.place=placeName(w.area);
  const whole=isWhole(w.area);name.placeholder=whole?'Grass mod name':'Style name';name.setAttribute('aria-label',whole?'Name of the grass mod':'Name of the '+w.area.name+' style');
  name.oninput=()=>{
   names.set(placeName(w.area),name.value);if(name.value)lastName=name.value;
   for(const other of el('exportRows').querySelectorAll('input[data-place]'))if(other!==name&&other.dataset.place===name.dataset.place)other.value=name.value;
   renderFiles();
  };
  row.append(label,name);return row;
 });
 el('exportRows').replaceChildren(...rows);
}
el('exportOpen').onclick=()=>{
 exporting.clear();
 for(const w of works.values())if(hasRules(w)){exporting.set(w,w===work||w.dirty);if(!names.has(placeName(w.area)))names.set(placeName(w.area),nameOf(w.area))}
 renderRows();renderFiles();el('exportDialog').showModal();
};
el('exportPack').onchange=renderFiles;
el('exportClose').onclick=()=>el('exportDialog').close();
function saveFile(data,type,name){
 const url=URL.createObjectURL(new Blob([data],{type})),link=element('a');
 link.href=url;link.download=name;link.click();setTimeout(()=>URL.revokeObjectURL(url),2000);
}
function howToPick(list){
 const steps=[...new Set(list.map(w=>!isWhole(w.area)?w.area.name+' → '+nameOf(w.area).trim():nameOf(null).trim()?'Grass mod → '+nameOf(null).trim():'Grass mod → None (GrassRules.ini)'))];
 return 'In the game open NMN Grass System → Which grass grows, then pick '+steps.join(', ')+'.';
}
async function modZip(list,pack){
 const entries={};
 for(const f of exportPlan(list,pack).files){
  try{entries[f.path]=f.file?new Uint8Array(await f.file.arrayBuffer()):fflate.strToU8(f.text())}
  catch{throw Error(f.path.split('/').pop()+' changed or moved since it was loaded. Open its folder again.')}
 }
 return fflate.zipSync(entries,{level:3});
}
el('exportZip').onclick=async()=>{
 const list=ticked(),labels=[...new Set(list.map(w=>nameOf(w.area).trim()||'GrassRules'))],areas=[...new Set(list.map(w=>placeName(w.area)))];
 el('exportZip').disabled=true;
 try{
  const zip=await modZip(list,el('exportPack').checked);
  const name=(labels.length>1?'Grass styles':labels[0]+(areas.length===1&&areas[0]?' - '+areas[0]:''))+'.zip';
  saveFile(zip,'application/zip',name);
  for(const w of list)w.dirty=false;
  el('exportDone').className='';el('exportDone').textContent='Saved '+name+'. Install it with your mod manager. '+howToPick(list);
 }catch(err){el('exportDone').className='error';el('exportDone').textContent=err.message}
 finally{el('exportZip').disabled=false}
};
el('exportIni').onclick=()=>{
 const [w]=ticked(),path=pathOf(w);
 saveFile(fileText(w),'text/plain',path.split('/').pop());w.dirty=false;
 el('exportDone').className='';el('exportDone').textContent='Saved '+path.split('/').pop()+'. Put it in Data\\'+path.split('/').slice(0,-1).join('\\')+'. '+howToPick([w]);
};
