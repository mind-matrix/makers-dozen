#pragma once

#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {

/// How far each of the follicles `roots` is behind the edge of the hair, in metres. `skin` are points spread over the
/// whole skin, of which those far from every follicle are bare. Follicles far behind the edge are as deep as the
/// closest bare point looked at, or `std::numeric_limits<float>::max()` without any.
[[nodiscard]] std::vector<float> hairlineDepths(
    std::span<const HairRoot> roots,
    std::span<const Junk::Core::Vec3> skin);

}  // namespace MakersDozen::Creator
