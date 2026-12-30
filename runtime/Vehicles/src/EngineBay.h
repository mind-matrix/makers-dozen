#pragma once

#include "BodyShell.h"
#include "Cabin.h"
#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds what is under the bonnet: the engine, what it needs around it, and the walls of its bay.
void addEngineBay(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
