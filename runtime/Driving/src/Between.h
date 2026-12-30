#pragma once

#include "Junk/Core/Transform.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"

namespace MakersDozen::Driving {

/// The place `share` of the way from `from` to `to`, with the scale 1.
[[nodiscard]] Junk::Core::Transform
between(const Junk::Core::Transform& from, const Junk::Core::Transform& to, float share);

/// The moving parts of an aircraft `share` of the way from `from` to `to`.
[[nodiscard]] Vehicles::AircraftPlace
between(const Vehicles::AircraftPlace& from, const Vehicles::AircraftPlace& to, float share);

/// The moving parts of a boat `share` of the way from `from` to `to`.
[[nodiscard]] Vehicles::BoatPlace between(const Vehicles::BoatPlace& from, const Vehicles::BoatPlace& to, float share);

}  // namespace MakersDozen::Driving
