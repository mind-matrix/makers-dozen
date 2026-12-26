#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/MovingPart.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float CHEST = 1.2f;
constexpr int SIDE = 9;
constexpr float SPACING = 0.01f;
constexpr std::size_t MIDDLE = SIDE * SIDE / 2;

/// Points that are where they are told to be.
class ToldPoints final : public PointMotionInterface {
public:
    explicit ToldPoints(std::vector<Vec3> places) : m_places(std::move(places)) {
    }

    void follow(const SoftMotion&) override {
    }
    Vec3 place(std::size_t point) const override {
        return m_places[point];
    }

private:
    std::vector<Vec3> m_places;
};

/// A level sheet that faces up, rests `height` above the ground and moves up by `rises`.
[[nodiscard]] MovingPart sheet(float height, float rises) {
    MovingPart part;
    std::vector<Vec3> risen;
    for (int row = 0; row < SIDE; ++row) {
        for (int column = 0; column < SIDE; ++column) {
            const Vec3 rest{static_cast<float>(column) * SPACING, height, static_cast<float>(row) * SPACING};
            const auto point = static_cast<std::uint32_t>(part.m_mesh.m_points.size());
            part.m_mesh.m_points.push_back(rest);
            part.m_mesh.m_normals.push_back({0.0f, 1.0f, 0.0f});
            part.m_mesh.m_vertices.push_back({.m_point = point});
            risen.push_back(rest + Vec3{0.0f, rises, 0.0f});
        }
    }
    for (std::uint32_t row = 0; row + 1 < SIDE; ++row) {
        for (std::uint32_t column = 0; column + 1 < SIDE; ++column) {
            const std::uint32_t at = row * SIDE + column;
            part.m_mesh.m_triangles.insert(
                part.m_mesh.m_triangles.end(), {at, at + SIDE, at + 1, at + 1, at + SIDE, at + SIDE + 1});
        }
    }
    part.m_motion = std::make_unique<ToldPoints>(std::move(risen));
    return part;
}

/// `upper` as outerwear, then `under` as a top, once they are laid in order.
[[nodiscard]] std::vector<MovingPart> laid(MovingPart upper, MovingPart under) {
    std::vector<MovingPart> parts;
    upper.m_slot = ClothSlot::OUTER;
    under.m_slot = ClothSlot::TOP;
    parts.push_back(std::move(upper));
    parts.push_back(std::move(under));
    layInOrder(parts);
    return parts;
}

/// The body everyone starts out as, and its surface as something shown.
class ShownBodyTest : public ::testing::Test {
protected:
    const BodyShape m_body = Testing::bodySpace().shape({});
    ShownSurface m_shown{.m_surface = &Testing::bodySpace().surface(), .m_shape = &m_body.m_surface};
};

TEST(InfluencesTest, AreSharesWithTheGreatestFirst) {
    const Export::Influences shares = exported({.m_joints = {4, 9, 7}, .m_weights = {51, 153, 51}});

    EXPECT_EQ(shares.m_joints[0], 9);
    EXPECT_NEAR(shares.m_weights[0], 0.6f, 1.0e-5f);
    EXPECT_NEAR(shares.m_weights[1], 0.2f, 1.0e-5f);
    EXPECT_NEAR(std::accumulate(shares.m_weights.begin(), shares.m_weights.end(), 0.0f), 1.0f, 1.0e-5f);
}

TEST_F(ShownBodyTest, HasEveryTriangleWhenNothingIsHidden) {
    const Export::Mesh mesh = meshOf(m_shown);

    EXPECT_EQ(mesh.m_triangles.size(), m_shown.m_surface->triangles().size());
    EXPECT_EQ(mesh.m_vertices.size(), m_shown.m_surface->sources().size());
    EXPECT_EQ(mesh.m_points.size(), mesh.m_influences.size());
}

TEST_F(ShownBodyTest, LeavesOutWhatClothesHide) {
    std::vector<bool> isLeftOut;
    std::ranges::transform(
        m_body.m_surface.m_positions, std::back_inserter(isLeftOut), [](const Vec3& point) { return point.y < CHEST; });
    m_shown.m_isLeftOut = &isLeftOut;

    const Export::Mesh mesh = meshOf(m_shown);

    ASSERT_FALSE(mesh.m_triangles.empty());
    for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 3) {
        const auto height = [&](std::size_t at) {
            return mesh.m_points[mesh.m_vertices[mesh.m_triangles[corner + at]].m_point].y;
        };
        EXPECT_GE(std::max({height(0), height(1), height(2)}), CHEST);
    }
    EXPECT_EQ(mesh.m_points.size(), keptPoints(m_shown).size());
}

