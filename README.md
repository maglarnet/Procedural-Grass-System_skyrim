# NMN Grass System

Grass, flowers and plants for Skyrim, grown by an SKSE plugin on the landscape itself. The game's own grass meshes are not used: every blade is generated and drawn on the graphics card, thick underfoot and out to the horizon.

- Grass follows the ground: its texture, slope, water, roads and buildings.
- It bends in the sky's own wind, with gusts, lulls and storms.
- It bends under feet, bodies, landings, shouts and explosions, and trails stay for a while.
- Blades cut it, fire burns it, and blood and rain mark it. It grows back.
- It takes the game's sun, shadows, sky and fog.
- You choose what grows where, with grass looks and plants you can design yourself in the included [Plant Generator](NMN_Plant_Generator/README.md).

Copyright (c) 2026 NearMidnightNow (NMN).

Licensed under the **GNU General Public License, version 3 only (GPL-3.0-only)**. See [LICENSE](LICENSE), and [NOTICE](NOTICE) for credits. The plants in `dist/Plants` each name their own author and licence in their file.

## Requirements

- Skyrim Special Edition 1.6 or 1.7 (the AE versions), with the matching [SKSE](https://skse.silverlock.org/).
- Skyrim 1.5.97 is supported experimentally: it has not been tested in the game yet.
- Skyrim VR 1.4.15 is supported experimentally, with [SKSEVR](https://skse.silverlock.org/) and [VR Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/58101). Both eyes are drawn. The game's own fog pass is not read there.
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444).
- Optional: [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) for the in-game settings page.
- Optional: Seasons of Skyrim. The grass then follows its seasons.
- Optional: [SkyBuild](https://www.nexusmods.com/skyrimspecialedition/mods/196275). Grass moves with the ground you reshape. Far grass keeps to the original ground.

The plugin does not remove the game's own grass or another grass mod's. If you see both, turn the game's grass off: set `bAllowCreateGrass=0` under `[Grass]` in `Skyrim.ini`.

## Install

The mod's files go in `Data/SKSE/Plugins`:

```
SKSE/Plugins/
  NMN_GrassSystem.dll
  NMN_GrassSystem.ini
  NMN_GrassSystem/
    GrassRules.ini
    MeshRules.ini
    NMN_SurfaceAtlas.dds
    GrassLooks/
    Plants/
    Areas/
```

If you build the plugin yourself, take the DLL from `build/release`. `NMN_GrassSystem.ini` is in `dist`, and so are the first five entries of the inner `NMN_GrassSystem` folder. `Areas` holds the styles for areas and cities, if you have any.

## Settings

With SKSE Menu Framework, the most used settings are on a page of its menu under NMN Grass System: grass on or off, wind, blood, colour, shine, which grass grows, and the season. Point at a setting to read what it does.

All settings are in `NMN_GrassSystem.ini`, each with a comment. Saved changes show in the game within about a second. A new DLL needs a restart.

These are worth knowing:

| Setting | What it does |
| --- | --- |
| `NMN_GrassLook` | The grass that grows where no rule says otherwise |
| `NMN_Brightness`, `NMN_Saturation` | Match the grass to your ENB or Community Shaders preset |
| `NMN_WindLeast` | The least wind, so that calm days still move |
| `NMN_DensitySpacingUnits` | Lower is denser, and costs more |
| `NMN_NearFullDensityUnits` | How far full density reaches |
| `NMN_FarGrass`, `NMN_FarGround` | Far grass, and grass colour out to the horizon |
| `NMN_GrassShadows` | Grass casting shadows |

If the grass costs too many frames, raise `NMN_DensitySpacingUnits` or lower `NMN_NearFullDensityUnits` first, then turn `NMN_GrassShadows` off.

## Choose what grows where

`NMN_GrassSystem/GrassRules.ini` holds the rules, one line per landscape texture:

```ini
[NMN_GrassRules]
; <ground> = <density> : <look or plant> <weight>, <look or plant> <weight>
Skyrim.esm|0x013428 = 1.0 : Meadow 80, DryStalks 12, field_poppy 5
*tundra* = 0.6 : Steppe 60, Meadow 40
*snow* = 0
```

- The ground is a texture's EditorID, its path or file name, or `Plugin|FormID`. `*` matches anything.
- Density is 0 for bare ground and 1 for full.
- Weights are shares of the mix.
- Without a rule, grass grows where the game's own grass would. `NMN_GrassListsGrow=0` limits it to your rules.

The file's comments explain the rest: seasons, regions, and presets for several grass mods side by side.

### A style for each area

Under **Which grass grows** in the menu you can give an area grass of its own, such as a flowery Tundra or a red Fall Forest, and keep your grass mod everywhere else. The areas are Tundra, Reach, Fall Forest, Pine Forest, Volcanic Tundra, Marshes, Snow, Beach and Ash.

A style is a file in `NMN_GrassSystem/Areas/<area>/<name>.ini`, and the menu lists it by its file name. `<name>.Winter.ini` beside it takes over in winter, and the other seasons work the same way. The Grass Mod Maker makes styles and packs them into a mod zip.

### Cities, roofs and other objects

Inside Whiterun, Solitude, Markarth, Riften and Windhelm the ground is made of placed objects (meshes), not landscape. Cliffs, mounds and roofs are meshes too. Their rules are in `NMN_GrassSystem/MeshRules.ini`, and name the texture on the mesh by file name or path:

```ini
[NMN_MeshRules]
; <texture> = <density> : <look or plant> <weight>, <look or plant> <weight>
WRFieldGrass01.dds = 1.0 : Meadow 80, field_poppy 20
Thatch0?.dds = 0.6 : DryStalks 1
```

- The first rule that fits a texture decides. It holds wherever that texture is used.
- A mesh with a ground texture grows what that ground grows, unless a rule names it.
- A grass mod can bring its own file, `<name>_MeshRules.ini`, beside its `<name>_GrassRules.ini`. It is used instead of `MeshRules.ini`.
- `<name>_MeshRules.Winter.ini` and the other seasons work as they do for the ground.
- `NMN_MeshRulesLog=1` lists every mesh texture you come near in the log, to help you write rules.

Cities can have styles as areas do: `Areas/Whiterun/Flowery.ini` shows in the menu under Whiterun. `Areas/General meshes/<name>.ini` is the place for styles of roofs, cliffs and other objects. The Grass Mod Maker makes both.

### Looks and plants

**Looks** are the generated grasses in `GrassLooks`: Default, Meadow, Steppe, Curly, Autumn, Lawn, Storybook, Wheat, Reeds, Sedge and DryStalks. Copy one to a new name before you change it. **Plants** are the flowers, ferns and reeds in `Plants`.

You don't have to write rules by hand. The Plant Generator makes looks and plants, and its Grass Mod Maker writes the rules for the ground, cities and other meshes. See [its README](NMN_Plant_Generator/README.md).

To see your changes in the game as you save them, set `NMN_WorkFolder` in `NMN_GrassSystem.ini` to your own mod's folder, the one that holds its `SKSE` folder.

## Report a problem

Include `NMN_GrassSystem.log` from `Documents/My Games/Skyrim Special Edition/SKSE`, your game version, and whether you use ENB or Community Shaders.

## Build

You need:

- Windows x64 and Visual Studio 2022 or its Build Tools, with the **Desktop development with C++** workload.
- Git and CMake 3.24 or newer.
- [vcpkg](https://github.com/microsoft/vcpkg), with `VCPKG_ROOT` set to its folder.

Clone with submodules and run the build script:

```powershell
git clone --recurse-submodules <this repository>
cd <its folder>
.\build.cmd
```

It builds `build/release/NMN_GrassSystem.dll` and runs the checks, which need no game and no graphics card. The first build downloads the libraries. If you cloned without submodules, run `git submodule update --init --recursive` first.
