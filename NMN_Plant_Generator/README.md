# NMN Plant Generator

Design plants and grasses for NMN Grass System, and choose which ground grows them. It runs in your browser, offline, and needs nothing installed.

Unpack the folder, keep its files together, and open **index.html** in a desktop browser with WebGL 2.

There are two pages:

- **Plant Generator** (`index.html`) makes the plants, the grass looks and the surface detail they share.
- **Grass Mod Maker** (`grass-mod-maker.html`, also linked in the generator's header) decides what grows on which landscape texture.

They make these files:

| File | Made with | Goes in |
| --- | --- | --- |
| Plant, `<id>.json` | Plant | `Data/SKSE/Plugins/NMN_GrassSystem/Plants/` |
| Grass look, `<name>.ini` | Grass look | `Data/SKSE/Plugins/NMN_GrassSystem/GrassLooks/` |
| `NMN_SurfaceAtlas.dds` | Surfaces | `Data/SKSE/Plugins/NMN_GrassSystem/` |
| `GrassRules.ini` | Grass Mod Maker | `Data/SKSE/Plugins/NMN_GrassSystem/` |

Plants are flowers, ferns, reeds and imported meshes. Grass looks are the mod's own generated grass. For grass, use a look: it costs less than a plant and keeps the mod's trampling, wind and distance detail.

## Quick start

1. In the header choose **Plant** or **Grass look**, then click a design in the specimen library.
2. Change it in the inspector on the right. Press **Field** to see many of them together.
3. Give it a name in **File** and press **Export**. Put the file in the folder shown in the table above.
4. Open **Grass Mod Maker**, load your **Plants** and **GrassLooks** folders, pick a landscape texture, and click the plants and looks that should grow on it.
5. Press **Export GrassRules.ini** and put that file in the mod's folder too.

Export before you close the browser. Nothing is saved on its own.

## The window

- **Specimen library:** the starting designs. **Habitat** filters them. **Hide library** gives the space to the preview, and **Show library** brings it back. Both pages have this button, and your browser remembers the choice.
- **Preview:** drag to orbit and scroll to zoom. **Frame** resets the camera. **Single** shows one plant or clump. **Field** shows 256 plants, or 2,304 clumps of a grass look.
- **Wind** and **Press** under the preview test how the design bends in the wind and underfoot.
- **Viewport** tab: detail level, variant, a 128-unit figure for scale, the grid, field spacing, the sun and the sky. These change the preview only. For **Field spacing**, 0 is automatic.
- **Dark mode** switches both pages between dark and light.

## Grass looks

Choose **Grass look** in the header. The preview builds the clumps with the mod's own formulas.

- **Blades** and **Clumps** set the height, the width and how a clump is put together.
- **Shape** sets the arch, taper, tip and twist.
- **Seed heads**, **Colour**, **Light** and **Wind** do what they say. Seed heads start at zero in most looks.

**File** sets the look's name, which is also its file name. **Export look** writes the INI, and **Import** opens one again.

### Tufts

Tufts are patches of taller grass beside patches of shorter grass, instead of one even height. Press **Field** and raise **Tuft height** under Clumps. **Tuft width** is the size of one tuft in units. 0.5 at 200 units gives clear mounds and dips, and widths much under 150 blur together.

**Save tufts in this look** decides what the file holds:

- **On:** the look uses its own tufts everywhere. A height of 0 keeps this look even. Moving **Tuft height** turns this on.
- **Off:** the look follows `NMN_TuftHeight` and `NMN_TuftUnits` in `NMN_GrassSystem.ini`. The preview shows even grass, because it cannot read that file.

For tufts wider than about 400 units, raise **Field spacing** in the Viewport tab to fit more of them in. Only grass looks have tufts. Plants keep their own size, and grass growing under a plant follows its own look.

### Three-way seed heads

**Split into three** under Seed heads gives each flowering stem two shorter side heads. **Side angle** sets how far they lean out. If they overlap, narrow the heads or raise the angle. Start from **Silver trident** to see it.

A split look is exported as a plant JSON, not an INI, so it costs more than other grass and has no tufts. Set its author and design licence in **File**, and mix it in as a small share. Turn the split off to export an INI again.

## Plants

Choose **Plant** in the header and start from a specimen, or build your own:

1. Click **New plant**. Select **Plant root** in the parts tree and set the name, plant ID, seed and number of variants. The ID is the plant's file name and the name you use in the rules.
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

The mod draws a plant at three levels of detail: near, from 2,500 units, and from 6,500 units. The meters under the preview show the triangles of the most expensive variant against the limits of 1,000, 250 and 63. If a plant is over, lower its counts. **LOD priority** sets which repeated parts survive at a distance, and **LOD 1 copies** and **LOD 2 copies** set the number yourself. Check the result with **Detail level** in the Viewport tab.

### Export and reopen

Set the ID, name, author and design licence in **File** and press **Export plant**. The file keeps the editable design, so **Import** opens it again. If something is wrong, the page says what and does not export.

## Import a mesh

**Import mesh** turns a static Skyrim SE/AE NIF or an OBJ into a plant. The mesh can have up to 12,000 triangles and 8 MB. The importer stands it on the ground and makes the three detail levels.

### A NIF with its texture

1. Choose the NIF under **Geometry**.
2. Under **NIF texture folder** choose the mod's `textures` folder. The page finds the texture the NIF names. For textures inside a BSA, extract the DDS first, or choose the file under **Texture override**.
3. Leave **Use the texture** on **Draw it in game**. The plant then keeps the texture's cut-out outline, and its normal map if it is a complex grass texture. The plant file holds only the texture's path, so the texture must be installed in the game.
4. Choose the design licence and press **Import plant**.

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

**Batch NIF export** converts a folder. Choose the NIF folder and the texture folder, set the author, licence, motion and variation, and press **Export all**. You get `NMN_Batch_Plants.zip` with the plants already in the mod's folder structure. **File results** lists what was skipped and why.

## Surfaces

**Surfaces** designs the fine detail shared by all grass and plants: veins on leaves, ribs on petals, lines on blades. Pick a tile in the library and change its sliders. **Relief strength** sets how deep it looks, **Vein colour** makes the veins paler or darker, and **Veins block light** darkens them against the sun.

**Export atlas** writes `NMN_SurfaceAtlas.dds`. The game shows a new one within a second. To change it again later, use **File → Save settings** and keep that JSON. **Import** reads it back. In Plant, each part's inspector can choose another tile.

## Grass Mod Maker

1. Press **Load Plants folder** and **Load GrassLooks folder** so the page can show your designs.
2. Find a landscape texture on the left, by name, area, plugin or FormID. The page knows the game's own textures. **Scan game plugins** adds those of the plugins you select in your Data folder. The files are only read, on your computer.
3. Click specimens to add them to the texture. Weights are shares: weights of 3 and 1 give 75% and 25%.
4. **Clump density** is the share of the ground that grows: 1 is full, 0 leaves it bare.
5. **Export GrassRules.ini**.

The live field shows the mix on 2,304 clumps. **Expand** fills the window, and **Hide library** gives the field more room. Wind, spacing, grid and **Reseed** change the preview only. The layout is an approximation: the terrain, the patches and the exact places differ in game, and a very small share may not appear.

**Import GrassRules.ini** opens an existing file. Its comments, settings and mesh rules are kept. **Clear texture rule** removes a texture's rule.

Things to know:

- A rule applies wherever the texture is used. The areas in the list only say where it is typical.
- Exported files set `NMN_GrassListsGrow=0`, so only ground with a rule grows grass.
- **grass mixes with plants** also grows the mix's grass under its plants.
- Folders and scans last until you close the page. Load them again next time.

You can also write rules by hand:

```ini
[NMN_GrassRules]
;"LFieldGrass01"
Skyrim.esm|0x013428 = 1.0 : Meadow 80, DryStalks 12, field_poppy 5, MyLook 3
;"LRiverMud01"
Skyrim.esm|0x0132E9 = 0.3 : Reeds 60, marsh_cattail 40
```

A plant goes by its ID, a look by its file name. If they share a name, the look wins. To grow one look everywhere, set `NMN_GrassLook=<name>` in `NMN_GrassSystem.ini`.

## Licence

The generator is licensed under GPL-3.0-only, like NMN Grass System. It includes [fflate](https://github.com/101arrowz/fflate) under the MIT licence (`vendor/fflate-LICENSE.txt`).

Each plant you export carries the design licence you choose. For a mesh you import, make sure its author allows that.
