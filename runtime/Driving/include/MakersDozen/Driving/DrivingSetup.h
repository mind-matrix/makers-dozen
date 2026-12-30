#pragma once

#include <cstdint>
#include <optional>

#include "Junk/Core/Transform.h"
#include "Junk/Physics/Shape.h"
#include "Junk/Physics/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Driving {

/// What a vehicle weighs, in kilograms, with the rider of a cycle or the crew of a boat.
[[nodiscard]] float massOf(const Vehicles::VehicleRecipe& recipe);

/// How much the air holds a vehicle back: the force against it, in newtons, is this times the square of its speed in
/// metres a second.
[[nodiscard]] float dragOf(const Vehicles::VehicleRecipe& recipe, const Vehicles::VehicleFrame& frame);

/// How much its tyres hold a rolling vehicle back, in newtons.
[[nodiscard]] float rollingOf(const Vehicles::VehicleRecipe& recipe);

/// What its engine gives at most, in watts.
[[nodiscard]] float powerOf(const Vehicles::VehicleRecipe& recipe);

/// The most torque of its engine, in newton metres.
[[nodiscard]] float torqueOf(const Vehicles::VehicleRecipe& recipe);

/// The speed at which its engine no longer drives a vehicle on, in metres a second.
[[nodiscard]] float limiterOf(const Vehicles::VehicleRecipe& recipe);

/// The fastest that a vehicle is driven backwards, in metres a second.
[[nodiscard]] float fastestBackwardsOf(const Vehicles::VehicleRecipe& recipe);

/// How fast the engine of `recipe` turns while it drives backwards as fast as it goes.
[[nodiscard]] float reverseRpmOf(const Vehicles::VehicleRecipe& recipe);

/// How fast a vehicle goes, in metres a second: on a level road up to its limiter, or as fast as its engine pushes it
/// through the air; a boat in calm water, or under sail with a wind of 4.5 metres a second from the side.
[[nodiscard]] float topSpeedOf(const Vehicles::VehicleRecipe& recipe, const Vehicles::VehicleFrame& frame);

/// What of a vehicle with the measures `frame` collides, in the space of the `VehicleFrame`: a few convex shapes that
/// follow its body, its cabin and its load, or the body, the handlebars and the wheels of a cycle, with the centre of
/// mass that a vehicle with an engine has. `std::nullopt` when the physics cannot build it.
[[nodiscard]] std::optional<Junk::Physics::Shape> chassisOf(const Vehicles::VehicleFrame& frame);

/// The vehicle that `recipe` describes for the physics, standing on level ground at `place` with its springs at rest,
/// on the collision layer `layer`. Its wheels are in the order of `Vehicles::wheelIndex`, without those that it does
/// not have. `std::nullopt` when the physics cannot build its chassis.
[[nodiscard]] std::optional<Junk::Physics::VehicleDesc>
setupOf(const Vehicles::VehicleRecipe& recipe, const Junk::Core::Transform& place, std::uint8_t layer);

}  // namespace MakersDozen::Driving
