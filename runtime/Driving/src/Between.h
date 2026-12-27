#pragma once

#include "Junk/Core/Transform.h"

namespace MakersDozen::Driving {

/// The place `share` of the way from `from` to `to`, with the scale 1.
[[nodiscard]] Junk::Core::Transform
between(const Junk::Core::Transform& from, const Junk::Core::Transform& to, float share);

}  // namespace MakersDozen::Driving
