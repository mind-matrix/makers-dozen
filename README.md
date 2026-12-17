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

## In-game character creator

A spec's `creator` section names the body shape parameters a player may slide and the skin tints, outfits and hair
styles they may pick. `md build` then writes one character per skin tint, outfit and hair style,
`<name>-<tint>-<outfit>-<hair style>`, each carrying a pair of morph targets per shape parameter, the joint offsets that
go with them and an `md.CreatorKit` component listing the variants. `MakersDozen::Character`'s `CharacterShape` drives
the shape at run time as a `SceneAnimator` pose stage. `examples/characters/creator.character.json` is an example;
`docs/design/character-creator.md` has the design.

`examples/CharacterCreator` is a JunkEngine app for Android, the Pi and the desktop: the character turns on a turntable
beside a panel with body sliders, skin tints, outfits, hair styles and clips. Drag to turn it and pinch or scroll to
zoom. The panel keeps a place for describing a move in words, which waits for the text-to-motion model. Natively, run
`charactercreator` from the build's `examples/CharacterCreator` directory; `charactercreator --frames 120 --outfit 1
--clip wave` starts with a given look and quits.

To build the Android app, install the Android SDK (platform 35, build tools 35.0.0) and NDK 28 and a JDK 17 or newer,
then cross-compile with a host `md` (`MD_TOOL`, or leave it out to have the build make one):

```
export ANDROID_HOME=<sdk> ANDROID_NDK_HOME=<sdk>/ndk/28.2.13676358
cmake -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static \
    -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DJUNK_RHI_VULKAN=ON -DMD_BUILD_TOOLS=OFF -DMD_BUILD_TESTS=OFF \
    -DJUNK_ANDROID_APPLICATION_ID=org.makersdozen.charactercreator
cmake --build build-android --target CharacterCreatorApk
adb install build-android/JunkAndroid/CharacterCreator/CharacterCreator.apk
```

The Android settings match JunkEngine's `AndroidRelease` preset. With Vulkan the packs carry compressed textures, which
the CPU fallback does not sample, so the app needs a phone with Vulkan 1.1 to draw the character properly. Without a
keystore, JunkEngine signs the release APK with the debug key, which is fine for testing. A cross build makes its own
host `md`, `junk-cook`, `junk-shaderc` and `slangc` in separate host builds; to use those of a native build instead,
pass `-DMD_TOOL=`, `-DJUNK_COOK=`, `-DJUNK_SHADERC=` and `-DJUNK_SLANGC=` with their paths.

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
that `md build` fits onto the character and writes as animations: prepared motion capture takes, or hand keyed clips
(`.keys.json`, `schema/keyed-clip.schema.json`) such as the MIT-licensed ones in `data/clips/`. The `md motion` commands turn motion capture into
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
| `examples/` | Example characters, the ragdoll playground and the character creator app |
| `cmake/` | `md_add_characters()` and build helpers |
| `schema/` | JSON Schema of the character spec |
| `data/anny/` | Exported Anny model data |
| `data/motion/` | Motion capture source descriptions and bone maps (no capture data) |
| `data/clips/` | Hand keyed sample clips (MIT) |
| `training/` | Python run once to export the Anny model, import MakeHuman garments and derive skin detail from a scan |
| `docs/design/` | Design documents |

## Licence

MIT (see `LICENSE`). Model data comes from Anny (Apache-2.0) and MakeHuman/MPFB2 (CC0-1.0), and skin detail from
Digital Reality Lab's HSRD-100 scans (CC BY 4.0); see `NOTICE`.
