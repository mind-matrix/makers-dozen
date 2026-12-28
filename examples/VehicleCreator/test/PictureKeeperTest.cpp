#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

#include "PictureKeeper.h"

namespace MakersDozen::VehicleCreator {
namespace {

using Junk::Runtime::GpuFrameTime;
using std::chrono::milliseconds;
using std::chrono::nanoseconds;

constexpr nanoseconds PICTURE{16'666'667};
constexpr int LONG = 600;

class PictureKeeperTest : public testing::Test {
protected:
    void show(int pictures, nanoseconds delta) {
        for (int picture = 0; picture < pictures; ++picture) {
            m_keeper.advance(delta, std::nullopt);
        }
    }

    /// How long a picture takes that takes `whole` at the full size.
    [[nodiscard]] nanoseconds timeOf(nanoseconds whole) const {
        const double scale = m_keeper.scale();
        return nanoseconds(static_cast<std::int64_t>(static_cast<double>(whole.count()) * scale * scale));
    }

    /// Shows pictures that come as soon as they are drawn, which takes `whole` at the full size.
    void hurry(int pictures, nanoseconds whole) {
        for (int picture = 0; picture < pictures; ++picture) {
            m_keeper.advance(std::max(timeOf(whole), PICTURE), std::nullopt);
        }
    }

    /// Shows pictures in time that take the GPU `whole` at the full size.
    void draw(int pictures, nanoseconds whole) {
        for (int picture = 0; picture < pictures; ++picture) {
            m_keeper.advance(PICTURE, GpuFrameTime{.m_deviceFrame = ++m_frame, .m_duration = timeOf(whole)});
        }
    }

    PictureKeeper m_keeper;
    std::uint64_t m_frame = 0;
};

TEST_F(PictureKeeperTest, StaysSharpWhileFramesComeInTime) {
    show(LONG, PICTURE);
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
}

TEST_F(PictureKeeperTest, ShrinksThePictureWhenFramesAreLate) {
    hurry(LONG, milliseconds(19));
    EXPECT_LE(timeOf(milliseconds(19)), PICTURE);
    hurry(LONG, milliseconds(200));
    EXPECT_FLOAT_EQ(m_keeper.scale(), 0.5f);
}

TEST_F(PictureKeeperTest, ShrinksThePictureWhenFramesAreLateThoughTheGpuIsFast) {
    for (int picture = 0; picture < LONG; ++picture) {
        const nanoseconds shown = std::max(timeOf(milliseconds(20)), PICTURE);
        m_keeper.advance(shown, GpuFrameTime{.m_deviceFrame = ++m_frame, .m_duration = timeOf(milliseconds(10))});
    }
    EXPECT_LT(m_keeper.scale(), 0.92f);
    EXPECT_GT(m_keeper.scale(), 0.80f);
}

TEST_F(PictureKeeperTest, TakesAPauseForNoSlowFrame) {
    show(LONG, milliseconds(900));
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
}

TEST_F(PictureKeeperTest, HoldsWhatTheGpuDrawsInTime) {
    draw(LONG, milliseconds(30));
    const float slow = m_keeper.scale();
    EXPECT_LT(30.0f * slow * slow, 16.7f);
    EXPECT_GT(30.0f * slow * slow, 10.0f);
    draw(LONG, milliseconds(5));
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
}

TEST_F(PictureKeeperTest, CountsEachTimeOfTheGpuOnce) {
    for (int picture = 0; picture < LONG; ++picture) {
        m_keeper.advance(PICTURE, GpuFrameTime{.m_deviceFrame = 1, .m_duration = milliseconds(60)});
    }
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
}

TEST_F(PictureKeeperTest, DrawsAsItIsTold) {
    m_keeper.choose(QualityWish::LOW);
    const float low = m_keeper.scale();
    EXPECT_LT(low, 1.0f);
    m_keeper.choose(QualityWish::HIGH);
    hurry(LONG, milliseconds(200));
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
    m_keeper.choose(QualityWish::AUTO);
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
    hurry(LONG, milliseconds(200));
    EXPECT_FLOAT_EQ(m_keeper.scale(), 0.5f);
    m_keeper.choose(QualityWish::AUTO);
    EXPECT_FLOAT_EQ(m_keeper.scale(), 1.0f);
}

TEST_F(PictureKeeperTest, CoolsAHotDevice) {
    m_keeper.setPowerLimits({.m_maxScale = 0.7f});
    EXPECT_FLOAT_EQ(m_keeper.scale(), 0.7f);
    m_keeper.choose(QualityWish::AUTO);
    EXPECT_FLOAT_EQ(m_keeper.scale(), 0.7f);
}

TEST(PictureKeeperTierTest, NeverDrawsMoreThanItsTier) {
    PictureKeeper keeper(0.45f);
    for (const QualityWish wish : {QualityWish::AUTO, QualityWish::HIGH, QualityWish::LOW}) {
        keeper.choose(wish);
        EXPECT_FLOAT_EQ(keeper.scale(), 0.45f);
    }
}

TEST(HiddenErrorTest, GrowsWithTheDensityOfTheDisplay) {
    EXPECT_FLOAT_EQ(hiddenError(0.75f, 1.0f, false), 0.75f);
    EXPECT_FLOAT_EQ(hiddenError(0.75f, 3.0f, false), 2.25f);
    EXPECT_FLOAT_EQ(hiddenError(0.75f, 0.5f, false), 0.75f);
}

TEST(HiddenErrorTest, IsLargerForWhatMoves) {
    EXPECT_FLOAT_EQ(hiddenError(1.0f, 2.0f, true), 4.0f);
}

TEST(PictureKeeperTierTest, KnowsItsWishes) {
    EXPECT_EQ(parseQualityWish("auto"), QualityWish::AUTO);
    EXPECT_EQ(parseQualityWish("high"), QualityWish::HIGH);
    EXPECT_EQ(parseQualityWish("low"), QualityWish::LOW);
    EXPECT_FALSE(parseQualityWish("best").has_value());
}

}  // namespace
}  // namespace MakersDozen::VehicleCreator
