#pragma once

#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// The measures of the cycle that `recipe` describes. Whatever the recipe's numbers, its wheels turn free of its frame
/// and its saddle is above them.
[[nodiscard]] VehicleFrame cycleFrameOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
