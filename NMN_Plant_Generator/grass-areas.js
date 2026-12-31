"use strict";
const grassAreas=[
 {name:"Tundra",region:"Tundra",what:"the tundra round Whiterun",own:/^LTundra/i,ground:{LFieldGrass01NoGrass:16,LFieldGrass01:13.5,LTundraRocks01NoRocks:13.1,LSnow01:9.9,LRocks01NoRocks:8.2,LTundra01:7.6,LTundra01NoGrass:5.4,LSnowRocks01:4.6,LPineForest02:3.4,LTundraRocks01:3.1,LSnow02:2.5,LTundra02:2.5,LRocks01:2.2,LDirt02:2.1,LGrassSnow01:1.3,LPineForest01:0.9,LRiverbedEdge01:0.6,LDirtPath01:0.5,LRiverMud01:0.4,LGrassSnow01NoGrass:0.4,LDirt01:0.3,LReachDirt01:0.2,LRiverBottom01:0.2,LFieldGrass02:0.2,LDirtSnowPath01:0.1,LReachGrass01:0.1,LCoastBeach01:0.1,LFieldGrass02NoGrass:0.1,LPineForest02NoGrass:0.1,LReachGrass01NoGrass:0.1,LFrozenMarshGrass01:0.1,LPineForest03:0.1,LRiverMud01NoGrass:0.1,LSnowRocks01wGrass:0.1}},
 {name:"Reach",region:"Reach",what:"the Reach, round Markarth",own:/^LReach/i,ground:{LReachDirt01:29.8,LRocks01NoRocks:18.4,LSnow01:11,LReachMoss01:9.3,LReachGrass01:8.5,LReachGrass01NoGrass:7.2,LRocks01:4.4,LSnowRocks01:2.6,LFieldGrass01NoGrass:2.2,LReachMossyRocks01NoRocks:1.8,LDirtPath01:1,LReachMossyRocks01:0.8,LDirt02:0.6,LSnow02:0.5,LDirt01:0.4,LRiverMud01:0.3,LTundraRocks01NoRocks:0.1,LFieldGrass01:0.1,LGrassSnow01:0.1,LRiverbedEdge01:0.1,LRiverMud01NoGrass:0.1,LPineForest02:0.1,LRiverBottom01:0.1,LPineForest02NoGrass:0.1}},
 {name:"Fall Forest",region:"FallForest",what:"the fall forest round Riften",own:/^LFallForest/i,ground:{LFallForestDirt01:29.1,LFallForestGrass01NoFern:14.6,LRocks01NoRocks:11.9,LFallForestLeaves01:9.2,LFallForestRocks01:6,LFallForestGrass01NoGrass:4.9,LSnow01:4.6,LSnowRocks01:4.6,LFallForestGrass01:4.2,LRocks01:3.5,LRiverbedEdge01:2.2,LDirtPath01:1.2,LSnow02:1.1,LFallForestRocks01NoRocks:0.9,LRiverMud01NoGrass:0.6,LRiverMud01:0.5,LDirt01:0.3,LDirtSnowPath01:0.1,LPineForest01:0.1,LGrassSnow01:0.1,LRiverBottom01:0.1}},
 {name:"Pine Forest",region:"PineForest",what:"the pine forest round Falkreath",own:/^LPineForest/i,ground:{LPineForest02:17.8,LSnow01:15.4,LRocks01NoRocks:14.5,LRocks01:11.2,LDirt02:9.4,LPineForest01:5.8,LSnowRocks01:3.8,LFieldGrass02:3.8,LPineForest02NoGrass:3,LPineForest03:2.9,LRiverbedEdge01:1.6,LFieldGrass02NoGrass:1.5,LGrassSnow01:1.2,LDirtPath01:1.2,LFallForestDirt01:0.9,LSnow02:0.8,LFieldGrass01NoGrass:0.6,LDirt01:0.5,LFallForestGrass01NoFern:0.5,LPineForest03NoGrass:0.4,LReachDirt01:0.4,LGrassSnow01NoGrass:0.3,LFallForestGrass01:0.3,LRiverBottom01:0.2,LSnowRocks01wGrass:0.2,LRiverMud01:0.2,LFieldGrass01:0.2,LDirtSnowPath01:0.2,LTundraRocks01NoRocks:0.1,LRiverMud01NoGrass:0.1,LFallForestRocks01:0.1,LTundra01:0.1,LRiverBottom01NoGrass:0.1,LTundraRocks01:0.1,LFallForestGrass01NoGrass:0.1,LVolcanicTundraDirt01NoGrass:0.1}},
 {name:"Volcanic Tundra",region:"VolcanicTundra",what:"the volcanic tundra between Windhelm and Riften",own:/^LVolcanicTundra/i,ground:{LVolcanicTundraDirt01NoGrass:41.8,LVolcanicTundraRocks01:18.8,LPineForest02:6.8,LRocks01:6.8,LVolcanicTundraDirt01:6.2,LVolcanicTundraGravel01:5.2,LDirt02:3,LFieldGrass02:2.2,LVolcanicTundraMineralPool01:1.8,LSnow01:1.7,LVolcanicTundraDirt02:1.6,LRiverbedEdge01:0.9,LSnowRocks01:0.9,LPineForest01:0.4,LRocks01NoRocks:0.3,LDirtPath01:0.3,LFieldGrass02NoGrass:0.3,LPineForest02NoGrass:0.2,LRiverMud01:0.1,LPineForest03:0.1,LDirt01:0.1,LGrassSnow01:0.1,LRiverBottom01:0.1,LSnow02:0.1,LVolcanicTundraMinerals01:0.1}},
 {name:"Marshes",region:"TundraMarsh",what:"the marshes round Morthal",own:/^LFrozenMarsh/i,ground:{LFrozenMarshGrass01:31.3,LFrozenMarshDirtSlopes01:16.4,LSnow01:11.2,LFrozenMarshIce01:10.2,LSnowRocks01:5.8,LFrozenMarshGrass01NoGrass:5.6,LFrozenMarshLichen01NoGrass:3.9,LSnow02:2.7,LGrassSnow01:2.4,LCoastBeach01:2.2,LFrozenMarshLichen01:1.9,LRocks01NoRocks:1.6,LRiverMud01:1.3,LCoastBeachGrass01:0.6,LDirtPath01:0.6,LPineForest02:0.4,LDirt02:0.3,LRocks01:0.3,LPineForest01:0.3,LDirtSnowPath01:0.2,LCoastBeach02:0.2,LRiverbedEdge01:0.1,LCoastOceanFloor01:0.1,LGrassSnow01NoGrass:0.1,LDirt01:0.1}},
 {name:"Snow",region:"Snow",what:"the snow fields of the north",own:/^L(Snow|GrassSnow|DirtSnow)/i,ground:{LSnow01:66.4,LSnowRocks01:14.9,LSnow02:10.3,LGrassSnow01:3,LCoastBeach01:1.8,LDirtSnowPath01:0.8,LGrassSnow01NoGrass:0.5,LRocks01:0.4,LDirt02:0.3,LDirt01:0.3,LRiverbedEdge01:0.2,LFrozenMarshIce01:0.2,LRocks01NoRocks:0.1,LCoastOceanFloor01:0.1,LCoastBeachGrass01:0.1,LRiverMud01:0.1,LFieldGrass01:0.1,LCoastBeach02:0.1}},
 {name:"Beach",region:"Coast",what:"the northern coast",own:/^LCoast/i,ground:{LCoastBeach01:37.7,LSnow01:24.9,LSnow02:7.9,LSnowRocks01:5.7,LCoastOceanFloor01:5.4,LRocks01:3.3,LCoastBeachGrass01:3.1,LCoastBeach02:2.8,LGrassSnow01:2,LRocks01NoRocks:1.9,LRiverBottom01:1.1,LPineForest01:0.9,LRiverMud01:0.7,LDirt02:0.7,LCoastOceanFloor01NoGrass:0.6,LSnowRocks01wGrass:0.3,LDirt01:0.2,LDirtPath01:0.2,LDirtSnowPath01:0.2,LFrozenMarshIce01:0.2,LRiverBottom01NoGrass:0.1,LGrassSnow01NoGrass:0.1}},
 {name:"Ash",region:"VolcanicAsh0?",what:"Solstheim's ash lands (Dragonborn)",own:/^LVolcanicAsh/i,ground:{LVolcanicAsh01:38.8,LPineForest02NoGrass:7.4,LSnow01:7.2,LVolcanicAshRocks01:6.3,LCoastBeach01:6,LVolcanicAshTundra01:5.2,LVolcanicAsh02:5.1,LRocks01NoRocks:4.7,LVolcanicAsh03:3.7,LSnowRocks01:2.1,LVolcanicAshGrass01:1.9,LVolcanicAshRocks01_NoRocks:1.5,LSnow02:1.5,LTundra02:1.1,LPineForest01:1,LVolcanicAshTundra02:1,LVolcanicAshGrass01_NoGrass:0.9,LReachMossyRocks01NoRocks:0.8,LGrassSnow01:0.7,LVolcanicTundraDirt01:0.3,LDirtPath01:0.3,LVolcanicAshTundra03:0.3,LDirtSnowPath01:0.3,LRocks01:0.3,LCoastBeachGrass01:0.3,LPineForest02:0.2,LVolcanicAshTundra04:0.2,LPineForest03:0.1,LVolcanicTundraGravel01:0.1,LCoastOceanFloor01NoGrass:0.1,LVolcanicTundraDirt02:0.1,LVolcanicTundraDirt01NoGrass:0.1,LReachMossyRocks01:0.1,LCoastOceanFloor01:0.1}}
];
const ownerOf=name=>grassAreas.find(a=>a.own.test(name));
const areaNamed=name=>[...grassAreas,...meshPlaces.filter(p=>!p.whole)].find(a=>a.name.toLowerCase()===name.trim().toLowerCase());
const glob=p=>new RegExp('^'+p.replace(/[.+^${}()|[\]\\]/g,'\\$&').replace(/\*/g,'.*').replace(/\?/g,'.')+'$','i');
function namesRegion(header,area){
 const list=header.match(/^\[nmn_area:(.*)\]$/i)?.[1];
 return !!list&&list.split(',').map(r=>r.trim().replace(/^weather/i,'')).some(r=>r&&(r.toLowerCase()===area.region.toLowerCase()||glob(r).test(area.region)||glob(area.region).test(r)));
}
function newStyle(area){
 if(area.mesh)return newMeshes(area);
 const doc=ruleDocument(['; NMN Grass System, an area\'s style: '+area.name+' ('+area.what+'). Made with the Grass Mod Maker.',
  '; It goes in SKSE\\Plugins\\NMN_GrassSystem\\Areas\\'+area.name+', and the in-game menu lists it there by its file name.',
  '; Rules are written as in GrassRules.ini. What this file names grows as it says; the grass mod decides the rest.','',
  '[NMN_GrassRules]','; The area\'s own ground, wherever it lies.','',
  '[NMN_Area:'+area.region+']','; Ground the areas share: these lines hold in this area only.',''].join('\r\n'));
 doc.area=area;return doc;
}
const settingLine=/^\s*NMN_\w+\s*=/i;
function styleArea(doc){
 const regions=new Set(),owners=new Set();let main=false;
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('[')){main=raw.toLowerCase()===rulesSection;for(const a of grassAreas)if(namesRegion(raw,a))regions.add(a)}
  else if(main&&settingLine.test(raw))return null;
 }
 if(regions.size)return regions.size===1?[...regions][0]:null;
 for(const r of readGrounds(doc)){const g=resolveGround(r.key)[0],a=ownerOf(g?.name||r.key);if(a)owners.add(a)}
 return owners.size===1?[...owners][0]:null;
}
function namesGround(key,g){
 const form=key.match(/^(.+?)\s*\|\s*(?:0x)?([\da-f]{1,8})$/i);
 return form?(form[1]+'|0x'+form[2].slice(-6).padStart(6,'0')).toLowerCase()===g.key.toLowerCase():glob(key).test(g.name);
}
function cutArea(whole,area){
 const doc=newStyle(area),rows=readGrounds({lines:whole.lines,area}),world=rows.filter(r=>!r.section),inside=rows.filter(r=>r.section);
 const unread=rows.filter(r=>/[\\/]|\.dds$/i.test(r.key)).length;
 const bare=!unread&&listsGrow(whole)===false;
 const add=(g,section,rule)=>writeGround(doc,{key:g.key,index:null,section,density:rule?.density??0,mix:rule?.mix.map(m=>({...m}))??[]});
 const share=g=>area.ground[g.name]||0;
 for(const g of [...groundIndex.values()].sort((a,b)=>share(b)-share(a)||a.name.localeCompare(b.name))){
  const owner=ownerOf(g.name),everywhere=world.find(r=>namesGround(r.key,g)),here=inside.find(r=>namesGround(r.key,g));
  if(owner===area&&(everywhere||bare))add(g,'',everywhere);
  if(here)add(g,'area',here);
  else if(!owner&&/^Shared · (?!caves)/.test(g.group)&&(everywhere||bare&&share(g)>=commonGround))add(g,'area',everywhere);
 }
 return {doc,unread};
}
const commonGround=.3;
const grassSeasons=['Winter','Spring','Summer','Autumn'];
function fileParts(file){
 let name=file.replace(/\.ini$/i,'');
 const season=grassSeasons.find(s=>name.toLowerCase().endsWith('.'+s.toLowerCase()))||'';
 if(season)name=name.slice(0,-season.length-1);
 const whole=/(^|_)GrassRules$/i.test(name),meshes=/(^|_)MeshRules$/i.test(name);
 return {name:whole||meshes?name.replace(/_?(Grass|Mesh)Rules$/i,''):name,season,whole,meshes};
}
const modFolder='SKSE/Plugins/NMN_GrassSystem/';
function rulesPath(area,name,season){
 const tail=(season?'.'+season:'')+'.ini';
 return modFolder+(area&&!area.whole?'Areas/'+area.name+'/'+name:(name?name+'_':'')+(area?'MeshRules':'GrassRules'))+tail;
}
