# Scan detail

These scripts derive `data/anny/face_relief.png` and `data/anny/skin_pores.png` from one scan of
[HSRD-100](https://huggingface.co/datasets/digitalrealitylab/HSRD-100) by Digital Reality Lab, licensed CC BY 4.0:
`HSR0040-Body-004`, a 50-year-old man with a neutral expression. Only the two small images derived here are kept in
the repository; the scan itself, its texture and every file in between stay out of it. They run once; application
builds never run Python.

Requirements: Python 3.10 or later with `numpy`, `scipy`, `pandas` and `pillow`.

| Step | Script | What it does |
|---|---|---|
| 1 | `load_obj.py` | Reads the scan's OBJ into arrays. |
| 2 | `fit_face.py` | Cuts the scan's head, turns it to face Anny's front, scales it by head width at the nose, fits Anny's face to it by a similarity fit and six smoothed non-rigid passes (front residual about 0.4 mm median, 1 mm p90). |
| 3 | `bake_face.py` | Rasterises Anny's head island at 2048 texels per texture unit and samples the scan's detail along each texel's normal: the scan's vertices less their own smoothed surface, so Anny's facets do not show. |
| 4 | `mask_face.py` | Keeps the face from the brows to the chin and fades out where hair, brows or lashes leave lumps. |
| 5 | `export_relief.py` | Converts the height to texture units and writes `face_relief.png`: 2048², 16-bit grey, Anny's texture layout, grey 32768 flat and white 0.002 texture units. |
| 6 | `find_cheek.py`, `pore_tile.py` | Finds the cheeks in the scan's texture and turns a 24 mm patch of one into `skin_pores.png`: 256², 16-bit grey, tileable, log luminance less its blur so pores are dark pits. |

```
python load_obj.py HSR0040-Body-004.obj mesh.npz
python fit_face.py mesh.npz ../../data/anny/anny.mdanny fit.npz
python bake_face.py fit.npz ../../data/anny/anny.mdanny bake.npz
python mask_face.py bake.npz fit.npz mask.npy
python export_relief.py bake.npz mask.npy mask_hp.npy ../../data/anny/face_relief.png
python find_cheek.py mesh.npz cheek.npy
python pore_tile.py HSR0040-Body-004_u0_v0_diffuse.png cheek.npy ../../data/anny/skin_pores.png 0.252
```

The skin shader reads both through `Surface::SkinRelief`; see `docs/design/surface.md`.
