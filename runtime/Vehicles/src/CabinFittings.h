#pragma once

#include "Cabin.h"
#include "InteriorPlan.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds what hangs on the walls and under the roof of a cabin: the mirror inside, visors, handles and belts.
void addCabinFittings(
    const InteriorPlan& plan,
    const VehicleFrame& frame,
    const Cabin& cabin,
    const ShapeDetail& detail,
    MeshDraft& body);

}  // namespace MakersDozen::Vehicles
