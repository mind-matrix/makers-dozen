# Vehicle Creator — Technical Design

| Status | Author | Last Updated | Related Specs / Tickets |
|---|---|---|---|
| In Review | MakersDozen maintainers | 2026-12-30 | `character-creator.md` |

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

MakersDozen gives games people: `MakersDozen::Creator` makes a character from a recipe. A game with streets needs
vehicles too, and there a developer still has to model each one, cut it into parts, rig the doors and wheels, make the
levels of detail, fit collision shapes, tune the springs and author a damaged version.

This design makes the whole vehicle, from a bicycle to a lorry, from a kayak to a small yacht and from a light
helicopter to an airliner, on the device from a recipe of about ninety values: body, grille, lamps, bumpers, wheels,
seats, engine bay, sails, wings, rotors, paint and dirt, and how it drives. The geometry comes from
curves and profiles in C++, so nothing is downloaded and there is no data to license. The same recipe yields the rig,
five levels of detail, the collision shape and the springs, so all of them fit each other whatever a player chooses.

It comes as three libraries, `MakersDozen::Vehicles` for what a vehicle looks like, `MakersDozen::Water` for lakes and
what floats on them, and `MakersDozen::Driving` for how a vehicle moves and breaks, with `examples/VehicleCreator`, an
editor in a web page or on the command line, and `examples/VehicleGame`, a road full of traffic to copy from.

#### 1.1 Problem Statement

A JunkEngine game that wants vehicles which can be customised, driven and dented needs weeks of modelling, rigging and
tuning for each, and its players cannot make their own.

### 2. Glossary

| Term | Definition |
|---|---|
| Recipe | `Vehicles::VehicleRecipe`: the styles, numbers and colours that describe one vehicle. |
| Frame | `Vehicles::VehicleFrame`: the measures in metres that follow from a recipe. Its space has the origin on the ground halfway between the first and the last axle, or for a boat or a seaplane, in the middle of its hull's length on still water, x to the left, y up and z ahead. |
| Cycle | A vehicle that is ridden (`isCycle`): a scooter, a racing bike, a dirt bike, a quad bike or a bicycle. The other body styles with wheels are called cars here, also vans and lorries. |
| Boat | A vehicle that floats (`isBoat`). It is rowed or paddled (`isRowed`), sailed (`isSailed`), or has an engine. |
| Aircraft | A vehicle that flies (`isAircraft`): a helicopter, a plane, or a seaplane, which floats as well. |
| Station | A place along an aircraft, in metres back from its nose, as its builders count. |
| Undercarriage | The legs and wheels that an aircraft stands on, which most fold away in flight. |
| Load factor | What the wings of an aircraft carry against its weight: 1 in level flight, 2 in a turn banked by 60°. |
| Lake | `Water::Lake`: waves, wind, wakes and spray, which boats float on and `Water::WaterSurface` draws. |
| Wake | What a boat leaves on the water: ripples that spread and foam that fades (`Water::WakeMap`). |
| Column | `Water::HullColumn`: a piece of the bottom of a hull with what is above it, which the water lifts by as much as it is under. |
| Heel | How far a boat tilts to the side. |
| Shape | The meshes of a vehicle at all levels of detail. Vehicles that differ only in colours, dirt and wear share one. |
| Look | What a vehicle does not share: colours, finish, dirt, lamps, dents and scratches. |
| Part | `Vehicles::Part`: something that moves by itself or comes off, such as a door or a bumper. |
| Rig | `Vehicles::VehicleRig`: the pivots, axes and angles of the parts, and the places of seats, lamps, exhausts and mounts. |
| Mount | A place on a vehicle where a game fixes a part of its own. |
| Lattice | The 9 by 7 by 24 places around a vehicle whose shifts bend it (`Vehicles::DentField`). |
| Blow | `Vehicles::Blow`: something that hits a vehicle, with a place, a velocity and a width. |
| Scrape | `Vehicles::Scrape`: something that slides along a vehicle for a moment, with a place, a way, a width and a force. |
| Instancing | Drawing many copies of a mesh in one call. |
| LOD | Level of detail: a coarser mesh for a vehicle that is small on the screen. |
| Fade band | The share of the switching distance over which the renderer blends two levels (`LodSettings::m_fadeBand`). |
| Anti-roll bar | A spring between the wheels of an axle that holds the body level in curves. |
| Tier | `Junk::Render::QualityTier`: low, medium or high, chosen by the device. |
| OBJ | Wavefront's text format for 3D models. |
| WebGPU | The browser interface to the graphics processor that JunkEngine's `RhiWebGpu` uses. |
| WebAssembly | The format browsers run compiled C++ in. |
| CPU, GPU | Central and graphics processing unit. |

### 3. Background and Current Architecture

JunkEngine provides the renderer (`Junk::Render::ForwardRenderer`), which draws entities with the same mesh and
material in one instanced call, `selectLod`, material families in Slang, environments, and `Junk::Physics` on Jolt with
wheeled vehicles (`Junk::Physics::Vehicle`). It has no idea what a car looks like, and no body deformation.

```mermaid
sequenceDiagram
    autonumber
    participant M as Modeller
    participant B as Build machine
    participant G as Game
    M->>M: model one vehicle, its parts, levels and damaged version
    M->>B: glTF files
    B->>G: packs (junk-cook)
    G->>G: write a rig, VehicleDesc and collision shape by hand
```

*Vehicles made by hand.*

1. A modeller makes every vehicle, its loose parts, its levels of detail and its damaged version.
2. The files go to the build.
3. The cook turns them into packs that ship with the game.
4. The game describes the same vehicle again for the physics.

### 4. Requirements

#### 4.1 Functional Requirements

| ID | Priority | Requirement | Source |
|---|---|---|---|
| FR-1 | P0 | As a player, I can choose a vehicle's kind and change its proportions, and it stays a plausible vehicle. | User request (customisation) |
| FR-2 | P0 | As a player, I can put a vehicle together from parts: grille, lamps, bumpers, bonnet, spoiler, sills, roof, exhaust, rims and tyres. | User request (modular parts) |
| FR-3 | P0 | As a player, I can choose paint, livery, colours, dirt and wear. | User request (customisation) |
| FR-4 | P0 | The vehicle is rigged: wheels roll, steer and spring, doors, bonnet and boot open, the steering wheel turns, lamps shine. | User request (rigging) |
| FR-5 | P0 | As a developer, I can show many vehicles at once; those of one shape are drawn together. | User request (instancing) |
| FR-6 | P0 | A vehicle has levels of detail, which are chosen by its size on the screen. | User request (LoDs) |
| FR-7 | P0 | A vehicle drives by the physics as its recipe says: mass, drag, power, driven wheels, springs and grip. | User request (physics) |
| FR-8 | P0 | Crashes bend the body where they hit, and hard ones tear doors, bumpers and lids off. | User request (body deformations) |
| FR-9 | P0 | An editor changes everything a recipe holds and shows it at once, in a browser and natively. | User request ("in the same vein as the CharacterCreator") |
| FR-10 | P1 | As a developer, I can put parts of my own on vehicles without editing the library. | Maintainers |
| FR-11 | P1 | The editor keeps vehicles between visits, saves them as files and undoes changes. | Maintainers |
| FR-12 | P1 | In the editor I can drive the vehicle and crash it into a wall, a post or another vehicle. | Maintainers |
| FR-13 | P0 | The usual vehicle of each body style has the size, the proportions and the features of real ones of its kind. | User request (real cars as references) |
| FR-14 | P0 | The editor shows how many pictures it draws a second, which level of detail the vehicle is drawn at and how many triangles that has, and draws it at any level when asked. | User request (levels that are seen, frame rate) |
| FR-15 | P0 | A mirror that touches anything, also the mirror of another vehicle, is knocked off, and the vehicle drives on. | User request (mirrors) |
| FR-16 | P0 | The inside of each kind of vehicle has what real ones of its kind have, and is closed around those who sit in it; the rear doors of vans and lorries hang on hinges and open onto a load room. | User request (interiors, rear doors) |
| FR-17 | P0 | What slides along a vehicle scratches its paint, along the way that it slides. | User request (scratches) |
| FR-18 | P0 | A vehicle takes knocks at walking speed without harm and drives on after a crash in town; the player chooses how much damage vehicles take. | User request (damage too easily) |
| FR-19 | P0 | A vehicle has a top speed. A damaged engine loses power, overheats and gives up; a bent wheel pulls the vehicle aside. | User request (top speed, engine damage) |
| FR-20 | P0 | There are scooters, racing bikes, dirt bikes, quad bikes and bicycles, which are made, changed, shown, driven and damaged as cars are. What has two wheels leans into its turns, falls over in a crash and is picked up again. | User request (new categories) |
| FR-21 | P0 | Under the bonnet of a car is an engine that looks like a real one of its kind, with what belongs around it. The player chooses which. | User request (realistic engines) |
| FR-22 | P0 | There are rowing boats, kayaks, jet skis, inflatable boats, motor boats and small sailing boats, which are made, changed, shown, driven and damaged as cars are. They float on water that has waves, and leave wakes and spray on it. | User request (water transports) |
| FR-23 | P0 | Sailing boats sail by the wind: they lie over, cannot sail straight into it, and are righted when they capsize. The player chooses the weather, and needs no more than the keys for a car. | User request (sailing) |
| FR-24 | P0 | There are helicopters, commercial airliners, military jets and seaplanes, which are made, changed, shown, flown and damaged as cars are driven, with the size, the shape and the features of real ones. | User request (aircraft) |
| FR-25 | P0 | Anyone flies them at once: they hold their height, their course and their balance by themselves, take off and land without stalling, and need two keys more than a car. | User request (aircraft) |

#### 4.2 Non-Functional Requirements

| ID | Category | Requirement | Target |
|---|---|---|---|
| NFR-1 | Frame time | Low-end and high-end devices | 60 frames a second, with the resolution going down until it holds. On a device: TBD (Q2) |
| NFR-2 | Latency | A slider that changes the shape | TBD (Q3); measured in §10.3 |
| NFR-3 | Network | First visit of the page | The program alone; measured in §10.5 |
| NFR-4 | Resiliency | The device or the physics world is full or fails | A logged reason and `nullptr` or `false`; no exception |
| NFR-5 | Security / Privacy | What the player makes | Stays in their browser |
| NFR-6 | Backward compatibility | The character libraries and applications, and saved recipes | Unchanged |
| NFR-7 | Licensing | Shipped code and data | MIT, with no third-party data |

#### 4.3 Out of Scope

- Real makes and models: shapes, names and badges belong to their makers. Real cars give the measures of §8.3.1, and
  the shapes here are generic. No airline, air force or rescue service is copied either.
- Riders, drivers and crews: `VehicleRig::m_driver` is where a game seats a character of its own. The weight of a cycle
  has that of a rider in it, and those of boats and aircraft their crews'.
- Tanks: they need other frames and other physics.
- Weapons that fire: a military jet carries its missiles and tanks as a load. Its afterburner has no flame.
- Stalls, spins, cabin pressure, fuel and air traffic control: aircraft fly as their pilots mean them to.
- Passenger cabins: an airliner has windows with light behind them, and no seats.
- Ships, breaking waves, currents and shores that waves run up on.
- Swamping: water that comes over the side of an open boat does not stay in it.
- Trailers and buses.
- Sounds, smoke, skid marks on roads and glass splinters: `VehicleRig::m_exhausts` and the results of `advance` say
  where and when a game can add them.
- Export to other programs, as `MakersDozen::Export` does for characters (§16).
- Traffic rules and path finding: `examples/VehicleGame` has drivers that stay in a lane, and no more.

### 5. Assumptions, Constraints, and Open Questions

#### 5.1 Assumptions

- The road a vehicle drives on is on another collision layer than the vehicle, as `Junk::Physics::Vehicle` asks for.
- Water is one lake at the height 0 with waves that come from one wind. `Water::Lake` has no land in it; a game puts
  bodies where its land is.
- The world is stepped by 1/60 s; the measurements in §10.3 hold for that step.
- The browser offers WebGPU.

#### 5.2 Constraints

- JunkEngine changes must be generic. §8.3.5 lists them.
- The renderer has a budget of a few local lights, so only the vehicle a player sees by lights the road
  (`VehicleLights::m_castsBeam`).
- An entity that is fading between levels is a draw call of its own (§10.3).
- Single-threaded WebAssembly, as for the character creator.
- Browsers take WGSL that naga translates. Shaders here have no `continue` in loops (§8.3.5).

#### 5.3 Open Questions