TEST_F(ShownBodyTest, DrawsPointsInWhereClothesLieOnThem) {
    const std::vector<float> inwards(m_body.m_surface.m_positions.size(), 0.003f);
    m_shown.m_inwards = inwards;

    const Export::Mesh mesh = meshOf(m_shown);

    const std::vector<std::uint32_t> kept = keptPoints(m_shown);
    ASSERT_EQ(mesh.m_points.size(), kept.size());
    for (std::size_t point = 0; point < kept.size(); point += 97) {
        const Vec3 way = m_body.m_surface.m_positions[kept[point]] - mesh.m_points[point];
        EXPECT_NEAR(dot(way, m_body.m_surface.m_normals[kept[point]]), 0.003f, 1.0e-5f);
    }
}

TEST_F(ShownBodyTest, GivesEachMuscleThatSkinFollowsAJoint) {
    const std::vector<std::string> names{"calf", "biceps"};
    std::vector<std::uint8_t> muscles(m_body.m_surface.m_positions.size(), 0);
    std::vector<std::array<float, 2>> follows(muscles.size());
    for (std::size_t point = 0; point < 300; ++point) {
        muscles[point] = 1;
        follows[point][0] = point < 100 ? 1.0f : 0.1f;
    }

    const MovingPart skin = skinPart(m_shown, {names, muscles, follows}, Testing::bodySpace().flesh().first());

    ASSERT_EQ(skin.m_groups.size(), 1u);
    EXPECT_EQ(skin.m_groups.front().m_name, "muscle_biceps");
    EXPECT_EQ(skin.m_groups.front().m_kind, Export::JointKind::MUSCLE);
    EXPECT_EQ(skin.m_groups.front().m_points.size(), 100u);
    EXPECT_NE(skin.m_motion, nullptr);
}

TEST_F(ShownBodyTest, HasNoMotionOfItsOwnWithoutMuscles) {
    const std::vector<std::string> names{"calf"};
    const std::vector<std::uint8_t> muscles(m_body.m_surface.m_positions.size(), 0);
    const std::vector<std::array<float, 2>> follows(muscles.size());

    const MovingPart skin = skinPart(m_shown, {names, muscles, follows}, Testing::bodySpace().flesh().first());

    EXPECT_TRUE(skin.m_groups.empty());
    EXPECT_EQ(skin.m_motion, nullptr);
}

TEST(LayInOrderTest, RestsClearOfTheClothUnderIt) {
    const std::vector<MovingPart> parts = laid(sheet(1.003f, 0.0f), sheet(1.0f, 0.0f));

    EXPECT_NEAR(parts.front().m_mesh.m_points[MIDDLE].y, 1.009f, 1.0e-5f);
}

TEST(LayInOrderTest, LeavesClothThatIsClearAnyway) {
    const std::vector<MovingPart> parts = laid(sheet(1.02f, 0.0f), sheet(1.0f, 0.004f));

    EXPECT_FLOAT_EQ(parts.front().m_mesh.m_points[MIDDLE].y, 1.02f);
    EXPECT_FLOAT_EQ(parts.front().m_motion->place(MIDDLE).y, 1.02f);
}

TEST(LayInOrderTest, GivesWayToTheClothUnderItAsThatMoves) {
    const std::vector<MovingPart> parts = laid(sheet(1.004f, 0.0f), sheet(1.0f, 0.005f));

    EXPECT_NEAR(parts.front().m_motion->place(MIDDLE).y, 1.014f, 1.0e-5f);
}

TEST(LayInOrderTest, NeverPushesClothFar) {
    const std::vector<MovingPart> parts = laid(sheet(1.004f, 0.0f), sheet(1.0f, 0.2f));

    EXPECT_NEAR(parts.front().m_motion->place(MIDDLE).y, 1.016f, 1.0e-5f);
}

TEST(LayInOrderTest, StaysClearOfTheVeryEdgeOfTheClothUnderIt) {
    const std::vector<MovingPart> parts = laid(sheet(1.004f, 0.0f), sheet(1.0f, 0.005f));

    EXPECT_NEAR(parts.front().m_mesh.m_points.front().y, 1.009f, 1.0e-5f);
    EXPECT_NEAR(parts.front().m_motion->place(0).y, 1.014f, 1.0e-5f);
}

