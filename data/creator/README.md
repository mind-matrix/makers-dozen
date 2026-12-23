# Creator data

What `MakersDozen::Creator` makes characters from. `training/creator_export` writes every file here; none is edited by
hand.

| File | Contents | Source | Licence |
|---|---|---|---|
| `body.mdca` | The rig, the adult body shapes as principal components, face shapes, subdivision stencils, skin weights and follicles | Anny 0.6.2 (`data/anny`); face shapes, face joints and follicles made here | Apache-2.0; see `data/anny/LICENSE-Anny.txt` |
| `skins/*.jpg` | Skin colour by age, ancestry and gender, with the painted hair and eyes filled with skin | MakeHuman 1.1.1 system assets, `skins/textures` | CC0 1.0 |
| `skin_surface.png` | Slopes of a face's wrinkles, the lips and nails, and how matt the skin is | `data/anny/face_relief.png`, derived from HSRD-100 by Digital Reality Lab, and `data/anny/skin_regions.png` | CC BY 4.0 |
| `skin_pores.png` | A tile of pores | `data/anny/skin_pores.png`, derived from HSRD-100 by Digital Reality Lab | CC BY 4.0 |
| `garments/*` | A mesh bound to the body, its colour and its normals, per garment | MakeHuman 1.1.1 system assets, `clothes` | CC0 1.0 |
| `motion.mdca` | Nine clips fitted to the rig; the wave, the clap and the nod are gestures made here on top of someone standing | CMU Graphics Lab Motion Capture Database | Free to use, also in products that are sold; not to be sold as data. See `NOTICE` |

An application that shows these must credit Digital Reality Lab for the CC BY 4.0 files, as the character creator's
page does.

`.mdca` files hold named arrays; `training/creator_export/container.py` describes them.
