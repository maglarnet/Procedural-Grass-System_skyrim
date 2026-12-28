"use strict";
const builtInLandscapes=[
 [
  "LBlackreachDirt",
  "Skyrim.esm|0x0D1BE4"
 ],
 [
  "LCaveDirt",
  "Skyrim.esm|0x025414"
 ],
 [
  "LDirt01",
  "Skyrim.esm|0x000C14"
 ],
 [
  "LDirt02",
  "Skyrim.esm|0x000C16"
 ],
 [
  "LDirtPath01",
  "Skyrim.esm|0x0B424C"
 ],
 [
  "LFallForestDirt01",
  "Skyrim.esm|0x057DCF"
 ],
 [
  "LFrozenMarshDirtSlopes01",
  "Skyrim.esm|0x075070"
 ],
 [
  "LMineFloorDirt01",
  "Skyrim.esm|0x04C0FA"
 ],
 [
  "LPineForest01",
  "Skyrim.esm|0x0137C8"
 ],
 [
  "LPineForest02",
  "Skyrim.esm|0x0137CC"
 ],
 [
  "LPineForest02NoGrass",
  "Skyrim.esm|0x0181FA"
 ],
 [
  "LReachDirt01",
  "Skyrim.esm|0x021711"
 ],
 [
  "LVolcanicTundraDirt01",
  "Skyrim.esm|0x06EA80"
 ],
 [
  "LVolcanicTundraDirt01NoGrass",
  "Skyrim.esm|0x0713D9"
 ],
 [
  "LVolcanicTundraDirt02",
  "Skyrim.esm|0x06EA88"
 ],
 [
  "LVolcanicTundraMineralPool01",
  "Skyrim.esm|0x08F998"
 ],
 [
  "LCoastBeach01",
  "Skyrim.esm|0x06B3CF"
 ],
 [
  "LCoastBeach02",
  "Skyrim.esm|0x06B3D1"
 ],
 [
  "LCoastOceanFloor01",
  "Skyrim.esm|0x06B4C6"
 ],
 [
  "LCoastOceanFloor01NoGrass",
  "Skyrim.esm|0x0C207A"
 ],
 [
  "LFrozenMarshLichen01",
  "Skyrim.esm|0x075069"
 ],
 [
  "LFrozenMarshLichen01NoGrass",
  "Skyrim.esm|0x0A9E6B"
 ],
 [
  "LRiverMud01",
  "Skyrim.esm|0x0132E9"
 ],
 [
  "LRiverMud01NoGrass",
  "Skyrim.esm|0x098E6C"
 ],
 [
  "LFallForestRocks01",
  "Skyrim.esm|0x057DD1"
 ],
 [
  "LFallForestRocks01NoRocks",
  "Skyrim.esm|0x0AEFA2"
 ],
 [
  "LVolcanicTundraGravel01",
  "Skyrim.esm|0x06EA8A"
 ],
 [
  "LRiverbedEdge01",
  "Skyrim.esm|0x01301F"
 ],
 [
  "LRocks01",
  "Skyrim.esm|0x000AE4"
 ],
 [
  "LRocks01NoRocks",
  "Skyrim.esm|0x06DE8E"
 ],
 [
  "LSnowCobble01",
  "Skyrim.esm|0x07F943"
 ],
 [
  "LVolcanicTundraRocks01",
  "Skyrim.esm|0x06EA83"
 ],
 [
  "LReachMossyRocks01",
  "Skyrim.esm|0x01CC45"
 ],
 [
  "LReachMossyRocks01NoRocks",
  "Skyrim.esm|0x0B3BFB"
 ],
 [
  "LRiverBottom01",
  "Skyrim.esm|0x013184"
 ],
 [
  "LRiverBottom01NoGrass",
  "Skyrim.esm|0x0799BB"
 ],
 [
  "LTundraRocks01",
  "Skyrim.esm|0x02C6C6"
 ],
 [
  "LTundraRocks01NoRocks",
  "Skyrim.esm|0x06DE8B"
 ],
 [
  "LVolcanicTundraMinerals01",
  "Skyrim.esm|0x06EA85"
 ],
 [
  "LDirtSnowPath01",
  "Skyrim.esm|0x01B082"
 ],
 [
  "LSnow01",
  "Skyrim.esm|0x00089B"
 ],
 [
  "LSnow02",
  "Skyrim.esm|0x06A1B1"
 ],
 [
  "LSnowRocks01",
  "Skyrim.esm|0x06A1AF"
 ],
 [
  "LSnowRocks01wGrass",
  "Skyrim.esm|0x0F871F"
 ],
 [
  "LFrozenMarshIce01",
  "Skyrim.esm|0x07506E"
 ],
 [
  "LCoastBeachGrass01",
  "Skyrim.esm|0x06DD55"
 ],
 [
  "LFallForestGrass01",
  "Skyrim.esm|0x058606"
 ],
 [
  "LFallForestGrass01NoFern",
  "Skyrim.esm|0x0A7619"
 ],
 [
  "LFallForestGrass01NoGrass",
  "Skyrim.esm|0x0505F2"
 ],
 [
  "LFallForestLeaves01",
  "Skyrim.esm|0x057DC7"
 ],
 [
  "LFieldDirtGrass01",
  "Skyrim.esm|0x0134B7"
 ],
 [
  "LFieldGrass01",
  "Skyrim.esm|0x013428"
 ],
 [
  "LFieldGrass01NoGrass",
  "Skyrim.esm|0x024E46"
 ],
 [
  "LFieldGrass02",
  "Skyrim.esm|0x01342A"
 ],
 [
  "LFieldGrass02NoGrass",
  "Skyrim.esm|0x04FB99"
 ],
 [
  "LFrozenMarshGrass01",
  "Skyrim.esm|0x075067"
 ],
 [
  "LFrozenMarshGrass01NoGrass",
  "Skyrim.esm|0x0A9E6C"
 ],
 [
  "LGrassSnow01",
  "Skyrim.esm|0x000894"
 ],
 [
  "LGrassSnow01NoGrass",
  "Skyrim.esm|0x08B01E"
 ],
 [
  "LPineForest03",
  "Skyrim.esm|0x013876"
 ],
 [
  "LPineForest03NoGrass",
  "Skyrim.esm|0x0181F9"
 ],
 [
  "LReachGrass01",
  "Skyrim.esm|0x01CC47"
 ],
 [
  "LReachGrass01NoGrass",
  "Skyrim.esm|0x0579E0"
 ],
 [
  "LReachMoss01",
  "Skyrim.esm|0x01CC43"
 ],
 [
  "LTundra01",
  "Skyrim.esm|0x024E30"
 ],
 [
  "LTundra01NoGrass",
  "Skyrim.esm|0x0A2741"
 ],
 [
  "LTundra02",
  "Skyrim.esm|0x0300E4"
 ],
 [
  "LDLC01SoulCairnBones01",
  "Dawnguard.esm|0x01182C"
 ],
 [
  "LDLC01SoulCairnDirt01",
  "Dawnguard.esm|0x004BCC"
 ],
 [
  "LDLC01SoulCairnDirt01Grass01",
  "Dawnguard.esm|0x00592C"
 ],
 [
  "LDLC01SoulCairnDirt02",
  "Dawnguard.esm|0x004BCE"
 ],
 [
  "LDLC01SoulCairnDirt03",
  "Dawnguard.esm|0x004BD0"
 ],
 [
  "LDLC01SoulCairnDirt04",
  "Dawnguard.esm|0x004BD4"
 ],
 [
  "LDLC01SoulCairnPath01",
  "Dawnguard.esm|0x004F97"
 ],
 [
  "LDLC01SoulCairnRock01",
  "Dawnguard.esm|0x00CDE8"
 ],
 [
  "LGlowingForestDirt01",
  "Dawnguard.esm|0x005231"
 ],
 [
  "LWinterForestDirt01",
  "Dawnguard.esm|0x005233"
 ],
 [
  "LWinterForestLeaves01",
  "Dawnguard.esm|0x003ACE"
 ],
 [
  "LWinterForestLeaves02",
  "Dawnguard.esm|0x00522F"
 ],
 [
  "LVolcanicAsh01",
  "Dragonborn.esm|0x016E04"
 ],
 [
  "LVolcanicAsh02",
  "Dragonborn.esm|0x016E08"
 ],
 [
  "LVolcanicAshGrass01",
  "Dragonborn.esm|0x01771B"
 ],
 [
  "LVolcanicAshRocks01",
  "Dragonborn.esm|0x01771D"
 ],
 [
  "LVolcanicAshRocks01_NoRocks",
  "Dragonborn.esm|0x017EA1"
 ],
 [
  "LVolcanicAsh03",
  "Dragonborn.esm|0x017EA4"
 ],
 [
  "LVolcanicAshGrass01_NoGrass",
  "Dragonborn.esm|0x017EA6"
 ],
 [
  "LVolcanicAshTundra01",
  "Dragonborn.esm|0x01BD1F"
 ],
 [
  "LVolcanicAshTundra02",
  "Dragonborn.esm|0x01BD20"
 ],
 [
  "LVolcanicAshTundra03",
  "Dragonborn.esm|0x01BD21"
 ],
 [
  "LVolcanicAshTundra04",
  "Dragonborn.esm|0x01EECD"
 ],
 [
  "ccBGSSSE067_LDLC01SoulCairnDirt03NoGrass",
  "ccbgssse067-daedinv.esm|0x0E1560"
 ],
 [
  "ccBGSSSE067_LDLC01SoulCairnRock01NoGrass",
  "ccbgssse067-daedinv.esm|0x1A39FA"
 ],
 [
  "ccBGSSSE067_LDLC01SoulCairnDirt03Grass",
  "ccbgssse067-daedinv.esm|0x228048"
 ],
 [
  "ccBGSSSE067_LDLC01SoulCairnRock01",
  "ccbgssse067-daedinv.esm|0x228049"
 ]
];
const areas=[
 [/^LFallForest/i,'The Rift · Riften'],
 [/^LTundra/i,'Whiterun · tundra'],
 [/^LVolcanicTundra/i,'Eastmarch · volcanic pools'],
 [/^LFrozenMarsh/i,'Hjaalmarch · Morthal'],
 [/^LReach/i,'The Reach · Markarth'],
 [/^LVolcanicAsh/i,'Solstheim · ashlands'],
 [/SoulCairn/i,'Soul Cairn'],
 [/^L(Winter|Glowing)Forest/i,'Forgotten Vale'],
 [/^LBlackreach/i,'Blackreach'],
 [/^ccBGSSSE067/i,'The Cause · Deadlands']
];
function landscapeGroup(name,source){
 if(/^ccBGSSSE067/i.test(name))return 'The Cause · Deadlands';
 const region=areas.find(([re])=>re.test(name));
 if(region)return region[1];
 if(!/^Skyrim\.esm$/i.test(source))return 'Other · '+source;
 const common=[[/^LCoast/i,'coasts'],[/^LRiver/i,'rivers'],[/^LField/i,'fields'],[/^LPine/i,'pine forests'],[/Snow/i,'snow'],[/^L(Cave|Mine)/i,'caves and mines'],[/^L(Dirt|Rocks)/i,'dirt and rocks']].find(([re])=>re.test(name));
 return common?'Shared · '+common[1]:'Other · '+source;
}
const groundIndex=new Map();
function registerGround(name,key){
 const source=key.split('|')[0];
 groundIndex.set(key.toLowerCase(),{name,key,source,group:landscapeGroup(name,source)});
}
builtInLandscapes.forEach(([n,k])=>registerGround(n,k));
function resolveGround(key){
 const form=key.match(/^(.+?)\s*\|\s*(?:0x)?([\da-f]{1,8})$/i);
 if(form){const item=groundIndex.get((form[1]+'|0x'+form[2].slice(-6).padStart(6,'0')).toLowerCase());return item?[item]:[]}
 const all=[...groundIndex.values()];
 if(/^L\w*0\?\w*$/i.test(key)){
  const re=new RegExp('^'+key.replace('?','.')+'$','i');
  return all.filter(g=>re.test(g.name));
 }
 return all.filter(g=>g.name.toLowerCase()===key.toLowerCase());
}
async function scanLandscapes(file){
 const bytes=async(pos,len)=>new Uint8Array(await file.slice(pos,pos+len).arrayBuffer());
 const tag=(b,i=0)=>String.fromCharCode(...b.subarray(i,i+4));
 const uint=(b,i)=>new DataView(b.buffer,b.byteOffset,b.byteLength).getUint32(i,true);
 function fields(b,type){
  const values=[];let extra=0;
  for(let i=0;i+6<=b.length;){
   const t=tag(b,i),size=extra||(b[i+4]+256*b[i+5]);i+=6;extra=0;
   if(i+size>b.length)throw Error('Truncated '+t+' field');
   if(t==='XXXX')extra=uint(b,i);
   if(t===type)values.push(new TextDecoder().decode(b.subarray(i,i+size)).split('\0')[0]);
   i+=size;
  }
  return values;
 }
 const h=await bytes(0,24);
 if(tag(h)!=='TES4'||h.length!==24)throw Error('Expected Skyrim SE plugin');
 const size=uint(h,4);if(size>16e6)throw Error('Invalid header');
 const masters=fields(await bytes(24,size),'MAST'),out=[];
 for(let pos=24+size;pos<file.size;){
  const head=await bytes(pos,24),len=uint(head,4);
  if(tag(head)!=='GRUP'||len<24||pos+len>file.size)throw Error('Invalid group');
  if(tag(head,8)==='LTEX'&&uint(head,12)===0){
   if(len>64e6)throw Error('Oversize LTEX group');
   const group=await bytes(pos,len);
   for(let i=24;i<group.length;){
    const end=i+24+uint(group,i+4),flags=uint(group,i+8),id=uint(group,i+12);
    if(end>group.length||tag(group,i)!=='LTEX')throw Error('Invalid LTEX record');
    let body=group.subarray(i+24,end);i=end;
    if(flags&32)continue;
    if(flags&0x40000){
     if(uint(body,0)>4e6)throw Error('Oversize record');
     body=new Uint8Array(await new Response(new Blob([body.subarray(4)]).stream().pipeThrough(new DecompressionStream('deflate'))).arrayBuffer());
    }
    const source=masters[id>>>24]||file.name,local=(id&0xffffff).toString(16).padStart(6,'0').toUpperCase();
    const name=fields(body,'EDID')[0]||'Unnamed LTEX '+local;
    if(/[\r\n"\x00]/.test(name)||/[\r\n;=|]/.test(source))throw Error('Invalid texture or plugin name');
    out.push([name,source+'|0x'+local]);
   }
  }
  pos+=len;
 }
 return out;
}
