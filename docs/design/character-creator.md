# Character Creator — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-31 | `creator-section.md`; `character-pipeline.md`; `surface.md`; `motion-matching.md` |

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
beard, body hair and clothes. The heavy work, such as subdivision weights, garment bindings, draping, follicle
placement, combing and motion retargeting, is done once, by Python exporters and by `tools/CreatorBake`, and shipped as
68 MB of arrays and images. At run time a library, `MakersDozen::Creator`, turns a recipe into meshes and textures, in
tens of milliseconds for a step of a body slider, and moves the result.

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
| glTF, GLB | The Khronos format for 3D models that game engines and web pages read, and its form as one binary file. |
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
| FR-2 | P0 | As a player, I can shape the face and choose the skin's tone, freckles, flush, wrinkles and how much sun it has seen. | User request (realism) |
| FR-3 | P0 | As a player, I can choose the hair's style, length, thickness and colour, a beard, and how much body hair grows. | User request |
| FR-4 | P0 | Hair is made of strands that shine along their length, shade one another and swing as the character moves. | User request |
| FR-5 | P0 | As a player, I can dress the character; clothes fit every body and follow every motion. | User request |
| FR-6 | P0 | The character is fully rigged, including fingers, jaw, eyes, lids and brows, and plays preset clips with smooth transitions. | User request |
| FR-7 | P0 | The creator runs as a web application on a phone and on a computer, with touch, mouse and keyboard. | User request |
| FR-8 | P0 | Characters are adults and always wear clothes. | Maintainers |
| FR-9 | P1 | The page keeps the character between visits and can undo changes. | Maintainers |
| FR-10 | P0 | Clothes hang loose, lag behind the body and flutter in the headwind of a run. | User request |
| FR-11 | P0 | Arms stay outside of the trunk and its clothes, cloth and hair outside of the body. | User request |
| FR-12 | P0 | Muscles swell, bunch up and tense as they work, stretch when they are pulled long, and shake after a footfall, as much as the character has muscle. | User request |
| FR-13 | P0 | Feet stand on the floor, whatever the body, the shoes and the clip; no foot slides or floats while it carries weight. | User request |
| FR-14 | P0 | An open mouth shows teeth, gums and a tongue, and its lips part along their whole length. | User request |
| FR-15 | P0 | The muscles of a trained, lean body show on its bare skin. | User request |
| FR-16 | P0 | No joint turns further than a person's can, down to the last joint of each finger; fingers do not pass through each other or the palm. | User request |
| FR-17 | P0 | Shoulders, elbows, hips and knees keep their shape and volume however they are bent. | User request |
| FR-18 | P0 | The character leans to neither side, and stands with its weight over its feet. | User request |
| FR-19 | P0 | As a player, I can set the body fat. Veins show on lean, muscular bodies, where people have them, and fill as the character works. | User request |
| FR-20 | P0 | As a player, I see different veins on different people: finer and better hidden on women, wide on the trained, bare on old hands, and running another way on everyone. I can set how prominent they are. | User request |
| FR-21 | P0 | As a player, I can make a garment of my own from a cut, a fit, a fabric, a pattern, colours, pictures, shapes and text, see each change at once, keep it, and dress anyone in it. It fits every body. | User request |
| FR-23 | P0 | As a player, I can take the character with its clothes, hair, rig and every motion into other programs, as a Blender file (`.blend`) or as glTF (`.glb`). It looks and moves there as it does here. | User request |
| FR-22 | P0 | As a developer, I run the application on a Raspberry Pi 5, and on better devices it looks better by itself. | User request |
| FR-24 | P0 | As a player, I can lay up to eight pictures, shapes and texts over each other on a garment, and change the colour, opacity, place, size, turn and order of each | User request |
| FR-26 | P0 | As a player, I can put up to twelve tattoos and eight scars on the character's skin, choose where, how large, how old and in which colours, and put them over each other in any order | User request |
| FR-27 | P0 | As a player, I can put up to sixteen accessories on the character, such as watches, jewellery, piercings, headwear, glasses and hair clips, and choose where each is worn, its size, and the finish and colour of its parts. They fit every body, the hair and the clothes make room for them | User request |
| FR-25 | P0 | As a player, I can wear a jacket, a coat or a vest over any top, or a man over his bare chest | User request |
| FR-28 | P0 | As a developer, I can put clothes of my own on the characters of my game, for any part of the body and in any layer, without editing this library. A command makes them from a model and says what is wrong with one it cannot use | User request |
| FR-29 | P0 | As a developer, I can give characters things to use, such as weapons, tools and crates, with motions of my own. Hands land on them and items sit on the body, whatever its size and clothes | User request |
| FR-30 | P0 | As a player, I can watch a character draw, hold, use and put away a sword and a rifle, also while it walks, lift a crate, and take a watch and a backpack off and put them on again | User request |
| FR-31 | P0 | As a player, I can take the character to a test ground, steer it over obstacles, and have it shoot, drive, sit and fall over; `motion-matching.md` has the design | User request |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Latency | A slider of the body is moved, or another character chosen | No frame longer than 0.1 s on the main thread; measured in §10.3 |
| NFR-2 | Frame time | Animation on a phone or a Raspberry Pi 5 | 60 frames a second; resolution and strand count go down until it holds. Not yet measured on either: TBD |
| NFR-3 | Network | First visit | At most 20 MB; measured in §10.5 |
| NFR-4 | Resiliency | A file or the device fails | A sentence that says so instead of an empty picture |
| NFR-5 | Security / Privacy | What the player makes | Stays in their browser |
| NFR-6 | Backward compatibility | `md build`, its creator section and the runtime libraries | Unchanged |
| NFR-8 | Memory | Every character is shown in turn | Memory of the graphics processor stops growing, and stays below 200 MB in the lowest tier; measured in §10.5 |
| NFR-7 | Licensing | Shipped code, shipped data and exported characters | Free to use, in products that are sold too. Code under MIT or as permissive; data under CC0, Apache-2.0, CC BY 4.0 or CMU's terms. Credits and licences in full in `NOTICE`, on the page and in every exported file |

#### 4.3 Out of Scope

- An Android package: the web application covers phones, and one of the two was asked for.
- Children: the model's younger shapes are not exported.
- Cloth that folds over itself: a garment swings about the shape it was draped in and does not touch itself.
- What items mean in a game: picking them up, damage, sounds, flashes and physics.
- Soft clothes that are taken off as one watches, such as a jacket that slides off the arms. Games swap them.
- Feeding a made character to `MakersDozen::Ragdoll`: the ragdoll expects a pack's components.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The browser offers WebGPU. Chrome does on Android 12 and later and on desktops, Safari from version 26.
- The page is served with files beside it; nothing else is reached but the font.

#### 5.2 Constraints

- JunkEngine changes must be generic. Five were needed: drawing a part of a mesh many times in one call, freeing the
  memory of released WebGPU objects at once, a shadow cache only where something static casts shadows, vertex inputs
  that a material declares for itself, and a function that blends eight joints from such inputs.
- Single-threaded WebAssembly: the page cannot count on the headers threads need.
- The engine's own skinned meshes have four joints per vertex. The creator's shaders blend eight.

#### 5.3 Open Questions

| # | Question | Impact on design | Owner | Status |
|---|---|---|---|---|
| Q1 | Frame time on mid-range phones and on a Raspberry Pi 5 | The levels of `QualityKeeper` | Maintainers | Open: needs a device run |
| Q2 | Should a made character be saved as a file? | FR-23 | Maintainers | Closed: as a Blender file and as glTF |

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

Clothes a player designs (FR-21):

| Criterion | A: Ready cuts bound to the body, painted on the device (Recommended) | B: Textures drawn on fixed templates, as VRoid does | C: Cages around body and garment, as Roblox's layered clothing does | D: Garments blended between source sizes, as MetaHuman does | E: Sewing patterns sewn and simulated, as GarmentCode does | F: Draping learnt by a network, such as HOOD |
|---|---|---|---|---|---|---|
| Fits every body | ✅ every vertex follows the body | ❌ made for its own body | ✅ | ✅ between its sizes | ✅ draped anew on each | ✅ |
| New shapes | A cut is a row in the exporter | A mesh each | A mesh and a cage each | A mesh per size each | ✅ any length, width, collar | A mesh each |
| Cost of a change on a phone | One pass over a texture | Files drawn elsewhere | Deforming the mesh | Blending the mesh | ❌ seconds to minutes of simulation | ❌ a network every frame |
| Cost of a frame | None | None | None | None | None once baked | ❌ highest |

**Decision:** A. It takes its fit from C, whose cage is the body's own here, and E's flat panels, so that cloth, prints
and pictures have their true size, but simulates once, ahead of time. E is also the way to more cuts later (§16): its
patterns can feed the same exporter.

How a character gets into a Blender file (FR-23):

| Criterion | A: Fill in a blank Blender file by its own description of types (Recommended) | B: A script that Blender runs | C: glTF only, imported by hand |
|---|---|---|---|
| Works in the browser, without Blender | ✅ | ❌ the player has to run it | ✅ |
| Opens with one click | ✅ | ❌ | ❌ |
| Materials, a rig sorted into collections, lamps | ✅ as in the blank file | ✅ | ❌ what glTF knows |
| Goes on working as Blender changes | Newer versions read old files | ❌ scripts break | ✅ |
| Complexity | A reader and writer of blocks | A script | None |

**Decision:** A. The blank file is made by Blender 4.2 itself, so `BlendFile` needs no table of Blender's structures.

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
6. `CharacterExport` turns what the model shows into a file, a few milliseconds in each frame (§8.3.1, Export).

#### 8.2 Components

