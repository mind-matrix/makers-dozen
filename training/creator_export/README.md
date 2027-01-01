# Creator export

These scripts write `data/creator`, what the character creator makes characters from. They run once; application builds
never run Python.

Requirements: Python 3.10 or later with `numpy`, `scipy`, `pillow`, `trimesh` and
`opencv-python`, and `h5py` and `mujoco` for step 4.

| Step | Script | What it does |
|---|---|---|
| 1 | `export_flesh.py` | Simulates how flesh follows the bones (`flesh.py`, `flesh_bones.py`) in poses all over the range of the joints (`flesh_poses.py`), and fits the weights of the skin and the joints that carry flesh to it (`flesh_fit.py`). Writes a working file for step 2. It takes a few minutes and is needed again only after a change to these scripts or to `template_body.py`. |
| 2 | `export_body.py` | Reduces Anny's adult shapes to principal components, subdivides the cage, adds joints for the jaw, lids, brows, cheeks and mouth, makes the face shapes (`face_shapes.py`), sculpts the muscles of a trained body (`anatomy.py`), finds which muscles move which skin (`muscles.py`), closes the lips (`closed_lips.py`), draws the veins (`veins.py`) and the creases that come with the years (`creases.py`), both as lines on the surface of the body (`skin_lines.py`), paints what the skin is like where (`skin_zones.py`) and how it lies in its textures (`skin_places.py`), of which the head has one of its own (`skin_windows.py`), settles the chest under clothes (`settling.py`) and places the follicles (`follicles.py`). Writes `body.mdca`, `skin_muscles.png`, `skin_veins_0.png`, `skin_veins_1.png`, `veins.mdca`, `creases.mdca`, and `lines`, `zones`, `finish` and `places` of the skin and of the face. |
| 3 | `export_skins.py` | Fills the hair and eyes painted on MakeHuman's photographed skins with skin, brings the legs closer to the tone of the trunk, evens out their tone where the texture is cut (`cuts.py`), paints the tongue, takes the skins apart into tones and shared details, and draws the tiles of pores, furrows and crinkles (`skin_grain.py`). Writes `skins/tones.png`, `skins/detail.jpg`, `skins.mdca` and `skin_grain.jpg`. |
| 4 | `export_motion.py` | Retargets motion capture onto the creator's rig, takes out the lean of whoever was recorded, stands it on the floor, holds each foot still while it carries weight, poses the hands (`grasp.py`), adds the gestures, holds every joint to its limits (`limits.py`) and works out how hard each muscle works (`effort.py`). Writes `motion.mdca`. |
| 5 | `export_garments.py` | Binds MakeHuman's clothes to Anny's cage, makes other cuts out of them (`tailor.py`) and the skirts from scratch (`skirts.py`), cuts them looser, drapes them over someone standing and lets tops span the hollow of the back, smooths them under the arms and evens their hems (`drape.py`), binds the backs of tops and the cloth under the arms to the broad shape of the body (`broad_fit.py`), subdivides them, finds the skin each hides or lies over, picks the eight joints that carry each vertex best, and those of the skin under it (`posing.py`), picks the nodes the cloth swings with, lays its panels out flat (`panels.py`, `pattern.py`), bakes their shade, slopes and zones (`finish.py`), and writes `garments/`. Shoes (`shoes.py`) and teeth (`teeth.py`) are modelled here instead, unfolded and painted with `sheets.py` and bound by `crafted.py`. |
| 6 | `export_roaming.py` | Retargets the motion of a character that is steered in the same way, but as seen from a character that goes along on the ground (`roaming.py`), closes strides into loops, finds where leaps leave the ground and land (`footfalls.py`), takes out how people get up from the ground (`rising.py`), and makes the generated takes of `data/motion/generated.mdca` into strides, changes and ways over obstacles (`generated.py`, `generated_parts.py`). `roamed.py` and `roaming_file.py` have what it shares with `creator_kit.py roaming`. Writes `roaming.mdca`. |

After step 2, lay the skin out flat again for tattoos and scars with `skin_charts.py`, which writes `charts.mdca`.

After step 2, model the accessories around the body again with `export_accessories.py`, which writes `accessories/`. It
takes a few minutes; with names after the folder it writes only those. `accessory_shapes.py` has the shapes they are
made of, `accessory_model.py` what an accessory has to tell, `accessory_packs.py` the backpack, and `accessory_body.py`
the places it is held by. A new one also needs its name in `AccessoryKind` and in the page's list.
`test/test_accessories.py` checks the files that were written: that no part floats, and that the coarser surface follows
the fine one.

After step 4, `export_holds.py` finds the places on the body that carry items and poses the fingers for seven ways to
hold something, and writes `holds.mdca`. Then make the items again, each with `examples/items.py` and
`creator_kit.py item`, and at last the moves with them, a watch and the backpack with `export_moves.py`, which writes
`items/moves.mdca`. `moves.py` has what these moves are made of: paths of the palms, and the arms that follow them
outside of the body, whose posed skin `clearance.py` measures.

```
python export_holds.py
python examples/items.py <working files>
python creator_kit.py item <working files>/sword.glb --picture-size 512 --out ../../data/creator/items/sword.mdca
python export_moves.py
```

