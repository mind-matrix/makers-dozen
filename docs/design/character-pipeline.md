# Character Pipeline (Phase 0) — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-16 | MakersDozen plan, phase 0 |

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

MakersDozen makes realistic, customisable human characters for JunkEngine applications. Phase 0 is the spine of the
project: an author writes a character spec in JSON, the `md` command line tool turns it into a skinned glTF, and the
stock `junk-cook` turns that glTF into a pack an application loads. Everything later phases add (skin, clothing,
levels of detail, ragdolls) plugs into this pipeline.

#### 1.1 Problem Statement

JunkEngine applications have no way to make human characters. Authoring them by hand in a modelling package is slow,
needs artists, and does not scale to crowds. Python tools such as Anny can make bodies, but applications must not
depend on Python at build or run time, and every step must run on low-end hardware.

### 2. Glossary

| Term | Meaning |
|---|---|
| Anny | NAVER's parametric human body model (Apache-2.0), built on MakeHuman/MPFB2 assets (CC0). |
| Phenotype | Anny's body parameters: gender, age, muscle, weight, height, proportions and others, each in [0, 1]. |
| Blendshape | A per-vertex offset added to a template mesh with a coefficient. |
| Rest pose | The body's pose with no animation applied. |
| Rig profile | Which bones deform the mesh: full (104), standard (66) or light (25). |
| glTF / GLB | The Khronos 3D asset format; GLB is its single-file binary form. |
| Pack | A cooked `.junk` file that a JunkEngine application loads. |
| Golden data | Reference outputs computed by Anny itself, against which the C++ evaluator is checked. |

### 3. Background and Current Architecture

JunkEngine (commit `5dbd513`) cooks glTF 2.0 assets with `junk-cook` (`tools/Cook`). Its importer
(`tools/Cook/src/GltfImporter.cpp`) reads meshes, skins with up to 4 joints per vertex and 256 joints per skin,
materials and node extras (`junk.*` keys, `tools/Cook/src/NodeSettings.cpp`). It drops morph targets
(`GltfImporter.cpp:663`). The CMake function `junk_cook_assets()` (`cmake/JunkCook.cmake`) cooks assets at build
time. Applications load packs and instantiate their scenes (`Junk/Render/PackScene.h`).

Anny is a Python and PyTorch package. Its default model (`anny.Anny()`) has 13,718 vertices, 27,420 triangles,
104 bones, 9 bone influences per vertex, and lets callers set six phenotypes (gender, age, muscle, weight, height,
proportions); it holds cupsize, firmness and the three race weights at 0.5.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Requirement |
|---|---|
| FR-1 | An author describes a character in a `.character.json` spec, validated against `schema/character.schema.json`. |
| FR-2 | `md validate` reports every spec problem with the field that is wrong. |
| FR-3 | `md build` evaluates the Anny rest body for the spec's phenotype in C++, without Python. |
| FR-4 | The evaluated body matches Anny's own output. |
| FR-5 | `md build` writes a skinned GLB in glTF's frame (Y up, +Z forward, feet on y = 0), with every Anny bone as a node and the rig profile's bones as skin joints, at most 4 influences per vertex. |
| FR-6 | The GLB cooks with the stock `junk-cook` for the `pi` and `android` profiles. |
| FR-7 | `md_add_characters()` builds and cooks specs at build time, passing the spec's level-of-detail controls to the cook. |
| FR-8 | `md build` warns when a spec sets a phenotype the model holds fixed. |

#### 4.2 Non-Functional Requirements

| ID | Requirement |
|---|---|
| NFR-1 | Application builds use C++20 only. Python runs only once per Anny release to export the model. |
| NFR-2 | Every build step runs on low-end hardware; the Raspberry Pi 5 is the baseline. |
| NFR-3 | JunkEngine is not changed. |
| NFR-4 | Output is deterministic: the same spec and model give the same GLB bytes. |

#### 4.3 Out of Scope

Skin textures, clothing, mesh simplification and atlases (phase 1, `surface.md`); ragdolls (phase 2,
`ragdoll.md`); faces and expressions, which need morph targets in the engine; motion (phase 3,
`motion-data.md`).

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The Anny release exported is 0.6.2 with the default model: cached bone orientations, no rest orientation refiner,
  no local changes and no facial actions. The export script refuses other configurations.

#### 5.2 Constraints

- JunkEngine skins take at most 4 joints per vertex and 256 joints per skin.
- The stock cook reads levels of detail per mesh from its extras (`junk.lod.levels`, `junk.lod.ratio`, engine change
  E9), so each character's mesh carries its spec's settings.

#### 5.3 Open Questions

- Anny's local shape changes (per-region adjustments) are not exported: the default model has none. Supporting them
  needs a model built with them and a spec field.

