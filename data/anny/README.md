# Anny model data

`anny.mdanny` holds the arrays of Anny's default model, exported once by
`training/anny_export/export_anny.py` from Anny 0.6.2. `skin_regions.png` holds, in the same texture layout, the
regions the skin shader colours on their own: lips (red), nails (green), the inside of the mouth (blue) and the eyes
(alpha). `face_relief.png` holds the height of a scanned face's wrinkles and folds in the same layout, and
`skin_pores.png` a tile of pore height, both derived from one HSRD-100 scan by `training/scan_detail`. The `md` tool
reads them; applications never do.

| Item | Source | Licence |
|---|---|---|
| Model arrays (template, blendshapes, rig, skinning weights, topology, texture coordinates) | Anny 0.6.2, NAVER Corporation | Apache-2.0, see `LICENSE-Anny.txt` |
| Base mesh and its derived data | MakeHuman / MPFB2 assets, through Anny | CC0-1.0, see `LICENSE-MPFB2.md` |
| `skin_regions.png` | Anny's body segmentation image and MPFB2's lips and nail masks, through Anny | Apache-2.0 and CC0-1.0 |
| `face_relief.png`, `skin_pores.png` | Derived from scan `HSR0040-Body-004` of [HSRD-100](https://huggingface.co/datasets/digitalrealitylab/HSRD-100) by Digital Reality Lab: the face's relief fitted to Anny's face, and a tile from the cheek's texture; the scan itself is not included | CC BY 4.0, credit Digital Reality Lab |

To export again after an Anny release, install Anny in a Python environment and run:

```
python training/anny_export/export_anny.py --model data/anny/anny.mdanny \
    --golden tools/Character/test/data/anny_golden.mdanny \
    --skin-regions data/anny/skin_regions.png --wardrobe data/wardrobe
```
