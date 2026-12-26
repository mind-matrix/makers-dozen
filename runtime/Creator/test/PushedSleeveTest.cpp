#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Creator/PushedSleeve.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr Vec3 ELBOW{0.3f, 1.0f, 0.0f};
constexpr float LENGTH = 0.25f;
constexpr float END = 0.19f;
constexpr float WIDTH = 0.05f;
/// A forearm that hangs down.
constexpr ClothLimb FOREARM{
    .m_from = ELBOW,
    .m_to = {0.3f, 1.0f - LENGTH, 0.0f},
    .m_fromRadius = 0.05f,
    .m_toRadius = 0.03f};

/// Rings of cloth around the arm from above the elbow to `hem` metres below it.
[[nodiscard]] std::vector<Vec3> sleeve(float hem) {
    std::vector<Vec3> points;
    for (int ring = 0; ring <= 40; ++ring) {
        const float along = -0.1f + (hem + 0.1f) * static_cast<float>(ring) / 40.0f;
        for (int at = 0; at < 12; ++at) {
            const float turn = static_cast<float>(at) * std::numbers::pi_v<float> / 6.0f;
            points.push_back(ELBOW + Vec3{WIDTH * std::cos(turn), -along, WIDTH * std::sin(turn)});
        }
    }
    return points;
}

[[nodiscard]] float hemOf(const std::vector<Vec3>& points) {
    return ELBOW.y - std::ranges::min(points, {}, &Vec3::y).y;
}

[[nodiscard]] float widthOf(const Vec3& point) {
    return std::hypot(point.x - ELBOW.x, point.z - ELBOW.z);
}

TEST(PushedSleeveTest, EndsWhereItIsPushedTo) {
    std::vector<Vec3> points = sleeve(0.24f);

    PushedSleeve(FOREARM, END).push(points, std::vector<bool>(points.size(), true));

    EXPECT_NEAR(hemOf(points), END, 1.0e-4f);
}

TEST(PushedSleeveTest, GathersWithoutFoldingOver) {
    std::vector<Vec3> points = sleeve(0.24f);

    PushedSleeve(FOREARM, END).push(points, std::vector<bool>(points.size(), true));

    for (std::size_t at = 12; at < points.size(); ++at) {
        EXPECT_LT(points[at].y, points[at - 12].y);
    }
}

TEST(PushedSleeveTest, WidensWithTheArmAndStaysAboveTheElbow) {
    const std::vector<Vec3> before = sleeve(0.24f);
    std::vector<Vec3> points = before;

    PushedSleeve(FOREARM, END).push(points, std::vector<bool>(points.size(), true));

    EXPECT_EQ(points.front(), before.front());
    EXPECT_GT(widthOf(points.back()), WIDTH + 0.003f);
}

TEST(PushedSleeveTest, LeavesSleevesThatAreShortEnough) {
    const std::vector<Vec3> before = sleeve(0.15f);
    std::vector<Vec3> points = before;

    PushedSleeve(FOREARM, END).push(points, std::vector<bool>(points.size(), true));

    EXPECT_EQ(points, before);
}

TEST(PushedSleeveTest, LeavesWhatIsNoSleeve) {
    const std::vector<Vec3> before = sleeve(0.24f);
    std::vector<Vec3> points = before;

    PushedSleeve(FOREARM, END).push(points, std::vector<bool>(points.size(), false));

    EXPECT_EQ(points, before);
}

TEST(PushedSleeveTest, BaresTheArmBeyondItsEnd) {
    const PushedSleeve pushed(FOREARM, END);

    EXPECT_TRUE(pushed.bares(ELBOW - Vec3{0.03f, 0.22f, 0.0f}));
    EXPECT_FALSE(pushed.bares(ELBOW - Vec3{0.03f, 0.15f, 0.0f}));
    EXPECT_FALSE(pushed.bares(ELBOW - Vec3{0.3f, 0.22f, 0.0f}));
}

}  // namespace
}  // namespace MakersDozen::Creator
