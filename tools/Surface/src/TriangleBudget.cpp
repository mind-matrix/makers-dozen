#include "MakersDozen/Tools/Surface/TriangleBudget.h"

#include <meshoptimizer.h>

#include <array>
#include <cstddef>
#include <numeric>
#include <utility>
#include <vector>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr std::size_t ATTRIBUTE_COUNT = 5;
constexpr std::array<float, ATTRIBUTE_COUNT> ATTRIBUTE_WEIGHTS{0.5f, 0.5f, 0.5f, 1.0f, 1.0f};
constexpr float MAX_RELATIVE_ERROR = 1.0f;
constexpr std::uint32_t UNUSED = UINT32_MAX;

}  // namespace

BudgetedMesh fitTriangleBudget(const SurfacedMesh& mesh, std::uint32_t maxTriangles) {
    const std::vector<Character::MeshVertex>& vertices = mesh.m_mesh.m_vertices;
    const std::vector<std::uint32_t>& indices = mesh.m_mesh.m_indices;
    const std::size_t targetIndices = static_cast<std::size_t>(maxTriangles) * TRIANGLE_CORNERS;
    if (indices.size() <= targetIndices) {
        std::vector<std::uint32_t> identity(vertices.size());
        std::iota(identity.begin(), identity.end(), 0u);
        return BudgetedMesh{.m_mesh = mesh, .m_sourceVertices = std::move(identity), .m_withinBudget = true};
    }

    std::vector<float> positions;
    std::vector<float> attributes;
    positions.reserve(vertices.size() * 3);
    attributes.reserve(vertices.size() * ATTRIBUTE_COUNT);
    for (const Character::MeshVertex& vertex : vertices) {
        positions.insert(positions.end(), vertex.m_position.begin(), vertex.m_position.end());
        attributes.insert(attributes.end(), vertex.m_normal.begin(), vertex.m_normal.end());
        attributes.insert(attributes.end(), vertex.m_uv.begin(), vertex.m_uv.end());
    }
    std::vector<std::uint32_t> simplified(indices.size());
    const std::size_t kept = meshopt_simplifyWithAttributes(
        simplified.data(),
        indices.data(),
        indices.size(),
        positions.data(),
        vertices.size(),
        3 * sizeof(float),
        attributes.data(),
        ATTRIBUTE_COUNT * sizeof(float),
        ATTRIBUTE_WEIGHTS.data(),
        ATTRIBUTE_COUNT,
        nullptr,
        targetIndices,
        MAX_RELATIVE_ERROR,
        0,
        nullptr);
    simplified.resize(kept);

    BudgetedMesh budgeted;
    budgeted.m_withinBudget = kept <= targetIndices;
    std::vector<std::uint32_t> remap(vertices.size(), UNUSED);
    for (const std::uint32_t index : simplified) {
        remap[index] = 0;
    }
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
        if (remap[vertex] == UNUSED) {
            continue;
        }
        remap[vertex] = static_cast<std::uint32_t>(budgeted.m_mesh.m_mesh.m_vertices.size());
        budgeted.m_mesh.m_mesh.m_vertices.push_back(vertices[vertex]);
        budgeted.m_mesh.m_vertexSurfaces.push_back(mesh.m_vertexSurfaces[vertex]);
        budgeted.m_sourceVertices.push_back(static_cast<std::uint32_t>(vertex));
    }
    budgeted.m_mesh.m_mesh.m_indices.reserve(simplified.size());
    for (const std::uint32_t index : simplified) {
        budgeted.m_mesh.m_mesh.m_indices.push_back(remap[index]);
    }
    return budgeted;
}

}  // namespace MakersDozen::Tools::Surface
