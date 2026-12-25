#pragma once

#include <cstdint>
#include <span>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// A picture, `side` texels wide and high, of what `values` says from 0 to 1 at the points of `surface`, laid out by
/// `uvs`, the texture coordinates of its render vertices. Texels a little outside of it take the value of its edge.
[[nodiscard]] ColourImage surfaceMap(
    const RefinedSurface& surface,
    std::span<const Junk::Core::Vec2> uvs,
    std::span<const Junk::Core::Vec3> values,
    std::uint32_t side);

}  // namespace MakersDozen::Creator
