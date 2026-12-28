"use strict";
const surfaceBorder=1/32,surfaceSlots=16;
function surfaceUV(tile,u,v){
 const k=Math.min(surfaceSlots-1,Math.max(0,tile|0)),c=k%4,r=(k-c)/4,s=1-2*surfaceBorder,cl=x=>Math.min(1,Math.max(0,x));
 return [(c+surfaceBorder+cl(u)*s)/4,(r+surfaceBorder+cl(v)*s)/4];
}
const surfaceCommon=[['depth','Relief strength',0,3,.01,1],['tone','Vein colour (− darker, + paler)',-1,1,.01,.25],['shade','Veins block light',0,1,.01,.45]];
const surfaceDefs=[
 {key:'flat',name:'Flat',note:'No detail: imported meshes and old plant files.',aspect:1,params:[]},
 {key:'grass',name:'Grass blade',note:'Grass looks, Grass clump parts and blade leaves. Parallel veins, a midrib crease and fine streaks.',aspect:16,params:[
  ['veins','Veins across',3,25,1,9],['veinRelief','Vein relief',0,1,.01,.45],['veinWidth','Vein width',.1,.8,.01,.4],
  ['keel','Midrib crease',0,1,.01,.6],['streaks','Fine streaks',0,1,.01,.4]],tone:.2,shade:.4},
 {key:'grain',name:'Grain and florets',note:'Seed heads, flower centres and rounded spikes. Staggered domes once round the organ.',aspect:3,params:[
  ['rows','Rows along',3,40,1,12],['columns','Grains round',2,16,1,5],['size','Grain size',.3,1.2,.01,.85],
  ['relief','Grain relief',0,1,.01,.7],['jitter','Irregularity',0,1,.01,.45]],tone:.35,shade:.5},
 {key:'stem',name:'Stem',note:'Stems, stalks and culms. Ribs round the stem and fine fibres along it.',aspect:8,params:[
  ['ribs','Ribs round',0,16,1,6],['ribRelief','Rib relief',0,1,.01,.35],['fibres','Fibres',0,1,.01,.5]],tone:.15,shade:.3},
 {key:'leafNet',name:'Leaf, net veins',note:'Broad leaves: a midrib, paired side veins that curve toward the tip, and a fine net between them.',aspect:2.4,params:[
  ['pairs','Side vein pairs',2,16,1,7],['angle','Vein angle (°)',20,80,1,48],['curve','Curve toward tip',0,2,.01,.5],
  ['midRelief','Midrib relief',0,1,.01,.7],['veinRelief','Side vein relief',0,1,.01,.5],['net','Fine net',0,1,.01,.35],
  ['puff','Puckering',0,1,.01,.25],['alternate','Alternate sides',0,1,.01,.3]],tone:.3,shade:.55},
 {key:'leafParallel',name:'Leaf, parallel veins',note:'Lilies, bluebells, crocus, reeds and cattail leaves: veins along the leaf, meeting at the tip.',aspect:6,params:[
  ['veins','Veins across',3,31,1,13],['veinRelief','Vein relief',0,1,.01,.35],['keel','Midrib crease',0,1,.01,.5],
  ['cross','Cross veinlets',0,1,.01,.3]],tone:.2,shade:.45},
 {key:'petal',name:'Petal',note:'Petals, bells and spathes. Fine veins fanning from the base, a soft velvet and a rippled rim.',aspect:1.6,params:[
  ['veins','Veins',4,40,1,16],['branching','Forking',0,1,.01,.6],['veinRelief','Vein relief',0,1,.01,.3],
  ['velvet','Velvet',0,1,.01,.35],['ruffle','Rim ripple',0,1,.01,.25],['waves','Ripples',1,12,1,5]],tone:-.12,shade:.3}
];
const surfaceForKind={stem:3,leaf:4,flower:6,grass:1,head:2,spathe:6,spadix:2};
function surfaceDefaults(){
 const tiles={};surfaceDefs.forEach((def,i)=>{if(!i)return;const t={};for(const [k,,,,,v] of def.params)t[k]=v;
  t.depth=1;t.tone=def.tone??.25;t.shade=def.shade??.45;tiles[def.key]=t});
 return {format:'NMN_SurfaceAtlas',version:1,size:1024,tiles};
}
function checkSurfaces(s){
 if(s?.format!=='NMN_SurfaceAtlas'||s.version!==1)throw Error('Expected NMN_SurfaceAtlas settings, version 1.');
 if(![256,512,1024,2048,4096].includes(s.size))throw Error('The atlas size must be 256, 512, 1024, 2048 or 4096.');
 const out=surfaceDefaults();out.size=s.size;
 for(const def of surfaceDefs.slice(1)){const t=s.tiles?.[def.key];if(t===undefined)continue;
  for(const [k,label,min,max] of [...def.params,...surfaceCommon]){const x=t[k];if(x===undefined)continue;
   if(!Number.isFinite(x)||x<min||x>max)throw Error(def.name+' / '+label+' must be from '+min+' to '+max+'.');out.tiles[def.key][k]=x}}
 return out;
}

