#pragma once

#include <optional>
#include <random>

#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::CharacterCreator {

/// A vehicle of any style but `last`, in colours and with parts that suit it.
[[nodiscard]] Vehicles::VehicleRecipe randomVehicle(
    std::mt19937& random,
    std::optional<Vehicles::BodyStyle> last = std::nullopt);

/// A vehicle of `style`, in colours and with parts that suit it.
[[nodiscard]] Vehicles::VehicleRecipe randomVehicleOf(Vehicles::BodyStyle style, std::mt19937& random);

}  // namespace MakersDozen::CharacterCreator