| Component | New / Modified | Location | Responsibility |
|---|---|---|---|
| `ArrayFile` | New | `runtime/Creator` | Reads `.mdca` files and refuses broken ones |
| `CharacterRecipe` | New | `runtime/Creator` | The numbers of a character, by name and in range |
| `BodySpace`, `RefinedSurface` | New | `runtime/Creator` | The body of a recipe: cage, surface, normals, joints, eyes |
| `BroadFit` | New | `runtime/Creator` | Hangs the backs of tops and the cloth under their arms from the broad shape of the body instead of the skin right under them |
| `GarmentDesign` | New | `runtime/Creator` | How a garment is made: fabric, pattern, colours, pictures and fit, by name and in range |
| `Print` | New | `runtime/Creator` | A picture on something: its place, size, turn, colour and opacity, by name and in range |
| `FabricWeave` | New | `runtime/Creator` | How nine fabrics shine and move, and a tile of the threads of each |
| `ClothPaint` | New | `runtime/Creator` | What the shader needs to paint a design on the panels of a garment |
| `PatternFit` | New | `runtime/Creator` | Lays what is drawn on a garment out evenly on whoever wears it |
| `Garment`, `ClothLayers`, `SurfaceRings` | New | `runtime/Creator` | Clothes bound to the cage, kept clear of the skin and of what they are worn over |
| `Hems` | New | `runtime/Creator` | How far the legs of trousers hang over shoes, to hide or tuck in what is under them |
| `Soles` | New | `runtime/Creator` | The underside of each foot or shoe, which the animator sets on the floor |
| `ClothMotion` | New | `runtime/Creator` | Swings the clothes' nodes in the wind and keeps them out of the thighs |
| `SkinPaint` | New | `runtime/Creator` | The shares of the photographed skins by age, ancestry and gender, and what blood, sun and the years do to them |
| `Creases` | New | `runtime/Creator` | How wide and how deep each crease of the skin is on a character of some age |
| `SkinSheets` | New | `runtime/Creator` | The textures of a character's skin, for the body and for the head, painted by the device in their order |
| `SkinMark` | New | `runtime/Creator` | A tattoo or a scar: its print, its place on the body, its age and its shape, by name and in range |
| `SkinCharts` | New | `runtime/Creator` | The parts of the skin laid out flat, and where a mark lies there to keep its shape and size on a body |
| `MarkBrushes` | New | `runtime/Creator` | Paints the tattoos and scars of a recipe into the canvas of its skin |
| `WornAccessory` | New | `runtime/Creator` | An accessory as it is worn: what it is, its side, place and size, and the finish and colour of its parts, by name and in range; which can be worn together |
| `Accessory` | New | `runtime/Creator` | Lays a modelled accessory on a body, on the clothes or on the hair |
| `HairPress`, `HairCover`, `ScalpDistance`, `DirectionMap` | New | `runtime/Creator` | Lays hair flat under what is worn on it, tells how far it reaches for what lies on it, and how far away the scalp is |
| `PushedSleeve` | New | `runtime/Creator` | Pushes a sleeve up the forearm so that it bares what is worn on the wrist |
| `AccessoryParts` | New | `runtime/Creator` | Accessories as meshes and pictures for other programs |
| `VeinNetwork` | New | `runtime/Creator` | Which veins a person has, how wide they are and how well they hide |
| `CanvasBrush`, `Canvas` | New | `runtime/Creator` | Textures that the device paints itself, with their mip levels: the skin, the veins and the clothes |
| `Follicles`, `ShortHair` | New | `runtime/Creator` | Hair roots on a body; brows, lashes, beard and body hair grown from them |
| `Hairdo`, `StrandSheet` | New | `runtime/Creator` | A baked hairstyle trimmed, gathered and curled for a recipe, and the table the shader draws it from |
| `StrandOrder` | New | `runtime/Creator` | Which strands are drawn first, and which shares of them thin all hair evenly |
| `DistanceField`, `HeadSpace` | New | `runtime/Creator` | The baked SDF of the head and chest, bent to a body, that hair keeps out of |
| `HairShade` | New | `runtime/Creator` | How much light reaches hair and skin through the hair |
| `ShoulderMap` | New | `runtime/Creator` | How far the posed, clothed shoulders and arms reach in every direction, which hair lies on |
| `HairSmoothing` | New | `runtime/Creator` | A post-processor that smooths the hair of the picture, and nothing else |
| `HairMotion` | New | `runtime/Creator` | Swings the guides |
| `MotionLibrary`, `Animator` | New | `runtime/Creator` | Clips for any body, played by JunkEngine's `Animator`; planted feet, breath, blinks, gaze, expression |
| `CharacterKit`, `Character` | New | `runtime/Creator` | Characters for games: loads what they need, places and moves them |
| `GarmentWear`, `Outfit`, `OutfitCover`, `TuckRoom` | New | `runtime/Creator` | What a garment covers and what it lies over; the clothes a character wears in the order of their layers; which skin they hide; the room that tucked clothes get |
| `CharacterPlace`, `SharedTextures` | New | `runtime/Creator` | Where a character stands and what wind its way brings; pictures that several characters use |
| `Item`, `ItemHolds`, `HeldAccessory` | New | `runtime/Creator` | Something to hold or to wear: its mesh, its grips, how it lies where it is worn, and its named places; the same for an accessory that hands take off |
| `AttachPoints`, `HandGrasps` | New | `runtime/Creator` | The 19 places on a body and its clothes that carry items; how the fingers close around a grip |
| `Carrier` | New | `runtime/Creator` | Who holds what: moves items between the hands, the body and the world, and tells the arms where to reach |
| `CharacterItems`, `ItemModel`, `ItemShape`, `HoldGuides` | New | `runtime/Creator` | The items of a character in the scene, opened and closed, and the guides that show developers points, grips and handovers |
| `JointLimits` | New | `runtime/Creator` | How far each joint of the rig bends, twists and leans, and the way back from beyond that |
| `FleshJoints` | New | `runtime/Creator` | The joints that carry flesh around shoulders, hips, elbows and knees |
| `LimbGuard` | New | `runtime/Creator` | The way out of the trunk, the thighs and their clothes, for arms and fingers |
| `ArmYield` | New | `runtime/Creator` | How far arms and fingers give way to the body over a whole clip, without jerks |
| `MuscleMotion` | New | `runtime/Creator` | How far 36 muscles swell, bunch up and tense, from the angles of the joints they move and the effort a clip takes, and how much the body exerts itself |
| `SoftMotion` | New | `runtime/Creator` | Everything that swings and swells on a character, for the picture and for the export alike |
| `SurfaceLooks` | New | `runtime/Creator` | The numbers a recipe's skin, eyes, clothes and hair are drawn with |
| `CharacterExport` | New | `runtime/Creator` | Turns the character shown into a file, step by step |
| `MovingPart`, `HairCards` | New | `runtime/Creator` | The surfaces and the hair of a character as meshes for other programs, and where each of their points goes in a motion |
| `MotionRecorder` | New | `runtime/Creator` | Performs every clip and makes joints and curves of what it sees |
| `CharacterLevels` | New | `runtime/Creator` | The levels of detail of an exported character |
| `SurfaceUnwrap`, `SurfaceMap` | New | `runtime/Creator` | Pictures of what the shaders make of skin, eyes and cloth, and of values at the points of a surface |
| `SurfaceMaps` | New | `runtime/Creator` | The textures that an exported surface is painted with, as fine on every device |
| `GltfFile`, `BlendFile`, `ExportScene` | New | `runtime/Export` | A character as plain data, and its two file formats |
| `CurveFit`, `JointFit`, `ImageFile` | New | `runtime/Export` | Few keys for many frames, joints that follow points best, and JPEG and PNG files |
| `MeshSimplifier`, `DetailLevels` | New | `runtime/Export` | A mesh that moves with fewer triangles, and how many each mesh of a character gets |
| `MeshLayers` | New | `runtime/Export` | Which points of a mesh another one covers, and how they stay under it |
| `CharacterModel` | New | `runtime/Creator` | Puts all of these into a scene, rebuilds what a change needs and chooses the levels of detail |
| `Studio`, `StudioLight` | New | `runtime/Creator` | Lights, backdrop and the environment that skin and eyes mirror |
| Shaders | New | `runtime/Creator/shaders` | `HumanSkin` and `HumanCloth` with a lean variant of each, `HumanHair`, `HumanEye`, `CreatorStudio`, `ClothCanvas`, `SkinCanvas`, `SkinTattoo`, `SkinScar`, `VeinCanvas`, `HairSmoothing`, `HumanAccessory` with a lean variant, `CreatorItem`, `CreatorGuide`; `SkinUnwrap`, `ClothUnwrap` and `EyeUnwrap` for the export, which share `SkinSurface`, `ClothSurface` and `EyeSurface` with those that draw |
| `CreatorScene`, `PortraitCamera`, `CreatorCommand`, `CreatorPortInterface` | New | `examples/CharacterCreator/src` | The application |
| `ItemStage` | New | `examples/CharacterCreator/src` | The sets of items that are shown, the stands, and which motion belongs to which |
| `QualityKeeper` | New | `examples/CharacterCreator/src` | Finds the best level of quality that the device draws at 60 frames a second |
| `TestGround` | New | `examples/CharacterCreator/src` | A place outdoors where the character is steered and uses what it finds; see `motion-matching.md` |
| Page | New | `examples/CharacterCreator/web` | Controls, files, undo and storage; shows the licences of the program and of its characters |
| `CharacterGame` | New | `examples/CharacterGame` | A small scene with two characters who play clips and one the player steers, to copy from |
| `creator_kit.py` | New | `training/creator_export` | Turns what developers make for characters, motions, garments and items, into files for `CharacterKit`; writes the templates with the mannequin and the hands |
| Exporters | New | `training/creator_export` | The body, skins, garments, items and motions of `data/creator`; see their README |
| `creator-bake` | New | `tools/CreatorBake` | Combs the hairstyles, measures the head and draws the marks of skin into `data/creator` |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

```mermaid
classDiagram
    class CharacterExport {
        +CharacterExport(device, parts, space, library, order)
        +step() bool
        +progress() number
        +file() bytes
    }
    class MotionRecorder {
        +create(space, library, character, soft, parts) MotionRecorder
        +step() bool
        +finish() RecordedMotion
    }
    class DetailLevels {
        +DetailLevels(plans, moments, foci, coverings)
        +step() bool
        +progress() number
        +levels() List~Level~
    }
    class CharacterModel {
        +create(renderer, library, scene, body, space, quality) CharacterModel
        +missingFiles(recipe) List~string~
        +addFile(name, bytes) bool
        +show(recipe) bool
        +refine() bool
        +setDetail(detail)
        +pose(animator, seconds)
        +reducedFiles() List~string~
        +parts(files) CharacterParts
    }
    class Animator {
        +create(space, library) Animator
        +setBody(body, clothingDepth)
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
        +deliver(name, bytes)
    }
    class CreatorScene {
        +update(seconds)
    }
    class PortraitCamera {
        +transform() Transform
        +lens() Lens
    }
    class QualityKeeper {
        +choose(wish)
        +hold(level)
        +cap(highest)
        +expect(works) bool
        +advance(seconds, busy) bool
        +level() QualityLevel
    }
    CreatorScene --> CreatorPortInterface : reads files and commands
    CreatorScene --> CharacterModel : owns
    CreatorScene --> Animator : owns
    CreatorScene --> PortraitCamera : owns
    CreatorScene --> QualityKeeper : owns
    CreatorScene --> CharacterExport : owns while exporting
    CharacterExport --> CharacterModel : reads the parts of
    CharacterExport --> MotionRecorder : owns
    CharacterExport --> DetailLevels : owns
    MotionRecorder --> Animator : owns one
    CharacterModel --> BodySpace : uses
    Animator --> BodySpace : uses
```

`CreatorPortInterface` is the seam between the application and its platform: `Web/CreatorPort.cpp` talks to the page,
`Native/CreatorPort.cpp` reads files, arguments and the standard input. Everything below `CharacterModel` is plain data
in and out, and tested without a device.

**Body.** Anny blends shapes of the cage by the products of its phenotype weights. The exporter reduces the 336 adult
ones to 104 principal components; a recipe gives the components' coefficients, and the cage is their weighted sum. The
surface is the cage times its stencils, then normals from its triangles. Height is solved for, not approximated: the
two extreme heights are blended so that the sole and the crown are the asked distance apart.

Muscle, weight and body fat do not simply blend, because Anny's heavy bodies are fat ones without muscles and massive
ones with many: more of a heavy trained body makes the neck and the arms grow, never the belly. `BodySpace` reckons as
nutritionists do instead. The muscle slider stands for the lean mass by the square of the height (16.5 to 25.5 kg/m² for
men, 13.5 to 20 for women), and the body fat says how much fat comes with it. What that is more than usual is laid on as
the difference of an untrained heavy body to an average one. What the weight slider adds beyond the usual is the mass of
a trained heavy body, and what it takes away makes the frame slighter. So the heaviest body is about 47 kg/m² by the
volume of its surface, a very strong and very fat man, and no shape is stretched beyond the ones Anny was made of.

**Skin.** The colour is a mix of MakeHuman's photographed skins (18 of them, by age, ancestry and gender), mixed as
absorption so that halves of light and dark skin give a brown and not a grey. The exporter splits the photographs into
their tones, one small tile each, and the details they share, and `SkinCanvas.slang` mixes them in one pass on the
device. Stubble and a mask of the scalp are baked maps that the same pass draws in by their density, and it strews
freckles and spots by chance, so that no two people have them in the same places. The mask gives the scalp the colour of
the hair that covers it and the shade that dark hair casts on it, both fading out over the last two centimetres before
the hairline, so no bare skin shows between strands and no painted edge under them. The texture is cut along the back of
the head, the neck, the wrists and the ankles; the exporter evens out the tone on both sides of a cut, and the marks of
hair near one are drawn on both sides, so no cut shows. `HumanSkin` adds light that spreads under the surface by the
skin's curvature, light through the ears, and two layers of shine. The canvas' alpha says how much hair covers the skin,
which then shines less, so that no bare scalp gleams between short hairs. Red light uses softer normals than green and
blue, which is what keeps deep wrinkles from looking carved.

