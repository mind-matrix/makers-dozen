#pragma once

#include <cstddef>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles::TestSupport {

/// Pieces of a vehicle that touch each other, but not the rest of it.
struct LoosePieces {
    Junk::Core::Aabb m_bounds{};
    std::size_t m_triangles = 0;
};

/// What hangs loose on `shape`, whose measures are `frame`: every group of its pieces but the largest that is more than
/// `room` away from all others. A piece is what is connected by its triangles.
[[nodiscard]] std::vector<LoosePieces> loosePiecesOf(const VehicleFrame& frame, const VehicleShape& shape, float room);

}  // namespace MakersDozen::Vehicles::TestSupport
