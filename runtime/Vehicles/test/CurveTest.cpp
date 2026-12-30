#include <gtest/gtest.h>

#include "MakersDozen/Vehicles/Curve.h"

namespace MakersDozen::Vehicles {
namespace {

TEST(CurveTest, IsZeroWithoutKnots) {
    EXPECT_FLOAT_EQ(Curve{}.at(3.0f), 0.0f);
}

TEST(CurveTest, IsLevelWithOneKnot) {
    const Curve curve{{1.0f, 0.7f}};

    EXPECT_FLOAT_EQ(curve.at(-5.0f), 0.7f);
    EXPECT_FLOAT_EQ(curve.at(5.0f), 0.7f);
}

TEST(CurveTest, RunsThroughItsKnots) {
    const Curve curve{{-1.0f, 0.2f}, {0.0f, 0.9f}, {0.5f, 0.8f}, {2.0f, 0.1f}};

    EXPECT_NEAR(curve.at(-1.0f), 0.2f, 1.0e-6f);
    EXPECT_NEAR(curve.at(0.0f), 0.9f, 1.0e-6f);
    EXPECT_NEAR(curve.at(0.5f), 0.8f, 1.0e-6f);
    EXPECT_NEAR(curve.at(2.0f), 0.1f, 1.0e-6f);
}

TEST(CurveTest, NeverOvershootsItsKnots) {
    const Curve curve{{0.0f, 0.0f}, {1.0f, 0.0f}, {1.1f, 1.0f}, {2.0f, 1.0f}};

    float before = curve.at(0.0f);
    for (int step = 0; step <= 200; ++step) {
        const float value = curve.at(0.01f * static_cast<float>(step));
        ASSERT_GE(value, before - 1.0e-6f) << step;
        ASSERT_LE(value, 1.0f + 1.0e-6f) << step;
        before = value;
    }
}

TEST(CurveTest, IsStraightWhereItsKnotsAre) {
    const Curve curve{{0.0f, 1.0f}, {1.0f, 3.0f}, {3.0f, 7.0f}};

    EXPECT_NEAR(curve.at(0.25f), 1.5f, 1.0e-5f);
    EXPECT_NEAR(curve.at(2.0f), 5.0f, 1.0e-5f);
}

TEST(CurveTest, GoesOnStraightBeyondItsEnds) {
    const Curve curve{{0.0f, 1.0f}, {1.0f, 3.0f}};

    EXPECT_NEAR(curve.at(-1.0f), -1.0f, 1.0e-5f);
    EXPECT_NEAR(curve.at(2.0f), 5.0f, 1.0e-5f);
}

TEST(CurveTest, LeavesOutAKnotOnTopOfAnother) {
    const Curve curve{{0.0f, 1.0f}, {0.0005f, 50.0f}, {1.0f, 3.0f}};

    EXPECT_NEAR(curve.at(0.5f), 2.0f, 1.0e-3f);
}

TEST(CurveTest, RoundsABendButKeepsAStraightLine) {
    const Curve straight{{0.0f, 1.0f}, {1.0f, 3.0f}};
    const Curve bent{{0.0f, 0.0f}, {1.0f, 1.0f}, {2.0f, 0.0f}};

    EXPECT_NEAR(straight.softAt(0.5f, 0.2f), straight.at(0.5f), 1.0e-5f);
    EXPECT_LT(bent.softAt(1.0f, 0.4f), bent.at(1.0f) - 0.01f);
    EXPECT_NEAR(bent.softAt(0.7f, 0.2f), bent.softAt(1.3f, 0.2f), 1.0e-5f);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
