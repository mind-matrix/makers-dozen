#include <gtest/gtest.h>

#include <cmath>
#include <optional>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/ObstacleAhead.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Core::Vec3;

constexpr float NEAR = 0.02f;
/// How far apart the places are that the depth of an obstacle is measured at.
constexpr float COARSE = 0.05f;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};

TEST(ObstacleAheadTest, FindsNothingOnFreeGround) {
    const RoamingWorld world;
    EXPECT_FALSE(findObstacle(PhysicsFloor(world.physics()), {}, AHEAD).has_value());
}

TEST(ObstacleAheadTest, MeasuresAWall) {
    RoamingWorld world;
    world.addBox({0.0f, 0.45f, 2.2f}, {1.0f, 0.45f, 0.2f});
    const std::optional<ObstacleAhead> wall = findObstacle(PhysicsFloor(world.physics()), {}, AHEAD);
    ASSERT_TRUE(wall.has_value());
    EXPECT_NEAR(wall->m_distance, 2.0f, NEAR);
    EXPECT_NEAR(wall->m_height, 0.9f, NEAR);
    EXPECT_NEAR(wall->m_depth, 0.4f, COARSE);
    EXPECT_NEAR(wall->m_behind, 0.0f, NEAR);
}

TEST(ObstacleAheadTest, FindsANarrowBarFromEverywhere) {
    RoamingWorld world;
    world.addBox({0.0f, 0.3f, 2.02f}, {1.0f, 0.3f, 0.02f});
    const PhysicsFloor floor(world.physics());
    for (float from = 0.0f; from < 1.8f; from += 0.013f) {
        const std::optional<ObstacleAhead> bar = findObstacle(floor, {0.0f, 0.0f, from}, AHEAD);
        ASSERT_TRUE(bar.has_value()) << "from " << from;
        EXPECT_NEAR(bar->m_distance, 2.0f - from, NEAR);
        EXPECT_NEAR(bar->m_height, 0.6f, NEAR);
        EXPECT_LT(bar->m_depth, 0.1f);
    }
}

TEST(ObstacleAheadTest, KnowsTheWayStraightAtAWallThatIsAskew) {
    constexpr float TURNED = 0.5f;
    RoamingWorld world;
    world.addBox({0.0f, 0.45f, 2.0f}, {3.0f, 0.45f, 0.2f}, TURNED);
    const std::optional<ObstacleAhead> wall = findObstacle(PhysicsFloor(world.physics()), {}, AHEAD);
    ASSERT_TRUE(wall.has_value());
    EXPECT_NEAR(wall->m_straight.x, std::sin(TURNED), 0.1f);
    EXPECT_NEAR(wall->m_straight.z, std::cos(TURNED), 0.1f);
    EXPECT_NEAR(length(wall->m_straight), 1.0f, 0.001f);
}

TEST(ObstacleAheadTest, KeepsTheWayAtWhatItMeetsWithOneSideOnly) {
    RoamingWorld world;
    world.addBox({0.68f, 0.45f, 1.5f}, {0.5f, 0.45f, 0.5f});
    const std::optional<ObstacleAhead> corner =
        findObstacle(PhysicsFloor(world.physics()), {}, AHEAD, {.m_width = 0.5f});
    ASSERT_TRUE(corner.has_value());
    EXPECT_FLOAT_EQ(length(corner->m_straight - AHEAD), 0.0f);
}

TEST(ObstacleAheadTest, MeasuresFromTheFloorOfTheCharacter) {
    RoamingWorld world;
    world.addBox({0.0f, 0.5f, 0.0f}, {1.0f, 0.5f, 1.0f});
    world.addBox({0.0f, 0.9f, 2.0f}, {1.0f, 0.9f, 1.0f});
    const std::optional<ObstacleAhead> step = findObstacle(PhysicsFloor(world.physics()), {0.0f, 1.0f, 0.0f}, AHEAD);
    ASSERT_TRUE(step.has_value());
    EXPECT_NEAR(step->m_distance, 1.0f, NEAR);
    EXPECT_NEAR(step->m_height, 0.8f, NEAR);
    EXPECT_NEAR(step->m_behind, -1.0f, NEAR);
}

TEST(ObstacleAheadTest, StepsAndSlopesAreNone) {
    RoamingWorld world;
    world.addBox({0.0f, 0.1f, 1.5f}, {1.0f, 0.1f, 0.5f});
    EXPECT_FALSE(findObstacle(PhysicsFloor(world.physics()), {}, AHEAD).has_value());
}

TEST(ObstacleAheadTest, FindsWhatOnlyReachesIntoTheWay) {
    RoamingWorld world;
    world.addBox({0.68f, 0.45f, 1.5f}, {0.5f, 0.45f, 0.5f});
    const PhysicsFloor floor(world.physics());
    EXPECT_TRUE(findObstacle(floor, {}, AHEAD, {.m_width = 0.5f}).has_value());
    EXPECT_FALSE(findObstacle(floor, {}, AHEAD, {.m_width = 0.2f}).has_value());
}

TEST(ObstacleAheadTest, FollowsWhatIsDeepNoFartherThanAsked) {
    RoamingWorld world;
    world.addBox({0.0f, 0.4f, 11.0f}, {1.0f, 0.4f, 10.0f});
    const std::optional<ObstacleAhead> deck =
        findObstacle(PhysicsFloor(world.physics()), {}, AHEAD, {.m_deepest = 2.0f});
    ASSERT_TRUE(deck.has_value());
    EXPECT_FLOAT_EQ(deck->m_depth, 2.0f);
    EXPECT_NEAR(deck->m_behind, 0.8f, NEAR);
}

}  // namespace
}  // namespace MakersDozen::Roaming
