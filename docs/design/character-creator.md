# Character Creator — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-23 | `creator-section.md`; `character-pipeline.md`; `surface.md` |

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

`md build` makes one character from a spec, ahead of time. A creator section widens that to a handful of outfits, tints
and hair styles (`creator-section.md`), but every choice adds a pack of tens of megabytes, hair is made of cards, and
the face cannot change.

This design makes the whole character on the device from a recipe of about forty numbers: body, face, skin, eyes, hair,
beard, body hair and clothes. The heavy work, such as subdivision weights, garment bindings, follicle placement and
motion retargeting, is done once by Python exporters and shipped as 27 MB of arrays and images. At run time a library,
`MakersDozen::Creator`, turns a recipe into meshes and textures, in tens of milliseconds for a step of a body slider,
and moves the result.

`examples/CharacterCreator` shows it in a web browser through WebGPU, with a page of sliders around the picture, and
natively from the command line.

#### 1.1 Problem Statement

A player cannot make a believable person of their own on a device: neither the packs nor the card hair of the earlier
creator allow for continuous choice or hold up in a close view.

### 2. Glossary

| Term | Definition |
|---|---|
| Recipe | `Creator::CharacterRecipe`: the numbers, styles and colours that describe one character. |
| Anny | NAVER's parametric body model, the source of the body's shapes and rig (`data/anny`). |
| Cage | The coarse quad mesh Anny deforms, of 13,718 vertices. |
| Surface | The mesh that is drawn: the cage after Catmull-Clark subdivision. |
| Stencil | The cage vertices and weights that give one surface vertex. |
| Follicle | A place in a surface triangle that a hair grows from, with a direction, a threshold and a relative length. |
| Strand | One hair, as a line of points, drawn as a ribbon that faces the camera. |
| Guide | A coarse chain of nodes that is simulated; the strands around it follow. |
| Lock | Strands that lie together because their tips are drawn towards one another. |
| MDCA | "MakersDozen creator arrays", the `.mdca` files: named arrays with a type, a shape and a scale. |
| SDF | Signed distance field: how far each point of a grid is from the skin, negative inside. |
| WebGPU | The browser interface to the graphics processor that JunkEngine's `RhiWebGpu` uses. |
| WebAssembly | The format browsers run compiled C++ in. |
| CPU, GPU | Central and graphics processing unit. |

### 3. Background and Current Architecture

JunkEngine provides the renderer (`Junk::Render::ForwardRenderer`), scene graph, skinned meshes, custom material
families (`MaterialShaderLibrary` with Slang sources), environments, tone mapping, and `junk_add_application()` for
native and Emscripten builds. MakersDozen provides `md build` for characters made ahead of time and
`MakersDozen::Character` and `Ragdoll` for driving them.

```mermaid
sequenceDiagram
    autonumber
    participant B as Build machine
    participant A as Application
    B->>B: md build (one GLB per outfit)
    B->>B: junk-cook (one pack per outfit)
    B-->>A: packs
    A->>A: read a pack, blend up to eight morph targets
```

*Characters made ahead of time.*

