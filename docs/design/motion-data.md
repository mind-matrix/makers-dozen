# Motion Data (Phase 3) — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented; run on the CMU captures `dm_control` fitted and on Rocketbox | MakersDozen maintainers | 2026-12-25 | MakersDozen plan, phase 3 (§5.5, §5.6, §6); `character-pipeline.md`; `ragdoll.md` |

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
| Take | One recording in a source: a BVH or FBX file, or an AMC file with its subject's ASF skeleton. |
| Terms | What a source allows: `release`, `pending` (try, but do not release) or `demo` (show, never train on). |
| Digest | The facts of a segment read off its motion: gait, distance, turns, arms, jumps, posture. |
| Bone map | The source joint that drives each canonical bone, and the bone it aims at to line the rest poses up. |
| Canonical skeleton | The 25 bones of the light rig plus two toe bones, on Anny's default body (every phenotype value 0.5). |
| Clip | Motion on the canonical skeleton in glTF axes and metres: a root path, one rotation per bone per frame, contacts. |
| Contact | One of four foot points (left heel, left toe, right heel, right toe) touching the ground in a frame. |
| Segment | A 2 to 10 second piece of a cleaned take, the unit the dataset stores, captions and splits. |
| Fitted clip | A clip carried onto one character's own skeleton, with pinned feet. |
| Foot drift | The farthest a pinned foot point moves across the ground during one contact. The heel's point is the ankle, which also moves when a foot rolls over its toe without sliding. |

### 3. Background and Current Architecture

Phase 0 reads Anny's skeleton and writes characters with the stock `junk-cook`; phase 2 added ragdolls blended through
the `SceneAnimator` pose stage (E3). JunkEngine `d21441a` adds root motion (E4): an `Animator` can take a node's planar
translation and yaw out of a clip and hand them to the application with `consumeRootMotion()`, turned to the
character's heading. The engine also has `junk.constraints` (two-bone IK among them). Nothing in MakersDozen read
motion capture before this phase.

### 4. Requirements

#### 4.1 Functional Requirements

- FR-1: Read CMU ASF/AMC, BVH (100STYLE, ACCAD) and FBX (Rocketbox) takes.
- FR-2: Retarget each take onto the canonical skeleton through a per-source bone map, in glTF axes and metres.
- FR-3: Clean each take: cut calibration poses and what the source file leaves out, part it at glitches, stand it on the
  ground, bring joints inside their ranges, label foot contacts, and refuse a take whose feet point backwards.
- FR-4: Resample to 30 fps and cut 2 to 10 second segments, keeping a whole take of a second or more; add each segment's
  mirror image.
- FR-5: Write per-frame features, a captions file, and a manifest that records each segment's source, take, licence,
  attribution, split and caption authors.
- FR-6: Require at least three captions per segment, each approved by a person or another wording of one that is; mirror
  captions swap left and right.
- FR-7: Split 80/15/5 by source take, or by performer where a source keeps them apart, so neither straddles two sets.
- FR-8: Fit clips listed in a character spec onto the character, pinning feet, and write them as glTF animations whose
  root translation plays as engine root motion.
- FR-9: Check that a dataset is fit to train on, including foot drift on the shortest and the tallest body.
- FR-10: Write what each segment's body does and which captions it contradicts, and account for every hour read.

#### 4.2 Non-Functional Requirements

- NFR-1: The phase gate: no visible foot skating on short and tall bodies; drift above 1 cm fails `md motion check`.
- NFR-2: Re-running `md motion prepare` on a take gives the same files and replaces that take's old entries.
- NFR-3: Training stays in Python; the C++ tools write plain formats Python reads directly (`.npy`, JSON).
- NFR-4: No takes, prepared datasets or features are committed. The character creator's clips
  (`data/creator/motion.mdca`) are made from CMU captures and ship with it.

#### 4.3 Out of Scope

Training the model (`training/motion_model`) and making clips with it (`text-to-motion.md`); paraphrasing captions with
a language model (the captions file records model-written captions, but nothing here calls a model); foot IK targets in
clips through `junk.constraints` for uneven ground; morph targets (E1), which phase 3 does not use; ragdoll changes,
covered in `ragdoll.md`.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- Every source joint's rest orientation is the identity (true of BVH and of ASF once its `axis` frames are applied).
- A take starts and ends in a calibration pose close to the source's rest pose; a take that never leaves it is not
  motion.