TEST(LayInOrderTest, LetsClothHangPastTheEdgeOfTheClothUnderIt) {
    MovingPart above = sheet(1.004f, 0.0f);
    for (Vec3& point : above.m_mesh.m_points) {
        point.x -= 0.03f;
    }
    const std::vector<MovingPart> parts = laid(std::move(above), sheet(1.0f, 0.005f));

    EXPECT_FLOAT_EQ(parts.front().m_mesh.m_points.front().y, 1.004f);
    EXPECT_FLOAT_EQ(parts.front().m_motion->place(0).y, 1.004f);
}

TEST(LayInOrderTest, LaysEachGarmentOverThoseItIsWornOnTopOf) {
    std::vector<MovingPart> parts;
    for (const ClothSlot slot : {ClothSlot::OUTER, ClothSlot::TOP, ClothSlot::BOTTOM, ClothSlot::SHOES}) {
        parts.push_back(sheet(1.0f + 0.001f * static_cast<float>(parts.size() == 3 ? 0 : 2 - parts.size()), 0.0f));
        parts.back().m_slot = slot;
    }

    layInOrder(parts);

    EXPECT_EQ(parts[0].m_wornOver, (std::vector<std::size_t>{1, 2}));
    EXPECT_EQ(parts[1].m_wornOver, (std::vector<std::size_t>{2}));
    EXPECT_TRUE(parts[2].m_wornOver.empty());
    EXPECT_TRUE(parts[3].m_wornOver.empty());
    EXPECT_FLOAT_EQ(parts[2].m_mesh.m_points[MIDDLE].y, 1.0f);
    EXPECT_NEAR(parts[1].m_mesh.m_points[MIDDLE].y, 1.009f, 1.0e-5f);
    EXPECT_NEAR(parts[0].m_mesh.m_points[MIDDLE].y, 1.018f, 1.0e-5f);
}

TEST(LayInOrderTest, KeepsClothUnderWhatIsWornOverItAsItSwings) {
    const std::vector<MovingPart> parts = laid(sheet(1.02f, 0.0f), sheet(1.0f, 0.045f));

    const float outer = parts[0].m_motion->place(MIDDLE).y;
    const float top = parts[1].m_motion->place(MIDDLE).y;
    EXPECT_NEAR(outer - top, 0.009f, 1.0e-5f);
    EXPECT_NEAR(outer, 1.032f, 1.0e-5f);
    EXPECT_EQ(parts[1].m_wornUnder, (std::vector<std::size_t>{0}));
}

TEST(HairPartTest, IsHeldByTheHeadAloneWithoutGuides) {
    constexpr std::size_t HEAD = 101;
    const std::vector<StrandPlace> places(SIDE * SIDE);

    const MovingPart hair = hairPart(sheet(1.7f, 0.0f).m_mesh, places, {}, HEAD, 8);

    EXPECT_TRUE(hair.m_groups.empty());
    EXPECT_EQ(hair.m_motion, nullptr);
    ASSERT_EQ(hair.m_mesh.m_influences.size(), places.size());
    EXPECT_EQ(hair.m_mesh.m_influences.front().m_joints[0], HEAD);
    EXPECT_FLOAT_EQ(hair.m_mesh.m_influences.front().m_weights[0], 1.0f);
}

TEST(HairPartTest, GetsJointsForTheHairThatSwings) {
    constexpr std::size_t HEAD = 101;
    std::vector<StrandPlace> places(SIDE * SIDE);
    for (std::size_t point = 0; point < places.size(); ++point) {
        places[point].m_along = point < MIDDLE ? 0.0f : 1.0f;
    }
    const std::vector<GuideHold> holds(1);

    const MovingPart hair = hairPart(sheet(1.7f, 0.0f).m_mesh, places, holds, HEAD, 4);

    ASSERT_FALSE(hair.m_groups.empty());
    EXPECT_LE(hair.m_groups.size(), 4u);
    std::size_t swinging = 0;
    for (const SoftGroup& group : hair.m_groups) {
        EXPECT_EQ(group.m_parent, HEAD);
        EXPECT_EQ(group.m_kind, Export::JointKind::HAIR);
        swinging += group.m_points.size();
    }
    EXPECT_EQ(swinging, places.size() - MIDDLE);
}

}  // namespace
}  // namespace MakersDozen::Creator
