#pragma once

#include <optional>
#include <vector>

#include "Junk/Physics/Shape.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Driving {

/// The convex shapes that collide of the aircraft with the measures `frame`, in the space of the `VehicleFrame`: its
/// fuselage, its wings, its tail, its engines, its floats and the disc of its rotor. Its wheels and its skids are none
/// of them. A shape is absent where the physics cannot build it.
[[nodiscard]] std::vector<std::optional<Junk::Physics::Shape>> aircraftSectionsOf(const Vehicles::VehicleFrame& frame);

/// Where the centre of mass of that aircraft is.
[[nodiscard]] Junk::Core::Vec3 aircraftMiddleOf(const Vehicles::VehicleFrame& frame);

}  // namespace MakersDozen::Driving
