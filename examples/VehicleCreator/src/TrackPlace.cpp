#include "TrackPlace.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

namespace MakersDozen::VehicleCreator {

using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Transform;
using Junk::Core::Vec3;

namespace {

constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;
/// How many corners the edge of the land around a wide lake has.
constexpr int SHORE_CORNERS = 72;

/// Cones to weave through, a ramp, a heap of barrels, crates and a wall at the end, with two gates of posts that leave
/// little room for mirrors: one beside the first cones, and one further on.
std::vector<Obstacle> usualCourse() {
    constexpr float BARREL_WIDTH = 0.60f;
    constexpr float BARREL_HEIGHT = 0.88f;
    constexpr float CRATE = 0.92f;
    constexpr float HALF_GATE = 1.35f;
    std::vector<Obstacle> course;
    for (int cone = 0; cone < 7; ++cone) {
        course.push_back({.m_position = {0.0f, 0.0f, 30.0f + 14.0f * static_cast<float>(cone)}});
    }
    course.push_back({.m_kind = ObstacleKind::RAMP, .m_position = {0.0f, 0.0f, 150.0f}});
    for (int row = 0; row < 3; ++row) {
        for (int barrel = 0; barrel < 5 - row; ++barrel) {
            const float across = (static_cast<float>(barrel) - 0.5f * static_cast<float>(4 - row)) * BARREL_WIDTH;
            course.push_back(
                {.m_kind = ObstacleKind::BARREL,
                 .m_position = {across, static_cast<float>(row) * BARREL_HEIGHT, 210.0f}});
        }
    }
    for (int crate = 0; crate < 6; ++crate) {
        const Vec3 place{4.0f + CRATE * static_cast<float>(crate % 3), CRATE * static_cast<float>(crate / 3), 250.0f};
        course.push_back({.m_kind = ObstacleKind::CRATE, .m_position = place, .m_heading = 0.04f * float(crate % 2)});
    }
    for (const Vec3& gate : {Vec3{6.0f, 0.0f, 45.0f}, Vec3{0.0f, 0.0f, 280.0f}}) {
        for (const float side : {-1.0f, 1.0f}) {
            course.push_back({.m_kind = ObstacleKind::POST, .m_position = gate + Vec3{side * HALF_GATE, 0.0f, 0.0f}});
        }
    }
    course.push_back({.m_kind = ObstacleKind::WALL, .m_position = {0.0f, 0.0f, 330.0f}});
    return course;
}

/// How far below the water the foot of a ramp stands, in metres.
constexpr float RAMP_UNDER_WATER = 0.22f;

/// A landing stage at the start, buoys to weave through, a ramp for a boat that can jump off it, crates and barrels
/// adrift, rocks, and a gate of buoys at the far end to turn around in. The farther a boat with the top speed `speed`
/// gets in a moment, the farther apart they are.
std::vector<Obstacle> lakeCourse(float speed) {
    constexpr float SLOWEST_JUMP = 8.0f;
    constexpr float STAGE = 5.6f;
    constexpr float STAGE_LENGTH = 12.0f;
    constexpr float HALF_GATE = 5.0f;
    const float stride = std::clamp(1.15f * speed, 8.0f, 24.0f);
    const auto after = [&](float strides) { return strides * stride; };
    std::vector<Obstacle> course;
    for (const float along : {0.0f, -STAGE_LENGTH}) {
        course.push_back({.m_kind = ObstacleKind::JETTY, .m_position = {STAGE, 0.0f, along}});
    }
    for (int buoy = 0; buoy < 6; ++buoy) {
        course.push_back(
            {.m_kind = ObstacleKind::BUOY, .m_position = {0.0f, 0.0f, after(2.0f + static_cast<float>(buoy))}});
    }
    if (speed > SLOWEST_JUMP) {
        course.push_back({.m_kind = ObstacleKind::RAMP, .m_position = {0.0f, -RAMP_UNDER_WATER, after(9.5f)}});
    }
    for (int adrift = 0; adrift < 12; ++adrift) {
        const float turn = 2.4f * static_cast<float>(adrift);
        const float away = 1.1f + 0.45f * static_cast<float>(adrift);
        course.push_back(
            {.m_kind = adrift % 2 == 0 ? ObstacleKind::BARREL : ObstacleKind::CRATE,
             .m_position = {away * std::sin(turn), 0.0f, after(12.0f) + away * std::cos(turn)},
             .m_heading = turn});
    }
    for (const Vec3& rock : {Vec3{-1.3f, 0.0f, 5.0f}, Vec3{1.6f, 0.0f, 7.5f}, Vec3{-1.8f, 0.0f, 13.0f}}) {
        course.push_back(
            {.m_kind = ObstacleKind::ROCK, .m_position = {after(rock.x), 0.0f, after(rock.z)}, .m_heading = rock.z});
    }
    for (const float side : {-1.0f, 1.0f}) {
        course.push_back({.m_kind = ObstacleKind::BUOY, .m_position = {side * HALF_GATE, 0.0f, after(14.5f)}});
    }
    return course;
}

/// A ring in the air, and the way through it in degrees from z to x.
struct Hoop {
    Vec3 m_place{};
    float m_way = 0.0f;
};

void addHoops(std::vector<Obstacle>& course, std::span<const Hoop> hoops) {
    for (const Hoop& hoop : hoops) {
        course.push_back({.m_kind = ObstacleKind::HOOP, .m_position = hoop.m_place, .m_heading = hoop.m_way * DEGREE});
    }
}

/// Hangars beside the apron, a control tower, windsocks and trees.
std::vector<Obstacle> airfield() {
    constexpr float HANGARS = 362.0f;
    constexpr int TREES = 34;
    std::vector<Obstacle> course;
    for (const float along : {150.0f, 210.0f, 270.0f}) {
        course.push_back(
            {.m_kind = ObstacleKind::HANGAR, .m_position = {HANGARS, 0.0f, along}, .m_heading = -90.0f * DEGREE});
    }
    course.push_back({.m_kind = ObstacleKind::TOWER, .m_position = {HANGARS - 6.0f, 0.0f, 345.0f}});
    for (const Vec3& windsock : {Vec3{-48.0f, 0.0f, 90.0f}, Vec3{190.0f, 0.0f, 62.0f}}) {
        course.push_back({.m_kind = ObstacleKind::WINDSOCK, .m_position = windsock, .m_heading = 70.0f * DEGREE});
    }
    for (int tree = 0; tree < TREES; ++tree) {
        const auto index = static_cast<float>(tree);
        const bool isBehind = tree % 2 == 0;
        const Vec3 place{(isBehind ? 408.0f : -255.0f) + 26.0f * std::sin(2.4f * index), 0.0f, 40.0f + 17.0f * index};
        course.push_back({.m_kind = ObstacleKind::TREE, .m_position = place, .m_heading = 1.7f * index});
    }
    return course;
}

/// Rings to fly a round through that ends on the runway again.
std::vector<Obstacle> runwayCourse() {
    constexpr std::array HOOPS{
        Hoop{{0.0f, 60.0f, 2300.0f}, 0.0f},
        Hoop{{0.0f, 150.0f, 3400.0f}, 0.0f},
        Hoop{{600.0f, 230.0f, 4900.0f}, 45.0f},
        Hoop{{2000.0f, 260.0f, 5500.0f}, 90.0f},
        Hoop{{3300.0f, 250.0f, 4600.0f}, 150.0f},
        Hoop{{3600.0f, 230.0f, 2700.0f}, 180.0f},
        Hoop{{3500.0f, 210.0f, 600.0f}, 185.0f},
        Hoop{{2700.0f, 190.0f, -1500.0f}, 225.0f},
        Hoop{{1200.0f, 150.0f, -2300.0f}, 285.0f}};
    std::vector<Obstacle> course = airfield();
    addHoops(course, HOOPS);
    return course;
}

/// Rings to fly a small round through that ends where it began.
std::vector<Obstacle> helipadCourse() {
    constexpr std::array HOOPS{
        Hoop{{160.0f, 10.0f, 260.0f}, 0.0f},
        Hoop{{150.0f, 35.0f, 470.0f}, 0.0f},
        Hoop{{40.0f, 55.0f, 640.0f}, -60.0f},
        Hoop{{-120.0f, 45.0f, 600.0f}, -130.0f},
        Hoop{{-160.0f, 25.0f, 380.0f}, 180.0f},
        Hoop{{-110.0f, 12.0f, 180.0f}, 140.0f}};
    std::vector<Obstacle> course = airfield();
    addHoops(course, HOOPS);
    return course;
}

/// Two rows of buoys to take off and to land between, and rings to fly a round through.
std::vector<Obstacle> wideLakeCourse() {
    constexpr float HALF_LANE = 27.0f;
    constexpr int BUOYS = 10;
    constexpr std::array HOOPS{
        Hoop{{0.0f, 30.0f, 1500.0f}, 0.0f},
        Hoop{{0.0f, 90.0f, 2300.0f}, 0.0f},
        Hoop{{450.0f, 140.0f, 3200.0f}, 45.0f},
        Hoop{{1300.0f, 150.0f, 3500.0f}, 100.0f},
        Hoop{{2100.0f, 150.0f, 2800.0f}, 155.0f},
        Hoop{{2300.0f, 140.0f, 1500.0f}, 180.0f},
        Hoop{{2200.0f, 130.0f, 200.0f}, 190.0f},
        Hoop{{1500.0f, 110.0f, -900.0f}, 235.0f},
        Hoop{{500.0f, 80.0f, -1300.0f}, 285.0f}};
    std::vector<Obstacle> course;
    for (int buoy = 0; buoy < BUOYS; ++buoy) {
        for (const float side : {-HALF_LANE, HALF_LANE}) {
            course.push_back(
                {.m_kind = ObstacleKind::BUOY, .m_position = {side, 0.0f, 40.0f + 80.0f * static_cast<float>(buoy)}});
        }
    }
    addHoops(course, HOOPS);
    return course;
}

}  // namespace

TrackPlace trackPlaceOf(Vehicles::BodyStyle style) noexcept {
    if (isBoat(style)) {
        return TrackPlace::LANDING_STAGE;
    }
    if (isSeaplane(style)) {
        return TrackPlace::WIDE_LAKE;
    }
    if (isHelicopter(style)) {
        return TrackPlace::HELIPAD;
    }
    return isAircraft(style) ? TrackPlace::RUNWAY : TrackPlace::ROAD;
}

Vehicles::Ground groundOf(TrackPlace place) noexcept {
    switch (place) {
        case TrackPlace::ROAD:
            break;
        case TrackPlace::LANDING_STAGE:
            return Vehicles::Ground::WATER;
        case TrackPlace::RUNWAY:
        case TrackPlace::HELIPAD:
            return Vehicles::Ground::AIRFIELD;
        case TrackPlace::WIDE_LAKE:
            return Vehicles::Ground::LAKE;
    }
    return Vehicles::Ground::FLOOR;
}

Transform startOf(TrackPlace place) noexcept {
    return {.translation = place == TrackPlace::HELIPAD ? Vehicles::HELIPAD : Vec3{}};
}

std::vector<Obstacle> courseOf(TrackPlace place, float speed) {
    switch (place) {
        case TrackPlace::ROAD:
            break;
        case TrackPlace::LANDING_STAGE:
            return lakeCourse(speed);
        case TrackPlace::RUNWAY:
            return runwayCourse();
        case TrackPlace::HELIPAD:
            return helipadCourse();
        case TrackPlace::WIDE_LAKE:
            return wideLakeCourse();
    }
    return usualCourse();
}

std::vector<Vec3> shoreOf(TrackPlace place) {
    std::vector<Vec3> corners;
    if (place == TrackPlace::WIDE_LAKE) {
        for (int corner = 0; corner < SHORE_CORNERS; ++corner) {
            const float turn = 360.0f * DEGREE * static_cast<float>(corner) / static_cast<float>(SHORE_CORNERS);
            const float away = Vehicles::shoreAt(turn);
            corners.push_back({away * std::sin(turn), Vehicles::SHORE_HEIGHT, away * std::cos(turn)});
        }
    }
    return corners;
}

bool isAshore(TrackPlace place, const Vec3& point) {
    const float away = std::hypot(point.x, point.z);
    return place == TrackPlace::WIDE_LAKE && away > Vehicles::shoreAt(std::atan2(point.x, point.z));
}

}  // namespace MakersDozen::VehicleCreator
