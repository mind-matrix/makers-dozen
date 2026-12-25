#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "QualityKeeper.h"

namespace MakersDozen::CharacterCreator {
namespace {

constexpr float SMOOTH = 1.0f / 60.0f;
constexpr float STEADY = 1.0f / 45.0f;
constexpr float HALF = 1.0f / 30.0f;
constexpr float SLOW = 1.0f / 20.0f;

/// Runs `keeper` for `seconds` of frames that take `frame` at every level, and returns the levels it changed to.
std::vector<std::size_t> run(QualityKeeper& keeper, float seconds, float frame, bool busy = false) {
    std::vector<std::size_t> levels;
    for (float passed = 0.0f; passed < seconds; passed += frame) {
        if (keeper.advance(frame, busy)) {
            levels.push_back(keeper.index());
        }
    }
    return levels;
}

/// Runs `keeper` on a device that draws every level up to `quick` smoothly, and the ones above slowly.
std::size_t settle(QualityKeeper& keeper, std::size_t quick, float seconds = 60.0f) {
    for (float passed = 0.0f; passed < seconds;) {
        const float frame = keeper.index() <= quick ? SMOOTH : SLOW;
        keeper.advance(frame, false);
        passed += frame;
    }
    return keeper.index();
}

TEST(QualityKeeperTest, GoesDownWhileFramesAreSlow) {
    QualityKeeper keeper(3);
    EXPECT_EQ(run(keeper, 5.0f, SLOW), (std::vector<std::size_t>{2, 1, 0}));
}

TEST(QualityKeeperTest, SettlesForHalfTheFramesBeforeThePictureTurnsCoarse) {
    QualityKeeper keeper(5);
    EXPECT_EQ(run(keeper, 20.0f, HALF), (std::vector<std::size_t>{4, 3, 2}));
}

TEST(QualityKeeperTest, GoesUpWhileThereIsTimeToSpare) {
    QualityKeeper keeper(3);
    EXPECT_EQ(run(keeper, 10.0f, SMOOTH), (std::vector<std::size_t>{4, 5}));
}

TEST(QualityKeeperTest, StaysWhereFramesAreNeitherSlowNorQuick) {
    QualityKeeper keeper(3);
    EXPECT_TRUE(run(keeper, 20.0f, STEADY).empty());
}

TEST(QualityKeeperTest, EndsAtTheBestLevelTheDeviceDrawsSmoothly) {
    for (std::size_t quick = 0; quick < QualityKeeper::LEVELS; ++quick) {
        QualityKeeper keeper(3);
        EXPECT_EQ(settle(keeper, quick), quick);
        EXPECT_TRUE(run(keeper, 20.0f, SMOOTH).empty()) << "level " << quick << " is not kept";
    }
}

TEST(QualityKeeperTest, TriesHigherLevelsAgainWhenSomethingElseIsSeen) {
    QualityKeeper keeper(3);
    ASSERT_EQ(settle(keeper, 1), 1);
    keeper.retry();
    EXPECT_EQ(settle(keeper, 4), 4);
}

TEST(QualityKeeperTest, IgnoresFramesThatSomethingElseHeldUp) {
    QualityKeeper keeper(3);
    EXPECT_TRUE(run(keeper, 5.0f, SLOW, true).empty());
    for (int pause = 0; pause < 10; ++pause) {
        EXPECT_FALSE(keeper.advance(0.25f, false));
        EXPECT_TRUE(run(keeper, 1.0f, STEADY).empty());
    }
}

TEST(QualityKeeperTest, SoonGoesDownWhenFramesTakeVeryLong) {
    QualityKeeper keeper(5);
    EXPECT_EQ(run(keeper, 8.0f, 0.25f).size(), 3);
}

TEST(QualityKeeperTest, KeepsToTheLevelsWished) {
    QualityKeeper keeper(3);
    keeper.choose(QualityWish::LOW);
    EXPECT_EQ(keeper.index(), 1);
    EXPECT_EQ(settle(keeper, 5), 1);
    keeper.choose(QualityWish::HIGH);
    EXPECT_EQ(keeper.index(), QualityKeeper::LEVELS - 1);
    EXPECT_EQ(settle(keeper, 0), QualityKeeper::LEVELS / 2);
    keeper.choose(QualityWish::AUTO);
    EXPECT_EQ(settle(keeper, 0), 0);
}

TEST(QualityKeeperTest, NeverGoesAboveItsCap) {
    QualityKeeper keeper(5);
    keeper.cap(1);
    EXPECT_EQ(keeper.index(), 1);
    keeper.choose(QualityWish::HIGH);
    EXPECT_EQ(settle(keeper, 5), 1);
}

TEST(QualityKeeperTest, DrawsMoreAtEveryLevel) {
    QualityKeeper keeper(0);
    QualityLevel below = keeper.level();
    for (std::size_t level = 1; level < QualityKeeper::LEVELS; ++level) {
        const QualityLevel here = QualityKeeper(level).level();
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
