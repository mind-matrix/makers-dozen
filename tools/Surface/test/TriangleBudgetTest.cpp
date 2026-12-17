#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/TriangleBudget.h"

namespace MakersDozen::Tools::Surface {
namespace {

SurfacedMesh grid(std::uint32_t cells) {
    SurfacedMesh mesh;
    const std::uint32_t side = cells + 1;
    for (std::uint32_t y = 0; y < side; ++y) {
        for (std::uint32_t x = 0; x < side; ++x) {
            Character::MeshVertex vertex;
            const float u = static_cast<float>(x) / static_cast<float>(cells);
            const float v = static_cast<float>(y) / static_cast<float>(cells);
            vertex.m_position = {u, v, 0.0f};
            vertex.m_normal = {0.0f, 0.0f, 1.0f};
            vertex.m_uv = {u, v};
            vertex.m_weights = {1.0f, 0.0f, 0.0f, 0.0f};
            mesh.m_mesh.m_vertices.push_back(vertex);
            mesh.m_vertexSurfaces.push_back(SKIN_SURFACE);
        }
    }
    for (std::uint32_t y = 0; y < cells; ++y) {
        for (std::uint32_t x = 0; x < cells; ++x) {
            const std::uint32_t corner = y * side + x;
            mesh.m_mesh.m_indices.insert(
                mesh.m_mesh.m_indices.end(),
                {corner, corner + 1, corner + side + 1, corner, corner + side + 1, corner + side});
        }
    }
    return mesh;
}

TEST(TriangleBudgetTest, SimplifiesAFlatGridToTheBudget) {
    const SurfacedMesh mesh = grid(16);
    const BudgetedMesh budgeted = fitTriangleBudget(mesh, 64);
    EXPECT_TRUE(budgeted.m_withinBudget);
    const std::size_t triangles = budgeted.m_mesh.m_mesh.m_indices.size() / 3;
    EXPECT_LE(triangles, 64u);
    EXPECT_GT(triangles, 0u);
    EXPECT_EQ(budgeted.m_mesh.m_mesh.m_vertices.size(), budgeted.m_mesh.m_vertexSurfaces.size());
    EXPECT_LT(budgeted.m_mesh.m_mesh.m_vertices.size(), mesh.m_mesh.m_vertices.size());
    for (const std::uint32_t index : budgeted.m_mesh.m_mesh.m_indices) {
        EXPECT_LT(index, budgeted.m_mesh.m_mesh.m_vertices.size());
    }
}

TEST(TriangleBudgetTest, KeepsTheCornersOfTheGrid) {
    const BudgetedMesh budgeted = fitTriangleBudget(grid(8), 8);
    int corners = 0;
    for (const Character::MeshVertex& vertex : budgeted.m_mesh.m_mesh.m_vertices) {
        const bool atX = vertex.m_position[0] == 0.0f || vertex.m_position[0] == 1.0f;
        const bool atY = vertex.m_position[1] == 0.0f || vertex.m_position[1] == 1.0f;
        corners += atX && atY ? 1 : 0;
    }
    EXPECT_EQ(corners, 4);
}

TEST(TriangleBudgetTest, NamesTheInputVertexEachKeptVertexCameFrom) {
    const SurfacedMesh mesh = grid(16);
    const BudgetedMesh budgeted = fitTriangleBudget(mesh, 64);
    const std::vector<Character::MeshVertex>& kept = budgeted.m_mesh.m_mesh.m_vertices;
    ASSERT_EQ(budgeted.m_sourceVertices.size(), kept.size());
    for (std::size_t vertex = 0; vertex < kept.size(); ++vertex) {
        const std::uint32_t source = budgeted.m_sourceVertices[vertex];
        ASSERT_LT(source, mesh.m_mesh.m_vertices.size());
        EXPECT_EQ(kept[vertex].m_position, mesh.m_mesh.m_vertices[source].m_position);
        if (vertex > 0) {
            EXPECT_LT(budgeted.m_sourceVertices[vertex - 1], source);
        }
    }
}

TEST(TriangleBudgetTest, ReturnsAMeshWithinBudgetUnchanged) {
    const SurfacedMesh mesh = grid(2);
    const BudgetedMesh budgeted = fitTriangleBudget(mesh, 8);
    EXPECT_TRUE(budgeted.m_withinBudget);
    EXPECT_EQ(budgeted.m_mesh.m_mesh.m_indices, mesh.m_mesh.m_indices);
    EXPECT_EQ(budgeted.m_mesh.m_mesh.m_vertices.size(), mesh.m_mesh.m_vertices.size());
    ASSERT_EQ(budgeted.m_sourceVertices.size(), mesh.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < budgeted.m_sourceVertices.size(); ++vertex) {
        EXPECT_EQ(budgeted.m_sourceVertices[vertex], vertex);
    }
}

TEST(TriangleBudgetTest, ReportsABudgetItCannotMeet) {
    const std::array<std::array<float, 3>, 4> corners{
        {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
    const std::array<std::array<std::uint32_t, 3>, 4> faces{{{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}}};
    SurfacedMesh tetrahedron;
    for (std::size_t face = 0; face < faces.size(); ++face) {
        for (std::size_t corner = 0; corner < 3; ++corner) {
            Character::MeshVertex vertex;
            vertex.m_position = corners[faces[face][corner]];
            vertex.m_normal = {0.0f, 0.0f, 1.0f};
            vertex.m_uv = {static_cast<float>(face) * 0.25f + static_cast<float>(corner) * 0.05f, 0.0f};
            tetrahedron.m_mesh.m_indices.push_back(static_cast<std::uint32_t>(tetrahedron.m_mesh.m_vertices.size()));
            tetrahedron.m_mesh.m_vertices.push_back(vertex);
            tetrahedron.m_vertexSurfaces.push_back(SKIN_SURFACE);
        }
    }
    const BudgetedMesh budgeted = fitTriangleBudget(tetrahedron, 1);
    EXPECT_FALSE(budgeted.m_withinBudget);
    EXPECT_EQ(budgeted.m_mesh.m_mesh.m_indices.size(), tetrahedron.m_mesh.m_indices.size());
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
