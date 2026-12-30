"use strict";
const habitatPlants={},habitatLooks={};
(()=>{
 const part=(kind,parent,label,settings)=>[kind,parent,{label,...settings}];
 const stem=(p,length,extra={})=>part('stem',p,'Stalk',{length,width:.38,tilt:0,curve:1,...extra});
 const leaf=(p,count,length,width,extra={})=>part('leaf',p,'Leaf spray',{count,length,width,tilt:58,curve:1.2,...extra});
 const bloom=(p,petals,length,width,base,tip,extra={})=>part('flower',p,'Corolla',{petals,length,width,color:base,tipColor:tip,tilt:0,stalk:0,curve:1,cup:.48,...extra});
 const grain=(p,length,width,base,tip,extra={})=>part('head',p,'Seed capsule',{length,width,color:base,tipColor:tip,tilt:0,curve:0,...extra});
 const tuft=(count,length,width,extra={})=>part('grass',0,'Basal blades',{count,length,width,surface:1,...extra});
 function species(habitat,name,stiffness,parts,own={}){
  const key='nmn_'+name.toLowerCase().replaceAll(' ','_');
  habitatPlants[key]=habitat;
  newSpecimens[key]={name,habitat,parts,...own,motion:{stiffness,...own.motion}};
 }
 const alpine='Alpine and tundra',wood='Woodland floor',fen='Fen and riverbank',meadow='Meadow and verge';
 species(meadow,'Windward Silk',1.65,[
  tuft(24,16,1.05,{label:'Swept blades',comb:91,azimuth:6,centerTilt:38,tilt:55,curve:4.5,droop:.34,tuftRadius:10,taper:.65,cup:.08,twist:17,profile:[[.16,1],[.47,.94],[.82,.52]],color:'#28442c',tipColor:'#abc66c',keepMid:13,keepFar:7}),
  tuft(16,11,1.3,{label:'Low green mat',comb:67,azimuth:356,centerTilt:39,tilt:58,curve:3,droop:.31,tuftRadius:11,taper:.6,cup:.1,twist:-19,profile:[[.14,1],[.46,1],[.79,.65]],color:'#1e3928',tipColor:'#75984e',keepMid:8,keepFar:4}),
  tuft(8,17.5,.75,{label:'Sunlit tips',comb:95,azimuth:14,centerTilt:42,tilt:51,curve:4,droop:.32,tuftRadius:9,taper:.55,cup:.06,twist:23,profile:[[.16,.85],[.48,1],[.83,.56]],color:'#476239',tipColor:'#d1d886',keepMid:4,keepFar:2})]);
 Object.assign(newSpecimens.nmn_windward_silk.motion,{stemSway:.6,branchAmplitude:.25,flutterAmplitude:.04,flutterFrequency:2.4});
 species(wood,'Spider Lily',2.25,[
  ['stem',0,{label:'Bare flowering scape',length:61.5,width:.47,tilt:3,curve:1,color:'#506344',tipColor:'#8a8356'}],
  ['stem',1,{label:'Umbel spokes',arrangement:'tip',count:2,length:1,width:.22,curve:.5,keepMid:3,keepFar:3,color:'#905341',tipColor:'#ac3833'}],
  ['leaf',2,{label:'Swept scarlet tepals',arrangement:'tip',count:6,length:11,width:.4,tilt:71,curve:-6.25,cup:.2,twist:41,profile:[[.22,.55],[.55,1.1],[.82,.48]],keepMid:4,keepFar:3,color:'#b52829',tipColor:'#ff5444',surface:6}],
  ['stem',2,{label:'Long red filaments',arrangement:'tip',azimuth:23,count:5,length:9.6,width:.14,tilt:54,curve:-4.25,droop:-.16,keepMid:3,keepFar:2,color:'#c23231',tipColor:'#ff5f4b'}],
  ['head',4,{label:'Pollen tips',length:1.1,width:.37,tilt:83,curve:.05,color:'#e89b58',tipColor:'#efc174'}]
 ],{id:'spider_lily',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stiffness:2.25,branchAmplitude:1.2,flutterAmplitude:.5,flutterFrequency:3.7,foldLimitDegrees:32,stemSway:0}});
 species(meadow,'Violet Crown',1,[
  ['stem',0,{label:'Flower stems',arrangement:'ring',width:.34,tilt:26,curve:-10,keepMid:2,keepFar:2}],
  ['leaf',1,{label:'Stem leaves',count:5,length:9.5,width:2.1,tilt:68,curve:1.2,droop:.08,profile:[[.22,.55],[.506,.889],[.8,.55]],color:'#344e36',tipColor:'#678454'}],
  ['flower',1,{label:'Outer violet rays',length:8.5,width:.57,tilt:0,curve:.35,cup:.32,droop:.13,petals:8,stalk:0,color:'#693879',tipColor:'#ba70cb'}],
  ['flower',1,{label:'Raised inner rays',azimuth:17,length:7.5,width:.57,tilt:0,curve:1.75,cup:.42,petals:9,stalk:0,color:'#74408b',tipColor:'#d398d8'}],
  ['head',1,{label:'Golden disc',length:2.2,width:1.25,tilt:0,curve:0,color:'#bb843d',tipColor:'#f6d674'}]
 ],{id:'violet_crown',author:'NMN',license:'CC-BY-SA-4.0',motion:{branchAmplitude:0,flutterAmplitude:0,flutterFrequency:3,foldLimitDegrees:66,stemSway:0}});
 species(wood,'Blue Hydrangea',.05,[
  ['stem',0,{label:'Shrub canes',arrangement:'ring',length:32,width:.48,tilt:30,curve:-15,keepMid:2,keepFar:2}],
  ['leaf',1,{label:'Broad paired leaves',arrangement:'opposite',start:.27,end:.76,count:5,length:10,width:3.8,tilt:72,curve:1.2,cup:.5,profile:[[.23,.78],[.51,1.16],[.8,.56]],color:'#2f513d',tipColor:'#71916a'}],
  ['stem',1,{label:'Dome side branches',arrangement:'tip',count:6,length:3.8,width:.16,tilt:68,curve:1,keepMid:3,keepFar:2}],
  ['flower',3,{label:'Blue four-sepal florets',length:4,width:2.3,tilt:0,curve:.6,cup:.26,profile:[[.2,.5],[.62,1.3],[.85,1.08]],petals:4,joined:.04,stalk:0,color:'#426aa5',tipColor:'#96bbf3'}],
  ['flower',1,{label:'High lavender florets',azimuth:40,length:4.1,width:2.05,tilt:0,curve:3.7,cup:.6,petals:4,stalk:0,color:'#666ba5',tipColor:'#b2b9ec'}]
 ],{id:'blue_hydrangea',author:'NearMidnightNow',license:'CC-BY-SA-4.0',motion:{stiffness:.05,branchAmplitude:0,flutterAmplitude:.2,flutterFrequency:1.4,stemSway:1.7}});
 species(meadow,'Komoda Silvergrass',1.15,[
  tuft(17,58,1.65,{label:'Long silvergrass blades',tilt:72,centerTilt:10,tuftRadius:8,curve:12,droop:.17,color:'#646d4a',tipColor:'#b2ae7b',keepMid:8,keepFar:5}),
  stem(0,80,{label:'Leaning culms',count:4,arrangement:'ring',tilt:12,curve:4,width:.32,keepMid:3,keepFar:2,color:'#8b8b5f',tipColor:'#c6be8f'}),
  part('head',2,'Open silver panicles',{plume:true,sprays:17,spread:1.55,spikelets:3,length:31,width:4.7,tilt:20,curve:6,droop:.12,color:'#cabb95',tipColor:'#fff7dd'})
 ]);
 species(alpine,'Frostglass Gentian',1.8,[
  stem(0,12,{label:'Low flowering stems',count:4,arrangement:'ring',tilt:37,curve:1.6}),
  leaf(1,5,7,2,{label:'Clasping blue-green leaves',arrangement:'alternate',tilt:64,start:.12,end:.78,color:'#415d53',tipColor:'#8da67b'}),
  bloom(1,5,8,2.4,'#323882','#727be0',{label:'Fluted trumpets',joined:.64,cup:.85,curve:4}),
  bloom(1,5,5,1.1,'#e6e5bb','#abbefa',{label:'Pale throat folds',joined:.56,azimuth:36,cup:.8,curve:4}),
  grain(1,3.8,.5,'#ada552','#f3d87c')
 ]);
 species(wood,'Lantern Lily',1.25,[
  stem(0,57,{label:'Arched main stem',tilt:8,curve:5,width:.48}),
  leaf(1,10,14,2.35,{label:'Spiral lance leaves',start:.08,end:.68,tilt:74,curve:2,droop:.20,color:'#314d39',tipColor:'#74925d'}),
  stem(1,8,{label:'Flower pedicels',count:4,start:.70,end:.98,tilt:75,curve:2,droop:.25,width:.24}),
  bloom(3,6,6.6,2.15,'#a74a28','#ffbe65',{label:'Pendant amber bells',tilt:82,joined:.42,curve:3.4,cup:.7}),
  part('spadix',3,'Pendant anthers',{length:6.4,width:.55,tilt:82,curve:0,color:'#be7733',tipColor:'#77442c'})
 ]);
 species(fen,'Amethyst Flag',1.4,[
  tuft(12,37,2.5,{label:'Sword leaf fan',centerTilt:5,tilt:47,curve:4,tuftRadius:4,color:'#426454',tipColor:'#91a477'}),
  stem(0,45,{label:'Flower scapes',keepMid:3,keepFar:2,count:3,arrangement:'ring',tilt:15,curve:4,width:.42}),
  bloom(2,3,10,4.0,'#705086','#997dcc',{label:'Drooping falls',curve:2.2,droop:.85,cup:.35,profile:[[.22,.40],[.62,1.15],[.86,.8]]}),
  bloom(2,3,6.5,2.9,'#8069a5','#c6bae1',{label:'Upright standards',azimuth:60,curve:8,cup:.95}),
  bloom(2,3,5.6,.8,'#ce952c','#ffdf77',{label:'Gold beard stripes',curve:1.8,droop:.5,cup:.35}),
  leaf(2,2,10,2.0,{label:'Papery spathes',arrangement:'opposite',start:.66,end:.75,tilt:36,color:'#71855c',tipColor:'#a5a17b'})
 ]);
 species(meadow,'Wineheart Dahlia',1.45,[
  stem(0,41,{tilt:6,curve:2,width:.62}),
  leaf(1,8,13,3.6,{label:'Paired broad leaves',arrangement:'opposite',start:.14,end:.79,tilt:68,curve:1.8,cup:.45,color:'#365438',tipColor:'#7c9358'}),
  bloom(1,15,12,3.1,'#842344','#df6475',{label:'Layered crimson petals',layered:true,layers:5,wrap:.41,openness:.88,curve:2,cup:.8}),
  bloom(1,8,4.6,1.6,'#74213e','#e79868',{label:'Rolled inner petals',layered:true,layers:2,wrap:.72,openness:.32,cup:.7}),
  grain(1,3.6,.9,'#aa642a','#e8b851')
 ]);
 species(meadow,'Honeywheel Yarrow',1.5,[
  stem(0,48,{tilt:4,curve:1.5,width:.42}),
  stem(1,11,{label:'Spreading flower rays',count:4,arrangement:'ring',start:.86,tilt:60,curve:1,width:.20}),
  stem(2,3.6,{label:'Short umbel rays',count:3,arrangement:'ring',start:.96,tilt:39,width:.12,keepFar:1}),
  bloom(3,4,2.0,.95,'#ca9139','#f8d875',{label:'Golden flower buttons',curve:.8,cup:.5}),
  grain(3,1,.62,'#bb812c','#f0b848'),
  leaf(1,8,12,1.6,{label:'Narrow stem leaves',arrangement:'alternate',tilt:67,start:.10,end:.72,color:'#496a4c',tipColor:'#91a16b'})
 ]);
 species(alpine,'Frostwall stonecrop',1.6,[
  leaf(0,9,5,1.6,{label:'Outer succulent rosette',arrangement:'spiral',tilt:74,cup:.8,color:'#597a68',tipColor:'#a7ada1'}),
  leaf(0,6,3.8,1.25,{label:'Raised inner rosette',tilt:34,azimuth:29,color:'#709a82',tipColor:'#c28b83'}),
  stem(0,11,{tilt:12}),bloom(3,5,2.8,.86,'#cc9a4e','#ffdb79')]);
 species(alpine,'Snowbed avens',1.1,[
  ['stem',0,{label:'Stalk',length:14,width:.38,tilt:12,curve:2}],
  ['flower',1,{label:'Corolla',id:3,length:4.2,width:1.65,tilt:0,curve:1,cup:.48,petals:8,stalk:0,color:'#ecd589',tipColor:'#fff4cf'}],
  ['head',1,{label:'Seed capsule',id:4,length:2.3,width:1.5,tilt:0,curve:0,color:'#c19226',tipColor:'#f5cf53'}]
 ],{id:'snowbed_avens',motion:{stiffness:1.1}});
 species(alpine,'Scree cushion',2,[
  stem(0,6,{count:3,arrangement:'ring',tilt:55,curve:1}),leaf(1,3,3,1.4,{arrangement:'tip',tilt:77,color:'#536848',tipColor:'#9da27a'}),
  bloom(1,4,1.9,.85,'#a25d83','#edaac5',{label:'Cushion stars'})]);
 species(wood,'Rift starwort',.9,[
  stem(0,21),leaf(1,6,9,2.85,{label:'Whorl beneath flower',arrangement:'ring',start:.83,tilt:83,color:'#34593d',tipColor:'#92ae65'}),
  bloom(1,7,4.6,1.2,'#ded7a5','#fff9eb',{curve:.5}),grain(1,1.4,.65,'#b2973a','#ebc951')]);
 species(wood,'Amber woodberry',1.25,[
  stem(0,20,{count:2,azimuth:24,tilt:28,arrangement:'ring'}),leaf(1,4,7,2.65,{arrangement:'alternate',start:.2,end:.78,tilt:72,curve:.6,color:'#3a583c'}),
  grain(1,3.4,1.72,'#9e3b28','#eca553',{label:'Amber fruits',count:2,arrangement:'spiral',start:.83,end:1,tilt:72,surface:0})]);
 species(meadow,'Roadside milfoil',1.35,[
  stem(0,37),leaf(1,4,11,1.65,{arrangement:'alternate',tilt:50,twist:24}),
  stem(1,7,{label:'Umbel rays',count:4,arrangement:'tip',tilt:59,curve:1,keepMid:2,keepFar:2}),
  bloom(3,3,2.5,1.5,'#d6bf8d','#fff5d1',{label:'Cream florets'})]);
 species(meadow,'Copper flax',.68,[
  stem(0,31,{count:2,tilt:20,arrangement:'ring',curve:3}),leaf(1,4,6,.72,{start:.23,end:.76,tilt:39}),
  bloom(1,5,3.7,1.55,'#786a96','#9bbce9',{label:'Blue saucers',azimuth:17})]);
 species(meadow,'Honey spire',1.2,[
  stem(0,39,{curve:.8}),leaf(1,4,8.1,2.75,{arrangement:'opposite',start:.14,end:.6}),
  bloom(1,3,2.8,1.55,'#aa751e','#ffe367',{label:'Spiral of florets',count:6,arrangement:'spiral',start:.56,end:.96,tilt:74,stalk:1})]);
 species(meadow,'Verge starbur',1.7,[
  stem(0,28,{curve:2}),leaf(1,3,9,2.2,{twist:36,tilt:67,arrangement:'alternate'}),
  leaf(1,7,4.4,.55,{label:'Star of bracts',arrangement:'tip',tilt:75,color:'#6a7945',tipColor:'#b6a75c'}),
  part('spadix',1,'Violet seed crown',{length:5.8,width:2.2,tilt:5,curve:0,color:'#695875',tipColor:'#af88a1'})]);

 function grass(habitat,name,base,shape,colors,extra={}){
  const key='NMN_'+name.replaceAll(' ','_');
  const [h0,h1,w0,w1,spread,arch,bend,twist,dry,heads,stiff]=shape;
  lookPresets[key]={...lookPresets[base],ownTufts:false,NMN_TuftHeight:0,blurb:name+' · '+habitat,NMN_HeightMinUnits:h0,NMN_HeightMaxUnits:h1,NMN_WidthMinUnits:w0,NMN_WidthMaxUnits:w1,NMN_RootSpreadUnits:spread,NMN_Curvature:arch,NMN_BendAtTip:bend,NMN_Twist:twist,NMN_DryGrassMix:dry,NMN_SeedHeads:heads,NMN_Stiffness:stiff,
   NMN_RootColor:colors[0],NMN_TipColor:colors[1],NMN_DryRootColor:colors[2],NMN_DryTipColor:colors[3],...extra};habitatLooks[key]=habitat;
 }
 grass(alpine,'Scree Needles','Steppe',[9,19,.38,.65,5,.42,.9,8,.22,0,2.3],['#43554e','#80998c','#786b53','#b8ab88']);
 grass(alpine,'Tundra Oat','DryStalks',[31,61,.62,1.15,11,.72,.8,22,.61,0,1.3],['#666e49','#aca55c','#82633e','#d2b577'],{NMN_HeadWidth:2.8});
 grass(alpine,'Windcombed Straw','Steppe',[17,34,.65,1.2,22,1.6,.28,44,.76,0,.84],['#686c49','#aca666','#88683e','#d2be85']);
 grass(wood,'Pine Needle Grass','Sedge',[13,31,.4,.74,10,1.34,.64,13,.19,0,.92],['#263d32','#6b8551','#50432e','#97835c']);
 grass(wood,'Shade Ribbons','Curly',[19,43,1.55,2.8,16,1.56,.47,33,.12,0,.72],['#213d36','#638d60','#56503e','#8a8259'],{NMN_Taper:.38});
 grass(wood,'Glade Hairgrass','Meadow',[30,66,.35,.64,15,.92,.82,6,.3,0,.85],['#34513c','#9ca674','#75613c','#c6b883'],{NMN_HeadWidth:1.2});
 grass(fen,'Blackwater Rush','Reeds',[56,98,.52,.91,7,.19,.93,1,.16,0,2.7],['#304d3e','#779268','#645743','#ac9974'],{NMN_HeadWidth:1.8,NMN_HeadLength:.07});
 grass(fen,'Floodbank Swords','Reeds',[38,75,1.7,3.1,10,.83,.76,9,.18,0,1.85],['#325c4b','#82a85c','#666244','#acaa6c']);
 grass(fen,'Peat Fountain','Sedge',[21,47,.72,1.36,4,1.82,.46,19,.43,0,1.17],['#465d3d','#869647','#75563a','#b49a54']);
 grass(meadow,'Windward Turf','Meadow',[12,19,1,1.55,13,1.97,.04,13,.12,0,1.45],['#284329','#a4bf65','#575631','#cfc47b'],
  {NMN_ClumpCoherence:.45,NMN_ClumpSizeVariation:.12,NMN_CurvatureVariation:.15,NMN_Taper:.63,NMN_TipWidth:.02,NMN_RootShade:.37,NMN_ColorPatches:.68,NMN_ColorVariation:.72,NMN_Sheen:.28,NMN_Translucency:.43});
 grass(meadow,'Hayfield Foxtail','Wheat',[36,65,.66,1.3,14,.65,.73,12,.42,0,1.22],['#42633a','#a4a65c','#806542','#d3b36a'],{NMN_HeadLength:.15,NMN_HeadWidth:3.5});
 grass(meadow,'Trackside Mat','Lawn',[8,17,1,1.95,27,.84,.42,19,.37,0,1.38],['#4e6336','#8d9a50','#7d704a','#baaa71']);
 grass(meadow,'Summer Quaking Grass','Meadow',[33,72,.36,.82,18,1.26,.8,31,.48,0,.6],['#536e48','#b3b773','#8d724a','#d3bc88'],{NMN_HeadLength:.08,NMN_HeadWidth:3.3});
})();
