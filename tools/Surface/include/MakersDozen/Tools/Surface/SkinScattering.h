#pragma once

#include <array>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"

namespace MakersDozen::Tools::Surface {

/// The scales the values of `skinScatteringValues` are measured against, in metres.
struct ScatteringScales {
    /// The radius of curvature whose value is 1; flatter surfaces get less, in proportion.
    double m_unitRadius = 0.004;
    /// The thickness whose value is 1, and the farthest a ray looks for the far side of a part.
    double m_fullThickness = 0.02;
};

/// For each vertex of `mesh` in its rest pose, the curvature and the thickness skin shading reads, each in [0, 1]:
/// the curvature is the mean, over the vertex's edges to other skin vertices, of how far the normal turns per metre
/// along the edge, times `scales.m_unitRadius`; the thickness is how far a ray from the vertex into the surface,
/// against its normal, travels before it leaves through a triangle whose corners are all skin, over
/// `scales.m_fullThickness`, or 1 when it leaves none that near. `skin[v]` says whether vertex `v` is skin; other
/// vertices get curvature 0 and thickness 1, as do all vertices when `skin` does not hold one flag per vertex.
[[nodiscard]] std::vector<std::array<float, 2>> skinScatteringValues(
    const Character::CharacterMesh& mesh,
    const std::vector<bool>& skin,
    const ScatteringScales& scales);

}  // namespace MakersDozen::Tools::Surface