- The actor stands on flat ground at some height; the 5th percentile of the lowest foot point is that ground.

#### 5.2 Constraints

- CMU's terms allow any use, also inside products, but forbid reselling the data, even converted.
- 100STYLE is CC BY 4.0 and ACCAD CC BY 3.0; ACCAD must come from ACCAD itself, not from AMASS's non-commercial copies.
- The dataset's bones are fixed by the canonical skeleton; a manifest made for other bones is refused.

#### 5.3 Open Questions

- The bone map for CMU's own ASF files (`cmu.source.json`) is written from the joint names CMU publishes and has not
  been run on one of them. The one for the captures `dm_control` fitted to one body is checked on all 836.
- ACCAD and SAM have no source file until one of their files can be read.
- Whether a straight-legged contact on a much taller body needs more than the reach clamp (§9).
- What the 1 cm limit on foot drift should measure. `md motion check` refuses 3,170 of the 5,738 segments made from the
  CMU and Rocketbox captures, with a median drift of 2.2 cm. It follows the ankle, which moves while a foot rolls over
  its toe without sliding, so the limit may have to follow the toe there.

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
| 24 joints (152 values, the plan's estimate) | Smaller | Drops the two toe bones and the three spine bones the light rig has | Rejected: we keep the light rig's 25 bones and the toes |

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    src[("source.json: licence, axes, bone map")] --> read["readBvh / readFbx / readAsfAmc"]
    take[("take: .bvh, .fbx or .asf + .amc")] --> read
    read --> ret["retargetTake"] --> prep["prepareTake: cut, resample, ground, limits, contacts, segment, mirror"]
    prep --> clips[("clips/*.clip.json")]
    prep --> feat["worldFeatures + writeNpy"] --> npy[("features/*.npy")]
    prep --> man[("manifest.json + captions.json")]
    clips --> digest["clipDigest"] --> facts[("digest.json")]
    facts --> caps["captions, approved by a person"] --> man
    man --> check["md motion check: manifestProblems, fit short and tall"]
    clips --> spec["character spec: clips"] --> build["buildCharacter: fitClip, measureFootSlide"]
    build --> glb["reduceKeys + writeCharacterGlb"] --> cook[["junk-cook"]]
    cook --> anim[["Animator root motion (E4)"]]
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3c4,stroke:#b28704
    classDef existing fill:#eeeeee,stroke:#666666
    class read,ret,prep,clips,feat,npy,man,check,caps,digest,facts,src,take new
    class spec,build,glb modified
    class cook,anim existing
```

*Legend: green = new, yellow = modified, grey = unchanged.*

1. `md motion bones` lists a take's joints so that a person can write the source's bone map.
2. `md motion prepare` reads each take, retargets it and cleans it into segments and their mirrors, writes a clip and
   a feature file per segment, replaces the take's manifest entries, and lists new segments in `captions.json`.
3. `md motion digest` writes what each segment's body does (`digest.json`), and which of its captions say otherwise.
4. Captions come from people, or from `training/motion_model/captions.py`, which drafts them from the digest and from a
   file of phrases for the source's takes (`data/motion/captions`). A person approves the drafts or the phrases.
5. `md motion captions` copies them into the manifest, mirrored for mirror segments.
6. `md motion check` reports every problem and fails the dataset until there are none.
7. A character spec lists clip files under `clips`; `md build` fits each onto the character and writes it as an
   animation; the engine plays its root path as root motion.

#### 8.2 Components

| Component | Location | Status |
|---|---|---|
| `readBvh`, `readFbx` (on ufbx), `readAsfAmc`, `MotionTake` | `tools/Motion` (`MakersDozen::ToolsMotion`) | New |
| `MotionSource`, `parseMotionSource` | `tools/Motion` | New |
| `retargetTake` | `tools/Motion` | New |
| `MotionClip`, `canonicalSkeleton`, `resampleClip`, `mirrorClip`, clip JSON | `tools/Motion` | New |
| `trimmedRange`, `findGlitches`, `levelGround`, `findFootContacts`, `backwardFeet`, `segmentClip` | `tools/Motion` (`Cleanup`) | New |
| `prepareTake` | `tools/Motion` (`TakePreparation`) | New |
| `fitClip`, `measureFootSlide` | `tools/Motion` (`ClipFitting`) | New |
| `worldFeatures`, `clipFromWorldFeatures`, `writeNpy` | `tools/Motion` (`MotionFeatures`) | New |
| `clipDigest`, `captionDisagreements` | `tools/Motion` (`MotionDigest`) | New |
| `splitForTake`, captions, manifest, `hoursAudit` | `tools/Motion` (`MotionDataset`) | New |
| `toCharacterAnimation` | `tools/Motion` (`ClipExport`) | New |
| `reduceKeys` | `tools/Motion` (`KeyReduction`) | New |
| `findLoop`, `closeLoop` | `tools/Motion` (`ClipLoop`) | New |
| `canonicalLimits`, `limitJoints` | `tools/Motion` (`ClipLimits`) | New |
| `CharacterAnimation`, animation writing | `tools/Gltf` | Modified |
| `CharacterSpec::m_clips`, schema `clips` | `tools/Character`, `schema/` | Modified |
| `buildCharacter` clip fitting, report `clips` | `tools/Build` | Modified |
| `md motion bones | prepare | captions | digest | check | check-physics` | `tools/Cli` | New |
| `sources/{cmu,cmu-dm-control,rocketbox}.source.json`, `captions/*.phrases.json` | `data/motion` | New |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

All functions return `ToolResult<T>` and name what is wrong in a failure. The main entry points:

```cpp
ToolResult<MotionTake> readBvh(std::string_view text);
ToolResult<MotionTake> readFbx(std::span<const std::byte> bytes);
ToolResult<MotionTake> readAsfAmc(std::string_view asf, std::string_view amc, double frameSeconds);
ToolResult<MotionSource> parseMotionSource(std::string_view text);
ToolResult<ClipSkeleton> canonicalSkeleton(const Character::AnnyModel& model);
ToolResult<MotionClip> retargetTake(const MotionTake&, const MotionSource&, const ClipSkeleton&, std::string_view take);
ToolResult<PreparedTake> prepareTake(const MotionTake&, const MotionSource&, const ClipSkeleton&, std::string_view take,
                                     const PreparationOptions& = {});
ToolResult<FittedClip> fitClip(const MotionClip&, const Character::Skeleton&, const FitOptions& = {});
FootSlide measureFootSlide(const FittedClip&, const Character::Skeleton&);
MotionFeatures worldFeatures(const MotionClip&);
std::vector<std::byte> writeNpy(const MotionFeatures&);
DatasetSplit splitForTake(std::string_view source, std::string_view take) noexcept;
std::vector<std::string> attachCaptions(DatasetManifest&, const std::vector<SegmentCaptions>&);
std::vector<std::string> manifestProblems(const DatasetManifest&);
CharacterAnimation toCharacterAnimation(const FittedClip&);
CharacterAnimation reduceKeys(const FittedClip&, const Character::Skeleton&, const KeyBounds& = {});
```

##### 8.3.2 API Contracts

```
md motion bones <take.bvh | take.fbx | subject.asf>
md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>]
                  [--longest <seconds>] <takes>...
md motion captions --dataset <dir>
md motion digest --dataset <dir>
md motion check --anny <model.mdanny> --dataset <dir>
md motion check-physics --anny <model.mdanny> --spec <spec.character.json> [--report <file.json>] <clip.json>...
```

Exit codes follow `md build`: 0 on success, 1 when a take or check failed, 2 for a malformed command line. For AMC takes
the skeleton is `--asf`, or `<subject>.asf` beside the take, the subject being the file name up to its first `_`.
Segments are named `<source>/<take>_<index>`, mirrors `<segment>_mirror`. `check-physics` plays clips, fitted to a
character, through its ragdoll (`checkTracking`, `ragdoll.md`) and fails when it flags one.

##### 8.3.3 Data Model

**Source** (`data/motion/sources/<id>.source.json`, `formatVersion` 2): `id`, `name`, `licence`, `attribution`, `url`,
`terms` (`release`, `pending` or `demo`), `format` (`bvh`, `fbx` or `asf-amc`), `frameSeconds` (required for ASF/AMC),
`metresPerUnit`, `up` and `forward` (`+x`, `-z` and so on), and `bones`: canonical bone → source joint, or `{"source",
"aim", "rest"}`. What it says of the takes, by name or by a pattern with `*`: `cuts` (the frames to keep), `excluded`
(with the reason), `actions` (what is done in them, for the account of hours) and `loops` (one pass of a loop, played on
end). `calibrated` tells whether takes start in a calibration pose, `restTake` names the take that gives the rest pose
where files have none, `nameFolders` how many folders belong to a take's name, and `performerEnds` and `styleEnds` where
in it the performer and the style end.

**Dataset directory:**

| Path | Contents |
|---|---|
| `manifest.json` | `formatVersion` 2, `frameSeconds` (1/30), `featureLayout` (2), `featureWidth` (252), `bones` (feature order); `sources` with their licence, credit and terms; `takes` with the seconds read and lost, by reason; per segment: `segment`, `clip`, `features`, `source`, `take`, `performer`, `style`, `licence`, `attribution`, `split`, `mirrorOf`, `frames`, `captions` |
| `captions.json` | `formatVersion` 2, `segments`: name → `[{text, author, by, reviewed, rewrites}]`, the author being `person`, `model` or `template`; mirrors are not listed |
| `digest.json` | Per segment: its facts, the part of its feet that point backwards, and `disagreements`: caption → what the body does otherwise |
| `clips/<source>/<take>_<index>.clip.json` | The clip: skeleton, root path, rotations as quaternions (x, y, z, w), contacts, provenance (with `terms`: `release`, `pending` or `demo` where its source says so), `loops` |
| `features/<source>/<take>_<index>.npy` | NumPy v1.0, `<f4`, shape (frames, 252) |

**Features**, layout 2, per frame at 30 fps, in metres and in the world's axes, the clip starting above the origin:

| Index | Values |
|---|---|
| 0–2 | The root's smoothed x, its height, its smoothed z |
| 3–4 | Cosine and sine of the root's heading, positive to the left |
| 5–85 | The place of each of the 27 bones, x and z from the smoothed root |
| 86–247 | Each bone's world rotation as 6D: the first two columns of its matrix |
| 248–251 | Contacts: left heel, left toe, right heel, right toe (0 or 1) |

The heading holds its last value while the pelvis lies flat. `clipFromWorldFeatures` rebuilds the clip from the root's
numbers and the rotations, by Gram-Schmidt. Layout 1
(`clipFeatures`, 170 values from the root's heading) is no longer written to datasets.

**Split:** FNV-1a of `<source>/<take>`, or of `<source>/<performer>`, modulo 100: below 80 training, below 95
validation, else test. A take's segments and mirrors always share a set, and the split never changes as the dataset
grows.

**Character spec:** `clips`, an array of unique clip paths relative to the spec. The build report lists each clip's
source, take, licence, attribution, frames, seconds and foot drift; the GLB's animation extras (`md.motion`) carry the
provenance, contacts and whether the clip loops, and `junk.events` carries the footsteps. `md build --release` (and
`md_add_characters(... RELEASE)`) refuses clips whose terms are `pending` or `demo`.

##### 8.3.4 Flows

`prepareTake` runs, in order, with these starting values (`PreparationOptions`):

1. Retarget: each bone takes its source joint's world rotation in glTF axes, turned so that it points at its aim the way
   the source joint points at the aim's joint. A bone that ends a limb, such as a hand, has no aim and gets the turn of
   the limb it goes on from; the root path is scaled by the ratio of the hip heights.
2. Cut: the frames the source file keeps, or, in a calibrated source, all but the calibration: frames at either end
   whose largest bone angle from the rest pose is under 0.35 rad, and 0.5 s inside them. The largest angle, not the
   mean, keeps a take where only an arm moves.
3. Glitch: where a joint turns faster than 30 rad/s or the root moves faster than 12 m/s, the take is parted and 0.25 s
   on either side left out.
4. Resample to 30 fps (rotations along the shorter arc, positions linearly). A take that is one pass of a loop is played
   on end for 6 s.
5. Refuse a take of which more than a tenth of the feet point backwards, a sign of a wrong bone map or a broken capture.
6. Limits: turn joints that are out of their ranges back (`limitJoints`).
7. Ground: move the clip so that the 5th percentile of the lowest foot point's height above rest sits on y = 0.
8. Contacts: a heel within 0.07 m or toe within 0.06 m of the ground, moving slower than 0.35 m/s, for at least 2
   frames.
9. Segment: cut at the quietest frames into 2 to 10 s pieces; a take of 1 s or more that is too short stays whole.
10. Mirror each segment across the body's middle: `.L` and `.R` bones swap, measured from rest; left and right contacts
   swap.

`fitClip` turns each bone from the character's own rest as much as the canonical bone turns from canonical rest, scales
the root path by the hip height ratio, and with pinned feet keeps each foot in one place from landing until it lifts,
bending hip and knee by two-bone IK, with pins fading over 2 frames. A flat foot keeps its mean direction; a foot that
rolls stands still on the lower of its heel and toe, so its ankle then moves over the toe without the foot sliding. A
clip that loops (`loops`) is fitted as three of its passes in a row, so that a foot that stands across the seam is
pinned at one place on both sides of it, and `measureFootSlide` counts such a contact as one.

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
| Marker glitch | The take is parted there |
| Take shorter than a second | No segments, no entries |
| Feet that point backwards | Dropped, reported by `md motion prepare` |
| A take that repeats another one's motion | Left out by the source file, so that no motion is in two sets |
| Take prepared again | Its old entries are replaced |
| Feature or clip file missing, or clip length differs from the manifest | `md motion check` fails naming it |
| Segment with fewer than three captions, or one that nobody approved and that rewrites none that is | `md motion check` fails |
| A caption that contradicts what the body does | Listed in `digest.json`, dropped by `captions.py --drop` |
| A source for demonstrations only in a dataset | `md motion check` and training refuse it |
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

About 1 KB of features per frame (252 floats), 30 KB per second.

#### 10.6 Security and Privacy

Motion capture contains no personal data beyond the subject numbers in file names. Licences are recorded per segment so
that a model can list what it learned from.

### 11. Backward Compatibility and Migration

Specs without `clips` and GLBs without animations are unchanged. Source, manifest and captions files of `formatVersion`
1 are refused with what to do: prepare the takes again.

### 12. Rollout and Rollback

Download a source, run `md motion prepare`, caption, and `md motion check`. Datasets live outside the repository.

### 13. Observability

#### 13.1 Metrics

`md motion prepare` and `md motion check` print the hours read, kept and lost, by source, reason and action. The build
report gives each clip's foot drift.

#### 13.2 Alarms

None; the check's exit code gates training.

#### 13.3 Logging

Every dropped take, failing take and dataset problem is a line on standard output or error.

### 14. Test Plan

Unit tests cover the readers, source parsing (every refusal), retargeting, cleanup, take preparation (cutting,
grounding, contacts, sliding feet, glitches, standing-only takes, short takes), fitting and foot slide on short and tall
bodies, features (width, heading invariance, round trip, npy bytes), captions and manifest, clip export, and the spec.
`CookedCharacterTest` checks E4 root motion, E5 footstep events and E9 levels of detail through the cook. CLI tests
write a synthetic BVH source and run every `md motion` command. Mutation checks (flipping a sign, dropping a step) were
run on the main steps and each was caught.

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

JunkEngine `de2f011` (E4 root motion, E5 clip events, the stock cook); Anny model data; nlohmann/json; GoogleTest.

#### 15.2 Implementation Plan

Done: everything in §8; the CMU captures `dm_control` fitted (3.33 h read, 3.18 h kept) and Rocketbox (2.04 h read, 1.31
h kept, takes with props being left out) are prepared, with drafted captions. Remaining: a person's review of the
captions; source files for ACCAD and SAM and a check of the one for CMU's own files, each against a downloaded
take with `md motion bones`.

### 16. Future Work

- Foot IK targets carried in clips through `junk.constraints`, so feet adapt to uneven ground at runtime (plan §6).
- A stronger answer for straight-legged contacts on much taller bodies (lowering the hips).

### 17. References

- MakersDozen plan, phase 3 (§5.5, §5.6, §6).
- `docs/design/character-pipeline.md`, `docs/design/ragdoll.md`, `data/motion/README.md`.
- CMU Graphics Lab Motion Capture Database, http://mocap.cs.cmu.edu/; 100STYLE (CC BY 4.0); ACCAD (CC BY 3.0).
