#include "TestTrack.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::VehicleCreator {

namespace Physics = Junk::Physics;
using Driving::DrivenVehicle;
using Driving::Obstacle;
using Driving::ObstacleKind;
using Driving::TrackPlace;
using Driving::trackPlaceOf;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Runtime::FixedStepAccumulator;

namespace {

constexpr std::string_view TAG = "VehicleCreator";
constexpr std::uint32_t MOST_BODIES = 256;
constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;
/// How far ahead of the nose a crash test has what is hit, in metres, from where it is watched, and how much closer or,
/// for aircraft, farther away than usual.
constexpr float RUN_UP = 10.0f;
constexpr float WATCHED_FROM = 1.05f;
constexpr float WATCHED_CLOSER = 0.85f;
constexpr float WATCHED_FARTHER = 1.35f;
/// How many picture heights a vehicle in a crash test needs from the camera's usual distance.
constexpr float WATCHED_WIDTH = 1.15f;
constexpr float NARROWEST = 0.3f;
constexpr float MOST_DAMAGE = 3.0f;
/// The longest frame that counts, in seconds.
constexpr float LONGEST_FRAME = 0.1f;

/// How far below the water the foot of a post stands, in metres, and how high above the ground a helicopter flies.
constexpr float UNDER_WATER = 0.55f;
constexpr float HOVERS = 1.5f;

/// A boat to crash into.
Vehicles::VehicleRecipe boatTarget() {
    return {
        .m_body = Vehicles::BodyStyle::MOTOR_BOAT,
        .m_finish = Vehicles::PaintFinish::SOLID,
        .m_livery = Vehicles::Livery::LOWER_BODY,
        .m_colour = 0xE8E8E4,
        .m_secondColour = 0x203C78};
}

/// A car to crash into, or a lorry for an aircraft.
Vehicles::VehicleRecipe target(bool isForAircraft) {
    return {
        .m_body = isForAircraft ? Vehicles::BodyStyle::LORRY : Vehicles::BodyStyle::HATCHBACK,
        .m_finish = Vehicles::PaintFinish::SOLID,
        .m_colour = 0xD8D4CC,
        .m_rimColour = 0x606468};
}

}  // namespace

std::optional<CrashKind> crashKind(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, CrashKind>, 3> KINDS{
        {{"wall", CrashKind::WALL}, {"post", CrashKind::POST}, {"car", CrashKind::CAR}}};
    const auto kind = std::ranges::find(KINDS, name, &std::pair<std::string_view, CrashKind>::first);
    return kind == KINDS.end() ? std::nullopt : std::optional(kind->second);
}

TestTrack::TestTrack(
    Vehicles::VehicleKit& kit,
    Vehicles::Vehicle& vehicle,
    Water::Lake& lake,
    std::unique_ptr<Physics::PhysicsWorld> world,
    const FixedStepAccumulator& steps) :
        m_vehicle(vehicle), m_kit(kit), m_lake(lake), m_world(std::move(world)), m_steps(steps) {
}

std::unique_ptr<TestTrack> TestTrack::create(
    Junk::Render::ForwardRenderer& renderer,
    Junk::Render::SceneGraph& scene,
    Vehicles::VehicleKit& kit,
    Vehicles::Vehicle& vehicle,
    Water::Lake& lake) {
    std::unique_ptr<Physics::PhysicsWorld> world = Physics::PhysicsWorld::create({.m_maxBodies = MOST_BODIES});
    const std::optional<FixedStepAccumulator> steps = FixedStepAccumulator::create({});
    if (world == nullptr || !steps.has_value()) {
        JUNK_LOG_ERROR(TAG, "createTrackFailed: reason=physics");
        return nullptr;
    }
    std::unique_ptr<TestTrack> track(new TestTrack(kit, vehicle, lake, std::move(world), *steps));
    track->m_course = Driving::Course::create(renderer, scene, *track->m_world);
    track->m_input = Driving::DriverInput::create();
    if (track->m_course == nullptr || track->m_input == nullptr || !track->restart()) {
        JUNK_LOG_ERROR(TAG, "createTrackFailed: reason=course");
        return nullptr;
    }
    return track;
}