| # | Question | Impact on design | Owner | Status |
|---|---|---|---|---|
| Q1 | What is it called? "VehicleCreator" is a working name. Suggested: **Coachbuilder** (recommended: the trade of building bodies to order, and short), Coachworks, Motorworks, BodyShop, Garage, MotorPool | Names of the example, the page and this document. The libraries `Vehicles` and `Driving` keep theirs | Maintainers | Open; published as VehicleCreator |
| Q2 | Frame time on mid-range phones and on a Raspberry Pi 5 | Triangles of the first two levels, `PictureKeeper` | Maintainers | Open: a phone with a dense display showed 42 frames a second in the studio, 52 at night and 55 while driving, all with level 0 at the full resolution. To be measured with §8.3.1's choice of levels and resolution |
| Q3 | How long may a change of the shape take? | Whether shapes are built over several frames (§16) | Maintainers | Open |
| Q4 | Should the page be hosted beside the character creator? Pushing a build publishes it | §12 | Maintainers | Resolved: yes, at `/makers-dozen/VehicleCreator/` |

### 6. Design Tenets / Goals

1. One recipe is the only source: looks, rig, levels, collision and handling all follow from it.
2. Every value of every slider gives a vehicle that could be built; there are no broken corners.
3. Vehicles that look alike cost little: share the shape, and keep what differs in a table.
4. Damage is a change of the look, not of the mesh, so a dented vehicle is still drawn together with new ones.
5. A game can take the looks without the physics.
6. Leave the engine alone unless the need is generic.

### 7. Alternatives Considered

Where the geometry comes from:

| Criterion | A: Made on the device from curves (Recommended) | B: A library of modelled parts that are combined | C: Whole modelled vehicles with morph targets |
|---|---|---|---|
| Meets FR-1 | ✅ any proportion | ❌ parts fit the body they were made for | ❌ eight active targets |
| Meets FR-2 | ✅ parts are laid onto the finished surface | ✅ | ❌ |
| Meets FR-6 | ✅ the same rules with coarser steps | ❌ each part at each level | ❌ each vehicle at each level |
| NFR-3, NFR-7 | No download, no licences | A download, and licences for each part | The largest download |
| Close-up detail | What the rules know | ✅ whatever a modeller makes | ✅ |

**Decision:** A. B's fatal flaw is that parts only fit the proportions they were modelled for. FR-10 keeps its advantage
for games that want a detail of their own.

How a body is bent:

| Criterion | A: A lattice in a texture, read by the vertex shader (Recommended) | B: Moving the vertices of a copy of the mesh | C: Swapping in damaged models | D: Soft-body physics |
|---|---|---|---|---|
| Meets FR-8 where it was hit | ✅ to about 0.3 m | ✅ to a vertex | ❌ prepared places only | ✅ |
| Meets FR-5 with dents | ✅ one mesh for all | ❌ a mesh for each dented vehicle | ❌ | ❌ |
| All levels, glass, wheels and loose parts agree | ✅ same lattice | ❌ each level by itself | ❌ | ❌ |
| Cost of a crash | A few kilobytes written | Hundreds of kilobytes | None | Every step |
| Physics on low-end devices | None | None | None | ❌ |

**Decision:** A. Small dents come from a crumple value that disturbs the normals. D's fatal flaw is its cost for every
vehicle in every step.

How vehicles differ within one instanced call:

| Criterion | A: A row of a table for each vehicle (Recommended) | B: A material for each vehicle | C: Vertex colours in a mesh for each |
|---|---|---|---|
| Meets FR-5 | ✅ | ❌ a draw call each | ❌ a draw call each |
| Dents, lamps and dirt too | ✅ | Dents do not fit | ❌ |
| Needs of the engine | None | None | None |

**Decision:** A. An entity finds its row by the integer the renderer already passes for each instance.

How a boat floats and moves:

| Criterion | A: Columns below the hull, each lifted and pushed by the water around it (Recommended) | B: Springs at a few points, as `Junk::Physics::Vehicle` has | C: The volume under water of the collision shape, at each step | D: A simulated liquid |
|---|---|---|---|---|
| Meets FR-22 in waves | ✅ each column has its own wave | ✅ roughly | ❌ one level plane at a time | ✅ |
| Hulls that glide | ✅ the bottom is pushed up by what it runs into | ❌ tuned by hand for each | ❌ | ✅ |
| Meets FR-23 | ✅ rights itself as the real hull does | ❌ springs hold it level | ✅ | ✅ |
| Cost of a boat in a step | 0.05 ms | Less | More | ❌ |

**Decision:** A. B's fatal flaw is that every hull would need its own springs, though its shape says it all. D's is its
cost.

How an aircraft flies:

| Criterion | A: Real forces, and a pilot between the keys and the rudders (Recommended) | B: Real forces, and the keys move the rudders | C: The body is moved along a path |
|---|---|---|---|
| Meets FR-25 | ✅ the pilot trims, holds the height and does not stall | ❌ needs a joystick and practice | ✅ |
| Weight, wind and crashes act as on other vehicles | ✅ | ✅ | ❌ a path passes through what it meets |
| A lost wing, propeller or tail rotor tells | ✅ its force is gone | ✅ | ❌ |
| Take-off and landing | ✅ from the lift that the speed gives | ✅ | ❌ scripted |

**Decision:** A. B's fatal flaw is that hardly any player could land.

### 8. Proposed Solution

#### 8.1 High-Level Design

```mermaid
flowchart LR
    subgraph app["Applications"]
        page["web/index.html"] --> port["CreatorPortInterface"]
        port --> scene["CreatorScene"]
        game["VehicleGame"]
    end
    subgraph driving["MakersDozen::Driving"]
        driven["DrivenVehicle"] --> setup["DrivingSetup"]
        gear["WheelGear, HullGear, FlightGear"]
        course["Course"]
        chase["ChaseCamera, DriverInput"]
    end
    subgraph vehicles["MakersDozen::Vehicles"]
        recipe["VehicleRecipe"] --> frame["VehicleFrame, VehicleRig"]
        frame --> shape["VehicleShape"]
        shape --> kit["VehicleKit, Vehicle"]
        damage["VehicleDamage, DentField, ScrapeMap"] --> kit
        showroom["Showroom"]
    end
    subgraph water["MakersDozen::Water"]
        lake["Lake: WaveField, WakeMap, Spray"] --> surface["WaterSurface"]
        lake --> hull["FloatingHull, Foil"]
    end
    subgraph engine["JunkEngine"]
        physics["Physics"]
        render["Render"]
    end
    scene --> driven
    scene --> kit
    game --> driven
    driven --> kit
    setup --> frame
    driven --> gear
    gear --> hull
    driven --> physics
    hull --> physics
    kit --> render
    surface --> render
    classDef new fill:#d4f8d4,stroke:#2e7d32
    classDef modified fill:#fff3cd,stroke:#b8860b
    classDef existing fill:#eeeeee,stroke:#666666
    class page,port,scene,game,driven,setup,gear,course,chase,recipe,frame,shape,kit,damage,showroom,lake,surface,hull new
    class physics modified
    class render existing
```

*Components. Green = new, yellow = modified, grey = unchanged.*

1. An application changes a `VehicleRecipe`, by name through `setRecipeValue` or by its members.
2. `frameOf` turns it into measures and `rigOf` into pivots.
3. `VehicleKit` builds the shape, or finds that another vehicle already uses it, and writes the look into a row of a
   table.
4. `DrivenVehicle` builds the collision shape, springs, engine and gearbox from the same recipe and frame.
5. After each step of the physics it moves the vehicle, and hands crashes to `VehicleDamage`, whose lattice goes into
   the vehicle's row and whose scratches go into the vehicle's tile of a texture.
6. A boat floats on a `Lake`, which the application moves on with the world and gives to `WaterSurface` to draw. The
   wings and rotors of an aircraft push it through the same world.

#### 8.2 Components

| Component | New / Modified | Location | Responsibility |
|---|---|---|---|
| `VehicleRecipe` | New | `runtime/Vehicles` | What a vehicle is, its names for editors, and its text form |
| `VehicleFrame`, `VehicleRig` | New | `runtime/Vehicles` | Measures, pivots, seats, lamps and mounts |
| `BodyShell`, `Hull`, `Cabin`, `Interior`, `EngineBay`, `Fittings`, `WheelBuilder` | New | `runtime/Vehicles/src` | The geometry, on a grid of cells that seams are cut out of (`SheetMesh`) |
| `EngineBlock` | New | `runtime/Vehicles/src` | The engines, each by itself |
| `SmallParts` | New | `runtime/Vehicles/src` | Rods, bolts, plates, cables, hoses and springs that engines and cycles are made of |
| `InteriorPlan`, `Dashboard`, `Seat`, `DoorCard`, `CabinFittings` | New | `runtime/Vehicles/src` | Where things are inside, and their shapes, from `Loft` and `Moulding` |
| `CycleFrame`, `CyclePlan`, `CycleShape`, `CycleChassis`, `CycleParts`, `CycleWheels` and a file for each body, such as `ScooterBody` | New | `runtime/Vehicles/src` | Measures, places and shapes of cycles, from `Skin`, `Cutout`, `Pod` and tubes along `Spline` |
| `BoatPlan`, `BoatHull`, `BoatShape`, `Topsides`, `Sails`, `BoatParts` and a file for each boat, such as `JetSkiBody` | New | `runtime/Vehicles/src` | Measures, lines, decks, rigs and fittings of boats |
| `CargoBody` | New | `runtime/Vehicles/src` | The box of a lorry and its doors |
| `AircraftPlan`, `AircraftShape`, `AircraftParts`, and a file for each aircraft, such as `AirlinerBody` | New | `runtime/Vehicles/src` | Measures, places and shapes of aircraft |
| `Fuselage`, `FuselageDress`, `Wing`, `AircraftCabin`, `Cockpit`, `RotorHead`, `JetNacelle`, `PropellerNose`, `FighterParts` | New | `runtime/Vehicles/src` | What aircraft are put together from |
| `VehicleShape` | New | `runtime/Vehicles` | All of that, by part and level |
| `DentField`, `ScrapeMap`, `VehicleDamage` | New | `runtime/Vehicles` | How the metal moves, where the paint is scratched, when parts come off, and what engine and wheels suffer |
| `ScrapeAtlas` | New | `runtime/Vehicles/src` | The scratches of all vehicles of a kit in one texture |
| `VehicleKit`, `Vehicle` | New | `runtime/Vehicles` | Shapes in use, the table, entities, levels and lamps |
| `PartFile` | New | `runtime/Vehicles` | Parts of a game's own from OBJ text |
| `Showroom` | New | `runtime/Vehicles` | A studio, a road, a lake or an airfield in the country, by day and at night, with their light |
| `VehicleSurface`, `VehicleSurfaceLean`, `VehicleGlass`, `VehicleShowroom`, `Airfield`, `GroundNoise` | New | `runtime/Vehicles/shaders` | Paint, metal, rubber, lamps, glass, dents and scratches; the lean one for the low tier; roads, fields and runways |
| `WaveField`, `WakeMap`, `Spray`, `Lake` | New | `runtime/Water` | Waves and wind, what boats leave behind, and all of it in one |
| `FloatingHull`, `Foil` | New | `runtime/Water` | What water does to a hull, and what water and wind do to rudders, keels and sails |
| `WaterSurface`, with `RippleTexture`, `SprayCloud` and the shaders `WaterSurface`, `WaterSurfaceLean` and `WaterSpray` | New | `runtime/Water` | Draws a lake |
| `DrivingSetup`, `DrivenVehicle` | New | `runtime/Driving` | A `Junk::Physics::VehicleDesc` from a recipe; driving, crashes and loose parts |
| `StyleDriving` | New | `runtime/Driving/src` | Mass, engine, gears, brakes and springs of each body style |
| `RunningGearInterface`, `WheelGear`, `HullGear`, `FlightGear` | New | `runtime/Driving/src` | What carries a vehicle and drives it on: wheels, a hull, or wings and rotors |
| `FlightDriving`, `Wings`, `Rudders`, `HeightKeeper`, `Undercarriage`, `AircraftSections` | New | `runtime/Driving/src` | Thrust, speed and climb of each aircraft; its lift and drag; how a pilot turns it and holds its height; its legs; its collision shapes |
| `BoatDriving`, `HullSections`, `SailTrim`, `Strokes`, `Afloat` | New | `runtime/Driving/src` | Mass, grip and speed of each boat; its collision shapes; how a crew trims a sail and rows; how loose things float |
| `BoatOnWater`, `BoatsInWater` | New | `runtime/Driving` | Where water has to stay out of a boat, and what it mirrors of it |
| `CycleSections`, `Traction` | New | `runtime/Driving/src` | The collision shapes of a cycle, and how hard it can pull before it rears up or spins its wheel |
| `Engine` | New | `runtime/Driving/src` | What power is left, how hot it gets and when it holds back |
| `SideMirrors` | New | `runtime/Driving/src` | What the mirrors of a vehicle run into |
| `Course`, `TrackPlace`, `ChaseCamera`, `DriverInput` | New | `runtime/Driving` | Obstacles and how they stand for each kind of vehicle, a camera and the usual keys, for games that have none yet |
| `BakedLight` | New | `runtime/Lighting` | Baking an environment from painted panoramas, moved out of `StudioLight` |
| `StudioLight` | Modified | `runtime/Creator` | Uses `BakedLight`; the result is the same |
| `CreatorScene`, `TestTrack`, `ShowCamera`, `PictureKeeper`, `FramePace` | New | `examples/VehicleCreator` | The editor behind the page |
| `GameScene`, `Traffic`, `LaneDriver` | New | `examples/VehicleGame` | Traffic to copy from |
| `Physics::Shape`, `Physics::Vehicle`, contact events, `NagaTranslator`, two shader files | Modified | JunkEngine | §8.3.5 |

