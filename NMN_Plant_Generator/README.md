# NMN Plant Generator

Design plants and grasses for NMN Grass System, and choose which ground grows them. It runs in your browser, offline, and needs nothing installed.

Unpack the folder, keep its files together, and open **index.html** in a desktop browser with WebGL 2.

There are two pages:

- **Plant Generator** (`index.html`) makes the plants, the grass looks and the surface detail they share.
- **Grass Mod Maker** (`grass-mod-maker.html`, also linked in the generator's header) decides what grows on the ground, in the walled cities, and on roofs, cliffs and other objects.

They make these files:

| File | Made with | Goes in |
| --- | --- | --- |
| Plant, `<id>.json` | Plant | `Data/SKSE/Plugins/NMN_GrassSystem/Plants/` |
| Grass look, `<name>.ini` | Grass look | `Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks/` |
| `NMN_SurfaceAtlas.dds` | Surfaces | `Data/SKSE/Plugins/NMN_GrassSystem/` |
| Grass mod, `<name>_GrassRules.ini` | Grass Mod Maker | `Data/SKSE/Plugins/NMN_GrassSystem/` |
| The same grass mod's meshes, `<name>_MeshRules.ini` | Grass Mod Maker | `Data/SKSE/Plugins/NMN_GrassSystem/` |
| Style for an area or a city, `<name>.ini` | Grass Mod Maker | `Data/SKSE/Plugins/NMN_GrassSystem/Areas/<area or city>/` |
| Style for roofs, cliffs and other objects, `<name>.ini` | Grass Mod Maker | `Data/SKSE/Plugins/NMN_GrassSystem/Areas/General meshes/` |

The Grass Mod Maker can also pack its files into a mod zip, with every file already in its folder.

Plants are flowers, ferns, reeds and imported meshes. Grass looks are the mod's own generated grass. For grass, use a look: it costs less than a plant and keeps the mod's trampling, wind and distance detail.

## Quick start

1. In the header choose **Plant** or **Grass look**, then click a design in the specimen library.
2. Change it in the inspector on the right. Press **Field** to see many of them together.
3. Give it a name in **File** and press **Export**. Put the file in the folder shown in the table above.
4. Open **Grass Mod Maker** and press **Open grass mod folder**. Pick an area, a city or the whole grass mod, click a texture, and click the plants and looks that should grow on it.
5. Press **Export**, download the mod zip and install it with your mod manager.

Export before you close the browser. Nothing is saved on its own.

## The window

- **Specimen library:** the starting designs. **Habitat** filters them. **Hide library** gives the space to the preview, and **Show library** brings it back. Both pages have this button, and your browser remembers the choice.
- **Preview:** drag to orbit and scroll to zoom. **Frame** resets the camera. **Single** shows one plant or clump. **Field** shows 256 plants, or 2,304 clumps of a grass look.
- **Wind** and **Press** under the preview test how the design bends in the wind and underfoot.
- **Viewport** tab: detail level, a 128-unit figure for scale, the grid, field spacing, the sun and the sky. These change the preview only. For **Field spacing**, 0 is automatic.
- **Dark mode** switches both pages between dark and light.

## Grass looks

Choose **Grass look** in the header. The preview builds the clumps with the mod's own formulas.

- **Blades** and **Clumps** set the height, the width and how a clump is put together.
- **Shape** sets the arch, taper, tip and twist.
- **Seed heads**, **Colour**, **Light** and **Wind** do what they say. Seed heads start at zero in most looks.

**File** sets the look's name, which is also its file name. **Export look** writes the INI, and **Import** opens one again.

### Tufts

Tufts are patches of taller grass beside patches of shorter grass, instead of one even height. Press **Field** and raise **Tuft height** under Clumps. **Tuft width** is the size of one tuft in units. 0.5 at 200 units gives clear mounds and dips, and widths much under 150 blur together. **Meadow**, its three dry versions, **Steppe** and **DryStalks** start with tufts.

**Save tufts in this look** decides what the file holds:

- **On:** the look uses its own tufts everywhere. A height of 0 keeps this look even. Moving **Tuft height** turns this on.
- **Off:** the look follows `NMN_TuftHeight` and `NMN_TuftUnits` in `NMN_GrassSystem.ini`. The preview shows even grass, because it cannot read that file.

For tufts wider than about 400 units, raise **Field spacing** in the Viewport tab to fit more of them in. Only grass looks have tufts. Plants keep their own size, and grass growing under a plant follows its own look.

### Three-way seed heads

**Split into three** under Seed heads gives each flowering stem two shorter side heads. **Side angle** sets how far they lean out. If they overlap, narrow the heads or raise the angle. Start from **Silver trident** to see it.

A split look is exported as a plant JSON, not an INI, so it costs more than other grass and has no tufts. Set its author and design licence in **File**, and mix it in as a small share. Turn the split off to export an INI again.

## Plants

Choose **Plant** in the header and start from a specimen, or build your own:

1. Click **New plant**. Select **Plant root** in the parts tree and set the name, plant ID and seed. The ID is the plant's file name and the name you use in the rules.
2. Choose **Stem / branch** beside **Grow from selection** and press **Add part**. Set its length and curve.
3. With the stem selected, add a **Leaf group**. Set the count, the arrangement, and where along the stem it starts and ends. Drag the three upper outline handles to shape the leaf.
4. Select the stem again and add a **Flower group**.
   - For a lily, use one head at the tip with six open petals.
   - For a foxglove, space several heads along the stem, raise **Joined petal base** and tilt them outward.
   - For a rose, turn on **Layered bloom**. **Layers** adds rings of petals, **Wrap** sweeps them round the centre, and **Openness** rolls the outer ones out.
   - For a calla lily, use a **Rolled spathe** with a **Rounded spike**.
5. For grass inside a plant, add a **Grass clump** to the root. **Comb blades (%)** turns its blades one way.

Arrangements place a part on its parent: **At the tip**, in a **Ring**, along it as **Spiral**, **Alternate** or **Opposite pairs**, or as a **Basal tuft** from its base. A part repeats on every copy of its parent, so counts multiply quickly.

To edit, select a part in the tree or click it in **Single** view. **Duplicate branch** copies a part and everything on it, **Attached to** moves it, **Remove branch** deletes it, and **Undo edit** takes back recent changes.

**Whole plant scale** on the plant root resizes everything from 10% to 400%. 100% restores the original size.

### Motion

- **Stiffness:** 1 bends like the mod's grass, 2 half as far.
- **Wind response:** how much wind the plant takes. 0 keeps it still.
- **Stem sway** moves the whole plant, **Branch sway** its parts, and **Edge flutter** the leaf edges. **Motion rate** sets the speed.
- **Press behavior:** **Bend** folds the plant over when something walks on it, up to **Fold limit**. **Squash** flattens it in place, which suits low ground cover. A **Squash amount** of 0.85 leaves 15% of its height.

### Variation and budget

**Field variation** gives each copy its own scale, tilt, hue and brightness.

The mod draws a plant at three levels of detail: near, from 2,500 units, and from 6,500 units. The meters under the preview show the plant's triangles at each level against the limits of 1,000, 250 and 63. If a plant is over, lower its counts. **LOD priority** sets which repeated parts survive at a distance, and **LOD 1 copies** and **LOD 2 copies** set the number yourself. Check the result with **Detail level** in the Viewport tab.

### Export and reopen

Set the ID, name, author and design licence in **File** and press **Export plant**. The file keeps the editable design, so **Import** opens it again. See [Licence](#licence) for what the licences mean. If something is wrong, the page says what and does not export.

## Import a mesh

**Import mesh** turns a static Skyrim SE/AE NIF or an OBJ into a plant. The mesh can have up to 12,000 triangles and 8 MB. The importer stands it on the ground and makes the three detail levels.

### A NIF with its texture

1. Choose the NIF under **Geometry**.
2. Under **NIF texture folder** choose the mod's `textures` folder. The page finds the texture the NIF names. For textures inside a BSA, extract the DDS first, or choose the file under **Texture override**.
3. Leave **Use the texture** on **Draw it in game**. The plant then keeps the texture's cut-out outline, and its normal map if it is a complex grass texture. The plant file holds only the texture's path, so the texture must be installed in the game.
4. Choose the design licence and press **Import plant**. It starts at **All rights reserved**.

Under **Shape** you can change the plant's height, the texture path and the **Alpha cut-out**. 0.5 is the usual cut-out.

### An OBJ, or a Blender model

- An OBJ needs UVs to use a texture. Choose its MTL and texture beside it, and match **OBJ up axis** to your export.
- In Blender 4, open and run `Blender/NMN_Export_Plant_OBJ.py` in the Text Editor, select the plant's meshes, use **File → Export → NMN Plant OBJ**, and choose **Z** as the up axis.
- For skinned or older NIFs, import them into Blender with [PyNifly](https://github.com/BadDogSkyrim/PyNifly) and export only the plant's visible shapes.

**Bake it into vertex colours** puts the texture's colours into the mesh, so the plant needs no texture in game. The cut-out outline is lost, so model the outline first. **Import geometry only** uses the material and vertex colours.

Each material can then be coloured and given its own translucency, sway and flutter under **Shape**. The mesh stays a mesh: it is not split into stems and petals.

### Distance fill

Thin petals and stems shrink away when a mesh is simplified, so a field of the plant loses colour with distance. **Distance fill** under Shape thickens what is left. A new import starts at the best match. Change **Middle level fill** and **Far level fill** yourself, or press **Match near** to measure again. The readout shows how much of the near colour each level keeps.

### Many NIFs at once

**Batch NIF export** converts a folder. Choose the NIF folder and the texture folder, set the author, licence, motion and variation (the licence covers every plant in the batch), and press **Export all**. You get `NMN_Batch_Plants.zip` with the plants already in the mod's folder structure. **File results** lists what was skipped and why.

## Surfaces

**Surfaces** designs the fine detail shared by all grass and plants: veins on leaves, ribs on petals, lines on blades. Pick a tile in the library and change its sliders. **Relief strength** sets how deep it looks, **Vein colour** makes the veins paler or darker, and **Veins block light** darkens them against the sun.

**Export atlas** writes `NMN_SurfaceAtlas.dds`. The game shows a new one within a second. To change it again later, use **File → Save settings** and keep that JSON. **Import** reads it back. In Plant, each part's inspector can choose another tile.

## Grass Mod Maker

It makes three kinds of mod:

- **An area style** changes the grass of one area, such as a red Fall Forest or a flowery Tundra. Players pick it for that area in the in-game menu and keep their grass mod everywhere else. This needs NMN Grass System 0.2.65 or later.
- **A city or mesh style** does the same for one walled city, such as a flowery Whiterun, or for roofs, cliffs and other objects. This needs NMN Grass System 0.2.66 or later.
- **A whole grass mod** decides the grass of the whole world.

The two rows at the top are the places you can work on: **Ground** for the landscape, **Meshes** for cities and objects.

### Make a style for one area

1. Press **Open grass mod folder** and choose `SKSE\Plugins\NMN_GrassSystem` in your grass mod. The page now shows its plants and grasses.
2. Click an area in the **Ground** row, such as **Tundra**. To begin from grass that is already there, choose it in **Start from**: a style of that area, or that area taken out of a whole grass mod.
3. Click a landscape texture on the left, then the plants and grasses that should grow on it. The number under a texture is how much of the area it covers, so begin with the largest.
4. To repeat a mix, use **Use this mix on** below it. It copies the mix to the area's own ground, the shared ground, or both. Paths are left as they are.
5. Press **Export**, type a name and press **Download mod (.zip)**. Install the zip with your mod manager.
6. In the game, open NMN Grass System → **Which grass grows** and pick your style in the area's list.

The page puts each rule where it belongs in the file. The list shows what that means for each texture:

| Group | Where a mix grows |
| --- | --- |
| This area's own ground | Wherever that ground is painted, also a little past the area's border |
| Shared ground, such as field grass, rocks and dirt | In this area only |
| Other areas' ground found here, such as snow in the tundra | In this area only |

Ground without a rule grows as the player's grass mod has it. For bare ground, set **Clump density** to 0. **Show every landscape texture** lists the rest.

You can work on several areas at once. A dot marks each area that has rules, and nothing is lost when you change area. **Export** can put them all in one zip.

The volcanic tundra lies inside the pine forest. If a player picks only your Pine Forest style, its shared ground can also show in the volcanic tundra, so consider making a style for both.

### Make a style for a city, or for roofs and other objects

Inside Whiterun, Solitude, Markarth, Riften and Windhelm the ground is not landscape. It is made of placed objects, called meshes. Roofs, cliffs, ruins and logs are meshes too, everywhere in the world.

1. Open your grass mod's folder, then click a city in the **Meshes** row, or **General meshes** for everything that is not a city's own.
2. To begin from grass that is already there, choose it in **Start from**.
3. Click a texture, then the plants and grasses that should grow on it. In a city, the number is how much of what you see from above has that texture, so begin with the largest: `WRFieldGrass01` in Whiterun, `SGrass01` in Solitude. **Show small and rare textures** lists the rest.
4. Press **Export**, type a name and download the zip. In the game, pick your style under **Which grass grows**, in the list named after the city or **General meshes**.

A rule belongs to a texture, not to a place:

| Group | Where a mix grows |
| --- | --- |
| Only in this city | In the city and nowhere else |
| Also used elsewhere | On that texture everywhere in the world |
| Ground on rocks, cliffs and mounds | On every mesh with that texture. Without a rule, these grow what the same ground texture grows |

- Grass grows on the tops of objects. Thin layers laid over another surface, such as moss patches, cannot grow it.
- To keep a texture bare, set **Clump density** to 0.
- To give several textures one mix, type a name with a wildcard under the list: `Thatch0?.dds` covers `Thatch02` and `Thatch03`, and `landscape\dirtcliffs\*` covers a whole folder. A texture with a rule of its own keeps that one.
- If you make a city style and a General meshes style, give a shared texture its rule in only one of them.

#### Textures from other mods

The list holds the unmodded game's textures. If a mod changed a city or its buildings, let the game list what it really shows:

1. In the mesh rules your grass mod uses, set `NMN_MeshRulesLog=1`. That is `<name>_MeshRules.ini`, or `MeshRules.ini` if your grass mod has no mesh rules of its own.
2. Start the game and walk through the place.
3. Press **Add textures from the game's log** and choose `Documents\My Games\Skyrim Special Edition\SKSE\NMN_GrassSystem.log`. New textures appear under **Added or from your game's log**, in the city whose folder they are in, or in General meshes.
4. Set `NMN_MeshRulesLog` back to 0.

If you know a texture's file name, you can also type it under the list.

### Make a whole grass mod

Click **Whole grass mod** in the **Ground** row and work the same way, texture by texture. A rule then applies wherever the texture is used, and only ground with a rule grows grass. **grass mixes with plants** also grows the mix's grass under its plants.

**Whole grass mod** in the **Meshes** row is the same for all its cities and objects. It is saved as `<name>_MeshRules.ini` beside `<name>_GrassRules.ini`, and the two must have the same name. If your grass mod still has its mesh rules inside `<name>_GrassRules.ini`, **Start from** takes them out for you. Once the mod has a mesh file, the game no longer reads mesh rules from the grass rules file. A grass mod without mesh rules uses the `MeshRules.ini` that comes with NMN Grass System.

**Settings for all meshes**, below the list, are saved in the same file:

| Setting | What it does |
| --- | --- |
| Meshes with a ground texture grow what that ground grows | Dirt cliffs and mounds match the ground around them. Rules in the list come first |
| Inside the walled cities only meshes grow grass | Keeps grass of the hidden land below from coming up through the streets |
| Steepest slope with grass | From 0 to 80 degrees. Raise it for steep roofs |
| Thinner grass near edges | How far in from an edge the grass thins. Lower it for narrow strips |
| List every mesh texture in the game's log | See [Textures from other mods](#textures-from-other-mods) |
| Objects that stay bare | Models that never grow grass, such as `landscape\bridges\*` |

### Seasons

**Season** makes a separate file for winter, spring, summer or autumn. That file replaces the all-year one in its season, so begin with **Start from → The all-year rules**. Export the all-year file too, for the other seasons. This works for areas, cities and meshes alike.

### What the zip holds

The export window lists every file and its folder before you save. Besides the rules it packs the plants and grass looks they use, taken from the folder you opened. It also tells you about:

- **Plants and grasses that come with NMN Grass System.** They are not packed, because every player has them. If you changed one, save it under a new name in the Plant Generator and use that.
- **Plants it cannot find.** Open the folder that has them, then export again.
- **Plants that are not free to share.** If they are not yours, ask their author, or untick **Pack the plants and grasses it uses** and tell players which mods they need.
- **Textures from other mods.** The zip never holds them. Tell players which mod they need.
- **A name that is already taken** in the folder you opened. Your file would take the place of the other one.

**INI only** saves the rules file alone and tells you which folder it goes in.

### Mixes and the live field

- Weights are shares: weights of 3 and 1 give 75% and 25%.
- **Clump density** is the share of the ground that grows: 1 is full, 0 leaves it bare.
- **Clear texture rule** removes a texture's rule.
- The live field shows the mix on 2,304 clumps. **Expand** fills the window, and **Hide library** gives the field more room. Wind, spacing, grid and **Reseed** change the preview only. The terrain, the patches and the exact places differ in game, and a very small share may not appear.

### Other files and textures

- **Open rules file** opens one INI. A style opens in its own area or city. A whole grass mod opens as it is, or gives only the area or city you are working on. A `_MeshRules.ini` file opens as the whole grass mod's meshes. Comments, settings and mesh rules are kept when you open a whole grass mod.
- **Load Plants folder** and **Load GrassLooks folder** add plants and looks from other places.
- **Scan game plugins** adds the landscape textures of the plugins you select in your Data folder. The files are only read, on your computer.
- Folders, scans and unexported rules last until you close the page.

You can also write rules by hand:

```ini
[NMN_GrassRules]
;"LFieldGrass01"
Skyrim.esm|0x013428 = 1.0 : Meadow 80, DryStalks 12, field_poppy 5, MyLook 3
;"LRiverMud01"
Skyrim.esm|0x0132E9 = 0.3 : Reeds 60, marsh_cattail 40
```

For an area style, put the area's own ground under `[NMN_GrassRules]` and shared ground under `[NMN_Area:Tundra]`, with the game's name for the area.

For a city, or for General meshes, a rule names the mesh's texture by file name or path:

```ini
[NMN_MeshRules]
WRFieldGrass01.dds = 1.0 : Meadow 80, field_poppy 20
Thatch0?.dds = 0.6 : DryStalks 1
landscape\dirtcliffs\* = 0.8 : Meadow 80, Curly 20
```

The first line that fits a texture decides, so put single textures above wildcards.

A plant goes by its ID, a look by its file name. If they share a name, the look wins. To grow one look everywhere, set `NMN_GrassLook=<name>` in `NMN_GrassSystem.ini`.

## Licence

The generator is licensed under GPL-3.0-only, like NMN Grass System. It includes [fflate](https://github.com/101arrowz/fflate) under the MIT licence (`vendor/fflate-LICENSE.txt`).

That licence covers the generator itself. The plants and looks you make with it are yours, and you decide what others may do with them.

### The licence of your plants

A plant file carries its author and its licence, set in **File**, in the import window, or for a whole batch:

| Choice | What others may do |
| --- | --- |
| **All rights reserved (closed)** | Nothing without asking you first |
| CC0-1.0 | Anything, without credit |
| CC-BY-4.0 | Anything, if they credit you |
| CC-BY-SA-4.0 | Anything, if they credit you and put the same licence on their version |
| GPL-3.0-only | Anything, if their version stays under the GPL |
| MIT, Apache-2.0 | Anything, if they keep your licence notice |
| **Your own terms** | What you write, up to 200 characters, such as "Ask me on Nexus before you use this" |

- Imported meshes, new plants and new looks start at **All rights reserved**, so nothing is given away unless you choose it.
- For a mesh by someone else, put their name in **Author** and choose what they allow. Closed does not give you permission to share their work.
- The licence is a notice, not a lock. The game draws the plant either way, and anyone who has the file can open it.
- Some specimens are by an author under CC-BY-SA-4.0. **File** says so. If you share a changed version, credit them and keep that licence. The other plant specimens are CC0.
