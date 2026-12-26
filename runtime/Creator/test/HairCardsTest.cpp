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

/// Checks that the points of `hair` are lit from the side that its triangles face, and from across the ribbon.
void expectLitFromTheFront(const HairMesh& hair) {
    const Export::Mesh& mesh = hair.m_mesh;
    ASSERT_FALSE(mesh.m_triangles.empty());
    for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 6) {
        const auto pointAt = [&](std::size_t place) {
            return mesh.m_vertices[mesh.m_triangles[corner + place]].m_point;
        };
        const std::uint32_t first = pointAt(0);
        const Vec3 along = mesh.m_points[pointAt(2)] - mesh.m_points[first];
        const Vec3 front = cross(mesh.m_points[pointAt(1)] - mesh.m_points[first], along);
        const Vec3& normal = mesh.m_normals[first];
        EXPECT_NEAR(length(normal), 1.0f, 1.0e-4f);
        EXPECT_GT(dot(normal, front), 0.0f);
        EXPECT_LT(std::abs(dot(normal, along)), 0.5f * length(along));
    }
}

TEST(HairLocksTest, AreLitFromTheSideTheyFace) {
    expectLitFromTheFront(hairLocks({.m_strands = ballOfHair(120, 30)}, 6000));
}

TEST(HairLocksTest, AreLitFromTheSideWhereTheyStandUpright) {
    Strands strands;
    for (std::uint32_t strand = 0; strand < 200; ++strand) {
        const float turn = 2.4f * static_cast<float>(strand);
        const float out = 0.05f * std::sqrt(static_cast<float>(strand) / 200.0f);
        const Vec3 root{out * std::cos(turn), HEAD_RADIUS, out * std::sin(turn)};
        const Vec3 way = root * (1.0f / length(root));
        for (int point = 0; point < STRAND_POINTS; ++point) {
            strands.m_points.push_back(root + way * (0.003f * static_cast<float>(point)));
        }
        strands.m_roots.push_back(strand);
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
    }
    expectLitFromTheFront(hairLocks({.m_strands = strands}, 2000));
}

TEST(HairLocksTest, EvenOutCoilsWhereTheyAreBroad) {
    Strands strands;
    for (std::uint32_t strand = 0; strand < 400; ++strand) {
        const float turn = 2.4f * static_cast<float>(strand);
        const float out = 0.09f * std::sqrt(static_cast<float>(strand) / 400.0f);
        for (int point = 0; point < 60; ++point) {
            const float coil = 0.6f * static_cast<float>(point);
            strands.m_points.push_back(
                {out * std::cos(turn) + 0.006f * std::cos(coil),
                 HEAD_RADIUS - 0.003f * static_cast<float>(point),
                 out * std::sin(turn) + 0.006f * std::sin(coil)});
        }
        strands.m_roots.push_back(strand);
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
    }
    const auto sharpestTurn = [&](std::size_t most) {
        const HairMesh hair = hairLocks({.m_strands = strands, .m_coils = true}, most);
        float least = 1.0f;
        for (std::size_t first = 0; first < hair.m_places.size();) {
            const std::vector<Vec3> line = nextRibbon(hair, first);
            for (std::size_t at = 2; at < line.size(); ++at) {
                const Vec3 before = line[at - 1] - line[at - 2];
                const Vec3 after = line[at] - line[at - 1];
                least = std::min(least, dot(before, after) / (length(before) * length(after)));
            }
        }
        return least;
    };
    constexpr float FOLDED = 0.75f;
    EXPECT_LT(sharpestTurn(40000), FOLDED);
    EXPECT_GT(sharpestTurn(700), FOLDED);
}

TEST(HairLocksTest, StayWithinTheirBudget) {
    const Strands strands = ballOfHair(120, 30);
    for (const std::size_t most : {2000u, 8000u}) {
        const HairMesh hair = hairLocks({.m_strands = strands}, most);

        EXPECT_LE(hair.m_mesh.m_triangles.size() / 3, most);
        EXPECT_GT(hair.m_mesh.m_triangles.size() / 3, most / 2);
    }
}

TEST(HairLocksTest, FollowTheHairTheyStandFor) {
    const Strands strands = ballOfHair(60, 12);

    const HairMesh hair = hairLocks({.m_strands = strands}, 20000);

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
    const Strands strands = ballOfHair(60, 12);
    const HairMesh hair = hairLocks({.m_strands = strands}, 4000);

    for (std::size_t point = 0; point < hair.m_mesh.m_points.size(); ++point) {
        EXPECT_GT(dot(hair.m_mesh.m_normals[point], hair.m_mesh.m_points[point]), 0.0f);
    }
}

TEST(HairLocksTest, AreNoneWithoutHair) {
    const Strands none;

    EXPECT_TRUE(hairLocks({.m_strands = none}, 4000).m_mesh.m_points.empty());
}

TEST(HairLocksTest, AreWiderWhenFewer) {
    const Strands strands = ballOfHair(120, 30);
    const HairMesh many = hairLocks({.m_strands = strands}, 20000);
    const std::vector<std::uint32_t> among = strandsOf(many.m_places);

    const HairMesh few = hairLocks({.m_strands = strands, .m_among = among}, 1500);

    const std::vector<std::uint32_t> chosen = strandsOf(few.m_places);
    EXPECT_LT(chosen.size(), among.size() / 4);
    EXPECT_TRUE(std::ranges::includes(among, chosen));
    const auto widest = [](const HairMesh& hair) {
        float width = 0.0f;
        for (std::size_t point = 0; point < hair.m_mesh.m_points.size(); point += 2) {
            width = std::max(width, length(hair.m_mesh.m_points[point + 1] - hair.m_mesh.m_points[point]));
        }
        return width;
    };
    EXPECT_GT(widest(few), 1.5f * widest(many));
}