#### 8.3 Low-Level Design

##### 8.3.1 Interfaces and Classes

```mermaid
classDiagram
    class VehicleKit {
        +create(renderer, scene, tier, capacity) VehicleKit
        +addPart(name, shape)
        +vehicle(recipe) Vehicle
        +shapeCount() size_t
    }
    class Vehicle {
        +show(recipe) bool
        +open(part, share)
        +setLights(lights)
        +hit(blow) uint32_t
        +scrape(scrape)
        +wearEngine(share)
        +repair()
        +update(seconds, place, viewer, pixelsPerMetre)
        +level() size_t
        +screenErrorFor(level) float
    }
    class VehicleDamage {
        +hit(blow) uint32_t
        +scrape(scrape)
        +damageOf(part) float
        +engineDamage() float
        +bendOf(wheel) WheelBend
    }
    class DentField {
        +push(point, push, radius)
        +at(point) Dent
    }
    class ScrapeMap {
        +scrape(scrape)
        +texels() span
    }
    class DrivenVehicle {
        +create(world, vehicle, place, settings) DrivenVehicle
        +drive(controls, seconds)
        +advance(seconds) uint32_t
        +draw(seconds, viewer, pixelsPerMetre, share)
        +engine() EngineCondition
        +setDamage(damage)
        +reset(place)
    }
    VehicleKit --> Vehicle : makes
    Vehicle --> VehicleDamage : has
    VehicleDamage --> DentField : has
    VehicleDamage --> ScrapeMap : has
    DrivenVehicle --> Vehicle : moves
```

*The classes a game uses.*

**Body.** The hull is a sheet of cells that wraps around the vehicle. Seams of doors, bonnet and boot, wheel arches and
openings are cut out of the sheet, and each piece goes to its part, so a door that opens leaves the hole it belongs in.
Lamps, grilles, handles and plates are laid onto the finished surface and follow it when a slider moves. A coarse body
is flatter between its corners than the surface it stands for, so what is laid onto it stands off by up to 35 mm there.
Floors and the underside keep inside the wall at the height they are at (`Hull::insideAt`).

**Sides.** What makes the side of a car read as pressed metal is where the light on it breaks. `Hull::Side` splits the
wall into three surfaces, each with normals of its own, so the edges between them are sharp at no cost in triangles:

| Surface | From | To | Shape |
|---|---|---|---|
| `FOOT` | The sill | `Hull::SWAGE`, 30 % of the way up | Draws in towards the sill by 26 mm, but not beside the wheel arches |
| `WALL` | The swage | The line under the shoulder | Hollow between the two |
| `SHOULDER` | That line | The windows | Leans inwards and is nearly flat along the doors, and round at the nose and the tail |

The swage climbs towards the tail. Wheel arches flare out above the wheels and end flush at the sills, and have a rolled
edge where they are not clad. Levels 3 and 4 leave the swage out.

**Noses.** Off-roaders, pickups and lorries have a bumper that stands out: above `Hull::BUMPER_TOP` the nose steps back
by `VehicleFrame::m_noseStep`, 40 to 75 mm, and the grille and the lamps sit above that shelf. `Grille::MESH` is a
honeycomb below a dark bar, with a vent on either side where the nose steps back. `Bumper::RUGGED` is a dark block set
into the paint with a mouth and fog lamps, crossed by a steel blade at the front and with a steel skid at the rear.

**Bonnets.** Two straight creases run through each half of the bonnet, from the foot of the windscreen to the nose, and
draw together on the way. `VehicleFrame::m_pressed` is how far the middle stands above the outermost strip: 24 mm on
cars, 34 mm on a pickup. `Hull::cover` takes the strip between two creases, so that each strip has normals of its own,
as the surfaces of a side do. The wing beside the bonnet reaches 8 mm under the shoulder, so that no light falls between
two edges whose corners differ.

**Head lamps.** Lamps with lenses are a flat cover with one flat piece for each lens in front of it. The rest is drawn
by `drawHeadLamp`, which follows the look into the lamp: a black housing 50 mm deep with ribs at its back, a strip of
light 8 mm behind the cover, and for each lens a ball of glass in a barrel with a ring of metal. Older lamps are bowls
of chrome with a shield before the bulb. What such a piece mirrors is added as light of its own, because the cover in
front keeps the normal of the body. From level 3 on a lamp is one bright face.

**Tailgates and exhausts.** The tailgate of a pickup has a lip along its top, a field that is pressed out by 16 mm with
a shelf above it, and a black pod with the handle and the brake lamp. Exhausts end where they are seen: through the
face of a painted or a rugged bumper, 34 mm proud of it, or below the edge of any other. The insides and the cladding of
wheel arches stop at the lower edge of the body, which rises towards the nose and the tail.

**Engines.** `engineOf` builds one of five engines around its crankshaft, after photographs of real ones:

| `Engine` | Stands | What is seen of it |
|---|---|---|
| `COVERED_FOUR` | Across | A light cover with a black panel, four coils and a heat shield |
| `OPEN_FOUR` | Across | A painted cam cover with ribs, a timing cover, curled intake pipes and four exhaust pipes |
| `STRAIGHT_SIX` | Along | A long black cover, an air box across the nose and six exhaust pipes |
| `V_EIGHT` | Along | Two painted cam covers with eight curled intake pipes between them, a belt and an alternator |
| `DIESEL` | Along | An iron block with injector pipes, a turbocharger, a steel pipe to it and a fan |

`EngineMake` tells where its intake, its coolant pipes and its mount are, and `EngineBay` leads hoses there. The bay has
wings with bolted seams, spring towers, a firewall with an insulating mat, a brake booster, a battery, tanks, a radiator
with its fan and the panel with the lock. The engine is made smaller where a low or short nose has no room for it.
Everything stays 13 mm below the shut bonnet, and every piece touches the next one. Ribs stiffen the bonnet's inside.

What is under the bonnet is `Part::ENGINE`, which `VehicleRig::isCovered` names. It is drawn only while the bonnet or
the front bumper is open, sags or is gone, and only at levels 0 and 1, so a vehicle on the road does not pay for it.

**Proportions.** The usual vehicle of each body style takes its measures from a real one, in millimetres:

| Body style | Reference | Length, width, height | Wheelbase | Made |
|---|---|---|---|---|
| Coupe | Toyota GR86 | 4,265 × 1,775 × 1,310 | 2,575 | 4,300 × 1,800 × 1,280, 2,575 |
| Saloon | Škoda Octavia Mk4 | 4,698 × 1,829 × 1,468 | 2,686 | 4,700 × 1,830 × 1,460, 2,686 |
| Hatchback | Volkswagen Golf Mk8 | 4,284 × 1,789 × 1,456 | 2,636 | 4,280 × 1,790 × 1,460, 2,636 |
| Estate | Volvo V60 | 4,761 × 1,850 × 1,427 | 2,872 | 4,760 × 1,850 × 1,430, 2,872 |
| Off-roader | Mahindra Scorpio-N | 4,662 × 1,917 × 1,857, with roof rails | 2,750 | 4,660 × 1,920 × 1,800, 2,750 |
| Pickup | Toyota Hilux double cab | 5,320 × 1,885 × 1,815 | 3,085 | 5,320 × 1,880 × 1,820, 3,085 |
| Van | Ford Transit Custom | 5,050 × 2,032 × 1,964 | 3,100 | 5,050 × 2,030 × 1,970, 3,100 |
| Lorry | Isuzu N series | cab 1,995 wide, 2,250 high | by body | 6,700 × 2,020 × 2,330, 4,100 |

Photographs of these and of a BMW 3 Series, a Ford Ranger and a Land Rover Defender gave what cars of a kind have in
common: a sharp shoulder line under the windows and another above the sills, bumpers that stand out on what drives off
roads, handles over dark cups, mirrors about 24 cm wide, screens that bow around the front seats, pressed lines along
the bonnet, seams that curve around the rear arches, lamps in dark housings with projectors and strips of light, and
black cladding around the arches of off-roaders and pickups (`VehicleRecipe::m_cladding`). None of their emblems, names
or lamp signatures is copied.

**Cycles.** A cycle has no hull. `cycleFrameOf` gives its measures, among them the axis that its handlebars turn around
and the hinge of its rear wheel, and each style has a file that says what hangs on them:

| Body style | References | Of real ones | Made, as wheelbase and height of the saddle |
|---|---|---|---|
| Scooter | Honda PCX and ADV125, Yamaha Zuma 125 | Wheelbase 1,250 to 1,350, saddle 764 to 785 | 1,320, 785 |
| Racing bike | Honda RC51, Ducati Panigale V4 | Wheelbase 1,420 to 1,485, saddle 820 to 850, rake 23.5 to 24° | 1,430, 835, 24° |
| Dirt bike | Honda CRF450R, Kawasaki KX450, Yamaha YZ450F | Wheelbase 1,481, saddle 960, rake 27°, clearance 340 | 1,481, 955, 27°, 340 |
| Quad bike | Yamaha Kodiak 700 and YFM700R | Wheelbase 1,250 to 1,280, saddle 815 to 861 | 1,270, 845 |
| Bicycle | A road frame of 56 cm | Head tube 73.5° from level, seat tube 560, wheels of 700C | 990, 960, 73.5° |

Lengths are in millimetres. The outlines of fairings, tanks, saddles, mudguards, frames and swing arms follow
photographs of real ones from the side, from Open Images; none of their names, emblems or lamp signatures is copied, and
the scooter is a classic shape of its own. Four things make the bodywork:

| Tool | Makes | For |
|---|---|---|
| `Skin` | A smooth surface through lines from the tail to the nose, some of them sharp edges | Tanks, saddles, mudguards, a scooter's body |
| `Cutout` | A sheet cut to an outline with rounded corners and holes, with a thickness and a rounded edge, bent by a function | Fairings, side panels, frames, swing arms, number plates, sprockets |
| `Pod` | A smooth body through a few cuts of the shape of a superellipse | Castings, brake levers, mirrors, small housings |
| `addShell` | A thin panel through the points that a function gives | Screens, stripes, chain guards |

Every place is written down for the usual cycle of its style. `CycleSpace` takes it to one whose sliders are moved:
`onBody` for what is fixed to the frame, and `onHead` for what turns with the handlebars. Whatever is on a cycle is held
by something: a mudguard by its stays, a number plate by its arm, a silencer by its strap and its pipe. The tests take
every cycle apart into its connected pieces and look for one that touches no other (`TestSupport::loosePiecesOf`).

Forks, frames, chains, brake discs and exhausts are metals of their own (`Metal`), which the shader draws: brushed
aluminium, gold, black paint, steel that heat has coloured, the links of a chain and the holes of a disc.

What a car has as parts, a cycle has too where it makes sense: the handlebars are `Part::STEERING_WHEEL`, the lid under
the saddle of a scooter is `Part::BOOT`, the number plate and a quad bike's guard are bumpers, and mirrors hang on the
handlebars or on the fairing. `Part::CRANKS` turns with the rear wheel of a bicycle. Forks and arms follow the wheels as
the springs give (`HubKind::FORK` and `HubKind::ARM`), and so does the axle of a quad bike. The chosen numbers and parts
that a cycle does not have, such as the bonnet, change nothing, and the editor does not show them.

Liveries are fitted to the size of a cycle: stripes are as wide against its bodywork as on a car, and the upper half
begins where its paint is divided in two halves of about the same size.

**Boats.** Three groups by what drives them: rowed, with an engine, and sailed. Each style follows real ones:

