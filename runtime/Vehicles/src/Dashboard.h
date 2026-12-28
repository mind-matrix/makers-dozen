#pragma once

#include "Cabin.h"
#include "Hull.h"
#include "InteriorPlan.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Builds everything the driver works with: the dashboard, the steering wheel, the pedals and what is between the
/// seats. The steering wheel is a part of its own.
void addDashboard(
    const InteriorPlan& plan,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
