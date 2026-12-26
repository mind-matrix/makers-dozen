#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Export/MeshLayers.h"

namespace MakersDozen::Export {
namespace {

using Junk::Core::Vec3;

constexpr Tuck TUCK{.m_gap = 0.004f, .m_reach = 0.05f, .m_most = 0.05f};

/// A square of 0.4 metres at `height` that faces up, or down for a negative `up`, of `rows` by `rows` squares. Every
/// second row of its points is `bumps` higher. It follows `joint`.
Mesh sheet(float height, std::uint32_t rows, float bumps = 0.0f, float up = 1.0f, std::uint16_t joint = 0) {
    Mesh mesh;
    const float step = 0.4f / static_cast<float>(rows);
    for (std::uint32_t row = 0; row <= rows; ++row) {
        for (std::uint32_t column = 0; column <= rows; ++column) {
            const std::uint32_t at = row * (rows + 1) + column;
            mesh.m_points.push_back(
                {static_cast<float>(column) * step,
                 height + (row % 2 == 1 ? bumps : 0.0f),
                 static_cast<float>(row) * step});
            mesh.m_normals.push_back({0.0f, up, 0.0f});
            mesh.m_influences.push_back({.m_joints = {joint}, .m_weights = {1.0f}});
            mesh.m_vertices.push_back({.m_point = at});
            if (row < rows && column < rows) {
                const std::uint32_t next = at + rows + 1;
                mesh.m_triangles.insert(mesh.m_triangles.end(), {at, next, at + 1, at + 1, next, next + 1});
            }
        }
    }
    return mesh;
}

/// Says so for every point of `mesh`.
std::vector<bool> all(const Mesh& mesh) {
    return std::vector<bool>(mesh.m_points.size(), true);
}

/// How high the highest of the points of `mesh` is that are further than 0.05 metres from the edges of a sheet.
float highestInside(const Mesh& mesh) {
    float highest = -1.0f;
    for (const Vec3& point : mesh.m_points) {
        const bool isInside = point.x > 0.05f && point.x < 0.35f && point.z > 0.05f && point.z < 0.35f;
        highest = isInside ? std::max(highest, point.y) : highest;
    }
    return highest;
}

TEST(MeshLayersTest, KnowWhatIsCovered) {
    const Mesh over = sheet(1.01f, 4);
    const auto countOf = [&](const Mesh& under) { return std::ranges::count(coveredBy(under, over, 0.05f), true); };
    EXPECT_EQ(countOf(sheet(1.0f, 4)), 9);
    EXPECT_EQ(countOf(sheet(1.03f, 4)), 0);
    EXPECT_EQ(countOf(sheet(0.9f, 4)), 0);
    EXPECT_EQ(countOf(sheet(1.0f, 4, 0.0f, -1.0f)), 0);
}

TEST(MeshLayersTest, LeavesWhatWasNeverCovered) {
    Mesh hand = sheet(1.03f, 4);
    CoveredLayer(hand, std::vector<bool>(hand.m_points.size(), false), TUCK).tuck(hand, sheet(1.01f, 4));
    EXPECT_FLOAT_EQ(highestInside(hand), 1.03f);
}

TEST(MeshLayersTest, PullsInWhatSticksOut) {
    Mesh under = sheet(1.0f, 8, 0.02f);
    CoveredLayer(under, all(under), TUCK).tuck(under, sheet(1.01f, 4));
    EXPECT_LE(highestInside(under), 1.0061f);
    EXPECT_GT(highestInside(under), 0.98f);
}

TEST(MeshLayersTest, MovesNothingFurtherThanItMay) {
    Mesh under = sheet(1.02f, 4);
    const CoveredLayer layer(under, all(under), {.m_gap = 0.004f, .m_reach = 0.05f, .m_most = 0.03f});
    const JointMoments moments{.m_joints = 2, .m_moved = {{}, {.translation = {0.0f, -0.02f, 0.0f}}}};
    const Mesh over = sheet(1.01f, 4, 0.0f, 1.0f, 1);
    for (int time = 0; time < 3; ++time) {
        layer.tuck(under, over);
        layer.keep(under, over, moments, 0);
    }
    for (const Vec3& point : under.m_points) {
        EXPECT_GE(point.y, 0.99f - 1.0e-5f);
    }
}

TEST(MeshLayersTest, LeavesWhatIsFarEnoughUnder) {
    Mesh under = sheet(1.0f, 8);
    CoveredLayer(under, all(under), TUCK).tuck(under, sheet(1.01f, 4));
    for (const Vec3& point : under.m_points) {
        EXPECT_FLOAT_EQ(point.y, 1.0f);
    }
}

TEST(MeshLayersTest, KeepsLargeTrianglesUnderTheHollowsOfACoarseCover) {
    Mesh under = sheet(1.0f, 1);
    const Mesh over = sheet(1.012f, 4, -0.02f);
    CoveredLayer(under, all(under), {.m_reach = 0.05f, .m_most = 0.05f}).tuck(under, over);
    float highest = 0.0f;
    for (const Vec3& point : under.m_points) {
        highest = std::max(highest, point.y);
    }
    EXPECT_LT(highest, 0.9925f);
}

TEST(MeshLayersTest, LetsWhatIsCoveredFollowTheCover) {
    Mesh under = sheet(1.0f, 8);
    Mesh over = sheet(1.006f, 4, 0.0f, 1.0f, 7);
    for (Vec3& point : over.m_points) {
        point.x -= 0.2f;
    }
    CoveredLayer(under, all(under), TUCK).tuck(under, over);
    for (std::size_t point = 0; point < under.m_points.size(); ++point) {
        const auto& [x, y, z] = under.m_points[point];
        if (std::abs(x - 0.2f) > 0.01f && z > 0.01f && z < 0.39f) {
            EXPECT_EQ(under.m_influences[point].m_joints[0], x < 0.2f ? 7 : 0) << "at " << x;
        }
    }
}

TEST(MeshLayersTest, KeepsUnderWhatMovesAndLeavesTheRest) {
    using Junk::Core::Quat;
    const Quat onItsSide = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 1.5707963f);
    const JointMoments moments{
        .m_joints = 2,
        .m_moved = {
            {.translation = {0.0f, 0.0f, 0.0f}},
            {.translation = {0.0f, 0.05f, 0.0f}},
            {.translation = {-0.02f, 0.0f, 0.0f}, .rotation = onItsSide},
            {.translation = {0.0f, 0.0f, 0.0f}, .rotation = onItsSide},
        }};
    Mesh under = sheet(1.0f, 4);
    const Mesh over = sheet(1.01f, 4, 0.0f, 1.0f, 1);
    const CoveredLayer layer(under, all(under), TUCK);
    layer.keep(under, over, moments, 0);
    EXPECT_FLOAT_EQ(highestInside(under), 1.0f);
    layer.keep(under, over, moments, 1);
    for (const Vec3& point : under.m_points) {
        const bool isAtEdge = std::abs(point.x - 0.2f) > 0.15f || std::abs(point.z - 0.2f) > 0.15f;
        EXPECT_TRUE(isAtEdge || std::abs(point.y - 0.986f) < 1.0e-4f) << point.x << " " << point.y << " " << point.z;
    }
}

TEST(MeshLayersTest, LeavesWhatFacesTheOtherWayAndWhatIsOutOfReach) {
    Mesh facing = sheet(1.02f, 4, 0.0f, -1.0f);
    Mesh far = sheet(1.2f, 4);
    const Mesh over = sheet(1.0f, 4);
    CoveredLayer(facing, all(facing), TUCK).tuck(facing, over);
    CoveredLayer(far, all(far), TUCK).tuck(far, over);
    EXPECT_FLOAT_EQ(highestInside(facing), 1.02f);
    EXPECT_FLOAT_EQ(highestInside(far), 1.2f);
}

TEST(MeshLayersTest, LeavesWhatLiesPastAnOpenEdge) {
    Mesh under = sheet(1.02f, 4);
    Mesh over = sheet(1.0f, 4);
    for (Vec3& point : over.m_points) {
        point.x -= 0.41f;
    }
    CoveredLayer(under, all(under), TUCK).tuck(under, over);
    for (const Vec3& point : under.m_points) {
        EXPECT_FLOAT_EQ(point.y, 1.02f);
    }
}

}  // namespace
}  // namespace MakersDozen::Export
