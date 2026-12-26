#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <span>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/Garment.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr int SIDE = 6;
constexpr float SPACING = 0.05f;
constexpr float SWING = 0.12f;
constexpr float GAP = 0.02f;
/// How far the sheet is in front of the middle of the body.
constexpr float FRONT = 0.2f;

/// A sheet of cloth that hangs from its upper edge, freer the further down, and faces along z, carried by one joint.
class ClothMotionTest : public testing::Test {
protected:
    ClothMotionTest() {
        for (int row = 0; row < SIDE; ++row) {
            for (int column = 0; column < SIDE; ++column) {
                m_shape.m_positions.push_back(
                    {static_cast<float>(column - SIDE / 2) * SPACING, 1.0f - static_cast<float>(row) * SPACING, FRONT});
                m_shape.m_normals.push_back({0.0f, 0.0f, 1.0f});
                m_influences.push_back({.m_weights = {255, 0, 0, 0}});
                const auto at = static_cast<std::uint16_t>(row * SIDE + column);
                m_nodes.m_nodes.push_back(
                    {.m_vertex = at,
                     .m_swing = SWING * static_cast<float>(row) / (SIDE - 1),
                     .m_down = {0.0f, -1.0f, 0.0f}});
                if (column + 1 < SIDE) {
                    m_nodes.m_links.push_back({.m_nodes = {at, static_cast<std::uint16_t>(at + 1)}});
                }
                if (row + 1 < SIDE) {
                    m_nodes.m_links.push_back({.m_nodes = {at, static_cast<std::uint16_t>(at + SIDE)}});
                }
                if (row + 1 < SIDE && column + 1 < SIDE) {
                    const auto below = static_cast<std::uint16_t>(at + SIDE);
                    const auto beside = static_cast<std::uint16_t>(at + 1);
                    m_nodes.m_triangles.push_back({at, below, beside});
                    m_nodes.m_triangles.push_back({beside, below, static_cast<std::uint16_t>(below + 1)});
                }
            }
        }
    }

    [[nodiscard]] ClothMotion motion(std::span<const ClothLimb> limbs = {}) const {
        return {m_nodes, m_shape, m_influences, std::vector<float>(m_nodes.m_nodes.size(), GAP), limbs};
    }

    static void run(
        ClothMotion& motion,
        int frames,
        const Vec3& velocity,
        const Vec3& wind,
        std::span<const ClothLimb> limbs = {}) {
        Transform joint;
        for (int frame = 0; frame < frames; ++frame) {
            motion.advance(FRAME, std::vector<Transform>(256, joint), {.m_wind = wind}, limbs);
            joint.translation = joint.translation + velocity * FRAME;
        }
    }

    static constexpr std::size_t HEM = static_cast<std::size_t>(SIDE) * SIDE - SIDE / 2;

    SurfaceShape m_shape;
    std::vector<JointInfluences> m_influences;
    ClothNodes m_nodes;
};

TEST_F(ClothMotionTest, HangsStillOnSomeoneWhoStands) {
    ClothMotion motion = this->motion();

    run(motion, 60, {}, {});

    for (std::size_t node = 0; node < motion.size(); ++node) {
        EXPECT_LT(length(motion.swung(node)), 1.0e-4f);
        EXPECT_LT(length(motion.leant(node)), 1.0e-3f);
    }
}

TEST_F(ClothMotionTest, TrailsBehindABodyThatMoves) {
    ClothMotion motion = this->motion();

    run(motion, 20, {0.0f, 0.0f, -1.5f}, {});

    EXPECT_GT(motion.swung(HEM).z, 0.01f);
}

TEST_F(ClothMotionTest, BillowsWithTheWindAndTurnsWithIt) {
    ClothMotion motion = this->motion();

    run(motion, 45, {}, {0.0f, 0.0f, 3.5f});

    EXPECT_GT(motion.swung(HEM).z, 0.02f);
    EXPECT_GT(motion.leant(HEM).y, 0.01f);
}

TEST_F(ClothMotionTest, KeepsOffTheSkin) {
    ClothMotion motion = this->motion();

    run(motion, 45, {}, {0.0f, 0.0f, -4.0f});

    for (std::size_t node = 0; node < motion.size(); ++node) {
        EXPECT_GE(motion.swung(node).z, -GAP - 1.0e-4f);
    }
}

TEST_F(ClothMotionTest, NeverSwingsFurtherThanItMay) {
    ClothMotion motion = this->motion();

    run(motion, 40, {4.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 9.0f});

    for (std::size_t node = 0; node < motion.size(); ++node) {
        EXPECT_LE(length(motion.swung(node)), m_nodes.m_nodes[node].m_swing + 1.0e-4f);
    }
}

TEST_F(ClothMotionTest, GivesWayToALimbThatPointsAtIt) {
    const ClothLimb hanging{
        .m_from = {0.0f, 0.75f, 0.0f}, .m_to = {0.0f, 0.55f, 0.0f}, .m_fromRadius = 0.05f, .m_toRadius = 0.05f};
    ClothLimb raised = hanging;
    raised.m_to = {0.0f, 0.75f, FRONT};
    ClothMotion motion = this->motion(std::span(&hanging, 1));

    run(motion, 30, {}, {}, std::span(&hanging, 1));
    const float before = motion.swung(HEM).z;
    run(motion, 30, {}, {}, std::span(&raised, 1));

    EXPECT_NEAR(before, 0.0f, 1.0e-4f);
    EXPECT_GT(motion.swung(HEM).z, 0.02f);
    EXPECT_NEAR(depthIn(raised, m_shape.m_positions[HEM] + motion.swung(HEM)), 0.0f, 1.0e-4f);
}

