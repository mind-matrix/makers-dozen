#pragma once

#include <cstdint>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Vehicles {

/// The linear red, green and blue of a colour of a recipe, 0xRRGGBB encoded as sRGB.
[[nodiscard]] Junk::Core::Vec3 linearColour(std::uint32_t colour) noexcept;

}  // namespace MakersDozen::Vehicles
