"use strict";
let selected=0,editHistory=[],saved='',lastInput=null;
const recipes=[...Object.keys(newSpecimens),'daisy','bluebell','clover','lily','foxglove','rose'];
function remember(key=null){
 if(key&&key===lastInput)return;
 editHistory.push({d:structuredClone(d),selected});if(editHistory.length>40)editHistory.shift();
 lastInput=key;$('undo').disabled=false;
}
function lookup(id){return d.params.parts?.find(n=>n.id===id)}
function selectPart(id){selected=id;lastInput=null;tab='Shape';panel();treeUI()}
function replaceDesign(next,clean=true){
 if(typeof d!=='undefined'&&JSON.stringify(d)!==saved&&saved&&!confirm('Replace the current design? Export first to keep a copy.'))return false;
 d=next;selected=0;editHistory=[];lastInput=null;saved=clean?JSON.stringify(d):'';tab='Shape';applyDesign();return true;
}
function subtree(parts,id){
 const ids=new Set([id]);for(const n of parts)if(ids.has(n.parent))ids.add(n.id);return ids;
}
function treeUI(){
 const root=$('tree');root.replaceChildren();const assembly=mode==='plant'&&d.params.type==='assembly';
 $('assembly').hidden=!assembly;if(!assembly)return;
 const parts=d.params.parts,depth=new Map([[0,0]]),costs=plant?.partRanges?.[0]||[];
 function row(n){
  const id=n?.id||0,b=document.createElement('button');b.className='treeRow';b.style.setProperty('--depth',Math.min(6,depth.get(id)));
  b.setAttribute('aria-pressed',String(id===selected));const text=document.createElement('span');text.textContent=n?n.label:'Plant root';b.append(text);
  const cost=document.createElement('small');cost.textContent=n?[0,1,2].map(l=>(costs[l]?.find(r=>r.id===id)?.count||0)/3).join(' / '):'LOD 0 / 1 / 2';b.append(cost);
  b.onclick=()=>selectPart(id);root.append(b);
 }
 row(null);const visit=id=>{for(const n of parts.filter(n=>n.parent===id)){depth.set(n.id,depth.get(id)+1);row(n);visit(n.id)}};visit(0);
 $('undo').disabled=!editHistory.length;
}
function wireBuilder(){
 for(const [v,title] of Object.entries(partKinds))$('kind').add(new Option(title,v));
 $('newPlant').onclick=()=>mode==='look'?replaceLook(blankLook()):replaceDesign(blank());
 $('addPart').onclick=()=>{if(d.params.parts.length>=48){showStatus('The editor supports 48 part groups per plant.',true);return}
  remember();const node=newPart(d,$('kind').value,selected);selected=node.id;tab='Shape';refresh();panel();if(d.params.parts.length===1)view?.frame()};
 $('undo').onclick=()=>{const last=editHistory.pop();if(last){d=last.d;selected=last.selected;lastInput=null;applyDesign();}};
}
function profileEditor(root,n){
 const canvas=document.createElement('canvas');canvas.className='profile';canvas.width=540;canvas.height=180;canvas.setAttribute('aria-label','Drag the outline handles to shape the leaf or petal.');
 root.append(canvas);const ctx=canvas.getContext('2d'),x=t=>18+504*t,y=w=>90-w*48;
 function paint(){
  ctx.clearRect(0,0,540,180);ctx.strokeStyle='#c4cdbb';ctx.beginPath();ctx.moveTo(x(0),90);ctx.lineTo(x(1),90);ctx.stroke();
  const pts=[[0,0],...n.profile,[1,0],...n.profile.slice().reverse().map(([t,w])=>[t,-w])];
  ctx.beginPath();pts.forEach(([t,w],i)=>i?ctx.lineTo(x(t),y(w)):ctx.moveTo(x(t),y(w)));ctx.closePath();ctx.fillStyle=n.tipColor+'88';ctx.fill();ctx.strokeStyle=n.color;ctx.lineWidth=2;ctx.stroke();
  for(const [t,w] of n.profile){ctx.beginPath();ctx.arc(x(t),y(w),6,0,TAU);ctx.fillStyle='#375239';ctx.fill();ctx.strokeStyle='#fff';ctx.stroke()}
 }
 const coord=e=>{const b=canvas.getBoundingClientRect();return [(e.clientX-b.left)*540/b.width,(e.clientY-b.top)*180/b.height]};
 let drag=-1;canvas.onpointerdown=e=>{const [px,py]=coord(e);let best=27;drag=-1;n.profile.forEach(([t,w],i)=>{const distance=Math.hypot(px-x(t),py-y(w));if(distance<best){best=distance;drag=i}});if(drag>=0){remember();canvas.setPointerCapture(e.pointerId)}};
 canvas.onpointermove=e=>{if(drag<0)return;const [px,py]=coord(e),a=drag?n.profile[drag-1][0]:0,b=drag<2?n.profile[drag+1][0]:1;
  n.profile[drag]=[round(Math.max(a+.02,Math.min(b-.02,(px-18)/504))),round(Math.min(1.5,Math.max(.05,(90-py)/48)))];paint();refresh()};
 canvas.onpointerup=canvas.onpointercancel=()=>{drag=-1};paint();
}
function editParts(root,group,input,range){
 const n=lookup(selected),parts=d.params.parts;
 const note=text=>{const e=document.createElement('p');e.className='note';e.textContent=text;root.append(e)};
 if(!n){
  group('Plant root');note(parts.length?'Select a row in the parts tree or click the specimen in Single view. Add a part here to grow another group from the ground.':'Your plant starts here. Choose Stem / branch or Grass clump in the parts tree, then click Add part.');
  const size=range(d.params,'rootScale',['Whole plant scale (%)',10,400,1]);
  if(d.params.rootScale===undefined){size.value=100;size.nextElementSibling.textContent='100'}
  note('100% restores the original size. Use Frame to fit the result in the viewport.');
  input(d,'name','Plant name','text');input(d,'id','Plant ID','text');input(d,'seed','Design seed','number',[0,4294967295,1]);range(d.params,'variants',['Variants',1,4,1]);return;
 }
 group(partKinds[n.kind]);input(n,'label','Part name','text').maxLength=100;
 const descendants=subtree(parts,n.id),parent=input(n,'parent','Attached to','select',[[0,'Plant root'],...parts.filter(a=>!descendants.has(a.id)).map(a=>[a.id,a.label+' · '+a.id])],true);
 parent.oninput=()=>{remember();n.parent=Number(parent.value);const moved=parts.filter(a=>descendants.has(a.id));d.params.parts=parts.filter(a=>!descendants.has(a.id)).concat(moved);refresh();panel()};
 const arrangement=input(n,'arrangement','Arrangement','select',Object.entries(arrangements));arrangement.addEventListener('change',panel);range(n,'count',['Count per parent',1,32,1]);range(n,'azimuth',['Rotation (°)',0,360,1]);
 if(n.parent&&!['tip','basal'].includes(n.arrangement)){range(n,'start',['Start on parent',0,1,.01]);if(n.arrangement!=='ring')range(n,'end',['End on parent',0,1,.01])}
 group('Dimensions');range(n,'length',['Length',1,150,.5]);range(n,'width',[n.kind==='stem'?'Radius':'Half-width',.1,25,.05]);range(n,'tilt',[n.kind==='grass'?'Outer blade lean (°)':'Lean from parent (°)',0,180,1]);range(n,'curve',['Curve',-30,35,.25]);
 if(n.kind==='spathe'){group('Spathe shape');range(n,'lip',['Raised tip',0,1,.01]);range(n,'overlap',['Edge overlap',0,1,.01]);range(n,'flare',['Mouth flare',0,1,.01]);range(n,'twist',['Twist (°)',-90,90,1])}
 if(n.kind==='grass'){
  const comb=range(n,'comb',['Comb blades (%)',0,100,1]);
  if(n.comb===undefined){comb.value=0;comb.nextElementSibling.textContent='0'}
  comb.title='Align the blades with Rotation while leaving their roots spread across the tuft.';
  range(n,'centerTilt',['Centre lean (°)',0,90,1]);range(n,'tuftRadius',['Tuft radius',0,25,.25]);range(n,'taper',['Blade taper',.25,3,.05])}
 if(n.kind==='head'){
  const toggle=input(n,'plume','Branched plume','checkbox',[],true);
  toggle.oninput=()=>{remember();n.plume=toggle.checked;if(n.plume){n.sprays??=18;n.spikelets??=3;n.spread??=1}refresh();panel()};
  if(n.plume){
   range(n,'sprays',['Side sprays',4,32,1]);range(n,'spread',['Spray spread',.2,2,.05]);
   range(n,'spikelets',['Spikelets per spray',0,6,1]);range(n,'droop',['Plume droop',-1,1,.01]);
  }
 }
 if(n.kind==='flower'){
  const toggle=input(n,'layered','Layered bloom','checkbox',[],true);
  toggle.oninput=()=>{remember();n.layered=toggle.checked;if(n.layered){n.layers??=3;n.wrap??=.65;n.openness??=.6}refresh();panel()};
  if(n.layered){range(n,'layers',['Layers',1,5,1]);range(n,'wrap',['Wrap',0,1,.01]);range(n,'openness',['Openness',0,1,.01])}
  range(n,'petals',[n.layered?'Outer petals':'Petals per head',3,16,1]);if(!n.layered)range(n,'joined',['Joined petal base',0,.95,.01]);range(n,'stalk',['Side stalk length',0,30,.25])}
 if(['leaf','grass','flower'].includes(n.kind)){
  group(n.kind==='flower'?'Petal outline':'Blade outline');profileEditor(root,n);note('Drag the three upper handles. Base is on the left, tip on the right.');
  range(n,'cup',['Cupping',-1,2,.05]);range(n,'droop',['Droop',-1,1,.05]);range(n,'twist',['Twist (°)',-90,90,1]);
 }
 group('Appearance & detail');input(n,'color','Base colour','color');input(n,'tipColor','Tip colour','color');
 const surface=input(n,'surface','Surface','select',[[-1,'Auto · '+surfaceDefs[surfaceForKind[n.kind]].name],...surfaceDefs.map((s,i)=>[i,s.name])],true);
 surface.value=String(Number.isInteger(n.surface)?n.surface:-1);
 surface.oninput=()=>{remember();const x=Number(surface.value);if(x<0)delete n.surface;else n.surface=x;refresh()};
 input(n,'retention','LOD priority','select',[['low','Low'],['normal','Normal'],['high','High · keep more copies']]);
 range(n,'keepMid',['LOD 1 copies',0,32,1]);range(n,'keepFar',['LOD 2 copies',0,32,1]);note('Zero uses priority. A positive value keeps up to that many copies per surviving parent.');
 const actions=document.createElement('div');actions.className='partActions';root.append(actions);
 function button(label,fn){const b=document.createElement('button');b.textContent=label;b.onclick=fn;actions.append(b)}
 button('Reroll part',()=>{remember();n.salt=(n.salt+1)>>>0;refresh()});
 button('Duplicate branch',()=>{if(parts.length+descendants.size>48){showStatus('Duplicating would exceed 48 groups.',true);return}remember();const remap=new Map();for(const a of parts.slice().filter(a=>descendants.has(a.id))){const copy=structuredClone(a);copy.id=d.params.nextId++;copy.parent=remap.get(a.parent)??a.parent;if(a===n){copy.label=(copy.label.slice(0,94)+' copy');selected=copy.id}remap.set(a.id,copy.id);parts.push(copy)}refresh();panel()});
 button('Remove branch',()=>{remember();d.params.parts=parts.filter(a=>!descendants.has(a.id));selected=n.parent;refresh();panel()});
}
