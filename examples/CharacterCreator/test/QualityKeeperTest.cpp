#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "QualityKeeper.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Works = QualityKeeper::Works;

constexpr float REFRESH = 1.0f / 60.0f;
/// The work of a frame at each level seen from afar, and from up close.
constexpr Works FAR_AWAY{1.0f, 1.5f, 2.2f, 3.2f, 4.5f, 6.0f};
constexpr Works CLOSE_UP{2.0f, 3.5f, 5.5f, 8.0f, 11.0f, 15.0f};

/// A device that shows frames in step with a screen, each once it is drawn.
struct Device {
    /// How much it draws from one refresh of the screen to the next.
    float m_power = 1.0f;
    float m_refresh = REFRESH;

    [[nodiscard]] float seconds(float work) const {
        return std::max(std::ceil(work / m_power * REFRESH / m_refresh), 1.0f) * m_refresh;
    }
};

/// What a run of frames was like.
struct Outcome {
    /// The levels it changed to.
    std::vector<std::size_t> m_levels;
    /// How many seconds frames took longer than one refresh of the screen.
    float m_late = 0.0f;
};

/// Draws `works` on `device` for `seconds` at the levels of `keeper`.
Outcome run(QualityKeeper& keeper, const Device& device, const Works& works, float seconds = 20.0f, bool busy = false) {
    Outcome outcome;
    const auto note = [&](bool changed) {
        if (changed) {
            outcome.m_levels.push_back(keeper.index());
        }
    };
    note(keeper.expect(works));
    for (float passed = 0.0f; passed < seconds;) {
        const float frame = device.seconds(works[keeper.index()]);
        passed += frame;
        outcome.m_late += frame > device.m_refresh * 1.5f ? frame : 0.0f;
        note(keeper.advance(frame, busy));
    }
    return outcome;
}

TEST(QualityKeeperTest, FindsTheBestLevelTheDeviceDrawsInTime) {
    for (std::size_t best = 1; best < QualityKeeper::LEVELS; ++best) {
        QualityKeeper keeper(3);
        const Device device{.m_power = FAR_AWAY[best] * 1.05f};

        run(keeper, device, FAR_AWAY);

        EXPECT_EQ(keeper.index(), best);
        EXPECT_TRUE(run(keeper, device, FAR_AWAY).m_levels.empty()) << "level " << best << " is not kept";
    }
}

TEST(QualityKeeperTest, GoesStraightToALevelThatIsLittleEnoughWork) {
    QualityKeeper keeper(5);

    const Outcome slow = run(keeper, {.m_power = 5.0f}, CLOSE_UP, 0.6f);

    ASSERT_FALSE(slow.m_levels.empty());
    EXPECT_LE(CLOSE_UP[slow.m_levels.front()], 5.0f);
    EXPECT_LT(slow.m_late, 0.4f);
}

TEST(QualityKeeperTest, DrawsAViewKnownToBeTooMuchWorkAtALowerLevelAtOnce) {
    QualityKeeper keeper(3);
    const Device device{.m_power = 6.5f};
    run(keeper, device, CLOSE_UP);
    run(keeper, device, FAR_AWAY);
    ASSERT_EQ(keeper.index(), 5);

    const Outcome again = run(keeper, device, CLOSE_UP);

    EXPECT_EQ(keeper.index(), 2);
    EXPECT_EQ(again.m_late, 0.0f);
}

TEST(QualityKeeperTest, GoesUpFromWhatIsKnownToBeQuickInANewView) {
    QualityKeeper keeper(3);
    run(keeper, {.m_power = 100.0f}, FAR_AWAY);
    ASSERT_EQ(keeper.index(), 5);

    const Outcome close = run(keeper, {.m_power = 100.0f}, CLOSE_UP);

    EXPECT_EQ(close.m_levels, (std::vector<std::size_t>{3, 4, 5}));
}

TEST(QualityKeeperTest, AcceptsHalfTheFramesWhereThePictureIsCoarse) {
    QualityKeeper keeper(3);

    run(keeper, {.m_power = 0.8f}, FAR_AWAY);

    EXPECT_EQ(keeper.index(), 1);
}

TEST(QualityKeeperTest, KeepsTheBestPictureOnAScreenThatIsNeverQuick) {
    const Device saving{.m_power = 100.0f, .m_refresh = 1.0f / 30.0f};
    QualityKeeper keeper(5);

    run(keeper, saving, FAR_AWAY);

    EXPECT_EQ(keeper.index(), 5);
    EXPECT_TRUE(run(keeper, saving, FAR_AWAY, 60.0f).m_levels.empty());
}

TEST(QualityKeeperTest, HoldsSixtyFramesOnAQuickerScreen) {
    QualityKeeper keeper(5);

    run(keeper, {.m_power = 4.6f, .m_refresh = 1.0f / 120.0f}, FAR_AWAY);

    EXPECT_EQ(keeper.index(), 4);
}

