# Ragdoll and Pose Mixing (Phase 2) — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented; updated for engine changes E2, E3, E6, E10 and E11 | MakersDozen maintainers | 2026-12-17 | MakersDozen plan, phase 2 (§6); `character-pipeline.md`; `surface.md` |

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

Phases 0 and 1 build a dressed, skinned character. Phase 2 gives it a body that physics can push: `md build` fits a
ragdoll to each character's own shape and writes it into the glTF as components on the bone nodes, and two runtime
libraries let an application load that ragdoll and blend it into the pose a scene animator gives. Masked and additive
animation layers come from the engine's `Animator` (E2).

#### 1.1 Problem Statement

A character that only plays clips walks through obstacles and never reacts to a hit. The ragdoll has to match each
character's build (a heavy elder and a slight teenager must not share one), must cook with the stock `junk-cook`, and
must run inside a Pi 5's frame budget, which allows only a few simulated characters at once.

### 2. Glossary

| Term | Meaning |
|---|---|
| Part | One ragdoll body and the joint that ties it to its parent part. |
| Anchor | The rig node a part is attached to; the part moves with that node and drives it. |
| Animated mode | A part is a kinematic body moved to its animated place every step: it pushes others, nothing pushes it. |
| Powered mode | A part is a dynamic body whose joint motor pulls it to its animated angle; hits deflect it, then it recovers. |
| Limp mode | A part is a dynamic body with its motor off. |
| Weight | How far a node's shown pose moves from the animation (0) to its body (1). |
| Strength | A share from 0 to 1 of a part's motor torque. |
| Profile | Full (16 parts) or reduced (12 parts: hands and feet folded into forearms and shins). |

### 3. Background and Current Architecture

Phase 1 writes one GLB per character with a 66 to 104 node rig. JunkEngine's stock cook keeps `junk.components`
from node extras as component records (scalar, vector and text properties); `ComponentRegistry::instantiate` hands
them to registered types at load. The engine wraps Jolt in `Junk::Physics::PhysicsWorld` (bodies, fixed, point, hinge,
distance and motorised swing-twist constraints, contact events with approach speed, ray casts and overlaps) and
exposes the raw Jolt system through `Junk/Physics/Jolt.h`. `Junk::Animation` has rigs, poses, clips,
`worldTransforms` and `blendTransforms`; `SceneAnimator` samples clips and writes the scene directly, resetting
driven nodes to rest each update.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Requirement |
|---|---|
| FR-3 | Each character gets ragdoll data (shapes, masses, joint limits, motor strength) fitted to its own body, automatically. |
| FR-5 | At run time a character blends its animation with a ragdoll in the physics world: parts follow the animation, react to hits and recover, and the whole body falls when it loses its footing, then gets up. |
| FR-5a | Layered animation: a pose can take another pose on a subtree with a weight, and additive layers on top. |
| FR-5b | The ragdoll data cooks with the stock `junk-cook`; no engine change. |

#### 4.2 Non-Functional Requirements

| ID | Requirement | Target |
|---|---|---|
| NFR-1 | Physics share of a 60 fps frame on a Pi 5 | Under 2 ms with 2 to 4 powered ragdolls (estimate; unverified) |
| NFR-2 | Determinism of the build | The same spec and model give the same components |
| NFR-3 | No allocation per frame in the reaction loop after the first frames | Buffers are kept between frames |

#### 4.3 Out of Scope

Get-up clips (phase 4 generates clips), foot IK on uneven ground (the cooked two-bone IK covers it), the in-game
character creator, cloth and hair springs, a rendered playground.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- Characters face +Z with +Y up and are placed by a unit-scale world transform.
- An application steps physics at a fixed step, normally 1/60 s.
- Anny's rig names (`root`, `spine04`, `spine02`, `neck01`, `upperarm01.L`, `lowerarm01.L`, `wrist.L`,
  `upperleg01.L`, `lowerleg01.L`, `foot.L` and the right side) are present in every rig the build writes.

#### 5.2 Constraints

- No JunkEngine changes beyond the requested ones (plan §9). The engine builds Jolt with `ENABLE_OBJECT_STREAM` off,
  so Jolt's ragdoll files cannot be loaded; the ragdoll is built in code.
- Each part is one record per node. Components can hold arrays now (E8), but a record per node keeps each part with
  the bone it belongs to.
- The physics wrapper (E6, in JunkEngine 2cd2e32) has swing-twist joints with motors but no way to switch a body
  between kinematic and dynamic, no hinge motors and no mass balancing. So an animated part switches its motion
  type through the raw Jolt body interface, hinges are swing-twist joints with no swing, and `ActiveRagdoll` evens out
  the masses itself. The motion type switch is the only raw Jolt call left.
