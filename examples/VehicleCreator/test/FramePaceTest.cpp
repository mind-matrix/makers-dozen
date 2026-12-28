#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

#include "FramePace.h"

namespace MakersDozen::VehicleCreator {
namespace {

using std::chrono::microseconds;
using std::chrono::milliseconds;
using std::chrono::nanoseconds;

constexpr nanoseconds PICTURE{16'666'667};

/// A device with a display that shows a picture every `m_period` milliseconds. Its GPU takes `m_fixed` milliseconds for
/// each picture and `m_full` more for its pixels at the full size, while its processor takes `m_other`.
struct Device {
    double m_period = 1000.0 / 60.0;
    double m_fixed = 0.0;
    double m_full = 0.0;
    double m_other = 0.0;
};

class FramePaceTest : public testing::Test {
protected:
    /// Shows pictures on `device` for `seconds`, and returns how many came each second in the last two of them.
    double show(const Device& device, double seconds) {
        constexpr double COUNTED = 2000.0;
        const double end = m_shown + 1000.0 * seconds;
        std::int32_t count = 0;
        while (m_shown < end) {
            const double scale = m_pace.most();
            const double drawing = std::max(device.m_fixed + device.m_full * scale * scale, device.m_other);
            m_ready = std::max(m_ready + drawing, m_shown);
            const double next = std::max(std::ceil(m_ready / device.m_period - 1.0e-6), 1.0) * device.m_period;
            const double shown = std::max(next, m_shown + device.m_period);
            m_pace.advance(nanoseconds(std::llround((shown - m_shown) * 1.0e6)), m_pace.most());
            m_shown = shown;
            count += m_shown > end - COUNTED ? 1 : 0;
        }
        return count / (0.001 * COUNTED);
    }

    /// Shows pictures `apart` from one another for `seconds`.
    void show(nanoseconds apart, double seconds) {
        for (double time = 0.0; time < seconds; time += 1.0e-9 * static_cast<double>(apart.count())) {
            m_pace.advance(apart, m_pace.most());
        }
    }

    FramePace m_pace;
    double m_ready = 0.0;
    double m_shown = 0.0;
};

TEST_F(FramePaceTest, StaysSharpWhilePicturesComeInTime) {
    EXPECT_GT(show({.m_full = 16.0}, 20.0), 59.0);
    EXPECT_FLOAT_EQ(m_pace.most(), 1.0f);
}

TEST_F(FramePaceTest, ReachesSixtyFromJustBelow) {
    EXPECT_GT(show({.m_full = 19.2}, 8.0), 59.0);
    EXPECT_LT(m_pace.most(), 0.95f);
    EXPECT_GT(m_pace.most(), 0.80f);
}

TEST_F(FramePaceTest, ReachesSixtyWhereOnlySomeOfTheTimeGoesIntoPixels) {
    EXPECT_GE(show({.m_fixed = 12.0, .m_full = 12.0}, 20.0), 58.0);
    EXPECT_GT(m_pace.most(), 0.55f);
    m_pace = FramePace();
    EXPECT_GE(show({.m_fixed = 15.5, .m_full = 2.2}, 20.0), 58.0);
}

TEST_F(FramePaceTest, ReachesSixtyFromFarBelow) {
    EXPECT_GT(show({.m_full = 45.0}, 12.0), 59.0);
    EXPECT_GT(m_pace.most(), 0.5f);
}

TEST_F(FramePaceTest, TakesNoStepTooSmallToTell) {
    show(microseconds(17'300), 2.1);
    EXPECT_LT(m_pace.most(), 0.93f);
}

TEST_F(FramePaceTest, ShrinksThePictureOnlySoFar) {
    for (const double full : {150.0, 400.0}) {
        m_pace = FramePace();
        show({.m_full = full}, 20.0);
        EXPECT_FLOAT_EQ(m_pace.most(), 0.5f) << full;
    }
}

TEST_F(FramePaceTest, StaysSharpOnASlowDisplay) {
    for (const double rate : {30.0, 50.0}) {
        m_pace = FramePace();
        show({.m_period = 1000.0 / rate, .m_full = 10.0}, 20.0);
        EXPECT_FLOAT_EQ(m_pace.most(), 1.0f) << rate;
    }
}

TEST_F(FramePaceTest, StaysSharpWhereItsSizeDoesNotCount) {
    show({.m_fixed = 24.0, .m_full = 0.5}, 20.0);
    EXPECT_FLOAT_EQ(m_pace.most(), 1.0f);
}

TEST_F(FramePaceTest, KeepsTheStepsThatHelped) {
    show({.m_full = 25.0, .m_other = 18.5}, 3.0);
    for (int second = 0; second < 20; ++second) {
        show({.m_full = 25.0, .m_other = 18.5}, 1.0);
        ASSERT_LT(m_pace.most(), 0.85f) << second;
    }
    EXPECT_GT(m_pace.most(), 0.75f);
}

TEST_F(FramePaceTest, GivesUpOnlyAfterStepsInARowThatDidNotHelp) {
    show(microseconds(25'000), 2.1);
    show(microseconds(24'700), 2.1);
    show(microseconds(22'000), 2.1);
    const float before = m_pace.most();
    show(microseconds(21'700), 2.1);
    EXPECT_LT(m_pace.most(), before);
    show(microseconds(21'700), 2.1);
    EXPECT_GT(m_pace.most(), before);
}

TEST_F(FramePaceTest, ShrinksAfterAllWhenPicturesGetMuchLater) {
    show({.m_fixed = 20.0}, 20.0);
    ASSERT_FLOAT_EQ(m_pace.most(), 1.0f);
    EXPECT_GT(show({.m_full = 30.0}, 20.0), 59.0);
}

TEST_F(FramePaceTest, MindsNoHitches) {
    for (int second = 0; second < 30; ++second) {
        show(PICTURE, 0.9);
        m_pace.advance(milliseconds(120), m_pace.most());
        ASSERT_FLOAT_EQ(m_pace.most(), 1.0f) << second;
    }
}

TEST_F(FramePaceTest, MindsNoPauses) {
    for (int picture = 0; picture < 100; ++picture) {
        m_pace.advance(milliseconds(900), m_pace.most());
        ASSERT_FLOAT_EQ(m_pace.most(), 1.0f) << picture;
    }
}

TEST_F(FramePaceTest, StepsDownFromTheSizeThatWasDrawn) {
    for (int picture = 0; picture < 120; ++picture) {
        m_pace.advance(milliseconds(20), 0.8f);
    }
    EXPECT_LT(m_pace.most(), 0.75f);
    EXPECT_GT(m_pace.most(), 0.65f);
}

}  // namespace
}  // namespace MakersDozen::VehicleCreator
