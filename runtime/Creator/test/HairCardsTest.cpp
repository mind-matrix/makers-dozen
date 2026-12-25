#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "MakersDozen/Creator/HairCards.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t TEXELS = 128;
constexpr float HEAD_RADIUS = 0.1f;
constexpr int STRAND_POINTS = 12;

/// Hair all over the top of a ball, each strand of which follows the ball downwards for a tenth of a turn and more.
[[nodiscard]] Strands ballOfHair(int around, int rings) {
    Strands strands;
    for (int ring = 1; ring <= rings; ++ring) {
        for (int step = 0; step < around; ++step) {
            const float turn = 6.2831853f * static_cast<float>(step) / static_cast<float>(around);
            const float from = 1.2f * static_cast<float>(ring) / static_cast<float>(rings);
            for (int point = 0; point < STRAND_POINTS; ++point) {
                const float down = from + 0.8f * static_cast<float>(point) / (STRAND_POINTS - 1);
                const float radius = HEAD_RADIUS + 0.004f;
                strands.m_points.push_back(
                    Vec3{std::sin(down) * std::cos(turn), std::cos(down), std::sin(down) * std::sin(turn)} * radius);
            }
            strands.m_roots.push_back(static_cast<std::uint32_t>(strands.count()));
            strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
        }
    }
    return strands;
}

/// How far `point` is from the closest straight piece between `line`.
[[nodiscard]] float distanceTo(std::span<const Vec3> line, const Vec3& point) {
    float least = std::numeric_limits<float>::max();
    for (std::size_t at = 0; at + 1 < line.size(); ++at) {
        const Vec3 way = line[at + 1] - line[at];
        const float share = std::clamp(dot(point - line[at], way) / dot(way, way), 0.0f, 1.0f);
        least = std::min(least, length(point - line[at] - way * share));
    }
    return least;
}

/// The middle line of the ribbon that starts at the point `first` of `hair`, and moves `first` past it.
[[nodiscard]] std::vector<Vec3> nextRibbon(const HairMesh& hair, std::size_t& first) {
    const std::uint32_t strand = hair.m_places[first].m_strand;
    std::vector<Vec3> line;
    for (; first < hair.m_places.size() && hair.m_places[first].m_strand == strand; first += 2) {
        line.push_back((hair.m_mesh.m_points[first] + hair.m_mesh.m_points[first + 1]) * 0.5f);
    }
    return line;
}

[[nodiscard]] std::uint8_t alphaAt(const ColourImage& picture, float across, float down) {
    const auto column = static_cast<std::size_t>(across * static_cast<float>(picture.m_width));
    const auto row = static_cast<std::size_t>(down * static_cast<float>(picture.m_height));
    return picture.m_texels[(row * picture.m_width + column) * 4 + 3];
}

TEST(HairLocksTest, StayWithinTheirBudget) {
    const Strands strands = ballOfHair(120, 30);
    for (const std::size_t most : {2000u, 8000u}) {
        const HairMesh hair = hairLocks(strands, {}, 1.0f, false, most);

        EXPECT_LE(hair.m_mesh.m_triangles.size() / 3, most);
        EXPECT_GT(hair.m_mesh.m_triangles.size() / 3, most / 2);
    }
}

TEST(HairLocksTest, FollowTheHairTheyStandFor) {
    const Strands strands = ballOfHair(60, 12);

    const HairMesh hair = hairLocks(strands, {}, 1.0f, false, 4000);

    ASSERT_FALSE(hair.m_places.empty());
    for (std::size_t first = 0; first < hair.m_places.size();) {
        const std::span<const Vec3> strand = strands.strand(hair.m_places[first].m_strand);
        const std::vector<Vec3> line = nextRibbon(hair, first);
        EXPECT_LT(length(line.front() - strand.front()), 1.0e-4f);
        EXPECT_LT(length(line.back() - strand.back()), 1.0e-4f);
        for (const Vec3& point : strand) {
            EXPECT_LT(distanceTo(line, point), 0.0015f);
        }
    }
}

TEST(HairLocksTest, FaceAwayFromTheHead) {
    const HairMesh hair = hairLocks(ballOfHair(60, 12), {}, 1.0f, false, 4000);

    for (std::size_t point = 0; point < hair.m_mesh.m_points.size(); ++point) {
        EXPECT_GT(dot(hair.m_mesh.m_normals[point], hair.m_mesh.m_points[point]), 0.0f);
    }
}

TEST(HairLocksTest, AreNoneWithoutHair) {
    EXPECT_TRUE(hairLocks({}, {}, 1.0f, false, 4000).m_mesh.m_points.empty());
}

TEST(SingleHairsTest, AreEveryHairWhenThereAreFew) {
    const Strands strands = ballOfHair(20, 2);
    const std::vector<HairRoot> roots(strands.count(), {.m_normal = {0.0f, 1.0f, 0.0f}});

    const HairMesh hair = singleHairs(strands, roots, HairInk::BROW, 1000);

    std::size_t ribbons = 0;
    for (std::size_t first = 0; first < hair.m_places.size(); ++ribbons) {
        EXPECT_FALSE(nextRibbon(hair, first).empty());
    }
    EXPECT_EQ(ribbons, strands.count());
}

TEST(SingleHairsTest, AreWiderWhenEachStandsForSeveral) {
    const Strands strands = ballOfHair(40, 5);
    const std::vector<HairRoot> roots(strands.count(), {.m_normal = {0.0f, 1.0f, 0.0f}});

    const HairMesh all = singleHairs(strands, roots, HairInk::BEARD, strands.count());
    const HairMesh some = singleHairs(strands, roots, HairInk::BEARD, strands.count() / 4);

    const auto width = [](const HairMesh& hair) { return length(hair.m_mesh.m_points[1] - hair.m_mesh.m_points[0]); };
    EXPECT_NEAR(static_cast<float>(some.m_places.size()), 0.25f * static_cast<float>(all.m_places.size()), 1.0f);
    EXPECT_NEAR(width(some), 2.0f * width(all), 0.02f * width(all));
}

TEST(HairPictureTest, LetsLightThroughBetweenTheHairsOfALock) {
    const ColourImage picture = hairPicture({.m_root = {0.2f, 0.1f, 0.05f}, .m_tip = {0.3f, 0.2f, 0.1f}}, TEXELS);
    std::size_t clear = 0;
    std::size_t covered = 0;
    for (float across = 0.004f; across < 0.125f; across += 1.0f / TEXELS) {
        (alphaAt(picture, across, 0.9f) < 64 ? clear : covered) += 1;
    }

    EXPECT_GT(clear, 0u);
    EXPECT_GT(covered, 0u);
}

TEST(HairPictureTest, PaintsSingleHairsWhole) {
    const ColourImage picture = hairPicture({}, TEXELS);

    for (const float across : {0.78f, 0.84f, 0.91f, 0.97f}) {
        EXPECT_EQ(alphaAt(picture, across, 0.1f), 255) << across;
        EXPECT_EQ(alphaAt(picture, across, 0.9f), 255) << across;
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