1. The build machine evaluates Anny, dresses and paints the body.
2. The cook turns each result into a pack.
3. The packs ship with the application.
4. The application chooses among them.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Priority | Requirement | Source |
|---|---|---|---|
| FR-1 | P0 | As a player, I can set an adult's age, height, muscle, weight, build and ancestry and see the body follow. | User request |
| FR-2 | P0 | As a player, I can shape the face and choose the skin's tone, freckles, flush and wrinkles. | User request (realism) |
| FR-3 | P0 | As a player, I can choose the hair's style, length, thickness and colour, a beard, and how much body hair grows. | User request |
| FR-4 | P0 | Hair is made of strands that shine along their length, shade one another and swing as the character moves. | User request |
| FR-5 | P0 | As a player, I can dress the character; clothes fit every body and follow every motion. | User request |
| FR-6 | P0 | The character is fully rigged, including fingers, jaw, eyes, lids and brows, and plays preset clips with smooth transitions. | User request |
| FR-7 | P0 | The creator runs as a web application on a phone and on a computer, with touch, mouse and keyboard. | User request |
| FR-8 | P0 | Characters are adults and always wear clothes. | Maintainers |
| FR-9 | P1 | The page keeps the character between visits and can undo changes. | Maintainers |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Latency | A slider of the body is moved | A new body within 0.1 s on the main thread; measured in §10.3 |
| NFR-2 | Frame time | Animation on a phone | Smooth; the page lowers resolution and strand count until it is. Not yet measured on a phone: TBD |
| NFR-3 | Network | First visit | At most 20 MB; measured in §10.5 |
| NFR-4 | Resiliency | A file or the device fails | A sentence that says so instead of an empty picture |
| NFR-5 | Security / Privacy | What the player makes | Stays in their browser |
| NFR-6 | Backward compatibility | `md build`, its creator section and the runtime libraries | Unchanged |
| NFR-7 | Licensing | Shipped data | CC0, Apache-2.0 or CC BY 4.0, credited in `NOTICE` and in the page |

#### 4.3 Out of Scope

- An Android package: the web application covers phones, and one of the two was asked for.
- Exporting a character as a file: no format is agreed.
- Children: the model's younger shapes are not exported.
- Cloth simulation: clothes follow the skin; only hair swings.
- Feeding a made character to `MakersDozen::Ragdoll`: the ragdoll expects a pack's components.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The browser offers WebGPU. Chrome does on Android 12 and later and on desktops, Safari from version 26.
- The page is served with files beside it; nothing else is reached but the font.

#### 5.2 Constraints

- JunkEngine changes must be generic. None were needed.
- Single-threaded WebAssembly: the page cannot count on the headers threads need.
- At most four joints per vertex in the engine's skinned meshes.

#### 5.3 Open Questions

| # | Question | Impact on design | Owner | Status |
|---|---|---|---|---|
| Q1 | Frame time on mid-range phones | The first level of `QUALITIES` in the page | Maintainers | Open: needs a device run |
| Q2 | Should a made character be saved as a file? | §16 | Maintainers | Open |

### 6. Design Tenets / Goals

1. Work out ahead of time whatever does not depend on the recipe.
2. Every value of every slider gives a plausible person; there are no broken corners.
3. What a close view shows decides: geometry for hair, photographs for skin, reflections in the eyes.
4. Answer at once with the parts that changed, and finish the costly ones when the player pauses.
5. Leave the engine alone unless the need is generic.

### 7. Alternatives Considered

| Criterion | A: Make the character on the device from arrays (Recommended) | B: Packs with morph targets | C: Evaluate on a server |
|---|---|---|---|
| Meets FR-1, FR-2 | ✅ any number of sliders | ❌ eight active targets | ✅ |
| Meets FR-3, FR-4 | ✅ grown strands | ❌ cards fixed in the pack | ✅ |
| Meets FR-7 | ✅ 20 MB once | ❌ 88 MB per outfit | ❌ needs a service |
| Complexity | A new runtime library | Exists | New library and service |

**Decision:** A. B's fatal flaw is its size and fixed looks, C's the service it needs.

| Criterion | Strands as ribbons (Recommended) | Cards with textures |
|---|---|---|
| Close view | Single hairs, shine along each | Repeats and hard edges |
| Styles from numbers | ✅ combed by rules | ❌ each authored |
| Cost | More triangles, scaled by quality | Fewer triangles, more overdraw |

**Decision:** strands, because they are what makes hair look and move like hair; the quality level sets how many.

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph build["Exported once"]
        export["training/creator_export"] --> data[("data/creator")]
    end
    subgraph page["Browser page"]
        controls["web/index.html"]
    end
    subgraph app["CharacterCreator"]
        port["CreatorPortInterface"] --> scene["CreatorScene"]
        scene --> camera["PortraitCamera"]
    end
    subgraph library["MakersDozen::Creator"]
        space["BodySpace"] --> model["CharacterModel"]
        animator["Animator"] --> model
        studio["Studio"]
    end
    data --> controls
    controls -->|"files, commands"| port
    scene --> model
    scene --> animator
    scene --> studio
    model --> renderer[["Junk::Render"]]
    studio --> renderer
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3cd,stroke:#b8860b
    classDef existing fill:#eeeeee,stroke:#666666
    class export,data,controls,port,scene,camera,space,model,animator,studio new
    class renderer existing
