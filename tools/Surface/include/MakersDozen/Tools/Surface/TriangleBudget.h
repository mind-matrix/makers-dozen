#pragma once

#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {

/// A mesh simplified towards a triangle budget.
struct BudgetedMesh {
    SurfacedMesh m_mesh;
    /// For each vertex of `m_mesh`, the index of the input vertex it was copied from.
    std::vector<std::uint32_t> m_sourceVertices;
    /// Whether the mesh fits the budget; simplification stops short when collapsing more edges would tear seams.
    bool m_withinBudget = false;
};

/// `mesh` simplified with meshoptimizer to at most `maxTriangles` triangles, collapsing edges by position, normal and
/// texture coordinate error so that UV seams and surface borders hold, then with unused vertices dropped and the rest
/// kept in their original order. A mesh already within budget is returned as it is.
[[nodiscard]] BudgetedMesh fitTriangleBudget(const SurfacedMesh& mesh, std::uint32_t maxTriangles);

}  // namespace MakersDozen::Tools::Surface
