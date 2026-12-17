#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/MeshParts.h"

namespace MakersDozen::Tools::Surface {
namespace {

SurfacedMesh threeSurfaces() {
    SurfacedMesh mesh;
    const std::array<std::uint32_t, 9> surfaces{0, 2, 0, 0, 1, 1, 1, 2, 2};
    for (std::uint32_t vertex = 0; vertex < surfaces.size(); ++vertex) {
        Character::MeshVertex meshVertex;
        meshVertex.m_position = {static_cast<float>(vertex), 0.0f, 0.0f};
        mesh.m_mesh.m_vertices.push_back(meshVertex);
        mesh.m_vertexSurfaces.push_back(surfaces[vertex]);
    }
    mesh.m_mesh.m_indices = {7, 8, 1, 0, 2, 3, 4, 5, 6, 8, 7, 1};
    return mesh;
}

TEST(MeshPartsTest, TakesTheNamedSurfacesOutIntoPartsOverTheirOwnVertices) {
    const std::array<std::uint32_t, 1> cutouts{2};
    const SplitMesh split = splitSurfaces(threeSurfaces(), cutouts);
    ASSERT_EQ(split.m_parts.size(), 1u);
    EXPECT_EQ(split.m_parts[0].m_surface, 2u);
    EXPECT_EQ(split.m_parts[0].m_sourceVertices, (std::vector<std::uint32_t>{7, 8, 1}));
    EXPECT_EQ(split.m_parts[0].m_indices, (std::vector<std::uint32_t>{0, 1, 2, 1, 0, 2}));
}

TEST(MeshPartsTest, KeepsTheRestInOrderWithoutTheVerticesOnlyThePartsUsed) {
    const std::array<std::uint32_t, 1> cutouts{2};
    const SplitMesh split = splitSurfaces(threeSurfaces(), cutouts);
    EXPECT_EQ(split.m_restSourceVertices, (std::vector<std::uint32_t>{0, 2, 3, 4, 5, 6}));
    EXPECT_EQ(split.m_rest.m_mesh.m_indices, (std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(split.m_rest.m_vertexSurfaces, (std::vector<std::uint32_t>{0, 0, 0, 1, 1, 1}));
    ASSERT_EQ(split.m_rest.m_mesh.m_vertices.size(), 6u);
    EXPECT_EQ(split.m_rest.m_mesh.m_vertices[1].m_position[0], 2.0f);
}

TEST(MeshPartsTest, GivesEachNamedSurfaceItsOwnPartInTheOrderNamedAndSkipsEmptyOnes) {
    const std::array<std::uint32_t, 3> cutouts{2, 5, 1};
    const SplitMesh split = splitSurfaces(threeSurfaces(), cutouts);
    ASSERT_EQ(split.m_parts.size(), 2u);
    EXPECT_EQ(split.m_parts[0].m_surface, 2u);
    EXPECT_EQ(split.m_parts[1].m_surface, 1u);
    EXPECT_EQ(split.m_parts[1].m_sourceVertices, (std::vector<std::uint32_t>{4, 5, 6}));
    EXPECT_EQ(split.m_rest.m_mesh.m_indices, (std::vector<std::uint32_t>{0, 1, 2}));
}

TEST(MeshPartsTest, LeavesAMeshWithoutPartsWhole) {
    const SurfacedMesh mesh = threeSurfaces();
    const SplitMesh split = splitSurfaces(mesh, {});
    EXPECT_TRUE(split.m_parts.empty());
    EXPECT_EQ(split.m_rest.m_mesh.m_indices, mesh.m_mesh.m_indices);
    EXPECT_EQ(split.m_restSourceVertices, (std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6, 7, 8}));
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