```

*Legend: green = new, yellow = modified, grey = unchanged (engine).*

1. The exporters write the body, skins, garments and motion to `data/creator`.
2. The page fetches what the application asks for and turns every control into a line of text (§8.3.2).
3. `CreatorScene` applies the lines to the recipe, the camera and the animator.
4. `CharacterModel` rebuilds the parts of the character whose numbers changed.
5. `Animator` works out each frame's pose, and the model moves the skin, the hair and the eyes with it.

#### 8.2 Components

| Component | New / Modified | Location | Responsibility |
|---|---|---|---|
| `ArrayFile` | New | `runtime/Creator` | Reads `.mdca` files and refuses broken ones |
| `CharacterRecipe` | New | `runtime/Creator` | The numbers of a character, by name and in range |
| `BodySpace`, `RefinedSurface` | New | `runtime/Creator` | The body of a recipe: cage, surface, normals, joints, eyes |
| `Garment`, `ClothLayers` | New | `runtime/Creator` | Clothes bound to the cage, kept clear of the skin and of what they are worn over |
| `SkinPainter` | New | `runtime/Creator` | Mixes skin photographs by age, ancestry and gender, and draws the finest hairs into them |
| `Follicles`, `HairGroom` | New | `runtime/Creator` | Hair roots on a body; combing, gathering and curling them into a style |
| `DistanceField` | New | `runtime/Creator` | The SDF hair and guides keep out of |
| `HairShade` | New | `runtime/Creator` | How much light reaches hair and skin through the hair |
| `HairMotion` | New | `runtime/Creator` | Swings the guides |
| `MotionLibrary`, `Animator` | New | `runtime/Creator` | Clips for any body; fades, planted feet, breath, blinks, gaze, expression |
| `CharacterModel` | New | `runtime/Creator` | Puts all of these into a scene and rebuilds what a change needs |
| `Studio`, `StudioLight` | New | `runtime/Creator` | Lights, backdrop and the environment that skin and eyes mirror |
| Shaders | New | `runtime/Creator/shaders` | `HumanSkin`, `HumanHair`, `HumanEye`, `HumanCloth`, `CreatorStudio` |
| `CreatorScene`, `PortraitCamera`, `CreatorCommand`, `CreatorPortInterface` | New | `examples/CharacterCreator/src` | The application |
| Page | New | `examples/CharacterCreator/web` | Controls, files, quality, undo and storage |
| Exporters | New | `training/creator_export` | `data/creator`; see their README |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

```mermaid
classDiagram
    class CharacterModel {
        +create(renderer, library, scene, body, space) CharacterModel
        +missingFiles(recipe) List~string~
        +addFile(name, bytes) bool
        +show(recipe) bool
        +refine() bool
        +pose(animator, seconds)
    }
    class Animator {
        +create(space, library) Animator
        +setBody(body, armSpread)
        +play(clip, loops)
        +setExpression(expression)
        +advance(seconds)
    }
    class CreatorPortInterface {
        <<interface>>
        +request(name)
        +take(name) RequestedFile
        +nextCommand() string
        +report(word, about)
    }
    class CreatorScene {
        +update(seconds)
    }
    class PortraitCamera {
        +transform() Transform
        +lens() Lens
    }
    CreatorScene --> CreatorPortInterface : reads files and commands
    CreatorScene --> CharacterModel : owns
    CreatorScene --> Animator : owns
    CreatorScene --> PortraitCamera : owns
    CharacterModel --> BodySpace : uses
    Animator --> BodySpace : uses
