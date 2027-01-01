# Motion Matching — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| Implemented | MakersDozen maintainers | 2026-12-31 | `character-creator.md`; `vehicle-creator.md`; `motion-data.md` |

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

The character creator plays nine clips on the spot. A game needs more: a character that goes where a player steers it,
starts, turns and stops like a person, gets over what is in its way, and uses what it finds. Clips joined by hand need a
graph of states that grows with every one of them, and they look stiff where two of them meet.

This design adds motion matching: recorded motion is searched, many times a second, for the moment that goes on best
from what the character does now along the way that the player wants. What the character touches is met by bending an
action so that hands and feet land on it. JunkEngine gets the search and the blending, which know nothing of people;
`MakersDozen::Roaming` makes a character of it that a player steers through a physics world; and the character creator
gets a test ground to try it on.

#### 1.1 Problem Statement

Characters made by the creator cannot be steered. They need natural motion in every direction and speed, over obstacles
of any size, with things, weapons and vehicles, on hardware as small as a Raspberry Pi 5.

### 2. Glossary

| Term | Definition |
|---|---|
| Motion matching | Choosing, again and again, the recorded frame that fits the present pose and the wanted path best, and playing on from there |
| Features | The numbers frames are compared by: places and speeds of the feet, the speed of the hips, and the path ahead |
| Stretch | Recorded motion without a cut that is searched |
| Loop | A stretch whose last frame leads back to its first one, such as one stride |
| Action | Recorded or posed motion that is played from start to end: a leap, a vault, a climb |
| Path warp | Bending the way of an action so that it leaves the ground and lands where the obstacle asks for it |
| Inertial blend | Carrying over what the pose lacks to the one before and letting it fade, in place of playing two clips at once |
| Leg length | How far the hips are from the ankles; the unit of all lengths and speeds in the data |

### 3. Background and Current Architecture

`Creator::Animator` plays clips on any body with JunkEngine's player, plants the feet, reaches with the hands, keeps
arms out of the trunk and joints in their ranges (`character-creator.md` §8). `CharacterPlace` puts a character anywhere
in the world. `Driving::Course` puts up obstacles in a `Junk::Physics::PhysicsWorld`, and `Vehicles::Showroom` draws a
place outdoors around it. JunkEngine has a character controller, ray and shape casts, and rebindable input.

What is missing: motion that covers more than walking and running straight ahead, a way to choose from it, and a way to
bend it to what the character meets.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Priority | Requirement | Stage | Source |
|---|---|---|---|---|
| FR-1 | P0 | As a player, I steer the character I made with a touch screen, a keyboard or a gamepad: it stands, walks, runs, crouches, turns and goes sideways and backwards | 1 | User request |
| FR-2 | P0 | It jumps over, vaults, climbs onto and steps up what is in its way, whatever its size and the obstacle's | 1 | User request |
| FR-3 | P0 | As a player, I start this with a Test button in a tab named Show, which has the options for quality too | 1 | User request |
| FR-4 | P0 | It picks up a weapon drawn at random and shoots at painted targets with it | 2 | User request |
| FR-5 | P0 | It gets into a vehicle drawn at random, one of the vehicle creator's, drives it and gets out | 3 | User request |
| FR-6 | P1 | Walks fit the person; falls turn into a ragdoll that gets up; head and eyes follow what matters; crates and benches can be sat on | 4 | Maintainers |
| FR-7 | P1 | As a developer, I add clips and actions of my own | 4 | User request |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Frame time | Steering one character, choosing its motion and working out its pose | At most 1 ms on a server processor's core; measured in §10.2 |
| NFR-2 | Network | First visit of the character creator | At most 20 MB; the motion comes only when the test is started |
| NFR-3 | Memory | Graphics memory in the lowest tier, on the test ground too | At most 200 MB |
| NFR-4 | Naturalness | Feet that carry weight | They stand still in the world |
| NFR-5 | Licensing | Motion in released builds | Free to use in products that are sold |

#### 4.3 Out of Scope

- Swimming. Whoever falls into a lake is put back on its shore.
- Crowds: every character is steered on its own.
- Motion made by a neural network while the game runs (§7.1).

### 5. Assumptions, Constraints, and Open Questions

- Lengths in units of the leg make motion fit bodies from 1.45 m to 2.05 m; arms and trunks are assumed to grow alike.
- Obstacles are bodies of the physics world. How high and deep they are is found by casting shapes at them, so games
  need not mark them.

