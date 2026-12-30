# Creator data

What `MakersDozen::Creator` makes characters from. `training/creator_export` and, after it, `tools/CreatorBake`
write every file here but `export/licences.txt`; no other is edited by hand.

| File | Contents | Source | Licence |
|---|---|---|---|
| `body.mdca` | The rig, the adult body shapes as principal components, face shapes, subdivision stencils, skin weights, joints that carry flesh, the shapes of trained muscles, how the chest settles under clothes, the muscles each part of the skin moves with, and follicles | Anny 0.6.2 (`data/anny`); face shapes, face joints, muscles and follicles made here | Apache-2.0; see `data/anny/LICENSE-Anny.txt` |
| `skins/tones.png`, `skins/detail.jpg`, `skins.mdca` | Eighteen photographed skins by age, ancestry and gender, with the painted hair and eyes filled with skin: a coarse tile of colour for each, three images of fine detail they share, and how much of each detail every skin takes | MakeHuman system assets, `skins/textures` | CC0 1.0 |
| `skins/marks.png`, `skins/regions.png` | Where single hairs of the scalp, the beard and the lashes leave the skin; which skin grows a scalp's hair, a beard, a brow or lashes | Made here by `tools/CreatorBake` from `body.mdca` | Apache-2.0, as `body.mdca` |
| `face_finish.png` | On the head: slopes of a face's folds, the lips, the moist edges of the lids, and how matt the skin is | `data/anny/face_relief.png`, derived from HSRD-100 by Digital Reality Lab, and `data/anny/skin_regions.png` | CC BY 4.0 |
| `skin_finish.png` | The same for the body, with nails in place of lips, and without slopes | `data/anny/skin_regions.png` | Apache-2.0, as `body.mdca` |
| `skin_grain.jpg` | Tiles of skin seen from close by: pores, the furrows between them, and the crinkles of thin old skin | Drawn here by `training/creator_export/skin_grain.py` | MIT, as this repository |
| `skin_clouds.png` | Smooth noise that repeats, for all that is uneven about skin: its tone, spots, crinkles and lips | Drawn here by `training/creator_export/skin_grain.py` | MIT, as this repository |
| `skin_lines.png`, `face_lines.png`, `creases.mdca` | The creases of the skin of the body and of the head, with the way to the closest one and its number; how wide and deep each is, and at which ages it comes | Drawn here by `training/creator_export/creases.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `skin_zones.png`, `face_zones.png` | Where pores are large, where the skin crinkles with age, where blood makes it redder and how much sun it sees | Painted here by `training/creator_export/skin_zones.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `skin_places.png`, `face_places.png` | How large the skin is in its texture and where there is none, how far a place is from where that is cut, and which way crinkles run | Computed by `training/creator_export/skin_places.py` from `body.mdca` | Apache-2.0, as `body.mdca` |
| `skin_muscles.png` | Slopes of trained muscles that the mesh is too coarse for, and the light their hollows lose | Sculpted here by `training/creator_export/anatomy.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `skin_veins_0.png`, `skin_veins_1.png`, `veins.mdca` | Two drawings of the veins under the skin, with the way to the closest one and its number; where each is, how wide and how well hidden | Drawn here by `training/creator_export/veins.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `charts.mdca` | The parts of the skin laid out flat, in metres, and where on them the places for tattoos and scars are | Made here by `training/creator_export/skin_charts.py` from `body.mdca` | Apache-2.0, as `body.mdca` |
| `hair/head.mdca` | The distance to the skin around the head, and a grid that carries places around it to any other head | Computed from `body.mdca` | Apache-2.0, as `body.mdca` |
| `hair/<style>.mdca` | Every strand of a hairstyle, combed at its longest on the default head, with its lock, the guides it swings with and how far it is from the hairline; the way fine hair lies along the hairline | Made here by `tools/CreatorBake` | Apache-2.0, as `body.mdca` |
| `garments/leather_shoes*`, `garments/trainers*`, `garments/teeth*` | Shoes with socks, and the teeth and gums, as the garments below | Modelled and painted here by `training/creator_export` around the foot and the mouth of `body.mdca` | Apache-2.0, as `body.mdca` |
| `garments/*`, all others | A mesh bound to the body and draped over it, the skin under each of its vertices, the nodes it swings with, its panels laid out flat, its shade, its normals, and which part of it is cloth, trim or button, per garment | MakeHuman system assets, `clothes` | CC0 1.0 |
| `clothes/gloves.mdca` | Leather gloves: a mesh bound to the hands, the joints that move it, the skin it hides and its pictures | Modelled and painted here by `training/creator_export/examples/gloves.py` around the hands of `body.mdca`, made into a garment by `creator_kit.py garment --picture-size 512` | Apache-2.0, as `body.mdca` |
| `holds.mdca` | The places on the body and its clothes where items are worn or held, and how the fingers lie in seven ways to hold something | Made here by `training/creator_export/export_holds.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `items/*`, all but the next | A sword with its scabbard, a rifle, a crate, a stand and a stool: a mesh, its pictures, its grips, how it lies where it is worn, and its named places | Modelled and painted here by `training/creator_export/examples/items.py`, made into items by `creator_kit.py item` | MIT, as this repository |
| `items/moves.mdca` | What characters do with these items, a watch and a backpack: sixteen moves and four poses, with the effort of the muscles and the moments an item changes hands | Posed by hand here in `training/creator_export/export_moves.py`, on top of someone standing in `motion.mdca` | As `motion.mdca` |
| `accessories/*` | A mesh in two levels of detail, the points of the skin it follows, how it can be moved, and how stiff it is, per accessory and way of wearing it; of watches and the backpack also how hands hold them, how they lie when they are taken off, and what they look like open | Modelled here by `training/creator_export/export_accessories.py` on `body.mdca` | Apache-2.0, as `body.mdca` |
| `export/licences.txt` | Whose work an exported character is made of, and the licences in full; it goes into every exported file | Written here; the text of the Apache License from `data/anny/LICENSE-Anny.txt` | - |
| `export/template.blend` | An empty Blender 4.2 scene with one of everything an exported character is made of: a rig, two actions, a mesh, pictures, materials, hair, collections, lamps and a camera | Made here by `training/creator_export/blend_template.py` | MIT, as this repository |
| `motion.mdca` | Nine clips fitted to the rig, how far its joints turn, and how hard each muscle works in every clip; the wave, the clap and the nod are gestures made here on top of someone standing | CMU Graphics Lab Motion Capture Database | Free to use, also in products that are sold; not to be sold as data. See `NOTICE` |

An application that shows these must credit Digital Reality Lab for the CC BY 4.0 file and pass on
`export/licences.txt`, as the character creator's page does.

`.mdca` files hold named arrays; `training/creator_export/container.py` describes them.