After step 2, or after a change to a hairstyle in `runtime/Creator/src/HairStyling.cpp`, comb the hair and draw the
marks on the skin again with `creator-bake ../../data/creator`, which a build with `-DMD_BUILD_CREATOR_BAKE=ON` makes
(`tools/CreatorBake`). It takes a few seconds.

`blend_template.py` writes `export/template.blend`, the Blender file that `runtime/Export` fills in. It runs with the
`bpy` module of Blender 4.2 and is needed again only after a change to the script. `test/test_exported_levels.py` opens
files that the character creator exports with the same module, and checks that every level of detail looks like the
highest one.

`creator_kit.py` is for developers of games instead; `docs/guides/own-content.md` tells them how to use it. It needs
`body.mdca` and `motion.mdca`, and of the packages above `numpy`, `scipy`, `pillow` and `trimesh` only.

- `creator_kit.py motion` turns the animations of a glTF file into a file for `CharacterKit::addMotions` (`gltf.py`,
  `own_motion.py`).
- `creator_kit.py roaming` adds the animations of a glTF file to `roaming.mdca`, for a character that is steered
  (`own_roaming.py`).
- `creator_kit.py garment` turns a model around the mannequin into a garment: `kit_model.py` reads and checks it,
  `kit_atlas.py` lays its materials into one set of pictures, `own_garment.py` fits it to the body with what
  `fitting.py`, `drape.py` and `broad_fit.py` do for the built-in clothes, and `rays.py` finds the skin it hides.
- `creator_kit.py item` turns a model with empties for its grips into an item: `own_item.py` tells grips, places on the
  body and marks apart, and measures how far the item is from each palm in every direction, so that fingers close onto
  it.
- `creator_kit.py template` writes the mannequin as glTF, and with `--hands` the hands that mark the grips of an item
  (`kit_template.py`). `template_blends.py` makes `template/mannequin.blend` and `template/item.blend` of them with
  Blender's `bpy`.

`data/creator/clothes/gloves.mdca` comes from `examples/gloves.py`, which needs `bpy` too:

```
python examples/gloves.py <working files>/gloves.glb
python creator_kit.py garment <working files>/gloves.glb --picture-size 512 --out ../../data/creator/clothes/gloves.mdca
```

`container.py` reads Anny's export and reads and writes `.mdca` files, `subdivision.py` works out Catmull-Clark stencils
and `landmarks.py` finds the eyes, lids, lips and brows.

```
python export_flesh.py --anny ../../data/anny/anny.mdanny --out <working files>/flesh.npz
python export_body.py --anny ../../data/anny/anny.mdanny --skins <makehuman data>/skins/textures \
    --flesh <working files>/flesh.npz --out ../../data/creator
python skin_charts.py ../../data/creator
python export_accessories.py ../../data/creator
python export_skins.py --skins <makehuman data>/skins/textures \
    --body ../../data/creator/body.mdca --out ../../data/creator
python export_motion.py --body ../../data/creator/body.mdca --captures cmu_2020.h5 \
    --model humanoid_CMU_V2020.xml --out ../../data/creator
python ../makehuman_import/import_makehuman.py --data <makehuman data> --wardrobe <outfits> \
    --anny ../../data/anny/anny.mdanny --texture-size 2048 clothes/<outfit> ...
python export_garments.py [<garment>...] --anny ../../data/anny/anny.mdanny --body ../../data/creator/body.mdca \
    --motion ../../data/creator/motion.mdca --outfits <outfits> --out ../../data/creator
md motion prepare --anny ../../data/anny/anny.mdanny --source ../../data/motion/sources/100style.source.json \
    --dataset <working files>/roam --longest 100000 <takes of 100STYLE> ...
python export_roaming.py --body ../../data/creator/body.mdca --captures cmu_2020.h5 \
    --model humanoid_CMU_V2020.xml --styles <working files>/roam/clips/100style \
    --made ../../data/motion/generated.mdca --out ../../data/creator
```

`export_motion.py --takes <list>` adds `.clip.json` takes, which `md motion prepare` and the motion model write, to the
captures; `clip_takes.py` describes the list. They go through the same twists, hands, limits and muscles. The array
`takes` of `motion.mdca` holds the source, licence, credit and terms of every clip. The clips in `data/creator` come
from captures alone.

`export_garments.py` lists the garments, the outfit each comes from and how loose it is cut.

Sources:

- MakeHuman's system assets, CC0 1.0: the asset pack `makehuman_system_assets_cc0.zip`, as described in
  `data/wardrobe/README.md`.
- The CMU Graphics Lab Motion Capture Database, as `dm_control` fitted it to a body with joint angles:
  `https://storage.googleapis.com/dm_control/cmu_2020_dfe3e9e0.h5`, and that body,
  `dm_control/locomotion/walkers/assets/humanoid_CMU_V2020.xml` of the PyPI package `dm_control` 1.0.54.
- 100STYLE by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0: https://zenodo.org/records/8127870.
- `data/motion/generated.mdca`, made with NVIDIA's MotionBricks; `data/motion/README.md` describes it.