The head has textures of its own. In the texture of the body it takes a small part, but it is what is seen from close
by, so `SkinWindow.slang` cuts that part out and spreads it, most of all in the middle of the face, over a texture as
large as the body's. `SkinSheets` paints for each of the two a texture of colours and one of relief, all on the device
and only when the recipe changes:

- *Tone.* `SkinTone.slang` mixes the photographs as above. `SkinWear.slang` then does to them what blood, sun and years
  do: `skin_zones.png` and `face_zones.png` tell where blood makes skin redder, such as on the nose, the cheeks, the
  ears, the knuckles and the knees, how large its pores are, how readily it crinkles, and how much sun it sees.
- *Relief.* `SkinRelief.slang` adds up the creases, the crinkles of old skin, the lines across the lips, the folds that
  a scan of a face has (`face_finish.png`), and what is painted on, such as a scar. For the head, which moves little,
  it adds the muscles and the veins too, so drawing a head takes three textures and drawing a body five.
- *Grain.* Pores and the fine furrows between them are finer than either texture. `skin_grain.jpg` has a tile of the
  furrows, one of pores and one of crinkles, and `HumanSkin` lays them over the relief when seen from close by. The
  relief's third channel says which of them a place has, and how deep.

Painting runs on every change of a slider, so it has to be quick. All that is uneven comes from one tile of baked noise,
`skin_clouds.png`; parts of the textures that show no skin, 47% of the body's and 16% of the head's, are left out; and
the colours of a change are painted in one frame and each relief in one after it.

Up close, three more things matter on a face. The exporter rests the lower lip on the upper one (`closed_lips.py`), as
Anny's mouth is a little open. The lids have a moist edge, and lashes darken the skin they grow from. `HumanEye` has a
line of tears along the lower lid that catches the light, a pink corner towards the nose, and fine veins in the white.

**Skin over the years.** The shape of an old face and body comes from Anny, and the grey of the hair from the recipe.
What the skin itself does with age follows what physicians describe (§17):

- It gets paler, thinner and less even, and drier, so it shines less.
- Where it has seen much sun it is spotted: on the face, the backs of the hands, the forearms, the shoulders and the
  shins. The recipe's `sun` says how much that was, and tans young skin too. Small red spots come on the trunk.
- It crinkles where it gets loose, such as on the upper arms, the hands and the belly.
- Creases come, each at its own age. `creases.py` draws them along the body's landmarks: the bands of the neck and the
  corners of the eyes from about 30, the forehead and the mouth, and at last elbows, knees and the belly. Everyone has
  the folds of the fingers and of the palms. The textures `skin_lines.png` and `face_lines.png` hold the way to the
  closest crease and its number, and `Creases` tells how wide and how deep each is on this character, by age, by
  `wrinkles` and by how little fat fills the skin. The ages differ from person to person.

**Flesh.** Skin that follows its joints by painted weights caves in at a bent elbow and folds over a lifted shoulder. So
`export_flesh.py` simulates flesh: a lattice of 13.5 mm cells that keep their shape and volume fills the body, holds on
to bones, and is brought into poses all over the range of the joints. `flesh_fit.py` fits the weights of the skin to the
result, and with them 28 joints that carry only flesh, two at each elbow and knee and five at each shoulder and hip.
What such a joint does is a small polynomial in the turns of the two joints beside it. `FleshJoints` works the
polynomials out in each frame, and the vertex shaders blend up to eight joints. Clothes take their weights from the skin
under them.

**Muscles.** Anny's shapes are too coarse to show single muscles. `anatomy.py` draws them as outlines on charts of the
body, lifts the skin of an athlete inside of each, and evens it out by 6.5 mm, as skin does. What the cage can hold of
the result becomes two shapes of the body, the chest and all other muscles; what it cannot becomes the texture
`skin_muscles.png`, slopes and the light that hollows lose. `muscleDefinition` says how much of both a character shows:
more with training, less with fat, with age and on a female body, which does not get the shape of the chest at all.

The exporter also marks 36 muscles on the surface: which of them move a vertex, up to four, by what share, and how their
bulges turn its normal. A muscle looks different by two things. One is how long it is, which the joints it spans tell:
short, it bunches up towards its middle; long, it flattens. The other is how hard it works. `effort.py` works that out
for every clip ahead of time: the torque each joint needs to carry and speed up the parts of the body beyond it, over
the most that a strong person manages. `MuscleMotion` turns both into a swelling, a shift along the muscle and a
tension, scaled by the muscle slider, and adds a damped spring of 6.5 Hz that a footfall sets off. Two texels per muscle
are all that changes from frame to frame; `HumanSkin` moves the vertices, and deepens the relief of a tense muscle.

**Body fat and veins.** The body fat is a percentage. Until it is set, it is the usual one for the weight, the muscle,
the age and the sex: about 17% for an average man of 30 and 10 points more for a woman. More or less than that makes the
body fuller or slimmer, and it decides how much of the muscles and veins shows.

`veins.py` draws the veins that anatomy names, such as the cephalic and basilic veins of the arm, those on the back of
the hand and the great saphenous vein of the leg. It draws them on the surface of the body itself, across the cuts of
its texture. Each wanders as a vein does, more where it is fine, gets wider as others join it, and is joined by side
branches at a slant that follows the blood towards the heart. Veins that end near one another are joined, so that they
make a net and no loose strokes. It draws all of them twice, with other bends and branches, in the textures
`skin_veins_0.png` and `skin_veins_1.png`, which hold the way to the closest vein and its number. `veins.mdca` lists by
number where each vein is, how wide it usually is and how well it hides.

`VeinNetwork` makes one person's veins of these. The number `veinPattern` stands for the person: it picks one of the two
drawings for every arm, leg and side, and makes each vein a little wider or finer and easier or harder to see than the
books have it. In the crook of the arm, the veins cross like the letter N, fork like an M or run side by side. Studies
agree that the first is the most common, the second more common among men and the third among women, so the shares
differ by sex. Then the body counts:

| | Width | Hidden |
|---|---|---|
| Woman | 24% finer | Better everywhere, most of all on the thighs and upper arms, least on the feet |
| Trained | Up to 41% wider than untrained | Less on the arms, the chest and the thighs |
| Old | 18% wider | Less on the hands, the forearms, the calves and the feet, where skin gets thin and loses the fat under it; on old hands they show whatever the body fat |
| `veinProminence` | 28% either way | Less or more everywhere |

The device paints the outcome into one texture when any of this changes, as it does the skin: `VeinCanvas` looks up the
numbers in both drawings. So a frame costs the same as with one drawing that everybody shares. The texture holds the
slopes of a raised vein with soft shoulders, how strongly it colours the skin, and how full it has to be to show. All
of these blend evenly from texel to texel and where two veins meet, which the way to a vein does not. A vein colours
the skin more widely than it raises it, and takes more of the red light than of the blue, which is what makes veins
look blue under fair skin (§17); dark skin shows them mostly by their relief.

A vein shows when it is filled further than it hides. Five things fill it, or uncover it, all over the body:

- A thin layer of fat, before anything else. Above about 25% on a man, no vein shows.
- Large muscles, which need more blood and push the veins up against the skin.
- Sex: women carry more fat, and the same share of it hides a little more.
- Age, because old skin is thin.
- Work and height: veins fill over some seconds of a run or a series of punches and take longer to empty, and an arm
  that hangs below the heart fills while a lifted one drains.

**Tattoos and scars.** A mark is a `SkinMark`: a `Print` with a place on the body, one of 22, and an age. Both kinds are
drawn into the canvas of the skin, once, when the recipe changes. So they cost nothing in a frame, whatever their
number, move with the skin, and are in exported files, whose pictures are made of the same canvas.

`skin_charts.py` lays the skin out flat ahead of time, one chart for the face, the neck, the chest and the back, and one
for each arm, hand, leg and foot, in metres. A chart begins as the wall of a cylinder and is made as rigid as it can be
on an adult in the middle between man and woman. Limbs go round their chart more than once, so nothing ends behind them.
`SkinCharts` measures how a body stretches the chart where a mark lies, and undoes it, so that a circle stays a circle
of its size on a slim, a heavy and a muscular person. `charts.mdca` is fetched with the first mark somebody wears.

`SkinTattoo.slang` lets the skin through its ink as skin does that lies over it: ink takes light away, so blue is hardly
seen on dark skin and white is only a little lighter than the skin. With age, ink spreads by up to 2 mm and fades.
`SkinScar.slang` draws eight kinds: a cut, a stitched wound, a tear, a raised scar, claw marks, a burn, a puncture and
pock marks. Each is drawn from a number, so that no two are alike. A fresh one is red with sore skin around it, an old
one pale and hardly raised. Its relief is drawn as light and shade, so that it shows in the lowest quality as well.

**Accessories.** There are 56, in nine groups: glasses, headwear, earrings, piercings, neck, rings, wrists, hair and
bags. Scripts model them (`accessory_*.py`) on an average adult, out of tubes, lathed and swept outlines and domes over
the measured skull, with a coarser level for small pictures. One takes 2 to 361 KB, compressed, and is fetched when it
is first worn.

- *Fit.* The vertices of an accessory hang on pivots: one for a stiff piece such as a ring or the front of glasses, many
  along a chain or a brim. A pivot follows groups of points on the skin, such as the bridge of the nose and both ears.
  On another body `Accessory` finds the turn, the place and, unless it is jewellery, the size that takes each group from
  where it was, and blends those of the pivot's groups. What lies on the body is then set at its height over the
  topmost of skin and clothes there, and hair clips over the hair. What goes around the head is stiff: its pivots are
  moved away from the middle of the head and evened with their neighbours, so a brim or a frame keeps its shape on
  every skull. In motion a pivot goes with up to four joints.
- *Hair.* `HairPress` lays hair flat under what goes around the head, and under hair clips. It is made from the surface
  of the accessory as it is worn: in every direction from the middle of the head, hair may reach as far as that surface.
  Points of a strand that reach further are moved in, then those whose line between them does, and what comes too close
  to the skin is lifted again. The distance to the skull is stored coarsely, 1 mm or more off at some hairlines;
  `ScalpDistance` takes that off in every direction with the skin of the body itself. Points that are held stay where
  they are in the wind. This takes up to about 0.15 s for the longest styles, as a step of its own while the character
  is refined, and nothing in a frame.
- *Sleeves.* What goes around a wrist lies on the skin. `PushedSleeve` ends a long sleeve above it and gathers what it
  takes away there; people push sleeves up to show a watch, and a watch over a sleeve looks wrong.
- *Looks.* Every accessory has up to three parts that the player chooses a finish and a colour for: polished or brushed
  metal, gloss, matt, leather, knit, weave, rubber, wood, gems, pearl or glass. `HumanAccessory` draws them from a
  number, without pictures; metal mirrors the studio, and glass is drawn last, over what is behind it, its far side
  before its near one.
- *Bags.* A backpack lies on all clothes, jackets too, and its straps on the shoulders. Its pivots say how firm they
  are: the bag moves as a whole, the straps follow the body and go over into the bag at both ends without a kink.
- *Taking off.* Watches and the backpack also say where hands hold them, how they lie on a stand or a forearm, and what
  they look like open. `Character::unfasten` turns one into an item in the shape in which it was laid on this body, and
  draws it in place of the accessory; `fasten` undoes that. A strap goes over from its fitted shape to the one it has on
  a table as it leaves the body.
- *Order.* `wornTogether` keeps two things from the same place: of two hats or two rings on a finger the last one
  counts, and hair clips come off under a hat.

