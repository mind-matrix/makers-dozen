# MakersDozen

Customisable characters and vehicles for [JunkEngine](https://github.com/mind-matrix/junk-engine) applications:

- **Characters cooked ahead of time**, built from a JSON spec with a C++ command line tool and the stock `junk-cook`.
- **[Characters](#character-creator) and [vehicles](#vehicle-creator) made while the application runs**, from recipes
  that players and designers change in an editor.

A character's spec:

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
FetchContent_Declare(MakersDozen GIT_REPOSITORY https://github.com/mind-matrix/makers-dozen.git GIT_TAG mainline)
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

## Character creator

`examples/CharacterCreator` makes an adult from sliders: age, height, muscle, weight and ancestry, the face, skin, hair,
beard, body hair and clothes. The body is rigged down to the fingers, jaw and eyelids and plays preset clips, muscles
swell as they work, hair is made of strands that shine and swing, clothes hang loose and flutter, and the skin comes
from photographs. Clothes are designed in the application: 23 cuts in three layers, nine fabrics, patterns, colours,
pictures, shapes and text, on every body. The skin takes tattoos and scars, and 56 accessories from watches to helmets
can be worn in finishes and colours of one's own. Characters draw a sword, aim a pistol or a rifle, lift a crate and
take off a watch or a backpack. On a test ground the player steers the character with a touch screen, a keyboard or a
gamepad: it walks, runs, crouches, jumps, vaults, climbs, sits down, falls over and gets up, picks up a weapon and hits
targets with it, and gets into one of the vehicle creator's vehicles, be it a bicycle, a boat or an airliner, to drive
it. The character can be saved
with its clothes, hair, rig and motions as a Blender file or as glTF. It runs in browsers with WebGPU and natively.
`docs/design/character-creator.md` has the design.

Everything but the page and the camera is a library, `MakersDozen::Creator`. `CharacterKit` loads what characters share
and makes a `Character` of each `CharacterRecipe` in a `Junk::Render::SceneGraph`, which plays motions and goes where
the game puts it. `examples/CharacterGame` is a small game to copy from. `MakersDozen::Roaming` steers a character
through a `Junk::Physics::PhysicsWorld` with motion matching: `Roamer` finds the recorded motion that goes on best where
the player wants to go, and gets over what is in the way. `MakersDozen::Riding` has a character get into any vehicle of
`MakersDozen::Vehicles`, hold what steers it and get out again, and `MakersDozen::Tumbling` has it fall by physics and
get up. `docs/design/motion-matching.md` has the design of all three.

Games bring their own clothes, items and animations, made in Blender or another program.
`training/creator_export/creator_kit.py` turns them into files that the library loads by name;
`docs/guides/own-content.md` shows how.

For the web, build with Emscripten and serve the build's `character-creator.{html,js,wasm}` and `licences.txt` beside
`data/creator`, which the page expects as `data/`:

```
emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUNK_RHI_WEBGPU=ON -DMD_BUILD_TOOLS=OFF \
    -DMD_BUILD_TESTS=OFF
cmake --build build-web --target CharacterCreator
```

It is hosted at <https://mind-matrix.github.io/makers-dozen/CharacterCreator/>. `examples/CharacterCreator/web/release`
holds the build that is shown there; copy a new build's three files over them and push to update it. The workflow
`Pages` then runs `tools/Pages/assemble_site.py`, which puts them together with `data/creator` and
`examples/CharacterCreator/web/licences.txt`. The repository's Pages settings must name "GitHub Actions" as the source.

Natively, build with JunkEngine's Vulkan backend, on a Raspberry Pi 5 as anywhere else:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUNK_RHI_VULKAN=ON -DMD_BUILD_TOOLS=OFF -DMD_BUILD_TESTS=OFF
cmake --build build --target CharacterCreator
```

There, `character-creator` takes the page's commands from its options and from the standard input, such as
`character-creator --do "set hairStyle 8" --do "loop walk" --do "view face"`; `--do "export blend 4 2048 8 0"`
writes `character.blend` with every level of detail, and `--do "export gltf 0 2048 4 0"` `character.glb` with the
highest alone (the design document explains the numbers). It chooses its quality by the device and lowers it while
frames come slowly; `--quality low`, `medium` or `high` chooses instead of the device, and `--at-most`
limits its choice.

Its data is worked out ahead of time: `training/creator_export` writes the body, skins, garments and motion, and
`creator-bake data/creator` then combs the hairstyles and draws the marks of skin.

## Vehicle creator

`examples/VehicleCreator` makes cars and lorries, bikes and quads, small boats, helicopters, airliners, military jets
and seaplanes from sliders and parts: twenty-nine body styles that stretch in every direction, with the proportions of
real ones, grilles, lamps, bumpers, bonnets, spoilers, roof loads, handlebars, luggage, rims, tyres, cabins, sails,
liveries, paint finishes and wear, and how it drives. Doors, bonnet and boot open, with one of five engines under the
bonnet, wheels steer and turn, and lamps shine. A test track lets you drive it and crash it into a wall, a post or
another car: the body dents where it is hit, paint is scratched, glass cracks and falls out, doors, bumpers, lids and
mirrors come off, and a damaged engine loses power and overheats. Bikes lean into their turns, fall over and are picked
up again. Rowing boats, kayaks, jet skis, inflatable boats, motor boats and sailing boats go out on a lake, where they
ride the waves, leave wakes and spray, and sail by the wind, in the weather that you choose. Aircraft take off from a
runway, a helipad or a lake with a country around it; they keep their height and their balance by themselves, so that
anyone can fly them. It has no data files, because every shape is worked out from the recipe. It runs in browsers with
WebGPU and natively. `docs/design/vehicle-creator.md` has the design.

Everything but the page and the camera is a library:

| Target | What it does |
|---|---|
| `MakersDozen::Vehicles` | `VehicleKit` makes a `Vehicle` of each `VehicleRecipe`: its shape at five levels of detail, moving parts, lamps, dents, scratches and torn off parts. Vehicles that are alike share their shape and are drawn together |
| `MakersDozen::Driving` | `DrivenVehicle` drives one through a `Junk::Physics::PhysicsWorld`, with an engine, gears, springs, wings and rotors that follow from the recipe, and turns crashes into damage. `DriverInput`, `ChaseCamera` and `Course` get a game going |
| `MakersDozen::Water` | A `Lake` with waves, wind, wakes and spray, a `FloatingHull` that rides on it, and a `WaterSurface` that draws it |
| `MakersDozen::Lighting` | Light of a place worked out once, for reflections and ambient light |

`examples/VehicleGame` is a small game to copy from: a player among 72 vehicles on a road. `docs/guides/vehicles.md`
shows how to put vehicles into a game and how to bring parts of your own as OBJ files.

For the web, build with Emscripten and serve the build's `vehicle-creator.{html,js,wasm}` and `licences.txt`:

```
emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUNK_RHI_WEBGPU=ON -DMD_BUILD_TOOLS=OFF \
    -DMD_BUILD_TESTS=OFF
cmake --build build-web --target VehicleCreator
```

It is hosted at <https://mind-matrix.github.io/makers-dozen/VehicleCreator/>, in the same way as the character creator:
`examples/VehicleCreator/web/release` holds the build that is shown there; copy a new build's three files over them and
push to update it.

Natively, build with JunkEngine's Vulkan backend:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUNK_RHI_VULKAN=ON -DMD_BUILD_TOOLS=OFF -DMD_BUILD_TESTS=OFF
cmake --build build --target VehicleCreator VehicleGame
```

There, `vehicle-creator` takes the page's commands from its options and from the standard input, such as
`vehicle-creator --do "set body 5" --do "open doors 1" --do "view rear"` or `--do "crash wall 60"`. `--do save` prints
the recipe, `--file wing.obj` brings a part, and `--quality low`, `medium` or `high` chooses the quality instead of the
device.

## Characters with a choice of looks

A spec's `creator` section names the body shape parameters a player may slide and the skin tints, outfits and hair
styles they may pick. `md build` then writes one character per outfit, each carrying the tints and hair styles, a pair
of morph targets per shape parameter, the joint offsets that go with them and an `md.CreatorKit` component listing the
variants. `MakersDozen::Character`'s `CharacterShape` drives the shape at run time as a `SceneAnimator` pose stage.
`docs/design/creator-section.md` has the design.

## The md tool

```
md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] [--release] <spec.character.json>...
md validate <spec.character.json | request.motion.json>...
md motion bones <take.bvh | subject.asf>
md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>] <takes>...
md motion captions --dataset <dir>
md motion digest --dataset <dir>
md motion check --anny <model.mdanny> --dataset <dir>
md motion check-physics --anny <model.mdanny> --spec <spec.character.json> [--report <file.json>] <clip.json>...
md motion generate --anny <model.mdanny> [--model <motion.gguf> --text-model <text.gguf>] <request.motion.json>...
md motion fetch-model <name>
```

Specs follow `schema/character.schema.json`; `examples/characters/` has examples. A spec's `clips` lists motion clips
that `md build` fits onto the character and writes as animations: prepared motion capture takes, or hand keyed clips
(`.keys.json`, `schema/keyed-clip.schema.json`) such as the MIT-licensed ones in `data/clips/`. With `--release` it
refuses clips whose terms do not allow a release. The `md motion` commands turn motion capture into clips and a
captioned training dataset, and `check-physics` plays clips through a character's ragdoll and says where its body cannot
follow; see `docs/design/motion-data.md` and `data/motion/README.md`.

`md motion generate` makes clips from words, such as "a person walks forward and waves with the left hand", with a
network that runs on this machine. A request (`schema/motion-request.schema.json`) may also ask for a length, a loop,
poses to start or end in, a path to follow, places for hands and feet, or a stretch of a clip to be made anew; without
a file, `--prompt` and `--output` do. No model has been published yet, so it needs `--model` and `--text-model`. It is
part of this project's own build only: an application's build never fetches the network or ggml, which runs it.
`docs/design/text-to-motion.md` has the design.

## Building and testing

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

## Layout

| Path | Contents |
|---|---|
| `tools/` | The `md` tool and its libraries (`MakersDozen::Tools*`), and what assembles the GitHub Pages site |
| `runtime/` | Libraries apps link: `Character`, `Creator`, `Driving`, `Export`, `Lighting`, `Ragdoll`, `Riding`, `Roaming`, `Tumbling`, `Vehicles`, `Water` |
| `examples/` | Example characters, the ragdoll playground, the character and vehicle creators and a small game for each |
| `cmake/` | `md_add_characters()` and build helpers |
| `schema/` | JSON Schemas of character specs, keyed clips and requests for motion |
| `data/anny/` | Exported Anny model data |
| `data/creator/` | What the character creator makes characters from |
| `data/motion/` | Motion capture source descriptions and bone maps (no capture data), joint ranges, hand poses and the table of motion models |
| `data/clips/` | Hand keyed sample clips (MIT) |
| `training/` | Python run once to export the Anny model and the character creator's data, import MakeHuman garments, make motion with a network (`training/motion_bricks`) and derive skin detail from a scan |
| `docs/design/` | Design documents |
| `docs/guides/` | How to bring clothes, items and motions of your own, and how to use vehicles in a game |

## Licence

MIT (see `LICENSE`), free for any use. Three things come with terms of their own:

| Part | Terms | What they ask |
|---|---|---|
| Model data (`data/`) | Anny: Apache-2.0. MakeHuman and MPFB2: CC0-1.0. Skin detail from Digital Reality Lab's HSRD-100: CC BY 4.0. Motion from the CMU Graphics Lab Motion Capture Database: its own terms | Keep the licences and credits with the data, and with characters made from it; do not sell the motion data itself. `NOTICE` has the details |
| JunkEngine | AGPL-3.0. The compiled engine inside the released Character Creator and Vehicle Creator is under the MIT License too | Programs you build with JunkEngine must follow the AGPL-3.0. Its repository is private: building one from source needs access to it |
| Third-party code | `third_party/README.md` | Keep its notices |

Both creators show their licences on the page (`examples/CharacterCreator/web/licences.txt` and
`examples/VehicleCreator/web/licences.txt`), and every character exported from the first carries those of what it is
made of (`data/creator/export/licences.txt`). A character that `md build` writes names whose work it is in its GLB
(`asset.extras.makersDozen`: `credits`, and the licence of each garment and clip); an application that ships it passes
on `NOTICE` and `data/anny/LICENSE-Anny.txt`.