| Body style | References | Of real ones | Made |
|---|---|---|---|
| Rowing boat | Clinker dinghies of 12 feet | 3.66 to 3.71 by 1.30 to 1.70 | 3.70 by 1.44 |
| Kayak | Prijon Seayak, Valley Etain | 5.00 to 5.30 by 0.54 to 0.57 | 5.00 by 0.54 |
| Jet ski | Sea-Doo GTI 130 and Spark | 2.83 to 3.32 by 1.17 to 1.25, 196 to 335 kg | 3.30 by 1.22, 330 kg |
| Inflatable boat | Highfield Classic 380 and 420 | 3.80 to 4.21 by 1.70 to 2.10, tubes of 0.43 | 3.84 by 1.99 |
| Motor boat | Sea Ray SPX 190 Outboard | 6.65 by 2.54, 1,250 to 1,490 kg, V of 19° | 5.80 by 2.35, 1,020 kg |
| Sailing dinghy | Wayfarer | 4.82 by 1.86, mast 6.8, sails 8.8 and 2.8 m² | 4.80 by 1.85, 6.5, 7.9 and 2.4 m² |
| Catamaran | Hobie 16 | 5.05 to 5.11 by 2.41, mast 7.9 to 8.1, sails 13.8 and 5 m² | 5.04 by 2.41, 8.1, 12.4 and 3.1 m² |
| Sailing yacht | J/22, Beneteau First 210 | 6.2 to 6.86 by 2.44 to 2.48, draught 1.17, sails 12.7 and 10.3 m² | 6.90 by 2.45, 1.28, 11.8 and 10.9 m² |

Lengths are in metres, without crews. Decks, fittings and rigs follow photographs from Open Images; no names, emblems or
class marks are copied.

`BoatHull` is drawn as a boatbuilder draws one: curves along the hull say how wide and how high its upper edge, its
chine and its keel are (`HullLines`), and between these its sides bend evenly or meet at a sharp edge. The same surface
gives the outside, the inside, the planks, the stripes, where a seat ends, the pieces that the water lifts (`HullPatch`)
and the room that no water gets into (`HullRoom`). Its height above the water is not chosen: `waterlineOf` finds how
deep it lies with its load. `boatPlanOf` places everything on it.

The rig has parts of its own for what moves: the motor or the jet, propeller, rudders, oars or paddle, boom, mainsail,
jib and the ropes of the mainsheet, which stretch from the hull to the boom wherever that is. `VehiclePlace::m_boat`
says where they are. The shader bellies a sail by `m_mainFill` and `m_jibFill`, so a sail that goes about needs no new
mesh. Oars, sails and booms move at every level of detail, because they are seen to from any distance.

What a car has as parts, a boat has where it makes sense: a jet ski's mirrors come off, dents and scratches work as on
cars, and a motor boat has a wheel, a screen, lamps and a number at its bow. Rails, cleats, blocks and stays all touch
what holds them, which the same test as for cycles sees to.

**Aircraft.** Eight styles in four groups, two of each. Each follows real ones:

| Body style | References | Of real ones | Made |
|---|---|---|---|
| Light helicopter | Airbus H125 | 10.93 long, 3.14 high, rotor 10.69, 2,250 kg | 10.9, 3.3, 10.7, 2,250 kg |
| Transport helicopter | Leonardo AW139, Sikorsky UH-60 | 13.5 to 15.4 long, 5.0 to 5.1 high, rotors 13.8 to 16.4 | 15.4, 5.1, 16.4, 7,800 kg |
| Airliner | Airbus A320 | 37.57 long, 35.80 across, 11.76 high, fuselage 3.95 wide | 37.4, 35.3, 11.7, 66,000 kg |
| Regional airliner | ATR 72-600, De Havilland Dash 8 | 27.2 to 32.8 long, 27.1 to 28.4 across, propellers 3.9 to 4.1 | 29.4, 28.1, 24,000 kg |
| Fighter | F-16 | 15.03 long, 9.45 across, 5.09 high | 14.4, 9.4, 5.1, 11,500 kg |
| Twin fighter | F/A-18 | 17.1 to 18.3 long, 11.4 to 13.6 across, 4.7 to 4.9 high | 17.1, 12.4, 4.8, 19,500 kg |
| Floatplane | De Havilland Canada DHC-2 on floats | 10.1 long, 14.63 across, 2,540 kg | 9.3, 14.6, 2,540 kg |
| Flying boat | Canadair CL-415, Consolidated PBY | 19.5 to 19.8 long, 28.6 to 31.7 across | 19.6, 28.5, 16,500 kg |

Lengths are in metres. Outlines, windows, doors, engines and undercarriages follow photographs from Open Images; no
names, badges, airlines or air forces are copied.

Aircraft are drawn as their builders draw them. `aircraftPlanOf` says at which station and height everything is.
`Fuselage` is a skin around four lines, for its width, its top, its widest place and its underside; places on it are a
station and a turn around it, so windows, doors and lids lie on it wherever a slider moves it. `Wing` runs straight
between cuts that each have a place, a chord, a thickness and a twist, and gives the wing, the tail and the blades of
rotors alike. Flaps, ailerons, elevators and rudders are cut out of it as doors are out of a car, and turn. Joints
between the sheets and rows of rivets are drawn by the shader.

| Group | What belongs to it |
|---|---|
| Helicopters | A rotor head with its links, two to six blades that droop at rest, a tail rotor in the open or in a ring, skids or wheels, an exhaust, doors that open onto seats and a flight deck |
| Airliners | Two jets in nacelles with their fans, or two turbines with propellers of six blades; rows of windows, doors, wing tips that are plain, turned up or curved, legs that fold behind lids |
| Military jets | A canopy that opens onto a seat, one tail fin or two, intakes, nozzles of petals, and stores: tanks and missiles on pylons |
| Seaplanes | Floats on struts, or a hull with a step and floats at the wing tips; a round engine of nine cylinders or a slender turbine |

What moves is a part: rotors and propellers turn, blades blur into a disc when they are fast, flaps and undercarriage
come out for the landing, and `VehiclePlace::m_aircraft` says how far each is. Wings, tails, blades and propellers come
off in a crash. Red, green and white lamps shine at the wing tips and the tail, beacons flash, and the cabin windows of
airliners are lit with the lamps. An airliner is as long as eight cars, so `VehicleFrame::extent`
tells cameras and shadows how much room any vehicle takes.

`Livery::TAIL` paints the tail up to a slanting edge, as airlines do, and `Livery::CAMOUFLAGE` lays blotches over any
vehicle, in a size that suits it.

**Windows and seats.** The windows follow a photograph of a crossover from the side. Every pillar is a straight line up
the side of the cabin (`Cabin::upright`), the front window ends in a sharp corner behind the mirror, its top edge bends
down into the pillar beside the windscreen, and at any setting that edge is at least a quarter as long as the lower one.
Front doors take 60 % of the length of both doors of a side, and the roof of a saloon or a coupe falls no steeper than
its rear window goes on.

Seats are placed by the room there is (`interiorOf`): their backs lean less, then the seats move ahead, until they clear
the wall and the slanted window behind them; the back seat fits between the rear wheels, and beneath a low roof all
backs are shorter.

**Mirrors and rear doors.** The glass of a mirror takes the outline of its housing, a little inside the rim, and bows
outwards. On vans and lorries, whose mirrors are tall, a glass with a wider angle sits below a bar.

The rear doors of a van hang on two hinges each at the corners of the body. The right one has the handle and the left
one the plate. The doors of a lorry's box hang on four straps each and are locked by two rods with levers, whose ends
sit in catches on the frame. The box is open behind them, with rails along its walls.

**Interiors.** `interiorOf` places seats, steering wheel, dashboard, floor and rear wall, and everything else is built
around these. `cabinKindOf` tells which of four kinds of interior a body style has:

| Kind | Styles | Dashboard | Between the seats | Also |
|---|---|---|---|---|
| `CAR` | Saloon, hatchback, estate | A metal strip that dips below a wide screen, vents under it | A selector, cup holders and an arm rest | A screen for instruments |
| `SPORT` | Coupe | Round vents above a small screen and three knobs | A gear stick in a gaiter and a hand brake | A flat-bottomed wheel with metal spokes |
| `RUGGED` | Off-roader, pickup | A broad strip with upright vents, a grab handle and three knobs | Two levers | Grab handles |
| `CAB` | Van, lorry | A high shelf with a slot for papers, the gear lever on a pod | A bench for two | A shelf above the windscreen in the lorry |

The dashboard is one `Loft` with a hood over the instruments. Seats have a cushion and a back with bolsters, seams and
head rests on two rods. Door cards have a leather panel, a bright strip, an arm rest with switches, a pull, a pocket and
a speaker. Posts, sills, linings and a cloth roof close the cabin, and vans have a partition, boards along the walls and
boxes over the wheels. Instruments, map, stitching, cloth, carpet and wood are drawn by the shader (`FINISH_CABIN`,
`FINISH_SEAT` and `FINISH_SCREEN`), so level 1 keeps them for a fraction of the triangles.

**Levels of detail.** One set of rules with coarser settings makes all five:

| Level | Off by | Cells | Shut seams | Interior | Plates, handles, badges, grille bars | Wipers, edges of panes | Wheels |
|---|---|---|---|---|---|---|---|
| 0 | — | Finest | Real gaps | ✅ | ✅ | ✅ | Apart |
| 1 | 8 mm | 0.11 m | Real gaps | ✅ | ✅ | ❌ | Apart, 20 sides |
| 2 | 30 mm | 0.24 m | Painted | Dark glass | ❌ | ❌ | Apart, 14 sides |
| 3 | 80 mm | 0.40 m | Painted | Dark glass | ❌ | ❌ | Apart, 12 sides |
| 4 | 200 mm | 0.80 m | Painted | Dark glass | ❌ | ❌ | In the body, 8 sides |

The levels of cycles and boats follow the same rules. Level 1 leaves out bolts, cables, springs of stands and the teeth
of sprockets, level 2 also levers, brake discs, number plates and the lugs of tyres, level 3 makes forks, hubs and
engines of plainer pieces, and level 4 leaves out wires and other thin rods.

What a level is off by, `LEVEL_ERRORS`, is how far 95 % of the paint of level 0 is from it at most. The renderer takes
the coarsest level whose figure is smaller on the screen than `LodSettings::m_maxScreenError`.

A vehicle whose parts are all shut is one mesh with one entity at levels 0 and 1; only an open or damaged part takes the
vehicle apart. From level 2 on it is one mesh in any state.

`Vehicle::level` tells which level the last `update` chose. `Vehicle::screenErrorFor` gives the
`LodSettings::m_maxScreenError` that has the vehicle drawn at a given level where it stands, which the editor's *Level
of detail* sets; the drawing itself has no special case for it. The page counts levels from 1.

On *Automatic* the editor allows what `hiddenError` tells: the tier's `m_lodBias`, times the pixels that are drawn for
each pixel of the page's measure, which are 2.5 to 4 on most phones, and twice that for a vehicle that drives. A phone
draws level 1 where a screen on a desk draws level 0, for a third of the triangles and the same look.

**Resolution of the editor.** `PictureKeeper` draws at the smaller of two sizes. `DynamicResolution` follows the time of
the graphics processor on devices that tell it. `FramePace` follows the pictures themselves, for a device can be late
though its graphics processor says that it is not. When 60 a second are missed for two seconds, it takes the width and
the height down by as much as the lateness asks for, and by 8 % at least. Two such steps in a row that make pictures no
faster are taken back, because the display shows fewer or something else takes the time.

**Look table.** A texture of half floats holds a row of 1,576 texels for each vehicle: 62 for colours, finish, dirt and
lamps, 2 for where its lattice lies, and 1,512 for the lattice.

**Dents.** `DentField::push` moves the places of the lattice within the radius of a blow, less in the cabin than in the
nose and the tail, and gathers what is behind them, so that metal folds up in front of the cabin and does not pass
through itself. No place moves farther than 0.6 m. The shaders bend positions and normals by the lattice, on every
level, for glass and for shadows, through a quadratic B-spline over 27 places, whose slope has no corners. Where the
lattice is crumpled, `vehicleFolds` lays sharp ridges between hollows over the metal, and paint cracks off the ridges.
Lamps crack, and glass cracks and then falls out.

**How hard a blow counts.** `VehicleDamage::hit` follows crash tests: bumpers take 8 km/h without harm, and the front of
a car is crushed by about 0.6 m at 56 km/h, in proportion to the speed above that at which it takes no harm. A vehicle
takes 3.3 m/s without a mark, and each metre a second above that crushes 31 mm, two thirds of what a real car gives, so
that a vehicle drives on after a few crashes. The roof has no beam behind it and gives way from 1.2 m/s. Blows from
below meet the frame and count 0.45 of their speed. Each part near a blow is damaged by its depth; a lid that is damaged
by 0.45 no longer shuts, a bumper hangs down at the end that was hit, and at 1 a part comes off. What hangs on a part
that comes off, as a mirror does on its door (`RigPart::m_carrier`), comes off with it.

