#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <set>
#include <span>
#include <vector>

#include "MakersDozen/Export/MeshSimplifier.h"

namespace MakersDozen::Export {
namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr std::uint32_t ROWS = 24;
constexpr std::uint32_t COLUMNS = 24;

/// A square sheet of one metre whose lower half hangs on the first of two joints and whose upper half on the second.
/// Its texture is cut from the bottom to the top in the middle.
Mesh sheet() {
    Mesh mesh{.m_name = "sheet", .m_material = 3};
    const auto rows = static_cast<float>(ROWS);
    const auto columns = static_cast<float>(COLUMNS);
    for (std::uint32_t row = 0; row <= ROWS; ++row) {
        for (std::uint32_t column = 0; column <= COLUMNS; ++column) {
            mesh.m_points.push_back({static_cast<float>(column) / columns, static_cast<float>(row) / rows, 0.0f});
            mesh.m_normals.push_back({0.0f, 0.0f, 1.0f});
            mesh.m_influences.push_back(
                {.m_joints = {static_cast<std::uint16_t>(row > ROWS / 2 ? 1 : 0)}, .m_weights = {1.0f}});
        }
    }
    const auto vertexOf = [&](std::uint32_t row, std::uint32_t column, bool isRight) {
        const std::uint32_t point = row * (COLUMNS + 1) + column;
        mesh.m_vertices.push_back({.m_point = point, .m_uv = {mesh.m_points[point].x + (isRight ? 5.0f : 0.0f), 0.0f}});
        return static_cast<std::uint32_t>(mesh.m_vertices.size() - 1);
    };
    std::vector<std::uint32_t> below;
    for (std::uint32_t row = 0; row <= ROWS; ++row) {
        std::vector<std::uint32_t> here;
        for (std::uint32_t column = 0; column <= COLUMNS + 1; ++column) {
            const bool isRight = column > COLUMNS / 2;
            here.push_back(vertexOf(row, isRight ? column - 1 : column, isRight));
        }
        for (std::uint32_t column = 0; row > 0 && column <= COLUMNS; ++column) {
            if (column != COLUMNS / 2) {
                mesh.m_triangles.insert(
                    mesh.m_triangles.end(),
                    {below[column],
                     below[column + 1],
                     here[column + 1],
                     below[column],
                     here[column + 1],
                     here[column]});
            }
        }
        below = here;
    }
    return mesh;
}

/// Two joints, the second of which stays, or bends the sheet by a right angle at its middle.
JointMoments bend(bool isBent) {
    const Quat turn = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.5f * std::numbers::pi_v<float>);
    const Vec3 middle{0.0f, 0.5f, 0.0f};
    JointMoments moments{.m_joints = 2, .m_moved = {{}, {}}};
    if (isBent) {
        moments.m_moved[1] = {.translation = middle - rotate(turn, middle), .rotation = turn};
    }
    return moments;
}

/// The surface of `triangles` in square metres.
float areaOf(const Mesh& mesh, std::span<const std::uint32_t> triangles) {
    float area = 0.0f;
    for (std::size_t corner = 0; corner < triangles.size(); corner += 3) {
        const auto place = [&](std::size_t at) {
            return mesh.m_points[mesh.m_vertices[triangles[corner + at]].m_point];
        };
        area += 0.5f * length(cross(place(1) - place(0), place(2) - place(0)));
    }
    return area;
}

TEST(MeshSimplifierTest, AFlatSheetNeedsFewTriangles) {
    const Mesh mesh = sheet();
    const std::vector<std::uint32_t> left = MeshSimplifier(mesh, bend(false)).triangles(0.001f);
    EXPECT_LT(left.size(), mesh.m_triangles.size() / 20);
    EXPECT_NEAR(areaOf(mesh, left), 1.0f, 1.0e-3f);
}

TEST(MeshSimplifierTest, NoTriangleCrossesACutOfTheTexture) {
    const Mesh mesh = sheet();
    const std::vector<std::uint32_t> left = MeshSimplifier(mesh, bend(false)).triangles(0.001f);
    ASSERT_FALSE(left.empty());
    for (std::size_t corner = 0; corner < left.size(); corner += 3) {
        const bool isRight = mesh.m_vertices[left[corner]].m_uv.x > 3.0f;
        EXPECT_EQ(mesh.m_vertices[left[corner + 1]].m_uv.x > 3.0f, isRight);
        EXPECT_EQ(mesh.m_vertices[left[corner + 2]].m_uv.x > 3.0f, isRight);
    }
}

TEST(MeshSimplifierTest, KeepsTheLineItBendsAt) {
    const Mesh mesh = sheet();
    const std::vector<std::uint32_t> left = MeshSimplifier(mesh, bend(true)).triangles(0.001f);
    std::set<float> heights;
    for (const std::uint32_t corner : left) {
        heights.insert(mesh.m_points[mesh.m_vertices[corner].m_point].y);
    }
    EXPECT_TRUE(heights.contains(0.5f));
}

