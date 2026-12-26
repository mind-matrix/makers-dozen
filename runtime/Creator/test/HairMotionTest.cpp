#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <vector>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Creator/HairMotion.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::size_t NODES = 6;
constexpr float SPACING = 0.05f;
constexpr float FRAME = 1.0f / 60.0f;

/// One guide that hangs straight down from the origin.
[[nodiscard]] HairMotion hanging(float stiffness) {
    std::vector<Vec3> points;
    for (std::size_t node = 0; node < NODES; ++node) {
        points.push_back({0.0f, -SPACING * static_cast<float>(node), 0.0f});
    }
    return {points, std::vector<float>(NODES, 0.0f), std::vector<float>(NODES, 0.0f), NODES, stiffness};
}

/// Where a node is while the head is at `head`.
[[nodiscard]] Vec3 placeOf(const HairMotion& motion, std::size_t node, const Transform& head = {}) {
    return transformPoint(head, motion.rest()[node]) + motion.swung(node);
}

void run(
    HairMotion& motion,
    float seconds,
    const Transform& head,
    std::span<const HairObstacle> obstacles = {},
    const Vec3& wind = {}) {
    for (float passed = 0.0f; passed < seconds; passed += FRAME) {
        motion.advance(FRAME, head, {.m_wind = wind}, obstacles);
    }
}

TEST(HairMotionTest, StaysWhereItHangs) {
    HairMotion motion = hanging(0.3f);
    motion.settle({});

    run(motion, 1.0f, {});

    for (std::size_t node = 0; node < NODES; ++node) {
        EXPECT_LT(length(placeOf(motion, node) - motion.rest()[node]), 0.01f);
    }
}

TEST(HairMotionTest, LagsBehindTheHeadThenCatchesUp) {
    HairMotion motion = hanging(0.3f);
    motion.settle({});
    const Transform moved{.translation = {0.10f, 0.0f, 0.0f}};

    motion.advance(FRAME, moved, {}, {});
    EXPECT_NEAR(placeOf(motion, 0, moved).x, 0.10f, 1.0e-3f);
    EXPECT_LT(placeOf(motion, NODES - 1, moved).x, 0.08f);

    run(motion, 4.0f, moved);
    EXPECT_NEAR(placeOf(motion, NODES - 1, moved).x, 0.10f, 0.02f);
}

TEST(HairMotionTest, GoesOnToAnotherHeadAtRest) {
    HairMotion motion = hanging(0.3f);
    motion.settle({});
    run(motion, 0.2f, {}, {}, {0.0f, 0.0f, -4.0f});

    motion.carry({0.0f, -0.25f, 0.02f});

    for (std::size_t node = 0; node < NODES; ++node) {
        EXPECT_NEAR(motion.rest()[node].y, -0.25f - SPACING * static_cast<float>(node), 1.0e-6f);
        EXPECT_NEAR(motion.rest()[node].z, 0.02f, 1.0e-6f);
        EXPECT_LT(length(motion.swung(node)), 1.0e-6f);
    }
}

TEST(HairMotionTest, HardlyMovesInTheBreezeOfAWalk) {
    HairMotion motion = hanging(0.1f);
    motion.settle({});
    const Vec3 walking{0.0f, 0.0f, -1.3f};
    run(motion, 2.0f, {}, {}, walking);

    Vec3 before = placeOf(motion, NODES - 1);
    float furthest = 0.0f;
    for (int frame = 0; frame < 240; ++frame) {
        motion.advance(FRAME, {}, {.m_wind = walking}, {});
        const Vec3 now = placeOf(motion, NODES - 1);
        EXPECT_GT(now.z, -0.02f);
        furthest = std::max(furthest, length(now - before));
        before = now;
    }
    EXPECT_LT(furthest, 0.0005f);
}

TEST(HairMotionTest, StreamsFarInAStrongWind) {
    HairMotion motion = hanging(0.1f);
    motion.settle({});

    run(motion, 2.0f, {}, {}, {0.0f, 0.0f, -10.0f});

    EXPECT_LT(placeOf(motion, NODES - 1).z, -0.14f);
}

