"use strict";
const rulesSection='[nmn_grassrules]';
function ruleDocument(text){
 const newline=text.includes('\r\n')?'\r\n':'\n';
 return {newline,lines:text.replace(/^\uFEFF/, '').split(/\r?\n/)};
}
function readRule(value){
 const match=value.trim().match(/^([\d.]+)(?:\s*:\s*(.+))?$/);
 if(!match||!Number.isFinite(+match[1]))return null;
 const mix=[];
 for(const entry of match[2]?.split(',')||[]){
  const text=entry.trim(),m=text.match(/^(.+?)\s+([\d.]+)$/);
  if(!text||m&&!Number.isFinite(+m[2]))return null;
  mix.push(m?{id:m[1],weight:+m[2]}:{id:text,weight:1});
 }
 return {density:+match[1],mix};
}
const ruleText=row=>row.key+' = '+row.density+(row.mix.length?' : '+row.mix.map(m=>m.id+' '+m.weight).join(', '):'');
function readGrounds(doc){
 let section=null;
 const rows=[];
 doc.lines.forEach((line,index)=>{
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('[')){section=doc.area?.mesh?(isMeshRules(raw)?'mesh':null):raw.toLowerCase()===rulesSection?'':doc.area&&namesRegion(raw,doc.area)?'area':null;return}
  if(section===null||!raw||raw.startsWith('#'))return;
  const eq=raw.indexOf('=');
  if(eq<1)return;
  const key=raw.slice(0,eq).trim(),rule=readRule(raw.slice(eq+1));
  if(/^nmn_/i.test(key)||!rule||rule.density>1||section==='mesh'&&key.includes('|'))return;
  rows.push({index,section,key,...rule});
 });
 return rows;
}
function writeGround(doc,row){
 const value=ruleText(row);
 if(row.index!==null){
  const old=doc.lines[row.index],comment=old.match(/\s*;.*$/);
  doc.lines[row.index]=(old.match(/^\s*/)||[''])[0]+value+(comment?comment[0]:'');
 }else{
  const mesh=row.section==='mesh';
  const wider=mesh&&readGrounds(doc).find(r=>namesTexture(r.key,row.key));
  if(wider){doc.lines.splice(wider.index,0,value);row.index=wider.index;return}
  let i=doc.lines.findIndex(l=>{const raw=l.split(';')[0].trim();return mesh?isMeshRules(raw):row.section?namesRegion(raw,doc.area):raw.toLowerCase()===rulesSection});
  if(i<0){doc.lines.push(mesh?'[NMN_MeshRules]':row.section?'[NMN_Area:'+doc.area.region+']':'[NMN_GrassRules]');i=doc.lines.length-1}
  i++;while(i<doc.lines.length&&!/^\s*\[/.test(doc.lines[i]))i++;
  while(i>0&&doc.lines[i-1].trim()==='')i--;
  doc.lines.splice(i,0,value);row.index=i;
 }
}

function expandGrounds(doc){
 if(doc.area?.mesh)return doc;
 for(const r of readGrounds(doc).reverse()){
  const items=resolveGround(r.key);if(!items.length)continue;
  const line=doc.lines[r.index],rhs=line.slice(line.indexOf('=')+1).trimStart();
  doc.lines.splice(r.index,1,...items.map(g=>g.key+' = '+rhs));
  const above=doc.lines[r.index-1]?.trim();
  if(items.some(g=>above===';"'+g.name+'"'))doc.lines.splice(r.index-1,1);
 }
 return doc;
}
function exportGrounds(doc){
 const out=expandGrounds({...doc,lines:doc.lines.slice()});
 for(const r of readGrounds(out).reverse()){
  if(r.mix.some(m=>!m.weight))writeGround(out,{...r,mix:r.mix.filter(m=>m.weight)});
  const g=groundIndex.get(r.key.toLowerCase());
  if(g)out.lines.splice(r.index,0,';"'+g.name+'"');
 }
 return out.lines.join(doc.newline);
}
function speciesIn(doc){
 const ids=new Map();
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim(),eq=raw.indexOf('=');
  if(eq<1||raw.startsWith('[')||raw.startsWith('#')||/^nmn_/i.test(raw))continue;
  for(const m of readRule(raw.slice(eq+1))?.mix||[])if(m.weight)ids.set(m.id.toLowerCase(),m.id);
 }
 return [...ids.values()];
}

function readFlag(doc,key,fallback){
 let active=false,value=fallback;
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('['))active=raw.toLowerCase()===rulesSection;
  const flag=active&&raw.match(/^(\w+)\s*=\s*([01])$/);
  if(flag&&flag[1].toLowerCase()===key.toLowerCase())value=flag[2]==='1';
 }
 return value;
}
const readUnderPlants=doc=>readFlag(doc,'NMN_GrassUnderPlants',true);
const listsGrow=doc=>readFlag(doc,'NMN_GrassListsGrow',true);
function explicitRules(doc,under=true){
 const value=k=>/^NMN_GrassUnderPlants$/i.test(k)&&under?'1':'0';
 const lines=doc.lines.slice(),missing=new Set(['NMN_GrassListsGrow','NMN_GrassUnderPlants']);
 let active=false,section=-1;
 lines.forEach((line,i)=>{
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('[')){
   active=raw.toLowerCase()===rulesSection;
   if(active&&section===-1)section=i;
   return;
  }
  if(!active)return;
  const match=line.match(/^(\s*(NMN_GrassListsGrow|NMN_GrassUnderPlants)\s*=\s*)[^;]*?(\s*(?:;.*)?)$/i);
  if(match){
   lines[i]=match[1]+value(match[2])+match[3];
   for(const k of missing)if(k.toLowerCase()===match[2].toLowerCase())missing.delete(k);
  }
 });
 if(section>=0)lines.splice(section+1,0,...[...missing].map(k=>k+'='+value(k)));
 return {...doc,lines};
}
const fileText=work=>exportGrounds(work.area?{...work.doc,area:work.area}:explicitRules(work.doc,work.under));
