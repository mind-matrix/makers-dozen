# Character Creator — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-17 | MakersDozen plan, phase 2 in-game creator and phase 4 text-to-motion; `character-pipeline.md`; `surface.md`; `motion-data.md` |

## Table of Contents

1. Introduction
2. Glossary
3. Background and Current Architecture
4. Requirements
5. Assumptions, Constraints, and Open Questions
6. Design Tenets / Goals
7. Alternatives Considered
8. Proposed Solution
9. Failure Scenarios and Edge Cases
10. Cross-Cutting Concerns
11. Backward Compatibility and Migration
12. Rollout and Rollback
13. Observability
14. Test Plan
15. Dependencies and Implementation Plan
16. Future Work
17. References

### 1. Introduction

`md build` turns a character spec into one fixed character: its body, skin and clothing are decided at build time. The
plan's phase 2 asks for an in-game creator, where a player reshapes the body and picks a skin tint, an outfit and a hair
style at run time, and the sample app that shows it should run on a phone. Phase 4 adds animation from a text prompt,
which needs a trained model that does not exist yet.

This design adds a `creator` section to the character spec, has `md build` turn it into one character per outfit with
body shape targets, a skin tint material variant per tint, a part per hair style garment and a creator kit component,
adds `CharacterShape` to the runtime library to drive the shape at run time, and adds `examples/CharacterCreator`, a
JunkEngine app for Android, the Pi and the desktop that puts it together. The app keeps a disabled place for describing
a move in words until phase 4 ships its model.

#### 1.1 Problem Statement

A player cannot shape, dress or animate a MakersDozen character on a device: every look needs a new build, and there is
no app that shows the characters on a phone.

### 2. Glossary

| Term | Meaning |
|---|---|
| Creator section | The `creator` object of a character spec: the shape parameters, skin tints, outfits and hair styles a player may pick. |
| Variant | One character `md build` writes for a creator section: one outfit worn with every skin tint and hair style, named `<name>[-<outfit>]`. |
| Material variant | A named look of a glTF mesh (`KHR_materials_variants`) that swaps materials; each skin tint is one, swapping only the body's base colour. |
| Hair style | Garments a creator section offers over every outfit, such as hair, brows and lashes; the build wears them after the outfit. Garments every style wears join the body; the rest become parts only that style draws. |
| Shape parameter | A phenotype input of the Anny model (gender, height, weight, muscle and so on) a player moves with a slider. |
| Raise and lower targets | Two morph targets per shape parameter: the body at the parameter's maximum and at its minimum, as offsets from the spec's body. |
| Bone offsets | Per shape parameter, how far each rig joint moves at the maximum and the minimum, so the skeleton follows the morphed body. |
| Creator kit | The `md.CreatorKit` component: the variants, their labels, which one this pack is and which parts each hair style draws. |
| Keyed clip | A clip written as a few key poses in a `.keys.json` file, sampled onto the canonical skeleton by `md build`. |
| Pose stage | A callback a `SceneAnimator` runs on each pose before writing it to the scene (engine E6). |
| ASTC | Adaptive scalable texture compression, the texture format of the engine's `android` cook profile. |
| APK | Android application package. |

### 3. Background and Current Architecture

`md build` (`tools/Cli/src/Commands.cpp`) reads a spec with `CharacterSpec::parse`, evaluates the Anny model through
`AnnyEvaluator` for the spec's phenotype, dresses it from the wardrobe, fits clips and a ragdoll, and writes one GLB
through `CharacterGltf`. `md_add_characters()` (`cmake/MakersDozen.cmake`) runs it at build time and cooks the GLB
with `junk_cook_assets()`. At run time an app reads the pack, places it with `Junk::Render::PackScene`, plays clips
with `Junk::SceneAnimation::SceneAnimator` and reads components through `Junk::Components::ComponentRegistry`.

```mermaid
sequenceDiagram
    autonumber
    participant B as Build (CMake)
    participant M as md build
    participant C as junk-cook
    participant A as App
    B->>M: spec.character.json
    M-->>B: name.glb (one fixed body, skin, outfit)
    B->>C: name.glb
    C-->>B: name.junk
    A->>A: Pack::read, PackScene::instantiate, SceneAnimator::play
```

*Today's flow: one spec gives one fixed character.*

