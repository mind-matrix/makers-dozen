#include "Traffic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::VehicleGame {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::VehicleRecipe;

namespace {

constexpr std::string_view TAG = "VehicleGame";
constexpr float HALF_TURN = std::numbers::pi_v<float>;
constexpr std::array<Lane, 3> LANES{{
    {.m_across = 0.0f, .m_goesAhead = true, .m_speed = 17.0f},
    {.m_across = -3.9f, .m_goesAhead = false, .m_speed = 15.0f},
    {.m_across = 3.9f, .m_goesAhead = true, .m_speed = 13.0f},
}};
constexpr std::size_t DRIVING = 24;
constexpr float DRIVING_GAP = 14.0f;
constexpr float PARKED_ACROSS = 11.0f;
constexpr float PARKED_GAP = 3.6f;
/// How far behind the player the road begins, and how long it is: a vehicle that leaves it at one end comes back at the
/// other.
constexpr float BEHIND = 60.0f;
constexpr float ROAD = 420.0f;
/// How far from others a vehicle comes back, in metres.
constexpr float CLEARANCE = 12.0f;
/// How wide a lane is for whoever looks ahead.
constexpr float LANE_WIDTH = 2.4f;
/// The angle to its lane at which a vehicle is out of control.
constexpr float OUT_OF_CONTROL = 0.7f;

/// The look of the vehicle `index`: eight shapes in many colours, so that most of them are drawn together.
VehicleRecipe lookOf(std::size_t index) {
    constexpr std::array<std::uint32_t, 9> COLOURS{
        0x8C1420, 0x203C78, 0xE8E8E4, 0x181A1C, 0x9AA0A6, 0x2E5A3A, 0xC8A020, 0x5A3A28, 0x5B8CC0};
    constexpr std::array STYLES{
        BodyStyle::SALOON,
        BodyStyle::HATCHBACK,
        BodyStyle::VAN,
        BodyStyle::ESTATE,
        BodyStyle::COUPE,
        BodyStyle::OFF_ROADER,
        BodyStyle::PICKUP,
        BodyStyle::LORRY};
    return {.m_body = STYLES[index % STYLES.size()], .m_colour = COLOURS[(index * 5) % COLOURS.size()]};
}

/// The place in `lane` at `along`, pointing the way the lane goes.
Transform placeOn(const Lane& lane, float along) {
    return {
        .translation = {lane.m_across, 0.0f, along},
        .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, lane.m_goesAhead ? 0.0f : HALF_TURN)};
}

/// The place of the parked vehicle `index`: at right angles to the road, on both sides.
Transform parkedAt(std::size_t index) {
    const float side = index % 2 == 0 ? 1.0f : -1.0f;
    return {
        .translation = {side * PARKED_ACROSS, 0.0f, 20.0f + PARKED_GAP * static_cast<float>(index / 2)},
        .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, -side * 0.5f * HALF_TURN)};
}

}  // namespace

std::unique_ptr<Traffic> Traffic::create(Vehicles::VehicleKit& kit, Junk::Physics::PhysicsWorld& world) {
    std::unique_ptr<Traffic> traffic(new Traffic());
    for (std::size_t index = 0; index < VEHICLES; ++index) {
        const bool isParked = index >= DRIVING;
        const Lane& lane = LANES[index % LANES.size()];
        const float along = 25.0f + DRIVING_GAP * static_cast<float>(index);
        Car car{.m_vehicle = kit.vehicle(lookOf(index)), .m_lane = lane, .m_isParked = isParked};
        if (car.m_vehicle != nullptr) {
            car.m_driven = Driving::DrivenVehicle::create(
                world, *car.m_vehicle, isParked ? parkedAt(index - DRIVING) : placeOn(lane, along));
        }
        if (car.m_driven == nullptr) {
            JUNK_LOG_ERROR(TAG, "createTrafficFailed: vehicle=", index);
            return nullptr;
        }
        if (!isParked) {
            car.m_driven->launch(lane.m_speed);
        }
        traffic->m_cars.push_back(std::move(car));
    }
    return traffic;
}

float Traffic::gapAhead(const Car& car, const Vec3& player) const {
    const float way = car.m_lane.m_goesAhead ? 1.0f : -1.0f;
    const Vec3 own = car.m_driven->place().m_body.translation;
    float gap = std::numeric_limits<float>::infinity();
    const auto look = [&](const Vec3& other) {
        const float ahead = (other.z - own.z) * way;
        if (ahead > 0.0f && std::abs(other.x - own.x) < LANE_WIDTH) {
            gap = std::min(gap, ahead);
        }
    };
    look(player);
    for (const Car& other : m_cars) {
        look(other.m_driven->place().m_body.translation);
    }
    return gap;
}

bool Traffic::isFree(const Vec3& place, const Vec3& player) const {
    const auto isNear = [&](const Vec3& other) { return length(other - place) < CLEARANCE; };
    return !isNear(player) && std::ranges::none_of(m_cars, [&](const Car& car) {
        return isNear(car.m_driven->place().m_body.translation);
    });
}

void Traffic::bringBack(Car& car, const Vec3& player) {
    const float from = player.z - BEHIND;
    const float along = car.m_driven->place().m_body.translation.z;
    const float back = along < from ? ROAD : along > from + ROAD ? -ROAD : 0.0f;
    const Transform place = placeOn(car.m_lane, along + back);
    if (back == 0.0f || !isFree(place.translation, player)) {
        return;
    }
    car.m_driven->reset(place);
    car.m_driven->launch(car.m_lane.m_speed);
    car.m_vehicle->setLights({});
    car.m_hasStopped = false;
}

void Traffic::drive(const Vec3& player, float seconds) {
    for (Car& car : m_cars) {
        if (car.m_isParked) {
            continue;
        }
        bringBack(car, player);
        const Transform& body = car.m_driven->place().m_body;
        const Vec3 ahead = rotate(body.rotation, Vec3{0.0f, 0.0f, car.m_lane.m_goesAhead ? 1.0f : -1.0f});
        if (!car.m_hasStopped && (ahead.z < std::cos(OUT_OF_CONTROL) || car.m_vehicle->damage().dents().isDented())) {
            car.m_hasStopped = true;
            car.m_vehicle->setLights({.m_left = true, .m_right = true});
        }
        const Driving::Controls controls =
            car.m_hasStopped ? Driving::Controls{.m_brake = 1.0f}
                             : laneControls(car.m_lane, body, car.m_driven->speed(), gapAhead(car, player));
        car.m_driven->drive(controls, seconds);
    }
}

void Traffic::advance(float seconds) {
    for (Car& car : m_cars) {
        car.m_driven->advance(seconds);
    }
}

void Traffic::draw(float seconds, const Vec3& viewer, float pixelsPerMetre, float share) {
    for (Car& car : m_cars) {
        car.m_driven->draw(seconds, viewer, pixelsPerMetre, share);
    }
}

}  // namespace MakersDozen::VehicleGame