### 6. Design Tenets / Goals

1. Match the reference exactly before improving on it: the evaluator reproduces Anny, checked by golden data.
2. Keep the engine generic: anything MakersDozen needs from the engine is asked for as a general feature.
3. One spec file per character, readable and diffable.

### 7. Alternatives Considered

| Option | Pros | Cons | Verdict |
|---|---|---|---|
| Run Anny in Python at build time | Exact by construction | Python and PyTorch in every application build; slow on a Pi | Rejected (NFR-1, NFR-2) |
| Bake a fixed set of bodies | Simple | No customisation | Rejected |
| Export Anny's arrays once and evaluate them in C++ | No Python at build; fast; exact within float precision | Must track Anny's maths | **Chosen** |
| Keep only the skin joints as glTF nodes | Fewer nodes | Clips and ragdolls would address bones differently per rig profile | Rejected: every bone stays a node |

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph once["Once per Anny release"]
        py["training/anny_export/export_anny.py"] --> data[("data/anny/anny.mdanny")]
    end
    subgraph md["md (C++)"]
        spec["CharacterSpec"] --> eval["evaluateRestBody"]
        data --> model["AnnyModel"] --> eval
        eval --> frame["toGltfFrame"] --> rig["reduceRig"] --> mesh["buildBodyMesh / buildSkeleton"]
        mesh --> glb["writeCharacterGlb"]
    end
    subgraph engine["JunkEngine, unchanged"]
        cook[["junk-cook"]] --> pack[("character.junk")]
    end
    glb --> cook
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef existing fill:#eeeeee,stroke:#666666
    class py,data,spec,eval,model,frame,rig,mesh,glb new
    class cook,pack existing
