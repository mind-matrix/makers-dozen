#pragma once

#include "Junk/Core/Aabb.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles::TestSupport {

[[nodiscard]] inline Junk::Core::Aabb boundsOf(const ShapeMesh& mesh) {
    Junk::Core::Aabb bounds;
    for (const ShapeVertex& vertex : mesh.m_vertices) {
        bounds = merge(bounds, vertex.m_position);
    }
    return bounds;
}

/// The bounds of the parts of `shape` without its wheels.
[[nodiscard]] inline Junk::Core::Aabb boundsOf(const VehicleShape& shape) {
    Junk::Core::Aabb bounds;
    for (const ShapePart& part : shape.m_parts) {
        bounds = merge(merge(bounds, boundsOf(part.m_solid)), boundsOf(part.m_glass));
    }
    return bounds;
}

}  // namespace MakersDozen::Vehicles::TestSupport
