#pragma once

#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {

/// How `hideCoveredSurfaces` decides that a layer hides a surface. Lengths are in metres.
struct CoverTest {
    /// How far along a vertex's normal an outer layer may lie and still hide it.
    double m_reach = 0.06;
    /// How many edges in from a surface's uncovered parts its vertices stay drawn, so that a band of it stays under
    /// every opening of the layers over it.
    std::uint32_t m_margin = 1;
};

/// Removes the triangles of `mesh` that the layers worn over them hide, so that skin, or a garment worn under another,
/// cannot show through the layer above as the body moves or changes shape. A vertex of surface `s` is covered when the
/// ray from it along its normal meets, within `test.m_reach`, a triangle of a surface worn after it (a higher surface
/// number) for which `covering` is true; surfaces outside `covering` hide nothing. Vertices at one position count as
/// one, so seams do not open. A vertex stays drawn when any vertex within `test.m_margin` edges of it on its surface
/// is not covered, and a triangle is removed when none of its corners stays drawn. Vertices are kept, so that what
/// maps onto them still does.
void hideCoveredSurfaces(SurfacedMesh& mesh, const std::vector<bool>& covering, const CoverTest& test = {});

/// For each vertex of `mesh`, how much of it lies under the layers worn over it, in [0, 1]: covered as for
/// `hideCoveredSurfaces` (within `reach` along its normal, by a surface worn after it for which `covering` is true)
/// counts 1 and uncovered 0, and then each position's share is averaged with those of the positions next to it on its
/// surface `softening` times, so that the edge of a covered region fades over about that many edges. Vertices at one
/// position count as one and share one value.
[[nodiscard]] std::vector<float>
coveredShares(const SurfacedMesh& mesh, const std::vector<bool>& covering, double reach, std::uint32_t softening);

}  // namespace MakersDozen::Tools::Surface