**Scratches.** Contacts that last tell how the bodies slide along each other. `ScrapeMap::scrape` draws streaks along
that way into 256 by 128 texels that hold the five sides of a vehicle as seen from outside: which way the scratches run,
how much of the paint they cover and how deep they are. Scratches go through the clear coat, which turns them white,
then to the primer and to the metal. `ScrapeAtlas` holds these texels for 16 vehicles of a kit; what is scraped after
those shows its dents only, until one of them is repaired.

**Damage to engine and wheels.** A blow near the engine that is deeper than 0.11 m, about as far as the radiator is
behind the bumper, damages the engine. `Engine` takes up to half of the power away with it. From 0.2 the engine loses
its coolant and gets hot under load; at 120 °C it holds back until it is at 110 °C, and above 130 °C it wears itself
out. From 0.35 it misfires, and at 1 it stops for good. A blow near a wheel turns it by up to 10 degrees, and the
vehicle pulls to that side and rolls worse.

**Top speed.** `topSpeedOf` is the least of where the power meets the drag, where the last gear ends and where the
limiter is: 250 km/h for a coupe, 180 km/h for a pickup, 170 km/h for a van and 110 km/h for a lorry. The recipe's
`topSpeed` moves the limiter, and the engine's throttle closes there.

**Riding.** A cycle has one wheel to an axle, and `Junk::Physics::LeanDesc` keeps it upright: it leans as far as the
turn that it steers for asks for, by 34 to 50 degrees at most, and steers no further than that lean can hold. `Traction`
keeps the engine from lifting the front wheel or spinning the rear one, as a careful rider does. Quad bikes have four
wheels and stay level.

What hits a wall or a car faster than 5 m/s, or tilts by more than 70 degrees, falls over: the balance is let go, and
the cycle slides and tumbles as a loose body does (`DrivenVehicle::isDown`). After a second, and once it slides no
faster than 1.5 m/s, the throttle picks it up where it lies, with its damage. Cycles have no crumple zones, and are
dented half as deep as cars are. A bicycle has no engine: its rider does not wear out, overheat or lose power.

**Water.** `WaveField` adds six trains of waves that run with the wind, longer the higher they are, and never higher
together than asked for. `WakeMap` is a square of 256 by 256 cells of 0.4 m around the player, in which hulls press
water away and heap it up; ripples spread from there and foam fades over some seconds. `Spray` holds up to 512 puffs of
drops that fly and fall back. `Lake` moves all of these on and has the wind come in gusts. It is the same water for the
physics and for the picture.

`WaterSurface` is a disc of rings that lies finest around the player and reaches 420 m, moved by the waves and by the
wake. Its shader mirrors the environment, the lamps and up to four boats, adds ripples from a small texture that is
worked out once, and shows foam. The room inside an open boat (`HullOpening`) is cut out of it. The lean shader of the
low tier has fewer ripples and no light through the crests.

**Afloat.** `FloatingHull` takes the pieces of the hull as columns. The water lifts each by as much of it as is under,
at the wave that it is in; rubs along it; pushes against it as far as it moves into the water, which lifts a fast hull
up until it glides; and holds the hull back by the waves that it makes, most at the speed where these are about as long
as the hull. From this alone follow how a boat lies, rolls, rides over waves, lifts its bow and stands up again when it
is tilted. Where a hull strikes the water fast, it throws spray to its sides.

`HullGear` pushes it on. A propeller or a jet pushes only as far as it is under water, and steers by turning. Oars and
paddles push in strokes (`Strokes`), harder at one side to turn. A fast boat banks into its turns, turns no harder than
its passengers could bear, and its crew holds against it when it rears up by more than 13 degrees.

**Sailing.** `foilForce` gives the lift and the drag of a blade in a flow, up to where it stalls and beyond. Rudder,
keel and sails are such blades, the first two in the water and the others in the wind that the moving boat feels. So a
boat sails to about 30 degrees from the wind, fastest across it, drifts a little sideways, and lies over.

A player has one key for it. The throttle hauls the sails in, and `SailTrim` holds them where they draw best, as a good
crew does; without the throttle they swing loose. The crew leans out against the heel and lets the sails out when a gust
is too strong. Out of the wind it sculls gently with the rudder, so that no one is ever stuck. What capsizes lies for a
second and a half, and the throttle rights it.

**Boats in crashes.** Boats run into quays, posts, rocks and each other, with the same dents and scratches as cars, and
bounce. The wall of the crash test stands high out of the water, since a jet ski jumps over a low one. What comes off
floats (`Afloat`). An engine that is damaged weakens as in a car.

**Flying.** `FlightGear` works out, for each step, what the air does and what a pilot would do with it. `Wings` lift by
the angle that they meet the air at, with the flaps out or in, up to the most that they can, and hold back the more they
lift. The engines push less the faster it goes, so the top speed is where they and the drag are even. `flightDragOf` and
`mostLiftOf` work the two unknowns out from the top speed and the slowest one that are known of real aircraft.

A pilot sits between the keys and the rudders. *Up* and *Down* ask for a climb, and the pilot finds the angle for it
that the speed allows; without them `HeightKeeper` levels out and holds that height. To the side the aircraft banks as
far as its height and its load factor allow, and the turn follows from the bank. Near the slowest speed the pilot no
longer climbs, so nothing stalls; without power it glides down, flares above the ground and touches down on its wheels.
The throttle of a plane stays where it was left. With it open and nothing else pressed, a plane takes off and climbs to
15 m by itself. Flaps and undercarriage look after themselves.

The rotor of a helicopter lifts along its mast, so to go anywhere it leans that way, by as much as the wanted speed
asks for; without a key it stops and hovers. In a curve it leans to the side as far as the turn needs, so it flies where
its nose points, and `m_heading` keeps the nose from swinging while it leans. `Controls::m_slide` moves it sideways
without turning. A helicopter that loses its tail rotor spins, and one that loses its blades falls.

On the ground `Undercarriage` springs each leg against what is below it, and holds it from sliding sideways. A seaplane
has a `FloatingHull` as boats have, for both floats or its hull, and leaves wakes. Aircraft fly up to 3,000 m above the
ground, and level out below that.

**Damage to aircraft.** What a crash tears off no longer lifts, pushes or steers: without one wing an aircraft rolls
over, without a propeller it is pulled to that side, and a dead engine leaves it to glide. An aircraft on its back or
its side is stood up by the throttle, as a cycle is.

**Places.** `trackPlaceOf` says where the test track has each vehicle: a road, a landing stage, a runway, a helipad or a
wide lake. `Airfield.slang` works out the runway, its markings and lamps, taxiways, grass, and the fields, woods and
roads of a country around it, for each pixel and without a texture. All of it repeats every `AIRFIELD_PERIOD` of
16,384 m, and `DrivenVehicle::move` puts an aircraft back by as much, so the country has no edge. The lake lies in the
same country: `shoreAt` gives its shore to the shader and, through `Course::setUp`, to the physics. Hangars, a tower,
windsocks, trees and rings to fly through stand around it. Haze hides what is farther away than 20 km.

**Mirrors.** The mirrors are not part of the chassis: they would stop a vehicle, or turn it around, before they broke.
`SideMirrors` casts the box around each along its way through every step, so that none skips past a thin post at any
speed. The first thing in the way knocks the mirror off, however slowly they meet. The mirror bounces back from it by
0.3 of its speed, loses 0.35 of its speed along it, and spins when it was hit at one end. What it hits is pushed by a
weight of 1.2 kg. A kinematic sensor on `m_looseLayer` stands for each mirror; by these, the mirrors of two vehicles
that pass each other are compared by the way that they go against each other in the step.

**Handling.** `massOf`, `dragOf` and `setupOf` derive a `VehicleDesc`. `chassisOf` builds convex shapes for the body,
the cabin and the load, or for the body, the handlebars and the upper halves of the wheels of a cycle, or for the
fuselage, the wings, the tail and the blades of an aircraft, and `Shape::ballasted` puts the centre of mass where an
engine and a floor put it, or a rider.

##### 8.3.2 API Contracts

| Name | Behaviour | Inputs (sample) | Output | Errors | Owner |
|---|---|---|---|---|---|
| `VehicleKit::create` | Prepares materials and the table | Renderer, scene, `MEDIUM`, 256 | Kit | `nullptr` when the device fails | Library / game |
| `VehicleKit::vehicle` | Makes a vehicle, sharing its shape | `{.m_body = VAN, .m_colour = 0x203C78}` | Vehicle | `nullptr` when the kit is full or the device fails | Library / game |
| `Vehicle::show` | Changes the look, and repairs when the shape changes | Another recipe | `true` | `false`, and the earlier look stays | Library / game |
| `Vehicle::screenErrorFor` | What to give `ForwardRenderer::setLodSettings` for a level | `3` | Pixels, above 0 | None; a viewer inside the vehicle sees level 0 whatever is set | Library / editor |
| `Vehicle::scrape` | Scratches | `{{0.9, 0.6, 1}, {0, 0, -0.3}, {1, 0, 0}, 0.2, 0.8}` | None | None; a kit remembers those of 16 vehicles | Library / game or `DrivenVehicle` |
| `Vehicle::hit` | Dents | `{{0.4, 0.5, 2.2}, {0, 0, -12}, 0.4}` | A bit for each part torn off | None | Library / game or `DrivenVehicle` |
| `setRecipeValue` | Sets one value by name, in its range | `"wheelSize"`, 0.5 | `true` | `false` for unknown names and values that are not finite | Library / editor |
| `recipeText`, `parseRecipe` | A recipe as text and back | A recipe | `body 6` and so on | `std::nullopt` after logging the line | Library / game |
| `WaterSurface::create` | Prepares the water, out of sight | Renderer, scene, `LOW` | Surface | `nullptr` when the device fails or the scene is full | Library / game |
| `Lake::setWeather` | Changes waves and wind | `{0.45, {8, 0, 0}, 0.25}` | None | None | Library / game |
| `readPart` | A part of a game's own | The text of an OBJ file | `ShapeMesh` | `std::nullopt` after logging the line | Library / game |
| `DrivenVehicle::create` | Puts a vehicle into a world | World, vehicle, place | Driven vehicle | `nullptr` when the world is full, or for a boat or a seaplane without a lake | Library / game |
| `DrivenVehicle::move` | Moves a vehicle that drives or flies on, where a world begins again | `{0, 0, -16384}` | None | None | Library / game |
| `Showroom::show` | Chooses the place around a vehicle | `Setting::DAY`, `Ground::AIRFIELD` | `true` | `false` after logging, and the earlier place stays | Library / editor |

The text of a recipe has a line for each value that is not the usual one:

```json
{
  "example": ["body 6", "wheelSize 0.3", "colour 2112632", "part snorkel 1"],
  "meaning": "a van with large wheels, painted 0x203C78, with the part `snorkel` on its bonnet"
}
```

- A game shows forty taxis → forty calls of `vehicle` with one recipe → one shape, and one row each.
- A player paints a car → `show` with another `m_colour` → the row is written and no mesh is built.
- A car hits a post at 50 km/h → `advance` returns the bit of `BUMPER_FRONT` → the bumper lies on the road.

Names in a recipe's text are not renamed. New values are added with a default that keeps older vehicles as they were.

##### 8.3.3 Data Model

| Data | Where | Written by | Kept |
|---|---|---|---|
| Recipe text | Games: wherever they keep it. The page: `localStorage`, and files the player saves | `recipeText` | Until the player removes it |
| Shapes | Graphics memory | `VehicleKit` | While a vehicle uses them |
| Look table | Graphics memory | `Vehicle` | As long as the kit |

##### 8.3.4 Flows

```mermaid
sequenceDiagram
    autonumber
    participant G as Game
    participant D as DrivenVehicle
    participant W as PhysicsWorld
    participant V as Vehicle
    loop each step of 1/60 s
        G->>D: drive(controls, seconds)
        G->>W: step(seconds)
        G->>D: advance(seconds)
        D->>W: castShape (each mirror)
        opt something is in the way
            D->>V: takeOff(mirror)
            D->>W: createBody (loose mirror)
        end
        D->>W: contactEvents()
        opt a contact is faster than walking
            D->>V: hit(blow)
            V-->>D: bits of the parts torn off
            opt a part came off
                D->>V: takeOff(part)
                D->>W: createBody (loose part)
            end
        end
    end
    G->>D: draw(seconds, viewer, pixelsPerMetre, share)
    D->>V: update(place between two steps)
```

*A step with a crash.*

