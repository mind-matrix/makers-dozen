#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "MakersDozen/Tools/Surface/HiddenSurfaces.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr std::uint32_t GRID = 10;
constexpr float SPACING = 0.01f;

/// Appends a `columns` by `rows` grid of quads of surface `surface`, its lower corner at (`x`, `y`) and at height
/// `z`, facing +Z; returns the index of its first vertex.
std::uint32_t addGrid(
    SurfacedMesh& mesh,
    std::uint32_t surface,
    float x,
    float y,
    float z,
    std::uint32_t columns,
    std::uint32_t rows) {
    const auto first = static_cast<std::uint32_t>(mesh.m_mesh.m_vertices.size());
    for (std::uint32_t row = 0; row <= rows; ++row) {
        for (std::uint32_t column = 0; column <= columns; ++column) {
            mesh.m_mesh.m_vertices.push_back(Character::MeshVertex{
                .m_position = {x + static_cast<float>(column) * SPACING, y + static_cast<float>(row) * SPACING, z},
                .m_normal = {0.0f, 0.0f, 1.0f}});
            mesh.m_vertexSurfaces.push_back(surface);
        }
    }
    for (std::uint32_t row = 0; row < rows; ++row) {
        for (std::uint32_t column = 0; column < columns; ++column) {
            const std::uint32_t corner = first + row * (columns + 1) + column;
            const std::uint32_t above = corner + columns + 1;
            mesh.m_mesh.m_indices.insert(
                mesh.m_mesh.m_indices.end(), {corner, corner + 1, above + 1, corner, above + 1, above});
        }
    }
    return first;
}

/// How many triangles of `surface` the mesh still draws.
std::size_t drawnTriangles(const SurfacedMesh& mesh, std::uint32_t surface) {
    std::size_t count = 0;
    for (std::size_t corner = 0; corner + 2 < mesh.m_mesh.m_indices.size(); corner += 3) {
        count += mesh.m_vertexSurfaces[mesh.m_mesh.m_indices[corner]] == surface ? 1U : 0U;
    }
    return count;
}

/// Whether the mesh still draws a triangle of `surface` with a corner at grid column `column` and row `row` of the
/// grid whose first vertex is `first`.
bool drawsNear(const SurfacedMesh& mesh, std::uint32_t first, std::uint32_t column, std::uint32_t row) {
    const std::uint32_t vertex = first + row * (GRID + 1) + column;
    return std::ranges::find(mesh.m_mesh.m_indices, vertex) != mesh.m_mesh.m_indices.end();
}

TEST(HiddenSurfacesTest, HidesSkinUnderALayerButABandUnderItsEdges) {
    SurfacedMesh mesh;
    const std::uint32_t skin = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    const std::size_t vertices = mesh.m_mesh.m_vertices.size();
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.02, .m_margin = 1});
    EXPECT_EQ(mesh.m_mesh.m_vertices.size(), vertices);
    EXPECT_EQ(drawnTriangles(mesh, 1), 6u * (GRID + 1) * 2);
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        EXPECT_FALSE(drawsNear(mesh, skin, 0, row)) << row;
        EXPECT_FALSE(drawsNear(mesh, skin, 3, row)) << row;
        EXPECT_TRUE(drawsNear(mesh, skin, 4, row)) << row;
        EXPECT_TRUE(drawsNear(mesh, skin, 5, row)) << row;
        EXPECT_TRUE(drawsNear(mesh, skin, GRID, row)) << row;
    }
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), (GRID - 4) * GRID * 2);
}

TEST(HiddenSurfacesTest, KeepsAWiderBandForAWiderMargin) {
    SurfacedMesh mesh;
    const std::uint32_t skin = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.02, .m_margin = 2});
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        EXPECT_FALSE(drawsNear(mesh, skin, 2, row)) << row;
        EXPECT_TRUE(drawsNear(mesh, skin, 3, row)) << row;
    }
}

TEST(HiddenSurfacesTest, KeepsWhatALayerCoversOnlyFartherThanTheReach) {
    SurfacedMesh mesh;
    addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.03f, GRID + 1, GRID + 1);
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.02, .m_margin = 0});
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), GRID * GRID * 2);
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.04, .m_margin = 0});
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), 0u);
}

TEST(HiddenSurfacesTest, OnlyCoveringSurfacesWornLaterHideAnything) {
    SurfacedMesh mesh;
    addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, GRID + 1, GRID + 1);
    addGrid(mesh, 2, -0.005f, -0.005f, -0.01f, GRID + 1, GRID + 1);
    SurfacedMesh cutout = mesh;
    hideCoveredSurfaces(cutout, {false, false, true}, CoverTest{.m_reach = 0.02, .m_margin = 0});
    EXPECT_EQ(drawnTriangles(cutout, SKIN_SURFACE), GRID * GRID * 2);
    EXPECT_EQ(drawnTriangles(cutout, 1), (GRID + 1) * (GRID + 1) * 2);
    hideCoveredSurfaces(mesh, {false, true, true}, CoverTest{.m_reach = 0.02, .m_margin = 0});
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), 0u);
    EXPECT_EQ(drawnTriangles(mesh, 1), (GRID + 1) * (GRID + 1) * 2);
    EXPECT_EQ(drawnTriangles(mesh, 2), (GRID + 1) * (GRID + 1) * 2);
}

TEST(HiddenSurfacesTest, HidesAGarmentWornUnderAnother) {
    SurfacedMesh mesh;
    addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, 0.0f, 0.0f, 0.005f, GRID, GRID);
    addGrid(mesh, 2, -0.005f, -0.005f, 0.01f, GRID + 1, GRID + 1);
    hideCoveredSurfaces(mesh, {false, true, true}, CoverTest{.m_reach = 0.02, .m_margin = 0});
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), 0u);
    EXPECT_EQ(drawnTriangles(mesh, 1), 0u);
}

