#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "FeetOver.h"

namespace MakersDozen::Roaming {
namespace {

constexpr std::size_t LEAVES = 10;
constexpr std::size_t LANDS = 40;
constexpr std::size_t FRAMES = 50;
constexpr float SWING = 0.3f;
constexpr Hindrance BAR{.m_front = 0.55f, .m_back = 0.65f, .m_top = 0.5f};
constexpr float NO_LIMIT = 10.0f;

/// A foot that stands, swings `SWING` high and as far ahead as the step is long, and stands again.
std::vector<FootMoment> step(float length = 1.2f) {
    std::vector<FootMoment> moments;
    for (std::size_t frame = 0; frame < FRAMES; ++frame) {
        const float gone = std::clamp((static_cast<float>(frame) - static_cast<float>(LEAVES)) / 30.0f, 0.0f, 1.0f);
        const float height = SWING * std::sin(gone * std::numbers::pi_v<float>);
        moments.push_back({.m_ahead = length * gone, .m_height = height, .m_lift = height});
    }
    return moments;
}

float fastest(const std::vector<float>& values) {
    float most = 0.0f;
    for (std::size_t index = 1; index < values.size(); ++index) {
        most = std::max(most, std::abs(values[index] - values[index - 1]));
    }
    return most;
}

TEST(FeetOverTest, AFootIsAsHighAsItHasToBeOverWhatIsInItsWay) {
    const std::vector<FootMoment> foot = step();
    const std::vector<float> lifts = liftsOver(foot, BAR, NO_LIMIT);
    ASSERT_EQ(lifts.size(), foot.size());
    for (std::size_t frame = 0; frame < foot.size(); ++frame) {
        if (foot[frame].m_ahead > BAR.m_front && foot[frame].m_ahead < BAR.m_back) {
            EXPECT_GE(foot[frame].m_height + lifts[frame], BAR.m_top - 0.001f);
        }
        EXPECT_LE(foot[frame].m_height + lifts[frame], BAR.m_top + 0.03f);
    }
}

TEST(FeetOverTest, AFootRisesAndSinksSmoothly) {
    EXPECT_LT(fastest(liftsOver(step(), BAR, NO_LIMIT)), 0.08f);
}

TEST(FeetOverTest, ToesGoAroundTheEdgeThatAFootRisesOver) {
    constexpr float TOES = 0.15f;
    std::vector<FootMoment> foot;
    for (std::size_t frame = 0; frame < FRAMES; ++frame) {
        const float gone = static_cast<float>(frame) / static_cast<float>(FRAMES - 1);
        foot.push_back({.m_ahead = 0.3f + 0.4f * gone, .m_height = 0.9f * gone, .m_toesAhead = TOES});
    }
    const Hindrance block{.m_front = 0.6f, .m_back = 10.0f, .m_top = 0.5f};
    const std::vector<FootPush> pushes = aroundEdge(foot, block);
    ASSERT_EQ(pushes.size(), foot.size());
    for (std::size_t frame = 0; frame < foot.size(); ++frame) {
        const float beyond = foot[frame].m_ahead + TOES + pushes[frame].m_ahead - block.m_front;
        const float below = block.m_top - foot[frame].m_height - pushes[frame].m_higher;
        EXPECT_LT(std::min(beyond, below), 0.03f) << "frame " << frame;
    }
}

TEST(FeetOverTest, ToesThatTouchNothingAreNotPushed) {
    const Hindrance block{.m_front = 5.0f, .m_back = 10.0f, .m_top = 0.5f};
    for (const FootPush& push : aroundEdge(step(), block)) {
        EXPECT_FLOAT_EQ(push.m_ahead, 0.0f);
        EXPECT_FLOAT_EQ(push.m_higher, 0.0f);
    }
}

TEST(FeetOverTest, AFootThatIsHighEnoughIsLeftAlone) {
    for (const float lift : liftsOver(step(), {.m_front = 0.55f, .m_back = 0.65f, .m_top = 0.15f}, NO_LIMIT)) {
        EXPECT_LT(lift, 0.02f);
    }
}

TEST(FeetOverTest, AFootThatStandsStays) {
    const std::vector<float> lifts = liftsOver(step(0.0f), {.m_front = 0.0f, .m_back = 0.1f, .m_top = 0.5f}, NO_LIMIT);
    for (std::size_t frame = 0; frame <= LEAVES; ++frame) {
        EXPECT_EQ(lifts[frame], 0.0f);
    }
    EXPECT_EQ(lifts.back(), 0.0f);
}

TEST(FeetOverTest, AFootIsLiftedNoHigherThanItMayNorThanItsLegCan) {
    std::vector<FootMoment> foot = step();
    EXPECT_FLOAT_EQ(std::ranges::max(liftsOver(foot, BAR, 0.1f)), 0.1f);
    for (FootMoment& moment : foot) {
        moment.m_most = 0.35f;
    }
    const std::vector<float> lifts = liftsOver(foot, BAR, NO_LIMIT);
    for (std::size_t frame = 0; frame < foot.size(); ++frame) {
        EXPECT_LE(foot[frame].m_height + lifts[frame], 0.35f + 0.001f);
    }
}

TEST(FeetOverTest, AFootPushesOffWhereItStoodAndLandsWhenItDid) {
    constexpr std::size_t LATER = 22;
    const std::vector<FootMoment> foot = step();
    const std::vector<FootMoment> later = pushedOff(foot, LATER, LANDS);
    ASSERT_EQ(later.size(), foot.size());
    for (std::size_t frame = 0; frame <= LATER; ++frame) {
        EXPECT_LT(later[frame].m_height, 0.03f);
        EXPECT_NEAR(later[frame].m_ahead, 0.0f, 0.05f);
    }
    const auto highest = std::ranges::max_element(later, {}, &FootMoment::m_height);
    EXPECT_NEAR(highest->m_height, SWING, 0.01f);
    EXPECT_GT(highest - later.begin(), static_cast<std::ptrdiff_t>(LATER));
    for (std::size_t frame = LANDS; frame < foot.size(); ++frame) {
        EXPECT_EQ(later[frame].m_ahead, foot[frame].m_ahead);
    }
}

TEST(FeetOverTest, AFootIsBeyondAnEdgeOnceItHasSwungThere) {
    const std::vector<float> shares = sharesBeyond(step(), 0.6f);
    EXPECT_EQ(shares.front(), 0.0f);
    EXPECT_EQ(shares.back(), 1.0f);
    EXPECT_TRUE(std::ranges::is_sorted(shares));
    EXPECT_LT(fastest(shares), 0.35f);
}

TEST(FeetOverTest, AFootThatStandsBeyondAnEdgeHasNotSwungThere) {
    EXPECT_EQ(std::ranges::max(sharesBeyond(step(0.0f), -0.1f)), 1.0f);
    std::vector<FootMoment> stands = step(0.0f);
    std::ranges::fill(stands, FootMoment{});
    EXPECT_EQ(std::ranges::max(sharesBeyond(stands, -0.1f)), 0.0f);
}

}  // namespace
}  // namespace MakersDozen::Roaming
