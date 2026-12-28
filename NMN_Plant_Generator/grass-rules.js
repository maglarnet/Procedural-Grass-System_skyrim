"use strict";
const rulesSection='[nmn_grassrules]';
function ruleDocument(text){
 const newline=text.includes('\r\n')?'\r\n':'\n';
 return {newline,lines:text.replace(/^\uFEFF/, '').split(/\r?\n/)};
}
function readGrounds(doc){
 let active=false;
 const rows=[];
 doc.lines.forEach((line,index)=>{
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('[')){active=raw.toLowerCase()===rulesSection;return}
  if(!active||!raw||raw.startsWith('#'))return;
  const eq=raw.indexOf('=');
  if(eq<1)return;
  const key=raw.slice(0,eq).trim();
  if(['nmn_grassruleslog','nmn_grasslistsgrow','nmn_mixpatchunits','nmn_mixscatter','nmn_grassunderplants'].includes(key.toLowerCase()))return;
  const match=raw.slice(eq+1).trim().match(/^([\d.]+)(?:\s*:\s*(.+))?$/);
  if(!match||!Number.isFinite(+match[1])||+match[1]>1)return;
  const mix=[];
  for(const entry of match[2]?.split(',')||[]){
   const m=entry.trim().match(/^(.+?)\s+([\d.]+)$/);
   if(!m||!Number.isFinite(+m[2]))return;
   mix.push({id:m[1],weight:+m[2]});
  }
  rows.push({index,key,density:+match[1],mix});
 });
 return rows;
}
function writeGround(doc,row){
 const value=row.key+' = '+row.density+(row.mix.length?' : '+row.mix.map(m=>m.id+' '+m.weight).join(', '):'');
 if(row.index!==null){
  const old=doc.lines[row.index],comment=old.match(/\s*;.*$/);
  doc.lines[row.index]=(old.match(/^\s*/)||[''])[0]+value+(comment?comment[0]:'');
 }else{
  let i=doc.lines.findIndex(l=>l.split(';')[0].trim().toLowerCase()===rulesSection);
  if(i<0){doc.lines.push('[NMN_GrassRules]');i=doc.lines.length-1}
  i++;while(i<doc.lines.length&&!/^\s*\[/.test(doc.lines[i]))i++;
  while(i>0&&doc.lines[i-1].trim()==='')i--;
  doc.lines.splice(i,0,value);row.index=i;
 }
}

function expandGrounds(doc){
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
 const out=expandGrounds({lines:doc.lines.slice(),newline:doc.newline});
 for(const r of readGrounds(out).reverse()){
  const g=groundIndex.get(r.key.toLowerCase());
  if(g)out.lines.splice(r.index,0,';"'+g.name+'"');
 }
 return out.lines.join(doc.newline);
}

function readUnderPlants(doc){
 let active=false,enabled=true;
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('['))active=raw.toLowerCase()===rulesSection;
  const flag=active&&raw.match(/^NMN_GrassUnderPlants\s*=\s*([01])$/i);
  if(flag)enabled=flag[1]==='1';
 }
 return enabled;
}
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
