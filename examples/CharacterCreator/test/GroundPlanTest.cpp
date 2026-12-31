#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "GroundPlan.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;

class GroundPlanTest : public testing::TestWithParam<BodyStyle> {
protected:
    [[nodiscard]] bool floats() const {
        return Vehicles::isAfloat(GetParam());
    }

    /// Whether `place` is on one of the piers.
    [[nodiscard]] bool isOnPier(const Vec3& place) const {
        return std::ranges::any_of(m_plan.m_obstacles, [&](const Obstacle& obstacle) {
            const Vec3 off = place - obstacle.m_position;
            return obstacle.m_kind == ObstacleKind::PIER && std::abs(off.x) <= 0.5f * Driving::PIER_WIDTH &&
                   std::abs(off.z) <= 0.5f * Driving::PIER_WIDTH;
        });
    }

    const Vehicles::VehicleRecipe m_recipe{.m_body = GetParam()};
    const GroundPlan m_plan = groundPlanFor(m_recipe);
    const Vehicles::VehicleFrame m_frame = Vehicles::frameOf(m_recipe);
};

TEST_P(GroundPlanTest, StartsBesideTheVehicleWhereOneGetsIn) {
    const Vec3 off = m_plan.m_start.m_place - m_plan.m_vehicle.translation;
    EXPECT_GT(off.x * Vehicles::driverPlaceOf(m_recipe).m_side, m_frame.m_halfWidth + 1.0f);
    EXPECT_FLOAT_EQ(off.y, floats() ? Driving::PIER_HEIGHT : 0.0f);
    EXPECT_EQ(isOnPier(m_plan.m_start.m_place), floats());
}

TEST_P(GroundPlanTest, HasAWeaponAndTargets) {
    EXPECT_EQ(m_plan.m_table.m_kind, ObstacleKind::TABLE);
    EXPECT_LT(length(m_plan.m_table.m_position - m_plan.m_start.m_place), 5.0f);
    EXPECT_GE(m_plan.m_targets.size(), 3U);
}

TEST_P(GroundPlanTest, KeepsPiersClearOfTheVehicle) {
    const float edge = Vehicles::driverPlaceOf(m_recipe).m_edge;
    for (const Obstacle& obstacle : m_plan.m_obstacles) {
        if (obstacle.m_kind == ObstacleKind::PIER) {
            const float off = std::abs(obstacle.m_position.x - m_plan.m_vehicle.translation.x);
            EXPECT_GT(off - 0.5f * Driving::PIER_WIDTH, edge);
        }
    }
}

TEST_P(GroundPlanTest, PutsWhatStandsOnAPierInsideIt) {
    if (!floats()) {
        GTEST_SKIP() << "stands on land";
    }
    EXPECT_TRUE(isOnPier(m_plan.m_landing.m_place));
    for (const Obstacle& obstacle : m_plan.m_obstacles) {
        const float height = obstacle.m_position.y;
        if (height == Driving::PIER_HEIGHT) {
            EXPECT_TRUE(isOnPier(obstacle.m_position)) << "kind " << static_cast<int>(obstacle.m_kind);
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    Styles,
    GroundPlanTest,
    testing::ValuesIn([] {
        std::vector<BodyStyle> styles;
        for (std::uint32_t style = 0; style < static_cast<std::uint32_t>(BodyStyle::COUNT); ++style) {
            styles.push_back(static_cast<BodyStyle>(style));
        }
        return styles;
    }()),
    [](const testing::TestParamInfo<BodyStyle>& tried) {
        return "Style" + std::to_string(static_cast<std::uint32_t>(tried.param));
    });

}  // namespace
}  // namespace MakersDozen::CharacterCreator
