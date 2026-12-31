"use strict";
const meshFolders=["landscape\\mountains",
 "landscape",
 "landscape\\roads",
 "dungeons",
 "dlc02\\landscape",
 "dungeons\\imperial",
 "dlc01\\landscape",
 "dlc02\\landscape\\trees",
 "landscape\\trees",
 "dungeons\\dwemerruins",
 "dungeons\\ships",
 "architecture\\farmhouse",
 "landscape\\dirtcliffs",
 "dungeons\\mines",
 "dlc02\\dungeons\\dwemer",
 "clutter\\stockade",
 "architecture\\solitude",
 "architecture\\highhrothgar",
 "dungeons\\caves",
 "dlc01\\architecture\\snowelfruins",
 "architecture\\windhelm",
 "architecture\\riften",
 "clutter\\hay",
 "architecture\\whiterun",
 "architecture\\skyhaventemple",
 "clutter\\woodfires",
 "dlc01\\dungeons\\castle",
 "architecture\\winterhold",
 "dlc02\\architecture\\telvannitower",
 "architecture\\falmer hut",
 "dlc02\\dungeons\\apocrypha",
 "dlc01\\landscape\\trees",
 "architecture\\tents",
 "clutter\\firewood",
 "dungeons\\riften",
 "clutter\\common",
 "dlc02\\architecture\\ravenrock\\redoran",
 "dlc02\\architecture\\ravenrock",
 "clutter\\bones",
 "clutter\\falmertotems",
 "furniture\\bedroll",
 "dlc02\\architecture\\ravenrock\\bulwark",
 "dlc02\\architecture",
 "architecture\\markarth",
 "clutter\\containers",
 "clutter",
 "clutter\\ruins",
 "dungeons\\nordic",
 "clutter\\statues",
 "clutter\\carts",
 "dlc01\\architecture\\falmerbridge",
 "dlc02\\architecture\\thirsk\\meadhall",
 "landscape\\grass",
 "dlc02\\clutter",
 "dlc02\\architecture\\edgetrim",
 "furniture\\prisonercarriage",
 "_byoh\\clutter\\resources",
 "dlc02\\furniture",
 "dlc01\\architecture\\falmerhut",
 "dungeons\\azurasstar",
 "clutter\\blacksmith",
 "furniture\\noble"];
