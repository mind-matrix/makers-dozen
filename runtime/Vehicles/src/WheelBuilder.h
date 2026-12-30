#pragma once

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// What the tyres of a pair are apart, middle to middle.
[[nodiscard]] float twinDistance(const Axle& axle) noexcept;

/// A wheel around its own middle, its outside towards +x: a tyre and a rim.
[[nodiscard]] MeshDraft wheelOf(const VehicleRecipe& recipe, const Axle& axle, const ShapeDetail& detail);

/// What is behind a wheel and does not turn with it: the brake.
[[nodiscard]] MeshDraft hubOf(const Axle& axle, const ShapeDetail& detail);

}  // namespace MakersDozen::Vehicles
