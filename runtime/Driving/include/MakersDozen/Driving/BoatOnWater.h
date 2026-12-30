#pragma once

#include <optional>

#include "Junk/Core/Transform.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "MakersDozen/Water/HullMirror.h"
#include "MakersDozen/Water/HullOpening.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Driving {

/// The room inside a boat with the measures `frame` that is shown at `body`, for `Water::WaterSurface::update` to keep
/// the water out of it. `std::nullopt` for a boat without an open room, and for anything but a boat.
[[nodiscard]] std::optional<Water::HullOpening> openingOf(
    const Vehicles::VehicleFrame& frame,
    const Junk::Core::Transform& body);

/// What the water mirrors of the boat or the seaplane that `recipe` describes, which has the measures `frame` and moves
/// as `rig` says, while it is shown at `place`.
[[nodiscard]] Water::HullMirror mirrorOf(
    const Vehicles::VehicleRecipe& recipe,
    const Vehicles::VehicleFrame& frame,
    const Vehicles::VehicleRig& rig,
    const Vehicles::VehiclePlace& place);

/// Where a boat or a seaplane with the measures `frame` that is moored at the origin of `lake`, its bow towards +z,
/// lies on the waves at this moment.
[[nodiscard]] Junk::Core::Transform ridingOn(const Water::Lake& lake, const Vehicles::VehicleFrame& frame);

}  // namespace MakersDozen::Driving