```

*Legend: green = new, grey = unchanged.*

1. The export script writes Anny's arrays to a little-endian container once per Anny release.
2. `md` parses the spec and loads the model.
3. `evaluateRestBody` computes the rest vertices and bone poses.
4. The body is turned into glTF's frame and stood on the ground; the rig is reduced; the mesh and skeleton are built.
5. `writeCharacterGlb` writes the GLB, which the stock `junk-cook` cooks.

#### 8.2 Components

| Component | Location | Status |
|---|---|---|
| Export script | `training/anny_export/export_anny.py` | New |
| `ArrayContainer`, `FileIo`, `Math`, `ToolError` | `tools/Common` | New |
| `AnnyModel`, `AnnyEvaluator`, `RigReduction`, `CharacterMesh`, `CharacterSpec` | `tools/Character` | New |
| `writeCharacterGlb` | `tools/Gltf` | New |
| `buildCharacter`, `writeCharacter` | `tools/Build` | New |
| `md` and its command library | `tools/Cli` | New |
| `md_add_characters()` | `cmake/MakersDozen.cmake` | New |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

- `Common::ArrayContainer::create(path)` reads the container: magic `MDANNY01`, a 64-bit header length, a JSON
  header listing arrays (name, dtype, shape, offset, bytes), then the array bytes. Accessors check the shape.
- `Character::AnnyModel::create(path)` checks every array's shape, every index range and that parents precede
  children.
- `Character::phenotypeCoefficients(model, phenotype)` follows Anny: each phenotype the model lets callers set is
  interpolated between its anchors (clamped unless the model extrapolates); the others are 0.5; race values are
  normalized; each phenotype shape weighs the product of its masked variations; shape weights are projected onto
  the compact basis.
- `Character::evaluateRestBody` adds the blendshapes to the template vertices, bone heads and bone orientation
  matrices, and takes each bone's rotation as the nearest rotation to its blended matrix (Horn's quaternion method,
  the same special Procrustes solution Anny uses).
- `Character::reduceRig` keeps every bone as a node and folds the weights of dropped bones into the nearest kept
  ancestor.
- `Character::buildBodyMesh` splits vertices where texture coordinates differ, computes area-weighted normals shared
  across seams, flips V for glTF, and keeps the 4 strongest influences, renormalized.
- `Gltf::writeCharacterGlb` writes the root node, the bone hierarchy with local rest transforms, the mesh node with
  its skin, inverse bind matrices, the material and embedded PNG images, and bone extras.

##### 8.3.2 API Contracts

`md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec>...` writes `<dir>/<name>.glb` and
`<dir>/<name>.report.json`. `md validate <spec>...` checks specs, and requests for clips (`text-to-motion.md`). Exit
codes: 0 success, 1 a spec or build failed, 2 the command line was wrong.

##### 8.3.3 Data Model

The spec fields are listed in `schema/character.schema.json`. The report holds `formatVersion`, `name`, `vertices`,
`triangles`, `bones`, `skinJoints` and `warnings`.

##### 8.3.4 Flows

See §8.1.

##### 8.3.5 Integration Points

1. `md_add_characters()` reads `name` from each spec at configure time.
2. A custom command runs `md build`, which writes the spec's `lod.levels` and `lod.ratio` into the mesh's extras.
3. `junk_cook_assets()` cooks the GLB, applying those settings to that mesh.

##### 8.3.6 Configuration and Feature Gating

`MD_BUILD_TOOLS`, `MD_BUILD_RUNTIME`, `MD_BUILD_TESTS`, `MD_BUILD_EXAMPLES` and `MD_ANNY_DATA` (CMake cache).

### 9. Failure Scenarios and Edge Cases

| Scenario | Behaviour |
|---|---|
| Spec is not JSON, has an unknown field, or a value out of range | `md` fails with `INVALID_ARGUMENT` naming the field; exit code 1. |
| Model file missing, truncated or with wrong shapes | `AnnyModel::create` fails with `IO_FAILED` or `INVALID_DATA`; nothing is written. |
| Spec sets a phenotype the model holds fixed | The value is ignored and a warning is printed and reported. |
| All race weights zero | Equal thirds, as Anny does. |
| A vertex's weights all fold to non-positive values | It is bound to joint 0 with weight 1. |
| A light rig on a model missing a kept bone | `reduceRig` fails naming the bone. |
| Output larger than a GLB can hold | `writeCharacterGlb` fails. |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

N/A — `md` is a batch tool with no shared state.

#### 10.2 Availability and Resiliency

N/A — build-time tool.

#### 10.3 Performance

Measured on the build container (x86-64, Release): evaluating, meshing and writing one character takes under a
second (the three example specs together took 0.13 s of wall time); not measured on a Raspberry Pi 5.

#### 10.4 Scalability

Each spec is independent; `md build` takes many specs per run and loads the model once.

#### 10.5 Resource Footprint

The model container is 25 MB; a full-resolution character GLB is about 1.2 MB before cooking.

#### 10.6 Security and Privacy

No new security concerns: `md` reads local files the build names and writes to the output directory only.

### 11. Backward Compatibility and Migration

The spec and the model container carry `formatVersion` 1; readers refuse other versions.

### 12. Rollout and Rollback

N/A — a new project with no users.

### 13. Observability

#### 13.1 Metrics

The build report gives vertex, triangle, bone and skin joint counts per character.

#### 13.2 Alarms

N/A — build-time tool.

#### 13.3 Logging

Failures are logged with `JUNK_LOG_ERROR` (`opFailed: reason=...`) in builds with JunkEngine debug tools, and always
returned as `ToolError` and printed by `md`.

### 14. Test Plan

| Test | Checks |
|---|---|
| `ArrayContainerTest` | Reading typed arrays, shape checks, bad magic, truncation. |
| `MathTest` | Quaternion conversions, nearest rotation (including reflections), rigid inverse. |
| `AnnyEvaluatorTest` | Six golden bodies from Anny 0.6.2 match within 10 µm and 1e-4 in rotation; fixed phenotypes are ignored. |
| `RigReductionTest` | Profiles, folding, hierarchy checks. |
| `CharacterMeshTest`, `BodyMeshTest` | Influence reduction, frame conversion, seam splitting, normals, grounding, forward direction. |
| `CharacterSpecTest` | Defaults, every field, every refusal names its field. |
| `CharacterGltfTest` | The GLB loads and validates in cgltf; transforms, inverse binds, attributes, extras round-trip. |
| `CharacterBuilderTest`, `CommandsTest`, `CommandLineTest` | End-to-end build and command handling. |

Manual check: the GLB of each example spec cooks with the stock `junk-cook` for `pi` and `android`
(`draws=1`, `skins=1`).

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | Version | Licence | Use |
|---|---|---|---|
| JunkEngine | `5dbd513` | AGPL-3.0 | Core, cook, cgltf, nlohmann/json |
| Anny | 0.6.2 | Apache-2.0 | Model data, exported once |
| MakeHuman/MPFB2 assets | via Anny | CC0-1.0 | Base mesh |
| GoogleTest | 1.18.0 | BSD-3-Clause | Tests |

#### 15.2 Implementation Plan

Phase 0 is this document; phase 1 adds the surface (`surface.md`); phase 2 adds ragdolls (`ragdoll.md`); phase 3 adds
motion data and clips (`motion-data.md`).

### 16. Future Work

Morph targets for faces (engine change request E1); exporting Anny local changes.

### 17. References

- Anny: https://github.com/naver/anny
- glTF 2.0 specification: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
- JunkEngine `tools/Cook/src/GltfImporter.cpp`, `cmake/JunkCook.cmake`