- Engine changes E2 (animation layers with bone masks and additive blending) and E3 (the `SceneAnimator` pose stage)
  landed in JunkEngine d21441a. Before them this phase carried a `PoseMix` library and a local pose round trip
  (`readLocalPose`, `writeLocalPose`); both are removed (§11).

#### 5.3 Open Questions

- Pi 5 timing of 2 to 4 powered ragdolls: measured only on an x86 development machine so far (§10.3).
- Whether to tighten limits by age continuously rather than with the elderly switch.

### 6. Design Tenets / Goals

1. Fit to the body, not to a template: shapes come from the character's own vertices.
2. Cook with stock tools: everything travels as components.
3. One owner per concern: fitting at build time, building and driving at run time, deciding in one controller.
4. The application keeps the frame: the libraries never step the world or write the scene unless asked.

### 7. Alternatives Considered

| Option | Why not chosen |
|---|---|
| Jolt `SkeletonMapper` between the rig and a ragdoll skeleton (plan §6.3) | Each part already has one anchor node, so mapping is a direct index lookup; the mapper would add a second skeleton and per-frame copies for nothing. |
| `Junk::Physics::Ragdoll::driveToPose` / `relax` (E6) | They drive or relax every joint with one motor; parts here have their own mode and strength, so `ActiveRagdoll` sets each joint's motor through `PhysicsWorld::setMotorTarget` and `stopMotor`. |
| Watching nearby bodies' velocities before the step | Contact events carry the approach speed (E11), which is what a hit is judged by; the watch was the stopgap until then. |
| A cook plugin writing a ragdoll chunk | Not needed: one record per node fits the component model; it stays the escape hatch (plan §3.3). |
| A rendered playground | A second renderer loop beside the engine viewer, and it cannot be run or checked here; the example is headless and the packs open in the engine's `viewer`. |

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    spec[("character spec: ragdoll profile, limits")] --> build["buildCharacter"]
    body["phase 1 body mesh and rig"] --> fit["fitRagdoll"]
    build --> fit --> comps["ragdollComponents"] --> glb["writeCharacterGlb"]
    glb --> cook[["junk-cook"]] --> pack[("character .junk")]
    pack --> reg["ComponentRegistry + registerRagdollComponents"]
    reg --> read["readRagdoll"]
    read --> active["ActiveRagdoll"]
    clip["Animator layers (E2)"] --> sa["SceneAnimator pose stage (E3)"]
    sa --> joined["AnimatedRagdoll"]
    joined --> ctrl["ReactionController"]
    active --> ctrl
    world[["PhysicsWorld (Jolt)"]] --> active
    joined --> sa --> scene[["SceneGraph"]]
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3c4,stroke:#b28704
    classDef existing fill:#eeeeee,stroke:#666666
    class fit,comps,read,active,joined new
    class build,glb,spec,ctrl modified
    class body,cook,pack,reg,world,scene,clip,sa existing
