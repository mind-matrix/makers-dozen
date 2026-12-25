#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Export/CurveFit.h"

namespace MakersDozen::Export {
namespace {

constexpr float PER_SECOND = 30.0f;

/// A sine and a cosine of one turn a second, for `seconds`.
std::vector<float> circle(int seconds) {
    std::vector<float> values;
    for (int at = 0; at <= seconds * 30; ++at) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(at) / PER_SECOND;
        values.insert(values.end(), {std::sin(angle), std::cos(angle)});
    }
    return values;
}

TEST(CurveFitTest, StaysWithinTheToleranceOfEverySample) {
    const std::vector<float> values = circle(3);
    const Curve curve = fitCurve({.m_values = values, .m_dimensions = 2, .m_perSecond = PER_SECOND}, 0.01f);

    for (std::size_t at = 0; at < values.size() / 2; ++at) {
        std::array<float, 2> out{};
        evaluate(curve, static_cast<float>(at) / PER_SECOND, out);
        EXPECT_NEAR(out[0], values[at * 2], 0.0101f);
        EXPECT_NEAR(out[1], values[at * 2 + 1], 0.0101f);
    }
}

TEST(CurveFitTest, NeedsFewKeysForASmoothMovement) {
    const Curve curve = fitCurve({.m_values = circle(3), .m_dimensions = 2, .m_perSecond = PER_SECOND}, 0.01f);
    EXPECT_LE(curve.keys(), 25u);
    EXPECT_GE(curve.keys(), 4u);
}

TEST(CurveFitTest, HasOneKeyForWhatHardlyMoves) {
    const std::vector<float> values{1.0f, 1.0004f, 0.9998f, 1.0f};
    const Curve curve = fitCurve({.m_values = values, .m_perSecond = PER_SECOND}, 0.001f);
    EXPECT_EQ(curve.keys(), 1u);
    EXPECT_EQ(fitCurve({}, 0.001f).keys(), 0u);
}

TEST(CurveFitTest, GoesOnSmoothlyFromTheEndOfALoop) {
    const Curve curve =
        fitCurve({.m_values = circle(1), .m_dimensions = 2, .m_perSecond = PER_SECOND, .m_loops = true}, 0.01f);
    ASSERT_GE(curve.keys(), 2u);
    EXPECT_NEAR(curve.m_slopes[0], curve.m_slopes[curve.m_slopes.size() - 2], 1.0e-3f);
    EXPECT_NEAR(curve.m_slopes[0], 2.0f * std::numbers::pi_v<float>, 0.1f);
}

TEST(CurveFitTest, KeepsItsEndsBeforeAndAfterItsKeys) {
    const std::vector<float> values{2.0f, 3.0f, 5.0f};
    const Curve curve = fitCurve({.m_values = values, .m_perSecond = 1.0f}, 0.0f);
    std::array<float, 1> out{};
    evaluate(curve, -4.0f, out);
    EXPECT_FLOAT_EQ(out[0], 2.0f);
    evaluate(curve, 9.0f, out);
    EXPECT_FLOAT_EQ(out[0], 5.0f);
}

}  // namespace
}  // namespace MakersDozen::Export
