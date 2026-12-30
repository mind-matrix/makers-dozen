#pragma once

#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// The wheels of a vehicle and what is behind them while they are being built, each around the middle of its wheel.
struct WheelDrafts {
    MeshDraft m_wheel{};
    MeshDraft m_hub{};
    /// Those of the other axles than the first; empty where they are the same.
    MeshDraft m_rearWheel{};
    MeshDraft m_rearHub{};
};

/// Builds the cycle that `recipe` describes: its parts into `draft` and its wheels into `wheels`.
void buildCycle(const VehicleRecipe& recipe, const ShapeDetail& detail, ShapeDraft& draft, WheelDrafts& wheels);

[[nodiscard]] VehicleRig cycleRigOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