const meshKinds={
 "Farmhouses and thatch":[
  ["Thatch03","inn01",11], ["WoodWalkway01","lumbermill01",11], ["WoodPost02","inn01",11], ["StoneWall01","stonewallendr01",11],
  ["Roof01","lumbermill01",11], ["Thatch02","inn01",11], ["Ivy01","treepineforestlog02",11], ["Pelt01","bedrollhay01",11], ["WoodWall01","smith01",11],
  ["StoneFloor01","dlc1inndestroyed01",11], ["Pelt02","peltfloor02",11], ["Rope01","lumbermill01",11], ["Pelt03","peltfloor03",11]
 ],
 "Roads":[
  ["Road01","roadcurvelong45r01",2], ["road01snow01","roadstraight01",2], ["road01fallforest01","roadstraight02",2], ["road01reach01","bridge01",2],
  ["RoadDetails01","bridge01",2], ["FalmerBridge_D","falmerbridgesegment",50]
 ],
 "Logs, stumps and branches":[
  ["DLC2TreePineForestBranchCompSnowH","dlc2treepineshortheavysnow",7], ["TreePineForestBranchComp","treepineforestuprooted01",8],
  ["TreePineForestBarkComp","treepineforestlog01blank",8], ["TreePineForestBranchCompSnow","treepineforeststump01snow",8],
  ["ReachTreeBranch01","reachbranchpile01",8], ["TreePineForestBranchCompAsh","treepineforestbroken06",7],
  ["TreePineForestBarkCompSnow","treepineforestlog01snow",8], ["TundraDriftWoodBark01","tundradriftwood02",8],
  ["TreePineForestBranchCompAshL","dlc2treepineforestlogsm01ash",7], ["TundraDriftWoodBranches01","reachbranchpile01",8],
  ["TreeAspenAddOn01","treeaspenstump01",8], ["TreePineForestAddOn01","treepineforestlog02blank",8],
  ["TreePineForestBarkCompAsh","dlc2treepineforestlog01ash",7], ["TreePineForestBarkCompAshL","dlc2treepineforestlog01ash",7],
  ["TreePineForestCut01","milllogpile",8], ["TreeAspenBranchComp","treeaspenlog01",8], ["TreeAspenWinterBranchComp","dlc1treewinteraspensnow01",31],
  ["TreeAspenBarkComp","treeaspenlog01",8], ["TreePineForestStumpDirt01","treepineforestuprooted01",8],
  ["TreePineForestAddOns01Ash","dlc2treepineforestlog02ash",7], ["TreePineForestBranchCompSnowL","treepineforestlog02",8],
  ["TreePineForestBarkCompSnowL","firewoodpilelarge01",8]
 ],
 "Mountains, cliffs and rocks":[
  ["MountainSlab02","mountaincliff02",0], ["MountainSlab01","mountaincliff02",0], ["Snow01","mountaintrim01",1],
  ["mountainslab02mask","mountaincliffslope",0], ["mountainslab01mask","mountaintrim02",0], ["DirtCliffs01","dirtcliffs05moss",12],
  ["DLC2BasaltColumnSingle","dlc2cliffbasaltstraight",4], ["DirtCliffsRoots01","dirtcliffs01",12], ["Snow02","winterholdextcenter01",1],
  ["dlc2road01ash01","roadstraight01",4], ["DLC2BasaltTop","dlc2cliffbasaltstraight",4], ["dirtcliffs01mask","tundrapond01",12]
 ],
 "Ground on rocks, cliffs and mounds":[
  ["Dirt02","roadstraight01",1,"LDirt02"], ["FieldGrass01","rocktundraland02",1,"LFieldGrass01"], ["snow01landscape","snowdriftl02",1,"LSnow01"],
  ["CoastBeach01","mountaintrim01",1,"LCoastBeach01"], ["pineforest02","mountaintrim01",1,"LPineForest02"],
  ["ReachGrass01","mountaintrim01",1,"LReachGrass01"], ["FallForestGrass01","mountaincliffslope",1,"LFallForestGrass01"],
  ["Rocks01","rockpilel01",1,"LRocks01"], ["VolcanicTundraDirt01","volcanicsteampool02",1,"LVolcanicTundraDirt01"],
  ["SnowRocks01","mountaintrim02",1,"LSnowRocks01"], ["tundra01","rocktundraland02",1,"LTundra01"], ["reachdirt01","mountaintrim01",1,"LReachDirt01"],
  ["volcanic_ash_01","dlc02ashdunevolcash01m01",4,"LVolcanicAsh01"], ["FallForestDirt01","mountaintrim01",1,"LFallForestDirt01"],
  ["TundraRocks01","mountaintrim01",1,"LTundraRocks01"], ["ReachMoss01","mountaintrim01",1,"LReachMoss01"],
  ["RiverMud","mountaintrim01",1,"LRiverMud01"], ["coastoceanfloor01","mountaintrim01",1,"LCoastOceanFloor01"],
  ["RiverbedEdge","mountaintrim01wet",1,"LRiverbedEdge01"], ["riverbottom","mountaintrim02",1,"LRiverBottom01"],
  ["PineForest01","mountaintrim01",1,"LPineForest01"], ["FieldGrass02","dirtcliffscornerin01",1,"LFieldGrass02"],
  ["FrozenMarshIce01","frozenmarshicefloel01",1,"LFrozenMarshIce01"], ["fallforestrocks01","mountaintrim01",1,"LFallForestRocks01"],
  ["frozenmarshgrass01","dirtcliffscornerout01",1,"LFrozenMarshGrass01"], ["fallforestleaves01","rockpilel03",1,"LFallForestLeaves01"],
  ["volcanic_ash_tundra_01","mountaintrim01",4,"LVolcanicAshTundra01"], ["VolcanicTundraDirt02","volcanicsteampool02",1,"LVolcanicTundraDirt02"],
  ["ReachMossyRocks01","mountaintrim01",1,"LReachMossyRocks01"], ["Dirt01","mountaintrim01",1,"LDirt01"],
  ["volcanic_ash_03","rockcliff02",4,"LVolcanicAsh02"], ["MineralPoolTerrace","mineralpoolbig01",1,"LVolcanicTundraMineralPool01"],
  ["dirtsnowpath01","rockanimalden01",1,"LDirtSnowPath01"], ["frozenmarshlichen01","rockpilel02",1,"LFrozenMarshLichen01"],
  ["grasssnow01","rockcliff07",1,"LGrassSnow01"], ["VolcanicTundraMinerals01","volcanicsteampool02",1,"LVolcanicTundraMinerals01"],
  ["PineForest03","mountaintrim01",1,"LPineForest03"], ["VolcanicTundraRocks01","rockcliff08",1,"LVolcanicTundraRocks01"],
  ["volcanic_ash_04","dlc2cliffbasaltmound",4,"LVolcanicAshGrass01"], ["CaveBaseGround01","cavegfloor01",18,"LCaveDirt"],
  ["volcanic_ash_tundra_04","dirtcliffs03moss",4,"LVolcanicAshTundra04"], ["frozenmarshdirtslopes01","rockpilel04",1,"LFrozenMarshDirtSlopes01"],
  ["coastbeachgrass01","rockpilem01",1,"LCoastBeachGrass01"], ["volcanic_ash_tundra_02","rockcliff08",4,"LVolcanicAshTundra02"],
  ["DirtPath01","bedrollhay01",1,"LDirtPath01"], ["MineFloorDirt01","mineoregold03",13,"LMineFloorDirt01"],
  ["VolcanicTundraGravel01","giantcampfire01off",1,"LVolcanicTundraGravel01"]
 ],
 "Nordic ruins":[
  ["RidgedStone02a","nortmpextplatmid01",3], ["RidgedStone05","nortempleexterior01",3], ["RubblePile02","norextrubblepile04",3],
  ["RidgedStoneStairs01","nortmpextplatstairmid01",3], ["RidgedStone06","norextwallbg1way01",3], ["RidgedStone08","dragonmoundbase",3],
  ["RottingWood01","nortowerruinsinttopfloor01",3], ["SkyHavenRoof01","casextfrontrighttower01",24], ["RidgedStoneFloor01","norrmsmfloorraised01",3],
  ["RidgedStoneFloor02","nordwelling04extbasea",3], ["SkyHavenFloorStones01","skyhavenexteriorfacade01",24], ["RubblePile01","norrubblepile04",3],
  ["MossDirtPile01","norrmsmfloorraised01",3], ["RidgedStoneFloor03","nordwelling01inta01",3], ["RidgedStone01","norrubblepiece01",3],
  ["PlatedRoof","orcawningfull01",3], ["LeatherHide01","hagravenhouse01",3], ["RidgedStoneWall02","norplatmid01",3],
  ["SkyHavenFloor01","skyhavenrubblepile01",24], ["RidgedStone07","norrunicamphitheatre01",3], ["RuinsDragonStatue02","ruinsdragonstatuemetal03",47],
  ["RuinsDragonStatue01","ruinsdragonstatue01",47], ["DryOakPost01","norrmshaftbeam01",3], ["DetailOvergrowth01","norvinefloor01nocol",3],
  ["SkyHavenStoneDetails","skyhavenexteriorfacade01",24], ["SkyHavenStones01","skyhaventmpextplatcorout01",24],
  ["SkyHavenStoneFlat01","skyhavenexteriorfacade01",24], ["RuinsGateTrap","ruins_trapdoor01",47], ["RuinsDoor01","nordoorsmload02",47]
 ],
 "Imperial forts":[
  ["ImpExtFloor01","impextbldgmid01",5], ["ImpExtRubble01","impextrubble01",5], ["ImpWall05","impexttower01",5], ["ImpExtWall01","impextrubble01",5],
  ["ImpWall05Ice","impexticestairs01",5], ["ImpExtWall01Ice","impexticerubble01",5], ["ImpFloorMuddy01","impfloorpiece02",5],
  ["ImpWood01","impextrubble05",5], ["ImpFloorStone01","impextbldgsecondcorner01",5], ["ImpDirt01","impextfloorchunk02",5],
  ["ImpWall04","impexttowershellstairs01",5], ["ImpWall06","impextlighthouse01",5]
 ],
 "Dwemer ruins":[
  ["DweStoneFloor04","dweplatbgwall01",9], ["DweMetalTiles01","dwefacadetowerroof01",9], ["DLC2DweOnyxFlatSquare01","dlc2dweplatbgwall01",14],
  ["DweRockDesigns01","dwerubblepile04",9], ["DweStoneBorders03","dweplatbgstairsingle01",9], ["DweStoneFloor02","dwefloorraised01",9],
  ["DweStoneStairs01","dweplatbgstairsingle01",9], ["DweStoneWall01","dwefacadefreeexbg01",9], ["DweStoneRubble01","dwefloorrubbleflat01",9],
  ["DweMetalSheet01","dweobservatoryexteriordome01",9], ["DLC2DweBronzeDesign01","dlc2dwereadrmextdome01",14], ["DweMetalBars01","dweptnwallhalf01",9],
  ["DweMetalTiles03","dweobservatoryexteriordome01",9], ["DweMetalTiles02","dweobservatoryexteriordome01",9],
  ["DLC2DweOnyxFlatSquare02","dlc2dwefacadetowerarch1x4hall",14], ["DweStoneBlocks03","dwecluttercolmlarge01",9], ["DweDeco01","dwerubblepile06",9],
  ["DweMetalTiles01alt","mrkcwexttower01",9]
 ],
 "Towns and other buildings":[
  ["HHSteps02","hhsteps17",17], ["SERuinsMarble01","seruinstemplefacade01",19], ["SERuinsFloor01","seruinswaygateplatform01",19],
  ["SERuinsRubble01","seruinscolumnrubbles02",19], ["WinterholdFloor01","winterholdexttower01",27], ["TelCap01","dlc2telvannitowermain01",28],
  ["FalmerHut","falmerbridgethin",29], ["WinterholdFloor02","winterholdexttower01",27], ["HHFloor01","highhrothgarfloor01",17],
  ["SERuinsWall01","seruinstemplefacade01",19], ["HHWall01","highhrothgarentrance01",17], ["Redoran03","redorantemple01",36],
  ["DLC2RRThatch01","dlc2rrbuilding03",37], ["DLC2RRBulwarkFloor01","rrruinstemp01",41], ["TelBigRoots01","dlc2telvannitowermain01",28],
  ["DLC2RRPlanks01","dlc2rrdockstr01",37], ["RedoranFloor01","redoranbasecenter01",36], ["TelMushroomTop01","dlc2telvannitowermain01",28],
  ["WinterholdWall02","winterholdextring01",27], ["RieklingBridge_D","dlc2rieklingstand02",42], ["TelWoodTile01","dlc2telvannigourdhouseramp01",28],
  ["HHSteps01","highhrothgartowerfloor",17], ["HHwin01","highhrothgarentrance01",17], ["DLC2RRBulwark01","dlc2rrbulwarkangletemp01",41],
  ["DLC2RRBulwark03","dlc2rrbulwarkentrytemp01",41], ["DLC2RRBuildings02","dlc2rrbuilding03",37], ["Redoran02","redoranhut04",36],
  ["TelStairs01","dlc2telvannigourdhouseramp01",28], ["DLC2ThirskRoof01","dlc2thirskmeadhallexterior01",51], ["HHTrim01","highhrothgartowerfloor",17],
  ["Redoran01","redorantemple01",36], ["WoodEdgeTrim01","dlc2treepineforestlogsm01ash",54], ["TelMushroomCap01","dlc2telvannigourdhouseext02",28],
  ["RieklingTent_D","dlc2rieklingbridge01",42], ["DLC2ThirskBeam01","dlc2thirskmeadhallexterior01",51], ["FalmerHut02_D","falmerhut02",58],
  ["SERuinsBronzeInlay01","seruinscolumnrubbles02",19], ["DLC2_RieklingStand_D","dlc2rieklingstand01",42]
 ],
 "Ships, camps, mines and clutter":[
  ["ShipWoodFloor01","shipwrecklarge03",10], ["MineOre01","mineoreiron01",13], ["StockadePlanks01","stockadescaffoldtop0sided01",15],
  ["ShipWood01","shipwrecklarge03",10], ["ShipWoodSide01","shipwrecklarge03",10], ["Hay01","haymoundl01",22], ["StockadeWood01","stockadeleanto01",15],
  ["Ash01","burntrubble04",25], ["stockadeplanks01snow","stockadescaffoldtop0sided01b",15], ["ShipRoof01","shackroofside01",10],
  ["MineRockWall03","mineoreiron01",13], ["ShipWoodFloor03","shiplargekatariah02",10], ["stockadewood01snow","stockadeleanto01",15],
  ["LargeNordTent01","largenordictent01",32], ["Firewood01","firewoodpilelarge01",33], ["Dresser01","commontable01",35],
  ["SmallNordTent","smallnordictent01",32], ["MammothRibcage","mammothribcagebroken",38], ["LargeImperialTent","largeimperialtent01",32],
  ["FalmerTotem","falmerbridgethin",39], ["Bedroll01","bedroll01",40], ["StockadeExtra01","stockadetower01",15], ["MammothSkull","mammothskull1",38],
  ["Chest01","chest01",44], ["GiantPaint","giantobelisk02",45], ["ShipWood02","shiplargekatariah02",10], ["RuinsTable01","ruinsfurniturerubble15",46],
  ["cratewood01weathered","cratesmalllong01",35], ["SmallImperialTent","smallimperialtent",32], ["StatueTalos01","statuetalos01",48],
  ["HandCart01","handcart01wheel",49], ["WoodFires01","campfire01landburning",25], ["RuinsChair01","ruins_altar01",46], ["Barrel01","barrel01",45],
  ["RuinsChest","ruins_largechest",46], ["Barrel02","barrel02",45], ["cratewood03weathered","cratesmalllong03",35],
  ["GiantWoodFires01","giantcampfire01burning",25], ["CrateWood02","cratesmall02",35], ["ShipRope01","shipwrecklarge03",10],
  ["CrateWood01","cratesmall01",35], ["RuinsFloorLamp","ruinsfurniturerubble15",46], ["CrateWood03","cratesmalllong03",35],
  ["SkeeverNest01","skeevernestmound02",45], ["PrisonerCarriage01","prisonercarriage01static",55], ["claydeposit03","claypilem01",56],
  ["ClayDeposit01","claypilem01",56], ["BeeHive","beehive01",45], ["MineRockWall02","mineoreiron01",13], ["ShrineofAzura","shrineofazura01",45],
  ["RuinSconceWall","ruinwallsconce01",46], ["cratewood02weathered","cratesmall03",35], ["FurnitureWood01","uppertable01",45],
  ["claydeposit05","claypilem01",56], ["MineWood01","minedoorload01",13], ["Rug03","rug07",35], ["ShipGoldenMetal01","shiplargekatariah02",10],
  ["MetalCage01","metalcagelongsingle01",35], ["BlacksmithWorkbenchTop01","blacksmithworkbench01",60], ["MiscBag01","miscsacklargeflat02",44],
  ["MehrunesStatue01","shrinemehrunes01",45], ["NobleFurnTable01","nobletablelongbench02",61], ["Rug02","rug03",35], ["RuinSconce","ruinsconce01",46]
 ],
 "Other places":[
  ["CastleFloorStone03","casplatmid01",26], ["CastleWallStone05","casexttowerwall01",26], ["CastleRubblePile02","casfloorrubbleflat01",26],
  ["LightMattWall02","apocontrolring01",30], ["CastleRubblePile01","casrubblepile04",26], ["DarkStoneFloor01","apoexttowerbase01",30],
  ["RatwayBMudFloor02","helgenmud01",34], ["RatwayBWall01","helgenmud01",34], ["DarkStoneStair01","apoexttowerbase01",30],
  ["CastleWallStone01","casextfrontrighttower01",26], ["DarkMatWall02","apoexttowerbasedias01",30], ["CastleStairStone01","casplatstair01",26],
  ["CastleWallStone02","casextmaintower01",26], ["DarkMatWall01","apoexttowerbase01",30], ["RatwayBMudFloor01","burialcairn03",34],
  ["CastleWallStone04","casrubblepile04",26], ["RatwayWall01","rtplaza03",34], ["RocksGrass01","dlc02ashdunevolcash01m01",52],
  ["DLC2HeartStoneRock01","dlc2heartstonerock01",53], ["CaveBaseWall05","cavegboulderl01",18], ["DLC02StalhrimOre","dlc2stalhrimpile",53],
  ["DLC2DarkElfFurniture01","dlc2darkelftable01",57], ["CaveBaseWall04","cavegshaftwall01",18], ["AzuraCrystal01","blackreachcrystall01",59],
  ["DLC2DarkElfUrn01","dlc2darkelfurn01",53]
 ],
 "Ice":[
  ["GlacierSlab","glacierendlg01",1], ["IceFloes","icefloes01",1], ["IceLakeSurface","dlc01frozenlake01",6], ["IceWall01","dlc1icewallchunk01",6],
  ["IceFrozen01","caveifceiling01",18], ["Icicle","iciclebigclump",1]
 ],
 "Whiterun":[
  ["WRCityWall01","wrwallstrup128",23], ["WRStoneMortar01","wrwalltierdivide01",23], ["WRWoodPlanks01","wrscafstr02",23],
  ["WRRoofINT01","shipwrecklarge03",23], ["WRStoneBlocks01","wrcastlestonetower01",23], ["WRStoneFloor02","wrcompanionbase01",23],
  ["WRWoodPlanks03","wrstablestr01",23], ["WRWoodBeam01","wrcastlemainbuilding01",23], ["WRSlate02","wrcastlestonetower01",23],
  ["WRDragonTile01","wrhousemeaderywarehouse01",23], ["WRWoodLattice01","wrhouseshack02",23], ["WRstonebase01","wrstableplatend01",23],
  ["WRBaseDirt01","wrterwind01",23], ["WRStockade01","civilwarrubble04sol",23], ["WRTrims01","wrtempleofk01",23],
  ["WRSlate01","wrmainroadplains02",23], ["WRBrazier01","wrbrazier01",23], ["WRDragonCarvings01","wrwalltotem01",23],
  ["WRFieldGrass01","wrulfberhplatform01",23], ["WRRoofSlate01","wrcastlestonetowertop01",23], ["WRShipPanel01","wrjorvaskr01backporch01",23],
  ["WRWoodBeam02","wrjorvaskr01",23], ["WRTrellisVines01","wrtrelliscomplete01",23], ["WRMarketStallRoof01","wrmarketstand01",23],
  ["WRDirtbase","rockshelf01",23], ["WRStoneFloor01","wrgreathouseplatform02",23], ["WRCHBanner01","wrjorrvaskrrugstr01",23]
 ],
 "Solitude":[
  ["SStoneFloor01","scastle",16], ["STrims02","scastle",16], ["SGrass01","solitudebase",16], ["SstoneWall02","scastle",16],
  ["SWoodBeam01","civilwarrubble04sol",16], ["STrims01","sbluepalace",16], ["SFloorHouse01","spatiowall02",16], ["Ssteps01","scastle",16],
  ["SWoodFloor01","slumbermill01",16], ["SRoofSlate01","sthalmorembassy",16], ["SstoneWall","solitudebasemarket",16], ["Ssteps02","swindmill",16],
  ["SMill01","farmhousewindmill",16], ["SStoneFloorTrim01","solitudebase",16], ["SDragonTile01","sbardscollege",16], ["SDirt01","scastlewall07",16],
  ["SStoneBase01","smuseleum",16], ["SRoofBlueMetal01","sbluepalace",16], ["SWoodDet01","smarketstalltop",16]
 ],
 "Markarth":[
  ["MrkStoneHorz01","mrkfrontwallmain02extt01",43], ["MrkTileSlates01","mrkfrontwalldam02ext",43], ["MrkStairsChunky01","mrkfrontwallmain02ext",43],
  ["irondoor2","dwefarm01ext",43], ["MrkWalkwaysA01","mrkvendorsq01",43], ["MrkColm01","dwerubblepile04",43], ["MrkStoneFloor01","mrktemplecrag01",43],
  ["MrkStoneBlocks03","mrkmines01",43], ["MrkWood01","prisonercarriage01static",43], ["MrkWood02","largenordictent01",43],
  ["MrkStoneBorders03","markarthdwarftower01city",43], ["MrkMetalA01","mrktempleroof01",43], ["MrkDirt02","mrkriverbaselower",43],
  ["MrkRockDesigns01","mrkblocka01",43], ["MrkBaseStoneB02","giantmortar",43], ["MrkStoneBlockLarge01","mrkhousingplayerslod",43],
  ["MrkThirds01","mrkmillbase01",43], ["MrkDeco01","markarthdwarftower01city",43], ["MrkColumnNepo01","mrkkeepdoorwaymain01",43],
  ["MrkInnWindows01","mrkfrontwallintbldg01b",43], ["MrkMossDirt01","mrkdocksideland01",43], ["MrkTemplePart01","mrktempleroof01",43],
  ["crackrock4b","mrkkeepbalcony02",43], ["MrkMtSlab03","mrkdocksideland01",43], ["crackrock4var3","mrkvendorsq02",43],
  ["MrkBaseStoneDesigns05horiz","mrktempledome01",43], ["MrkBaseStoneDesigns04horiz","mrktempleroof01",43],
  ["MrkSlateSteps02","mrkvendorsqbridge01",43], ["MrkBaseStoneB01lite","mrkvendorsqbridge01",43]
 ],
 "Riften":[
  ["RiftenRoofShingles01","goldenglowestate01",21], ["RiftenCanalPlanks01","dockstrsol01",21], ["RiftenLogDetails01","rtcivilwartower01",21],
  ["RiftenStoneDetail01","rttempleplaza01",21], ["RiftenStoneWall02","rtwarehouse01",21], ["RiftenBrickInset01","rtkeep01",21],
  ["RiftenHousePlanks01","rttempleofmara01",21], ["RiftenPlazaBrick02","rtplaza02",21], ["RiftenCanalWood01","dockstrsol01",21],
  ["RiftenPlazaBrick01","rtplaza01",21], ["RiftenShinglesAlpha01","rthaelgasbunkhouse01",21], ["RiftenLogSiding01","rtshadowbacking01",21],
  ["FishingNet01","fishrack02",21], ["RiftenStoneWall01","rtmercerfreys01",21], ["RiftenDirt01","rtplaza01",21],
  ["RTMarketStallRoof01","rtmarketstall01",21]
 ],
 "Windhelm":[
  ["WHoutwall","whdocks1",20], ["WHslateroof","whpalace2",20], ["WHlargeloosestone","whouterwall1",20], ["WHtrimstone2","whouterwall1",20],
  ["WHstoneflat2","windhelmbridge",20], ["WHdirtbrick","windhelmbridge2",20], ["WHtrimstone1","whstonetops",20],
  ["WHoldcrackedbrick2","whprison01",20], ["WHstreetstone01","whdocks2",20], ["WHouterheadbust","whdockwarehouse",20],
  ["WHstonefloor","windhelmbridge2",20], ["WHroughgroundmud","whprisonwall01",20], ["WHstairblocks","whgqground",20],
  ["WHwoodboards01","whgrayquarter06",20], ["WHblocktrimcaps","whpalace3",20], ["WHstoneroughsurface","whdocks2",20], ["WHtgn","whgate2",20],
  ["WHwoodbase01","whpalace1",20], ["WHflatiron1","whfirebrazier01",20], ["WHroughground","whmarket01",20], ["WHruinstone","whvalunstrad23",20],
  ["WHvstone","whvalunstrad5",20], ["WHtalosbrick","whtempletalos2",20], ["WHwoodboards02","whgrayquarter04",20],
  ["WHstoneflattrim","whfreewall01",20], ["WHtombstone","whlanddead8",20], ["WHoldcrackedbrick","whstonequarterhouses01",20],
  ["WHblockoldsmall","whviolagiorano",20], ["WHMarketStallRoof01","whmarketstall01",20], ["WHroofbird01","whhjerim1",20],
  ["WHlargeloosestone2","whlandfront",20], ["flagstepsuv","whclancruelsea",20], ["WHblockdecotrim","whgrayquarter01",20],
  ["WHwoodbeams","whgrayquarter04",20]
 ],
};
const cityTextures={
 Whiterun:{own:{WRFieldGrass01:22.6,WRStoneFloor02:19.4,WRCityWall01:9.5,WRStoneBlocks01:6.5,WRSlate02:4.4,WRstonebase01:3.3,WRStoneMortar01:2.2,WRWoodBeam01:2,WRWoodPlanks01:1.7,WRRoofSlate01:1.7,WRBaseDirt01:1.5,WRShipPanel01:0.8,WRDragonTile01:0.6,WRWoodPlanks03:0.5,WRTrims01:0.3,WRWoodBeam02:0.3,WRSlate01:0.3,WRBrazier01:0.2,WRTrellisVines01:0.2,WRMarketStallRoof01:0.1,WRDragonCarvings01:0.1,WRStoneFloor01:0.1},
  shared:{MountainSlab02:13.9,FieldGrass01:3.3,MountainSlab01:2.4,Dirt02:0.9,TundraRocks01:0.4,Rocks01:0.3,tundra01:0.2,WRDirtbase:0.1,WRStockade01:0.1,Barrel01:0.1,StatueTalos01:0.1}},
 Solitude:{own:{SStoneFloor01:33.2,STrims02:18.7,SGrass01:10.9,STrims01:5,SstoneWall02:2.6,SDragonTile01:2.2,SRoofSlate01:1.7,SWoodBeam01:1.6,SFloorHouse01:1.3,SRoofBlueMetal01:0.9,Ssteps01:0.7,SStoneFloorTrim01:0.2,SDirt01:0.1,SWoodDet01:0.1,SStoneBase01:0.1},
  shared:{MountainSlab02:15.9,Dirt02:1.3,MountainSlab01:1.1,SstoneWall:0.8,pineforest02:0.3,Road01:0.2,WRCHBanner01:0.1,WRStockade01:0.1,WoodPost02:0.1,NobleFurnTable01:0.1,Rocks01:0.1,Barrel01:0.1}},
 Markarth:{own:{MrkWalkwaysA01:12.4,MrkStoneHorz01:6.1,MrkStairsChunky01:3.7,MrkDirt02:3.5,MrkTileSlates01:3.3,MrkMtSlab03:2.9,MrkMetalA01:2.2,MrkStoneFloor01:1.6,crackrock4var3:1.3,MrkStoneBorders03:1.3,MrkStoneBlocks03:0.8,MrkRockDesigns01:0.5,MrkMossDirt01:0.4,MrkBaseStoneDesigns05horiz:0.4,MrkTemplePart01:0.4,MrkBaseStoneDesigns04horiz:0.3,DweMetalTiles01alt:0.3,MrkInnWindows01:0.3,MrkDeco01:0.2,MrkSlateSteps02:0.2,MrkStoneBlockLarge01:0.2,MrkColumnNepo01:0.1,crackrock4b:0.1,MrkBaseStoneB01lite:0.1},
  shared:{MountainSlab02:35.8,ReachGrass01:5.2,DweStoneFloor04:4.9,MrkWood02:2.8,ReachMossyRocks01:2.6,MountainSlab01:1.1,DweStoneBorders03:1,ReachMoss01:0.8,Roof01:0.5,MrkThirds01:0.4,DweStoneFloor02:0.4,DweStoneStairs01:0.3,MrkColm01:0.2,MrkBaseStoneB02:0.2,DweStoneWall01:0.2,WoodWalkway01:0.2,Rocks01:0.1,DweRockDesigns01:0.1,Rug02:0.1,Barrel01:0.1}},
 Riften:{own:{RiftenRoofShingles01:23.7,RiftenPlazaBrick02:6.4,RiftenStoneDetail01:6,RiftenHousePlanks01:5.6,RiftenLogDetails01:4.2,RiftenBrickInset01:2.8,RiftenPlazaBrick01:2.6,RiftenStoneWall02:1.9,RiftenShinglesAlpha01:0.5,RiftenStoneWall01:0.2,RatwayWall01:0.1,RiftenDirt01:0.1,RTMarketStallRoof01:0.1},
  shared:{FallForestGrass01:23.4,RiftenCanalPlanks01:13.1,FallForestDirt01:6.3,MountainSlab02:1.1,RiftenCanalWood01:0.5,ShipWoodSide01:0.3,ShipWood01:0.3,Barrel01:0.2,MountainSlab01:0.1,TreePineForestBarkComp:0.1,Dresser01:0.1,StatueTalos01:0.1,Hay01:0.1}},
 Windhelm:{own:{WHroughgroundmud:28.6,WHslateroof:13.7,WHoldcrackedbrick2:7.4,WHroughground:7.1,WHtrimstone1:6.1,WHwoodboards01:4.9,WHlargeloosestone:4.5,WHstairblocks:3.9,WHoutwall:3.7,WHruinstone:2.6,WHvstone:1.9,WHstoneflat2:1.8,WHtrimstone2:1.5,WHtalosbrick:1.2,WHblocktrimcaps:1,WHouterheadbust:0.9,WHwoodboards02:0.8,WHstoneflattrim:0.7,WHstreetstone01:0.6,WHstoneroughsurface:0.5,WHtombstone:0.3,WHflatiron1:0.2,WHoldcrackedbrick:0.2,WHblockoldsmall:0.2,WHMarketStallRoof01:0.2,WHtgn:0.2,WHroofbird01:0.2,WHlargeloosestone2:0.1,flagstepsuv:0.1,WHblockdecotrim:0.1,WHwoodbase01:0.1,WHwoodbeams:0.1},
  shared:{snow01landscape:2.5,MountainSlab02:1.1,mountainslab02mask:0.2,Icicle:0.2,SnowRocks01:0.1,WRStockade01:0.1,RuinSconce:0.1,Barrel01:0.1}},
};