**Mouth.** The exporter splits the lips where the edges of the mesh part them and not at a height, and lets the jaw take
the lower one with it, less and less towards the corners. The jaw moves nothing above the upper lip. Closed lips keep
the light from the teeth, so none gleam at the corners of the mouth. The teeth and gums are modelled in `teeth.py` and
worn like a garment that every character has on: the upper row follows the head, the lower one the jaw.

**Hair.** `creator-bake` grows every strand from its follicle in steps along a direction field that the style's comb,
its weight, the skull and the face shape; the SDF keeps it off the skin and clothes. Along a parting, roots a few
millimetres to either side choose their side at random, so strands cross it and no straight line stays bare. A style is
stored combed, at its longest. On the device, `Hairdo` trims the strands, gathers them into locks, waves or curls them
and bends them to the head. The result is a table with a run of texels per strand; one short mesh of 16 ribbons is drawn
as often as there are strands, and each ribbon looks its points up. Its points are stored relative to the middle of the
head, so that the hair goes along with a new body until it is combed for it. `HumanHair` shades a strand with three
lobes: a white shine at the surface, a coloured one from light that crossed the hair, and light passed through it, each
dimmed by `HairShade`. This light is worked out at the points of a strand and blended between them, once for the hairs
that lean to its left and once for those that lean to its right, because many strands cover each pixel and working it
out for all of them would cost most of the time of a close-up. Strands whose points see less than 22% of their
surroundings are replaced by half as many of twice the width, and between one share of `StrandOrder` and the next the
outermost strands are drawn first, so that they hide the others before these are shaded.

A few hundred guides swing with position-based dynamics; each strand follows its two nearest guides. The air drags hair
by the square of its speed: the headwind of a walk bends hanging hair by about a centimetre in 25, that of a run by
six, and only a strong wind makes it stream. Near the head, hair keeps the way it is combed; the further it hangs, the
limper it gets, so that long hair drapes over the shoulders and the chest of whoever wears it instead of standing where
it was combed. Between the nodes, the swing is a smooth curve, and locks of long hair end unevenly. Hair rubs against
hair, so it calms down within a second. Pulling a node back to its distance from the one before takes speed from that
one; without it, hair would gain energy from keeping its length and never hang still.

Up close a few thousand ribbons would look like wires, and the hundred thousand hairs of a head cost too much on a
phone. Four things make up for the missing ones:

- A ribbon of the scalp shows five hairs, which `HumanHair` draws within it: each has its own colour and shine, wanders
  across the ribbon and ends at its own length. Where they are thinner than a pixel, only their average is left. Strands
  are thinner at the hairline and where few others run beside them.
- Along the hairline, `Hairdo` grows short fine hairs, up to two from every follicle in the last 12 mm. `creator-bake`
  finds which way they lie from the strands around them. They start up to 4.5 mm ahead of the edge.
- Sparse hair, which is the hairline's, brows, lashes, beards and body hair, is blended over what lies behind it, with
  soft edges. The hair of the scalp covers a share of a pixel's samples instead (alpha to coverage), because it must
  hide what is behind it without being sorted.
- `HairSmoothing` runs over the finished picture. Hair writes how much of a pixel it covers into the picture's alpha,
  and everything else writes 0. Where there is hair, the pass reads the direction of the strands from the picture and
  blends each pixel with six neighbours along it, and softens the edge between hair and skin. Pixels without hair cost
  five texture reads.

**Clothes.** The exporter widens a garment, lets it fall onto the body with its buttons closed, and binds the result to
the cage. The cloth of a top resists folding and is evened out over 45 mm where it moved, so its spare width does not
gather in pleats. Then its back is made to span the hollow along the spine: below the shoulder blades it dips by less
than 1 cm. A waistband lies on the skin. Forearms keep the cut of the outfit, where cuffs and sleeves overlap. The
exporter also reduces the garment to a net of nodes, and gives every node the distance it can swing: none where the
cloth is held up, such as at the shoulders, the armpits and the waistband, and the most at the hem. `ClothMotion` moves
the nodes with position-based dynamics under inertia, the wind and its gusts, and keeps them out of the thighs; the
vertices between the nodes follow in the vertex shader. What lies under cloth is drawn further from the camera, in depth
only, so that it cannot show through: skin under a garment by 9 mm, trousers under a top by more with every edge inwards
from its hem, up to 26 mm, and the skin under those by 9 mm more than they are, so that the order of the layers holds
everywhere. `Hems` measures the legs of trousers around the ankles: what of a shoe or a sock is well inside of them is
hidden, and what is near their edge is pushed back in depth.

People dress from the inside out. Every garment says how it is worn (`GarmentWear`): the parts of the body it covers
and the number of its layer, from the skin over shoes, bottom, top and outerwear to what goes over all of them.
`outfitOf` puts the built-in garments of a recipe and up to eight of the game's own in that order. One of the game's
takes the place of a built-in one that is for the same part in the same layer. `ClothLayers` keeps each garment clear of
the ones below it, and tells what each of its points lies on, down to the skin. The inside of a hem counts as the cloth
over it. So a point of a shirt knows whether outerwear lies over the skin under it: near the edge of a jacket the shirt is drawn up to 14 mm further back, and nine edges
inwards it is left out. Points that hang free go with the cloth next to them. A top under outerwear hangs close, as if
the jacket held it together. It sways along the body with that and is never carried further outwards than it lies, so
neither the wind nor the thighs push it through the jacket. An open jacket would leave a woman's chest bare, so
`wornTop` puts a tee under it.

Cloth that was hung with the arms down lies crushed under them, and would come apart once an arm is lifted.
`smooth_underarms` makes it anew as one smooth piece from the sleeve to the side. `even_hems` keeps the hem of a short
sleeve in one line around the arm, and `one_hem` lets the lower hem of a top follow hips and thighs evenly instead of
rising in steps with each.

**Designed clothes.** A garment is a cut and a design. The 23 cuts are baked: nine tops, five kinds of outerwear and
nine bottoms. A design is `GarmentDesign`, and changing one changes a texture, or the fit, and nothing else.

- *Panels.* `panels.py` takes a garment apart into the pieces it would be sewn from, turns each so that its threads run
  down the body, and packs them into one texture, in metres. So a check has one size on every garment, and a picture's
  place is a distance from the middle of the chest, the back, a sleeve or a leg. The pieces of draped tops are laid out
  anew by an as-rigid-as-possible unfolding, in which threads across the trunk run level.
- *Cuts.* The skirts are cut from scratch (`skirts.py`): around the hips as a tape would lie, then down with a flare and
  folds. `tailor.py` makes cuts out of other ones, a top without sleeves out of a tee, a dress and a coat out of a top
  and a jacket, a gilet and a waistcoat out of jackets. The outfits' jackets have a shirt sewn in, which
  `without_shirt` takes out by its colour in their pictures.
- *Paint.* `ClothCanvas.slang` paints the cloth of a garment when its design changes: the pattern in cloth metres, the
  sleeves, the trims, the wear, and the shade the exporter baked. Then `ClothPrint.slang` lays the pictures over it one
  by one, each as a `Print` with its colour, opacity, place, size and turn, so their number costs nothing once painted
  and each needs one picture bound at a time. The alpha of the canvas tells how much of the cloth shows between the
  prints, for ink covers the threads. The exporter also bakes what no design changes: slopes of folds, seams and
  stitches, and a map of zones that says what is trim or button. `HumanCloth` lays a tile of the fabric's threads over
  it, whose contrast fades before it is finer than a pixel, and widens the shine where normals change within a pixel, so
  that neither sparkles.
- *Fit.* How far the widest cut moves every vertex is baked too, and a fit takes a share of it.
- *Every body.* Cloth is bound to the skin beneath it, and from one body to the next skin slides along itself, most of
  all on the chest, where a picture would be torn. Moving the cloth back would undo that each vertex knows the skin
  under it, so `PatternFit` moves the drawing instead: it solves for where the points of the pattern lie evenly, by
  their mean value coordinates on the new body, while the rims of the panels only slide along themselves. Without it, a
  level line across the chest is out by up to 21 mm on four test bodies, with it by up to 13 mm on the blouse and by
  less than 10 mm on all other tops. That takes 0.4 of the 1.0 ms it takes to fit a tee, once per change of the body.
- *Hollows.* A tee spans the hollow of a chest instead of following it: `Garment` irons the cloth there, outwards from
  the trunk, 16 times over.

**Skin under clothes.** Skin is hidden where no view shows it. The exporter looks out from every point of the skin, also
through the openings of the garment, so a garment knows two things: what it hides from every side (`covers`), and what
it only lies over (`liesOver`), which can be seen up a sleeve. The latter is tucked in by up to 6 mm, more with every
edge inwards, so that no step shows at a hem. Hidden skin is left out only from some edges inwards from the hem of the
garment that hides it, nine under a top and three under others, because a hem lifts in a run.

**Cloth on moving skin.** Cloth and the skin under it are carried by different joints, and drift through each other as
the body bends. So each vertex of a garment also knows the joints that carry the skin under it and the direction away
from that skin. The vertex shader works out where both sets of joints take the vertex, and moves the cloth back out
along that direction where it is closer to the skin than its fit allows. Both sets come from the exporter: cloth over a
shoulder follows more joints than the shader blends, and leaving out the weakest would let neighbours that lose
different ones part. `posing.py` therefore finds the joints and weights that keep a vertex closest to where all of its
joints take it over 30 moments of the clips. What the engine has no vertex input for, such as the skin's joints, a
cloth's nodes and the muscle of a piece of skin, are custom inputs of the shaders `HumanCloth`, `HumanSkin` and
`HumanEye`.

This holds cloth off the skin at every vertex, not between them, and off the skin only: cloth may still touch other
cloth, which layers and the shift in depth cover.

Under a top the chest settles into an even curve, as cloth and underwear hold it: `settling.py` lays a thin plate
through the cage around each side of it, and `BodySpace` applies the shares that gives.

A garment keeps its distance to the skin under it, except for the back of a top. Cloth falls straight from the shoulder
blades to the seat, whatever the small of the back is like, so bound to the skin it would stand out from every back that
is less hollow than the one it was draped on. `broad_fit.py` therefore binds it to spots, each the mean of the back for
about 11 cm around, and `BroadFit` moves them with the body, and the cloth under the arms in the same way with spots of
its own. That takes 32 µs, once per change of the body. The back of a top stands out
by less than 1 cm from the straight line between the shoulder blades and the seat.

In a deep crouch the thighs come up through whatever hangs in front of them. A thigh that is raised high therefore takes
the lower end of a top on its side along: `SoftMotion` says how much of the way, and `HumanCloth` lets the cloth move
with the skin under it by that share instead of hanging. A skirt or a dress spans both thighs and goes along only with
both.

**Shoes.** `shoes.py` models a pair around the exported foot: sole, welt, upper, tongue, laces with a bow, and a sock,
with seams, stitches and leather or canvas painted by where a texel is on the shoe. A shoe does not stretch with the
skin: each vertex has a hold (`Garment`), and stiff parts move with the foot as a whole, so soles stay flat and even on
every body. The bow swings a little.

**Self-collision.** A few cheap rules cover what is seen, instead of one general solver:

- `LimbGuard` measures once per body how far the trunk and the thighs, with the clothes on them, reach from their axes,
  and how thick the ends of the fingers are. A forearm may press loose clothes in; a hand may not.
- `ArmYield` works out how far the arms give way over a whole clip, the first time it is played on a body: at up to 64
  moments, the fingers turn at their knuckles, by at most 22 degrees and the thumb by 30, then the shoulder turns by
  what is left. Six times in turn, the arms are pushed out and their paths smoothed over the moments around. So an arm
  starts to move aside before it would touch the body and comes back slowly, and a frame only looks its turn up. Pushing
  the arms out in each frame by itself made them jump whenever another part became the deepest one.
