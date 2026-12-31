#include "GroundPlan.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/DriverPlace.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::CharacterCreator {

namespace {

using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Vec3;

constexpr float HALF_TURN = std::numbers::pi_v<float>;
/// How far the obstacles for the character reach from their middle to the sides, and behind and ahead of where it
/// starts.
constexpr float HALF_ACROSS = 8.2f;
constexpr float BEHIND = 4.0f;
constexpr float AHEAD = 36.0f;
/// How far the vehicle stands from them.
constexpr float APART = 0.8f;
/// How many pieces of a pier there are beside and behind each other, and how far behind the start they begin.
constexpr int PIERS_ACROSS = 2;
constexpr int PIERS_ALONG = 4;
constexpr float PIER_BEHIND = 7.0f;
/// How far a boat lies from the pier, and a seaplane with its wing.
constexpr float BOAT_GAP = 0.10f;
constexpr float WING_GAP = 2.0f;
/// How far from the edge of the pier the character stands to be taken to a seaplane.
constexpr float FROM_EDGE = 0.45f;
/// How far around the obstacles for the character nothing of the course for the vehicle stands.
constexpr float KEEPS_FREE = 3.0f;

constexpr Obstacle TABLE{ObstacleKind::TABLE, {-2.3f, 0.0f, 4.0f}, 0.0f};

/// What stands around a character that starts at the origin and looks along +Z.
std::vector<Obstacle> footCourse() {
    std::vector<Obstacle> obstacles{
        {ObstacleKind::HURDLE, {0.0f, 0.0f, 7.0f}},
        {ObstacleKind::HURDLE, {0.0f, 0.0f, 12.0f}},
        {ObstacleKind::LOW_WALL, {0.0f, 0.0f, 18.0f}},
        {ObstacleKind::PLATFORM, {0.0f, 0.0f, 25.0f}},
        {ObstacleKind::LEDGE, {0.0f, 0.0f, 30.5f}},
        {ObstacleKind::STAIRS, {0.0f, 0.0f, 33.4f}, HALF_TURN},
        {ObstacleKind::STAIRS, {-7.0f, 0.0f, 12.0f}},
        {ObstacleKind::LEDGE, {-7.0f, 0.0f, 14.9f}},
        {ObstacleKind::PLATFORM, {-7.0f, 0.0f, 19.0f}},
        {ObstacleKind::LOW_WALL, {-7.0f, 0.0f, 24.0f}, 0.25f},
        {ObstacleKind::RAMP, {7.0f, 0.0f, 22.0f}},
        {ObstacleKind::BENCH, {4.0f, 0.0f, 3.0f}, -0.5f * HALF_TURN},
        {ObstacleKind::BENCH, {-5.4f, 0.0f, 3.0f}, 0.5f * HALF_TURN},
        TABLE,
        {ObstacleKind::TARGET, {-3.3f, 0.0f, 11.5f}, HALF_TURN},
        {ObstacleKind::TARGET, {3.2f, 0.0f, 14.5f}, HALF_TURN + 0.3f},
        {ObstacleKind::TARGET, {-3.7f, 0.0f, 19.0f}, HALF_TURN},
        {ObstacleKind::TARGET, {3.4f, 0.0f, 22.5f}, HALF_TURN + 0.2f},
        {ObstacleKind::TARGET, {-3.4f, 0.0f, 28.0f}, HALF_TURN},
        {ObstacleKind::BARREL, {6.2f, 0.0f, 15.0f}},
        {ObstacleKind::BARREL, {7.1f, 0.0f, 15.3f}},
        {ObstacleKind::CRATE, {5.6f, 0.0f, 11.0f}, 0.2f},
        {ObstacleKind::CRATE, {6.7f, 0.0f, 11.1f}, -0.1f},
        {ObstacleKind::CRATE, {6.1f, 0.9f, 11.05f}, 0.4f}};
    for (int index = 0; index < 5; ++index) {
        const float side = index % 2 == 0 ? 0.5f : -0.5f;
        obstacles.push_back({ObstacleKind::CONE, {6.5f + side, 0.0f, 1.0f + 1.6f * static_cast<float>(index)}});
    }
    return obstacles;
}

}  // namespace

GroundPlan groundPlanFor(const Vehicles::VehicleRecipe& recipe) {
    const Vehicles::VehicleFrame frame = Vehicles::frameOf(recipe);
    const Vehicles::DriverPlace driver = Vehicles::driverPlaceOf(recipe);
    const Driving::TrackPlace place = Driving::trackPlaceOf(recipe.m_body);
    const bool floats = Vehicles::isAfloat(recipe.m_body);
    const float reach = frame.extent().max.x;
    GroundPlan plan{
        .m_place = place,
        .m_vehicle = Driving::startOf(place),
        .m_isOutOfReach = Vehicles::isSeaplane(recipe.m_body),
        .m_shore = Driving::shoreOf(place)};

    const float edge = plan.m_isOutOfReach ? reach + WING_GAP : driver.m_edge + BOAT_GAP;
    const float halfPier = 0.5f * static_cast<float>(PIERS_ACROSS) * Driving::PIER_WIDTH;
    const float aside = driver.m_side * (floats ? edge + halfPier : reach + APART + HALF_ACROSS);
    const Vec3 middle = plan.m_vehicle.translation + Vec3{aside, floats ? Driving::PIER_HEIGHT : 0.0f, 0.0f};
    plan.m_start = {.m_place = middle};
    plan.m_landing = {
        .m_place = {plan.m_vehicle.translation.x + driver.m_side * (edge + FROM_EDGE), middle.y, middle.z},
        .m_heading = -driver.m_side * 0.5f * HALF_TURN};

    plan.m_obstacles = footCourse();
    for (Obstacle& obstacle : plan.m_obstacles) {
        obstacle.m_position = obstacle.m_position + middle;
        if (obstacle.m_kind == ObstacleKind::TABLE) {
            plan.m_table = obstacle;
        } else if (obstacle.m_kind == ObstacleKind::TARGET) {
            plan.m_targets.push_back(obstacle);
        }
    }
    const float half = (floats ? halfPier : HALF_ACROSS) + KEEPS_FREE;
    const auto isInTheWay = [&](const Obstacle& obstacle) {
        const Vec3 off = obstacle.m_position - middle;
        return obstacle.m_kind == ObstacleKind::JETTY ||
               (std::abs(off.x) < half && off.z > -(floats ? PIER_BEHIND : BEHIND) - KEEPS_FREE &&
                off.z < AHEAD + KEEPS_FREE + (floats ? Driving::PIER_WIDTH : 0.0f));
    };
    std::vector<Obstacle> track = Driving::courseOf(place, Driving::topSpeedOf(recipe, frame));
    std::erase_if(track, isInTheWay);
    plan.m_obstacles.insert(plan.m_obstacles.end(), track.begin(), track.end());
    for (int piece = 0; floats && piece < PIERS_ACROSS * PIERS_ALONG; ++piece) {
        const auto across = static_cast<float>(piece % PIERS_ACROSS);
        const auto along = static_cast<float>(piece / PIERS_ACROSS);
        plan.m_obstacles.push_back(
            {ObstacleKind::PIER,
             {middle.x - halfPier + (across + 0.5f) * Driving::PIER_WIDTH,
              0.0f,
              middle.z - PIER_BEHIND + (along + 0.5f) * Driving::PIER_WIDTH}});
    }
    return plan;
}

}  // namespace MakersDozen::CharacterCreator