const meshSection='[nmn_meshrules]',blacklistSection='[nmn_meshblacklist]';
const isMeshRules=line=>line.split(';',1)[0].trim().toLowerCase()===meshSection;
const wholeMeshes={name:'',id:'*meshes',mesh:true,whole:true};
const generalMeshes={name:'General meshes',mesh:true};
const meshPlaces=[wholeMeshes,...Object.keys(cityTextures).map(name=>({name,mesh:true,city:cityTextures[name]})),generalMeshes];
const placeId=area=>area?.id??area?.name??'';
const customMeshes='Added or from your game\'s log';
const meshIndex=new Map();
for(const [kind,rows] of Object.entries(meshKinds))for(const [name,model,folder,ground] of rows)
 meshIndex.set(name.toLowerCase()+'.dds',{key:name+'.dds',name,folder:meshFolders[folder],kind,model,ground});
const meshFile=key=>key.toLowerCase().replaceAll('/','\\').split('\\').pop();
const meshInfo=key=>meshIndex.get(meshFile(key));
const plainPath=p=>p.toLowerCase().replaceAll('/','\\').replace(/^\\+/,'').replace(/^data\\/,'').replace(/^textures\\/,'');
function namesTexture(pattern,key){
 const file=meshFile(key),path=plainPath(key),folder=meshIndex.get(file)?.folder,rule=plainPath(pattern);
 return glob(rule).test(path.includes('\\')||!folder?path:folder+'\\'+file)||glob(pattern.trim()).test(file);
}
const isWild=key=>/[*?]/.test(key);
function registerMesh(path,model=''){
 const file=meshFile(path);if(meshIndex.has(file))return false;
 const parts=plainPath(path).split('\\');parts.pop();
 const own=path.replaceAll('/','\\').split('\\').pop();
 meshIndex.set(file,{key:own,name:own.replace(/\.dds$/i,''),folder:parts.join('\\'),kind:customMeshes,model:model.replaceAll('/','\\').split('\\').pop().replace(/\.nif$/i,''),custom:true});
 return true;
}
function readMeshLog(text){
 const found=[];
 for(const m of text.matchAll(/NMN mesh texture: ([^|\r\n]+?\.dds) \|[^\r\n]*?\| first on ([^\r\n]*)/gi))found.push([m[1].trim(),m[2].trim()]);
 return found;
}
const cityOf=info=>meshPlaces.find(p=>p.city&&info.folder.toLowerCase().split('\\').includes(p.name.toLowerCase()));
const shareIn=(place,info)=>place.city?.own[info.name]??place.city?.shared[info.name]??0;
function meshList(place){
 const all=[...meshIndex.values()];
 if(place.whole)return all;
 if(place.city)return all.filter(i=>shareIn(place,i)||i.custom&&cityOf(i)===place);
 return all.filter(i=>!cityOf(i)&&!meshPlaces.some(p=>p.city?.own[i.name]));
}
function meshGroup(place,info){
 if(!info||info.custom)return customMeshes;
 if(!place.city)return info.kind;
 return place.city.own[info.name]?'own':'shared';
}
function meshGroupText(place,group){
 if(group==='own')return ['Only in '+place.name,'A mix here grows in '+place.name+' and nowhere else.'];
 if(group==='shared')return ['Also used elsewhere','A mix here grows on this texture everywhere, not only in '+place.name+'.'];
 if(group==='rest')return ['Small or rare','Little of it shows from above.'];
 if(group===groundKind)return [group,'Without a rule these grow what the same ground texture grows.'];
 return [group,''];
}
const groundKind='Ground on rocks, cliffs and mounds';

