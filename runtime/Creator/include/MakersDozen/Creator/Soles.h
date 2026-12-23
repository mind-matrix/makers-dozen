#pragma once

#include <array>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// What a character stands on: the undersides of its feet, or of its shoes.
struct Soles {
    /// The lowest places along each foot at rest, left then right, in the character's space.
    std::array<std::vector<Junk::Core::Vec3>, 2> m_points{};

    /// The height of the floor under a character at rest; 0 when there are no places.
    [[nodiscard]] float ground() const;
};

/// Finds the soles of `surface`, which are the skin or the shoes of a body whose ankles, left then right, are at rest
/// at `ankles`.
[[nodiscard]] Soles solesOf(std::span<const Junk::Core::Vec3> surface, const std::array<Junk::Core::Vec3, 2>& ankles);

}  // namespace MakersDozen::Creator
