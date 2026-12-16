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

Each character carries a ragdoll fitted to its body, as `md.RagdollBody` and `md.RagdollJoint` components on its bone
nodes. Apps that want it link the runtime libraries:

| Target | What it does |
|---|---|
| `MakersDozen::Character` | Registers the ragdoll components and reads a character's ragdoll |
| `MakersDozen::Ragdoll` | Builds a Jolt ragdoll with animated, powered and limp parts, a controller for hits, falls and getting up, and `AnimatedRagdoll`, which blends it into a `Junk::SceneAnimation::SceneAnimator`'s pose stage |

`examples/RagdollPlayground` runs a scripted scene on a cooked character: `ragdoll-playground <character.junk>`.

## The md tool

```
md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec.character.json>...
md validate <spec.character.json>...
md motion bones <take.bvh | subject.asf>
md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>] <takes>...
md motion captions --dataset <dir>
md motion check --anny <model.mdanny> --dataset <dir>
```

Specs follow `schema/character.schema.json`; `examples/characters/` has examples. A spec's `clips` lists motion clips
that `md build` fits onto the character and writes as animations. The `md motion` commands turn motion capture into
clips and a captioned training dataset; see `docs/design/motion-data.md` and `data/motion/README.md`.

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
| `runtime/` | Libraries apps link: `Character`, `Ragdoll` |
| `examples/` | Example characters and the ragdoll playground |
| `cmake/` | `md_add_characters()` and build helpers |
| `schema/` | JSON Schema of the character spec |
| `data/anny/` | Exported Anny model data |
| `data/motion/` | Motion capture source descriptions and bone maps (no capture data) |
| `training/` | Python run once per Anny release to export the model |
| `docs/design/` | Design documents |

## Licence

MIT (see `LICENSE`). Model data comes from Anny (Apache-2.0) and MakeHuman/MPFB2 (CC0-1.0); see `NOTICE`.