- `ClothMotion` keeps cloth outside of the thighs.
- `HairMotion` keeps the guides outside of the head, the shoulders and the arms.
- `ShoulderMap` keeps every single strand outside of the shoulders and arms. Each frame it measures how far up to 3,000
  places on them and their clothes are from the middle of the chest, in 48 by 28 directions, and `HumanHair` moves a
  point that is closer than that out to it, with one texture read. An arm that reaches out through long hair does not
  carry it along: hair is moved by at most 8 cm. Where a guide lies on the body, the strands around it are pressed down
  to it as well: `HairMotion` says how high the hair may stand at each node, and the texture with the swing carries it
  along. Hair that hangs stays with the trunk when the head turns, so it twists at the neck and goes on to lie flat.

**Levels of detail.** Everything has one or more coarser versions, chosen by how many pixels a metre of the character
covers. The body and the clothes fall back from the surface to the cage it was subdivided from, and strands thinner than
a pixel are thinned out while those that stay are widened to cover as much. Strands are drawn wider at a low level of
quality too, with more hairs side by side in each, so that hair looks as full at every level. Which strands stay must
not depend on where they lie, or whole parts of a style would go: `StrandOrder` knows a few shares, at most half as much
again from one to the next, within which every part of the head keeps its strands, and only such a share is drawn.
`StrandSheet` measures how far a strand
bends away from the straight pieces of each of five levels, and the coarsest level that stays within three pixels is
drawn: straight hair needs few pieces even up close, coils need many. Skin, clothes and hair cast their shadows with
their coarsest levels, which are drawn into the shadow map only. The studio casts none and is drawn last, where the
character has left it to be seen. Instancing is used within a character, for its strands.

At a low resolution many triangles are smaller than a pixel. Skin, cloth and accessories take what the light depends on
from where the triangle covers the pixel (`centroid`), because the middle of the pixel can lie far outside of a sliver.

**Quality.** The tier says what a device gets for good, and the level how much of it is drawn at the moment.

- *Tier.* JunkEngine's table knows devices by their graphics processor. The Raspberry Pi 5, software renderers and
  devices with less than 3 GB of memory are of the lowest tier, recent phones and computers with enough memory of the
  highest, and the rest in between. `modelQuality` turns the tier into what the character may take:

  | | Low | Medium | High |
  |---|---|---|---|
  | Pixels drawn at most | 1280 by 720 | 1920 by 1080 | 2560 by 1440 |
  | Shaders of skin and cloth | Lean | Full | Full |
  | Strands of hair at most | 50% | 100% | 100% |
  | Colours of the skin, on the body and on the head, and the pictures they are made from | 1024 | 2048 | 2048 |
  | Relief of the skin on the body | 1024 | 1024 | 2048 |
  | Relief of the skin on the head | 1024 | 2048 | 2048 |
  | Designed clothes | 1024 | 1024 | 2048 |
  | Pictures of the clothes | 512 | 1024 | 1024 |
  | Garments kept loaded | Those worn | 9 | 16 |
  | Anisotropic filtering | 4 | 8 | 16 |

  Lean shaders take the shadow from eight places in place of sixteen, scatter all colours of the light alike, and leave
  out the second highlight of the skin. They are compiled from the same sources with `CREATOR_LEAN`.
- *Level.* `QualityKeeper` moves among six levels, from 34% of the tier's width and height with 25% of its strands up
  to all of both, to hold 60 frames a second. `CharacterModel::work` estimates how much each level would have to draw
  from where the camera is and where it glides to. The keeper remembers the most work that came in time and the least
  that did not, so a close-up that is known to be too much is drawn at a lower level from its first frame on, rather
  than after some slow ones. Frames above 18.5 ms on average take it straight down to a level that is little enough
  work; from there it goes up a level at a time. Work that was too much is tried again after 40 s, then after two
  minutes, and so on. The lowest two levels are so coarse that 30 frames a second are better there than going down.
  Where drawing far less makes frames no quicker, as on a phone that saves power by showing 30 a second, it goes back up
  and keeps to that pace. "High" uses the highest two levels, however slow they are, and "Low" the lowest two. Heat and
  a low battery, where the system reports them, limit the resolution further.
- *After a stop.* When the browser had to stop the page, it draws less for some days: at the tier below, or in the
  lowest a level less, but never below the third level. It says so next to the choice of quality. Two minutes of steady
  drawing hold the next visit back a tier less, and "High" ends it at once: `CreatorScene` then makes the studio and the
  character anew for the device's own tier.
- *Upscaling.* The picture is drawn at the level's size and scaled to the screen's own by the engine's `Upscale` module,
  which sharpens it except in the lowest tier.

**Eyes.** Each eye is a sphere with a cornea. `HumanEye` refracts the view into the iris behind the cornea, darkens
the white under the lid, and mirrors the studio. The tears along the lower lid lean its surface upwards, so that they
catch the light as a thin bright line.

**Motion.** Clips hold turns relative to parents and ankle paths in units of the hip height. `MotionLibrary` makes clips
of JunkEngine's animation module of them, for a rig with a few nodes more than the body has joints: for the ankles, the
palms, how far each arm yields, the effort of the muscles and how far a hand may touch the body. JunkEngine's `Animator`
plays them, so that layers over a part of the body, speeds, fades and timed events work as in the rest of the engine;
`Animator::player` hands it out. The creator's animator then fits the pose it samples to the body: it
solves each leg so that the ankle lands where the clip puts it for this body, and adds breath, blinks, darting
eyes and a gaze that returns to the viewer. A clip says how high the lowest place of each sole is over the floor.
`Soles` finds the places on the underside of this body's feet or shoes, and the animator puts the ankle where the lowest
of them, as the foot and the toes are turned, comes out at that height; the hips go down when a leg is too short to
reach. The exporter finds when a captured foot stands, holds it still and flat, or on its toes, for as long, and keeps
it clear of the floor in between. Standing, walking, running, jumping, punching and kicking are recordings of people
from the CMU library, with the head's rest set upright and the shoulders lowered by 15 degrees, because the rig rests
with them raised; waving, clapping and nodding are authored as poses over the recorded stand, as the library has none
that suit. The recordings hold a slight lean and turn of whoever was recorded; the exporter measures each over whole
cycles and takes it out. The gestures are balanced: the hips move until the centre of mass is just ahead of the ankles,
as in someone who stands at ease.

**Clothes of a game.** `creator_kit.py garment` makes a garment file from a model that stands around the mannequin of
`template/mannequin.blend`. The library loads it as `clothes/<name>.mdca`, and it is dressed, simulated, lit and
exported as the built-in ones are. What people chose by hand for those, the command works out:

- *Fit.* Each point is bound to the triangle of the body under it. On open cloth that hangs off the body the binding
  widens with the distance. Loose tops hang from the broad shape of the back, skirts from both legs. Stiff parts are
  bound to one place, soles to the floor and three places of the foot.
- *Joints.* Cloth takes the joints of the skin under it, evened out the further it hangs off. The mannequin spreads its
  fingers, so that nothing on one finger takes the joints of another.
- *Cover.* Rays from the skin find the cloth over it. Skin seen from outside through a wide opening stays. Cloth on a
  forearm covers no trunk, however the arm hangs.
- *Layer and swing.* Both follow from the parts it covers and from how far it stands off; options overrule them.
- *Pictures.* The materials are laid beside each other in one set of colours, normals and finish. Background between
  the pieces of a UV map is filled with what is next to it, so that it does not show along seams from afar.

The simpler version for the distance is made of the same points with fewer triangles. A file that is missing or damaged
is reported and, in the creator, taken off. `test_own_garment.py` holds the command to models with every mistake it
names. The leather gloves of the creator are made this way (`examples/gloves.py`).

**Characters in a game.** `CharacterKit` loads what all characters share, the body, the motions and the shaders, and
makes any number of characters from recipes. Pictures that look the same on all of them are loaded once
(`SharedTextures`). A `Character` stands where the game puts it (`CharacterPlace`). Its simulations of cloth and hair
run around the character and take the way it has come since the last frame as wind and as a change of direction, so that
a skirt swings out in a turn; a clip that walks on the spot brings its own wind. `examples/CharacterGame` is a small
scene with two characters who play clips and one the player steers.

Games bring their own motions with `creator_kit.py motion`, which turns the animations of a glTF file into a motion
file. Any program will do that can animate an exported character. Turns are taken relative to how the file's bones lie
at rest, because Blender turns them along their limbs. The command measures the soles, the effort and the speed as the
exporter does, holds the joints to their limits and says which one went beyond them. An animation's custom properties
say whether it loops and what happens when. The events `free` and `guard` say when a hand may touch the body, which it
is kept out of otherwise.

**Items.** An item is a stiff mesh with places on it that have names. `creator_kit.py item` reads them from empties in
the model: a grip per hand with one of seven ways to hold it, how it lies at each place it is worn at, and marks that a
game asks for, such as a muzzle. `holds.mdca` has the other half: 19 attachment points, each shared among three corners
of the skin so that it moves out with the body and the clothes there, and the fingers of the seven grasps.

- *Who holds it.* `Carrier` knows where each item is: at a point, in a hand, between both hands, or in the world. When
  that changes, the item glides from where it is to where it belongs within a quarter of a second, or as long as it is
  told. The events of a motion say when: `reach`, `take`, `put`, `release`, `open` and `close`.
- *Reaching.* A motion is made for one body. `Carrier` gives `Animator` the place where the palm has to be, on this item
  and this body, and how much of the way it is there; the arm is solved for it, with the elbow swivelled as in the
  motion. What a hand cannot reach otherwise, the hips lean towards. Fingers close from the open to the closed grasp
  until they touch the item, whose shape around each palm the command has measured.
- *Going over.* An item on its way from a hand to another one or to the body is between two places, and both go on
  moving with what they belong to. So neither the item nor the hands jump when the motion turns the body meanwhile.
- *Room.* What hangs on the hip or the back is added to what `LimbGuard` keeps arms out of. An item in the hand keeps
  out of the body too: `Carrier` asks `Animator::wayOut` for the way out of the deepest of its places, 3 cm apart, and
  item and hands follow it within 0.15 seconds. An elbow swivels about the line from the shoulder to the hand until the
  arm clears the body. While `free` holds, an item may touch the body.
- *Moves.* The recordings at hand have nobody with such items, so `moves.py` poses them by
  hand: paths of the palms, of the chest and of the gaze, between keys, with an arm solved for each frame. Of all
  swivels of an elbow it takes the row that bends the joints least, stays in their range and leaves the arm outside of
  the posed skin, which `clearance.py` measures; a move is slowed down where a hand would be faster than people are.
  `part` says which part of the body a clip moves, so that a sword is drawn at a run: `Character::playOver` plays a clip
  over the one of the legs.
- *Shown.* `ItemStage` has the sets of the application: sword with scabbard, rifle, pistol with holster, crate, and the stands on which a
  watch and a backpack are laid. The items are modelled in code by `examples/items.py`, without any maker's marks.

**Joint limits.** `limits.py` gives every joint the range that is measured on people, from the table the ragdolls and
the motion tools use too (`data/motion/joint_ranges.json`), in three parts: how far it bends, twists and leans to a
side. Elbows, knees and the outer finger joints are hinges with little else than a bend; fingers spread at the knuckles
only, and the two outer joints of a finger bend together. The exporter holds every moment of every clip to the limits.
On the device clips are blended, the gaze turns the head, legs reach for the floor and arms yield to the body, so
`JointLimits` holds the finished pose once more, and `Animator` bends knees and elbows only about their hinges. The
library has no fingers, so `grasp.py` solves for the poses of a hand within the limits: fingers are capsules as thick as
they are, which may press into one another by 2 mm. A fist has the fingers side by side in the palm and the thumb across
the outside.

