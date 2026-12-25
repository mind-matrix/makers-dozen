# Motion Data (Phase 3) — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented, not yet run on downloaded data | MakersDozen maintainers | 2026-12-16 | MakersDozen plan, phase 3 (§5.5, §5.6, §6); `character-pipeline.md`; `ragdoll.md` |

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

Phases 0 to 2 build a character that stands in its rest pose or falls as a ragdoll. Phase 3 gives it motion and gives
the text-to-motion model (`text-to-motion.md`) its training data. `md motion` turns motion capture takes into clips on
the canonical Anny skeleton, cleans and cuts them, mirrors them, and writes the features, captions and manifest of a
dataset. `md build` fits clips a spec lists onto each character, so that a short body and a tall one both play them with
their feet planted, and writes them as glTF animations whose root path the engine plays as root motion (E4).

#### 1.1 Problem Statement

Public motion capture comes in several formats, on skeletons with other bones, proportions, axes and units, with
calibration poses at the ends of takes and occasional marker glitches. A clip retargeted naively skates: its feet slide
on any body whose legs differ from the actor's. The training data also has to say where every frame came from and
under what licence, because some sources forbid redistribution.

### 2. Glossary

| Term | Meaning |
|---|---|
| Source | One motion capture database, described by a hand-written `<id>.source.json`. |
| Take | One recording in a source: a BVH file, or an AMC file with its subject's ASF skeleton. |
| Bone map | The source joint that drives each canonical bone, and the bone it aims at to line the rest poses up. |
| Canonical skeleton | The 25 bones of the light rig plus two toe bones, on Anny's default body (every phenotype value 0.5). |
| Clip | Motion on the canonical skeleton in glTF axes and metres: a root path, one rotation per bone per frame, contacts. |
| Contact | One of four foot points (left heel, left toe, right heel, right toe) touching the ground in a frame. |
| Segment | A 2 to 10 second piece of a cleaned take, the unit the dataset stores, captions and splits. |
| Fitted clip | A clip carried onto one character's own skeleton, with pinned feet. |
| Foot drift | The farthest a pinned foot point moves across the ground during one contact. |

### 3. Background and Current Architecture

Phase 0 reads Anny's skeleton and writes characters with the stock `junk-cook`; phase 2 added ragdolls blended through
the `SceneAnimator` pose stage (E3). JunkEngine `d21441a` adds root motion (E4): an `Animator` can take a node's planar
translation and yaw out of a clip and hand them to the application with `consumeRootMotion()`, turned to the
character's heading. The engine also has `junk.constraints` (two-bone IK among them). Nothing in MakersDozen read
motion capture before this phase.

### 4. Requirements

#### 4.1 Functional Requirements

- FR-1: Read CMU ASF/AMC and BVH (100STYLE, ACCAD) takes.
- FR-2: Retarget each take onto the canonical skeleton through a per-source bone map, in glTF axes and metres.
- FR-3: Clean each take: cut calibration poses, drop takes with glitches, stand it on the ground, label foot contacts.
- FR-4: Resample to 20 fps and cut 2 to 10 second segments; add each segment's mirror image.
- FR-5: Write per-frame features, a captions file, and a manifest that records each segment's source, take, licence,
  attribution, split and caption authors.
- FR-6: Require at least three captions per segment, one written by a person, and every model-written caption reviewed;
  mirror captions swap left and right.
- FR-7: Split 80/15/5 by source take, so no take straddles two sets.
- FR-8: Fit clips listed in a character spec onto the character, pinning feet, and write them as glTF animations whose
  root translation plays as engine root motion.
- FR-9: Check that a dataset is fit to train on, including foot drift on the shortest and the tallest body.

#### 4.2 Non-Functional Requirements

- NFR-1: The phase gate: no visible foot skating on short and tall bodies; drift above 1 cm fails `md motion check`.
- NFR-2: Re-running `md motion prepare` on a take gives the same files and replaces that take's old entries.
- NFR-3: Training stays in Python; the C++ tools write plain formats Python reads directly (`.npy`, JSON).
- NFR-4: No motion capture data, raw or converted, is committed.

#### 4.3 Out of Scope

Training the model and making clips with it (`text-to-motion.md`); paraphrasing captions with a language model (the
captions file records model-written captions, but nothing here calls a model); foot IK targets in clips through
`junk.constraints` for uneven ground; morph targets (E1), which phase 3 does not use; ragdoll changes, covered in
`ragdoll.md`.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- Every source joint's rest orientation is the identity (true of BVH and of ASF once its `axis` frames are applied).
- A take starts and ends in a calibration pose close to the source's rest pose; a take that never leaves it is not
  motion.