TEST(HiddenSurfacesTest, CountsVerticesAtOnePositionAsOne) {
    SurfacedMesh mesh;
    const std::uint32_t left = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, 5, GRID);
    addGrid(mesh, SKIN_SURFACE, 5 * SPACING, 0.0f, 0.0f, GRID - 5, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.02, .m_margin = 1});
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        const std::uint32_t seam = left + row * 6 + 5;
        const std::uint32_t inside = seam - 1;
        EXPECT_NE(std::ranges::find(mesh.m_mesh.m_indices, seam), mesh.m_mesh.m_indices.end()) << row;
        EXPECT_NE(std::ranges::find(mesh.m_mesh.m_indices, inside), mesh.m_mesh.m_indices.end()) << row;
    }
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), (GRID - 4) * GRID * 2);
}

TEST(HiddenSurfacesTest, LeavesAPositionDrawnWhenAnyOfItsVerticesIsUncovered) {
    SurfacedMesh mesh;
    const std::uint32_t left = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, 3, GRID);
    const std::uint32_t right = addGrid(mesh, SKIN_SURFACE, 3 * SPACING, 0.0f, 0.0f, GRID - 3, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, GRID + 1, GRID + 1);
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        mesh.m_mesh.m_vertices[right + row * (GRID - 2)].m_normal = {1.0f, 0.0f, 0.0f};
    }
    hideCoveredSurfaces(mesh, {false, true}, CoverTest{.m_reach = 0.02, .m_margin = 0});
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        EXPECT_NE(std::ranges::find(mesh.m_mesh.m_indices, left + row * 4 + 3), mesh.m_mesh.m_indices.end()) << row;
    }
    EXPECT_EQ(drawnTriangles(mesh, SKIN_SURFACE), 2u * GRID * 2);
}

float shareAt(const std::vector<float>& shares, std::uint32_t first, std::uint32_t column, std::uint32_t row) {
    return shares[first + row * (GRID + 1) + column];
}

TEST(HiddenSurfacesTest, CountsAVertexAsCoveredWhenALayerWornOverItLiesWithinTheReach) {
    SurfacedMesh mesh;
    const std::uint32_t skin = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    const std::uint32_t layer = addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    const std::vector<float> shares = coveredShares(mesh, {false, true}, 0.02, 0);
    ASSERT_EQ(shares.size(), mesh.m_mesh.m_vertices.size());
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        for (std::uint32_t column = 0; column <= GRID; ++column) {
            EXPECT_FLOAT_EQ(shareAt(shares, skin, column, row), column <= 5 ? 1.0f : 0.0f) << column << " " << row;
        }
    }
    for (std::size_t vertex = layer; vertex < shares.size(); ++vertex) {
        EXPECT_FLOAT_EQ(shares[vertex], 0.0f);
    }
    for (const float share : coveredShares(mesh, {false, false}, 0.02, 0)) {
        EXPECT_FLOAT_EQ(share, 0.0f);
    }
    const std::vector<float> nearOnly = coveredShares(mesh, {false, true}, 0.005, 0);
    EXPECT_FLOAT_EQ(shareAt(nearOnly, skin, 2, 5), 0.0f);
}

TEST(HiddenSurfacesTest, FadesTheEdgeOfACoveredRegionOverAsManyEdgesAsItIsSoftened) {
    SurfacedMesh mesh;
    const std::uint32_t skin = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, GRID, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    const std::vector<float> shares = coveredShares(mesh, {false, true}, 0.02, 2);
    const std::uint32_t row = 5;
    EXPECT_FLOAT_EQ(shareAt(shares, skin, 3, row), 1.0f);
    for (std::uint32_t column = 3; column < 8; ++column) {
        EXPECT_GT(shareAt(shares, skin, column, row), shareAt(shares, skin, column + 1, row)) << column;
    }
    EXPECT_LT(shareAt(shares, skin, 5, row), 1.0f);
    EXPECT_GT(shareAt(shares, skin, 6, row), 0.0f);
    const std::vector<float> once = coveredShares(mesh, {false, true}, 0.02, 1);
    EXPECT_FLOAT_EQ(shareAt(once, skin, 7, row), 0.0f);
    EXPECT_FLOAT_EQ(shareAt(once, skin, 6, row), 2.0f / 7.0f);
    EXPECT_FLOAT_EQ(shareAt(once, skin, 5, row), 5.0f / 7.0f);
    EXPECT_FLOAT_EQ(shareAt(once, skin, 4, row), 1.0f);
    EXPECT_FLOAT_EQ(shareAt(shares, skin, 8, row), 0.0f);
}

TEST(HiddenSurfacesTest, GivesVerticesAtOnePositionOneCoveredShare) {
    SurfacedMesh mesh;
    const std::uint32_t left = addGrid(mesh, SKIN_SURFACE, 0.0f, 0.0f, 0.0f, 5, GRID);
    const std::uint32_t right = addGrid(mesh, SKIN_SURFACE, 5 * SPACING, 0.0f, 0.0f, GRID - 5, GRID);
    addGrid(mesh, 1, -0.005f, -0.005f, 0.01f, 6, GRID + 1);
    const std::vector<float> shares = coveredShares(mesh, {false, true}, 0.02, 1);
    for (std::uint32_t row = 0; row <= GRID; ++row) {
        const float seam = shares[left + row * 6 + 5];
        EXPECT_FLOAT_EQ(shares[right + row * (GRID - 4)], seam) << row;
        EXPECT_LT(seam, 1.0f) << row;
        EXPECT_GT(seam, 0.5f) << row;
    }
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