**Export.** Other programs move a mesh by joints and nothing else, and know neither the creator's shaders nor its
hair. So `CharacterExport` works out what the shaders do and writes that down:

- *Looks.* The device draws each surface flat, laid out as in its texture, with the functions the picture is drawn with,
  and the result is read back: colours, slopes, and how rough a place is and how much of its surroundings it sees. The
  relief of muscles, veins, wrinkles, weave and folds is in those pictures, so no other program needs to know of them.
  They are as fine on every device: `SkinMaps` and `ClothMaps` paint skin and clothes once more at 2048 pixels a side,
  one surface at a time, and each is freed before the next.
- *Hair.* `HairCards` makes locks of the strands: one strand here and there, evenly over the scalp, stands for those
  around it, is as much wider, and bends wherever the strand strays by more than 1.2 mm. They take up to 80,000
  triangles. Brows, lashes, beard and body hair become thin ribbons one by one. The highest level of a Blender file has
  strands instead, 24,000 on the head, which Blender draws as hair. Its hair lets light through where the creator's
  does not, so the material of the template darkens and deepens the colour to come out alike.
- *Swinging and swelling.* `MovingPart` does for a point of the skin, of cloth or of hair what the vertex shaders do for
  it. `MotionRecorder` performs all clips at 30 frames a second with an `Animator` and a `SoftMotion` of its own. Each
  muscle, and up to 24 patches of each garment and of the hair, gets a joint, which in every frame is laid as close to
  its points as it can be. Then every point gets the joints that together come closest to where it was at 36 moments of
  the clips: up to eight, or up to four, which is all that glTF asks of a program.
- *Levels of detail.* `characterLevels` plans up to four levels of the finished character, all on one rig with the same
  clips, and `DetailLevels` makes them. It shares the triangles out among the meshes by the error each has left, and
  `MeshSimplifier` collapses edges with meshoptimizer, which weighs normals, places in the pictures and how a point
  moves in the clips along with the shape. The face, and the eyes and the mouth within it, count for larger than they
  are, since that is where people look. Then `JointFit` hands what the dropped points did to those that are left; where
  a point follows more joints than it may, the one that matters least for where it goes is dropped. Lower levels have
  fewer and wider locks, and the lowest two are without body hair and without the joints of muscles, the lowest also
  without those of clothes and hair:

  | Level | Triangles, about | Head hair, up to | Largest picture |
  |---|---|---|---|
  | Highest | as they are, up to 250,000 | 80,000 | 2048 |
  | High | 80,000 | 26,000 | 2048 |
  | Medium | 25,000 | 7,500 | 1024 |
  | Low | 8,000 | 2,200 | 512 |

  They are made on export and not ahead of time, because they fit the body, the clothes and the motions of one
  character.
- *Levels in a file.* `GltfFile` links levels with the extension `MSFT_lod`, with the share of the screen each is meant
  for; a program that does not know it shows the node that holds the links, which is the highest level. `BlendFile` puts
  each level into a collection and shows the first. Meshes are named `_LOD0` to `_LOD3` when a file has several levels,
  and all of them share one set of pictures.
- *Order.* On the screen what is worn outside hides what is under it, because that is drawn a little further back. A
  file has no such trick, so `layInOrder` moves the cloth itself, at rest and in motion: the outer layer is pushed out
  by up to 12 mm to stay 9 mm outside of the one below, and where that is not enough, the one below is held back. Large
  triangles cut through each other more easily. So the simpler levels leave out the skin that clothes cover, and
  `MeshLayers` pulls the lower of two layers in wherever it would show, at rest and at the 36 moments, but no further
  than the surfaces may have strayed.
- *Accessories.* `AccessoryParts` makes a mesh of each, with its glass apart. Their finishes and colours are cells of
  one small picture that all of them share.
- *Clips.* `CurveFit` keeps the keys a cubic needs to stay within 0.6 mm and 0.0014 radians of the recording. A loop is
  played until everything swings steadily, and its end is faded into its start.

The rig has 145 joints of its own: 117 bones, down to the last joint of each finger, and 28 that carry flesh. With
muscles, clothes and hair it has at most 253; joints that no point of a file hangs on are left out. In Blender, only
bones are shown; the others are in collections that are hidden. Eyes turn, and the jaw opens. The clips keep the
expression the character has when it is exported. Walking and running stay in place; glTF tells their speed. Skin and
cloth that others hide, such as the waist of a skirt under a top, are not in the file, so its clothes cannot be taken
off. The file names who made what it is made of and carries the licences in full (`export/licences.txt`): glTF in
`asset.copyright` and `asset.extras.licences`, Blender in the text `Credits`.

##### 8.3.2 API Contracts

The page and the command line speak one language, a line per command:

| Name | Signature | Behaviour | Errors |
|---|---|---|---|
| `set` | `set <name> <number>` | Changes the recipe; numbers are brought into range | `setRejected` |
| `face` | `face <smile, browRaise, browFurrow, squint, jawOpen> <0..1>` | Changes the expression | `setRejected` |
| `loop`, `play` | `loop <clip>`, `play <clip>` | Plays over and over, or once | Unknown clips are ignored |
| `view` | `view <full, upper, face, hair, legs, hands>` | Glides to a part of the character | Ignored |
| `bring` | `bring <sword, rifle, pistol, crate, left-watch, right-watch, pack or none>` | Brings a set of items in place of the last one; the last three need the watch or the backpack to be worn | `commandRejected`, `itemsFailed` |
| `perform` | `perform <move>` | Plays a motion of `items/moves.mdca` with the set that is there | `commandRejected` |
| `guides` | `guides <0 or 1>` | Shows the attachment points, the grips and the moments an item changes hands | `commandRejected` |
| `turn` | `turn <angle>` | Glides around the character to an angle in radians: 0 is in front, a quarter turn is at its left side | `commandRejected` |
| `orbit`, `zoom`, `pan` | `orbit <x> <y>`, `zoom <factor>`, `pan <x> <y>` | Moves the camera | `commandRejected` |
| `spin` | `spin <radians per second>` | Turntable | `commandRejected` |
| `area` | `area <left> <top> <right> <bottom>` | The part of the picture the controls leave free, as shares | `commandRejected` |
| `quality` | `quality <auto, high, low>` | Which levels of quality are used | Ignored |
| `hold` | `hold <0..5>` | The only level that is used, however slow, for measuring | `commandRejected` |
| `cap` | `cap <0..5>` | The highest level that is used | `commandRejected` |
| `export` | `export <gltf or blend> <detail> <texels> <joints> <clips>` | Makes a file of the character, while the character goes on moving. Changes of the recipe wait until it is done | `commandRejected`, `exportFailed` |
| `pause`, `quit` | `pause <0 or 1>`, `quit` | Holds still; ends | `commandRejected` |

Example: `set beardStyle 5` grows a full beard; `set age 12` gives an adult of 18. A garment's design is part of the
recipe, with `outer`, `top` or `bottom` before the names that `setDesignValue` lists: `set topFabric 2` makes it of
denim, and `set topPicture1 7` puts the picture `pictures/7` on it, which the application asks the page for as for any
other file. `set topPicture1Colour 255` tints it blue; pictures with higher numbers lie over those with lower ones. `set
tattoo1 7` tattoos the same picture on the chest, `set tattoo1Place 12` moves it to the left forearm in the order of
`SkinPlace`, and `set scar1 1` draws a cut, in the order of `ScarKind`. `set accessory1 43` puts on a round watch, in
the order of `AccessoryKind`, `set accessory1Side 1` moves it to the right wrist, and `set accessory1Finish1 1` brushes
its metal.

`export gltf 1 2048 4 0` makes a glTF file of the level High. The detail is 0 to 3, from the highest to the lowest
level, or 4 for all of them in one file; `texels` is the longest side of its pictures; `joints` is how many may move a
point, 4 or 8; and `clips` adds up 1 for the first clip of the library, 2 for the second, 4 for the third and so on, or
is 0 for all of them.

The application reports `entered` once its scene is set up, `ready` with the first character, and `failed` with what is
missing. A set of items reports `itemsReady` or `itemsFailed`, `itemsGone` when the accessory it is for is no longer
worn, and `performed` with the name of a motion that has ended. An export reports `exporting` with the percentage that
is done, then `exported` with the name of the file, which `deliver` has handed to the platform before: the page offers
to save it, and the command line writes it into the working directory.

##### 8.3.3 Data Model

`data/creator` holds `body.mdca` (rig, stencils, shape components, muscles, follicles, landmarks), `motion.mdca`
(clips), `charts.mdca` (the skin laid out flat for tattoos and scars), `skins.mdca` and `skins/` (tones, details, marks
and regions of skin), `skin_muscles.png`, `skin_grain.jpg`, `skin_clouds.png`, for the body and for the head each a
picture of creases (`skin_lines.png`, `face_lines.png`), of zones (`skin_zones.png`, `face_zones.png`), of folds and
shine (`skin_finish.png`, `face_finish.png`) and of how the skin lies in it (`skin_places.png`, `face_places.png`),
`creases.mdca`, `skin_veins_0.png`, `skin_veins_1.png`, `veins.mdca`, `hair/head.mdca` (the SDF of the head),
`hair/<style>.mdca` (a combed style), `export/template.blend` (an empty Blender file with one of everything a character
needs), `export/licences.txt` (the licences of what a character is made of), `accessories/<name>.mdca`, per garment
`garments/<name>.mdca` with its images, and `clothes/<name>.mdca`, garments made by `creator_kit.py garment` that hold
their pictures themselves, `holds.mdca` (attachment points and grasps), `items/<name>.mdca` and `items/moves.mdca`. An
`.mdca` file is a header (`MDCA`, a version, the array count), a table (name, type, rows, columns, scale, offset) and
the arrays, little endian; `training/creator_export/container.py` defines it and `ArrayFile` checks it. The exporters
and `creator-bake` are its only writers.

The page keeps the recipe, the player's clothes and their pictures in `localStorage`, and hands the recipe on when a new
version of the page replaces an open one. Unknown names are ignored and missing ones keep their default. Recipes in
which a jacket is a top (numbers 10 to 12) wear it as outerwear over a shirt or a tee.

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
    M->>M: body, eyes, clothes, beard, skin
    loop until nothing is left, once the slider rests
        S->>M: refine()
        M->>M: grow the beard, comb the hair, lay it out, put it on
    end
```

*A change of the recipe.*

1. The page sends only the last value of each setting per frame.
2. to 5. Files are fetched when a recipe needs one that is not loaded, and decoded for at most a few milliseconds per
   frame; the character shown stays until they are there.
6. and 7. The parts that follow the slider are built at once.
8. and 9. The hair of the head follows in three frames after the last change. When the whole person changes, the beard
   follows in a frame of its own before it.

```mermaid
sequenceDiagram
    autonumber
    participant P as Page
    participant S as CreatorScene
    participant E as CharacterExport
    P->>S: "export blend 4 2048 8 0"
    S->>P: request("export/licences.txt", "export/template.blend", reducedFiles())
    P-->>S: bytes
    S->>E: create from CharacterModel::parts()
    loop each frame, for half as long as it takes, at least 24 ms
        S->>E: step()
        E->>E: next surface, frames of a clip, points, picture or level
        S->>P: exporting, percentage
    end
    S->>E: file()
    S->>P: deliver(name, bytes), exported
    P->>P: the player saves the file
