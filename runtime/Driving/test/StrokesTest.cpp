#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "Strokes.h"

namespace MakersDozen::Driving {
namespace {

using Vehicles::StrokeKind;

constexpr float STEP = 1.0f / 60.0f;
constexpr int MINUTE = 3600;

/// The mean push of both sides over a minute.
std::array<float, 2> meanPushes(StrokeKind kind, float left, float right) {
    Strokes strokes(kind);
    std::array<float, 2> sums{};
    for (int step = 0; step < MINUTE; ++step) {
        strokes.advance(left, right, STEP);
        for (std::size_t side = 0; side < 2; ++side) {
            sums[side] += strokes.pushes()[side] / static_cast<float>(MINUTE);
        }
    }
    return sums;
}

TEST(StrokesTest, PushAsHardAsTheCrewTriesOnAverage) {
    for (const StrokeKind kind : {StrokeKind::ROWED, StrokeKind::PADDLED}) {
        const std::array ahead = meanPushes(kind, 1.0f, 0.5f);
        EXPECT_NEAR(ahead[0], 1.0f, 0.05f);
        EXPECT_NEAR(ahead[1], 0.5f, 0.05f);
        const std::array astern = meanPushes(kind, -1.0f, -1.0f);
        EXPECT_NEAR(astern[0], -1.0f, 0.05f);
        EXPECT_NEAR(astern[1], -1.0f, 0.05f);
    }
}

TEST(StrokesTest, ADipOfABladePushes) {
    Strokes rowed(StrokeKind::ROWED);
    Strokes paddled(StrokeKind::PADDLED);
    for (int step = 0; step < MINUTE / 6; ++step) {
        rowed.advance(1.0f, 1.0f, STEP);
        paddled.advance(1.0f, 1.0f, STEP);
        for (std::size_t side = 0; side < 2; ++side) {
            EXPECT_EQ(rowed.pushes()[side] > 0.0f, rowed.oars()[side].m_dip > 0.0f);
        }
        EXPECT_EQ(paddled.pushes()[0] > 0.0f, paddled.oars()[0].m_dip > 0.0f);
        EXPECT_EQ(paddled.pushes()[1] > 0.0f, paddled.oars()[0].m_dip < 0.0f);
    }
}

TEST(StrokesTest, ABladeInTheWaterMovesAgainstTheWayTheBoatGoes) {
    for (const float effort : {1.0f, -1.0f}) {
        Strokes rowed(StrokeKind::ROWED);
        Strokes paddled(StrokeKind::PADDLED);
        float swept = 0.0f;
        for (int step = 0; step < MINUTE / 6; ++step) {
            const float oar = rowed.oars()[0].m_sweep;
            const float paddle = paddled.oars()[0].m_sweep;
            rowed.advance(effort, effort, STEP);
            paddled.advance(effort, effort, STEP);
            if (step > 60 && rowed.pushes()[0] * effort > 0.5f) {
                swept += rowed.oars()[0].m_sweep - oar;
            }
            if (step > 60 && paddled.pushes()[0] * effort > 0.5f) {
                swept += paddled.oars()[0].m_sweep - paddle;
            }
        }
        EXPECT_GT(swept * effort, 1.0f);
    }
}

TEST(StrokesTest, TheCrewRestsWhenItHasNothingToDo) {
    for (const StrokeKind kind : {StrokeKind::NONE, StrokeKind::ROWED, StrokeKind::PADDLED}) {
        Strokes strokes(kind);
        for (int step = 0; step < 100; ++step) {
            strokes.advance(1.0f, 1.0f, STEP);
        }
        const bool isRowing =
            strokes.pushes()[0] != 0.0f || strokes.pushes()[1] != 0.0f || strokes.oars()[0].m_sweep != 0.0f;
        EXPECT_EQ(isRowing, kind != StrokeKind::NONE);
        for (int step = 0; step < 120; ++step) {
            strokes.advance(0.0f, 0.0f, STEP);
        }
        EXPECT_EQ(strokes.pushes(), (std::array{0.0f, 0.0f}));
        EXPECT_EQ(strokes.oars()[0].m_sweep, 0.0f);
        EXPECT_EQ(strokes.oars()[0].m_dip, 0.0f);
    }
}

}  // namespace
}  // namespace MakersDozen::Driving