```

`CreatorPortInterface` is the seam between the application and its platform: `Web/CreatorPort.cpp` talks to the page,
`Native/CreatorPort.cpp` reads files, arguments and the standard input. Everything below `CharacterModel` is plain data
in and out, and tested without a device.

**Body.** Anny blends shapes of the cage by the products of its phenotype weights. The exporter reduces the 336 adult
ones to 104 principal components; a recipe gives the components' coefficients, and the cage is their weighted sum. The
weight slider goes on past Anny's lightest and heaviest shapes, whose bodies differ less than people do. Height is
solved for, not approximated: the two extreme heights are blended so that the sole and the crown are the asked distance
apart. The surface is the cage times its stencils, then normals from its triangles.

**Skin.** The colour is a mix of MakeHuman's photographed skins (18 of them, by age, ancestry and gender), mixed as
absorption so that halves of light and dark skin give a brown and not a grey. Freckles, age spots and stubble are
drawn into it by their density per area. `HumanSkin` adds a relief of wrinkles and pores, light that spreads under the
surface by the skin's curvature, light through the ears, and two layers of shine. Red light uses softer normals than
green and blue, which is what keeps deep wrinkles from looking carved.

**Hair.** Every strand starts at a follicle and grows in steps along a direction field that the style's comb, its
weight, the skull and the face shape; the SDF keeps it off the skin and clothes. Strands are then gathered into locks,
waved or curled, and smoothed. `HumanHair` shades a strand with three lobes: a white shine at the surface, a coloured
one from light that crossed the hair, and light passed through it, each dimmed by `HairShade`. A few hundred
guides swing with position-based dynamics; each strand is skinned to its two nearest guides.

**Eyes.** Each eye is a sphere with a cornea. `HumanEye` refracts the view into the iris behind the cornea, darkens
the white under the lid, and mirrors the studio.

**Motion.** Clips hold turns relative to parents and ankle paths in units of the hip height. The animator fades
between clips, solves each leg so that the ankle lands where the clip puts it for this body, and adds breath, blinks,
darting eyes and a gaze that returns to the viewer.

##### 8.3.2 API Contracts

The page and the command line speak one language, a line per command:

| Name | Signature | Behaviour | Errors |
|---|---|---|---|
| `set` | `set <name> <number>` | Changes the recipe; numbers are brought into range | `setRejected` |
| `face` | `face <smile, browRaise, browFurrow, squint, jawOpen> <0..1>` | Changes the expression | `setRejected` |
| `loop`, `play` | `loop <clip>`, `play <clip>` | Plays over and over, or once | Unknown clips are ignored |
| `view` | `view <full, upper, face, hair, legs>` | Glides to a part of the character | Ignored |
| `orbit`, `zoom`, `pan` | `orbit <x> <y>`, `zoom <factor>`, `pan <x> <y>` | Moves the camera | `commandRejected` |
| `spin` | `spin <radians per second>` | Turntable | `commandRejected` |
| `area` | `area <left> <top> <right> <bottom>` | The part of the picture the controls leave free, as shares | `commandRejected` |
| `detail` | `detail <0..1>` | The share of strands drawn | `commandRejected` |
| `pause`, `quit` | `pause <0 or 1>`, `quit` | Holds still; ends | `commandRejected` |

Example: `set beardStyle 5` grows a full beard; `set age 12` gives an adult of 18.

The application reports `entered` once its scene is set up, `ready` with the first character, and `failed` with what is
missing.

##### 8.3.3 Data Model

`data/creator` holds `body.mdca` (rig, stencils, shape components, follicles, landmarks), `motion.mdca` (clips),
`skins/*.jpg`, `skin_surface.png`, `skin_pores.png` and, per garment, `garments/<name>.mdca` with its images. An
`.mdca` file is a header (`MDCA`, a version, the array count), a table (name, type, rows, columns, scale, offset) and
the arrays, little endian; `training/creator_export/container.py` defines it and `ArrayFile` checks it. The exporters
are its only writer.

The page keeps the recipe in `localStorage`, and hands it on when a new version of the page replaces an open one. There is
nothing to migrate: unknown names are ignored and missing ones keep their default.

##### 8.3.4 Flows

```mermaid
sequenceDiagram
    autonumber
    participant P as Page
    participant S as CreatorScene
    participant M as CharacterModel
    P->>S: "set weight 0.8"
    S->>M: missingFiles(recipe)
    opt files are missing
        S->>P: request(name)
        P-->>S: bytes
        S->>M: addFile(name, bytes)
    end
    S->>M: show(recipe)
    M->>M: body, eyes, clothes
    loop until nothing is left, once the slider rests
        S->>M: refine()
        M->>M: skin image, scalp hair, beard
    end
```

*A change of the recipe.*

1. The page sends only the last value of each setting per frame.
2. to 5. Files are fetched the first time a recipe needs them; the character shown stays until they are there.
6. and 7. The parts that follow the slider are built at once.
8. and 9. The costly ones follow one per frame after the last change.

##### 8.3.5 Integration Points

1. `examples/CMakeLists.txt` adds the application where `junk_add_application` exists, except for Android.
2. `runtime/CMakeLists.txt` adds the `Creator` module.
3. `third_party/CMakeLists.txt` adds stb_image.

##### 8.3.6 Configuration and Feature Gating

N/A — a sample application without flags. The page's quality choice is automatic, high or low (§10.3).

### 9. Failure Scenarios and Edge Cases

| Scenario | Detection | Handling / Fallback | User-visible effect | Metric |
|---|---|---|---|---|
| The browser has no WebGPU, or no adapter | The page asks for an adapter before it loads the program | Nothing is loaded | A sentence that names browsers that work | None |
| A file cannot be fetched | `FileState::MISSING` | The scene reports `failed` | A sentence that names the file and asks to reload | `creatorFailed` log |
| A file is cut short or of another version | `ArrayFile::create` | Refused with the reason | As above | `readArraysFailed` log |
| A value out of range or not finite | `setRecipeValue` | Brought into range, or refused | None | `setRejected` log |
| All ancestries at 0 | The shares' sum is 0 | Equal shares | An even mix | None |
| No top on a female build | `wornTop` | A tee is worn (FR-8) | The tee shows | None |
| Loose clothes over a wide waist | `ClothLayers::clear` | Lower layers push the upper ones out | None | None |
| Long frames | The page's frame clock | One quality level less, and back after a while | Slightly softer picture | None |
| The page is hidden | `document.hidden` | The browser stops frames; time does not jump on return | None | None |
| The camera is turned under the floor | `PortraitCamera::pitchOverFloor` | It stays just above the floor and looks up less | None | None |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

Single-threaded. A change that arrives while files are fetched replaces the one waiting; the last one wins.

#### 10.2 Availability and Resiliency

After the first character, a failure to fetch keeps the last one on screen.

#### 10.3 Performance

Measured in Chromium's WebAssembly on a 2.1 GHz server core, one core used:

| Work | Time |
|---|---|
| A step of a body slider: body, eyes, clothes | 70 to 90 ms |
| Beard | 18 ms |
| Scalp hair, when the slider rests | 110 to 180 ms |
| Skin image, when the slider rests | About 200 ms |
| A frame of animation: pose, guides, upload | 1 to 4 ms |

GPU time on phones is not yet measured (Q1). The page starts phones at a middle level and moves among five levels of
resolution (0.75 to 2 device pixels per CSS pixel) and strand share (25% to 100%) by the time frames take.

#### 10.4 Scalability

A garment or a skin adds files that are fetched only when they are worn. A new slider of the face is a set of offsets
in `face_shapes.py` and a line in `CharacterRecipe.cpp`.

#### 10.5 Resource Footprint

The program is 1.1 MB of WebAssembly. `data/creator` is 27 MB, about 20 MB as served with the arrays compressed; a
first visit fetches the body, the motion, one or two skins and three garments.

#### 10.6 Security and Privacy

No new security or privacy concerns: the page reads its own files, sends nothing, and keeps the recipe in the browser.
Array files are checked against their size before use.

### 11. Backward Compatibility and Migration

The `md` tool, `MakersDozen::Character` and `MakersDozen::Ragdoll` are unchanged. The earlier Android application
and the `creator.character.json` example it was built from are gone; a spec may still have a creator section.

### 12. Rollout and Rollback

N/A — a sample that nothing depends on. Rollback is removing `add_subdirectory(CharacterCreator)`.

### 13. Observability

#### 13.1 Metrics

N/A — a sample application without telemetry.

#### 13.2 Alarms

N/A — no service.

#### 13.3 Logging

Failures log `<operation>Failed: reason=...` under the tags `Creator` and `CharacterCreator`; the names are listed in §9.

### 14. Test Plan

`MakersDozenCreatorTest` and `CharacterCreatorTest` run with `ctest`; they read `data/creator` and need no device.

| # | Level | Priority | Scenario | Expected result | Covers |
|---|---|---|---|---|---|
| T1 | Unit | P0 | `ArrayFileTest`: garbage, a file cut in half, a wrong type, an unknown name | Refused or empty | §9 |
| T2 | Unit | P0 | `CharacterRecipeTest`: every number at both ends, out of range, not finite, an age of 5, no top | In range, refused, 18, a tee where the rule asks for one | FR-1, FR-8 |
| T3 | Unit | P0 | `BodySpaceTest`: heights from 145 to 205 cm, weight, a wider nose | The asked height within 6 mm, a deeper body, only the face moves | FR-1, FR-2 |
| T4 | Unit | P0 | `GarmentTest` on every garment, slim and heavy; `ClothLayersTest` | Finite, over the skin it hides; no layer inside another | FR-5 |
| T5 | Unit | P0 | `SkinPainterTest` | Shares sum to 1, mixes lie between their parts, marks darken only their line | FR-2 |
| T6 | Unit | P0 | `FolliclesTest`, `HairGroomTest`, `DistanceFieldTest` | Every style grows from the scalp and stays out of the skin; length, density, beard and clothing count | FR-3 |
| T7 | Unit | P0 | `HairMotionTest` | Hair hangs still, lags, catches up, keeps its length and stays out of the body | FR-4 |
| T8 | Unit | P0 | `MotionTest`, `AnimatorTest` | Loops close, clips fade without a jump, feet meet the ground, eyes blink | FR-6 |
| T9 | Unit | P0 | `CreatorCommandTest`, `PortraitCameraTest` | Lines parse or are refused; the character stays in the free part of the picture and the camera above the floor | FR-7, §9 |
| T10 | Manual | P0 | The page at phone and desktop sizes, light and dark, every tab and preset | Loads, follows every control | FR-7, FR-9 |
| T11 | Manual | P0 | A phone | Smooth, touch works | NFR-2; not yet done |

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | What we need | Required by | Status |
|---|---|---|---|
| JunkEngine e8dd240 | Material families, skinned meshes, environments, WebGPU, Emscripten applications | 3, 4 | Available |
| stb_image | Decoding JPEG and PNG | 2 | Available |
| Anny, MakeHuman, CMU motion capture, HSRD-100 | Shapes, skins and clothes, motion, pores | 1 | Exported |

#### 15.2 Implementation Plan

| # | Task | Files | Depends on |
|---|---|---|---|
| 1 | Exporters and their output | `training/creator_export`, `data/creator` | — |
| 2 | Body, clothes, skin, hair and motion without a device, with tests | `runtime/Creator` | 1 |
| 3 | Shaders, model and studio | `runtime/Creator` | 2 |
| 4 | Application and page | `examples/CharacterCreator` | 3 |

### 16. Future Work

- Saving a character as a file, and writing it as a GLB for other applications (Q2).
- Building on a worker thread, so a slider never holds up a frame.
- Loose clothes that swing.
- A ragdoll fitted to a made body.

### 17. References

- `creator-section.md`, `character-pipeline.md`, `surface.md`, `ragdoll.md`.
- `training/creator_export/README.md` and `data/creator/README.md` for the data and its sources.
- §10.3 and §10.5: measured on 2026-12-23 with the release build.
