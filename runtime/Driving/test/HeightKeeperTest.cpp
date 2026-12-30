#include <gtest/gtest.h>

#include "HeightKeeper.h"

namespace MakersDozen::Driving {
namespace {

constexpr HeightKeeper::Place HIGH_UP{.m_height = 500.0f, .m_above = 400.0f, .m_climbs = 0.0f, .m_isLanding = false};

TEST(HeightKeeperTest, ClimbsAndSinksAsThePilotAsks) {
    HeightKeeper keeper;

    EXPECT_FLOAT_EQ(keeper.climbFor(HIGH_UP, 0.5f, 20.0f, 30.0f), 10.0f);
    EXPECT_FLOAT_EQ(keeper.climbFor(HIGH_UP, -0.5f, 20.0f, 30.0f), -15.0f);
}

TEST(HeightKeeperTest, ReturnsToTheHeightThatItKeeps) {
    HeightKeeper keeper;
    EXPECT_FLOAT_EQ(keeper.climbFor(HIGH_UP, 0.0f, 20.0f, 30.0f), 0.0f);

    HeightKeeper::Place lower = HIGH_UP;
    lower.m_height -= 2.0f;
    EXPECT_GT(keeper.climbFor(lower, 0.0f, 20.0f, 30.0f), 0.5f);
    HeightKeeper::Place higher = HIGH_UP;
    higher.m_height += 2.0f;
    EXPECT_LT(keeper.climbFor(higher, 0.0f, 20.0f, 30.0f), -0.5f);

    keeper.reset();
    EXPECT_FLOAT_EQ(keeper.climbFor(lower, 0.0f, 20.0f, 30.0f), 0.0f);
}

TEST(HeightKeeperTest, LevelsOutBeforeItKeepsItsHeight) {
    HeightKeeper keeper;
    HeightKeeper::Place climbing = HIGH_UP;
    climbing.m_climbs = 12.0f;

    EXPECT_FLOAT_EQ(keeper.climbFor(climbing, 0.0f, 20.0f, 30.0f), 0.0f);

    HeightKeeper::Place level = HIGH_UP;
    level.m_height += 40.0f;
    EXPECT_FLOAT_EQ(keeper.climbFor(level, 0.0f, 20.0f, 30.0f), 0.0f);
    EXPECT_FLOAT_EQ(keeper.climbFor(level, 0.0f, 20.0f, 30.0f), 0.0f);
}

TEST(HeightKeeperTest, TouchesDownGentlyWithItsUndercarriageOut) {
    HeightKeeper keeper;
    HeightKeeper::Place low{.m_height = 0.2f, .m_above = 0.0f, .m_climbs = 0.0f, .m_isLanding = true};
    EXPECT_GT(keeper.climbFor(low, -1.0f, 20.0f, 30.0f), -1.0f);

    low.m_isLanding = false;
    EXPECT_LT(keeper.climbFor(low, -1.0f, 20.0f, 30.0f), -3.0f);

    low.m_isLanding = true;
    low.m_above = 100.0f;
    EXPECT_LT(keeper.climbFor(low, -1.0f, 20.0f, 30.0f), -10.0f);
}

}  // namespace
}  // namespace MakersDozen::Driving
