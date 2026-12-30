#include <gtest/gtest.h>

#include <algorithm>
#include <numbers>

#include "MakersDozen/Vehicles/Showroom.h"

namespace MakersDozen::Vehicles {
namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr int STEPS = 720;

TEST(ShowroomTest, HasAShoreThatClosesAroundTheLake) {
    float nearest = shoreAt(0.0f);
    float farthest = nearest;
    for (int step = 0; step < STEPS; ++step) {
        const float turn = TURN * static_cast<float>(step) / static_cast<float>(STEPS);
        const float next = TURN * static_cast<float>(step + 1) / static_cast<float>(STEPS);
        EXPECT_NEAR(shoreAt(turn), shoreAt(next), 25.0f);
        nearest = std::min(nearest, shoreAt(turn));
        farthest = std::max(farthest, shoreAt(turn));
    }
    EXPECT_NEAR(shoreAt(TURN), shoreAt(0.0f), 0.01f);
    EXPECT_GT(nearest, 1200.0f);
    EXPECT_GT(farthest, nearest + 200.0f);
    EXPECT_LT(farthest, 0.5f * AIRFIELD_PERIOD);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