bool TestTrack::start(std::span<const Obstacle> obstacles, const Transform& place) {
    m_otherCar.reset();
    m_other.reset();
    m_car.reset();
    m_vehicle.repair();
    m_camera = {};
    m_camera.setClearWidth(m_width);
    m_share = 1.0f;
    const Vehicles::BodyStyle style = m_vehicle.frame().m_style;
    m_place = trackPlaceOf(style);
    m_input->setStyle(style);
    m_lake.wakes().clear();
    m_lake.spray().clear();
    m_car = drivenAt(m_vehicle, place);
    return m_car != nullptr && m_course->setUp(obstacles, isAfloat(style) ? &m_lake : nullptr, shoreOf(m_place));
}

std::unique_ptr<DrivenVehicle> TestTrack::drivenAt(Vehicles::Vehicle& vehicle, const Transform& place) {
    return DrivenVehicle::create(*m_world, vehicle, place, {.m_damage = m_damage, .m_lake = &m_lake});
}

bool TestTrack::restart() {
    const TrackPlace place = trackPlaceOf(m_vehicle.frame().m_style);
    return start(courseOf(place, Driving::topSpeedOf(m_vehicle.recipe(), m_vehicle.frame())), startOf(place));
}

bool TestTrack::crash(CrashKind kind, float speed) {
    const Vehicles::BodyStyle style = m_vehicle.frame().m_style;
    const float ahead = m_vehicle.frame().m_nose + RUN_UP;
    const bool isOnWater = isAfloat(style);
    const bool flies = isAircraft(style);
    std::vector<Obstacle> obstacles;
    if (kind == CrashKind::WALL) {
        const ObstacleKind ashore = flies ? ObstacleKind::HIGH_WALL : ObstacleKind::WALL;
        obstacles.push_back({.m_kind = isOnWater ? ObstacleKind::QUAY : ashore, .m_position = {0.0f, 0.0f, ahead}});
    } else if (kind == CrashKind::POST) {
        obstacles.push_back(
            {.m_kind = flies ? ObstacleKind::MAST : ObstacleKind::POST,
             .m_position = {0.0f, isOnWater ? -UNDER_WATER : 0.0f, ahead}});
    }
    if (!start(obstacles, {.translation = {0.0f, isHelicopter(style) ? HOVERS : 0.0f, 0.0f}})) {
        return false;
    }
    if (kind == CrashKind::CAR) {
        m_other = m_kit.vehicle(isOnWater ? boatTarget() : target(flies));
        m_otherCar = m_other == nullptr ? nullptr
                                        : drivenAt(
                                              *m_other,
                                              {.translation = {0.0f, 0.0f, ahead + m_other->frame().m_halfWidth},
                                               .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, QUARTER_TURN)});
        if (m_otherCar == nullptr) {
            return false;
        }
    }
    m_car->launch(speed);
    m_camera.follow(m_vehicle.frame(), m_car->bodyAt(1.0f), {}, -1.0f);
    m_camera.orbit(WATCHED_FROM, 0.0f);
    m_camera.zoom(flies ? WATCHED_FARTHER : std::max(WATCHED_CLOSER, WATCHED_WIDTH / std::max(m_width, NARROWEST)));
    return true;
}

bool TestTrack::renew() {
    Transform place = m_car->place().m_body;
    if (trackPlaceOf(m_vehicle.frame().m_style) != m_place || isAshore(m_place, place.translation)) {
        return restart();
    }
    m_input->setStyle(m_vehicle.frame().m_style);
    const Vec3 ahead = rotate(place.rotation, Vec3{0.0f, 0.0f, 1.0f});
    place.translation.y = 0.0f;
    place.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::atan2(ahead.x, ahead.z));
    m_car.reset();
    m_car = drivenAt(m_vehicle, place);
    return m_car != nullptr;
}

