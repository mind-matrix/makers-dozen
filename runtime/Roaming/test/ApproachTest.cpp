#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <numbers>
#include <ostream>
#include <string>
#include <tuple>

#include "MakersDozen/Roaming/Approach.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "RoamingFixture.h"
#include "RoamingWorld.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Animation::Standing;
using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr float HALF_TURN = std::numbers::pi_v<float>;
constexpr float WAITS = 9.0f;

struct Start {
    const char* m_name;
    Standing m_standing;
};

std::ostream& operator<<(std::ostream& out, const Start& start) {
    return out << start.m_name;
}

/// Someone who walks up to a table at the origin from many sides, to stand before it and look along +Z.
class ApproachTest : public testing::TestWithParam<Start> {
protected:
    void SetUp() override {
        ASSERT_NE(roamingMotion(), nullptr);
        m_world.addBox({0.0f, 0.45f, 0.0f}, {TABLE.m_halfAcross, 0.45f, TABLE.m_halfAlong});
        m_roamer = Roamer::create(roamingMotion(), m_world.physics(), {}, GetParam().m_standing);
        ASSERT_NE(m_roamer, nullptr);
    }

    static constexpr Footprint TABLE{.m_halfAcross = 0.75f, .m_halfAlong = 0.32f};
    RoamingWorld m_world;
    std::unique_ptr<Roamer> m_roamer;
};

TEST_P(ApproachTest, EndsWhereItShouldAndFacesTheRightWay) {
    const Standing goal{.m_place = {0.0f, 0.0f, -0.57f}};
    Approach approach(goal, TABLE);
    float passed = 0.0f;
    while (!approach.isThere() && passed < WAITS) {
        m_roamer->advance(FRAME, approach.advance(m_roamer->standing(), m_roamer->velocity(), FRAME));
        std::ignore = m_world.physics().step(FRAME);
        passed += FRAME;
    }
    EXPECT_TRUE(approach.isThere());
    EXPECT_FALSE(approach.hasFailed());
    const Vec3 off = m_roamer->standing().m_place - goal.m_place;
    EXPECT_LT(std::hypot(off.x, off.z), 0.1f);
    EXPECT_NEAR(std::remainder(m_roamer->standing().m_heading, 2.0f * HALF_TURN), 0.0f, 0.15f);
}

INSTANTIATE_TEST_SUITE_P(
    Sides,
    ApproachTest,
    testing::Values(
        Start{"ahead", {.m_place = {0.0f, 0.0f, -3.0f}}},
        Start{"looks_away", {.m_place = {0.4f, 0.0f, -1.6f}, .m_heading = HALF_TURN}},
        Start{"close", {.m_place = {0.25f, 0.0f, -0.75f}, .m_heading = 0.8f}},
        Start{"beside", {.m_place = {2.0f, 0.0f, 0.1f}, .m_heading = -1.0f}},
        Start{"behind", {.m_place = {-0.2f, 0.0f, 1.6f}, .m_heading = HALF_TURN}}),
    [](const testing::TestParamInfo<Start>& tried) { return std::string(tried.param.m_name); });

TEST(ApproachToNowhereTest, GivesUpWhenItTakesTooLong) {
    Approach approach({.m_place = {0.0f, 0.0f, 5.0f}});
    for (float passed = 0.0f; passed < Approach::PATIENCE + 1.0f; passed += FRAME) {
        std::ignore = approach.advance({}, {}, FRAME);
    }
    EXPECT_FALSE(approach.isThere());
    EXPECT_TRUE(approach.hasFailed());
}

}  // namespace
}  // namespace MakersDozen::Roaming