TEST(QualityKeeperTest, SeldomTriesAgainWhatWasTooMuch) {
    QualityKeeper keeper(3);
    const Device device{.m_power = 5.0f};
    run(keeper, device, FAR_AWAY);

    const Outcome tenMinutes = run(keeper, device, FAR_AWAY, 600.0f);

    EXPECT_EQ(keeper.index(), 4);
    EXPECT_LE(tenMinutes.m_late, 2.0f);
}

TEST(QualityKeeperTest, FindsOutThatTheDeviceHasBecomeQuicker) {
    QualityKeeper keeper(3);
    run(keeper, {.m_power = 5.0f}, FAR_AWAY);
    ASSERT_EQ(keeper.index(), 4);

    run(keeper, {.m_power = 10.0f}, FAR_AWAY, 120.0f);

    EXPECT_EQ(keeper.index(), 5);
}

TEST(QualityKeeperTest, IgnoresFramesThatSomethingElseHeldUp) {
    QualityKeeper keeper(5);
    EXPECT_TRUE(run(keeper, {.m_power = 1.0f}, FAR_AWAY, 5.0f, true).m_levels.empty());
    for (int pause = 0; pause < 10; ++pause) {
        EXPECT_FALSE(keeper.advance(0.2f, false));
        EXPECT_TRUE(run(keeper, {.m_power = 100.0f}, FAR_AWAY, 1.0f).m_levels.empty());
    }
}

TEST(QualityKeeperTest, KeepsToTheLevelsWished) {
    QualityKeeper keeper(3);
    keeper.choose(QualityWish::LOW);
    EXPECT_EQ(keeper.index(), 1);
    run(keeper, {.m_power = 100.0f}, FAR_AWAY);
    EXPECT_EQ(keeper.index(), 1);
    keeper.choose(QualityWish::HIGH);
    EXPECT_EQ(keeper.index(), QualityKeeper::LEVELS - 1);
    run(keeper, {.m_power = 1.0f}, FAR_AWAY);
    EXPECT_EQ(keeper.index(), QualityKeeper::LEVELS - 2);
    keeper.choose(QualityWish::AUTO);
    run(keeper, {.m_power = 1.0f}, FAR_AWAY);
    EXPECT_EQ(keeper.index(), 1);
}

TEST(QualityKeeperTest, KeepsAHeldLevelHoweverSlowUntilTheNextWish) {
    QualityKeeper keeper(3);
    keeper.hold(4);

    EXPECT_TRUE(run(keeper, {.m_power = 0.5f}, CLOSE_UP).m_levels.empty());
    EXPECT_EQ(keeper.index(), 4);

    keeper.choose(QualityWish::AUTO);
    run(keeper, {.m_power = 3.6f}, CLOSE_UP);
    EXPECT_EQ(keeper.index(), 1);
}

TEST(QualityKeeperTest, NeverGoesAboveItsCap) {
    QualityKeeper keeper(5);
    keeper.cap(1);
    EXPECT_EQ(keeper.index(), 1);
    keeper.choose(QualityWish::AUTO);
    run(keeper, {.m_power = 100.0f}, FAR_AWAY);
    EXPECT_EQ(keeper.index(), 1);
}

TEST(QualityKeeperTest, LiftsItsCapWhenHighQualityIsWished) {
    QualityKeeper keeper(5);
    keeper.cap(0);
    keeper.choose(QualityWish::HIGH);
    EXPECT_EQ(keeper.index(), QualityKeeper::LEVELS - 1);
    keeper.choose(QualityWish::AUTO);
    run(keeper, {.m_power = 100.0f}, FAR_AWAY);
    EXPECT_EQ(keeper.index(), QualityKeeper::LEVELS - 1);
}

TEST(QualityKeeperTest, DrawsMuchMoreInHighQualityThanInLow) {
    QualityKeeper high(3);
    high.choose(QualityWish::HIGH);
    run(high, {.m_power = 1.0f}, CLOSE_UP);
    QualityKeeper low(3);
    low.choose(QualityWish::LOW);
    run(low, {.m_power = 100.0f}, FAR_AWAY);
    EXPECT_GT(high.level().m_scale, low.level().m_scale * 1.8f);
}

TEST(QualityKeeperTest, DrawsMoreAtEveryLevel) {
    QualityLevel below = QualityKeeper::levelAt(0);
    for (std::size_t level = 1; level < QualityKeeper::LEVELS; ++level) {
        const QualityLevel here = QualityKeeper::levelAt(level);
        EXPECT_GT(here.m_scale, below.m_scale);
        EXPECT_GT(here.m_hair, below.m_hair);
        below = here;
    }
    EXPECT_EQ(below.m_scale, 1.0f);
    EXPECT_EQ(below.m_hair, 1.0f);
}

TEST(QualityKeeperTest, ReadsWishes) {
    EXPECT_EQ(parseQualityWish("auto"), QualityWish::AUTO);
    EXPECT_EQ(parseQualityWish("high"), QualityWish::HIGH);
    EXPECT_EQ(parseQualityWish("low"), QualityWish::LOW);
    EXPECT_EQ(parseQualityWish("best"), std::nullopt);
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