1. The game passes on what the driver does.
2. It steps the world.
3. `advance` takes over the new place of the chassis and the wheels.
4. It looks along the way of each mirror in this step.
5. A mirror that meets something leaves the rig where they touch.
6. It becomes a body of its own on `m_looseLayer`, which vehicles drive through.
7. `advance` looks for contacts of the chassis in this step.
8. A fast one becomes a blow. The approach speed is shared between the two bodies by their masses. One that slides
   becomes a scrape.
9. The vehicle dents, is scratched and says what came off.
10. The part leaves the rig and keeps its dents.
11. It becomes a loose body as well.
12. For each picture the game says how far time is between two steps.
13. The vehicle is shown there, at the level that its size on the screen asks for.

```mermaid
stateDiagram-v2
    [*] --> Fixed
    Fixed --> Gaping: damage of 0.45
    Fixed --> Off: damage of 1
    Gaping --> Off: damage of 1
    Gaping --> Fixed: repair
    Off --> Fixed: repair
```

*A part that can come off.*

##### 8.3.5 Integration Points

JunkEngine, in `engine/Physics`:

1. **[New]** `Shape::ballasted` moves a shape's centre of mass, and `Shape::centerOfMass` tells it.
2. **[New]** `WheelDesc::m_grip` and `m_inertia`, `VehicleDesc::m_shiftUpRpm`, `m_shiftDownRpm` and `m_linearDamping`.
3. **[Modified]** `AxleDesc::m_antiRollStiffness` acts in newtons per metre as documented. It was handed to Jolt in
   another unit, which made bars far stiffer than asked for. The default goes from 1,000 to 15,000 N/m.
4. **[Modified]** `ContactEvent::m_point` is the middle of the contact, not one of its corners, so that a car that hits
   a wall squarely dents in the middle.
5. **[New]** `ContactEvent::m_slide` and `m_radius` tell how the bodies slide and how wide they touch.
   `PhysicsWorld::reportLastingContacts` has a body's contacts reported in every step that they last.
6. **[New]** `WheelDesc::m_damping`, `VehicleDesc::m_engineInertia`, `m_engineDamping` and `m_clutchStrength`. Jolt's
   own values take 5 to 20 % off the top speed that power and drag give.
7. **[Modified]** A wheel whose tyre touches something steeper than 80 degrees stands on what is below its middle. It
   took a wall beside it for the ground, and held the vehicle away from it.
8. **[New]** `AxleDesc::NO_WHEEL` makes an axle with one wheel, and `VehicleDesc::m_lean` keeps a vehicle on wheels in a
   line upright, leaning into its turns and on its line. `Vehicle::setBalancing` lets it fall.
9. **[New]** `VehicleDesc::m_shiftSeconds`, and `Shape::gyrationRadii`, which tells how far the mass of a shape is from
   its middle.

JunkEngine, for browsers:

10. **[Modified]** `ShaderCompiler::NagaTranslator` puts `diagnostic(off, derivative_uniformity);` before the WGSL it
   writes. SPIR-V lets a shader take derivatives inside a branch, as the shaders of vehicles do for cracks, lamps and
   liveries; browsers refuse it without that line.
11. **[Modified]** `DynamicOcclusion.slang` and `ClusteredDecals.slang` have no `continue` in their loops. naga 30.0.2
   turns such a loop into one that never ends, which its own validation accepts and Chromium's compiler refuses.
   `Pbr.slang` has three more, in its variants with lightmaps, hair and skin, which nothing here uses.

MakersDozen:

12. **[New]** `runtime/CMakeLists.txt` adds `Lighting`, `Vehicles`, `Water` and `Driving`; `examples/CMakeLists.txt` adds
    `VehicleCreator` and `VehicleGame`.
13. **[Modified]** `StudioLight` calls `BakedLight`.

##### 8.3.6 Configuration and Feature Gating

| Setting | Default | Meaning |
|---|---|---|
| `VehicleKit::create`, `tier` | — | Low: a shader with fewer steps, and a painted shadow under the vehicle |
| `LodSettings::m_maxScreenError` | The engine's | Larger for coarser levels nearer by; dense displays hide more (§8.3.1) |
| `LodSettings::m_fadeBand` | The engine's | 0 is recommended (§10.3) |
| `DrivingSettings::m_damage`, `DrivenVehicle::setDamage` | 1 | 0 for vehicles that take no damage, 0.6 for sturdy ones, 1.5 for real ones |
| `vehicle-creator --quality` | The device's tier | Low, medium or high |

### 9. Failure Scenarios and Edge Cases

| Scenario | Detection | Handling / Fallback | User-visible effect | Metric |
|---|---|---|---|---|
| The browser has no WebGPU, or no adapter | The page asks for an adapter before it loads the program | Nothing is loaded | A sentence that says so | None |
| More vehicles than the kit's capacity | `VehicleTable::takeRow` | `vehicle` returns `nullptr` | The game has a vehicle less | Error log |
| The physics world is full | `PhysicsWorld::createBody` | `DrivenVehicle::create` returns `nullptr`; a part that comes off gets no body | The part disappears | Error log |
| A value out of range or not finite | `setRecipeValue` | Brought into range, or refused | None | None |
| A line of a saved recipe cannot be read | `parseRecipe` | The recipe is refused | The editor says so and keeps its vehicle | Error log with the line |
| A recipe names a part the game did not bring | `VehicleStore::design` | The vehicle is built without it | The part is missing | None |
| An OBJ file with errors or without faces | `readPart` | Refused | The editor says so | Error log with the line |
| A crash with several contacts in one step | `DrivenVehicle::advance` | Each dents; no place moves farther than 0.6 m | None | None |
| A blow slower than 3.3 m/s | `VehicleDamage::hit` | No dent; only mirrors come off | None | None |
| More than 16 vehicles of a kit are scraped | `ScrapeAtlas::takeTile` | Those that come later show no scratches until another is repaired | None | None |
| Two vehicles knock off each other's mirrors, and the first is moved on before the second | `SideMirrors::advance` | The sensor of a mirror that is off stays for one step more | Both lose theirs | None |
| Many vehicles fade between levels at once | — | `m_fadeBand` of 0 | Levels change at once | Draw calls (§13.1) |
| A cycle lies on its side, or on its saddle | `DrivenVehicle::isDown` | The throttle picks it up, heading where it headed, on the ground below it | The editor says so | None |
| A boat or a seaplane without a lake | `DrivenVehicle::create` | Refused | The game has a vehicle less | Error log |
| A boat capsizes, or lands on its head after a jump | `DrivenVehicle::isDown` | The throttle rights it after 1.5 s | The editor says so | None |
| A sailing boat points straight into the wind, or there is none | `HullGear` | The crew sculls at up to 2 km/h and turns the boat | It creeps on | None |
| More than four boats are near | `WaterSurface::MOST_OPENINGS`, `MOST_MIRRORS` | The others have water inside and no mirror image | Seen only close up | None |
| A boat runs out of the wake map | `WakeMap::follow` | Its wake is not kept; it floats on as before | No wake far away | None |
| An aircraft lies on its back, or on its side | `DrivenVehicle::isDown` | The throttle stands it up after 1.5 s | The editor says so | None |
| An aircraft climbs on and on | `FlightGear` | It levels out below 3,000 m | It climbs no more | None |
| An aircraft flies out of the country | `TestTrack` | It is moved back by a whole period, and sees the same | None | None |
| A seaplane comes down on land | `Course`, `TestTrack::renew` | It slides on its floats; *Repair* puts it back on the water | It lies ashore | None |
| Long frames | `FramePace`, `DynamicResolution` | A lower resolution, down to half; back where that does not help | Slightly softer picture | None |
| The frame is longer than four steps | `FixedStepAccumulator` | Time is dropped | The game slows down instead of stopping | None |

### 10. Cross-Cutting Concerns

#### 10.1 Consistency

Single-threaded. What a call changes is seen in the next picture. A shape that no vehicle uses any more is released with
the last one that did.

#### 10.2 Availability and Resiliency

`Vehicle::show` prepares the new shape before it lets go of the old one, so a failure keeps the vehicle as it was.

#### 10.3 Performance

Triangles of a vehicle as `VehicleRecipe{}` describes it, for each body style:

| Body style | Level 0 | Level 1 | Level 2 | Level 3 | Level 4 | Length, width, height in metres |
|---|---|---|---|---|---|---|
| Coupe | 65,816 | 23,352 | 4,510 | 1,388 | 980 | 4.30, 1.80, 1.28 |
| Saloon | 76,416 | 24,954 | 4,748 | 1,456 | 1,040 | 4.70, 1.83, 1.46 |
| Hatchback | 74,898 | 24,626 | 4,622 | 1,376 | 1,004 | 4.28, 1.79, 1.46 |
| Estate | 76,538 | 25,288 | 4,750 | 1,448 | 1,056 | 4.76, 1.85, 1.43 |
| Off-roader | 80,796 | 26,714 | 4,828 | 1,486 | 1,042 | 4.66, 1.92, 1.80 |
| Pickup | 81,272 | 25,490 | 4,740 | 1,474 | 1,026 | 5.32, 1.88, 1.82 |
| Van | 84,140 | 28,266 | 5,092 | 1,522 | 962 | 5.05, 2.03, 1.97 |
| Lorry | 101,130 | 28,820 | 8,302 | 1,792 | 1,156 | 6.70, 2.02, 2.33 |
| Scooter | 56,064 | 20,145 | 6,014 | 2,859 | 1,731 | 1.90, 0.72, 1.24 |
| Racing bike | 73,318 | 23,246 | 7,322 | 2,737 | 1,449 | 2.05, 0.80, 1.13 |
| Dirt bike | 67,520 | 21,543 | 7,324 | 2,863 | 1,465 | 2.17, 0.84, 1.29 |
| Quad bike | 81,430 | 28,951 | 9,676 | 4,026 | 1,454 | 1.99, 1.16, 1.19 |
| Bicycle | 30,464 | 11,212 | 3,936 | 2,352 | 1,516 | 1.67, 0.71, 1.03 |
| Rowing boat | 11,711 | 4,920 | 1,064 | 741 | 549 | 3.70, 1.44, 0.74 |
| Kayak | 12,966 | 4,982 | 880 | 506 | 322 | 5.00, 0.54, 0.35 |
| Jet ski | 16,299 | 6,747 | 1,649 | 1,046 | 722 | 3.30, 1.22, 1.06 |
| Inflatable boat | 26,693 | 10,554 | 2,314 | 1,459 | 980 | 3.84, 1.99, 1.09 |
| Motor boat | 45,081 | 14,692 | 2,709 | 1,950 | 1,330 | 5.80, 2.35, 1.20 |
| Sailing dinghy | 17,804 | 5,791 | 1,754 | 861 | 484 | 4.80, 1.85, 6.53 |
| Catamaran | 14,288 | 5,280 | 1,716 | 964 | 632 | 5.04, 2.41, 8.09 |
| Sailing yacht | 43,583 | 16,029 | 4,348 | 2,115 | 1,022 | 6.90, 2.45, 8.78 |
| Light helicopter | 49,823 | 17,344 | 2,510 | 1,784 | 1,310 | 13.72, 10.70, 3.29 |
| Transport helicopter | 87,729 | 27,759 | 4,679 | 2,787 | 2,082 | 19.03, 15.63, 5.46 |
| Airliner | 54,274 | 20,162 | 6,951 | 3,401 | 1,919 | 37.40, 35.27, 11.72 |
| Regional airliner | 44,776 | 16,727 | 5,851 | 2,689 | 1,959 | 29.40, 28.10, 8.02 |
| Fighter | 30,320 | 12,655 | 4,027 | 2,227 | 1,529 | 14.35, 9.40, 5.07 |
| Twin fighter | 34,808 | 15,800 | 5,080 | 2,742 | 1,864 | 17.10, 12.36, 4.79 |
| Floatplane | 67,495 | 24,373 | 4,618 | 2,186 | 1,499 | 9.26, 14.64, 3.58 |
| Flying boat | 55,751 | 22,921 | 7,009 | 3,529 | 2,481 | 19.60, 28.50, 7.01 |

The heights of boats and seaplanes are above the water, to the masthead where there is one, and helicopters are measured
with the blades of their rotors. The water around boats has 22,000 triangles, 8,000 on the low tier.

While the bonnet is open or gone, an engine and its bay come on top, more or less by body style:

| Engine | Level 0 | Level 1 |
|---|---|---|
| Covered four | 35,116 to 36,080 | 13,557 to 13,881 |
| Open four | 32,170 to 33,048 | 11,243 to 11,567 |
| Straight six | 33,325 to 35,440 | 11,618 to 12,589 |
| V8 | 35,762 to 37,870 | 13,709 to 14,667 |
| Diesel | 30,322 to 32,422 | 12,317 to 13,227 |

The times below were measured on four cores of a server with a software renderer, which says nothing about the time a
graphics processor takes (Q2).