1. CMake runs `md build` on the spec at build time.
2. `md build` writes one GLB with one body, skin and outfit.
3. The stock cook writes one pack.
4. The app shows that character as it was built.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Priority | Requirement | Source |
|---|---|---|---|
| FR-1 | P0 | As a player, I can move body shape sliders (the spec's shape parameters) and see the body and skeleton change at once, while a clip plays. | Plan, phase 2 creator |
| FR-2 | P0 | As a player, I can pick a skin tint, an outfit and a hair style from the ones the spec offers, keeping my body shape, clip and camera. | Plan, phase 2 creator |
| FR-3 | P0 | As a player, I can pick a clip from the character's clips and see it play. | User request |
| FR-4 | P0 | The app is a JunkEngine app that builds an installable APK for arm64 Android phones, and runs natively on Linux and the Pi. | User request |
| FR-5 | P0 | Given a spec with a `creator` section, `md build` writes one GLB per outfit, each with the shape targets, bone offsets, a material variant per skin tint, its hair styles as parts and the creator kit. | Plan, phase 2 creator |
| FR-6 | P1 | The app shows a place for describing a move in words, disabled and labelled as coming with text-to-motion, and fakes no result. | User request |
| FR-7 | P1 | Clips can be hand keyed (`.keys.json`) so the sample ships motion without motion capture data. | CMU terms forbid shipping CMU data |
| FR-8 | P0 | The app works in portrait and landscape, with touch (drag to turn, pinch to zoom, sliders) and with a mouse. | Phone target |
| FR-9 | P0 | As a player, I can pan and zoom toward any part of the character (two fingers or a right drag to pan, a pinch or the wheel zooming toward where it points), and a double tap or double click looks at the whole character again. | User request |
| FR-10 | P0 | Skin scatters light under its surface and glows where it is thin, hair shows highlights along its strands, clothing shows a woven surface up close, and the character is lit by a studio environment. | User request (tech demo) |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Frame time | One creator character, animated and shaped, plus the panel | 60 fps on a Pi 5 (baseline) and a mid-range Android phone (ideal); not yet measured, TBD |
| NFR-2 | Memory | One outfit's pack in memory at a time, plus the next while it loads; tints and hair styles switch without a load | Two packs; pack sizes in §10.5 |
| NFR-3 | Morph budget | Active morph targets per draw | At most `MAX_ACTIVE_MORPH_TARGETS` (8): one of each parameter's pair is non-zero at a time |
| NFR-4 | Licensing | Shipped clips, fonts and model data | MIT clips, OFL font with its licence beside it, no CMU data, a line on screen crediting Digital Reality Lab for the skin detail derived from its CC BY 4.0 scan |
| NFR-5 | Backward compatibility | Specs without `creator` | Build exactly as before |
| NFR-6 | Observability | Logs for load, swap and failure | §13.3 |

#### 4.3 Out of Scope

- Text-to-motion: phase 4 trains the model; this design only leaves the place for it (FR-6).
- Clothing that changes shape on the device or per-garment picks: an outfit is a whole variant and a hair style a set
  of parts (§7).
- Hair that sways in the wind: it waits for engine support (scene wind, spring chains, more than one pose stage).
- Saving a created character to disk or sharing it: no storage format is defined yet.
- The ragdoll following the shape: the ragdoll stays fitted to the spec's body (§16).
- Web builds: `examples/CMakeLists.txt` leaves the app out on Emscripten; the panel was not checked in a browser.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The engine at `MD_JUNK_ENGINE_GIT_TAG` (de2f011, E1 to E23) provides morph weights per entity, a
  pose stage on `SceneAnimator`, `Ui2d::WidgetTree`, Android packaging (`<target>Apk`), material variants with
  per-part materials and hidden parts on `MeshRenderer` (E12), multisampling (E16), the `Strand` family (E17), staged
  assets that drop old packs (E18), tone mapping (E19), the `Skin` family (E20), sheen (E21), detail normal maps (E22)
  and environments cooked from HDR images (E23).
- Shape parameters are close enough to linear in Anny's output that one raise and one lower target per parameter,
  blended by distance from the spec's value, look right across the slider. Age is not linear across Anny's anchors
  (newborn, baby, child, young, old), so a spec gives age a range, such as teen to old, that a straight blend follows
  well enough.

#### 5.2 Constraints

- No engine edits from MakersDozen; engine needs go to the engine change requests file.
- `CharacterShape` and `AnimatedRagdoll` both set their stage with `setPoseStage`, which replaces every pose stage,
  so they cannot both run on one animator; stages added after them with `addPoseStage`, such as spring chains, can.
- Eight active morph targets per draw, so the creator offers at most eight shape parameters (E24, on hold, would lift
  it for finer sliders such as jaw width).
- The `Skin` family has no detail normal or specular variants and Pbr has no morphed sheen variants (E25, E26, on
  hold): skin takes its pores from the atlas, and clothing's sheen is written but drawn only once the engine has the
  variant.
- Cross builds (Android) need a host `md`; MakersDozen's tools do not build for Android.

#### 5.3 Open Questions

| # | Question | Impact on design | Owner | Status |
|---|---|---|---|---|
| Q1 | Frame time on a Pi 5 and a mid-range phone | NFR-1; may lower the texture size or level of detail of the creator spec | Maintainers | Open: needs a device run |
| Q2 | Should the engine swap materials at run time? | Replaces a pack per tint and hair style (§7, option B) | Engine | Resolved: E12 adopted |
| Q3 | Should the engine allow more than one pose stage? | Would let the creator keep the ragdoll on (§16) | Engine | Open: change request logged |
| Q4 | Which text-to-motion model and runtime ship in phase 4? | FR-6 placeholder becomes a real panel | Maintainers | Open: phase 4 |

### 6. Design Tenets / Goals

1. Everything heavy happens in `md build`; the device only blends weights and reads packs.
2. Use the stock engine and cook; ask the engine for changes, never work around it in MakersDozen.
3. The same app source builds for the desktop, the Pi and Android.
4. Ship nothing whose licence forbids it.

### 7. Alternatives Considered

| Criterion | A: Prebuilt variant packs | B: One pack per outfit, swap materials and parts at run time (Recommended) | C: Evaluate Anny on the device |
|---|---|---|---|
| Meets FR-2 | ✅ | ✅ | ✅ |
| Needs engine changes | No | Yes: material variants and hidden parts (E12, now in the engine) | No, but a large model and evaluator in the app |
| Device memory | One variant (two while swapping) | One outfit with every tint's base colour (two while changing outfit) | Model data plus generated meshes |
| Swap time | One pack read | Instant for tints and hair styles; one pack read per outfit | Mesh generation per change |
| Build output size | One pack per variant (27 for 3 tints, 3 outfits and 3 hair styles) | One pack per outfit (3) | One pack plus the model |

**Decision:** B, now that the engine swaps materials and hides parts (E12). A shipped first because it needed nothing
new from the engine, but its 27 packs did not fit an APK (§10.5). Outfits stay whole packs because each refits the body
and hides different skin. C was rejected: Anny's evaluation and the clothing fit are far beyond a Pi's frame budget.

Body shape uses morph targets with joint offsets (D) rather than a variant per shape (E): shape is continuous, so
variants cannot cover it.

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph build["Build machine"]
        spec[("creator.character.json")] --> md["md build"]
        keys[("data/clips/*.keys.json")] --> md
        md --> glb[("creator-tint-outfit-hair.glb x27")]
        glb --> cook["junk-cook"]
        cook --> packs[("creator-tint-outfit-hair.junk x27")]
        font[("FiraSans-Regular.ttf")] --> cook
    end
    subgraph app["CharacterCreator app (device)"]
        scene["CreatorScene"] --> character["CreatorCharacter"]
        character --> shape["Character::CharacterShape"]
        character --> animator[["SceneAnimator"]]
        scene --> camera["TurntableCamera"]
        scene --> widgets[["Ui2d::WidgetTree"]]
    end
    packs --> scene
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3cd,stroke:#b8860b
    classDef existing fill:#eeeeee,stroke:#666666
    class scene,character,shape,camera,keys new
    class md,spec modified
    class cook,animator,widgets,glb,packs,font existing
```

*Legend: green = new, yellow = modified, grey = unchanged (engine).*

1. `md build` writes one GLB per outfit of the creator section, each with shape targets, bone offsets, a material
   variant per skin tint, each hair style's own garments as parts and the kit.
2. The stock cook turns each into a pack; the app's CMake also cooks the panel's font.
3. On the device, `CreatorScene` reads the first outfit, `CreatorCharacter` places it and attaches
   `CharacterShape` to its animator as the pose stage, and the panel drives the shape, the look and the clip. A tint or
   hair style sets the mesh renderer's part materials and hidden parts in place; an outfit reads its pack.

#### 8.2 Components

| Component | New / Modified | Location | Responsibility |
|---|---|---|---|
| `CreatorSpec`, `SkinTintSpec`, `OutfitSpec`, `HairStyleSpec` | New | `tools/Character` | Parse and check the `creator` section |
| `CharacterBuilder` | Modified | `tools/Build` | Build the variants, shape targets, bone offsets, kit and keyed clips |
| `CharacterGltf` | Modified | `tools/Gltf` | Write morph targets, material variants, skin, strand and detail normal extras and sheen |
| `ShadingSpec` | New | `tools/Character` | Parse the `shading` section |
| `skinScatteringValues`, `bakeVertexValues`, `weaveNormalTile` | New | `tools/Surface` | The skin map and the weave tile |
| `eyeDirections`, `paintEyes`, `EyeLook` | New | `tools/Surface` | The pupil, iris and white of each eye |
| `growHairCards`, `strandCardTiles`, `HairCardLayout` | New | `tools/Surface` | Layered strand cards over hair, their tile and shift tile |
| `coveredShares`, `paintScalp` | New | `tools/Surface` | The scalp tinted under every hair style |
| `make_studio.py`, `studio.hdr` | New | `data/studio` | The studio environment image |
| `KeyedClip` | New | `tools/Motion` | Read and sample `.keys.json` clips |
| `CharacterShape` | New | `runtime/Character` | Blend the targets and bone offsets from slider values; the pose stage |
| `ShapeComponents` | New | `runtime/Character` | `md.CharacterShape`, `md.BoneShape`, `md.CreatorKit` components; the parts a hair style hides |
| `md_character_outputs`, `md_host_tool` | New | `cmake/MakersDozen.cmake` | Variant names at configure time; a host `md` for cross builds |
| `md_add_characters` | Modified | `cmake/MakersDozen.cmake` | One command per spec with every variant as output; uses `md_host_tool` |
| `CreatorScene`, `CreatorCharacter`, `TurntableCamera`, `CreatorChoices`, `CreatorOptions`, `PackSource` | New | `examples/CharacterCreator/src` | The app |
| Sample clips | New | `data/clips` | Idle, wave, march and cheer, MIT |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

```mermaid
classDiagram
    class CreatorScene {
        +create(MainSceneSetup) CreatorScene
        -readPack(path)
        -pickVariant(CreatorPick)
        -pickClip(clip)
        -setShapeValue(slider, value)
    }
    class CreatorCharacter {
        +create(renderer, library, pack) CreatorCharacter
        +shape() CharacterShape
        +kit() CreatorKitComponent
        +play(name, fadeSeconds) bool
        +update(seconds)
        +posedBounds() Aabb
    }
    class SpringChainStage {
        +create(animator, setup, config) SpringChainStage
        +setWind(wind)
    }
    class CharacterShape {
        +create(registry, scene, nodes, meshEntity, lookup) CharacterShape
        +setValue(parameter, value) bool
        +applyToPose(pose)
        +attach(animator) bool
    }
    class TurntableCamera {
        +frame(bounds)
        +follow(bounds, seconds)
        +setView(aspect, area)
        +turn(radians)
        +zoom(factor)
    }
    CreatorScene --> CreatorCharacter : owns one
    CreatorScene --> TurntableCamera : owns
    CreatorCharacter --> CharacterShape : owns
    CreatorCharacter --> SpringChainStage : owns, with its WindField
```

The `MorphTargetLookup` passed to `CharacterShape::create` is the seam that keeps it testable without a renderer: the
app passes `PackScene::findMorphTarget`, the tests a table.

Hair with a `sway` line cooks to spring chains (see the surface design). `CreatorCharacter::create` reads them with
`SpringChains::springChainsOf` and, when the pack has any, adds a `SpringChainStage` at order 1 after
`CharacterShape::attach`, because `attach` replaces every pose stage and the chains must swing from the shaped pose. A
`Wind::WindField` blows a breeze from the front of about 1.3 m/s, with gusts of ±60% every 2.5 s and 0.5 m/s eddies
0.6 m apart, advanced by `update` before the pose. The animator update stopping drops the stage before the animator.

##### 8.3.2 API Contracts

| Name | Signature | Behaviour | Errors |
|---|---|---|---|
| `CharacterShape::create` | `(ComponentRegistry&, SceneGraph&, span<const Entity> nodes, Entity meshEntity, MorphTargetLookup)` | Reads `md.CharacterShape` and `md.BoneShape`, finds each target's weight index | `nullopt` with a logged reason when a component is missing or malformed |
| `CharacterShape::setValue` | `(size_t parameter, float value) -> bool` | Clamps to [0, 1], writes the mesh's morph weights | `false` for an unknown parameter |
| `CharacterShape::attach` | `(SceneAnimator&) -> bool` | Sets the pose stage to `applyToPose` | `false` when the animator refuses |
| `creatorVariant` | `(kit, CreatorPick) -> optional<size_t>` | The outfit's variant | `nullopt` when the tint, outfit or hair style is out of range |
| `creatorHiddenParts` | `(kit, size_t hairStyle) -> uint64_t` | The parts of the other hair styles that this style does not share, as `MeshRenderer::hiddenParts` bits | 0 for an unknown style |
| `CreatorCharacter::wear` | `(CreatorPick) -> bool` | Sets the tint's material variant and the hair style's hidden parts on the body | `false` when the tint or hair style is out of range |
| `creatorPickOf` | `(kit) -> CreatorPick` | The skin tint, outfit and hair style the variant wears; a negative index reads as 0 | None |
| `md_add_characters` | `(target SPECS ... [WARDROBE] [DESTINATION] [OPTIONS])` | Builds every variant, cooks them for `target` | Configure error for a spec without a name |
| `charactercreator` | `[--pack] [--font] [--frames] [--skin-tint] [--outfit] [--hair-style] [--clip] [--shape p=v]... [--turn]` | Starts with the given look | Usage and exit code 1 |

A creator section:

```json
{
    "creator": {
        "shape": ["gender", {"name": "age", "range": [0.5, 1.0]}, "height", "weight", "muscle"],
        "skinTints": [{"name": "light", "label": "Light", "melanin": 0.12, "hemoglobin": 0.55}],
        "outfits": [{"name": "sunset", "label": "Sunset", "clothing": ["trousers", "tshirt"],
                     "colours": {"tshirt": [0.85, 0.35, 0.18]}}],
        "hairStyles": [{"name": "bob", "label": "Bob", "clothing": ["eyebrow001", "eyelashes01", "bob02"]}]
    }
}
```

`shape` names up to the eight phenotype parameters Anny has, each as a name that slides across [0, 1] or as an object
whose `range` limits the slider to part of it; the spec's phenotype value must lie in the range, and the slider's value
in `md.CharacterShape` is its place within the range. Only one target of each pair is non-zero at a time, so at most
eight are active, the engine's limit per draw. `skinTints`, `outfits` and `hairStyles` hold up to eight choices each,
and any may be empty. A hair style's garments are worn after the outfit's, and none of them may be worn already.
A garment a hair style wears that not every style wears must be cut out, so it becomes a part that can be hidden; each
style is fitted over the outfit alone, so styles never layer over each other. At most 63 parts fit the engine's mask of
64 drawn primitives, the body being the first.
Scenario: `creator.character.json` → `md build` → 3 GLBs, `creator-shirt`, `creator-jacket` and `creator-overalls`.

##### 8.3.2.1 Shading beyond metallic-roughness

A spec's `shading` section turns on what each needs from the app (`JunkEngine::Skin`, `JunkEngine::Strand`):

```json
"shading": {"skinScattering": 0.9, "hairStrands": true, "clothWeave": true}
```

| Key | What `md build` writes | Drawn with |
|---|---|---|
| `skinScattering` (0 to 1) | The skin's triangles stay the first primitive and the clothing's become the last part, sharing the atlas. The skin gets `junk.skin` with a half-size skin map: curvature in red (4 mm radius is 1, read with a material curvature of 0.25) and thickness in green, how far a ray from each skin vertex into the body runs before leaving through skin, over 20 mm, so ears, nostrils and fingers pass light | `Skin` family |
| `hairStrands` | Hair whose `.mhclo` has a `strands l` line grows two layers of strand cards over itself (`Surface::growHairCards`) where its texture is opaque, each card growing down the texture's v direction, drawn back onto the hair after each step and facing along the hair's smoothed normal: an under layer of about 10,000 cards a square metre, 8 to 4 mm wide, three segments up to 75% of `l`, 1 mm over the hair, and an outer layer of about 6,000, 5 to 1.5 mm wide, four segments up to `l`, up to 4 mm over it, of which the `messiness` share lift up to 8% of `l` further at their tips as stray hairs. Cards grow along the texture's strand direction averaged over the hair, so neighbours run together. The cards take their source vertex's skin weights and morph deltas, so they follow the head, the shape sliders and the guide chains. Each layer is its own part with a 512 × 256 tile of 20 fine strands per band, a fifth darker toward the roots and fading at the card's edges, and a shift tile that moves each strand's highlights (`Surface::strandCardTiles`, `junk.strand` shift scale 0.3), a primary highlight at 60% and a secondary one in the layer's colour: 85% of the hair's mean colour with a weaker highlight under, the mean colour over. The hair mesh itself stays under them as an undercoat (base colour factor 0.6, roughness 0.8), and the skin every hair style covers is tinted toward the hair's colour with a soft hairline (`Surface::coveredShares`, `Surface::paintScalp`). Brows and lashes stay plain cutouts | `Strand` family |
| `clothWeave` | Clothing is drawn apart as above, with a 256 px plain-weave detail normal tiling every 16 mm (a thread a millimetre wide), at strength 0.6, fading out between 0.4 m and 1.2 m from the camera, and `KHR_materials_sheen` in its own base colour at 60% and roughness 0.5 | Pbr with `DETAIL_NORMAL`; sheen once the engine has morphed sheen variants (E26) |

The studio environment, `data/studio/studio.hdr`, is a 512 × 256 Radiance image that
`data/studio/make_studio.py` writes: grey walls, a darker floor and a brighter ceiling in place of the flat ambient
light, and three soft boxes where the app's key, fill and rim lights come from, each giving 30% of its light's
illuminance, so reflections line up with the direct light. The app cooks it to `studio.junk`, makes it the renderer's
environment and turns it with the camera's yaw, since the lights turn with the camera. Character packs load with
`PackSceneOptions::m_reflectEnvironment`, so skin and cloth mirror it.

##### 8.3.3 Data Model

Per outfit GLB, on the root node: `md.CharacterShape` (`parameters`, `values`, `raiseTargets`, `lowerTargets`) and
`md.CreatorKit` (`character`, `skinTints`, `skinTintLabels`, `outfits`, `outfitLabels`, `hairStyles`, `hairStyleLabels`,
`variants`, `hairStyleParts`, `skinTint`, `outfit`, `hairStyle`); on each bone a shape moves: `md.BoneShape` (`targets`,
`offsets`). `hairStyleParts` holds per hair style a mask of the parts only it draws, bit i + 1 for part i because the
body is the first primitive. The body's first primitive maps one `KHR_materials_variants` material per skin tint, named
after the tint, that shares the normal and occlusion-roughness maps and swaps the base colour. The cook keeps them as
component records and material variants. Nothing is persisted on the device.

##### 8.3.4 Flows

```mermaid
sequenceDiagram
    autonumber
    participant U as Player
    participant S as CreatorScene
    participant P as PackSource
    participant C as CreatorCharacter
    U->>S: tap outfit "Jacket"
    S->>P: read("creator-jacket.junk")
    S->>S: status "Loading Light, Jacket, Bob..."
    alt read and place succeed
        P-->>S: pack bytes
        S->>C: create(renderer, library, pack)
        S->>C: shape values, play(clip)
        S->>S: replace the old character, keep the camera
        opt player picked again while loading
            S->>P: read(the latest pick)
        end
    else read or place fails
        S->>S: keep the old character, restore the picks
    end
```

1. A tint or hair style on the shown outfit is worn at once with `CreatorCharacter::wear`; another outfit starts a
   read, and picks during a read are queued as the latest choice.
2. The panel shows the variant being loaded.
3. to 6. The new character is placed with the player's shape values and clip, then replaces the old one.
7. A later pick made during the read is read next.
8. A failed read keeps the character on screen and puts the panel back.

##### 8.3.5 Integration Points

1. `md build` → `CharacterBuilder::build` **[Modified]** loops over outfits when the spec has a creator section.
2. `CharacterBuilder` → `AnnyEvaluator::evaluate` once per raise and lower target **[New calls]**.
3. `CharacterGltf::write` **[Modified]** writes morph targets, material variants and the components.
6. App: `MeshRenderer::partMaterials` and `hiddenParts` ← `CreatorCharacter::wear` **[New]**.
4. App: `SceneAnimator::setPoseStage` ← `CharacterShape::attach` **[New]**.
5. App: `SceneAnimator::addPoseStage` ← `SpringChainStage::create`, with `setWind` from a `WindField` **[New]**.

##### 8.3.6 Configuration and Feature Gating

`examples/CMakeLists.txt` adds the app when `junk_add_application` exists and the build is not Emscripten.
`MD_TOOL` points cross builds at a host `md`; without it they build one in `MakersDozenHostTools`.

### 9. Failure Scenarios and Edge Cases

| Scenario | Detection | Handling / Fallback | User-visible effect | Metric |
|---|---|---|---|---|
| First pack missing or unreadable | Read or `Pack::read` fails | Log and quit | App closes | `packUnavailable` log |
| Variant pack missing | Read fails | Keep the current character, restore picks | Panel goes back to the shown look | `packUnavailable` log |
| Font pack missing | Read fails | Draw without text | Panel without labels | `fontUnavailable` log |
| Pack without kit or shape | `CreatorCharacter::create` fails | As a missing pack | As above | `characterFailed` log |
| Clip missing | `play` fails | Keep the current clip | Button stays unselected | `clipUnavailable` log |
| Picks while loading | Read in flight | Remember the latest, read it next | One swap to the latest look | None |
| Tall shape or raised arms | Posed bounds grow | Camera follows the bounds | Camera pulls back | None |
| Unknown `--shape` name | `findParameter` fails | Ignore it | None | `unknownParameter` log |
| Rotation between portrait and landscape | Picture aspect changes | Rebuild the panel for the new layout | Panel moves | None |
| Studio pack missing or without an environment | Read, `Pack::read` or `PackScene::create` fails | Light with the flat ambient light | Flatter shading in shadow | `studioUnavailable` log |
| Panned off the character | Pan longer than the bounds' radius | Clamp the pan to the sphere around the bounds | The character stays in view | None |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

Single-threaded: pack reads complete through callbacks on the main thread; the scene polls their slots each frame.

#### 10.2 Availability and Resiliency

Every failure after the first character keeps the last good character on screen (§9).

#### 10.3 Performance

Per frame the device samples one clip, adds the offsets of the joints the shape moves in the pose stage, writes eight
morph weights, steps the guide chains of every hair style in the pack (8 for the short hair, 16 for the bob and 8 for the
ponytail, four to six links each) and draws one skinned mesh,
with one more draw for each cutout part such as hair. Frame time on target
devices: TBD (Q1).

#### 10.4 Scalability

Packs grow with outfits only; each tint adds one base colour texture to every pack and each hair style its own garments.
A character has at most 63 parts, so a few dozen hair style garments fit.

#### 10.5 Resource Footprint

The creator spec builds a showcase character: the standard rig, Anny's full triangle count with every hair style worn
(36,168 to 39,306 triangles, under a cap of 40,000, of which one hair style's are drawn, plus the strand cards) and a 2048 px atlas, so the
scanned face relief and the garments' own 2048 px textures show. Measured with three skin tints, three outfits and three
hair styles: one pack per outfit, 243 MB on the native CPU build (uncompressed RGBA8 textures with mipmaps) and
87.8 to 88.7 MB cooked for Android (ASTC), so the three packs come to about 265 MB. The strand cards account for most
of the growth from 35 MB: two layers of cards over each style come to 8,384 triangles for the short hair, 22,796 for the
bob and 17,752 for the ponytail (one style's are drawn), each card vertex carrying its own morph target deltas. A
skin tint adds one base colour atlas to each pack; the normal and occlusion-roughness atlases are shared, and the skin
map (1024 px), the weave tile and the strand and shift tiles (256 × 128) add about 1 MB per Android pack. The studio pack is
0.52 MB. The APK is 343 MB: the packs are stored uncompressed, and the app's library is 75.5 MB with the Skin and
Strand families' shader variants and the sheen and specular twin of every lit Pbr variant. The font pack is 0.43 MB.
The character is lit by a studio rig that turns with the camera: a warm key light that casts shadows, a cool fill and a
rim light, and the studio environment. The key's shadow takes one 2048² depth map (16 MB at 32 bits) and one more pass
over the character each frame. The view is tone mapped (ACES fitted, E19) and drawn with four samples per pixel (E16),
falling back to one where the device refuses; the studio environment gives directional ambient light and reflections
(E23).

#### 10.6 Security and Privacy

No new security or privacy concerns: the app reads only its own packs and stores and sends nothing.

### 11. Backward Compatibility and Migration

Specs without `creator` build exactly as before (one GLB named after the spec, no shape components). The
`md_add_characters` signature is unchanged; it now also accepts specs with a creator section and cross builds.

### 12. Rollout and Rollback

The app is a sample; nothing depends on it. Rollback is removing `add_subdirectory(CharacterCreator)`.

### 13. Observability

#### 13.1 Metrics

N/A — a sample app with no telemetry.

#### 13.2 Alarms

N/A — no service.

#### 13.3 Logging

With `JUNK_DEBUG_TOOLS`, tag `CharacterCreator`: `readingPack`, `characterPlaced` (character, nodes, parameters,
clips, spring chains), `packUnavailable`, `packUnreadable`, `characterFailed`, `fontUnavailable`, `clipUnavailable`,
`noSuchVariant`, `noSuchLook`, `unknownParameter`, `renderFailed`, `multisamplingUnavailable`, `studioUnavailable`,
`uiFailed`.

### 14. Test Plan

| # | Level | Priority | Scenario | Expected result | Covers |
|---|---|---|---|---|---|
| T1 | Unit | P0 | `CreatorSpecTest` cases in `CharacterSpecTest` | Creator sections parse and bad ones are refused | FR-5 |
| T2 | Unit | P0 | `CharacterBuilderTest` creator and clip cases, `CharacterGltfTest` material variants | One character per outfit, tint material variants, hair style parts fitted over the outfit alone, targets, offsets, kit, keyed clips | FR-5, FR-7 |
| T3 | Unit | P0 | `CharacterShapeTest`, `ShapeComponentsTest` | Weights and offsets follow the values; components bind | FR-1 |
| T4 | Integration | P0 | `CharacterShapeFromBuildTest` | A built character's shape drives its mesh | FR-1, FR-5 |
| T5 | Unit | P0 | `KeyedClipTest` | Keyed clips read and sample | FR-7 |
| T6 | Unit | P0 | `MakersDozenCharacterCreatorTest` | Options, slider maths, view area, camera framing and following | FR-1, FR-8, §9 |
| T2b | Unit | P0 | `CharacterSpecTest` shading, `SkinScatteringTest`, `DetailMapsTest`, `AtlasTest` vertex values and eyes, `HairCardsTest`, `CharacterGltfTest` skin, strand, detail and sheen, `CharacterBuilderTest` shading | Skin map curvature and thickness, a seamless weave, pupil, iris and white by angle from each eye's fitted centre, strand cards that grow down the texture, follow the hair, stop where it fades or ends and take their source's weights, extras naming the right textures, skin, clothing and strand cards drawn apart | FR-10 |
| T6b | Unit | P0 | `TurntableCameraTest` pan and zoom | Pans follow the drag within the bounds, zooming keeps the point under the cursor, a reset looks at the whole character | FR-9 |
| T7 | Manual | P0 | Native run with `--frames`, every tint, outfit, hair style, clip and extreme shape, landscape and portrait | Character framed, picks shown | FR-1 to FR-3, FR-8 |
| T8 | Manual | P0 | Install the APK on a phone | Runs at 60 fps, touch works | FR-4, NFR-1; not yet done |

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | What we need | Status |
|---|---|---|
| JunkEngine de2f011 | Morph weights, pose stage, Ui2d widgets, Android packaging, spring chains, wind field, material variants and hidden parts (E12), multisampling (E16), strand, skin, sheen, detail normal and environment shading (E17, E20 to E23), tone mapping (E19), staged assets without old packs (E18) | Available |
| Fira Sans (OFL) | Panel font, pinned commit and SHA-256 | Downloaded at configure time |
| Android SDK and NDK | APK builds | Installed by whoever builds the APK |

#### 15.2 Implementation Plan

| # | Task | Files | Depends on |
|---|---|---|---|
| 1 | Creator section in the spec | `tools/Character`, `schema/` | — |
| 2 | Morph targets in the glTF writer | `tools/Gltf`, `tools/Surface` | — |
| 3 | Keyed clips | `tools/Motion`, `data/clips`, `schema/` | — |
| 4 | Variants, shape targets and kit in the builder | `tools/Build`, `tools/Cli` | 1, 2, 3 |
| 5 | Shape runtime | `runtime/Character` | 4 |
| 6 | Build rules for variants and cross builds | `cmake/MakersDozen.cmake` | 4 |
| 7 | The app | `examples/CharacterCreator` | 5, 6 |

### 16. Future Work

- Text-to-motion panel once phase 4 ships its model (Q4).
- Finer sliders such as jaw width, from MakeHuman's CC0 shape files, once the engine blends more than eight morph
  targets per draw (E24); set aside for now.
- Pores as a tiled detail normal on scattering skin, skin's own reflectance and cloth sheen on morphed meshes (E25,
  E26).
- More than one pose stage, so the ragdoll and the shape can run together (Q3); the ragdoll then also needs refitting to
  the shape.
- Saving and loading a created look.

### 17. References

- MakersDozen plan, phases 2 and 4.
- `docs/design/character-pipeline.md`, `surface.md`, `motion-data.md`, `ragdoll.md`.
- JunkEngine `cmake/JunkApplication.cmake` (Android packaging) and `examples/UiGallery` (widgets).