TEST_F(ClothMotionTest, StaysWhereItLiesInALimbAtRest) {
    const ClothLimb limb{
        .m_from = {0.0f, 0.75f, 0.0f}, .m_to = {0.0f, 0.75f, FRONT}, .m_fromRadius = 0.05f, .m_toRadius = 0.05f};
    ClothMotion motion = this->motion(std::span(&limb, 1));

    run(motion, 30, {}, {}, std::span(&limb, 1));

    EXPECT_LT(length(motion.swung(HEM)), 1.0e-4f);
}

TEST_F(ClothMotionTest, LeavesSleevesWhereALimbMeetsThem) {
    const ClothLimb hanging{
        .m_from = {0.0f, 0.75f, 0.0f}, .m_to = {0.0f, 0.55f, 0.0f}, .m_fromRadius = 0.05f, .m_toRadius = 0.05f};
    ClothLimb raised = hanging;
    raised.m_to = {0.0f, 0.75f, FRONT};
    for (ClothNodes::Node& node : m_nodes.m_nodes) {
        node.m_isSleeve = true;
    }
    ClothMotion motion = this->motion(std::span(&hanging, 1));

    run(motion, 30, {}, {}, std::span(&raised, 1));

    EXPECT_LT(length(motion.swung(HEM)), 1.0e-4f);
}

/// A limb raised forwards and down by the same amount, thinner at its lower end.
constexpr ClothLimb RAISED{
    .m_from = {0.0f, 1.0f, 0.0f},
    .m_to = {0.0f, 0.6f, 0.4f},
    .m_fromRadius = 0.1f,
    .m_toRadius = 0.06f};

TEST(WayOutTest, LeadsAcrossTheLimbToTheSideOfTheCloth) {
    const Vec3 way = wayOut(RAISED, {0.0f, 0.8f, 0.2f}, {0.0f, 0.0f, 1.0f}, 0.0f);

    EXPECT_NEAR(way.x, 0.0f, 1.0e-5f);
    EXPECT_NEAR(way.y, 0.08f * std::sqrt(0.5f), 1.0e-5f);
    EXPECT_NEAR(way.z, 0.08f * std::sqrt(0.5f), 1.0e-5f);
}

TEST(WayOutTest, LeavesClothAsDeepAsItMayBe) {
    EXPECT_NEAR(depthIn(RAISED, {0.05f, 0.8f, 0.2f}), 0.03f, 1.0e-5f);
    EXPECT_NEAR(length(wayOut(RAISED, {0.0f, 0.8f, 0.2f}, {0.0f, 0.0f, 1.0f}, 0.03f)), 0.05f, 1.0e-5f);
}

TEST(WayOutTest, LeavesWhatIsOutside) {
    EXPECT_FLOAT_EQ(depthIn(RAISED, {0.09f, 0.8f, 0.2f}), 0.0f);
    EXPECT_FLOAT_EQ(length(wayOut(RAISED, {0.09f, 0.8f, 0.2f}, {0.0f, 0.0f, 1.0f}, 0.0f)), 0.0f);
}

TEST(WayOutTest, LeavesClothTheLimbPointsAwayFrom) {
    EXPECT_FLOAT_EQ(length(wayOut(RAISED, {0.0f, 0.8f, 0.2f}, {0.0f, 0.0f, -1.0f}, 0.0f)), 0.0f);
}

TEST(ClothNodesTest, HoldTheCollarAndFreeTheHem) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/tee.mdca"));
    ASSERT_NE(file, nullptr);
    const std::unique_ptr<Garment> tee =
        Garment::create(*file, body.m_cage.size(), Testing::bodySpace().surface().surfaceSize());
    ASSERT_NE(tee, nullptr);
    ASSERT_NE(tee->nodes(), nullptr);
    const SurfaceShape shape = tee->shape(body, {});
    const auto height = [&](const ClothNodes::Node& node) { return shape.m_positions[node.m_vertex].y; };

    const auto [lowest, highest] = std::ranges::minmax_element(tee->nodes()->m_nodes, {}, height);

    EXPECT_GT(lowest->m_swing, 0.04f);
    EXPECT_LT(highest->m_swing, 0.001f);
}

TEST(ClothNodesTest, KnowTheSleevesFromTheTrunk) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/shirt.mdca"));
    ASSERT_NE(file, nullptr);
    const std::unique_ptr<Garment> shirt =
        Garment::create(*file, body.m_cage.size(), Testing::bodySpace().surface().surfaceSize());
    ASSERT_NE(shirt, nullptr);
    const SurfaceShape shape = shirt->shape(body, {});
    const auto aside = [&](std::size_t vertex) { return std::abs(shape.m_positions[vertex].x); };

    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        if (aside(vertex) > 0.40f) {
            EXPECT_TRUE(shirt->nodeInfluences()[vertex].m_isSleeve);
        } else if (aside(vertex) < 0.10f) {
            EXPECT_FALSE(shirt->nodeInfluences()[vertex].m_isSleeve);
        }
    }
}

TEST(ClothNodesTest, AreMissingFromShoes) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/trainers.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(ClothNodes::create(*file, 1u << 16u), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
