#pragma once

#include <cstdint>
#include <optional>

#include "Junk/Core/Transform.h"
#include "Junk/Physics/Shape.h"
#include "Junk/Physics/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Driving {

/// What a vehicle weighs, in kilograms.
[[nodiscard]] float massOf(const Vehicles::VehicleRecipe& recipe);

/// How much the air holds a vehicle back: the force against it, in newtons, is this times the square of its speed in
/// metres a second.
[[nodiscard]] float dragOf(const Vehicles::VehicleRecipe& recipe, const Vehicles::VehicleFrame& frame);

/// What of a vehicle with the measures `frame` collides, in the space of the `VehicleFrame`: a few convex shapes that
/// follow its body, its cabin and its load, with the centre of mass that a vehicle with an engine has. `std::nullopt`
/// when the physics cannot build it.
[[nodiscard]] std::optional<Junk::Physics::Shape> chassisOf(const Vehicles::VehicleFrame& frame);

/// The vehicle that `recipe` describes for the physics, standing on level ground at `place` with its springs at rest,
/// on the collision layer `layer`. `std::nullopt` when the physics cannot build its chassis.
[[nodiscard]] std::optional<Junk::Physics::VehicleDesc>
setupOf(const Vehicles::VehicleRecipe& recipe, const Junk::Core::Transform& place, std::uint8_t layer);

}  // namespace MakersDozen::Driving
