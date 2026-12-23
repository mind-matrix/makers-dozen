# Creator export

These scripts write `data/creator`, what the character creator makes characters from. They run once; application builds
never run Python.

Requirements: Python 3.10 or later with `numpy`, `scipy`, `pillow`, `trimesh` and
`opencv-python`; Node.js 20 or later with `@gltf-transform/core`,
`@gltf-transform/extensions` and `meshoptimizer` for step 4.

| Step | Script | What it does |
|---|---|---|
| 1 | `export_body.py` | Reduces Anny's adult shapes to principal components, subdivides the cage, adds joints for the jaw, lids, brows, cheeks and mouth, makes the face shapes (`face_shapes.py`) and places the follicles (`follicles.py`). Writes `body.mdca`. |
| 2 | `export_skins.py` | Fills the hair and eyes painted on MakeHuman's photographed skins with skin, and derives the maps of wrinkles and pores. Writes `skins/` and two maps. |
| 3 | `export_garments.py` | Binds MakeHuman's clothes to Anny's cage, subdivides them, finds the skin each hides, and writes `garments/`. |
| 4 | `convert_clips.mjs` | Reads the animations of GLB files into JSON. |
| 5 | `export_motion.py` | Retargets the clips onto the creator's rig. Writes `motion.mdca`. |

`container.py` reads Anny's export and reads and writes `.mdca` files, `subdivision.py` works out Catmull-Clark stencils
and `landmarks.py` finds the eyes, lids, lips and brows.

```
python export_body.py --anny ../../data/anny/anny.mdanny --skins <makehuman data>/skins/textures --out ../../data/creator
python export_skins.py --skins <makehuman data>/skins/textures --anny ../../data/anny \
    --body ../../data/creator/body.mdca --out ../../data/creator
python ../makehuman_import/import_makehuman.py --data <makehuman data> --wardrobe <outfits> \
    --anny ../../data/anny/anny.mdanny --texture-size 2048 clothes/<outfit> ...
python export_garments.py [<garment>...] --anny ../../data/anny/anny.mdanny --body ../../data/creator/body.mdca \
    --outfits <outfits> --out ../../data/creator
node convert_clips.mjs <folder of GLB files> <folder for JSON> adventurer worker astronaut
python export_motion.py --body ../../data/creator/body.mdca --clips <folder of JSON> --out ../../data/creator
```

`export_garments.py` lists the garments and the outfit each comes from.

Sources:

- MakeHuman's system assets, CC0 1.0: `makehuman-data` 1.1.1 from the Ubuntu archive, as described in
  `data/wardrobe/README.md`.
- Quaternius's animated characters, CC0 1.0: `library/lowpoly/{adventurer,worker,astronaut}.glb` of the npm package
  `@netforge/asset-library-files` 0.2.0, which redistributes them.