function sHash(x,y,seed){let h=(Math.imul(x|0,0x27d4eb2d)^Math.imul(y|0,0x165667b1)^Math.imul(seed|0,0x9e3779b9))>>>0;
 h=Math.imul(h^(h>>>15),0x85ebca6b);h^=h>>>13;h=Math.imul(h,0xc2b2ae35);return ((h^(h>>>16))>>>0)/4294967296}
function sNoise(x,y,seed,period=0){
 const xi=Math.floor(x),yi=Math.floor(y),fx=x-xi,fy=y-yi,sx=fx*fx*(3-2*fx),sy=fy*fy*(3-2*fy);
 const w=i=>period?((i%period)+period)%period:i,x0=w(xi),x1=w(xi+1);
 const a=sHash(x0,yi,seed),b=sHash(x1,yi,seed),c=sHash(x0,yi+1,seed),d=sHash(x1,yi+1,seed);
 const top=a+(b-a)*sx;return (top+(c+(d-c)*sx-top)*sy)*2-1;
}
function sFbm(x,y,seed,octaves=3,period=0){let s=0,amp=.5,f=1;for(let o=0;o<octaves;o++){s+=amp*sNoise(x*f,y*f,seed+o*101,period*f);amp*=.5;f*=2}return s}
function sCells(x,y,seed,period=0){
 const xi=Math.floor(x),yi=Math.floor(y);let f1=9,f2=9;
 for(let j=-1;j<=1;j++)for(let i=-1;i<=1;i++){
  const cx=xi+i,cy=yi+j,wx=period?((cx%period)+period)%period:cx;
  const d=Math.hypot(cx+sHash(wx,cy,seed)-x,cy+sHash(wx,cy,seed+7)-y);if(d<f1){f2=f1;f1=d}else if(d<f2)f2=d;
 }
 return [f1,f2];
}
const sBump=k=>{k=Math.abs(k);return k>=1?0:(1-k*k)**2};
const sSmooth=(a,b,x)=>{const t=Math.min(1,Math.max(0,(x-a)/(b-a)));return t*t*(3-2*t)};
const surfaceFields={
 grass(u,v,p){
  const x=2*u-1,f=u*p.veins,hw=p.veinWidth*.5/p.veins;
  const vein=sBump(Math.abs(f-Math.round(f))/(p.veinWidth*.5))*(1-.35*v);
  const mid=sBump(x/.09);
  const streak=sFbm(u*90,v*2.2,11,3);
  const h=.65*p.veinRelief*hw*vein-.65*p.keel*.045*mid+.0035*p.streaks*streak;
  return [h,vein*.7+mid*.3+.25*streak*p.streaks,vein*.5+mid*.8];
 },
 grain(u,v,p){
  const rows=p.rows,cols=p.columns,A=surfaceDefs[2].aspect,cw=1/cols,ch=A/rows,rx=cw*.5*p.size,ry=ch*.62*p.size;
  let best=0;
  for(let dr=-1;dr<=1;dr++){
   const r=Math.floor(v*rows)+dr;if(r<0||r>=rows)continue;
   const shift=(r&1)*.5;
   for(let dc=-1;dc<=1;dc++){
    const c=Math.floor(u*cols-shift)+dc,cc=((c%cols)+cols)%cols;
    const jx=(sHash(cc,r,41)-.5)*p.jitter*.35,jy=(sHash(cc,r,43)-.5)*p.jitter*.35,sz=1-p.jitter*.3*sHash(cc,r,47);
    let du=u-(c+.5+shift+jx)/cols;du-=Math.round(du);
    const dv=(v-(r+.5+jy)/rows)*A,d2=(du/(rx*sz))**2+(dv/(ry*sz))**2;
    if(d2<1){const dome=(1-d2)**1.5;if(dome>best)best=dome}
   }
  }
  return [.6*p.relief*Math.min(rx,ry)*best,(best-.45)*.9,best*.8];
 },
 stem(u,v,p){
  const rib=p.ribs?.5+.5*Math.cos(TAU*u*p.ribs):0,fibre=sFbm(u*96,v*3,23,3,96);
  const h=(p.ribs?.65*p.ribRelief*(.5/p.ribs)*.6*rib*rib:0)+.004*p.fibres*fibre;
  return [h,(rib-.5)*.6+.4*fibre*p.fibres,rib*.4];
 },
 leafNet(u,v,p){
  const x=2*u-1,ax=Math.abs(x),A=surfaceDefs[4].aspect,X=ax*.5,Y=v*A;
  const midW=.03*(1-.65*v)+.006,mid=sBump(X/midW)*(1-sSmooth(.92,1,v));
  const angle=p.angle*Math.PI/180,cot=1/Math.tan(angle),spacing=A/(p.pairs+.5);
  const s=(Y-X*cot-p.curve*X*X*2.5)/spacing+(x<0?.5*p.alternate:0);
  const n=Math.round(s),d=Math.abs(s-n)*spacing*Math.sin(angle);
  const secW=.008+.012*(1-ax),fade=(1-sSmooth(.7,1,ax))*sSmooth(0,.05,X-midW*.3)*(n>=0?1:0)*(1-sSmooth(.9,1.02,v));
  const sec=sBump(d/secW)*fade;
  const wx=.35*sFbm(u*6,v*6*A*.5,63,2),wy=.35*sFbm(u*6+5.2,v*6*A*.5+1.3,67,2);
  const [f1,f2]=sCells(u*18+wx,(v*18*A+wy)*.5,61);
  const net=sBump((f2-f1)/.2)*(1-mid)*(1-sec)*(1-sSmooth(.85,1,ax));
  const between=(1-Math.max(mid,sec))*(1-ax)*sSmooth(0,.08,v);
  const h=.65*p.midRelief*midW*mid+.65*p.veinRelief*secW*sec+.0022*p.net*net+.006*p.puff*between*(.6+.4*Math.sin(f1*3));
  const edge=sSmooth(.88,1,ax);
  return [h,mid*.9+sec*.6+net*.15*p.net-edge*.2,mid*.95+sec*.6+net*.2*p.net+edge*.3];
 },
 leafParallel(u,v,p){
  const x=2*u-1,f=u*p.veins,A=surfaceDefs[5].aspect;
  const vein=sBump(Math.abs(f-Math.round(f))/.2)*(1-.3*v)*(Math.round(f)%2?.55:1),mid=sBump(x/.07);
  const g=v*A*10+sNoise(u*p.veins,v*4,71)*1.5,between=Math.abs(f-Math.round(f))>.25?1:0;
  const cross=sBump(Math.abs(g-Math.round(g))/.12)*between*(sHash(Math.floor(f),Math.round(g),73)<.55?1:0);
  const hw=.2/p.veins;
  const h=.65*p.veinRelief*hw*vein-.65*p.keel*.04*mid+.0015*p.cross*cross;
  return [h,vein*.6+mid*.3+cross*.2*p.cross,vein*.5+mid*.7+cross*.2*p.cross];
 },
 petal(u,v,p){
  const wig=.012*sFbm(u*5,v*3,31,2),uu=u+wig;
  const f1=uu*p.veins,prim=sBump(Math.abs(f1-Math.round(f1))/.16)*sSmooth(0,.06,v);
  const f2=uu*p.veins*2+.5,sec=sBump(Math.abs(f2-Math.round(f2))/.2)*sSmooth(.22,.5,v)*p.branching;
  const vein=Math.max(prim,sec*.75)*(1-.55*v);
  const [c1]=sCells(u*46,v*46*surfaceDefs[6].aspect*.6,37),velvet=Math.max(0,1-c1*1.6);
  const rim=sSmooth(.5,1,v),ripple=Math.sin(TAU*p.waves*u+sNoise(u*3,7,39)*1.2)*rim;
  const hw=.16/p.veins;
  const h=.65*p.veinRelief*hw*vein+.0012*p.velvet*velvet+.018*p.ruffle*ripple;
  return [h,vein*(1-.5*v)+.15*p.velvet*(velvet-.5),vein*.7];
 }
};
function surfaceTile(slot,settings,size){
 const out=new Float32Array(size*size*4),def=surfaceDefs[slot];
 if(!def||slot===0){for(let i=0;i<out.length;i+=4){out[i]=128/255;out[i+1]=128/255;out[i+2]=128/255;out[i+3]=1}return out}
 const p=settings.tiles[def.key],field=surfaceFields[def.key],span=1-2*surfaceBorder,h=new Float32Array(size*size),tone=new Float32Array(size*size),block=new Float32Array(size*size);
 const coord=i=>Math.min(1,Math.max(0,((i+.5)/size-surfaceBorder)/span));
 for(let j=0;j<size;j++){const v=coord(j);for(let i=0;i<size;i++){const r=field(coord(i),v,p),k=j*size+i;h[k]=r[0];tone[k]=r[1];block[k]=r[2]}}
 const step=1/(size*span),aspect=def.aspect,cl=x=>Math.min(1,Math.max(-1,x));
 for(let j=0;j<size;j++)for(let i=0;i<size;i++){
  const k=j*size+i,l=j*size+Math.max(0,i-1),r=j*size+Math.min(size-1,i+1),d=Math.max(0,j-1)*size+i,up=Math.min(size-1,j+1)*size+i;
  const su=-(h[r]-h[l])/(step*(Math.min(size-1,i+1)-Math.max(0,i-1)))*p.depth;
  const sv=-(h[up]-h[d])/(step*(Math.min(size-1,j+1)-Math.max(0,j-1))*aspect)*p.depth;
  out[k*4]=(128+127*cl(su))/255;out[k*4+1]=(128+127*cl(sv))/255;
  out[k*4+2]=Math.min(255,128+128*cl(p.tone*Math.min(1,Math.max(-1,tone[k]))*.6))/255;
  out[k*4+3]=1-Math.min(1,Math.max(0,p.shade*block[k]));
 }
 return out;
}
function surfaceMips(tile,size){
 const levels=[tile];let s=size;
 while(s>4){const n=s/2,src=levels[levels.length-1],dst=new Float32Array(n*n*4);
  for(let j=0;j<n;j++)for(let i=0;i<n;i++)for(let c=0;c<4;c++){const a=((2*j)*s+2*i)*4+c,b=((2*j+1)*s+2*i)*4+c;dst[(j*n+i)*4+c]=(src[a]+src[a+4]+src[b]+src[b+4])*.25}
  levels.push(dst);s=n}
 return levels;
}
function buildSurfaceAtlas(settings,previous=null,changed=-1){
 const size=settings.size,tile=size/4,cache=new Map();
 for(let slot=0;slot<surfaceSlots;slot++){
  const reuse=previous&&previous.size===size&&slot!==changed?previous.cache.get(slot):null;
  cache.set(slot,reuse||surfaceMips(surfaceTile(slot,settings,tile),tile).map(f=>{const b=new Uint8Array(f.length);for(let i=0;i<f.length;i++)b[i]=Math.round(Math.min(1,Math.max(0,f[i]))*255);return b}));
 }
 const levels=[];
 for(let m=0,t=tile;t>=4;m++,t/=2){
  const s=t*4,data=new Uint8Array(s*s*4);
  for(let slot=0;slot<surfaceSlots;slot++){
   const src=cache.get(slot)[m],ox=(slot%4)*t,oy=Math.floor(slot/4)*t;
   for(let j=0;j<t;j++)data.set(src.subarray(j*t*4,(j+1)*t*4),((oy+j)*s+ox)*4);
  }
  levels.push(data);
 }
 return {size,levels,cache};
}
function surfaceDDS(atlas){
 const bytes=atlas.levels.reduce((n,l)=>n+l.length,0),buffer=new ArrayBuffer(128+bytes),d=new DataView(buffer);
 const u=(o,v)=>d.setUint32(o,v>>>0,true);
 u(0,0x20534444);u(4,124);u(8,0x1|0x2|0x4|0x8|0x1000|0x20000);u(12,atlas.size);u(16,atlas.size);u(20,atlas.size*4);u(28,atlas.levels.length);
 u(76,32);u(80,0x40|0x1);u(88,32);u(92,0x000000ff);u(96,0x0000ff00);u(100,0x00ff0000);u(104,0xff000000);u(108,0x1000|0x400000|0x8);
 let o=128;for(const l of atlas.levels){new Uint8Array(buffer,o,l.length).set(l);o+=l.length}
 return buffer;
}
function paintSurfaceTile(canvas,slot,atlas,colour='#5d8a3c',frontOnly=false){
 const levels=atlas.cache.get(slot),tile=atlas.size/4,mip=Math.min(levels.length-1,Math.max(0,Math.round(Math.log2(tile/128)))),src=levels[mip],t=tile>>mip;
 const w=frontOnly?t:t*2;canvas.width=w;canvas.height=t;const ctx=canvas.getContext('2d'),img=ctx.createImageData(w,t),base=rgb(colour).map(c=>c**2.2);
 const l=unit([-.55,-.55,.63]);
 for(let j=0;j<t;j++)for(let i=0;i<t;i++){
  const a=(j*t+i)*4,sx=(src[a]-128)/127,sy=(src[a+1]-128)/127,n=unit([sx*1.5,sy*1.5,1]),lit=Math.max(0,dot(n,l)),f=src[a+2]/128;
  const front=base.map(c=>Math.min(1,c*f*(.25+.9*lit))**(1/2.2)),back=base.map(c=>Math.min(1,c*c*f*src[a+3]/255*3.2+.03*c)**(1/2.2));
  for(const [x,col] of frontOnly?[[i,front]]:[[i,front],[i+t,back]]){const b=(j*w+x)*4;img.data[b]=col[0]*255;img.data[b+1]=col[1]*255;img.data[b+2]=col[2]*255;img.data[b+3]=255}
 }
 ctx.putImageData(img,0,0);
}
const surfacePreviewColour={grass:'#6a8f3a',grain:'#c9a050',stem:'#5f7f45',leafNet:'#4f7a3a',leafParallel:'#5a8a45',petal:'#d88aa0'};