const meshNote=place=>[
 '; NMN Grass System, '+(place.whole?'the meshes of a grass mod: roofs, cliffs, and all grass inside the walled cities':'a style for '+(place.city?place.name:'meshes all over the world'))+'. Made with the Grass Mod Maker.',
 place.whole?'; It goes in SKSE\\Plugins\\NMN_GrassSystem as <grass mod>_MeshRules.ini, beside <grass mod>_GrassRules.ini.'
  :'; It goes in SKSE\\Plugins\\NMN_GrassSystem\\Areas\\'+place.name+', and the in-game menu lists it there by its file name.',
 '; A line is <texture> = <density> : <mix>. The texture is the one a mesh shows, by file name or path, with * as a wildcard.'
];
function newMeshes(place){
 const doc=ruleDocument([...meshNote(place),...(place.whole?[
  '[NMN_MeshRules]','; 1 = a mesh with a ground texture grows what that ground grows, unless a line here names it.','NMN_MeshesFollowGround=1',
  '; 1 = inside the walled cities only meshes grow grass, never the land below the streets.','NMN_CityMeshesOnly=1',
  '; The steepest a mesh top may be and still grow grass, in degrees (0 to 80).','NMN_MeshMaxSlope=45',
  '; How far in from the edge of a mesh top its grass thins, in units (0 to 512).','NMN_MeshEdgeFalloffUnits=48',
  '; 1 = list every texture the loaded meshes show in NMN_GrassSystem.log.','NMN_MeshRulesLog=0','',
  '[NMN_MeshBlacklist]','; Objects that stay bare, one a line: a model by path or file name, * as a wildcard, or Plugin.esp|FormID.','landscape\\bridges\\*','']
  :['[NMN_MeshRules]',''])].join('\r\n'));
 doc.area=place;return doc;
}
function meshPart(doc,place=wholeMeshes){
 const lines=[];let inside=false;
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim().toLowerCase();
  if(raw.startsWith('[')){inside=raw===meshSection||raw===blacklistSection;if(inside&&lines.length&&lines.at(-1).trim())lines.push('')}
  if(inside)lines.push(line);
 }
 if(!lines.some(isMeshRules))return null;
 return {newline:doc.newline,lines:[...meshNote(place),...lines],area:place};
}
function cutMeshes(whole,place){
 const doc=newMeshes(place),rows=readGrounds({lines:whole.lines,area:wholeMeshes});
 const mix=r=>({density:r.density,mix:r.mix.map(m=>({...m}))});
 if(place.city){
  for(const i of [...meshIndex.values()].filter(i=>place.city.own[i.name]||i.custom&&cityOf(i)===place).sort((a,b)=>shareIn(place,b)-shareIn(place,a))){
   const rule=rows.find(r=>namesTexture(r.key,i.key));
   if(rule)writeGround(doc,{key:i.key,index:null,section:'mesh',...mix(rule)});
  }
 }else{
  const own=[...meshIndex.values()].filter(i=>cityOf(i)||meshPlaces.some(p=>p.city?.own[i.name]));
  for(const r of rows)if(isWild(r.key)||!own.some(i=>namesTexture(r.key,i.key)))doc.lines.push(ruleText(r));
 }
 return doc;
}
function meshPlaceOf(doc){
 const rows=readGrounds({lines:doc.lines,area:wholeMeshes});
 const city=meshPlaces.filter(p=>p.city&&rows.some(r=>meshIndex.has(meshFile(r.key))&&p.city.own[meshInfo(r.key).name]));
 return city.length===1?city[0]:generalMeshes;
}
function readSetting(doc,key,fallback){
 let inside=false;
 for(const line of doc.lines){
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('['))inside=isMeshRules(raw);
  const m=inside&&raw.match(/^(NMN_\w+)\s*=\s*([\d.]+)$/i);
  if(m&&m[1].toLowerCase()===key.toLowerCase())return +m[2];
 }
 return fallback;
}
function writeSetting(doc,key,value){
 let inside=false,head=-1;
 for(let i=0;i<doc.lines.length;i++){
  const raw=doc.lines[i].split(';',1)[0].trim();
  if(raw.startsWith('[')){inside=isMeshRules(raw);if(inside&&head<0)head=i}
  const m=inside&&doc.lines[i].match(/^(\s*(NMN_\w+)\s*=\s*)[^;]*?(\s*(?:;.*)?)$/i);
  if(m&&m[2].toLowerCase()===key.toLowerCase()){doc.lines[i]=m[1]+value+m[3];return}
 }
 if(head<0)head=doc.lines.push('[NMN_MeshRules]')-1;
 doc.lines.splice(head+1,0,key+'='+value);
}
function blacklistLines(doc){
 const at=[];let inside=false;
 doc.lines.forEach((line,i)=>{
  const raw=line.split(';',1)[0].trim();
  if(raw.startsWith('['))inside=raw.toLowerCase()===blacklistSection;
  else if(inside&&raw&&!raw.startsWith('#'))at.push([i,raw]);
 });
 return at;
}
function writeBlacklist(doc,entries){
 for(const [i] of blacklistLines(doc).reverse())doc.lines.splice(i,1);
 let head=doc.lines.findIndex(l=>l.split(';',1)[0].trim().toLowerCase()===blacklistSection);
 if(head<0){if(!entries.length)return;while(doc.lines.length&&!doc.lines.at(-1).trim())doc.lines.pop();head=doc.lines.push('','[NMN_MeshBlacklist]')-1}
 while(head+1<doc.lines.length&&/^\s*;/.test(doc.lines[head+1]))head++;
 doc.lines.splice(head+1,0,...entries);
}
