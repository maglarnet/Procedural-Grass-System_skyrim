"use strict";
const closedLicense='All rights reserved',ownTerms='own',maxTerms=200;
const licenseList=[
 [closedLicense,closedLicense+' (closed)','You keep every right. Nobody may reuse, change or share this plant without asking you.'],
 ['CC0-1.0','CC0-1.0','Anyone may use, change and share it, without credit.'],
 ['CC-BY-4.0','CC-BY-4.0','Anyone may use, change and share it if they credit you.'],
 ['CC-BY-SA-4.0','CC-BY-SA-4.0','Anyone may use, change and share it if they credit you and put this license on their version.'],
 ['GPL-3.0-only','GPL-3.0-only','Anyone may use, change and share it if their version stays under the GPL.'],
 ['MIT','MIT','Anyone may use, change and share it if they keep your license notice.'],
 ['Apache-2.0','Apache-2.0','Anyone may use, change and share it if they keep your license notice.'],
 [ownTerms,'Your own terms…','Write what others may do, such as: Ask me on Nexus before you use this.']];
const openLicenses=new Set(licenseList.map(([id])=>id).filter(id=>id!==closedLicense&&id!==ownTerms));
const validLicense=text=>typeof text==='string'&&text.length<=maxTerms&&text.trim()===text&&text.length>0&&!/[\x00-\x1f\x7f]/.test(text);
function licensePicker(select,value,changed=()=>{},hint=''){
 const row=select.closest('label'),known=licenseList.some(([id])=>id===value&&id!==ownTerms);
 for(const [id,label] of licenseList){const on=id===(known?value:ownTerms);select.add(new Option(label,id,on,on))}
 const terms=document.createElement('label'),field=document.createElement('input'),note=document.createElement('p'),text=document.createElement('span');
 terms.className=row.className;text.textContent='Your terms';field.type='text';field.maxLength=maxTerms;field.dataset.key='licenseTerms';field.defaultValue=known?'':value;
 terms.append(text,' ',field);note.className='note';row.after(terms,note);
 const read=()=>select.value===ownTerms?field.value.trim():select.value;
 const sync=()=>{
  const own=select.value===ownTerms;terms.hidden=!own;terms.style.display=own?'':'none';field.required=own;
  note.textContent=(licenseList.find(([id])=>id===select.value)?.[2]||'')+hint;
 };
 select.oninput=()=>{sync();changed(read(),select);if(select.value===ownTerms)field.focus()};
 field.oninput=()=>changed(read(),field);
 select.form?.addEventListener('reset',()=>setTimeout(sync));
 sync();return read;
}