```

*An export.*

1. to 3. The licences are fetched for every export, the blank file for a Blender file alone, and pictures of skin and
   clothes where the device keeps smaller ones than the file gets.
4. The parts are those of the character shown; the hair is combed once more, in full.
5. to 7. The character goes on moving, at fewer frames a second.
8. to 10. The page keeps the file until the character is changed or another is made. Where the page is shown inside of
   Claude, the browser may save only some kinds of files, and the page puts the file into a ZIP archive.

##### 8.3.5 Integration Points

1. `examples/CMakeLists.txt` adds the application where `junk_add_application` exists, except for Android.
2. `runtime/CMakeLists.txt` adds the `Creator` module.
3. `third_party/CMakeLists.txt` adds stb_image and meshoptimizer.

##### 8.3.6 Configuration and Feature Gating

`--quality <low, medium or high>` on the command line chooses the tier instead of the device. `--at-most <tier>` lets
the device choose among those up to that one, until high quality is wished for; the page passes it after a crash. The
choice among levels is automatic, high or low, and the page remembers it.

### 9. Failure Scenarios and Edge Cases

| Scenario | Detection | Handling / Fallback | User-visible effect | Metric |
|---|---|---|---|---|
| The browser has no WebGPU, or no adapter | The page asks for an adapter before it loads the program | Nothing is loaded | A sentence that names browsers that work | None |
| A file cannot be fetched | `FileState::MISSING` | The scene reports `failed` | A sentence that names the file and asks to reload | `creatorFailed` log |
| A file is cut short or of another version | `ArrayFile::create` | Refused with the reason | As above | `readArraysFailed` log |
| A value out of range or not finite | `setRecipeValue` | Brought into range, or refused | None | `setRejected` log |
| All ancestries at 0 | The shares' sum is 0 | Equal shares | An even mix | None |
| The hair of the head is still being combed for a new body | `CharacterModel::refine` has work left | The beard and hair worn before go on to the new head | The hairstyle follows the body by a few frames | None |
| No top on a female build | `wornTop` | A tee is worn (FR-8) | The tee shows | None |
| Loose clothes over a wide waist | `ClothLayers::clear` | Lower layers push the upper ones out | None | None |
| Long frames | `QualityKeeper` | A quality level that is little enough work, and back after a while | Slightly softer picture | None |
| The browser stops the page, such as for want of memory | A note in `sessionStorage` that is cleared when the page is left | Visits of the next two days use the tier below, or in the lowest a level less, until "High" is chosen | Slightly softer picture, and a sentence that says why | None |
| There is no room to keep a player's picture | `localStorage` refuses | It is worn until the page is closed | A sentence that says so | None |
| A dress over trousers | `wornBottom` | Cycling shorts are worn under it | None | None |
| Two accessories that would be in the same place | `wornTogether` | The one set last is worn | The page takes the other one off | None |
| An accessory over a sleeve | `isOnWrist` | The sleeve is pushed up | None | None |
| A garment of a game is missing or damaged | `Garment::create`, `FileState::MISSING` | `CharacterKit::character` returns `nullptr`; the creator takes it off and reports `refused` | In the creator a sentence that says so | `createGarmentFailed` log |
| An item of a game is missing or damaged | `Item::create` | `Character::carry` returns `false` and nothing appears | None | `addItemFailed` log |
| An event names an item or a grip that is not there | `Carrier::act`, `CharacterItems::act` | The event is passed over | The hand follows the motion alone | `actFailed`, `reachFailed` or `openFailed` log |
| The watch or the backpack is removed from the character while it lies on its stand | `ItemStage` | The stand goes | None | None |
| Many garments are tried on | More than eight are loaded | The one not worn for longest is let go once the next character is dressed | It is fetched again, from the browser's cache | None |
| A character cannot be exported: its blank file is missing, or the browser has no memory left for the file | `FileState::MISSING`, an empty file | The scene reports `exportFailed` | A sentence that says so | `exportFailed` log |
| The recipe is changed while the character is exported | `CreatorScene` | The change waits until the file is done | The character changes a little later | None |
| The page is hidden | `document.hidden` | The browser stops frames; time does not jump on return | None | None |
| The camera is turned under the floor | `PortraitCamera::pitchOverFloor` | It stays just above the floor and looks up less | None | None |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

Single-threaded. A change that arrives while files are fetched replaces the one waiting; the last one wins.

#### 10.2 Availability and Resiliency

After the first character, a failure to fetch keeps the last one on screen.

#### 10.3 Performance

Measured in Chromium's WebAssembly on a 2.1 GHz server core, one core used, over the page's ten characters:

| Work | Time |
|---|---|
| Another character: the longest frame, with the body, eyes and clothes | 43 to 106 ms |
| Another character: its files, decoded over the frames before | 5 to 29 ms a frame |
| Another character: growing the beard, combing the hair, laying it out, putting it on | 12 to 68 ms a frame |
| A frame of animation: pose, clothes, guides, muscles, upload | 2 to 6 ms |

The device paints the skin anew when a slider changes it. With textures of 2,048 pixels, a software renderer on four
cores paints the colours of the body and of the head in 92 and 113 ms, their relief in 89 and 122 ms, and the veins in
17 ms. Close-ups cost what they did with one texture for the whole skin: the same renderer, showing a face in a window
of 700 by 1200 pixels, draws a frame's visible surfaces in 105 to 113 ms in the high tier and in 82 to 89 ms in the low
one, against 132 to 133 ms and 89 ms before. What is drawn follows the size on the screen; for the default character in
a window of 1280 by 900 pixels, in triangles:

| View | Level | Low tier | Medium tier |
|---|---|---|---|
| Full | 6 of 6 | 104,851 | 129,069 |
| Full | 4 of 6, as at the start | 88,334 | 102,876 |
| Full | 1 of 6 | 70,373 | 74,477 |
| Face | 6 of 6 | 359,400 | 492,431 |
| Face | 4 of 6 | 241,102 | 315,008 |
| Face | 1 of 6 | 82,939 | 102,566 |

Long hair up close is the most expensive picture. A software renderer on four cores draws the face of the character with
the longest hair, all of it and at 1280 by 900 pixels, in 546 ms, and the whole body in 219 ms. With light worked
out in every pixel, all strands drawn and their curves always at the finest level, the face takes 1,672 ms.

Holding the cloth to the moving skin takes a second set of joints for each vertex of it. At 1280 by 900 pixels, the same
renderer draws a running character in a tee and jeans in 99.6 ms with it and in 98.6 ms without, the mean of four runs
each, which differ by up to 2.6 ms among themselves. Blending eight joints and drawing the veins takes about 8% longer
than four joints without veins did: 675 ms against 624 ms a frame in the browser at 412 by 860 pixels, medians of two
runs each, which differ by up to 10%.

GPU time on phones and on the Raspberry Pi 5 is not yet measured (Q1). "Show speed" on the page's last tab shows the
frames per second, the level and the tier.

What a Raspberry Pi 5 can load was checked without one: Mesa's driver for its graphics processor ran in front of a
kernel that takes its commands and draws nothing. The driver accepts all of the application, compiles every shader for
the processor and reserves memory as it would there. Shaders use at most 11 textures and 12 vertex inputs, of the 16 of
each that the driver offers. It reports these sizes, in instructions:

| Shader | Full, before it was fitted | Full | Lean |
|---|---|---|---|
| Skin of the body, for a pixel | | 2,489 | 1,880 |
| Skin of the head, for a pixel | | 2,413 | 1,817 |
| The colours of the skin, for a pixel of their texture | 4,121 | 1,864 | The same |
| The relief of the skin, for a pixel of its texture | 2,578 | 992 | The same |
| Cloth, for a pixel | 963 | 837 with 1 loop | 721 with 1 loop |
| Hair, for a point of a strand | 2,887 | 2,415 with 7 loops | The same |
| Hair, for a pixel | 194 | 197 | The same |

The loops were the light of the surroundings and the soft edge of the shadow, which are written out now. The sizes for
cloth and hair are from before the edges of shadows got their present softness.

Close-ups are the most work. With Elin's face in a window of 1280 by 900 pixels, at the fourth of the six levels,
314,000 points of hair are lit, which is about half of all that shaders do in such a frame. These changes made it less:

| | Before | Now |
|---|---|---|
| Instructions to light a point of hair with the three lamps | 4,594 | 3,557 |
| Points of hair that the camera's picture was given for shadows only | 78,128 | 0 |
| Points of the skin's shadow | 67,292 | 19,202 |
| Points of the clothes' shadows | 37,067 | 9,467 |
| Pixels of the studio | 605,794 | 434,812 |

The light of the hair costs less because the hairs that lean left and right share all but a few terms; its result is
the same.

#### 10.4 Scalability

A garment or a skin adds files that are fetched only when they are worn. A new slider of the face is a set of offsets
in `face_shapes.py` and a line in `CharacterRecipe.cpp`.

#### 10.5 Resource Footprint

The program is 3.7 MB of WebAssembly, 1.3 MB when a server compresses it. `data/creator` is 65 MB, 41 MB as served with
the arrays compressed; a first visit fetches 18 MB: the program, the body, the motion, the skin, one hairstyle, the
teeth and three garments.

Graphics memory depends on the tier and on the size of the picture. On a phone's screen of 1082 by 2402 pixels, at the
highest level and after all ten characters were shown, textures and buffers take 130 MB in the low tier, 280 MB in the
medium one and 330 MB in the high one. In a small window they level off over 40 random characters, at about 90 MB in the
low tier and below 200 MB in the medium one, because few garments stay loaded and whatever a change replaces is released
at once.

On the driver of the Raspberry Pi 5 (§10.3), in a window of 1280 by 900 pixels, the application holds 190 MB after all
ten characters, and at most 191 MB in between. 18 MB of that are copies that only the display used for the check needs.
It held 268 MB with one character before there were tiers.

#### 10.6 Security and Privacy

No new security or privacy concerns: the page reads its own files, sends nothing, and keeps the recipe in the browser.
Array files are checked against their size before use.

### 11. Backward Compatibility and Migration

The `md` tool, `MakersDozen::Character` and `MakersDozen::Ragdoll` are unchanged. The earlier Android application
and the `creator.character.json` example it was built from are gone; a spec may still have a creator section.

### 12. Rollout and Rollback

The page is served by GitHub Pages at `/makers-dozen/CharacterCreator/`. `web/release` holds the build shown there,
since JunkEngine's repository is private and cannot be fetched by this one's workflow; `tools/Pages/assemble_site.py`
puts it together with `data/creator` and `web/licences.txt` whenever one of them changes on `mainline`. Reverting the
commit brings the page before back.

N/A — a sample that nothing depends on. Rollback is removing `add_subdirectory(CharacterCreator)`.

### 13. Observability

#### 13.1 Metrics

N/A — a sample application without telemetry.

#### 13.2 Alarms

N/A — no service.

#### 13.3 Logging

Failures log `<operation>Failed: reason=...` under the tags `Creator` and `CharacterCreator`; the names are listed in
§9.

### 14. Test Plan

`MakersDozenCreatorTest`, `MakersDozenExportTest` and `CharacterCreatorTest` run with `ctest`; they read `data/creator`
and need no device.

| # | Level | Priority | Scenario | Expected result | Covers |
|---|---|---|---|---|---|
| T1 | Unit | P0 | `ArrayFileTest`: garbage, a file cut in half, a wrong type, an unknown name | Refused or empty | §9 |
| T2 | Unit | P0 | `CharacterRecipeTest`: every number at both ends, out of range, not finite, an age of 5, no top | In range, refused, 18, a tee where the rule asks for one | FR-1, FR-8 |
| T3 | Unit | P0 | `BodySpaceTest`: heights from 145 to 205 cm, weight, a wider nose | The asked height within 6 mm, a deeper body, only the face moves | FR-1, FR-2 |
| T16 | Unit | P0 | `BodySpaceTest` on muscles and veins: trained, untrained, lean, fat, old, female | Definition grows with training and shrinks with fat, age and on a female body; veins show on the lean first, more on the trained and the old, and not at all at 30% | FR-15, FR-19 |
| T25 | Unit | P0 | `SkinChartsTest`, `SkinMarkTest`; `SkinPaintTest` and `CharacterRecipeTest` on marks | Every place is on the part and the side it is named after; a mark keeps its size on slim and heavy bodies and moves as seen from outside; numbers are brought into range, and there are no more marks than twelve and eight | FR-26 |
| T26 | Unit | P0 | `AccessoryTest`, `WornAccessoryTest`, `HairPressTest`, `HairCoverTest`, `ScalpDistanceTest`, `PushedSleeveTest`, `DirectionMapTest`, `AccessoryPartsTest`, `test_accessories.py` | All 56 fit a body; glasses sit before the eyes, necklaces outside of the skin and rings on their finger, on slim, heavy, trained and old people; jewellery keeps its size; what goes around the head keeps its shape on everyone; hair lies flat under a hat, not outside of it, and nowhere else; no part floats, and the coarser surface follows the fine one; sleeves end above the wrist without folding over; exported parts show the chosen finish and colour | FR-27, FR-23 |
| T19 | Unit | P0 | `VeinNetworkTest`, `test_veins.py` | Veins come up from the depth and join; people have different patterns, each limb from one drawing; elbows join as often as studies found for men and women; veins are finer and better hidden on women, most of all on the thighs, and show on old hands and trained arms; they follow the prominence | FR-20 |
| T20 | Unit | P0 | `GarmentDesignTest`, `PrintTest`, `FabricWeaveTest`, `ClothPaintTest`; `GarmentTest` on designed garments | Every number of a design is brought into range and unknown names refused; weaves tile and fade to their mean; pictures land where they were put; all 23 garments get wider and closer as asked and know where pictures go; skirts hang level; what is drawn on a chest stays level on slim, heavy, male and female bodies | FR-21, FR-24 |
| T17 | Unit | P0 | `JointLimitsTest`, `MotionTest`, `AnimatorTest` on joints | Turns within range stay, others come back to the edge; elbows and fingers do not bend backwards; no clip, sampled or played with fades, has a joint beyond its limits; the trunk leans by about a degree at most over a cycle; no two fingers closer than 1 cm | FR-16, FR-18 |
| T18 | Unit | P0 | `FleshJointsTest` | Flesh stays with the body at rest, turns part of the way with a bent joint, and a body with every limb bent keeps 95% of its volume | FR-17 |
| T13 | Unit | P0 | `SolesTest`, `HemsTest`, `AnimatorTest` on the soles; `GarmentTest` on shoes | Soles are found, flat and even; they stay on the floor; trousers hide what is in them and shorts nothing | FR-13 |
| T14 | Unit | P0 | `BodySpaceTest` on the lips and the eyes, `GarmentTest` on the teeth | The jaw takes the lower lip and leaves the upper one, the nose and the eyes; teeth are just behind the lips of slim and heavy bodies | FR-14 |
| T4 | Unit | P0 | `GarmentTest` on every garment, slim and heavy; `BroadFitTest`, `ClothLayersTest` | Finite, over the skin it hides, with the direction off the skin under each vertex; no pleats down the back of a top and no hump in it from the side; no layer inside another; no cloth folded onto itself under the arms of a runner in short sleeves, whose skin inside of the openings stays; waistbands on the skin | FR-5, FR-10 |
| T5 | Unit | P0 | `SkinPaintTest`, `CreasesTest`, `test_closed_lips.py`, `test_skin_lines.py`, `test_skin_details.py` | Shares sum to 1, the greatest first, and one ancestry takes one skin; creases and spots come with age and sun; lips meet; creases are drawn where they are asked for and fade at their ends; tiles repeat without a seam | FR-2 |
| T28 | Unit | P0 | `StrandOrderTest` | Every share of the strands that is drawn alone holds the first of them and no others | FR-3 |
| T6 | Unit | P0 | `FolliclesTest`, `HairdoTest`, `ShortHairTest`, `HeadSpaceTest`, `DistanceFieldTest` | Every style grows from the scalp and stays out of the skin; fine hair lies along the edge; length, density, beard and clothing count | FR-3 |
| T15 | Unit | P0 | `ShoulderMapTest`, `HairSmoothingTest` | Shoulders are inside of the map and ears outside; it follows a lifted arm and makes room for clothes; settings out of range are refused | FR-4, FR-11 |
| T7 | Unit | P0 | `HairMotionTest` | Hair hangs still, lags, catches up, goes on to another head at rest, hardly moves in the breeze of a walk, streams in a strong wind, stays on the chest when the head turns, calms down after a shake, swings alike at 10 and 90 frames a second, keeps its length and stays out of the body | FR-4 |
| T8 | Unit | P0 | `MotionTest`, `AnimatorTest` | Loops close, clips fade without a jump, feet meet the ground, eyes blink; the arms of a wide body stay out of it and speed up no harder than those of a slim one; fists are closed in a punch | FR-6, FR-11 |
| T29 | Unit | P0 | `CharacterPlaceTest`, `SoftMotionTest`, `test_own_motion.py` | Cloth and hair swing alike wherever a character stands and whichever way it looks, and feel its way; animations come out alike however the bones of their file lie; every mistake in a file is named | §8.3.3 |
| T30 | Unit | P0 | `GarmentWearTest`, `OutfitTest`, `OutfitCoverTest`, `TuckRoomTest`, `GarmentTest`, `test_own_garment.py` | Garments of a game lie in the order of their layers, replace the right ones, stay close to slim and heavy bodies and hide the skin under them alone; the command finds parts, layers and joints, keeps stiff parts whole, and names every mistake of a model | FR-28 |
| T31 | Unit | P0 | `AttachPointsTest`, `HandGraspsTest`, `ItemTest`, `ItemShapeTest`, `CarrierTest`, `test_own_item.py`, `test_moves.py` | Points lie on slim and heavy bodies and their clothes; fingers close until they touch; items stay in the hand that took them, go over without a jump and stand where they were put, wherever the character is; hands move smoothly in every move; what is held stays outside of the body unless it may touch it; the command keeps grips, places and marks apart and names every mistake of a model | FR-29, FR-30 |
| T32 | Unit | P0 | `SoftMotionTest` on a crouch; `AccessoryTest` on what comes off | The hem of a top stays in front of raised thighs; only watches and the backpack come off, and the pack lies on a jacket with smooth straps on everyone | FR-5, FR-30 |
| T33 | Unit | P0 | `MoveClearanceTest`, `test_clearance.py` | In every move of every item, on an average, a wide, a thin, a muscular and a slim body, neither an arm nor the item gets further into the posed skin than 5 cm, the depth to which flesh and clothes give, and no hand, hip or item jumps from one frame to the next | FR-11, FR-29, FR-30 |
| T12 | Unit | P0 | `ClothMotionTest`, `LimbGuardTest`, `MuscleMotionTest`, `SurfaceRingsTest` | Cloth hangs still, flutters behind the body and stays out of the thighs; arms and fingers clear the trunk and the thighs; muscles swell with the joint, the effort and the slider, and stretched ones flatten; exertion rises and falls slowly; points further inside of a chosen patch are deeper | FR-10, FR-11, FR-12 |
| T21 | Unit | P0 | `QualityKeeperTest` | Ends at the best level that holds 60 frames a second and stays there, draws a view known to be too much at a lower level at once, settles for 30 on the lowest levels, keeps the best picture on a screen that shows no more than 30, seldom tries again what was too much, ignores single long frames, keeps to what is chosen, held and capped, until high quality is wished for | FR-22 |
| T22 | Unit | P0 | `MovingPartTest`, `HairCardsTest`, `MotionRecorderTest`, `SurfaceMapTest`, `SurfaceLooksTest` | Hidden skin is left out; every layer of cloth rests outside of the one under it, and that is held back as it swings; a top that outerwear holds gets no further out than it lies; locks keep to their budget and to the hair they stand for; every clip is as long as it is here, loops close, and a biceps swells in a punch; pictures show the values of the points | FR-23 |
| T23 | Unit | P0 | `MakersDozenExportTest` | Both formats hold every joint, mesh, clip and picture and can be read back; incomplete characters are refused; curves stay within their tolerance; joints follow points that move; simpler meshes keep to their budget, their seams and the places that bend, and cloth stays in its order | FR-23 |
| T27 | Integration | P1 | `test_exported_levels.py`, run by hand as it needs Blender's `bpy` | In Blender, two people in three layers of clothes keep their outline, their colours and their triangle budget from the highest level to the lowest, walking and running, from the front and from behind | FR-23 |
| T24 | Manual | P0 | Exports of several people in Blender 4.2 and 5.3, in three.js and in the Khronos validator; the page's export in both ways of saving | No errors; the character looks and moves as here | FR-23 |
| T9 | Unit | P0 | `CreatorCommandTest`, `PortraitCameraTest` | Lines parse or are refused; the character stays in the free part of the picture and the camera above the floor | FR-7, §9 |
| T10 | Manual | P0 | The page at phone and desktop sizes, light and dark, every tab and preset | Loads, follows every control | FR-7, FR-9 |
| T11 | Manual | P0 | A phone, a Raspberry Pi 5 | Smooth, touch works | NFR-2, FR-22; not yet done |

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | What we need | Required by | Status |
|---|---|---|---|
| JunkEngine, as `MD_JUNK_ENGINE_GIT_TAG` names it | Material families, skinned meshes, environments, WebGPU, Emscripten applications | 3, 4 | Available |
| stb_image, stb_image_write | Decoding and encoding JPEG and PNG | 2, 5 | Available |
| Anny, MakeHuman, CMU motion capture, HSRD-100 | Shapes, skins and clothes, motion, pores | 1 | Exported |

#### 15.2 Implementation Plan

| # | Task | Files | Depends on |
|---|---|---|---|
| 1 | Exporters and their output | `training/creator_export`, `data/creator` | — |
| 2 | Body, clothes, skin, hair and motion without a device, with tests | `runtime/Creator` | 1 |
| 3 | Shaders, model and studio | `runtime/Creator` | 2 |
| 4 | Application and page | `examples/CharacterCreator` | 3 |
| 5 | Export | `runtime/Export`, `runtime/Creator`, `examples/CharacterCreator` | 4 |

### 16. Future Work

- Whole garments and skin in an exported file, for characters that change clothes elsewhere.
- More cuts from sewing patterns: GarmentCode's are open and parametric, and `export_garments.py` can drape what they
  sew.
- Building on a worker thread, so a slider never holds up a frame.
- A ragdoll fitted to a made body.

### 17. References

- For the comparison of §7: [GarmentCode](https://arxiv.org/html/2306.03642v2) and
  [pygarment](https://pypi.org/project/pygarment/2.0.0),
  [Roblox layered clothing](https://create.roblox.com/docs/avatar/layered-accessories),
  [parametric clothing for MetaHumans](https://dev.epicgames.com/documentation/metahuman/creating-parametric-clothing-for-metahuman),
  [VRoid wearables](https://madjin.github.io/docs/docs/create/vroid-wearables),
  [HOOD](https://arxiv.org/pdf/2212.07242).
- For old skin (§8.2): [MedlinePlus](https://medlineplus.gov/ency/article/004014.htm) and
  [UF Health](https://ufhealth.org/conditions-and-treatments/aging-changes-in-skin). For the colour of veins:
  [Kienle et al., "Why do veins appear blue?"](https://opg.optica.org/abstract.cfm?URI=ao-35-7-1151). For what a face
  needs up close: [the materials and textures of MetaHumans](https://dev.epicgames.com/documentation/metahuman/metahuman-materials-and-textures)
  and [Creating human skin](https://dev.epicgames.com/documentation/unreal-engine/creating-human-skin-in-unreal-engine).
- `creator-section.md`, `character-pipeline.md`, `surface.md`, `ragdoll.md`.
- `training/creator_export/README.md` and `data/creator/README.md` for the data and its sources.
- §10.3 and §10.5: measured on 2026-12-24 with the release build. The machine was slower than other days: the release
  before, measured in turns with this one, took 80 to 111 ms for the longest frame.