void TestTrack::setClearWidth(float width) noexcept {
    m_width = width;
    m_camera.setClearWidth(width);
}

void TestTrack::setPace(float pace) noexcept {
    m_pace = std::clamp(pace, 0.0f, 1.0f);
}

void TestTrack::setDamage(float damage) noexcept {
    m_damage = std::clamp(damage, 0.0f, MOST_DAMAGE);
    m_car->setDamage(m_damage);
    if (m_otherCar != nullptr) {
        m_otherCar->setDamage(m_damage);
    }
}

Vehicles::PartSet TestTrack::advance(std::span<const Junk::Platform::Event> events, float seconds) {
    m_input->update(events);
    m_seconds = std::clamp(seconds, 0.0f, LONGEST_FRAME) * m_pace;
    const Junk::Runtime::FixedStepPlan plan =
        m_steps.advance(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<float>(m_seconds)));
    const float step = std::chrono::duration<float>(Junk::Runtime::FixedStepConfig{}.m_step).count();
    Vehicles::PartSet torn = 0;
    for (std::uint32_t index = 0; index < plan.m_steps; ++index) {
        m_car->drive(m_input->controls(), step);
        if (m_otherCar != nullptr) {
            m_otherCar->drive({}, step);
        }
        m_world->step(step);
        torn |= m_car->advance(step);
        if (m_otherCar != nullptr) {
            m_otherCar->advance(step);
        }
        m_course->advance();
        if (isAfloat(m_vehicle.frame().m_style)) {
            m_lake.wakes().follow(m_car->place().m_body.translation);
            m_lake.advance(step);
        }
    }
    if (isAircraft(m_vehicle.frame().m_style)) {
        turnBack();
    }
    m_share = plan.m_alpha;
    m_camera.follow(m_vehicle.frame(), m_car->bodyAt(m_share), m_car->velocity(), m_seconds);
    return torn;
}

void TestTrack::turnBack() {
    const Vec3 at = m_car->place().m_body.translation;
    const auto cells = [](float along) { return std::round(along / Vehicles::AIRFIELD_PERIOD); };
    const Vec3 passed{cells(at.x), 0.0f, cells(at.z)};
    if (passed.x != 0.0f || passed.z != 0.0f) {
        m_car->move(passed * -Vehicles::AIRFIELD_PERIOD);
    }
}

void TestTrack::draw(float height) {
    const Vec3 viewer = m_camera.transform().translation;
    const float pixelsPerMetre = 0.5f * height / std::tan(0.5f * m_camera.lens().verticalFovRadians);
    m_car->draw(m_seconds, viewer, pixelsPerMetre, m_share);
    if (m_otherCar != nullptr) {
        m_otherCar->draw(m_seconds, viewer, pixelsPerMetre, m_share);
    }
    m_course->draw(m_share);
}

void TestTrack::gather(Driving::BoatsInWater& boats) const {
    if (!isAfloat(m_vehicle.frame().m_style)) {
        return;
    }
    boats.add(m_vehicle, m_car->placeAt(m_share));
    if (m_otherCar != nullptr) {
        boats.add(*m_other, m_otherCar->placeAt(m_share));
    }
}

Driving::DriverInput& TestTrack::input() noexcept {
    return *m_input;
}

Driving::ChaseCamera& TestTrack::camera() noexcept {
    return m_camera;
}

const DrivenVehicle& TestTrack::car() const noexcept {
    return *m_car;
}

Driving::Controls TestTrack::controls() const {
    return m_input->controls();
}

Vec3 TestTrack::middle() const {
    return m_car->bodyAt(m_share).translation;
}

}  // namespace MakersDozen::VehicleCreator