TEST(HeadStrandsTest, FollowTheHairAndThinTowardsTheTip) {
    const Strands strands = ballOfHair(20, 12);
    const HairInks inks{.m_root = {0.2f, 0.1f, 0.05f}, .m_tip = {0.8f, 0.6f, 0.4f}};

    const HairStrands hair = headStrands({.m_strands = strands}, inks, strands.count() / 4);

    const Export::Strands& lines = hair.m_strands;
    ASSERT_EQ(lines.m_starts.size(), strands.count() / 4 + 1);
    for (std::size_t line = 0; line + 1 < lines.m_starts.size(); ++line) {
        const std::size_t root = lines.m_starts[line];
        const std::size_t tip = lines.m_starts[line + 1] - 1;
        const std::span<const Vec3> strand = strands.strand(hair.m_places[root].m_strand);
        EXPECT_LT(length(lines.m_points[root] - strand.front()), 1.0e-4f);
        EXPECT_LT(length(lines.m_points[tip] - strand.back()), 1.0e-4f);
        EXPECT_NEAR(lines.m_radii[root], strands.m_width, 0.01f * strands.m_width);
        EXPECT_LT(lines.m_radii[tip], 0.2f * lines.m_radii[root]);
        EXPECT_GT(lines.m_colours[tip][1], lines.m_colours[root][1]);
    }
}

TEST(ShortStrandsTest, HaveTheColourOfTheirKind) {
    const Strands strands = ballOfHair(20, 2);
    const HairInks inks{.m_brow = {0.0f, 0.5f, 0.0f}, .m_beard = {0.5f, 0.0f, 0.0f}};

    const HairStrands brows = shortStrands(strands, HairInk::BROW, inks, 1000);

    ASSERT_EQ(brows.m_strands.m_starts.size(), strands.count() + 1);
    EXPECT_EQ(brows.m_strands.m_colours.front()[0], 0);
    EXPECT_GT(brows.m_strands.m_colours.front()[1], 100);
}

TEST(StrandInfluencesTest, LieBetweenTheKnownPlaces) {
    const std::vector<StrandPlace> places{{4, 1.0f}, {2, 0.0f}, {4, 0.0f}, {2, 0.5f}};
    const auto only = [](std::uint16_t joint) { return Export::Influences{.m_joints = {joint}, .m_weights = {1.0f}}; };
    const std::vector<Export::Influences> influences{only(1), only(5), only(3), only(6)};

    const StrandInfluences known(places, influences);

    const Export::Influences between = known.at({4, 0.25f});
    EXPECT_EQ(between.m_joints[0], 3);
    EXPECT_FLOAT_EQ(between.m_weights[0], 0.75f);
    EXPECT_EQ(between.m_joints[1], 1);
    EXPECT_EQ(known.at({2, 0.0f}).m_joints[0], 5);
    EXPECT_EQ(known.at({2, 0.9f}).m_joints[0], 6);
}

TEST(SingleHairsTest, AreEveryHairWhenThereAreFew) {
    const Strands strands = ballOfHair(20, 2);
    const std::vector<HairRoot> roots(strands.count(), {.m_normal = {0.0f, 1.0f, 0.0f}});

    const HairMesh hair = singleHairs(strands, roots, HairInk::BROW, {.m_most = 1000});

    std::size_t ribbons = 0;
    for (std::size_t first = 0; first < hair.m_places.size(); ++ribbons) {
        EXPECT_FALSE(nextRibbon(hair, first).empty());
    }
    EXPECT_EQ(ribbons, strands.count());
}

TEST(SingleHairsTest, AreWiderWhenEachStandsForSeveral) {
    const Strands strands = ballOfHair(40, 5);
    const std::vector<HairRoot> roots(strands.count(), {.m_normal = {0.0f, 1.0f, 0.0f}});

    const HairMesh all = singleHairs(strands, roots, HairInk::BEARD, {.m_most = strands.count()});
    const HairMesh some = singleHairs(strands, roots, HairInk::BEARD, {.m_most = strands.count() / 4});

    const auto width = [](const HairMesh& hair) { return length(hair.m_mesh.m_points[1] - hair.m_mesh.m_points[0]); };
    EXPECT_NEAR(static_cast<float>(some.m_places.size()), 0.25f * static_cast<float>(all.m_places.size()), 1.0f);
    EXPECT_NEAR(width(some), 2.0f * width(all), 0.02f * width(all));
}

TEST(SingleHairsTest, ArePlainerFromAfar) {
    const Strands strands = ballOfHair(20, 2);
    const std::vector<HairRoot> roots(strands.count(), {.m_normal = {0.0f, 1.0f, 0.0f}});

    const HairMesh near = singleHairs(strands, roots, HairInk::BROW, {.m_most = 1000});
    const HairMesh far = singleHairs(strands, roots, HairInk::BROW, {.m_most = 1000, .m_points = 2, .m_stout = 3.0f});

    const auto width = [](const HairMesh& hair) { return length(hair.m_mesh.m_points[1] - hair.m_mesh.m_points[0]); };
    EXPECT_EQ(far.m_mesh.m_triangles.size(), strands.count() * 6);
    EXPECT_GT(near.m_mesh.m_triangles.size(), far.m_mesh.m_triangles.size());
    EXPECT_NEAR(width(far), 3.0f * width(near), 0.01f * width(near));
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
