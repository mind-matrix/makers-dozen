# Vehicles in your game

How to put the vehicles of `MakersDozen::Vehicles` into a game, drive, fly and crash them with `MakersDozen::Driving`,
float boats on the water of `MakersDozen::Water`, and fit parts you made. `examples/VehicleGame` does all of this in a
few files, and `examples/VehicleCreator` is the editor that recipes come from.

- [Link the libraries](#link-the-libraries)
- [Show a vehicle](#show-a-vehicle)
- [Drive and crash it](#drive-and-crash-it)
- [Bikes and quads](#bikes-and-quads)
- [Boats](#boats)
- [Aircraft](#aircraft)
- [Many vehicles](#many-vehicles)
- [Parts of your own](#parts-of-your-own)

## Link the libraries

```cmake
target_link_libraries(MyGame PRIVATE MakersDozen::Vehicles MakersDozen::Driving)
```

`MakersDozen::Vehicles` needs no physics. Leave `MakersDozen::Driving` out when vehicles only stand around or your game
moves them itself.

## Show a vehicle

Make one `VehicleKit` for the game, and a `Vehicle` for each one in it. The kit has to outlive its vehicles.

```cpp
kit = Vehicles::VehicleKit::create(*renderer, *scene, Junk::Render::QualityTier::MEDIUM);

const std::optional<Vehicles::VehicleRecipe> recipe = Vehicles::parseRecipe(text);
car = kit->vehicle(recipe.value_or(Vehicles::VehicleRecipe{}));
```

`text` is a file from the editor's *Save as a file*. A recipe is a plain struct as well, so a game can fill it in or
change it: `recipe.m_colour = 0x2E6B4F`.

Each frame, say where the vehicle is and where the camera is:

```cpp
car->setLights({.m_head = 0.4f, .m_brake = isBraking});
car->update(seconds, Vehicles::levelPlace(car->frame(), place, steer), viewer, pixelsPerMetre);
```

- **`place`** is a point on the ground, halfway between the first and the last axle; +z of it is ahead and +x is to the
  vehicle's left. Everything is in metres and radians. A fourth argument of `levelPlace`, how far the vehicle has
  driven, turns the wheels.
- **`pixelsPerMetre`** is `0.5 * pictureHeight / tan(0.5 * verticalFieldOfView)`. It chooses the level of detail.
- **The scene needs room**: up to `Vehicles::Vehicle::MOST_ENTITIES` entities for each vehicle.
- **Making a shape takes tens of milliseconds**, and the first of a kit about a tenth of a second. Make vehicles while
  the game loads. Vehicles that differ only in their colours, wear and number plate share a shape and take no time.

## Drive and crash it

A `DrivenVehicle` puts a vehicle into a `Junk::Physics::PhysicsWorld`. Its mass, engine, springs and grip follow from
the recipe.

```cpp
driven = Driving::DrivenVehicle::create(*world, *car, start);
input = Driving::DriverInput::create();
```

For each step of the world:

```cpp
driven->drive(input->controls(), STEP);
world->step(STEP);
const Vehicles::PartSet tornOff = driven->advance(STEP);
```

For each frame, in place of `Vehicle::update`:

```cpp
driven->draw(seconds, viewer, pixelsPerMetre, share);
```

Crashes dent the body, scratch its paint, crack the glass and tear parts off by themselves. `tornOff` tells which
parts came off, each with its bit (`Vehicles::setOf`), for sounds and sparks, and `reset` makes the vehicle as new.

Mirrors break off at the first touch, of a post, a wall, a crate or the mirror of another vehicle that passes too
closely, without slowing the vehicle down.

A crash near the engine costs power. The engine of a badly damaged vehicle runs hot when it is driven hard, holds back
until it has cooled down, and stops for good when it is not left to. Bent wheels pull the vehicle to one side.
`DrivenVehicle::engine` tells how the engine is, for a gauge or for smoke. `reset` repairs that too.

| To | Do this |
|---|---|
| Choose how much damage a vehicle takes | `DrivingSettings::m_damage` or `DrivenVehicle::setDamage`: 0 for none, 1 for the usual, 1.5 for a real car |
| Slow a vehicle down or let it go faster | `VehicleRecipe::m_topSpeed` moves the speed limiter, `m_power` the power. `Driving::topSpeedOf` tells the result |
| Scratch a vehicle without physics | `Vehicle::scrape` with a `Scrape` |
| Dent a vehicle without physics, as a hammer or a bullet does | `Vehicle::hit` with a `Blow` |
| Drive over your own ground | Put the ground into the world on the collision layer 0 |
| Keep loose doors from blocking the road | Nothing: they lie on `DrivingSettings::m_looseLayer`, which vehicles drive through |
| Change the looks of a vehicle that drives | `Vehicle::show`, then make its `DrivenVehicle` again |

## Bikes and quads

Scooters, racing bikes, dirt bikes, quad bikes and bicycles are body styles like any other: the same recipe, kit and
`DrivenVehicle`. `Vehicles::isCycle` tells them from cars. What is different:

- **Two wheels keep their balance** and lean into turns by themselves. In a hard crash they fall over, and
  `DrivenVehicle::isDown` is `true` until the driver accelerates, which picks the vehicle up where it lies.
- **No one sits on them.** Put a character of yours at `VehicleRig::m_driver`, which is where the hips are, and hold it
  by `DrivenVehicle::bodyAt`, so that it leans along. `Driving::massOf` counts a rider already.
- **Traffic without physics** has to lean by itself: give `levelPlace` a `place` that is turned around its z axis.
- **Bicycles have no engine**: `VehicleRecipe::m_power` is what the rider's legs give, and `DrivenVehicle::engine` stays
  as new.

## Boats

Rowing boats, kayaks, jet skis, inflatable boats, motor boats, dinghies, catamarans and small yachts are body styles
too. `Vehicles::isBoat` tells them from the others. They need a lake, which the game owns and moves on:

```cpp
lake = Water::Lake({.m_waves = 0.14f, .m_wind = {4.5f, 0.0f, 0.0f}});
water = Water::WaterSurface::create(*renderer, *scene, tier);
water->show(true);
boat = Driving::DrivenVehicle::create(*world, *vehicle, start, {.m_lake = &lake});
```

For each step of the world, after `advance`:

```cpp
lake.wakes().follow(boat->place().m_body.translation);
lake.advance(STEP);
```

For each frame, after `draw`:

```cpp
const Vehicles::VehiclePlace place = boat->placeAt(share);
const Water::HullMirror mirror = Driving::mirrorOf(vehicle->recipe(), vehicle->frame(), vehicle->rig(), place);
std::vector<Water::HullOpening> openings;
if (const std::optional<Water::HullOpening> opening = Driving::openingOf(vehicle->frame(), place.m_body)) {
    openings.push_back(*opening);
}
water->update(lake, viewer, openings, std::span(&mirror, 1));
```

- **The origin of a boat** is in the middle of its length on still water, which lies at the height 0.
- **An opening keeps the water out of an open boat.** Without it you would see waves between the seats. Decked boats
  have none. The surface takes four openings and four mirrors at once: give it those of the nearest boats.
- **Sailing takes one key.** `Controls::m_throttle` hauls the sails in, and the crew trims them as the wind asks for;
  let go and they flutter. No boat sails straight into the wind: steer at least 30 degrees away from it. The fastest way
  is across.
- **Boats that capsize** report `DrivenVehicle::isDown`. The throttle rights them after a second and a half.
- **The weather can change** at any time: `Lake::setWeather`. `Lake::wind` is the wind of the moment, for flags and for
  an arrow on the screen.
- **A boat that only lies there** needs no physics: `Driving::ridingOn` gives its place on the waves.
- **Other things float** with a `Water::FloatingHull` of your own, made of the columns of its bottom.
- **There is no land.** Put static bodies into the world where a shore or an island is. `Course` has buoys, jetties,
  rocks and quays.

## Aircraft

Helicopters, airliners, military jets, floatplanes and flying boats are body styles too, with the same recipe, kit and
`DrivenVehicle`. `Vehicles::isAircraft` tells them from the others, and `isHelicopter` and `isSeaplane` tell which kind
one is. The controls:

| Member of `Controls` | A plane | A helicopter |
|---|---|---|
| `m_throttle` | Moves the throttle, which stays where it was left | Flies ahead or back; hovers without it |
| `m_steer` | Banks and turns, or steers on the ground | Turns, and leans into curves |
| `m_climb` | Climbs or dives; holds its height without it | Rises or sinks |
| `m_slide` | None | Moves sideways |
| `m_brake` | Brakes on the ground and in the air | None |

- **Tell the input what it steers**: `DriverInput::setStyle(recipe.m_body)` gives aircraft their keys.
- **Taking off takes one key.** Hold the throttle: a plane lifts off when it is fast enough and climbs to 15 m. Leave
  room ahead: 900 m for an airliner, 300 m for a jet. Landing takes two: close the throttle and hold the nose down over
  the runway. The plane flares by itself, and its undercarriage and flaps come out when they are needed.
- **To begin in the air**, create a `DrivenVehicle` where it should be and call `launch` with its speed. The throttle of a
  plane is closed then, until the player opens it.
- **For a gauge** there are `DrivenVehicle::height`, above the ground or the water, `throttle`, `speed` and `velocity`.
- **Aircraft fly up to 3,000 m above the ground.** One that crosses a jet's height in seconds soon reaches the end of
  your country: `DrivenVehicle::move` puts it back by as much as the country repeats, without a jerk.
- **Give the camera room.** `VehicleFrame::extent` says how large a vehicle is with its wings and rotors, and
  `ChaseCamera` follows it at a distance to suit. Move the far plane out too: pilots see for kilometres.
- **Seaplanes need a lake**, as boats do, with the same `mirrorOf`, `openingOf` and wakes.
- **Something to fly over**: `Showroom::show` with `Ground::AIRFIELD` or `Ground::LAKE` draws a runway or a wide lake
  with fields and woods around it, and `Showroom::follow` keeps the place around the aircraft. `Course` has hangars, a
  tower, trees, windsocks and rings.
- **An aircraft that only stands around** needs no physics: `levelPlace` gives its place, and its
  `VehiclePlace::m_aircraft` turns rotors and propellers and moves flaps, rudders and the undercarriage.
- **Lamps**: `VehicleLights::m_head` lights the lamps and the cabin windows, and `m_beacons` those that flash.

## Many vehicles

- **Reuse shapes.** Vehicles with the same shape and level of detail are drawn together, whatever their colours. A town
  with a dozen shapes in twenty colours looks varied and draws quickly. `VehicleKit::shapeCount` says how many are in
  use.
- **Set the fade between levels of detail to zero** with `ForwardRenderer::setLodSettings({.m_fadeBand = 0.0f})`. A
  vehicle that fades from one level to the next is drawn by itself, and twice, and a camera at rest sees the pattern of
  dots that blends the two.
- **See what is drawn.** `Vehicle::level` is the level of detail of the last `update`, and `Vehicle::triangles` tells
  how many triangles each has. `LodSettings::m_maxScreenError` moves all changes nearer or farther: 2 takes coarser
  levels at half the distance. The editor's *Show*, *Level of detail* shows each one close up. The engine counts only
  while its bonnet is open or gone, because it is not drawn otherwise.
- **Allow more on dense displays.** A pixel of a phone is a third as large as one of a screen on a desk, so an
  `m_maxScreenError` of 1 asks for detail that no one sees. Multiply it by `PlatformInterface::displayScale` and by the
  share of the resolution that is drawn.
- **Choose the tier for the device.** With `QualityTier::LOW` a kit draws with a lighter shader and adds a soft shadow
  below each vehicle, which stands in for shadow maps that such devices do without.
- **Bring distant traffic back** instead of making new vehicles: `DrivenVehicle::reset` moves one to where it is needed,
  as `Traffic` of the example does.

## Parts of your own

A part is an OBJ file: a roof box, a snow plough, a taxi sign, a wing. Model it in metres. The origin is where it is
fixed, x points to the vehicle's left, y up and z ahead.

**From Blender**: put the point where the part is fixed at the origin, with what faces ahead along +Y. Select the part,
then File, Export, Wavefront, with *Selected Only* on, *Forward Axis* Z and *Up Axis* Y.

The names of its materials say what it is made of:

| Material | Looks like |
|---|---|
| `paint` | The body, in the vehicle's colours, with its livery and its finish |
| `trim`, `rubber`, `underbody` | Dark plastic; the same; what lies below the body |
| `bright`, `steel` | Chrome, or gloss black on vehicles without bright trim; bare metal |
| `rim`, `seat` | The rims and the seats, in the colours of the recipe |
| `glass` | Dark glass that nothing is seen through |
| `work_lamp`, `beacon` | Lamps that shine with `VehicleLights::m_work` and `m_beacons` |
| `cargo` | A painted load, in the vehicle's second colour |
| `colour_RRGGBB` | The colour in its name, such as `colour_FFCC00` |

Faces without a material are `trim`. In the editor, add the file under *Extras*, *Your own parts*, and choose where it
goes. In a game:

```cpp
if (std::optional<Vehicles::ShapeMesh> plough = Vehicles::readPart(objText)) {
    kit->addPart("plough", std::move(*plough));
}
recipe.m_ownParts[0] = {.m_name = "plough", .m_mount = Vehicles::Mount::NOSE};
```

- A vehicle carries up to eight parts of yours, at the nose, bonnet, roof, boot, tail and both sides. A part is mirrored
  for neither side: make one for each.
- Parts bend with the body where it is dented.
- **Fewer triangles are seen from farther away.** A part has one shape for all levels of detail, and is left out where
  it would be too fine:

  | Triangles | Drawn at the levels |
  |---|---|
  | Up to 40 | 0 to 4, at any distance |
  | Up to 300 | 0 to 3 |
  | Up to 2,000 | 0 to 2 |
  | Up to 20,000 | 0 and 1 |
  | More | 0 only, close up |

- Parts do not collide. The physics knows the vehicle's body, cabin and load.
- A recipe names its parts. Add them to the kit before you make a vehicle that has them; one that is missing is left
  out.
