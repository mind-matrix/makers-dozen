#pragma once

#include "Cabin.h"
#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds what is inside a body: the cabin with everything in it, and the room for luggage or cargo.
void addInterior(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
