# MakeHuman import

`import_makehuman.py` brings MakeHuman system assets (clothes, shoes, hair, eyebrows, eyelashes) into
`data/wardrobe`, bound to the Anny body. It runs once per asset; application builds never run Python. MakeHuman
releases these assets under CC0 1.0 (section C of MakeHuman's `LICENSE.md`); each imported file says so in its header.

Requirements: Python 3.10 or later with `numpy` and `pillow`, and a folder, `<makehuman data>` below, that holds

- the unpacked asset pack
  [makehuman_system_assets](https://static.makehumancommunity.org/assets/assetpacks/makehuman_system_assets.html)
  (`makehuman_system_assets_cc0.zip`), whose files state their release under CC0, and
- `3dobjs/base.npz`, MakeHuman's base mesh, CC0 1.0 too, from an installed MakeHuman, such as Ubuntu's
  `makehuman-data` package in `/usr/share/makehuman/data`.

```
python import_makehuman.py --data <makehuman data> --wardrobe ../../data/wardrobe \
    --anny ../../data/anny/anny.mdanny clothes/male_casualsuit03 clothes/shoes01 hair/bob02 eyebrows/eyebrow001
```

Garments bound to MakeHuman's helper geometry (tights, the hair shell), which Anny lacks, are bound again to the
closest body triangle; see the script's docstring. Textures are kept at up to `--texture-size` pixels (2048 by default),
with the asset's normal and ambient occlusion maps where it has them. MakeHuman's `shininess` does not carry over to a
physically based surface, so each material gets a `roughness` line: a starting value for its kind of asset, or the one
given after the asset as `clothes/shoes01=0.4`. `--sway hair/bob02=0.03` gives an asset a `sway` line, so that the
part of it hanging below the head sways on spring chains of that stiffness; the wardrobe's bob has 0.03 and its
ponytail 0.015.

CC0 does not cover trademarks, so look through an asset's textures before adding it. The jeans were photographed with
their maker's name on the leather patch; the script covers it with the leather beside it (`LETTERING`). The T-shirts
carry MakeHuman's logo; the character creator's shirts take their cut alone.

`python -m pytest test` runs the script's tests.
