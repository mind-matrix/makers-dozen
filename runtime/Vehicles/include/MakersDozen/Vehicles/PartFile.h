#pragma once

#include <optional>
#include <string_view>

#include "MakersDozen/Vehicles/ShapeMesh.h"

namespace MakersDozen::Vehicles {

/// The part that `text`, a Wavefront OBJ file, describes, for `VehicleKit::addPart`. It is in metres, with its origin
/// where it is fixed, x to the vehicle's left, y up and z ahead. The name of a material says what a face is made of:
/// `paint`, `trim`, `bright`, `steel`, `rubber`, `rim`, `glass`, `underbody`, `work_lamp`, `beacon`, `cargo` or `seat`,
/// which look as they do on the vehicle, except that nothing is seen through `glass`, or `colour_RRGGBB` for one of its
/// own; faces without one are `trim`. Returns `std::nullopt`, after logging the line, when the text cannot be read or
/// has no faces.
[[nodiscard]] std::optional<ShapeMesh> readPart(std::string_view text);

}  // namespace MakersDozen::Vehicles