| Work | Time |
|---|---|
| A picture of 1021 by 2031 pixels with one vehicle, in the studio | 0.35 s at level 0, 0.31 s at level 1 |
| The same at night | 0.35 s at level 0, 0.31 s at level 1 |
| Building a shape at all levels | 55 to 69 ms; the first of a kit, with its shaders, 167 to 188 ms |
| Moving 144 vehicles on, with their levels and lamps | 0.18 to 0.24 ms |
| A step of the physics with 73 vehicles, 25 of them driving, with their drivers | 0.6 ms on average, 5.4 ms at most |
| Watching the mirrors of these 73 vehicles, in that step | 0.2 ms |
| A picture of 1021 by 2031 pixels with one boat on the lake | 0.42 to 0.53 s, against 0.37 to 0.63 s for a car on its road |
| A step of the physics with 1 and with 8 fast boats | 0.05 ms, 0.4 ms |
| Moving the lake on, with its wakes and spray | 0.4 ms |
| Handing the lake to the graphics processor | 0.5 ms |
| A picture of 1021 by 2031 pixels with one helicopter, airliner or jet on the airfield | 0.35 to 0.41 s, against 0.44 to 0.46 s for a car on its road |
| The same with one floatplane on the lake | 0.68 s |
| Building the shape of an aircraft at all levels | 18 to 137 ms |
| A step of the physics with one helicopter, airliner or jet, and with one seaplane | 0.02 ms, 0.04 ms |

144 vehicles of eight shapes on a square grid, drawn once:

| Fade band | Draws | Draw calls | Draws that fade |
|---|---|---|---|
| 0.25 | 1,174 | 806 | 691 |
| 0.10 | 928 | 389 | 247 |
| 0 | 784 | 139 | 0 |

A draw that fades is a call of its own, and shows its two levels through a pattern of dots for as long as the camera
keeps its distance. **Recommendation:** a fade band of 0, as both examples have. Wider ones suit games whose camera
never rests and which show few vehicles.

How the usual vehicle of each body style drives, on a level road, a cycle with its rider:

| Body style | Mass | 0 to 100 km/h | Top speed | Braking from 100 km/h |
|---|---|---|---|---|
| Coupe | 1,450 kg | 7.1 s | 250 km/h | 40 m |
| Saloon | 1,550 kg | 10.6 s | 233 km/h | 41 m |
| Hatchback | 1,250 kg | 10.6 s | 213 km/h | 40 m |
| Estate | 1,650 kg | 10.1 s | 238 km/h | 41 m |
| Off-roader | 2,100 kg | 11.4 s | 202 km/h | 41 m |
| Pickup | 2,100 kg | 11.7 s | 180 km/h | 40 m |
| Van | 2,000 kg | 18.6 s | 170 km/h | 40 m |
| Lorry | 4,200 kg | 34.7 s | 110 km/h | 43 m |
| Scooter | 205 kg | 5.4 s to 50 km/h | 100 km/h | 46 m from 99 km/h |
| Racing bike | 275 kg | 3.8 s | 299 km/h | 49 m |
| Dirt bike | 190 kg | 5.9 s | 140 km/h | 51 m |
| Quad bike | 375 kg | 9.4 s | 110 km/h | 43 m |
| Bicycle | 84 kg | 13.5 s to 30 km/h | 41 km/h | 9 m from 40 km/h |

How the usual boat of each body style goes on still water, with its crew, and a sailing boat across a wind of 4.5 m/s:

| Body style | Mass | Gathers way | Top speed | Loses half of it in |
|---|---|---|---|---|
| Rowing boat | 185 kg | 2.5 s | 6 km/h | 7 m |
| Kayak | 106 kg | 3 s | 8 km/h | 9 m |
| Jet ski | 410 kg | 1.8 s to 40 km/h | 93 km/h | 114 m |
| Inflatable boat | 330 kg | 3.0 s to 40 km/h | 63 km/h | 57 m |
| Motor boat | 1,180 kg | 5.3 s to 40 km/h | 63 km/h | 88 m |
| Sailing dinghy | 270 kg | 5 s | 9 km/h, 24 km/h at 8 m/s | — |
| Catamaran | 235 kg | 5 s | 15 km/h, 32 km/h at 8 m/s | — |
| Sailing yacht | 1,250 kg | 11 s | 7 km/h, 10 km/h at 8 m/s | — |

The sailing boats come to within 30 degrees of the wind at 60 to 65 % of the speed that they make across it, 53 % for
the catamaran. None capsizes at full throttle in turns through waves of 0.5 m.

How the usual plane of each body style flies from a level runway or a calm lake, with the throttle open:

| Body style | Mass | Is 1 m up after | At | Climbs | Top speed | Turns around in |
|---|---|---|---|---|---|---|
| Airliner | 66,000 kg | 935 m, 27 s | 241 km/h | 11 m/s | 650 km/h | 167 s |
| Regional airliner | 24,000 kg | 793 m, 26 s | 200 km/h | 7 m/s | 520 km/h | 118 s |
| Fighter | 11,500 kg | 306 m, 9 s | 269 km/h | 99 m/s | 1,470 km/h | 72 s |
| Twin fighter | 19,500 kg | 336 m, 10 s | 253 km/h | 68 m/s | 1,400 km/h | 74 s |
| Floatplane | 2,540 kg | 448 m, 25 s | 101 km/h | 3 m/s | 250 km/h | 42 s |
| Flying boat | 16,500 kg | 531 m, 24 s | 142 km/h | 4 m/s | 345 km/h | 79 s |

The climb is the best of the first 18 s, while the plane still gathers speed. After 100 s with the throttle open the
planes flew at 92 to 98 % of these top speeds. The light helicopter weighs 2,250 kg, climbs at 9 m/s, flies at up to
245 km/h and turns around in 15 s; the transport helicopter 7,800 kg, 9 m/s, 295 km/h and 18 s. Without power every
plane glides down, flares and comes to rest whole, from 173 to 196 km/h within 160 to 285 m of runway, and on the lake
from 88 and 125 km/h.

#### 10.4 Scalability

A new body style is an enumerator, a row of measures in `VehicleFrame.cpp`, one in `StyleDriving.cpp` and a line in
`VehicleRecipe.cpp`; a new cycle has its measures in `CycleFrame.cpp` and a file for its body; a new boat has its lines
and its places in `BoatPlan.cpp`, a file for its body and a row in `BoatDriving.cpp`; a new aircraft has its own in
`AircraftPlan.cpp`, a file for its body and a row in `FlightDriving.cpp`; a new grille or lamp is an enumerator and a
function in `Fittings.cpp`. Traffic grows by vehicles, not by shapes: eight shapes in many colours look varied and are
drawn in few calls.

#### 10.5 Resource Footprint

A row of the look table is 12,608 bytes, so 256 vehicles take 3.2 MB, and the scratches of a kit take 2 MB more. There
are no data files.

The page with the WebGPU backend, built for release, and compressed with `gzip -9`:

| File | Size | Compressed |
|---|---|---|
| `vehicle-creator.wasm` | 6.43 MB | 2.01 MB |
| `vehicle-creator.js` | 88 KB | 22 KB |
| `vehicle-creator.html` | 70 KB | 20 KB |

#### 10.6 Security and Privacy

No new security or privacy concerns: the page sends nothing and keeps vehicles in the browser. Recipes and OBJ files are
text from players; both readers check every number and index and refuse what they cannot read.

### 11. Backward Compatibility and Migration

The character libraries keep their interfaces, and `StudioLight` bakes the same light as before. The one change that
existing applications notice is the anti-roll bar (§8.3.5): one that set `m_antiRollStiffness` by feel finds its
vehicles softer in curves and has to choose a value in newtons per metre.

### 12. Rollout and Rollback

1. The changes to JunkEngine go to its mainline first.
2. `MD_JUNK_ENGINE_GIT_TAG` names that commit, and the libraries and examples go to this repository's mainline.
3. GitHub Pages serves the page at `/makers-dozen/VehicleCreator/`, beside the character creator. `web/release` holds
   the build shown there, and `tools/Pages/assemble_site.py` puts it together with `web/licences.txt` whenever one of
   them changes on `mainline`. Reverting the commit brings the page before back.

Rollback is having `StudioLight` bake its light by itself again and removing the six `add_subdirectory()` lines;
nothing else depends on them. JunkEngine's additions can stay.

### 13. Observability

#### 13.1 Metrics

N/A — libraries and samples without telemetry. `VehicleKit::shapeCount`, `Vehicle::triangles` and the renderer's own
counts of draws and calls tell a game what its vehicles cost.

#### 13.2 Alarms

N/A — no service.

#### 13.3 Logging

Failures log `<operation>Failed: reason=...` under the tags `Vehicles`, `Driving`, `VehicleCreator` and `VehicleGame`.

### 14. Test Plan

The tests run with `ctest`. Those called integration need a Vulkan device, for which a software renderer will do, and
skip themselves without one.

