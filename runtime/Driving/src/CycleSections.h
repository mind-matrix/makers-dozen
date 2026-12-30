#pragma once

#include <optional>
#include <vector>

#include "Junk/Physics/Shape.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Driving {

/// The shapes that make up a cycle with the measures `frame`: its body, its handlebars and the upper halves of its
/// wheels, which hit what is ahead of it. An element is `std::nullopt` when the physics cannot build it.
[[nodiscard]] std::vector<std::optional<Junk::Physics::Shape>> cycleSectionsOf(const Vehicles::VehicleFrame& frame);

}  // namespace MakersDozen::Driving
