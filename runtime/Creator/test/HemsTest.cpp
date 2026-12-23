#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Creator/Hems.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::array<Vec3, 2> ANKLES{Vec3{0.1f, 0.08f, 0.0f}, Vec3{-0.1f, 0.08f, 0.0f}};
constexpr float WIDTH = 0.09f;

/// Straight legs around the ankles that end `end` metres over the ground.
std::vector<Vec3> legs(float end) {
    std::vector<Vec3> points;
    for (const Vec3& ankle : ANKLES) {
        for (int around = 0; around < 96; ++around) {
            const float turn = static_cast<float>(around) / 48.0f * std::numbers::pi_v<float>;
            for (int up = 0; up < 40; ++up) {
                points.push_back(
                    {ankle.x + WIDTH * std::sin(turn),
                     end + 0.01f * static_cast<float>(up),
                     ankle.z + WIDTH * std::cos(turn)});
            }
        }
    }
    return points;
}

TEST(HemsTest, HidesWhatIsInALeg) {
    const Hems hems(legs(0.05f), ANKLES);

    for (const Vec3& ankle : ANKLES) {
        EXPECT_TRUE(hems.hides(ankle + Vec3{0.05f, 0.0f, 0.02f}));
        EXPECT_FALSE(hems.hides({ankle.x, 0.03f, 0.05f}));
        EXPECT_FALSE(hems.hides(ankle + Vec3{0.0f, 0.0f, 0.13f}));
    }
}

TEST(HemsTest, CoversLessTheFurtherUnderALeg) {
    const Hems hems(legs(0.05f), ANKLES);

    EXPECT_FLOAT_EQ(hems.cover({0.1f, 0.07f, 0.0f}, 0.04f), 1.0f);
    EXPECT_NEAR(hems.cover({0.1f, 0.03f, 0.0f}, 0.04f), 0.5f, 1.0e-4f);
    EXPECT_FLOAT_EQ(hems.cover({0.1f, 0.03f, 0.0f}, 0.04f), hems.cover({0.1f, 0.03f, 0.2f}, 0.04f));
    EXPECT_FLOAT_EQ(hems.cover({0.1f, 0.0f, 0.0f}, 0.04f), 0.0f);
}

TEST(HemsTest, HidesAndCoversNothingUnderShorts) {
    const Hems hems(legs(0.45f), ANKLES);

    EXPECT_FALSE(hems.hides({0.1f, 0.08f, 0.0f}));
    EXPECT_FALSE(hems.hides({-0.1f, 0.14f, 0.02f}));
    EXPECT_FLOAT_EQ(hems.cover({0.1f, 0.14f, 0.0f}, 0.04f), 0.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