TEST(HairMotionTest, CalmsDownSoonAfterAShake) {
    HairMotion motion = hanging(0.2f);
    motion.settle({});
    for (int frame = 0; frame < 60; ++frame) {
        const float time = static_cast<float>(frame) * FRAME;
        motion.advance(FRAME, {.translation = {0.05f * std::sin(time * 15.0f), 0.0f, 0.0f}}, {}, {});
    }

    run(motion, 1.0f, {});

    const Vec3 before = placeOf(motion, NODES - 1);
    motion.advance(FRAME, {}, {}, {});
    EXPECT_LT(length(placeOf(motion, NODES - 1) - before) / FRAME, 0.02f);
}

TEST(HairMotionTest, SwingsAlikeWhenFramesAreSlow) {
    HairMotion often = hanging(0.2f);
    HairMotion seldom = hanging(0.2f);
    often.settle({});
    seldom.settle({});
    const auto shaken = [](float time) {
        return Transform{.translation = {0.0f, 0.05f * std::sin(time * 15.0f), 0.03f * std::sin(time * 7.0f)}};
    };

    for (int frame = 1; frame <= 180; ++frame) {
        const float time = static_cast<float>(frame) / 90.0f;
        often.advance(1.0f / 90.0f, shaken(time), {}, {});
        if (frame % 9 == 0) {
            seldom.advance(0.1f, shaken(time), {}, {});
        }
    }

    const Transform head = shaken(2.0f);
    EXPECT_LT(length(placeOf(seldom, NODES - 1, head) - placeOf(often, NODES - 1, head)), 0.05f);
}

TEST(HairMotionTest, KeepsItsLength) {
    HairMotion motion = hanging(0.2f);
    motion.settle({});

    run(motion, 0.4f, {.translation = {0.0f, 0.0f, 0.15f}});

    for (std::size_t node = 1; node < NODES; ++node) {
        EXPECT_NEAR(length(placeOf(motion, node) - placeOf(motion, node - 1)), SPACING, SPACING * 0.1f);
    }
}

TEST(HairMotionTest, SettlesAtOnce) {
    HairMotion motion = hanging(0.3f);
    const Transform head{.translation = {0.4f, 1.0f, 0.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f)};

    motion.settle(head);

    for (std::size_t node = 0; node < NODES; ++node) {
        EXPECT_LT(length(motion.swung(node)), 1.0e-4f);
    }
}

TEST(HairMotionTest, HangsWhenTheHeadTilts) {
    HairMotion motion = hanging(0.2f);
    motion.settle({});
    const Transform tilted{.rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.6f)};

    run(motion, 2.0f, tilted);

    const Vec3 tip = placeOf(motion, NODES - 1, tilted);
    EXPECT_LT(std::abs(tip.z), 0.02f);
    EXPECT_LT(tip.y, -0.24f);
}

/// A wall that hair in front of it, along x, stays off.
[[nodiscard]] DistanceField wallAt(float x) {
    std::vector<Vec3> wall;
    std::vector<Vec3> normals;
    for (int row = 0; row < 60; ++row) {
        for (int column = 0; column < 60; ++column) {
            wall.push_back({x, -0.45f + 0.01f * static_cast<float>(row), -0.3f + 0.01f * static_cast<float>(column)});
            normals.push_back({1.0f, 0.0f, 0.0f});
        }
    }
    return {wall, normals, std::vector<bool>(wall.size(), true), {-0.15f, -0.4f, -0.15f}, {0.15f, 0.1f, 0.15f}, 0.01f};
}

/// A guide that hangs down from the side of the head and then lies on the chest.
[[nodiscard]] HairMotion lyingOnTheChest() {
    const std::vector<Vec3> points{
        {0.08f, 0.0f, 0.0f},
        {0.09f, -0.05f, 0.0f},
        {0.09f, -0.10f, 0.02f},
        {0.09f, -0.14f, 0.05f},
        {0.09f, -0.18f, 0.08f},
        {0.09f, -0.22f, 0.11f}};
    return {points, std::vector<float>(NODES, 0.0f), std::vector<float>(NODES, 0.0f), NODES, 0.6f};
}

TEST(HairMotionTest, StaysOnTheChestWhenTheHeadTurns) {
    const Quat turned = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.7f);
    HairMotion follows = lyingOnTheChest();
    HairMotion stays = lyingOnTheChest();
    follows.settle({.rotation = turned}, turned);
    stays.settle({.rotation = turned});

    const Vec3 tip = stays.rest()[NODES - 1];
    const Vec3 moved = placeOf(stays, NODES - 1, {.rotation = turned}) - tip;
    const Vec3 root = rotate(turned, stays.rest()[0]) - stays.rest()[0];
    EXPECT_LT(length(moved - root), 0.5f * length(rotate(turned, tip) - tip));
    EXPECT_LT(length(follows.swung(NODES - 1)), 1.0e-4f);
}