| # | Level | Priority | Scenario | Expected result | Covers |
|---|---|---|---|---|---|
| T1 | Unit | P0 | `VehicleRecipeTest`: every value at both ends, out of range, not finite, unknown; text and back | In range, or refused; the same recipe | FR-1, FR-3, §9 |
| T2 | Unit | P0 | `VehicleFrameTest`: every style with every slider at both ends | Wheels in their arches, windows above the waist, nothing under the road; sizes of real vehicles | FR-1, FR-13 |
| T3 | Unit | P0 | `VehicleShapeTest`: every style, part and level | Finite, wound outwards, symmetric, coarser from level to level, and off by what `LEVEL_ERRORS` says; level 1 keeps plates, lamps and grilles; lamps and grilles are in front of the paint; cladding is black at every level; seats are inside the cabin; the front windows are between straight pillars; the doors have sharp lines above and below; what drives off roads has a nose behind its bumper; bonnets have creases that draw together, and no cracks beside them; lenses are in front of their lamps; a tailgate has its shelf; exhausts are seen from behind; the glass of mirrors follows their housing; rear doors turn around their hinges and clear the body; from the eyes of the driver, and from the middle of a van's load room, fewer than 0.4 % of all looks meet a gap; the driver sees the road and most of the instruments, and has room; floors, the underside and the insides of the arches are hidden | FR-2, FR-4, FR-6, FR-13, FR-16 |
| T19 | Unit | P0 | `CycleShapeTest`, `VehicleShapeTest` and `VehicleFrameTest` with cycles, `CutoutTest`, `CurveTest` | Finite, wound outwards, as large as their frame and close to level 0 at every level, with every slider at both ends; nothing hangs loose with any choice of parts; cut sheets keep to their outline and their holes | FR-20 |
| T21 | Unit | P0 | `EngineBayTest`, `VehicleKitIntegrationTest` | With every engine in every body style at both ends of its sliders nothing hangs loose, touches the shut bonnet or reaches through the walls; every engine differs from the others; its triangles count only while it is seen | FR-21 |
| T22 | Unit | P0 | `BoatShapeTest`, `VehicleShapeTest` and `VehicleFrameTest` with boats | With every slider at both ends and any choice of parts nothing hangs loose, no piece is inside out, no hull shows its inside and seats stay in it; boats are as large as real ones and press as much water away as they are heavy; what turns does so where it is joined; the ropes reach from the hull to the boom | FR-22 |
| T23 | Unit | P0 | `WaveFieldTest`, `WakeMapTest`, `SprayTest`, `LakeTest`, `FoilTest`, `FloatingHullTest`, `RippleTextureTest` | Waves stay within their height, run with the wind and lean as they rise; ripples spread and foam fades; spray falls back; foils lift, stall and drag; hulls sink as deep as they are heavy, right themselves, ride over waves, are held back by their own waves and rise when they are fast | FR-22, FR-23 |
| T24 | Integration | P0 | `WaterSurfaceIntegrationTest` | Water is drawn, stays out of hulls, mirrors boats, shows waves, wakes and spray, and is gone when it is hidden, on the low and the high tier | FR-22 |
| T25 | Integration | P0 | `BoatDrivingIntegrationTest`, `SailTrimTest`, `StrokesTest`, `BoatOnWaterTest` | Every boat floats level, rights itself, goes about as fast as its top speed, turns the way it is steered, rides out rough water and leaves a wake; sailing boats go towards the wind but not into it, with their sails to the right side; motors in the air push nothing; what capsized is righted; walls hurt; buoys and what comes off float | FR-22, FR-23, §9 |
| T26 | Unit | P0 | `AircraftShapeTest`, `VehicleShapeTest` and `VehicleFrameTest` with aircraft | With every slider at both ends and any choice of parts nothing hangs loose, no piece is inside out, blades turn clear of everything else and folded legs are out of sight; aircraft are as large as real ones and stand on the ground | FR-24 |
| T27 | Integration | P0 | `FlightIntegrationTest`, `HeightKeeperTest` | Every plane takes off by itself, holds its height, climbs, turns, goes about as fast as its top speed, glides down without power and lands whole; helicopters hover, lean into curves and fly where their nose points; none flies higher than 3,000 m; seaplanes start from and land on water; lost wings, blades and engines tell | FR-24, FR-25, §9 |
| T28 | Unit | P0 | `ShowroomTest`, `TrackPlaceTest`, `BoatOnWaterTest`, `ObstacleShapeTest`, `ShowCameraTest` | The runway and the lake lie where the physics has them, and the country repeats; each vehicle starts where it belongs; seaplanes keep water out of their floats and are mirrored in it; rings let an aircraft through; the camera shows the whole of an airliner | FR-24 |
| T4 | Unit | P0 | `VehiclePlaceTest`, `VehicleShapeTest` on the rig | Doors open outwards, wheels roll as far as the vehicle goes | FR-4 |
| T5 | Unit | P0 | `DentFieldTest`, `VehicleDamageTest` | Metal moves where and as far as it was hit, never through itself, less at the cabin; hard blows tear off the parts they hit and soft ones leave no mark; a crash at 56 km/h crushes less than a real one; roofs give way sooner than bumpers; engines and wheels suffer from blows near them alone | FR-8, FR-18, FR-19, §9 |
| T18 | Unit | P0 | `ScrapeMapTest`, `EngineTest` | Scratches lie where and along the way that something slid, on the side that it touched; a damaged engine is weaker, overheats, recovers and dies, and holds its top speed | FR-17, FR-19 |
| T6 | Unit | P1 | `PartFileTest`: good files, broken lines, no faces | Read, or refused with the line | FR-10, §9 |
| T7 | Integration | P0 | `VehicleKitIntegrationTest` | Vehicles of one shape share it and are drawn together, also with dents; levels follow the size and can be asked for; one mesh looks like the parts it is made of; a full kit refuses; a missing part is left out | FR-5, FR-6, FR-14, §9 |
| T8 | Unit | P0 | `DrivingSetupTest` | Mass, drag, springs, power and top speed follow the recipe | FR-7, FR-19 |
| T9 | Integration | P0 | `DrivenVehicleIntegrationTest` | Every style drives, steers, brakes, reverses and stands still; goes as fast as its top speed and no faster; crashes dent both vehicles, and walls scratch the side that slides along them; parts come off and lie on the road; `reset` repairs. Mirrors come off at posts from 0.8 to 33 m/s, at each other, at crates and on the road, and nowhere else | FR-7, FR-8, FR-15, FR-17 to FR-19 |
| T20 | Integration | P0 | `DrivenVehicleIntegrationTest` with cycles, `TractionTest`, `VehicleDamageTest` | Every cycle pulls away, turns, stops and reverses; what has two wheels leans, falls at a wall and gets up; engines neither lift the front wheel nor spin the rear one; bicycles have no engine to harm; dents are shallower than those of cars | FR-20 |
| T10 | Unit | P1 | `ChaseCameraTest`, `DriverInputTest`, `ObstacleShapeTest` | The camera follows, stays above the road and shows all of a mast; keys and gamepads drive; obstacles collide where they are seen | FR-12 |
| T11 | Unit | P0 | `CreatorCommandTest`, `ShowCameraTest`, `PictureKeeperTest`, `FramePaceTest` | Commands parse or are refused; the vehicle stays in the free part of the picture; in the cabin the camera keeps its place; the resolution follows the time, and stays where it does not count | FR-9, NFR-1 |
| T12 | Unit | P0 | `PageTest` | The page offers every number, choice and colour of a recipe under its name, with its range and usual value | FR-9 |
| T13 | Unit | P1 | `LaneDriverTest` | Drivers stay in their lane, keep their speed and stop behind others | §4.3 |
| T14 | Integration | P0 | `BakedLightIntegrationTest`; `MakersDozenCreatorTest` as before | The same light | NFR-6 |
| T15 | Unit | P0 | JunkEngine's `ShapeTest`, `VehicleTest`, `ContactTest`, `NagaTranslatorTest` | Ballast moves the centre of mass alone; grip, gears and anti-roll bars act as documented; what has two wheels keeps its balance, leans no further than it is told and keeps to its line; contacts name their middle; WGSL allows derivatives in branches | §8.3.5 |
| T16 | Manual | P0 | The page at phone and desktop sizes, every tab, model and level of detail | Loads, follows every control, shows its frame rate | FR-9, FR-11, FR-14 |
| T17 | Manual | P0 | A phone, a Raspberry Pi 5 | 60 frames a second | NFR-1; not yet done |

### 15. Dependencies and Implementation Plan

#### 15.1 Dependencies

| Dependency | What we need | Required by | Status |
|---|---|---|---|
| JunkEngine, as `MD_JUNK_ENGINE_GIT_TAG` names it | §8.3.5; instancing, levels of detail, material families, environments, WebGPU | 2 to 5 | On its mainline |

#### 15.2 Implementation Plan

| # | Task | Files | Depends on |
|---|---|---|---|
| 1 | Additions to the physics | JunkEngine `engine/Physics` | — |
| 2 | Recipe, frame, geometry, rig, levels and dents, with tests | `runtime/Vehicles` | — |
| 3 | Shaders, table, kit and showroom | `runtime/Vehicles`, `runtime/Lighting` | 2 |
| 4 | Driving, crashes, course, camera and input | `runtime/Driving` | 1, 3 |
| 5 | Editor and sample game | `examples/VehicleCreator`, `examples/VehicleGame` | 4 |
| 6 | Water, then boats: geometry, floating, sailing, editor | `runtime/Water`, `runtime/Vehicles`, `runtime/Driving`, `examples/VehicleCreator` | 5 |
| 7 | Aircraft: geometry, flight, airfield, editor | `runtime/Vehicles`, `runtime/Driving`, `examples/VehicleCreator` | 6 |

### 16. Future Work

- Building shapes over several frames or on a worker, so that a slider never holds up a picture (Q3).
- Export to glTF through `MakersDozen::Export`.
- Trailers and buses.
- Riders and crews from `MakersDozen::Creator`, seated by `VehicleRig::m_driver`.
- Water that comes over the side and stays in the boat, sails that tear, and spinnakers.
- Larger ships, and shores that waves run up on.
- Flames behind afterburners, vapour behind wing tips, dust and spray below rotors, and water that a flying boat drops.
- Wind that moves aircraft, carriers with catapults, small sport aircraft, gliders and drones.
- Splinters where glass falls out, and tyres that burst.
- Impostors for vehicles that are only a few pixels large.

### 17. References

- `docs/design/character-creator.md`: the application this one follows.
- `docs/guides/vehicles.md`: how to use the libraries, and parts of a game's own.
- Measures of the references of §8.3.1:
  [GR86](https://media.toyota.co.uk/wp-content/uploads/sites/5/pdf/240429-GR86-Tech-Specs.pdf),
  [Octavia](https://cdn.skoda-storyboard.com/2025/02/Octavia_EN_ed9ab7ae.pdf),
  [Golf](https://www.volkswagen.co.uk/en/new/golf/golf-dimensions.html),
  [V60](https://volvocars.com/uk/support/car/v60/22w46/article/abebdb7995733950c0a801516957f53d),
  [Scorpio-N](https://en.wikipedia.org/wiki/Mahindra_Scorpio-N),
  [Hilux](https://www.carsales.com.au/research/toyota/hilux/2026/workmate/),
  [Transit Custom](https://www.carexpert.com.au/ford/transit-custom/2023/dimensions),
  [N series](https://www.isuzucv.com/en/nseries/nseries_diesel_specifications).
- Photographs of cycles, engines, boats and aircraft: [Open Images](https://storage.googleapis.com/openimages/web/index.html).
- Measures of cycles:
  [PCX](https://motorcycles.honda.com.au/models/onroad/scooter/pcx/specifications),
  [ADV125](https://www.torquepedia.com/honda/adv125/2027),
  [Zuma 125](https://yamahamotorsports.com/models/23_zuma-125/specs),
  [RC51](https://hondanews.com/en-US/powersports/releases/release-e754d7077a28a9e039decf004c34c509-2004-rc51-specifications),
  [Panigale V4](https://www.ducati.com/ca/en/bikes/panigale/panigale-v4/engine?openTechSpec=true),
  [CRF450R](https://powersports.honda.com/motorcycle/motocross/crf450r/2026/crf450r),
  [KX450](https://www.kawasaki.com/en-us/products/ProductSpecSheetPDF/2026-kx450),
  [YZ450F](https://yamahamotorsports.com/models/25-yz450f/specs),
  [Kodiak 700](https://yamahamotorsports.com/models/kodiak-700-eps-xtr/specs),
  [YFM700R](https://cdn2.yamaha-motor.eu/prod/product-assets/2020/YFM700R/Factsheets/2020-YFM700R-L_en-GB.pdf),
  [road frames](https://bikeinsights.com/bike-geometries/61391e18e828cb002524d664-2019-pure-cycles-drop-bar-road-base-56).
- Measures of boats:
  [clinker rowing boats](https://woodenships.co.uk/small-craft/12-clinker-rowing-boat/) and
  [plans for one](https://gartsideboats.com/products/12-ft-clinker-dinghy-design-130),
  [Seayak](https://playak.com/buyers-guide/boats-boards/prijon-seayak-500),
  [Etain](https://paddlingmag.com/boats/valley-sea-kayaks-etain-kayak-review/),
  [GTI 130](https://sea-doo.brp.com/gb/en/models/previous-models/2022/gti.html),
  [Spark](https://sea-doo.brp.com/content/dam/global/en/sea-doo/my26/documents/brochures/SEA-MY26-SpecBook-EN-LR.pdf),
  [Classic 380](https://www.yachtbuyer.com/en/highfield-boats/new/classic-380) and
  [420](https://www.highfieldboats.com/classic-420/),
  [SPX 190 Outboard](https://www.searay.com/us/en/boats/spx/spx-190-outboard),
  [Wayfarer](https://en.wikipedia.org/wiki/Wayfarer_(dinghy)),
  [Hobie 16](https://hobie.com/xe/en/sail/hobie-16),
  [J/22](https://boat-specs.com/j-boats/j-22),
  [First 210](https://goodoldboat.com/saildata/boat/beneteau-first-210/).
- Measures of aircraft:
  [H125](https://www.airbus.com/en/products-services/helicopters/civil-helicopters/h125/h125-technical-information) and
  [its drawings](https://www.airbus.com/sites/g/files/jlcbta136/files/2021-10/master-ground-rescue-booklet-H125.pdf),
  [AW139](https://www.easa.europa.eu/en/downloads/7949/en),
  [A320](https://aircraft.airbus.com/sites/g/files/jlcbta126/files/2024-06/AC_A320_0624.pdf),
  [ATR 72-600](https://www.atr-aircraft.com/our-aircraft/atr-72-600/),
  [F-16](https://aerospaceweb.org/aircraft/fighter/f16/),
  [F/A-18](https://aerospaceweb.org/aircraft/fighter/f18ef),
  [DHC-2](https://www.wipaire.com/de-havilland-beaver-rev-7-17/) and [its floats](https://bifold.com/floatplanes.php),
  [DHC-515](https://dehavilland.com/wp-content/uploads/2025/01/DHC-515_Spec_Sheet_v14_DIGITAL.pdf).
- Proportions of cars: [dash to axle](https://jalopnik.com/2114994/car-design-dash-axle-proportions/),
  [wheels, overhangs and height](https://acdac.wordpress.com/wp-content/uploads/2010/06/tutorials-car-proportions.pdf).
- Interiors: [Octavia](https://www.skoda-storyboard.com/en/press-kits/skoda-octavia-press-kit/interior-new-design-improves-ergonomics-and-appearance/),
  [Transit Custom](https://www.ford.ie/commercial-vehicles/transit-custom/features),
  [N series](https://www.carsguide.com.au/isuzu/nls/vs/iveco-daily),
  [sizes of steering wheels](https://engineerfix.com/how-big-is-a-car-steering-wheel-typical-dimensions/).
- Rear doors of lorries: [lock rods](https://www.powerbrace.com/applications/truck-bodies/),
  [doors, frames and hinges](https://fleetengineers.s3.amazonaws.com/uploads/2022/07/Door-Catalog-100-WQ-7-11-22.pdf).
- Jolt Physics, `VehicleConstraint` and `WheeledVehicleController`: the physics behind `Junk::Physics::Vehicle`.
- §10.3 and §10.5: measured on 2026-12-27, the pictures, shapes and mirrors on 2026-12-28, and the triangles, the
  aircraft and how everything drives on 2026-12-30, with the code this document describes.
