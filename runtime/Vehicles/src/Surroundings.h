#pragma once

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Showroom.h"

namespace MakersDozen::Vehicles {

/// The light arriving in the middle of `setting` from `direction`, a unit vector, without that of its lamps. Linear.
[[nodiscard]] Junk::Core::Vec3 surroundingLight(Setting setting, const Junk::Core::Vec3& direction);

}  // namespace MakersDozen::Vehicles