| # | Question | Affects | Owner | Status |
|---|---|---|---|---|
| Q1 | May the recordings of cyclists (https://zenodo.org/records/10668611) be used in released builds? | Nothing yet: riders are worked out from the vehicle (§8.8) | Maintainers | Open: the licence is to be confirmed on the record's page |
| Q2 | Is getting in and out natural enough as it is worked out, or are clips from a motion model needed? | Stage 3 | Maintainers | Open until players have seen it |
| Q3 | How fast is it on a phone and on a Raspberry Pi 5? | NFR-1 | Maintainers | TBD: no device at hand |

### 6. Design Tenets / Goals

1. Whatever looks most like one person wins: recorded motion, or motion that a network made ahead of time. Motion posed
   by hand comes last.
2. The world decides where hands and feet go, the recording how they get there.
3. What the engine gets knows nothing of people: rigs, stretches, paths and contacts.
4. Bake what can be baked: loops, mirrors, contacts and muscles are worked out ahead of time.

### 7. Alternatives Considered

#### 7.1 How motion is chosen

| Option | For | Against |
|---|---|---|
| **A search over features (recommended, chosen)** | Small and well known; looks as good as its data; new data works at once; 5 MB of data | Memory grows with the data |
| Learned motion matching: networks in place of the data | Memory hardly grows with the data | Looks no better; has to be trained again after every change; actions need exact moments, which a network blurs. Worth another look above roughly 100 MB of motion |
| A graph of clips and blends | Full control | Every new clip needs its transitions; starts, stops and turns look stiff |
| Unreal's, Unity's or O3DE's solution | Ready made | Tied to their engines |

#### 7.2 Where obstacles are met

| Option | For | Against |
|---|---|---|
| **Actions chosen by the obstacle's height and depth and bent to it (chosen)** | Few recordings cover every height; hands land on edges | A bent path can look forced, so how far it is bent counts when an action is chosen |
| Obstacles as features of the search | No separate actions | Needs recordings around obstacles of every size |

#### 7.3 Sources of motion

| Source | Licence | Use |
|---|---|---|
| 100STYLE | CC BY 4.0 | Sideways, backwards, crouched and standing; ways of walking for stage 4 |
| CMU | Products yes, resale of the data no | Jumps, rolls, getting up |
| MotionBricks, a network of NVIDIA's | NVIDIA Open Model Agreement, which claims no ownership of what the network makes | **Strides, starts, stops, turns, and every way over or onto an obstacle (chosen)** |
| Leaps bent into vaults, and a climb posed by hand | As this repository | None any more: both looked forced |
| BONES-SEED, Bandai Namco, LAFAN1, Unreal's samples | Not free to use in released builds, or not confirmed | None |

### 8. Proposed Solution

#### 8.1 Overview

```mermaid
flowchart LR
    subgraph ahead["Ahead of time"]
        takes[("100STYLE, CMU")] --> roaming["roaming.py"]
        network["training/motion_bricks"] --> made[("generated.mdca")] --> parts["generated_parts.py"]
        parts --> exporter["export_roaming.py"]
        rising["rising.py"] --> exporter
        roaming --> exporter --> file[("roaming.mdca")]
        own[("A developer's glTF")] --> kit["creator_kit.py roaming"] --> file
    end
    subgraph engine["Junk::Animation (new)"]
        database["MotionDatabase"] --> matcher["MotionMatcher"]
        forecast["PathForecast"] --> matcher
        matcher --> blend["InertialBlend"]
        warp["PathWarp"]
        lock["ContactLock"]
    end
    subgraph roam["MakersDozen::Roaming (new)"]
        input["RoamerInput"] --> roamer["Roamer"]
        obstacle["ObstacleAhead"] --> roamer
        body["GlidingBody"] --> roamer
        floor["PhysicsFloor"] --> roamer
        camera["FollowCamera"]
    end
    file --> motion["RoamingMotion"] --> database
    roamer --> forecast
    roamer --> warp
    blend --> animator["Creator::Animator (modified)"]
    roamer -- SteeredMotionInterface --> animator
    lock --> animator
    animator --> model["CharacterModel (unchanged)"]
    test["TestGround (new)"] --> roamer
```

*From recordings to a character that is steered.*

1. The exporters turn takes into frames seen from a character that goes along on the ground, and write them to one file.
2. `RoamingMotion` reads it into a `MotionDatabase`, which works out the features of every frame, as recorded and
   mirrored.
3. `RoamerInput` turns keys, sticks and touches into a wish; `Roamer` turns the wish into steering or, with an obstacle
   ahead and the jump pressed, into an action bent by a `PathWarp`. The steering moves the `GlidingBody`, and the motion
   follows it.
4. `MotionMatcher` finds the frame to go on from, and `InertialBlend` hides the change.
5. `Creator::Animator` takes the pose in place of a clip, keeps the feet where they stand, puts the hands on what is
   grasped, and does for the rest of the body what it does for clips.

#### 8.2 Component Changes

| Component | Change | Where | Responsibility |
|---|---|---|---|
| `MotionDatabase`, `MotionMatcher` | New | JunkEngine, `Animation` | Recorded motion by frames and features; the search, its rhythm and the actions |
| `PathForecast`, `PathWarp` | New | JunkEngine, `Animation` | The path that steering leads to; a recorded path bent through anchors |
| `InertialBlend`, `ContactLock` | New | JunkEngine, `Animation` | Changes without jumps; parts that stay where they stand |
| Gamepads in browsers | New | JunkEngine, `Platform` | The same events as on other platforms |
| `RoamingMotion`, `Roamer`, `GlidingBody`, `Bearing`, `ObstacleAhead`, `PhysicsFloor`, `RoamerInput`, `FollowCamera` | New | `runtime/Roaming` | A character on foot that a player steers |
| `SteeredMotionInterface` | New | `runtime/Creator` | What moves a body in place of a clip, and where its hands and feet are held |
| `Animator` | Modified | `runtime/Creator` | `steer`, feet on the floor under them, hands of a steered motion |
| `Course` | Modified | `runtime/Driving` | Hurdle, wall, platform, block, stairs and bench |
| `DriverPlace` | New | `runtime/Vehicles` | Where the driver of a vehicle sits, what its hands and feet hold, and how one gets in |
| `Rider`, `RiderFigure`, `Mount` | New | `runtime/Riding` | A character that gets into a vehicle, drives it and gets out |
| `HumanRagdoll`, `Tumbler` | New | `runtime/Tumbling` | A character that falls by physics, and is brought to a motion that gets it up |
| `TestGround`, `WeaponPlay`, `VehiclePlay`, `SeatPlay`, `FallPlay`, `MotionGuides`, `GroundPlan`, `TestCamera` | New | `examples/CharacterCreator/src` | The place, what stands on it, and what the character does there |
| `Player` | New | `examples/CharacterGame/src` | A steered character in as little code as it takes, to copy from |
| `roaming.py`, `generated.py`, `generated_parts.py`, `rising.py`, `export_roaming.py` | New | `training/creator_export` | The data |
| `make_takes.py` and what it uses | New | `training/motion_bricks` | Makes takes with the network, for `generated.mdca` |
| `own_roaming.py` | New | `training/creator_export` | Adds a developer's animations to the data |
| `roamed.py`, `roaming_file.py` | New | `training/creator_export` | What both share: motion as seen along the way, and the file |

#### 8.3 Data

`roaming.mdca` holds 19,068 frames at 30 a second: 10.6 minutes in 143 stretches. Of each frame it has the turns of the
joints that turn, where the hips and ankles are, how fast the character goes on and turns, and how hard each muscle
works, in units of the leg length. Each stretch has a name. Each of the 60 actions has the frames where it leaves the
ground, lands and stands again, how high its soles get, how high the obstacle was that it was made at, how deep one may
be, how far in front of it the character left the ground, and when and where a hand is on it.

Walking, running, every way to start, stop and turn, and every way over or onto an obstacle come from 121 takes in
`data/motion/generated.mdca`, which `training/motion_bricks` made ahead of time with the network MotionBricks. It fills
in the motion between key poses and never runs in a game. The key poses say what has to be exact, such as a palm on a
wall or a foot on a ledge. A search over where and when they are kept the takes with the least of what people do not do:
joints bent too far, jolts, hands and feet that slide, legs that pass through each other or through the obstacle.

| Takes | Made for |
|---|---|
| 13 strides, 60 starts, stops and turns | One person at several speeds, so that no step is from somebody else |
| 7 steps over, 4 leaps | Obstacles 0.30 to 0.75 m high, for a person with legs of 0.86 m |
| 15 vaults, with one hand and with both | Walls 0.72, 0.93 and 1.15 m high, thin and deep, walking, running and from close by |
| 17 climbs, 5 steps up | Edges 0.40 to 1.90 m high, walking, running, and after a short run-up |

`generated_parts.py` makes them into parts of the file: it finds when feet stand, and where hands hold on to the
obstacle. `rising.py` takes people who get up from the ground out of CMU's recordings, two from the back and two from
the front. Jumps on the spot and ahead, rolls and a slide are CMU's as well. `footfalls.py` tells from the feet that
stand when each foot leaves the ground and comes down.

A search finds every moment that it is given, so takes are only used as far as somebody goes about upright in them.
Those that end in hops, dives or on the floor, and those of ball games, are left out. So are people who carry themselves
unlike the others, because the character would change its manner from one step to the next: walking and running ahead
come from the network alone, and going backwards, sideways and crouched from 100STYLE. Where people who have just
stopped scratch or fold their arms, the arms swing to rest instead. Tests check on the shipped file how far anybody
leans for their speed and how fast joints turn.

People who are recorded rarely hold their heads level: in 100STYLE they look 20 to 50 degrees down, at the floor of the
studio. `neck.py` has every head look ahead on average over a take and keeps how it moves from there, as for the clips
of the studio.

#### 8.4 Choosing the next moment

1. Up to every tenth of a second, and at once when the steering changes sharply, `MotionMatcher` asks for the frame
   whose features are closest: where the feet are and how fast, how fast the hips move, and the path 1/3, 2/3 and 1
   second ahead.
2. The database compares features in boxes of 16 rows and skips a box whose bounds are already further off.
3. What is played has an advantage, so that it changes only for something clearly better: every change is a moment that
   nobody ever made. While the speed and heading are what the player wants, loops have another one, so that whoever goes
   steadily does so by one stride without a change. A recording is played to its last 0.1 s, but only one with 0.7 s
   left is changed to.
4. `InertialBlend` lets the difference fade; `ContactLock` holds a foot that carries weight where it came down.

The controls move the character, and the motion follows, not the other way round:

1. A spring takes speed and heading to what the player wants. Half of a change of the speed is made in 0.2 to 0.32 s,
   the longer the bigger it is, and half of a turn in 0.18 s. Nobody gets faster or slower harder than people do.
2. `GlidingBody` goes that way through the physics world. Walls stop it, and it slides along them. It hovers 0.36 m over
   the floor, so that no step is a wall to it; how high the character stands comes from the floor around it alone.
3. Stairs count as the slope through their steps. A metre of way that rises by r metres takes 1 + 0.8 r times as long,
   and one that falls by r metres 1 + 0.4 r times.
4. The motion is played 0.8 to 1.5 times as fast as recorded, and its steps are made longer, shorter or turned, until
   they carry the character as fast as it goes. The feet stay on the ground that way. A foot stops short of a wall.
5. A foot whose toes would run into the edge of a step is set down farther ahead, on it. No foot is raised closer to the
   hip than half the length of the leg, at which the knee is bent as far as knees bend.
6. `FollowCamera` swings behind a character that goes away from it, by 0.12 radians for each metre at most. The stick is
   read as the camera sees it, so that the way of somebody who is steered aside bends that little. Whoever goes across
   its view or towards it is left alone. It comes closer where a wall or a vehicle is in between, but not for anything
   loose of up to 100 kg, such as a target.
7. Where there is no floor at all, as over the lake, the character falls.

#### 8.5 Getting over obstacles

```mermaid
sequenceDiagram
    actor Player
    participant Roamer
    participant Obstacle as ObstacleAhead
    participant World as PhysicsWorld
    participant Matcher as MotionMatcher
    participant Animator
    Player->>Roamer: jumps while going ahead
    Roamer->>Obstacle: what is in the way?
    Obstacle->>World: casts at the front, the top and behind
    Obstacle-->>Roamer: front, height, depth, room on top
    Roamer->>Roamer: picks the action that has to be bent least
    Roamer->>Matcher: plays it, its path bent to front and top
    Matcher-->>Animator: pose
    Roamer-->>Animator: where each hand holds the edge
    Roamer->>Roamer: goes on running from the landing
```

*A vault from the key to the landing.*

1. Up to 0.36 m a character just steps up. Whoever runs leaps over and onto what is up to 0.95 leg lengths high. Whoever
   walks or stands steps over or up onto what is up to 0.82 high, one foot after the other, with one of them on the
   ground all the time. From 0.65 to 1.6 it can vault what is less than 0.9 m deep, and from 0.35 to 2.4 it can climb.
   What is higher it leaves alone.
2. Actions without room to land are left out. Of the others, the one is played whose pace, length and height have to
   change least, whose hands can hold on where they did and have the time to get there, and whose first pose is most
   like that of the character. An action can begin at any of its frames before the ground is left. Without an obstacle,
   the character keeps its speed through the air and jumps as far as nothing is in its way, and a jump that leaves the
   ground within 0.15 s is preferred. Whoever comes at a wall at an angle of up to 1.2 radians goes straight over it.
3. A jump that is asked for up to 0.7 s too early waits until it fits the obstacle. One that nothing is ahead of starts
   at once.
4. A climb starts at the distance from the wall that it was made at, so the character walks up to it first. Hands hold
   on to a thin wall closer to its front than they were made to.
5. `FeetOver` works out ahead how much higher than recorded each foot has to swing to clear the obstacle by 0.07 m, and
   how far its toes have to go around the edge of something that is climbed onto. It rises and sinks smoothly and not
   while it stands, and no ankle gets closer to the hip than a leg folds. Only what the feet cannot do is added to the
   jump of the whole body.
6. Whatever the character is off by at the start and the end of an action fades within a few tenths of a second. 0.12 s
   after landing the player steers again.

#### 8.6 The test ground

**Show** is a tab of the character creator with the button **Test**, the options for quality and the display of speed.
The button fetches `roaming.mdca` the first time. The studio is then taken down and a `Vehicles::Showroom` put up in the
same renderer and scene, with a `Driving::Course`, so that the character is not made again. `groundPlanFor` lays the
place out for the vehicle that is there: the vehicle at the start of its own course, and beside it, on the side where
one gets in, 29 obstacles for the character on foot. For vehicles that float those stand on a pier. On a touch
screen the page shows a stick and buttons to jump and crouch; dragging elsewhere turns the camera. **Back to the
studio** does the reverse.

Lines from the page: `test <0 or 1>`, `steer <aside> <ahead>`, `press <control> <0 or 1>`, `restart` and
`vehicle <style>`, which starts over with a vehicle of that style. The controls are `run`, `crouch`, `jump`, `use`,
`stow`, `aim` and `strike` on foot, and `faster`, `slower`, `brake` and `use` in a vehicle. Lines to it: `testing`,
`tested`, `testFailed`, `weapon <name> <far, near, fetched, held, raised or stowed>`, `struck <points>`,
`vehicle <style> <kind> <far, near, moving, driven, stopped, adrift or down>`, `way <degrees> <metres>` to the vehicle,
`drive <km/h> <height> <throttle>`, `playing <name>` with the guides shown, and `dip` for a moment of black.

#### 8.7 Weapons

A sword, a pistol or a rifle lies on a table, drawn at random and never the last one again. The diagram shows what
happens in one picture when the player shoots.

```mermaid
sequenceDiagram
    participant G as TestGround
    participant W as WeaponPlay
    participant H as WeaponHandling
    participant I as ItemStage
    participant A as Animator
    participant C as Course
    G->>W: 1. steer(what the player wants)
    W->>H: 2. advance(wish, situation)
    H-->>W: the move, such as pistolFire
    W->>I: 3. perform(move)
    G->>W: 4. aim(camera)
    W->>A: 5. aim along the muzzle
    G->>W: 6. strike, once the pose is known
    W->>C: 7. showShot, strike(ray from the muzzle)
```

1. The player walks, aims with a button held or toggled, and shoots or strikes with another.
2. `WeaponHandling` knows whether the weapon lies there, is held, raised or put away, and says which move is next. A
   weapon is raised before it shoots and lowered 1.4 s after the last shot.
3. `ItemStage` plays the move over the motion of the legs, with the grips and poses of `CharacterItems`. The weapon is
   out of the hands for actions that need them, such as to climb, and back in them after.
4. The camera looks over the right shoulder, first at the target nearest to where the player looks. What is in the
   middle of the picture is aimed at, or a target that is nearly there.
5. `Animator::setAim` turns the back, a share in each of five joints, until the muzzle points there.
6. A shot falls due when the clip of the move says so, and the blade of a sword is followed from picture to picture.
7. `Course::strike` finds the obstacle that is hit, leaves a hole or a cut on it that moves with it, pushes it, and says
   where on it that was. `targetPoints` makes 2 to 10 points of that for a target.

To pick a weapon up, a `Roaming::Approach` walks the character around the table to the place that the clips for it are
made for: at 0.57 m from its middle, within 7 cm. It gives up after 8 s, or when the player steers away.

#### 8.8 Vehicles

A vehicle of the vehicle creator stands there, drawn at random from its 29 styles and never the last one again, in
colours and with parts that suit it. It is the same `Vehicle`, driven by the same `DrivenVehicle`, as in the vehicle
creator. No motion is recorded for it: where hips, hands and feet go follows from the vehicle.

```mermaid
stateDiagram-v2
    [*] --> Far
    Far --> Near: 1. walks up to it
    Near --> Approached: 2. use
    Approached --> Boarded: 3. stands where one gets in
    Approached --> Driven: 4. cut to black
    Boarded --> Driven: 5. sits
    Driven --> Left: 6. use, once it stands
    Driven --> Near: 7. cut to black
    Left --> Near: 8. stands beside it
```

*What the character and the vehicle do together (`VehiclePlay`).*

1. The page points to the place where one gets in, and offers it within 1.3 m of the vehicle.
2. A `Roaming::Approach` walks the character there around the vehicle.
3. `Rider::board` takes over from the `Roamer`: hips, balls of the feet and palms go along paths that start where they
   are and end where `DriverPlace` has them. A door opens before and shuts after. The way in is through a door, over a
   saddle or over a boat's side.
4. Nobody can be seen to climb into airliners and helicopters that are entered by a ladder, or onto seaplanes, whose
   wings keep them off the pier. The picture goes black for a moment, and the character sits.
5. Seated, the hands follow the wheel, the handlebars, the oars, the tiller or the stick, and the feet the pedals, pegs
   or the floor. The rider leans into turns and against pushes. The camera of the vehicle creator takes over.
6. The way out is the way in backwards, if there is level ground with room beside the vehicle.
7. Otherwise the picture goes black and the character stands where there is room. A boat that has left the pier goes
   back to it.
8. The `Roamer` takes over again, and a weapon that was put aside is back in the hands.

A boat lies at the pier as if on ropes until the player first moves it. Whoever falls into the water is put back to the
start. Vehicles are on a layer of their own, which characters walk around but do not climb (`RoamerBody::m_climbs`).

#### 8.9 What makes it a person

**Bearing.** `bearingOf` says how the person of a recipe walks: with the years from the sixties on slower, with shorter
strides and a bent back, and with weight slower and with the feet further apart. `Carriage` turns the motion of the
recorded people into that. Recorded styles such as those of 100STYLE were left out: they are acted, and would each need
as much data again.

**Gaze.** Head and eyes follow what matters at the moment: the target that is aimed at, what is picked up, the way into
the vehicle, and the road.

**Sitting.** `SeatPlay` treats a bench as a vehicle without controls: a `Roaming::Approach` walks there, and
`Riding::Rider` sits down and gets up again.

**Falling.** The character falls over when the player asks for it, or when it drops faster than 6.3 m/s, as from about
2 m.

```mermaid
stateDiagram-v2
    [*] --> Up
    Up --> Falling: 1. fall
    Falling --> Lying: 2. lies still
    Lying --> Waking: 3. rise
    Waking --> Rising: 4. takes the first pose
    Rising --> Up: 5. stands
```

*From one's feet to the ground and back (`Tumbler`).*

1. `HumanRagdoll` makes 16 bodies of the measures of the person, which start with the speeds the character had, and a
   push at the shoulders. The arms reach out for 0.35 s; then the muscles let go.
2. The fall is over once no part has moved for 0.3 s, or after 4.5 s.
3. `Roamer::rise` picks the recording whose first pose is closest to how the character lies, on its back or its front.
4. The character gets into that pose on the ground, within 0.5 s.
5. The recording takes over, hands and feet stay where they lean on the ground, and the `Roamer` goes on from there.

The bodies that fall are on a layer that the character on foot does not meet, so that it cannot stand on itself.

#### 8.10 For developers

`creator_kit.py roaming` adds animations of a glTF file to `roaming.mdca`. Custom properties of an animation say whether
it is searched, a loop or an action, and how high the obstacle of a vault or climb is. The command finds the frames
where feet leave the ground and land, turns the animation into frames seen along its way with the code that made the
shipped data, and says what is missing in one it cannot use. `docs/guides/own-content.md` tells how to use it.

**Show guides** names the stretch or action that plays, marks each foot that stands and each palm that holds on, and is
there for weapons too. A game gets the same from `RoamingMotion::nameOf` and `Animator::contacts`.

### 9. Failure Scenarios and Edge Cases

| Scenario | What happens |
|---|---|
| The motion cannot be fetched or read | The page says so and stays in the studio |
| The device fails while the test ground is put up | The studio is put up again; when that fails too, the page says that the graphics stopped |
| Another body is chosen on the test ground | A `Roamer` with its measures stands where the last one stood |
| The page has to change the tier of quality | The test ground is put up again with the character |
| The character falls where it cannot get up, as beside a wall | The place it gets up at is moved to where there is room |
| The character falls into the water | It is put back to the start |
| An animation of a developer lacks what its action needs | The command says which property and writes nothing |
| An obstacle is too high, or has no room on top | The character does not jump; it stops in front of it |
| A climb begins with a weapon in the hands | It is worn within 0.2 s and taken out again after the climb |
| Something stands in the way to where one gets in | The character gives up after 8 s, and sits after a moment of black |
| A vehicle lies on its side when the player gets out | It is set upright after a moment of black, with the character beside it |
| Another body is chosen while it drives | The new one sits there at once |
| Something stands in the way to the table | The character gives up after 8 s and the weapon stays there |
| The window loses the focus with a key held | JunkEngine releases the key, so that the character stops |
| A frame takes longer than 0.1 s | The character moves on by 0.1 s |

### 10. Cross-Cutting Concerns

#### 10.1 Security and Privacy

No new concerns: nothing the player does leaves the browser, and the data is served with the page.

#### 10.2 Performance

Measured on one core of a server processor, with 60 seconds of random play on the test ground, four times over:

| What | Measured |
|---|---|
| One search | 0.15 ms |
| `Roamer` and `Animator` in a frame | 0.07 to 0.11 ms on average, 0.6 ms at worst |
| Changes from one moment to another | 2.0 to 2.6 a second, and one at most in 8 s of going steadily |

The compiled program grew from 1.27 to 1.90 MB as it is sent, mostly by the physics, and to 3.1 MB with the vehicles,
which makes 19.3 MB for a first visit; `roaming.mdca` is sent as 3.6 MB when the test is started. Graphics memory on the
test ground is that of the studio within 1 MB: 112 MB at 420 x 860
pixels with the quality set to high, also after going there and back four times. Drawn by a processor at that size, a
picture takes 424 ms on the test ground and 448 ms in the studio with the quality set to low. The driver of the
Raspberry Pi 5, run without its hardware at 1280 x 720 pixels, holds 201 MB on the test ground and 204 MB in the studio,
its own buffers included. With a saloon car it holds 218 MB, and with an inflatable boat 203 MB. In a browser, going
through six vehicles again and again leaves graphics memory between 114 and 123 MB at 300 x 240 pixels.

#### 10.3 Licensing

100STYLE asks for credit, which the page, `NOTICE` and `data/creator/README.md` give. CMU's terms forbid selling the
data itself. The array `takes` of `roaming.mdca` has the source, licence and credit of every take in it.

### 11. Backward Compatibility and Migration

Nothing changes for games that play clips. Classes that implement interfaces of `MakersDozen::Creator` are unaffected.

### 12. Rollout and Rollback

Each stage goes live with the character creator's page once its tests pass. Taking a stage back means releasing the
build before it; the test ground keeps nothing between visits.

### 13. Observability

`Roamer`, `RoamingMotion` and `TestGround` log why they could not be made. **Show speed** shows how many pictures come a
second and at which level of quality.

### 14. Test Plan

| ID | Type | Priority | Where | What |
|---|---|---|---|---|
| T1 | Unit | P0 | JunkEngine, `JunkAnimationTest` | The search finds what a full comparison finds; blends start where the pose was; warps pass their anchors; contacts hold |
| T2 | Unit | P0 | JunkEngine, `DomGamepadTest` | A browser's gamepads as events |
| T3 | Unit | P0 | `RoamerTest`, `ObstacleCourseTest`, `FeetOverTest`, `GlidingBodyTest` | Speeds, how soon the character does what the player wants, one recording while it goes steadily, straight ways up and down stairs, sliding along walls, leaps, steps over, vaults and climbs asked for too early and too late, legs that fold as legs do, falls, and that nothing jumps |
| T4 | Unit | P0 | `RoamerInputTest`, `ObstacleAheadTest`, `FollowCameraTest`, `RoamingMotionTest` | Their contracts, and that broken files are refused |
| T5 | Unit | P1 | `test_roaming.py`, `test_footfalls.py`, `test_steps.py`, `test_generated.py`, `test_generated_parts.py`, `test_motion_bricks.py` | Loops, evened paths, when feet stand, generated takes on the rig, and the files that are shipped |
| T6 | Unit | P1 | `CreatorCommandTest` | The new lines |
| T7 | Manual | P0 | The page in a browser | The course from end to end from the side; touch, keyboard and gamepad; changing the person on the way |
| T8 | Unit | P0 | `WeaponHandlingTest`, `ApproachTest`, `ObstacleShapeTest` | Which move is next; ways around a table; points and marks on targets |
| T9 | Unit | P0 | `CarrierTest`, `MoveClearanceTest`, `AnimatorTest` | Muzzles point where they are aimed on every body; moves stay smooth and out of the body; legs go on with the motion that is matched, onto steps too |
| T10 | Integration | P0 | `TestGroundIntegrationTest` | Each weapon is picked up, carried on both legs, and hits a target; it is put aside to climb |
| T11 | Unit | P0 | `RiderTest`, `DriverPlaceTest` | Every style with a short, a usual and a tall body: hands and feet are where they belong, nothing jumps, and joints stay in their ranges |
| T12 | Unit | P0 | `GroundPlanTest`, `RandomVehicleTest`, `SceneCutTest` | Where things stand, which vehicle comes next, and when a cut changes the picture |
| T13 | Integration | P0 | `TestGroundIntegrationTest` | Each of the 29 styles is walked up to, entered, driven off and left |
| T14 | Unit | P0 | `BearingTest`, `BoardingTest` | Old and heavy people walk slower and otherwise the same; sitting down and getting up on seats of different heights |
| T15 | Unit | P0 | `TumblerTest`, `HumanRagdollTest` | Falls in every direction of short, usual, tall and heavy people end standing, with joints in their ranges and nobody under the floor |
| T16 | Unit | P1 | `test_own_roaming.py`, `test_roaming_file.py` | Every property, what is read off the feet, and the message for each mistake |

### 15. Dependencies and Implementation Plan

| # | Task | Component | Depends on |
|---|---|---|---|
| 1 | Search, blending, warping, contacts | JunkEngine | — |
| 2 | Data | `training/creator_export` | — |
| 3 | A character on foot | `runtime/Roaming`, `runtime/Creator` | 1, 2 |
| 4 | Test ground and page | `examples/CharacterCreator` | 3 |
| 5 | Weapons and targets | `runtime/Creator`, `runtime/Roaming`, the example | 4 |
| 6 | Vehicles | `runtime/Riding`, `runtime/Driving`, `runtime/Vehicles`, `runtime/Creator`, the example | 4 |
| 7 | Bearing, gaze, sitting, falling, and what developers need | `runtime/Roaming`, `runtime/Riding`, `runtime/Tumbling`, `training/creator_export`, the examples | 5, 6 |

### 16. Future Work

- Learned motion matching, should the motion outgrow memory (§7.1).
- Clips from a motion model for what nobody recorded (Q2).
- Swimming, and crowds that share their searches.

### 17. References

- `docs/design/character-creator.md`, `docs/design/vehicle-creator.md`, `docs/design/motion-data.md`.
- D. Holden, O. Kanoun, M. Perepichka, T. Popa: *Learned Motion Matching*, 2020,
  https://theorangeduck.com/page/learned-motion-matching.
- I. Mason, S. Starke, T. Komura: *Real-Time Style Modelling of Human Locomotion via Feature-Wise Transformations and
  Local Motion Phases*, 2022, and its dataset 100STYLE, https://zenodo.org/records/8127870.
- CMU Graphics Lab Motion Capture Database, http://mocap.cs.cmu.edu/.
- NVIDIA: MotionBricks, https://huggingface.co/nvidia/MotionBricks and https://github.com/NVlabs/motionbricks.
