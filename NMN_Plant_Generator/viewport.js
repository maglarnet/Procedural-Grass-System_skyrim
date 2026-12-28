"use strict";
const fieldSide=48,fieldDistance=span=>Math.min(900,span*37.5);
function viewport(canvas,onFrame,onPick){
 const gl=canvas.getContext('webgl2',{antialias:true,alpha:false});if(!gl)throw Error('The preview requires WebGL 2. Enable graphics acceleration in your browser.');
 const vert=`#version 300 es
 precision highp float;
 layout(location=0) in vec3 pos;layout(location=1) in vec3 norm;layout(location=2) in vec3 color;
 layout(location=3) in vec4 weights;layout(location=4) in float foliage;
 layout(location=5) in vec4 copy;layout(location=6) in vec4 variation;layout(location=7) in vec3 surf;
 uniform vec3 eye,forward,right,up;uniform float aspect,height,time,wind,press,heading,mode;
 uniform vec4 motion;uniform float foldLimit,windScale,pressSquash;
 out vec3 world,normal,albedo;out float trans;out vec2 organ;flat out float tile;
 vec3 rot(vec3 v,vec3 axis,float a){return v*cos(a)+cross(axis,v)*sin(a)+axis*dot(axis,v)*(1.-cos(a));}
 float knee(float x,float a,float b){float o=max(x-a,0.);return min(x,a)+(b-a)*o/(o+b-a);}
 vec2 stemAngle(vec2 w,vec2 pr,float span,float lim,float u){vec2 a=w*(u*(.35+.65*u))+pr*smoothstep(0.,span,u);float l=length(a);return a*(min(l,lim)/max(l,1e-6));}
 vec3 stemTangent(vec2 a){float l=length(a);return vec3(a*(sin(l)/max(l,1e-6)),cos(l));}
 vec3 hueShift(vec3 c,float shift){
 float hi=max(max(c.r,c.g),c.b),lo=min(min(c.r,c.g),c.b),d=hi-lo;if(d<.00001)return c;
 float h=c.r==hi?(c.g-c.b)/d:(c.g==hi?2.+(c.b-c.r)/d:4.+(c.r-c.g)/d);
 vec3 wave=abs(fract(h/6.+shift+vec3(0.,2./3.,1./3.))*6.-3.);
 return lo+d*clamp(wave-1.,0.,1.);}
 void main(){
 vec3 p=pos,n=norm,c=color;
 if(mode<.5){
 float scale=copy.w;
 p=scale*rot(p,vec3(0,0,1),copy.z);n=rot(n,vec3(0,0,1),copy.z);
 vec3 tiltAxis=vec3(cos(variation.x),sin(variation.x),0);
 p=rot(p,tiltAxis,variation.y);n=rot(n,tiltAxis,variation.y);
 vec2 d=wind>0.?vec2(cos(heading),sin(heading)):vec2(1,0);
 float squash=press*pressSquash;
 float bend=1.6*wind*windScale*(1.-squash),W=min(1.,bend/1.3);
 p+=n*motion.z*scale*weights.z*W*sin(6.2831853*(motion.w*time+weights.w));
 float s=motion.y*scale*weights.y*W*sin(6.2831853*(.35*motion.w*time+weights.w));
 p+=vec3(d*s,.3*s);
 float H=max(height*scale,.001),f=pressSquash>0.?0.:press*foldLimit,span=.35;
 vec2 wv=d*knee(2.553*bend/max(.05,motion.x),1.4,2.2),pv=vec2(cos(heading),sin(heading))*min(f/(1.-.5*span),1.75);
 float lim=mix(2.3,1.75,clamp(2.*f,0.,1.)),sz=clamp(p.z,0.,H),lo=min(sz,span*H);
 vec3 spine=vec3(0);
 for(int i=0;i<2;i++){spine+=lo*.5*stemTangent(stemAngle(wv,pv,span,lim,(float(i)+.5)*lo*.5/H));spine+=(sz-lo)*.5*stemTangent(stemAngle(wv,pv,span,lim,(lo+(float(i)+.5)*(sz-lo)*.5)/H));}
 vec2 a=stemAngle(wv,pv,span,lim,sz/H);float th=length(a);vec2 e=th>1e-6?a/th:vec2(1,0);
 spine+=(p.z-sz)*stemTangent(a);vec3 axis=vec3(-e.y,e.x,0);
 p=spine+rot(vec3(p.xy,0),axis,th);n=rot(n,axis,th);
 if(squash>0.){
  float zScale=max(.05,1.-squash);
  p.z*=zScale;n=normalize(vec3(n.xy,n.z/zScale));
 }
 p.xy+=copy.xy;c=clamp(hueShift(c,variation.z)*(1.+variation.w),0.,1.);
 }
 world=p;normal=n;albedo=pow(c,vec3(2.2));trans=weights.x;organ=surf.xy;tile=surf.z;
 vec3 v=p-eye;float z=dot(v,forward);
 gl_Position=vec4(dot(v,right)*2.41421356/aspect,dot(v,up)*2.41421356,z*1.0000333-1.0000167,z);
 }`;
 const frag=`#version 300 es
 precision highp float;in vec3 world,normal,albedo;in float trans;in vec2 organ;flat in float tile;
 uniform vec3 eye,light,sky,farColor;uniform float mode,grid,coverage,detail;uniform sampler2D atlas;
 uniform sampler2D plantTexture;uniform float textured,complexTexture,alphaCut;
 vec2 surfaceUV(float t,vec2 o){float r=floor(t*.25+.001),c=t-r*4.;return (vec2(c,r)+1./32.+clamp(o,0.,1.)*(30./32.))*.25;}
 uniform float pick;out vec4 result;
 void main(){if(pick>=0.){result=vec4(pick/255.,0.,0.,1.);return;}vec3 c;
 if(mode>1.5){c=vec3(.19,.224,.19);}
 else if(mode>.5){
 vec2 q=world.xy/10.;vec2 line=abs(fract(q+.5)-.5)/max(fwidth(q),vec2(.00001));
 float fade=1.-smoothstep(.15,1.3,max(fwidth(q.x),fwidth(q.y)));
 c=mix(vec3(.115,.126,.105),vec3(.25,.27,.22),(1.-min(1.,min(line.x,line.y)))*grid*fade);
 c=mix(c,farColor,smoothstep(15000.,16000.,distance(eye,world))*coverage);
 }else{
 vec3 n=normalize(normal);if(dot(n,eye-world)<0.)n=-n;
 vec3 dp1=dFdx(world),dp2=dFdy(world);vec2 du1=dFdx(organ),du2=dFdy(organ);
 vec3 p2=cross(dp2,n),p1=cross(n,dp1),T=p2*du1.x+p1*du2.x,B=p2*du1.y+p1*du2.y;
 T*=inversesqrt(max(dot(T,T),1e-20));B*=inversesqrt(max(dot(B,B),1e-20));
 vec4 own=texture(plantTexture,vec2(organ.x,organ.y*(complexTexture>.5?.5:1.)));
 vec3 mapped=texture(plantTexture,vec2(organ.x,.5+organ.y*.5)).xyz*2.-1.;
 if(textured>.5){
 if(own.a<alphaCut)discard;
 vec3 d=complexTexture>.5?normalize(T*mapped.x+B*mapped.y+n*mapped.z):n;
 float nl=dot(d,light);vec3 a=pow(own.rgb,vec3(2.2))*albedo,sun=vec3(1.,.95,.85);
 c=pow(a*(sky+sun*clamp((nl+.25)/1.25,0.,1.))+a*a*sun*clamp(-nl,0.,1.)*trans,vec3(1./2.2));
 }else{
 vec4 s=texture(atlas,surfaceUV(tile,organ));
 vec2 slope=(s.xy*255.-128.)/127.*detail;vec3 d=normalize(n+T*slope.x+B*slope.y);
 float k=min(detail,1.),nl=dot(d,light);vec3 a=albedo*mix(1.,s.b*(255./128.),k);
 vec3 sun=vec3(1.,.95,.85);
 c=pow(a*(sky+sun*clamp((nl+.25)/1.25,0.,1.))+a*a*sun*clamp(-nl,0.,1.)*trans*mix(1.,s.a,k),vec3(1./2.2));
 }
 }
 result=vec4(c,1);}`;
 function shader(type,src){const s=gl.createShader(type);gl.shaderSource(s,src);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(s));return s}
 const prog=gl.createProgram();gl.attachShader(prog,shader(gl.VERTEX_SHADER,vert));gl.attachShader(prog,shader(gl.FRAGMENT_SHADER,frag));gl.linkProgram(prog);if(!gl.getProgramParameter(prog,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(prog));gl.useProgram(prog);
 const U={};for(const k of 'eye forward right up aspect height time wind press heading mode motion foldLimit windScale pressSquash light sky grid coverage farColor pick detail atlas plantTexture textured complexTexture alphaCut'.split(' '))U[k]=gl.getUniformLocation(prog,k);
 const f=(k,v)=>gl.uniform1f(U[k],v),vec=(k,v)=>gl.uniform3fv(U[k],v);
 const buf=gl.createBuffer(),inst=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,inst);
 for(let i=5;i<=6;i++){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,32,(i-5)*16);gl.vertexAttribDivisor(i,1)}
 function bind(b){gl.bindBuffer(gl.ARRAY_BUFFER,b);[3,3,3,4,1].forEach((n,i)=>{gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,n,gl.FLOAT,false,vertexSize*4,[0,3,6,9,13][i]*4)});gl.enableVertexAttribArray(7);gl.vertexAttribPointer(7,3,gl.FLOAT,false,vertexSize*4,14*4)}
 function mesh(v){const b=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(v),gl.STATIC_DRAW);return {b,count:v.length/vertexSize}}
 const atlasTexture=gl.createTexture(),aniso=gl.getExtension('EXT_texture_filter_anisotropic');
 function setAtlas(atlas){
  gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,atlasTexture);
  const levels=atlas?atlas.levels:[new Uint8Array(64).fill(128).map((x,i)=>i%4===3?255:x)],size=atlas?atlas.size:4;
  levels.forEach((data,m)=>gl.texImage2D(gl.TEXTURE_2D,m,gl.RGBA8,size>>m,size>>m,0,gl.RGBA,gl.UNSIGNED_BYTE,data));
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAX_LEVEL,levels.length-1);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,levels.length>1?gl.LINEAR_MIPMAP_LINEAR:gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
  if(aniso)gl.texParameterf(gl.TEXTURE_2D,aniso.TEXTURE_MAX_ANISOTROPY_EXT,Math.min(8,gl.getParameter(aniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
  gl.uniform1i(U.atlas,0);
 }
 setAtlas(null);
 const plantTexture=gl.createTexture();let textureKey=null,textureReady=false,textureLook={alpha:.5,complex:false};
 gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,plantTexture);
 gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([255,255,255,255]));gl.activeTexture(gl.TEXTURE0);
 gl.uniform1i(U.plantTexture,1);
 function setTexture(t){
  if(!t){textureKey=null;textureReady=false;return}
  textureLook={alpha:t.alpha,complex:t.complex};
  if(t.preview===textureKey)return;
  textureKey=t.preview;textureReady=false;
  const image=new Image();
  image.onload=()=>{
   if(textureKey!==t.preview)return;
   gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,plantTexture);gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL,false);
   gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,gl.RGBA,gl.UNSIGNED_BYTE,image);gl.generateMipmap(gl.TEXTURE_2D);
   gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
   gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.REPEAT);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.REPEAT);
   if(aniso)gl.texParameterf(gl.TEXTURE_2D,aniso.TEXTURE_MAX_ANISOTROPY_EXT,Math.min(8,gl.getParameter(aniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
   gl.activeTexture(gl.TEXTURE0);textureReady=true;
  };
  image.src=t.preview;
 }
 let owners=null;
 const assets=new Map();
 function fieldAsset(o,texture){
  if(assets.has(o))return assets.get(o);
  const a={o,levels:o.variants.map(v=>v.lods.map(l=>{
   if(l.stride===vertexSize)return mesh(l.vertices);
   const expanded=[];
   for(let j=0;j<l.vertices.length;j+=14)expanded.push(...l.vertices.slice(j,j+14),.5,.5,0);
   return mesh(expanded);
  })),texture};
  assets.set(o,a);
  if(texture?.preview?.startsWith('data:image/png;base64,')){
   const image=new Image();
   image.onload=()=>{
    if(assets.get(o)!==a)return;
    a.handle=gl.createTexture();gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,a.handle);
    gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,gl.RGBA,gl.UNSIGNED_BYTE,image);
    gl.generateMipmap(gl.TEXTURE_2D);gl.activeTexture(gl.TEXTURE0);
   };
   image.src=texture.preview;
  }
  return a;
 }
 function loadField(entries,points,reset){
  const keep=new Set(entries.map(e=>e.model));
  for(const [o,a] of assets)if(!keep.has(o)){
   for(const m of a.levels.flat())gl.deleteBuffer(m.b);
   if(a.handle)gl.deleteTexture(a.handle);
   assets.delete(o);
  }
  owners=[];meshes=[];state.field=true;
  const offsets=entries.map(e=>{
   const a=fieldAsset(e.model,e.texture),start=meshes.length;
   for(const levels of a.levels){meshes.push(levels);owners.push(a)}
   return start;
  });
  plant=entries.length?entries.reduce((a,e)=>e.model.height>a.height?e.model:a,entries[0].model):null;
  copies=points.map(({index,vi,v})=>({vi:offsets[index]+vi,v}));
  if(plant&&reset)frame();
 }
 function useFieldAsset(a){
  const m=a.o.motion;
  f('height',a.o.height);gl.uniform4f(U.motion,m.stiffness,m.branchAmplitude,m.flutterAmplitude,m.flutterFrequency);
  f('foldLimit',deg(m.foldLimitDegrees));f('windScale',m.windScale??1);f('pressSquash',m.pressSquash??0);f('textured',a.handle?1:0);
  f('complexTexture',a.texture?.complex?1:0);f('alphaCut',a.texture?.alpha??.5);
  gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,a.handle||plantTexture);gl.activeTexture(gl.TEXTURE0);
 }
 let plant,meshes=[],copies=[],last=0,time=0,elapsed=0,az=-1.35,el=.32,dist=126,target=25;
 const state={wind:.22,press:0,heading:25,playing:true,lod:'0',field:false,spacing:0,grid:true,human:false,sun:35,elevation:45,sky:'#95a0ac',variant:0,detail:1};
 const deg=x=>x*Math.PI/180;
 const ground=[];for(const [x,y] of [[-1,-1],[1,-1],[1,1],[-1,-1],[1,1],[-1,1]])ground.push(x*45000,y*45000,-.2,0,0,1,1,1,1,0,0,0,0,0,.5,.5,0);
 const floor=mesh(ground);
 function spacing(o){
  return state.spacing||(o.id==='nmn_windward_silk'||o.name==='NMN_Windward_Turf'?10:Math.max(20,o.radius*(o.format==='NMN_Look'?1.2:2.2)));
 }
 function frame(){
  if(!plant)return;
  if(owners){
   dist=Math.max(42,fieldDistance(state.spacing),plant.height*3.8);
   target=plant.height*.29;el=.32;return;
  }
  const framingHeight=state.human?Math.max(128,plant.height):plant.height;
  dist=state.field?Math.max(state.human?210:0,(state.spacing||spacing(plant)<20?Math.min(330,spacing(plant)*4.8):330),plant.height*8):Math.max(30,framingHeight*1.95,plant.radius*3.4);
  target=state.field?plant.height*.25:framingHeight*.50;el=state.field?.45:.32;
  if(state.field&&plant.format==='NMN_Look'){dist=fieldDistance(spacing(plant));el=.32}
 }
 function load(o){
  for(const m of meshes.flat())gl.deleteBuffer(m.b);
  meshes=o.variants.map(v=>v.lods.map(l=>mesh(l.vertices)));plant=o;state.variant=Math.min(state.variant,meshes.length-1);
  arrange();
 }
 function arrange(){
  const o=plant,rand=rng(o.generator.seed),span=spacing(o),q=o.instance,side=o.format==='NMN_Look'?fieldSide:16,mid=side/2-.5;
  copies=Array.from({length:side*side},(_,i)=>({vi:Math.floor(rand()*meshes.length),v:[((i%side)-mid+rand()*.65)*span,(Math.floor(i/side)-mid+rand()*.65)*span,rand()*TAU,q.scaleMin+rand()*(q.scaleMax-q.scaleMin),rand()*TAU,deg(rand()*q.tiltMaxDegrees),(rand()*2-1)*q.hueJitter,(rand()*2-1)*q.valueJitter]}));
  if(o.tuft)for(const {v} of copies)v[3]*=tuftFactor(v[0],v[1],o.tuft);
 }
 const person=[];
 function polygon(points){for(let i=1;i<points.length-1;i++)for(const q of [points[0],points[i],points[i+1]])person.push(q)}
 polygon(Array.from({length:16},(_,i)=>[6*Math.cos(TAU*i/16),120+8*Math.sin(TAU*i/16)]));
 polygon([[-11,108],[0,114],[11,108],[8,81],[7,68],[-7,68],[-8,81]]);
 for(const s of [-1,1]){
 polygon([[s*9,108],[s*14,104],[s*18,77],[s*15,72],[s*11,81]]);
 polygon([[0,70],[s*8,72],[s*8,38],[s*6,5],[s*9,0],[s*2,0],[s*1,34]]);
 }
 let down=null,pendingPick=null,moved=false;
 canvas.onpointerdown=e=>{down=[e.clientX,e.clientY];moved=false;canvas.setPointerCapture(e.pointerId);canvas.dataset.drag='1'};
 canvas.onpointerup=e=>{if(down&&!moved&&!state.field&&plant.partRanges){const b=canvas.getBoundingClientRect();pendingPick=[(e.clientX-b.left)/b.width,(b.bottom-e.clientY)/b.height]}down=null;delete canvas.dataset.drag};
 canvas.onpointercancel=()=>{down=null;delete canvas.dataset.drag};
 canvas.onpointermove=e=>{if(canvas.dataset.drag&&down){moved=moved||Math.hypot(e.clientX-down[0],e.clientY-down[1])>4;if(!moved)return;az-=e.movementX*.008;el=Math.min(1.53,Math.max(.04,el+e.movementY*.007))}};
 canvas.onwheel=e=>{e.preventDefault();dist=Math.min(22000,Math.max(6,dist*Math.exp(Math.sign(e.deltaY)*.13)))};canvas.addEventListener('wheel',e=>e.preventDefault(),{passive:false});
 function draw(now){
  if(!plant){requestAnimationFrame(draw);return}
  const dt=last?(now-last)/1000:0;last=now;if(state.playing)time+=dt;
  const w=Math.max(1,Math.round(canvas.clientWidth*Math.min(devicePixelRatio,2))),h=Math.max(1,Math.round(canvas.clientHeight*Math.min(devicePixelRatio,2)));if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}
  gl.viewport(0,0,w,h);gl.clearColor(.097,.112,.092,1);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.enable(gl.DEPTH_TEST);
  const eye=[dist*Math.cos(el)*Math.cos(az),dist*Math.cos(el)*Math.sin(az),target+dist*Math.sin(el)],forward=unit(sub([0,0,target],eye)),right=unit(cross(forward,[0,0,1]));
  vec('eye',eye);vec('forward',forward);vec('right',right);vec('up',cross(right,forward));
  f('aspect',w/h);f('height',plant.height);f('detail',state.detail);f('textured',textureKey&&textureReady?1:0);f('complexTexture',textureLook.complex?1:0);f('alphaCut',textureLook.alpha);f('grid',+state.grid);f('time',time);f('wind',state.wind);f('heading',deg(state.heading));f('press',state.press);
  const m=plant.motion;gl.uniform4f(U.motion,m.stiffness,m.branchAmplitude,m.flutterAmplitude,m.flutterFrequency);f('foldLimit',deg(m.foldLimitDegrees));f('windScale',m.windScale??1);f('pressSquash',m.pressSquash??0);
  vec('light',[Math.cos(deg(state.sun))*Math.cos(deg(state.elevation)),Math.sin(deg(state.sun))*Math.cos(deg(state.elevation)),Math.sin(deg(state.elevation))]);vec('sky',rgb(state.sky).map(x=>x**2.2));vec('farColor',rgb(plant.far.color));f('coverage',plant.far.coverage);
  gl.bindBuffer(gl.ARRAY_BUFFER,inst);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([0,0,0,1,0,0,0,0]),gl.DYNAMIC_DRAW);
  f('pick',-1);f('mode',1);bind(floor.b);gl.drawArrays(gl.TRIANGLES,0,6);
  if(state.human){
   const v=[],offset=plant.radius+17;
   for(const [x,z] of person)v.push(...add(mul(right,x+offset),[0,0,z]),0,0,1,1,1,1,0,0,0,0,0,.5,.5,0);
   bind(buf);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(v),gl.DYNAMIC_DRAW);f('mode',2);gl.drawArrays(gl.TRIANGLES,0,person.length);
  }
  const groups=meshes.map(()=>[[],[],[]]),counts=[0,0,0];
  const submit=(vi,v)=>{const d=Math.hypot(eye[0]-v[0],eye[1]-v[1],eye[2]);if(state.lod==='auto'&&d>16000)return;
   const l=state.lod==='auto'?(d<=2500?0:d<=6500?1:2):Number(state.lod);groups[vi][l].push(...v);counts[l]++};
  if(state.field)for(const c of copies)submit(c.vi,c.v);else submit(state.variant,[0,0,0,1,0,0,0,0]);
  f('mode',0);groups.forEach((levels,vi)=>levels.forEach((values,l)=>{if(!values.length)return;if(owners)useFieldAsset(owners[vi]);
   gl.bindBuffer(gl.ARRAY_BUFFER,inst);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(values),gl.DYNAMIC_DRAW);const m=meshes[vi][l];bind(m.b);gl.drawArraysInstanced(gl.TRIANGLES,0,m.count,values.length/8);
  }));
  if(pendingPick&&!state.field&&plant.partRanges){
   const vi=state.variant,l=counts.findIndex(Boolean),ranges=plant.partRanges[vi]?.[l]||[],pixel=new Uint8Array(4);
   const x=Math.min(w-1,Math.max(0,Math.floor(pendingPick[0]*w))),y=Math.min(h-1,Math.max(0,Math.floor(pendingPick[1]*h)));
   gl.enable(gl.SCISSOR_TEST);gl.scissor(x,y,1,1);gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);gl.disable(gl.DITHER);gl.depthFunc(gl.LEQUAL);
   if(l>=0){bind(meshes[vi][l].b);ranges.forEach((r,i)=>{f('pick',i+1);gl.drawArraysInstanced(gl.TRIANGLES,r.first,r.count,1)})}
   gl.readPixels(x,y,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixel);gl.enable(gl.DITHER);gl.depthFunc(gl.LESS);gl.disable(gl.SCISSOR_TEST);f('pick',-1);
   pendingPick=null;const hit=ranges[pixel[0]-1];if(hit)onPick(hit.id);
  }
  elapsed+=dt;if(elapsed>.15){onFrame(Math.round(dist),counts);elapsed=0}requestAnimationFrame(draw);
 }
 requestAnimationFrame(draw);return {state,load,loadField,frame,arrange,setAtlas,setTexture};
}