TEST(MeshSimplifierTest, LeavesLessTheFurtherItMayStray) {
    Mesh mesh = sheet();
    for (Vec3& point : mesh.m_points) {
        point.z = 0.05f * std::sin(6.0f * point.x) * std::cos(5.0f * point.y);
    }
    const MeshSimplifier simplifier(mesh, bend(false));
    const std::size_t fine = simplifier.triangles(0.0005f).size();
    const std::size_t coarse = simplifier.triangles(0.005f).size();
    EXPECT_LT(fine, mesh.m_triangles.size());
    EXPECT_LT(coarse, fine / 2);
    EXPECT_TRUE(simplifier.triangles(10.0f).empty());
}

/// A sheet with waves.
Mesh waves() {
    Mesh mesh = sheet();
    for (Vec3& point : mesh.m_points) {
        point.z = 0.05f * std::sin(6.0f * point.x) * std::cos(5.0f * point.y);
    }
    return mesh;
}

/// How many points within `focus` the simple form of `mesh` has that is made with `foci`.
std::size_t pointsWithin(const Mesh& mesh, const Focus& focus, std::span<const Focus> foci) {
    std::set<std::uint32_t> points;
    for (const std::uint32_t corner : MeshSimplifier(mesh, bend(false), foci).triangles(0.003f)) {
        const std::uint32_t point = mesh.m_vertices[corner].m_point;
        if (length(mesh.m_points[point] - focus.m_middle) < focus.m_radius) {
            points.insert(point);
        }
    }
    return points.size();
}

TEST(MeshSimplifierTest, KeepsMoreInAFocus) {
    const Mesh mesh = waves();
    const std::vector<Focus> foci{{.m_middle = {0.25f, 0.5f, 0.0f}, .m_radius = 0.2f, .m_growth = 3.0f}};
    EXPECT_GT(pointsWithin(mesh, foci[0], foci), pointsWithin(mesh, foci[0], {}) * 3 / 2);
}

TEST(MeshSimplifierTest, AFocusWithinAnotherGrowsWithBoth) {
    const Mesh mesh = waves();
    const Focus inner{.m_middle = {0.3f, 0.5f, 0.0f}, .m_radius = 0.12f, .m_growth = 2.0f};
    const Focus outer{.m_middle = {0.35f, 0.5f, 0.0f}, .m_radius = 0.3f, .m_growth = 2.0f};
    const std::size_t both = pointsWithin(mesh, inner, std::vector{inner, outer});
    EXPECT_GT(both, pointsWithin(mesh, inner, std::vector{inner}));
    EXPECT_GT(both, pointsWithin(mesh, inner, std::vector{outer}));
}

TEST(MeshWithTest, KeepsOnlyWhatItsTrianglesNeed) {
    const Mesh mesh = sheet();
    const std::vector<std::uint32_t> last(mesh.m_triangles.end() - 3, mesh.m_triangles.end());
    const Mesh small = meshWith(mesh, last);
    EXPECT_EQ(small.m_name, "sheet");
    EXPECT_EQ(small.m_material, 3u);
    ASSERT_EQ(small.m_points.size(), 3u);
    ASSERT_EQ(small.m_vertices.size(), 3u);
    EXPECT_EQ(small.m_normals.size(), 3u);
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const Mesh::Vertex& vertex = small.m_vertices[small.m_triangles[corner]];
        const Mesh::Vertex& source = mesh.m_vertices[last[corner]];
        EXPECT_EQ(vertex.m_uv.x, source.m_uv.x);
        EXPECT_EQ(small.m_points[vertex.m_point].x, mesh.m_points[source.m_point].x);
        EXPECT_EQ(small.m_points[vertex.m_point].y, mesh.m_points[source.m_point].y);
        EXPECT_EQ(small.m_influences[vertex.m_point].m_joints[0], 1u);
    }
}

TEST(MendNormalsTest, TurnsOnlyThoseThatPointAway) {
    Mesh mesh = waves();
    const float slanted = std::cos(0.8f);
    mesh.m_normals[40] = {0.0f, 0.1f, -1.0f};
    mesh.m_normals[90] = {std::sin(0.8f), 0.0f, slanted};
    mendNormals(mesh);
    EXPECT_GT(mesh.m_normals[40].z, 0.9f);
    EXPECT_FLOAT_EQ(length(mesh.m_normals[40]), 1.0f);
    EXPECT_EQ(mesh.m_normals[90].z, slanted);
}

TEST(MendNormalsTest, LeavesThoseWhereTheTrianglesDisagree) {
    Mesh mesh = sheet();
    const std::vector<std::uint32_t> front = mesh.m_triangles;
    mesh.m_triangles.insert(mesh.m_triangles.end(), front.rbegin(), front.rend());
    mesh.m_normals[40] = {1.0f, 0.0f, 0.0f};
    mendNormals(mesh);
    EXPECT_EQ(mesh.m_normals[40].x, 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Export
