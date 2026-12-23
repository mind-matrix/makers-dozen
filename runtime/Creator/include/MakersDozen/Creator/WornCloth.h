#pragma once

#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// A garment as it lies on a body at rest, for what has to stay outside of it.
struct WornCloth {
    std::vector<Junk::Core::Vec3> m_positions{};
    /// The joints each of the positions moves with; held by the garment.
    std::span<const JointInfluences> m_influences{};
    /// The share of its thickness it keeps where an arm leans on it: 1 for what lies on the skin, less for what hangs
    /// loosely.
    float m_firmness = 1.0f;
};

}  // namespace MakersDozen::Creator
