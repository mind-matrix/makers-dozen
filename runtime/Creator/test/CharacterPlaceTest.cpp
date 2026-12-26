#include <gtest/gtest.h>

#include <numbers>

#include "MakersDozen/Creator/CharacterPlace.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float FRAME = 1.0f / 60.0f;
constexpr float QUARTER = std::numbers::pi_v<float> / 2.0f;

void expectNear(const Vec3& actual, const Vec3& expected, float tolerance) {
    EXPECT_NEAR(actual.x, expected.x, tolerance);
    EXPECT_NEAR(actual.y, expected.y, tolerance);
    EXPECT_NEAR(actual.z, expected.z, tolerance);
}

/// Air around a character that a game moves.
class MovedAirTest : public testing::Test {
protected:
    /// Moves on for `seconds` at `velocity`.
    void travel(const Vec3& velocity, float seconds) {
        for (float passed = 0.0f; passed < seconds; passed += FRAME) {
            m_place.m_position = m_place.m_position + velocity * FRAME;
            m_flow.advance(m_place, 0.0f, FRAME);
        }
    }

    CharacterPlace m_place{.m_onTheSpot = false};
    AirFlow m_flow{};
};

TEST(CharacterPlaceTest, TurnsFromAheadToTheLeft) {
    expectNear(rotate(turnOf({.m_heading = QUARTER}), {0.0f, 0.0f, 1.0f}), {1.0f, 0.0f, 0.0f}, 1.0e-5f);
}

TEST(AirFlowTest, RushesTowardsWhoWalksOnTheSpot) {
    AirFlow flow;

    flow.advance({.m_heading = QUARTER}, 1.5f, FRAME);

    expectNear(flow.air().m_wind, {-1.5f, 0.0f, 0.0f}, 1.0e-5f);
    expectNear(flow.air().m_push, {}, 1.0e-6f);
}

TEST(AirFlowTest, AddsTheWind) {
    AirFlow flow;

    flow.advance({.m_wind = {0.0f, 0.0f, 4.0f}}, 1.0f, FRAME);

    expectNear(flow.air().m_wind, {0.0f, 0.0f, 3.0f}, 1.0e-5f);
}

TEST_F(MovedAirTest, RushesAsFastAsTheCharacterIsMoved) {
    travel({3.0f, 0.0f, 0.0f}, 1.0f);

    expectNear(m_flow.air().m_wind, {-3.0f, 0.0f, 0.0f}, 0.01f);
    expectNear(m_flow.air().m_push, {}, 0.1f);
}

TEST_F(MovedAirTest, PushesBackWhileTheCharacterSpeedsUp) {
    travel({}, 0.1f);

    travel({0.0f, 0.0f, 2.0f}, FRAME * 2.0f);

    EXPECT_LT(m_flow.air().m_push.z, -5.0f);
}

TEST_F(MovedAirTest, IsStillWhenTheCharacterIsPutSomewhereElse) {
    travel({}, 0.1f);

    m_place.m_position = {40.0f, 0.0f, 0.0f};
    m_flow.advance(m_place, 0.0f, FRAME);

    expectNear(m_flow.air().m_wind, {}, 1.0e-5f);
    expectNear(m_flow.air().m_push, {}, 1.0e-5f);
}

TEST_F(MovedAirTest, TellsATurnFromBeingTurnedRound) {
    travel({}, 0.1f);

    m_place.m_heading = 0.1f;
    m_flow.advance(m_place, 0.0f, FRAME);
    EXPECT_FALSE(m_flow.isSnapped());

    m_place.m_heading = 3.0f;
    m_flow.advance(m_place, 0.0f, FRAME);
    EXPECT_TRUE(m_flow.isSnapped());
}

TEST_F(MovedAirTest, KnowsThatAFullTurnIsNoTurn) {
    travel({}, 0.1f);

    m_place.m_heading = 4.0f * QUARTER;
    m_flow.advance(m_place, 0.0f, FRAME);

    EXPECT_FALSE(m_flow.isSnapped());
}

}  // namespace
}  // namespace MakersDozen::Creator
