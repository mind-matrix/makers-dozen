#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "TrackPlace.h"

namespace MakersDozen::VehicleCreator {
namespace {

using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::Ground;

constexpr float SPEED = 40.0f;

/// How far `point` is from `place` along the ground.
float across(const Vec3& point, const Vec3& place) {
    return std::hypot(point.x - place.x, point.z - place.z);
}

std::vector<Vec3> placesOf(const std::vector<Obstacle>& course, ObstacleKind kind) {
    std::vector<Vec3> places;
    for (const Obstacle& obstacle : course) {
        if (obstacle.m_kind == kind) {
            places.push_back(obstacle.m_position);
        }
    }
    return places;
}

TEST(TrackPlaceTest, PutsEveryVehicleWhereItCanMove) {
    for (std::uint32_t index = 0; index < static_cast<std::uint32_t>(BodyStyle::COUNT); ++index) {
        const auto style = static_cast<BodyStyle>(index);
        SCOPED_TRACE(index);
        const Ground ground = groundOf(trackPlaceOf(style));
        EXPECT_EQ(ground == Ground::WATER || ground == Ground::LAKE, isAfloat(style));
        EXPECT_EQ(ground == Ground::AIRFIELD || ground == Ground::LAKE, isAircraft(style));
    }
    EXPECT_EQ(startOf(trackPlaceOf(BodyStyle::TRANSPORT_HELICOPTER)).translation, Vehicles::HELIPAD);
    EXPECT_EQ(startOf(trackPlaceOf(BodyStyle::AIRLINER)).translation, Vec3{});
}

TEST(TrackPlaceTest, HasRoomToTakeOffAhead) {
    for (const BodyStyle style : {BodyStyle::AIRLINER, BodyStyle::FLYING_BOAT}) {
        const float reach = Vehicles::frameOf({.m_body = style, .m_wingSpan = 1.0f}).m_aircraft.m_halfSpan;
        for (const Obstacle& obstacle : courseOf(trackPlaceOf(style), SPEED)) {
            const Vec3& at = obstacle.m_position;
            const bool isAhead = at.z > -40.0f && at.z < 2600.0f;
            const bool isLow = obstacle.m_kind != ObstacleKind::HOOP;
            EXPECT_TRUE(!isAhead || !isLow || std::abs(at.x) > reach) << at.x << " " << at.z;
        }
    }
}

TEST(TrackPlaceTest, HasRoomForARotorAroundTheHelipad) {
    const float reach =
        Vehicles::frameOf({.m_body = BodyStyle::TRANSPORT_HELICOPTER, .m_wingSpan = 1.0f}).extent().max.x;
    for (const Obstacle& obstacle : courseOf(TrackPlace::HELIPAD, SPEED)) {
        EXPECT_GT(across(obstacle.m_position, Vehicles::HELIPAD), 1.5f * reach);
    }
}

TEST(TrackPlaceTest, HangsRingsInTheAirThatLookAlongTheWayThroughThem) {
    for (const TrackPlace place : {TrackPlace::RUNWAY, TrackPlace::HELIPAD, TrackPlace::WIDE_LAKE}) {
        const std::vector<Obstacle> course = courseOf(place, SPEED);
        Vec3 before = startOf(place).translation;
        std::size_t rings = 0;
        for (const Obstacle& ring : course) {
            if (ring.m_kind != ObstacleKind::HOOP) {
                continue;
            }
            ++rings;
            EXPECT_GT(ring.m_position.y, 5.0f);
            const Vec3 way = normalize(ring.m_position - before);
            EXPECT_GT(way.x * std::sin(ring.m_heading) + way.z * std::cos(ring.m_heading), 0.55f) << rings;
            before = ring.m_position;
        }
        EXPECT_GE(rings, 5u);
    }
}

TEST(TrackPlaceTest, HasTheRestOfAnAirfieldAroundAnAircraft) {
    for (const TrackPlace place : {TrackPlace::RUNWAY, TrackPlace::HELIPAD}) {
        const std::vector<Obstacle> course = courseOf(place, SPEED);
        for (const ObstacleKind kind : {ObstacleKind::HANGAR, ObstacleKind::TOWER, ObstacleKind::WINDSOCK}) {
            EXPECT_FALSE(placesOf(course, kind).empty());
        }
    }
}

TEST(TrackPlaceTest, HasLandAroundTheWideLakeOnly) {
    EXPECT_TRUE(shoreOf(TrackPlace::LANDING_STAGE).empty());
    EXPECT_TRUE(shoreOf(TrackPlace::RUNWAY).empty());
    const std::vector<Vec3> shore = shoreOf(TrackPlace::WIDE_LAKE);
    ASSERT_GT(shore.size(), 24u);
    for (std::size_t index = 0; index < shore.size(); ++index) {
        const Vec3& corner = shore[index];
        const Vec3& next = shore[(index + 1) % shore.size()];
        EXPECT_FLOAT_EQ(corner.y, Vehicles::SHORE_HEIGHT);
        EXPECT_GT(cross(corner, next).y, 0.0f);
        EXPECT_FALSE(isAshore(TrackPlace::WIDE_LAKE, 0.98f * corner));
        EXPECT_TRUE(isAshore(TrackPlace::WIDE_LAKE, 1.02f * corner));
        EXPECT_FALSE(isAshore(TrackPlace::RUNWAY, 1.02f * corner));
    }
}

TEST(TrackPlaceTest, HasItsBuoysOnTheWaterOfTheWideLake) {
    const std::vector<Vec3> buoys = placesOf(courseOf(TrackPlace::WIDE_LAKE, SPEED), ObstacleKind::BUOY);
    ASSERT_GE(buoys.size(), 8u);
    for (const Vec3& buoy : buoys) {
        EXPECT_FALSE(isAshore(TrackPlace::WIDE_LAKE, buoy));
    }
}

}  // namespace
}  // namespace MakersDozen::VehicleCreator
