# Creator Section — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-23 | MakersDozen plan, phase 2 in-game creator and phase 4 text-to-motion; `character-pipeline.md`; `character-creator.md`; `surface.md`; `motion-data.md` |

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
plan's phase 2 asks for characters a player can reshape at run time, with a choice of skin tint, outfit and hair style.

This design adds a `creator` section to the character spec, has `md build` turn it into one character per outfit with
body shape targets, a skin tint material variant per tint, a part per hair style garment and a creator kit component,
and adds `CharacterShape` to the runtime library to drive the shape at run time. The Character Creator demo does not
use packs built this way: it makes its characters on the device (`character-creator.md`).

#### 1.1 Problem Statement

A player cannot shape or dress a character made by `md build` while an application runs: every look needs a new build.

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
4. The application shows that character as it was built.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Priority | Requirement | Source |
|---|---|---|---|
| FR-1 | P0 | As a player, I can move body shape sliders (the spec's shape parameters) and see the body and skeleton change at once, while a clip plays. | Plan, phase 2 creator |
| FR-2 | P0 | As a player, I can pick a skin tint, an outfit and a hair style from the ones the spec offers, keeping my body shape, clip and camera. | Plan, phase 2 creator |
| FR-5 | P0 | Given a spec with a `creator` section, `md build` writes one GLB per outfit, each with the shape targets, bone offsets, a material variant per skin tint, its hair styles as parts and the creator kit. | Plan, phase 2 creator |
| FR-7 | P1 | Clips can be hand keyed (`.keys.json`) so the sample ships motion without motion capture data. | CMU terms forbid shipping CMU data |
| FR-10 | P0 | Skin scatters light under its surface and glows where it is thin, hair shows highlights along its strands, and clothing shows a woven surface up close. | User request |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Frame time | One creator character, animated and shaped | 60 fps on a Pi 5 (baseline) and a mid-range Android phone (ideal); not yet measured, TBD |
| NFR-2 | Memory | One outfit's pack in memory at a time, plus the next while it loads; tints and hair styles switch without a load | Two packs; pack sizes in §10.5 |
| NFR-3 | Morph budget | Active morph targets per draw | At most `MAX_ACTIVE_MORPH_TARGETS` (8): one of each parameter's pair is non-zero at a time |
| NFR-4 | Licensing | Shipped clips and model data | MIT clips, no CMU data; applications that ship a pack credit Digital Reality Lab for the skin detail derived from its CC BY 4.0 scan |
| NFR-5 | Backward compatibility | Specs without `creator` | Build exactly as before |
| NFR-6 | Observability | Logs for load, swap and failure | §13.3 |

#### 4.3 Out of Scope

- Clothing that changes shape on the device or per-garment picks: an outfit is a whole variant and a hair style a set
  of parts (§7).
- Hair that sways in the wind: it waits for engine support (scene wind, spring chains, more than one pose stage).
- Saving a created character to disk or sharing it: no storage format is defined yet.
- The ragdoll following the shape: the ragdoll stays fitted to the spec's body (§16).

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The engine at `MD_JUNK_ENGINE_GIT_TAG` (de2f011, E1 to E23) provides morph weights per entity, a
  pose stage on `SceneAnimator`, material variants with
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

### 6. Design Tenets / Goals

1. Everything heavy happens in `md build`; the device only blends weights and reads packs.
2. Use the stock engine and cook; ask the engine for changes, never work around it in MakersDozen.
3. Ship nothing whose licence forbids it.

### 7. Alternatives Considered

| Criterion | A: Prebuilt variant packs | B: One pack per outfit, swap materials and parts at run time (Recommended) | C: Evaluate Anny on the device |
|---|---|---|---|
| Meets FR-2 | ✅ | ✅ | ✅ |
| Needs engine changes | No | Yes: material variants and hidden parts (E12, now in the engine) | No, but a large model and evaluator in the application |
| Device memory | One variant (two while swapping) | One outfit with every tint's base colour (two while changing outfit) | Model data plus generated meshes |
| Swap time | One pack read | Instant for tints and hair styles; one pack read per outfit | Mesh generation per change |
| Build output size | One pack per variant (27 for 3 tints, 3 outfits and 3 hair styles) | One pack per outfit (3) | One pack plus the model |

**Decision:** B, now that the engine swaps materials and hides parts (E12). A shipped first because it needed nothing
new from the engine, but wrote 27 packs for three tints, outfits and hair styles. Outfits stay whole packs because each
refits the body and hides different skin. C was rejected for these packs: their anatomy, atlases and strand cards are
far beyond a device's budget to build.

Body shape uses morph targets with joint offsets (D) rather than a variant per shape (E): shape is continuous, so
variants cannot cover it.

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph build["Build machine"]
        spec[("spec with a creator section")] --> md["md build"]
        keys[("data/clips/*.keys.json")] --> md
        md --> glb[("name-outfit.glb")]
        glb --> cook["junk-cook"]
        cook --> packs[("name-outfit.junk")]
    end
    subgraph app["Application (device)"]
        shape["Character::CharacterShape"] --> animator[["SceneAnimator"]]
    end
    packs --> shape
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3cd,stroke:#b8860b
    classDef existing fill:#eeeeee,stroke:#666666
    class shape,keys new
    class md,spec modified
    class cook,animator,glb,packs existing
```

*Legend: green = new, yellow = modified, grey = unchanged (engine).*

1. `md build` writes one GLB per outfit of the creator section, each with shape targets, bone offsets, a material
   variant per skin tint, each hair style's own garments as parts and the kit.
2. The stock cook turns each into a pack.
3. On the device, the application places the pack of an outfit and attaches `CharacterShape` to its animator as the pose
   stage. A tint or hair style sets the mesh renderer's part materials and hidden parts in place; an outfit reads its
   pack.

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
| `KeyedClip` | New | `tools/Motion` | Read and sample `.keys.json` clips |
| `CharacterShape` | New | `runtime/Character` | Blend the targets and bone offsets from slider values; the pose stage |
| `ShapeComponents` | New | `runtime/Character` | `md.CharacterShape`, `md.BoneShape`, `md.CreatorKit` components; the parts a hair style hides |
| `md_character_outputs`, `md_host_tool` | New | `cmake/MakersDozen.cmake` | Variant names at configure time; a host `md` for cross builds |
| `md_add_characters` | Modified | `cmake/MakersDozen.cmake` | One command per spec with every variant as output; uses `md_host_tool` |
| Sample clips | New | `data/clips` | Idle, wave, march and cheer, MIT |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

```mermaid
classDiagram
    class CharacterShape {
        +create(registry, scene, nodes, meshEntity, lookup) CharacterShape
        +setValue(parameter, value) bool
        +applyToPose(pose)
        +attach(animator) bool
    }
```

The `MorphTargetLookup` passed to `CharacterShape::create` is the seam that keeps it testable without a renderer:
applications pass `PackScene::findMorphTarget`, the tests a table.

Hair with a `sway` line cooks to spring chains (see `surface.md`). An application adds their `SpringChainStage` after
`CharacterShape::attach`, because `attach` replaces every pose stage and the chains must swing from the shaped pose.

##### 8.3.2 API Contracts

| Name | Signature | Behaviour | Errors |
|---|---|---|---|
| `CharacterShape::create` | `(ComponentRegistry&, SceneGraph&, span<const Entity> nodes, Entity meshEntity, MorphTargetLookup)` | Reads `md.CharacterShape` and `md.BoneShape`, finds each target's weight index | `nullopt` with a logged reason when a component is missing or malformed |
| `CharacterShape::setValue` | `(size_t parameter, float value) -> bool` | Clamps to [0, 1], writes the mesh's morph weights | `false` for an unknown parameter |
| `CharacterShape::attach` | `(SceneAnimator&) -> bool` | Sets the pose stage to `applyToPose` | `false` when the animator refuses |
| `creatorVariant` | `(kit, CreatorPick) -> optional<size_t>` | The outfit's variant | `nullopt` when the tint, outfit or hair style is out of range |
| `creatorHiddenParts` | `(kit, size_t hairStyle) -> uint64_t` | The parts of the other hair styles that this style does not share, as `MeshRenderer::hiddenParts` bits | 0 for an unknown style |
| `creatorPickOf` | `(kit) -> CreatorPick` | The skin tint, outfit and hair style the variant wears; a negative index reads as 0 | None |
| `md_add_characters` | `(target SPECS ... [WARDROBE] [DESTINATION] [OPTIONS])` | Builds every variant, cooks them for `target` | Configure error for a spec without a name |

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

A spec's `shading` section turns on what each needs from the application (`JunkEngine::Skin`, `JunkEngine::Strand`):

```json
"shading": {"skinScattering": 0.9, "hairStrands": true, "clothWeave": true}
```

| Key | What `md build` writes | Drawn with |
|---|---|---|
| `skinScattering` (0 to 1) | The skin's triangles stay the first primitive and the clothing's become the last part, sharing the atlas. The skin gets `junk.skin` with a half-size skin map: curvature in red (4 mm radius is 1, read with a material curvature of 0.25) and thickness in green, how far a ray from each skin vertex into the body runs before leaving through skin, over 20 mm, so ears, nostrils and fingers pass light | `Skin` family |
| `hairStrands` | Hair whose `.mhclo` has a `strands l` line grows two layers of strand cards over itself (`Surface::growHairCards`) where its texture is opaque, each card growing down the texture's v direction, drawn back onto the hair after each step and facing along the hair's smoothed normal: an under layer of about 10,000 cards a square metre, 8 to 4 mm wide, three segments up to 75% of `l`, 1 mm over the hair, and an outer layer of about 6,000, 5 to 1.5 mm wide, four segments up to `l`, up to 4 mm over it, of which the `messiness` share lift up to 8% of `l` further at their tips as stray hairs. Cards grow along the texture's strand direction averaged over the hair, so neighbours run together. The cards take their source vertex's skin weights and morph deltas, so they follow the head, the shape sliders and the guide chains. Each layer is its own part with a 512 × 256 tile of 20 fine strands per band, a fifth darker toward the roots and fading at the card's edges, and a shift tile that moves each strand's highlights (`Surface::strandCardTiles`, `junk.strand` shift scale 0.3), a primary highlight at 60% and a secondary one in the layer's colour: 85% of the hair's mean colour with a weaker highlight under, the mean colour over. The hair mesh itself stays under them as an undercoat (base colour factor 0.6, roughness 0.8), and the skin every hair style covers is tinted toward the hair's colour with a soft hairline (`Surface::coveredShares`, `Surface::paintScalp`). Brows and lashes stay plain cutouts | `Strand` family |
| `clothWeave` | Clothing is drawn apart as above, with a 256 px plain-weave detail normal tiling every 16 mm (a thread a millimetre wide), at strength 0.6, fading out between 0.4 m and 1.2 m from the camera, and `KHR_materials_sheen` in its own base colour at 60% and roughness 0.5 | Pbr with `DETAIL_NORMAL`; sheen once the engine has morphed sheen variants (E26) |

##### 8.3.3 Data Model

Per outfit GLB, on the root node: `md.CharacterShape` (`parameters`, `values`, `raiseTargets`, `lowerTargets`) and
`md.CreatorKit` (`character`, `skinTints`, `skinTintLabels`, `outfits`, `outfitLabels`, `hairStyles`, `hairStyleLabels`,
`variants`, `hairStyleParts`, `skinTint`, `outfit`, `hairStyle`); on each bone a shape moves: `md.BoneShape` (`targets`,
`offsets`). `hairStyleParts` holds per hair style a mask of the parts only it draws, bit i + 1 for part i because the
body is the first primitive. The body's first primitive maps one `KHR_materials_variants` material per skin tint, named
after the tint, that shares the normal and occlusion-roughness maps and swaps the base colour. The cook keeps them as
component records and material variants. Nothing is persisted on the device.

##### 8.3.4 Flows

N/A — the build runs once per spec, and `CharacterShape` is a pose stage without states of its own.

##### 8.3.5 Integration Points

1. `md build` → `CharacterBuilder::build` **[Modified]** loops over outfits when the spec has a creator section.
2. `CharacterBuilder` → `AnnyEvaluator::evaluate` once per raise and lower target **[New calls]**.
3. `CharacterGltf::write` **[Modified]** writes morph targets, material variants and the components.
4. Application: `SceneAnimator::setPoseStage` ← `CharacterShape::attach` **[New]**.

##### 8.3.6 Configuration and Feature Gating

`MD_TOOL` points cross builds at a host `md`; without it they build one in `MakersDozenHostTools`.

### 9. Failure Scenarios and Edge Cases

| Scenario | Detection | Handling / Fallback | User-visible effect | Metric |
|---|---|---|---|---|
| Unknown phenotype in `shape`, or a value outside its range | `CreatorSpec` parsing | Refuse the spec with the reason | Build error | None |
| Pack without kit or shape | `CharacterShape::create` finds no component | Return nothing, log the reason | The application decides | None |
| Tint, outfit or hair style out of range | `creatorVariant` | Return nothing | The application decides | None |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

N/A — the shape is applied on the caller's thread each frame.

#### 10.2 Availability and Resiliency

Failures leave the character in the spec's own shape (§9).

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

Measured with a standard rig, Anny's full triangle count, three skin tints, three outfits, three hair styles and a
2048 px atlas: one pack per outfit of 36,168 to 39,306 triangles plus strand cards, 243 MB on the native CPU build
(uncompressed RGBA8 textures with mipmaps) and 87.8 to 88.7 MB cooked for Android (ASTC). A skin tint adds one base
colour atlas to each pack; the normal and occlusion-roughness atlases are shared.

#### 10.6 Security and Privacy

No new security or privacy concerns: the build reads the spec and the wardrobe, and `CharacterShape` its own pack.

### 11. Backward Compatibility and Migration

Specs without `creator` build exactly as before (one GLB named after the spec, no shape components). The
`md_add_characters` signature is unchanged; it now also accepts specs with a creator section and cross builds.

### 12. Rollout and Rollback

Specs opt in with a `creator` section; rollback is removing it.

### 13. Observability

#### 13.1 Metrics

N/A — build tools and a library without telemetry.

#### 13.2 Alarms

N/A — no service.

#### 13.3 Logging

`md build` logs each variant it writes and why it refuses a spec; `CharacterShape::create` logs the component it lacks.

### 14. Test Plan

| # | Level | Priority | Scenario | Expected result | Covers |
|---|---|---|---|---|---|
| T1 | Unit | P0 | `CreatorSpecTest` cases in `CharacterSpecTest` | Creator sections parse and bad ones are refused | FR-5 |
| T2 | Unit | P0 | `CharacterBuilderTest` creator and clip cases, `CharacterGltfTest` material variants | One character per outfit, tint material variants, hair style parts fitted over the outfit alone, targets, offsets, kit, keyed clips | FR-5, FR-7 |
| T3 | Unit | P0 | `CharacterShapeTest`, `ShapeComponentsTest` | Weights and offsets follow the values; components bind | FR-1 |
| T4 | Integration | P0 | `CharacterShapeFromBuildTest` | A built character's shape drives its mesh | FR-1, FR-5 |
| T5 | Unit | P0 | `KeyedClipTest` | Keyed clips read and sample | FR-7 |
| T2b | Unit | P0 | `CharacterSpecTest` shading, `SkinScatteringTest`, `DetailMapsTest`, `AtlasTest` vertex values and eyes, `HairCardsTest`, `CharacterGltfTest` skin, strand, detail and sheen, `CharacterBuilderTest` shading | Skin map curvature and thickness, a seamless weave, pupil, iris and white by angle from each eye's fitted centre, strand cards that grow down the texture, follow the hair, stop where it fades or ends and take their source's weights, extras naming the right textures, skin, clothing and strand cards drawn apart | FR-10 |

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | What we need | Status |
|---|---|---|
| JunkEngine de2f011 | Morph weights, pose stage, spring chains, material variants and hidden parts (E12), multisampling (E16), strand, skin, sheen, detail normal and environment shading (E17, E20 to E23), tone mapping (E19), staged assets without old packs (E18) | Available |

#### 15.2 Implementation Plan

| # | Task | Files | Depends on |
|---|---|---|---|
| 1 | Creator section in the spec | `tools/Character`, `schema/` | — |
| 2 | Morph targets in the glTF writer | `tools/Gltf`, `tools/Surface` | — |
| 3 | Keyed clips | `tools/Motion`, `data/clips`, `schema/` | — |
| 4 | Variants, shape targets and kit in the builder | `tools/Build`, `tools/Cli` | 1, 2, 3 |
| 5 | Shape runtime | `runtime/Character` | 4 |
| 6 | Build rules for variants and cross builds | `cmake/MakersDozen.cmake` | 4 |

### 16. Future Work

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
