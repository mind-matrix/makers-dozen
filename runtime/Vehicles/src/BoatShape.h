#pragma once

#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds the boat that `recipe` describes into `draft`.
void buildBoat(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft);

[[nodiscard]] VehicleRig boatRigOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
