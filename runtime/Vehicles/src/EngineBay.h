#pragma once

#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds what is under the bonnet.
void addEngineBay(const VehicleFrame& frame, const Hull& hull, const ShapeDetail& detail, ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
