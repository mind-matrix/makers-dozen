# MakersDozen

Realistic, customisable human characters for [JunkEngine](https://github.com/mind-matrix/junk-engine) applications,
built from a JSON spec with a C++ command line tool and cooked with the stock `junk-cook`.

```json
{
    "formatVersion": 1,
    "name": "walker",
    "role": "npc",
    "body": {"phenotype": {"gender": 0.3, "age": 0.45, "muscle": 0.55, "height": 0.6}},
    "rig": "standard"
}
```

## Using it in a JunkEngine application

```cmake
include(FetchContent)
FetchContent_Declare(MakersDozen GIT_REPOSITORY https://github.com/mind-matrix/makers-dozen.git GIT_TAG main)
FetchContent_MakeAvailable(MakersDozen)

md_add_characters(MyGame SPECS characters/walker.character.json TARGET_PROFILE pi)
```

`md_add_characters()` runs `md build` on each spec at build time and cooks the result with `junk_cook_assets()`.

## The md tool

```
md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec.character.json>...
md validate <spec.character.json>...
```

Specs follow `schema/character.schema.json`; `examples/characters/` has examples.

## Building and testing

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

## Layout

| Path | Contents |
|---|---|
| `tools/` | The `md` tool and its libraries (`MakersDozen::Tools*`) |
| `cmake/` | `md_add_characters()` and build helpers |
| `schema/` | JSON Schema of the character spec |
| `data/anny/` | Exported Anny model data |
| `training/` | Python run once per Anny release to export the model |
| `docs/design/` | Design documents |

## Licence

MIT (see `LICENSE`). Model data comes from Anny (Apache-2.0) and MakeHuman/MPFB2 (CC0-1.0); see `NOTICE`.
