#pragma once

#include <vector>

#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// How a garment lies on a body.
struct FittedCloth {
    SurfaceShape m_shape{};
    /// How far each point may come closer to what it lies on, in metres.
    std::vector<float> m_gaps{};
    /// Whether what lies over each point holds it, so that it gets no further out than it lies. Empty for none.
    std::vector<bool> m_isHeld{};
    /// How far behind its place each point is drawn to stay under other clothes, from 0 to 1.
    std::vector<float> m_behind{};
    /// Triangles between points for which this says so are not drawn. Empty for none.
    std::vector<bool> m_isLeftOut{};
};

}  // namespace MakersDozen::Creator