- The actor stands on flat ground at some height; the 5th percentile of the lowest foot point is that ground.

#### 5.2 Constraints

- CMU's terms allow any use but forbid reselling the data, even converted: nothing from CMU is committed or shipped.
- 100STYLE is CC BY 4.0 and ACCAD CC BY 3.0; ACCAD must come from ACCAD itself, not from AMASS's non-commercial copies.
- The dataset's bones are fixed by the canonical skeleton; a manifest made for other bones is refused.

#### 5.3 Open Questions

- The CMU bone map is written from CMU's published joint names and has not been run on a downloaded take, so its
  forward axis and aims are unchecked.
- Whether 27 bones (170 values a frame) or the plan's about 24 (152) trains better; see §7.
- Whether a straight-legged contact on a much taller body needs more than the reach clamp (§9).

### 6. Design Tenets / Goals

1. Every frame can say where it came from and under what terms.
2. Clean data over more data: drop a doubtful take rather than repair it.
3. One canonical skeleton; every body gets motion by fitting, never by re-retargeting.
4. Plain, versioned formats (`formatVersion` in every JSON file) that Python reads without MakersDozen code.

### 7. Alternatives Considered

| Option | Pros | Cons | Verdict |
|---|---|---|---|
| Python pipeline (e.g. on AMASS tooling) | Rich ecosystem | AMASS's licence is non-commercial; a second implementation of Anny's skeleton | Rejected |
| C++ in `tools/Motion` | Reuses Anny's skeleton, the glTF writer and the cook; one implementation of fitting for build and check | More code to own | Chosen |
| Retarget per character | Exact proportions | Dataset grows with every body; training sees bodies, not motion | Rejected |
| Fit from canonical with pinned feet | One dataset; any body | Needs IK and contact labels | Chosen |
| 24 joints (152 values, the plan's estimate) | Smaller | Drops the two toe bones and the three spine bones the light rig has | Rejected: we keep the light rig's 25 bones and the toes, 4 + 6 × 27 + 4 = 170 values |

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    src[("source.json: licence, axes, bone map")] --> read["readBvh / readAsfAmc"]
    take[("take: .bvh or .asf + .amc")] --> read
    read --> ret["retargetTake"] --> prep["prepareTake: trim, glitch, resample, ground, contacts, segment, mirror"]
    prep --> clips[("clips/*.clip.json")]
    prep --> feat["clipFeatures + writeNpy"] --> npy[("features/*.npy")]
    prep --> man[("manifest.json + captions.json")]
    caps["person and reviewed model captions"] --> man
    man --> check["md motion check: manifestProblems, fit short and tall"]
    clips --> spec["character spec: clips"] --> build["buildCharacter: fitClip, measureFootSlide"]
    build --> glb["reduceKeys + writeCharacterGlb"] --> cook[["junk-cook"]]
    cook --> anim[["Animator root motion (E4)"]]
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3c4,stroke:#b28704
    classDef existing fill:#eeeeee,stroke:#666666
    class read,ret,prep,clips,feat,npy,man,check,caps,src,take new
    class spec,build,glb modified
    class cook,anim existing
```

*Legend: green = new, yellow = modified, grey = unchanged.*

1. `md motion bones` lists a take's joints so that a person can write the source's bone map.
2. `md motion prepare` reads each take, retargets it and cleans it into segments and their mirrors, writes a clip and
   a feature file per segment, replaces the take's manifest entries, and lists new segments in `captions.json`.
3. People write captions into `captions.json` (at least one each) and review model paraphrases.
4. `md motion captions` copies them into the manifest, mirrored for mirror segments.
5. `md motion check` reports every problem and fails the dataset until there are none.
6. A character spec lists clip files under `clips`; `md build` fits each onto the character and writes it as an
   animation; the engine plays its root path as root motion.

#### 8.2 Components

| Component | Location | Status |
|---|---|---|
| `readBvh`, `readAsfAmc`, `MotionTake` | `tools/Motion` (`MakersDozen::ToolsMotion`) | New |
| `MotionSource`, `parseMotionSource` | `tools/Motion` | New |
| `retargetTake` | `tools/Motion` | New |
| `MotionClip`, `canonicalSkeleton`, `resampleClip`, `mirrorClip`, clip JSON | `tools/Motion` | New |
| `trimmedRange`, `findGlitch`, `levelGround`, `findFootContacts`, `segmentClip` | `tools/Motion` (`Cleanup`) | New |
| `prepareTake` | `tools/Motion` (`TakePreparation`) | New |
| `fitClip`, `measureFootSlide` | `tools/Motion` (`ClipFitting`) | New |
| `clipFeatures`, `clipFromFeatures`, `writeNpy` | `tools/Motion` (`MotionFeatures`) | New |
| `splitForTake`, captions, manifest | `tools/Motion` (`MotionDataset`) | New |
| `toCharacterAnimation` | `tools/Motion` (`ClipExport`) | New |
| `reduceKeys` | `tools/Motion` (`KeyReduction`) | New |
| `findLoop`, `closeLoop` | `tools/Motion` (`ClipLoop`) | New |
| `canonicalLimits`, `limitJoints` | `tools/Motion` (`ClipLimits`) | New |
| `CharacterAnimation`, animation writing | `tools/Gltf` | Modified |
| `CharacterSpec::m_clips`, schema `clips` | `tools/Character`, `schema/` | Modified |
| `buildCharacter` clip fitting, report `clips` | `tools/Build` | Modified |
| `md motion bones | prepare | captions | check | check-physics` | `tools/Cli` | New |
| `data/motion/sources/cmu.source.json` | `data/motion` | New |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

All functions return `ToolResult<T>` and name what is wrong in a failure. The main entry points:

```cpp
ToolResult<MotionTake> readBvh(std::string_view text);
ToolResult<MotionTake> readAsfAmc(std::string_view asf, std::string_view amc, double frameSeconds);
ToolResult<MotionSource> parseMotionSource(std::string_view text);
ToolResult<ClipSkeleton> canonicalSkeleton(const Character::AnnyModel& model);
ToolResult<MotionClip> retargetTake(const MotionTake&, const MotionSource&, const ClipSkeleton&, std::string_view take);
ToolResult<PreparedTake> prepareTake(const MotionTake&, const MotionSource&, const ClipSkeleton&, std::string_view take,
                                     const PreparationOptions& = {});
ToolResult<FittedClip> fitClip(const MotionClip&, const Character::Skeleton&, const FitOptions& = {});
FootSlide measureFootSlide(const FittedClip&, const Character::Skeleton&);
MotionFeatures clipFeatures(const MotionClip&);
std::vector<std::byte> writeNpy(const MotionFeatures&);
DatasetSplit splitForTake(std::string_view source, std::string_view take) noexcept;
std::vector<std::string> attachCaptions(DatasetManifest&, const std::vector<SegmentCaptions>&);
std::vector<std::string> manifestProblems(const DatasetManifest&);
CharacterAnimation toCharacterAnimation(const FittedClip&);
CharacterAnimation reduceKeys(const FittedClip&, const Character::Skeleton&, const KeyBounds& = {});
```

##### 8.3.2 API Contracts

```
md motion bones <take.bvh | subject.asf>
md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>] <takes>...
md motion captions --dataset <dir>
md motion check --anny <model.mdanny> --dataset <dir>
md motion check-physics --anny <model.mdanny> --spec <spec.character.json> [--report <file.json>] <clip.json>...
```

Exit codes follow `md build`: 0 on success, 1 when a take or check failed, 2 for a malformed command line. For AMC takes
the skeleton is `--asf`, or `<subject>.asf` beside the take, the subject being the file name up to its first `_`.
Segments are named `<source>/<take>_<index>`, mirrors `<segment>_mirror`. `check-physics` plays clips, fitted to a
character, through its ragdoll (`checkTracking`, `ragdoll.md`) and fails when it flags one.

##### 8.3.3 Data Model

**Source** (`data/motion/sources/<id>.source.json`): `formatVersion`, `id`, `name`, `licence`, `attribution`, `url`,
`format` (`bvh` or `asf-amc`), `frameSeconds` (required for ASF/AMC), `metresPerUnit`, `up` and `forward` (`+x`, `-z`
and so on), and `bones`: canonical bone → source joint, or `{"source", "aim"}`.

**Dataset directory:**

| Path | Contents |
|---|---|
| `manifest.json` | `formatVersion`, `frameSeconds` (0.05), `featureWidth` (170), `bones` (feature order), and per segment: `segment`, `clipFile`, `featureFile`, `source`, `take`, `licence`, `attribution`, `split`, `mirrorOf`, `frames`, `captions` |
| `captions.json` | `formatVersion`, `segments`: name → `[{text, author: person or model, by, reviewed}]`; mirrors are not listed |
| `clips/<source>/<take>_<index>.clip.json` | The clip: skeleton, root path, rotations as quaternions (x, y, z, w), contacts, provenance (with `terms`: `release`, `pending` or `demo` where its source says so), `loops` |
| `features/<source>/<take>_<index>.npy` | NumPy v1.0, `<f4`, shape (frames, 170) |

**Features**, per frame at 20 fps, all in the root's heading frame so that they do not change when a clip is turned
about the vertical or moved across the ground:

| Index | Values |
|---|---|
| 0 | Root yaw rate (rad/s) |
| 1–2 | Root planar velocity, sideways and forward (m/s) |
| 3 | Root height (m) |
| 4–165 | 27 rotations as 6D (the first two matrix columns): the root's with its heading removed, the rest local |
| 166–169 | Contacts: left heel, left toe, right heel, right toe (0 or 1) |

Rates are forward differences; the last frame repeats the one before. `clipFromFeatures` decodes them for checking
generated motion: it integrates the path and rebuilds rotations by Gram-Schmidt.

**Split:** FNV-1a of `<source>/<take>` modulo 100: below 80 training, below 95 validation, else test. A take's segments
and mirrors always share a set, and the split never changes as the dataset grows.

**Character spec:** `clips`, an array of unique clip paths relative to the spec. The build report lists each clip's
source, take, licence, attribution, frames, seconds and foot drift; the GLB's animation extras (`md.motion`) carry the
provenance, contacts and whether the clip loops, and `junk.events` carries the footsteps. `md build --release` (and
`md_add_characters(... RELEASE)`) refuses clips whose terms are `pending` or `demo`.

##### 8.3.4 Flows

`prepareTake` runs, in order, with these starting values (`PreparationOptions`):

1. Retarget: each bone takes its source joint's world rotation in glTF axes, turned so that it points at its aim the way
   the source joint points at the aim's joint; the root path is scaled by the ratio of the hip heights.
2. Trim: frames at either end whose largest bone angle from the rest pose is under 0.35 rad are calibration; they and
   0.5 s inside them are cut. A take with nothing left is dropped. The largest angle, not the mean, keeps a take where
   only an arm moves.
3. Glitch: a joint turning faster than 30 rad/s or a root moving faster than 12 m/s drops the take.
4. Resample to 20 fps (rotations along the shorter arc, positions linearly).
5. Ground: move the clip so that the 5th percentile of the lowest foot point's height above rest sits on y = 0.
6. Contacts: a heel within 0.05 m or toe within 0.04 m of the ground, moving slower than 0.35 m/s, for at least 2
   frames.
7. Segment: cut at the quietest frames into 2 to 10 s pieces; a take too short gives none.
8. Mirror each segment across the body's middle: `.L` and `.R` bones swap, measured from rest; left and right contacts
   swap.

`fitClip` turns each bone from the character's own rest as much as the canonical bone turns from canonical rest, scales
the root path by the hip height ratio, and with pinned feet holds each contact at its mean position, bending hip and
knee by two-bone IK, with pins fading over 2 frames. A clip that loops (`loops`) is fitted as three of its passes in a
row, so that a foot that stands across the seam is pinned at one place on both sides of it, and `measureFootSlide`
counts such a contact as one.

`findLoop` looks in a clip for the two frames about a given time apart whose poses and speeds match best, and
`closeLoop` cuts it there and spreads what is left of the difference over the whole pass, so that the last frame is
the first one moved along the ground by one pass (`passOf`). `limitJoints` turns joints that are out of the limits of
the range table (`data/motion/joint_ranges.json`) back to their edge, and hands what the spine, the neck, the
collarbones and the wrists may not do to their neighbours.

##### 8.3.5 Integration Points

`toCharacterAnimation` keys every frame: a rotation track for every animated bone and a translation track for the
root, with quaternions kept in one hemisphere so that linear interpolation does not flip. `md build` writes what
`reduceKeys` leaves of them: at every frame each bone is within 0.2 degrees of its rotation and wrists, ankles and toes
within 2 mm of their place, and the bones a foot hangs from keep their keys where one of its contacts starts or ends.
The stock cook turns them into engine clips; an `Animator` with `RootMotionOptions{root, translationXZ, yaw}` hands the
root's path to the application. `CookedCharacterTest` builds, cooks and plays a clip and checks that the distance comes
out as root motion. The clip's extras also carry a `footstep` event (E5, `junk.events`) at each frame where a foot lands
after a frame where it was off the ground, with `left` or `right` as its payload, and playback reports it.

##### 8.3.6 Configuration and Feature Gating

The cleaning values in §8.3.4 are `PreparationOptions` defaults; the 1 cm drift limit is `MAXIMUM_FOOT_DRIFT` in the
CLI and `FOOT_DRIFT_WARNING` in the build. A spec without `clips` builds as before.

### 9. Failure Scenarios and Edge Cases

| Case | Behaviour |
|---|---|
| Bone map names a missing joint or bone, or leaves the root unmapped | `retargetTake` fails naming it |
| Take never leaves its calibration pose | Dropped, reported by `md motion prepare` |
| Marker glitch | Dropped |
| Take shorter than one segment | No segments, no entries |
| Take prepared again | Its old entries are replaced |
| Feature or clip file missing, or clip length differs from the manifest | `md motion check` fails naming it |
| Segment with fewer than three captions, none by a person, or an unreviewed model caption | `md motion check` fails |
| Take split across sets, mirror missing, licence missing | `md motion check` fails |
| A pinned foot out of a straight leg's reach on a much taller body | IK clamps to reach; the foot leaves its pin and the drift shows in the check and the build report |
| Manifest made for other bones | `md motion prepare` refuses it |
| A clip only for showings, or still waiting for consent, in a release | `md build --release` fails naming it and its terms |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

The manifest and captions files are sorted by segment and rewritten whole; the split is a pure function of the names.

#### 10.2 Availability and Resiliency

`md motion prepare` carries on past a take that fails and reports each one.

#### 10.3 Performance

The CLI tests prepare, caption and check a 6 s take in well under a second. Timing on full databases, and on a Pi 5 or
Android device for playback, has not been measured.

#### 10.4 Scalability

Each take is processed alone; the dataset grows by appending files.

#### 10.5 Resource Footprint

About 680 bytes of features per frame (170 floats), 14 KB per second.

#### 10.6 Security and Privacy

Motion capture contains no personal data beyond the subject numbers in file names. Licences are recorded per segment so
that a model can list what it learned from.

### 11. Backward Compatibility and Migration

Specs without `clips` and GLBs without animations are unchanged. New files carry `formatVersion` 1.

### 12. Rollout and Rollback

Download a source, run `md motion prepare`, caption, and `md motion check`. Datasets live outside the repository.

### 13. Observability

#### 13.1 Metrics

`md motion check` prints segments and hours per set; the build report gives each clip's foot drift.

#### 13.2 Alarms

None; the check's exit code gates training.

#### 13.3 Logging

Every dropped take, failing take and dataset problem is a line on standard output or error.

### 14. Test Plan

Unit tests cover the readers, source parsing (every refusal), retargeting, cleanup, take preparation (cutting,
grounding, contacts, sliding feet, glitches, standing-only takes, short takes), fitting and foot slide on short and tall
bodies, features (width, heading invariance, round trip, npy bytes), captions and manifest, clip export, and the spec.
`CookedCharacterTest` checks E4 root motion, E5 footstep events and E9 levels of detail through the cook. CLI tests
write a synthetic BVH source and run every `md motion` command. Mutation checks (flipping a sign, dropping a step) were run on the main steps and each was caught.

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

JunkEngine `de2f011` (E4 root motion, E5 clip events, the stock cook); Anny model data; nlohmann/json; GoogleTest.

#### 15.2 Implementation Plan

Done: everything in §8. Remaining: write the 100STYLE and ACCAD bone maps and check the CMU map, each against a
downloaded take with `md motion bones`; prepare and caption the datasets; paraphrase captions with a language model and
review them.

### 16. Future Work

- Foot IK targets carried in clips through `junk.constraints`, so feet adapt to uneven ground at runtime (plan §6).
- Language-model paraphrases written into `captions.json` as `model` captions for review.
- A stronger answer for straight-legged contacts on much taller bodies (lowering the hips).

### 17. References

- MakersDozen plan, phase 3 (§5.5, §5.6, §6).
- `docs/design/character-pipeline.md`, `docs/design/ragdoll.md`, `data/motion/README.md`.
- CMU Graphics Lab Motion Capture Database, http://mocap.cs.cmu.edu/; 100STYLE (CC BY 4.0); ACCAD (CC BY 3.0).
