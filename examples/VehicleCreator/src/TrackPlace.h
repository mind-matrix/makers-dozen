#pragma once

#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::VehicleCreator {

/// Where a vehicle is tried out.
enum class TrackPlace {
    ROAD,
    /// A lake with a landing stage.
    LANDING_STAGE,
    RUNWAY,
    HELIPAD,
    /// A lake wide enough to take off from.
    WIDE_LAKE,
};

/// Where vehicles of `style` are tried out.
[[nodiscard]] TrackPlace trackPlaceOf(Vehicles::BodyStyle style) noexcept;

/// The ground of `place`.
[[nodiscard]] Vehicles::Ground groundOf(TrackPlace place) noexcept;

/// Where a vehicle stands at the start.
[[nodiscard]] Junk::Core::Transform startOf(TrackPlace place) noexcept;

/// What stands in `place` for a vehicle with the top speed `speed`, in metres a second.
[[nodiscard]] std::vector<Driving::Obstacle> courseOf(TrackPlace place, float speed);

/// The corners of the edge of the land around the water of `place`, for `Driving::Course::setUp`. Empty without any.
[[nodiscard]] std::vector<Junk::Core::Vec3> shoreOf(TrackPlace place);

/// Whether `point` is on the land around the water of `place`.
[[nodiscard]] bool isAshore(TrackPlace place, const Junk::Core::Vec3& point);

}  // namespace MakersDozen::VehicleCreator
