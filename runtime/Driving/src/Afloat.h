#pragma once

#include "Junk/Core/Aabb.h"
#include "MakersDozen/Water/FloatingHull.h"

namespace MakersDozen::Driving {

/// What has a box with the bounds `bounds` in the space of its body float with the share `deep` of its height under
/// water when it weighs `mass` kilograms.
[[nodiscard]] Water::FloatingHull boxAfloat(const Junk::Core::Aabb& bounds, float mass, float deep);

}  // namespace MakersDozen::Driving
