"use strict";
(()=>{
 const dialog=$('batchDialog'),form=$('batchForm'),fields=$('batchFields'),status=$('batchStatus');
 const materialUI={foliage:['Seasonal browning',0,1,.01],translucency:['Translucency',0,1,.01],branch:['Branch weight',0,1,.01],flutter:['Flutter weight',0,1,.01]};
 const defaults=blank(),groups={};
 function settings(name,spec,values){
  const inputs={};
  for(const [key,[title,min,max,step]] of Object.entries(spec)){
   const label=document.createElement('label'),input=document.createElement('input');
   label.textContent=title;Object.assign(input,{type:'number',min,max,step,value:values[key],required:true});
   label.append(input);$(name).append(label);inputs[key]=input;
  }
  groups[name]=()=>Object.fromEntries(Object.entries(inputs).map(([k,input])=>[k,input.valueAsNumber]));
 }
 settings('batchMotion',motionUI,{...defaults.motion,stemSway:0});
 settings('batchInstance',instanceUI,{...defaults.instance,scaleMin:1,scaleMax:1});
 settings('batchMaterial',materialUI,{foliage:1,translucency:.5,branch:.45,flutter:.25});
 const batchLicense=licensePicker($('batchLicense'),closedLicense,()=>{},importHint);
 let revision=0,rows=[],busy=false;
 const pause=()=>new Promise(resolve=>setTimeout(resolve,0));
 function allocateId(name,used){
  const base=name.replace(/\.nif$/i,'').toLowerCase().replace(/[^a-z0-9]+/g,'_').replace(/^_|_$/g,'').slice(0,40)||'imported_plant';
  let id=base;
  for(let i=2;used.has(id);i++){const suffix='_'+i;id=base.slice(0,40-suffix.length)+suffix}
  used.add(id);return id;
 }
 function show(row,message){row.label.textContent=row.path+' → '+row.id+'.json · '+message}
 async function scan(){
  const rev=++revision,used=new Set();
  const files=Array.from($('batchNifs').files).filter(f=>/\.nif$/i.test(f.name)).sort((a,b)=>a.webkitRelativePath<b.webkitRelativePath?-1:1);
  const index=indexNifTextures($('batchTextures').files),mode=$('batchUse').value;
  $('batchRows').replaceChildren();$('batchExport').disabled=true;rows=[];let ready=0;
  for(const [i,file] of files.entries()){
   const row={file,id:allocateId(file.name,used),path:file.webkitRelativePath,label:document.createElement('li')};
   try{
    if(file.size>8e6)throw Error('Mesh exceeds 8 MB.');
    const nif=readPlantNIF(await file.arrayBuffer());
    if(mode!=='none'){
     if(nif.textures.length!==1)throw Error(nif.textures.length?'Multiple diffuse paths.':'No diffuse path. Choose Geometry only to import without a texture.');
     row.texturePath=nif.textures[0];row.texture=findNifTexture(index.paths,nifTextureKey(row.texturePath));
     if(!row.texture)throw Error((row.texture===null?'Ambiguous DDS: ':'Missing DDS: ')+row.texturePath);
    }
    row.ready=true;ready++;show(row,'Ready'+(row.texture?' · '+row.texture.name:''));
   }catch(err){show(row,err.message)}
   if(rev!==revision)return;
   rows.push(row);$('batchRows').append(row.label);status.textContent='Checking '+(i+1)+' / '+files.length;
   if(i%8===0)await pause();
   if(rev!==revision)return;
  }
  status.textContent=files.length?ready+' ready · '+(files.length-ready)+' skipped · '+index.count+' DDS indexed':'Choose a folder containing NIF files.';
  $('batchExport').disabled=!ready;
 }
 for(const id of ['batchNifs','batchTextures','batchUse'])$(id).onchange=scan;
 $('batchOpen').onclick=()=>dialog.showModal();$('batchClose').onclick=()=>dialog.close();
 dialog.addEventListener('cancel',e=>{if(busy)e.preventDefault()});
 form.onsubmit=async e=>{
  e.preventDefault();if(busy||$('batchExport').disabled)return;
  const author=$('batchAuthor').value.trim(),license=batchLicense(),instance=groups.batchInstance();
  if(!author){status.textContent='Enter an author name.';return}
  if(!validLicense(license)){status.textContent='Write your terms, or choose a license.';return}
  if(instance.scaleMin>instance.scaleMax){status.textContent='Minimum scale exceeds maximum scale.';return}
  const mode=$('batchUse').value,motion=groups.batchMotion(),materials=groups.batchMaterial(),height=$('batchHeight').valueAsNumber;
  const selected=rows.filter(r=>r.ready),chunks=[];let count=0,lastTexture=null,atlas=null;
  busy=true;fields.disabled=true;$('batchExport').disabled=$('batchClose').disabled=true;
  try{
   const zip=new fflate.Zip((err,chunk)=>{if(err)throw err;chunks.push(chunk)});
   for(const [i,r] of selected.entries()){
    status.textContent='Converting '+(i+1)+' / '+selected.length+' · '+r.file.name;await pause();
    let bytes;
    try{
     if(r.texture&&lastTexture!==r.texture){atlas=await loadDiffuseAtlas(r.texture);lastTexture=r.texture}
     const nif=readPlantNIF(await r.file.arrayBuffer());
     const design=parseOBJ(nif.geometry,r.file.name,'Z','',r.texture?atlas:null,{textured:mode==='game',path:r.texturePath,height:Number.isFinite(height)?height:undefined});
     Object.assign(design,{id:r.id,author,license,motion,instance});
     for(const m of design.params.materials)Object.assign(m,materials);
     if(design.params.texture)design.params.texture.alpha=$('batchAlpha').valueAsNumber;
     const plant=importedPlant(design),errors=validate(plant);if(errors.length)throw Error(errors[0]);
     bytes=fflate.strToU8(JSON.stringify(plant)+'\n');
    }catch(err){show(r,err.message);continue}
    const entry=new fflate.ZipDeflate('SKSE/Plugins/NMN_GrassSystem/Plants/'+r.id+'.json',{level:3});
    zip.add(entry);entry.push(bytes,true);count++;show(r,'Converted');
   }
   zip.end();
   if(count)download(new Blob(chunks,{type:'application/zip'}),'NMN_Batch_Plants.zip');
   status.textContent=count+' exported · '+(rows.length-count)+' skipped.'+(count?'':' No ZIP created.');
  }catch(err){status.textContent='Export failed: '+err.message}
  finally{busy=false;fields.disabled=false;$('batchExport').disabled=$('batchClose').disabled=false}
 };
})();