```

*Legend: green = new, yellow = modified, grey = unchanged.*

1. `md build` fits the parts to the body and writes `md.RagdollBody` and `md.RagdollJoint` on each anchor node.
2. The stock cook stores them as component records.
3. At load the application registers the two types, instantiates the pack and reads a `RagdollDescription`.
4. `ActiveRagdoll` builds the bodies and joints in the physics world from it; `ReactionController` decides each
   part's mode, strength and weight.
5. `AnimatedRagdoll` installs the `SceneAnimator`'s pose stage. Each frame: `beforeStep` → world step → `afterStep` →
   `SceneAnimator::update`, whose stage takes the clips' pose as the ragdoll's target and blends the bodies in before
   the constraints apply.

#### 8.2 Components

| Component | Location | Status |
|---|---|---|
| `fitRagdoll`, `ragdollComponents`, `enclosedVolume` | `tools/Physics` (`MakersDozen::ToolsPhysics`) | New |
| `buildCharacter`, build report (`ragdollBodies`, `mass`) | `tools/Build` | Modified |
| `RagdollProfile` doc | `tools/Character/CharacterSpec.h` | Modified |
| `checkTracking`, `trackingJson` | `tools/Physics` (`MakersDozen::ToolsTracking`, with `MD_BUILD_RUNTIME`) | New |
| `registerRagdollComponents`, `readRagdoll` | `runtime/Character` (`MakersDozen::Character`) | New |
| `readLocalPose`, `writeLocalPose` | `runtime/Character` | Removed (E3) |
| `ActiveRagdoll`, `ReactionController` | `runtime/Ragdoll` (`MakersDozen::Ragdoll`) | New; controller modified (`ragdoll()`) |
| `AnimatedRagdoll` | `runtime/Ragdoll` | New (E3) |
| `subtreeMask`, `blendMasked`, `applyAdditive` | `runtime/PoseMix` | Removed (E2) |
| `ragdoll-playground` | `examples/RagdollPlayground` | New; modified to pose through `SceneAnimator` |
| `MD_BUILD_RUNTIME`, `MD_BUILD_EXAMPLES` | top-level `CMakeLists.txt` | Modified |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

- `Physics::fitRagdoll(mesh, rig, profile, limits, age)` assigns each skinned vertex to the part of its strongest
  bone's nearest anchor ancestor. Capsules take their axis from the principal axis of the part's vertices, their
  length between the 2nd and 98th percentile along it, and their radius from the 90th percentile of distances from
  it. The pelvis and feet are boxes over the same percentiles on three axes. The total mass is the mesh's enclosed
  volume times 1010 kg/m³, shared out by de Leva's segment fractions; a reduced profile folds hand and foot shares into
  forearms and shins. Joints sit at the anchor and turn as far as the joints between the two anchor bones do together
  in `data/motion/joint_ranges.json` (`Character::JointRanges::limitBetween`): elbows and knees are hinges, the others
  swing-twist joints whose cone is centred on the middle of the range, so that a thigh swings further forwards than
  backwards. Elderly limits keep 75 % of each range. Motor torques are given for 75 kg and scale with the character's
  mass.

  The joints of the default body, in degrees. The cone's half angles are the bend and the lean to the side; its middle
  is given as the angle from the rest pose.

  | Joint | Bend | Lean | Twist | Middle |
  |---|---|---|---|---|
  | `lowerSpine`, `chest` | 32 | 22 | -20 to 20 | 8 |
  | `head` | 33 | 24 | -34 to 34 | 4 |
  | `upperArm` | 152 | 139 | -161 to 168 | 51 |
  | `hand` | 75 | 32 | -125 to 125 | 8 |
  | `thigh` | 77 | 41 | -72 to 72 | 49 |
  | `foot` | 49 | 30 | -39 to 39 | 14 |
  | `forearm` | hinge, -43 to 107 | | | |
  | `shin` | hinge, -10 to 135 | | | |

  A hinge's range runs from straight to fully bent, so it starts below zero where the rest pose is already bent.
- `Physics::ragdollComponents(ragdoll)` gives the node extras: `md.RagdollBody` (`name`, `parent`, empty on the root,
  `shape`, `center`, `rotation`, `radius`, `halfHeight`, `halfExtents`, `mass`) and `md.RagdollJoint` (`kind`, `axis`,
  `planeAxis`, `swingCenter`, cone half angles, twist or hinge range, `motorTorque`).
- `Character::readRagdoll(registry, rig, nodes)` gives parts in node order with parent part indices, refusing a rig
  with no bodies, a second root, a root below another body, an unknown or misplaced parent, a duplicate name, a
  non-root body without a joint, and a body with no mass or size.
- `Ragdoll::ActiveRagdoll::create(physics, description, rig, restPose, world, settings)` creates one dynamic body per
  part at its anchor's rest world place, on the ragdoll's collision layer, with masses evened out along the tree as
  Jolt's ragdoll `Stabilize` does (each child between 0.8 and 1.2 times its parent, keeping the total). Each joint is a
  swing-twist constraint at the anchor, with its two bodies kept from colliding; a hinge is one with both swing cones
  closed, turning only about its axis. A limp joint resists turning with a friction torque of 5 % of its motor torque.
  `drive(pose, world, seconds)` moves animated parts with `moveKinematic`, sets powered parts' motor targets to the
  animated rotation of part relative to parent, with the strength share of the motor torque, and steers a powered root
  by blending its velocity towards the animated one by strength. `blendPose(pose, world, weights)` moves each anchor
  its weight of the way to its body and writes the result back as local transforms; other nodes keep theirs.
  `motorLoad(part, seconds)` is the share of its torque a joint's motor gave in the last step.
- `Ragdoll::ReactionController` holds the state (animated, reacting, falling, fallen, getting up) and a weight per
  part. A new contact with another body that closes on the part at 1.5 m/s or more (the contact's approach speed) makes
  the part and its two nearest ancestors react: powered at 30 % strength with weight 0.7, recovering over 0.8 s. At
  6 m/s, with no ground within the root's rest height plus 0.35 m, or with a powered root tilted past 1 rad, every
  part goes limp. Once every part has stayed under 0.2 m/s for 0.6 s the character has fallen; `faceUp` and
  `restingPlace` tell how it lies and where to stand, and `getUp(seconds)` blends back to the animation.
- `Ragdoll::AnimatedRagdoll::create(animator, controller)` sets the animator's pose stage with the ragdoll's anchor
  nodes as driven nodes. The stage copies the pose the clips left (the animation target), takes the world transform
  the rig's root hangs from as the ragdoll's place, and calls the controller's `apply` on the pose in place.
  `beforeStep(seconds)` drives the ragdoll towards the target of the last pose; `afterStep(seconds)` forwards to the
  controller. The bodies follow the animation one update behind, as they did before. Masked and additive layers use
  `Junk::Animation::Animator::addLayer` with `makeBoneMask` and `makeAdditive`.

- `Physics::checkTracking(clip, skeleton, ragdoll, limits)` plays a fitted clip through an `ActiveRagdoll` at 60 steps
  a second and reports, per part, the largest angle between its joint and the clip's and how long its motor was at
  full torque, and which parts touched. The root is moved along the clip and every other part powered, because a
  powered root is steered by strength and lets the whole body slump. Motors spring at 20 Hz. There is no floor among
  the bodies, as a foot of one piece dips into it at every toe-off; what a clip asks of the floor is measured on the
  clip: the longest flight against that of a body thrown as high, feet turned against the pelvis, the centre of mass
  beyond the feet while the body stands still, and parts other than the feet under the floor. It flags and never edits.
  A hinge is compared by its bend alone. On 163 Rocketbox clips with their joints inside the ranges it flags 10, all of
  them energetic (runs, cheers, dances), mostly for a hand whose cone is narrower in its corners than the table's box.

Every threshold and default above is a starting value to tune in play.

##### 8.3.2 API Contracts

All factories return `nullptr` (or a `RagdollError` from `readRagdoll`, a `ToolError` from `fitRagdoll`) on bad
input. An `ActiveRagdoll` must be destroyed before its world, a `ReactionController` before its ragdoll, and an
`AnimatedRagdoll` (which owns the animator's single pose stage) before its animator and controller.
`ragdoll-playground <character.junk> [--frames <count>]` exits 0 after the scenario, 1 when the pack cannot be
loaded and 2 on a bad command line.

##### 8.3.3 Data Model

The two component types, one record each per anchor node, as in §8.3.1. The build report gains `ragdollBodies` and
`mass`.

##### 8.3.4 Flows

Per frame:

```mermaid
sequenceDiagram
    participant App
    participant Joined as AnimatedRagdoll
    participant Ctrl as ReactionController
    participant World as PhysicsWorld
    participant SA as SceneAnimator
    App->>Joined: beforeStep(dt)
    Joined->>Ctrl: beforeStep(last animated pose, place, dt)
    App->>World: step(dt)
    App->>Joined: afterStep(dt)
    App->>SA: update(scene, dt)
    SA->>Joined: pose stage (clips' pose, root parent)
    Joined->>Ctrl: apply(pose, place)
    SA->>SA: constraints, write driven nodes
```

The stage keeps a copy of the clips' pose before blending, so the ragdoll's output never feeds back into the next
frame's animation target. The anchor nodes are driven nodes, so they start each pose from the rest pose rather than
from what the last blend wrote.

##### 8.3.5 Integration Points

`md_add_characters` cooks the example characters with the stock cook: the lead cooks to 31 component records (16
bodies, 15 joints), the elder (reduced profile) to 23. The packs open in the engine's `viewer`.

##### 8.3.6 Configuration and Feature Gating

`MD_BUILD_RUNTIME` (on) builds the two runtime libraries; `MD_BUILD_EXAMPLES` (on when top level) builds the
playground and cooks its characters. The spec's `ragdoll.profile` and `ragdoll.limits` choose the profile and limits.

### 9. Failure Scenarios and Edge Cases

| Scenario | Behaviour |
|---|---|
| A part with too few vertices (under 8) | `fitRagdoll` fails naming the part. |
| A mesh that encloses no volume | `fitRagdoll` fails. |
| A pack without ragdoll components, or with broken ones | `readRagdoll` returns the error code and a message naming the node. |
| A world transform with scale | `ActiveRagdoll::create` returns `nullptr`. |
| A capsule with no length | Built as a sphere. |
| The world replaced while a ragdoll lives | Not allowed: destroy controller and ragdoll first. |
| A hit while falling or getting up | Ignored. |
| `getUp` when not fallen | Returns `false`. |
| Fast thin objects | Thrown props should use continuous collision (`BodyDesc::m_continuous`). |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

The build is deterministic; the runtime follows Jolt's determinism for the same inputs and step.

#### 10.2 Availability and Resiliency

N/A — libraries inside the application.

#### 10.3 Performance

On an x86 development machine the playground's busiest frame (step plus controller, one 16-part character) was
84 µs. With the pose going through the `SceneAnimator` and its stage, the busiest frame over three runs of each
example character was 61 to 216 µs on a shared cloud build machine, whose timings vary from run to run. Pi 5 and Android timing is unverified. Sleeping and demotion to animated mode when far away are the levers.

#### 10.4 Scalability

One controller per character; cost grows with powered parts.

#### 10.5 Resource Footprint

16 Jolt bodies and 15 constraints per character at most; per-frame buffers are kept between frames.

#### 10.6 Security and Privacy

No new concerns.

### 11. Backward Compatibility and Migration

Specs from phases 0 and 1 build unchanged and now carry ragdoll components. Packs cooked before phase 2 have none,
so `readRagdoll` refuses them.

With E2 and E3 in the engine, `MakersDozen::PoseMix` and `readLocalPose`/`writeLocalPose` are removed. An application
that used them plays layers on the `SceneAnimator`'s animator instead, and replaces its per-frame `apply` and
`writeLocalPose` with an `AnimatedRagdoll` and `SceneAnimator::update`. Nothing outside this repository used them.

With E6, E10 and E11 in the engine, the root body's `parent` is written as empty text, so packs cooked before then
read the same, and `ReactionController::Settings` no longer has `m_watchRadius`. Code that set it drops the line.

### 12. Rollout and Rollback

N/A — no users yet.

### 13. Observability

#### 13.1 Metrics

The build report gives the part count and total mass; the playground prints state changes and its busiest frame.

#### 13.2 Alarms

N/A.

#### 13.3 Logging

Runtime libraries report failures through return values only.

### 14. Test Plan

| Test | Checks |
|---|---|
| `RagdollFitTest` | Part counts per profile, anchors, parents, shapes enclosing their vertices, masses by segment share and total, joint ranges and the middle of their cones, elderly limits, hinge directions, motor scaling, refusals, components with the root's empty parent. |
| `ClipTrackingTest` | A slow walk followed; too fast a spin, a flight without a throw, crossed legs, a foot turned back, a body out of balance and one in the floor each flagged with the part and the time. |
| `CharacterBuilderTest` | Ragdoll components on the anchor nodes and report fields. |
| `RagdollComponentsTest`, `RagdollDescriptionTest` | Registration and property types, every refusal of `readRagdoll`. |
| `ActiveRagdollTest` | Bodies at anchors, total mass and evened-out masses, removal on destruction, kinematic following, a limp fall coming to rest, hinges turning only about their axis, swings limited around the middle of their cone, neighbouring parts never colliding, powered joints holding better than limp, limp friction, letting go when turned limp, the load of a motor that holds a limb up, turning towards a posed target, root steering, strength clamping, pose blending. |
| `ReactionControllerTest` | Standing still, a thrown ball's reaction, direction and recovery, a body moving away being no hit, speed thresholds, velocity transfer, falls from lost footing and toppling, settling and getting up, face up and down with the resting place. |
| `AnimatedRagdollTest` | No target before the first pose, animated parts following the entity the rig hangs from, a fallen body blended into the scene but not into the animated pose, the stage removed on destruction, refusal of a rig without the anchors. |
| `RagdollFromBuildTest` | A built character, with the root's empty parent, through the stock cook into a ragdoll that falls and rests on a floor. |

Each test was seen to fail with the behaviour it checks broken. Manual check: the playground on the lead and the
elder reacts to the light ball, falls from the heavy one, lands face up and gets up.

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | Version | Licence | Use |
|---|---|---|---|
| Jolt Physics | cf16769, through JunkEngine | MIT | Motion type switch; the rest through the wrapper |
| JunkEngine | de2f011 | AGPL-3.0 | Physics wrapper (swing-twist joints, motors, contact approach speed), animation (layers, pose stage), components, cook |

#### 15.2 Implementation Plan

Done in one change.

### 16. Future Work

Switching a body between kinematic and dynamic, hinge motors and mass balancing in the physics wrapper, to drop the last raw Jolt call; get-up clips from phase 4; continuous age-based limits;
measuring the physics budget on a Pi 5; a rendered playground once the engine viewer can host app code.

### 17. References

- Jolt Physics ragdoll: `Jolt/Physics/Ragdoll/Ragdoll.h`
- de Leva, P. (1996). Adjustments to Zatsiorsky-Seluyanov's segment inertia parameters. J. Biomechanics 29(9).
- `character-pipeline.md`, `surface.md`, the MakersDozen plan §6 and §9