TEST(HairMotionTest, PressesHairFlatWhereItsGuideLies) {
    constexpr float PADDING = 0.005f;
    const DistanceField skin = wallAt(0.0f);
    const std::vector<Vec3> points{
        {0.10f, 0.05f, 0.0f},
        {0.07f, 0.0f, 0.0f},
        {0.02f, -0.05f, 0.0f},
        {0.005f, -0.10f, 0.0f},
        {0.02f, -0.15f, 0.0f},
        {0.05f, -0.20f, 0.0f}};
    HairMotion motion(points, std::vector<float>(NODES, 0.0f), std::vector<float>(NODES, 0.0f), NODES, 0.2f);
    motion.settle({});

    const std::vector<float> heights = motion.heightsOver(skin, PADDING);

    EXPECT_NEAR(heights[3], PADDING, 0.002f);
    EXPECT_LT(heights[5], 0.05f + 0.02f);
    EXPECT_GT(heights[0], 0.10f + 0.08f);
}

TEST(HairMotionTest, TiltsWithTheHeadWhereItLiesOnTheSkull) {
    std::vector<Vec3> points;
    for (std::size_t node = 0; node < NODES; ++node) {
        points.push_back({0.0f, -SPACING * static_cast<float>(node), 0.0f});
    }
    HairMotion motion(points, std::vector<float>(NODES, 0.45f), std::vector<float>(NODES, 0.0f), NODES, 0.2f);
    motion.settle({});
    const Transform tilted{.rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.6f)};

    run(motion, 2.0f, tilted);

    EXPECT_LT(length(motion.swung(NODES - 1)), 0.01f);
}

TEST(HairMotionTest, IsPushedAheadByABodyThatMovesFarInAFrame) {
    const DistanceField skin = wallAt(-0.01f);
    HairMotion motion = hanging(0.1f);
    motion.settle({});
    const Transform leapt{.translation = {0.12f, 0.0f, 0.0f}};

    motion.advance(0.1f, leapt, {}, std::array{HairObstacle{.m_skin = &skin, .m_moved = leapt}});

    EXPECT_GT(placeOf(motion, NODES - 1, leapt).x, 0.10f);
}

TEST(HairMotionTest, FallsStraightDownFarFromTheHeadHoweverItIsCombed) {
    std::vector<Vec3> slanting;
    for (std::size_t node = 0; node < NODES; ++node) {
        const float along = SPACING * static_cast<float>(node);
        slanting.push_back({0.7f * along, -0.7f * along, 0.0f});
    }
    HairMotion motion(slanting, std::vector<float>(NODES, 0.0f), std::vector<float>(NODES, 0.0f), NODES, 0.16f);
    motion.settle({});

    run(motion, 3.0f, {});

    const Vec3 last = placeOf(motion, NODES - 1) - placeOf(motion, NODES - 2);
    EXPECT_LT(std::abs(last.x), 0.4f * SPACING);
    EXPECT_LT(last.y, -0.9f * SPACING);
}

TEST(HairMotionTest, DescribesTheSwingInCurvesThroughTheNodes) {
    const DistanceField skin = wallAt(-0.01f);
    HairMotion motion = hanging(0.3f);
    motion.settle({});
    run(motion, 0.2f, {.translation = {0.10f, 0.0f, 0.0f}});

    const std::vector<Junk::Core::Vec4> swings = motion.swings(skin, 0.005f);

    ASSERT_EQ(swings.size(), motion.swingsPerGuide());
    const std::size_t between = (swings.size() - 1) / (NODES - 1);
    for (std::size_t node = 0; node < NODES; ++node) {
        EXPECT_LT(length(swings[node * between].xyz() - motion.swung(node)), 1.0e-5f);
    }
}

TEST(HairMotionTest, StaysOutOfTheBody) {
    const DistanceField skin = wallAt(-0.01f);
    HairMotion motion = hanging(0.1f);
    const Transform turned{.rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -0.4f)};
    motion.settle({});

    run(motion, 1.0f, turned, std::array{HairObstacle{.m_skin = &skin, .m_padding = 0.005f}});

    for (std::size_t node = 1; node < NODES; ++node) {
        EXPECT_GT(placeOf(motion, node, turned).x, -0.012f);
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
