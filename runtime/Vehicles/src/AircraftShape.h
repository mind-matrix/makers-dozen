#pragma once

#include "CycleShape.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds the aircraft that `recipe` describes: its parts into `draft` and its wheels into `wheels`.
void buildAircraft(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft, WheelDrafts& wheels);

[[nodiscard]] VehicleRig aircraftRigOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
