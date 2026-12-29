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
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::VehicleCreator {

namespace Physics = Junk::Physics;
using Driving::DrivenVehicle;
using Driving::Obstacle;
using Driving::ObstacleKind;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Runtime::FixedStepAccumulator;

namespace {

constexpr std::string_view TAG = "VehicleCreator";
constexpr std::uint32_t MOST_BODIES = 256;
constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;
/// How far ahead of the nose a crash test has what is hit, in metres, and from where it is watched.
constexpr float RUN_UP = 10.0f;
constexpr float WATCHED_FROM = 1.05f;
constexpr float WATCHED_CLOSER = 0.85f;
/// How many picture heights a vehicle in a crash test needs from the camera's usual distance.
constexpr float WATCHED_WIDTH = 1.15f;
constexpr float NARROWEST = 0.3f;
constexpr float MOST_DAMAGE = 3.0f;
/// The longest frame that counts, in seconds.
constexpr float LONGEST_FRAME = 0.1f;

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

/// A vehicle to crash into.
Vehicles::VehicleRecipe target() {
    return {
        .m_body = Vehicles::BodyStyle::HATCHBACK,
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
    std::unique_ptr<Physics::PhysicsWorld> world,
    const FixedStepAccumulator& steps) :
        m_vehicle(vehicle), m_kit(kit), m_world(std::move(world)), m_steps(steps) {
}

std::unique_ptr<TestTrack> TestTrack::create(
    Junk::Render::ForwardRenderer& renderer,
    Junk::Render::SceneGraph& scene,
    Vehicles::VehicleKit& kit,
    Vehicles::Vehicle& vehicle) {
    std::unique_ptr<Physics::PhysicsWorld> world = Physics::PhysicsWorld::create({.m_maxBodies = MOST_BODIES});
    const std::optional<FixedStepAccumulator> steps = FixedStepAccumulator::create({});
    if (world == nullptr || !steps.has_value()) {
        JUNK_LOG_ERROR(TAG, "createTrackFailed: reason=physics");
        return nullptr;
    }
    std::unique_ptr<TestTrack> track(new TestTrack(kit, vehicle, std::move(world), *steps));
    track->m_course = Driving::Course::create(renderer, scene, *track->m_world);
    track->m_input = Driving::DriverInput::create();
    if (track->m_course == nullptr || track->m_input == nullptr || !track->restart()) {
        JUNK_LOG_ERROR(TAG, "createTrackFailed: reason=course");
        return nullptr;
    }
    return track;
}

bool TestTrack::start(std::span<const Obstacle> obstacles) {
    m_otherCar.reset();
    m_other.reset();
    m_car.reset();
    m_vehicle.repair();
    m_camera = {};
    m_share = 1.0f;
    m_car = DrivenVehicle::create(*m_world, m_vehicle, {}, {.m_damage = m_damage});
    return m_car != nullptr && m_course->setUp(obstacles);
}

bool TestTrack::restart() {
    return start(usualCourse());
}

bool TestTrack::crash(CrashKind kind, float speed, float width) {
    const float ahead = m_vehicle.frame().m_nose + RUN_UP;
    std::vector<Obstacle> obstacles;
    if (kind != CrashKind::CAR) {
        obstacles.push_back(
            {.m_kind = kind == CrashKind::WALL ? ObstacleKind::WALL : ObstacleKind::POST,
             .m_position = {0.0f, 0.0f, ahead}});
    }
    if (!start(obstacles)) {
        return false;
    }
    if (kind == CrashKind::CAR) {
        m_other = m_kit.vehicle(target());
        m_otherCar = m_other == nullptr ? nullptr
                                        : DrivenVehicle::create(
                                              *m_world,
                                              *m_other,
                                              {.translation = {0.0f, 0.0f, ahead + m_other->frame().m_halfWidth},
                                               .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, QUARTER_TURN)},
                                              {.m_damage = m_damage});
        if (m_otherCar == nullptr) {
            return false;
        }
    }
    m_car->launch(speed);
    m_camera.follow(m_vehicle.frame(), m_car->bodyAt(1.0f), {}, -1.0f);
    m_camera.orbit(WATCHED_FROM, 0.0f);
    m_camera.zoom(std::max(WATCHED_CLOSER, WATCHED_WIDTH / std::max(width, NARROWEST)));
    return true;
}

bool TestTrack::renew() {
    Transform place = m_car->place().m_body;
    const Vec3 ahead = rotate(place.rotation, Vec3{0.0f, 0.0f, 1.0f});
    place.translation.y = 0.0f;
    place.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::atan2(ahead.x, ahead.z));
    m_car.reset();
    m_car = DrivenVehicle::create(*m_world, m_vehicle, place, {.m_damage = m_damage});
    return m_car != nullptr;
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

std::uint32_t TestTrack::advance(std::span<const Junk::Platform::Event> events, float seconds) {
    m_input->update(events);
    m_seconds = std::clamp(seconds, 0.0f, LONGEST_FRAME) * m_pace;
    const Junk::Runtime::FixedStepPlan plan =
        m_steps.advance(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<float>(m_seconds)));
    const float step = std::chrono::duration<float>(Junk::Runtime::FixedStepConfig{}.m_step).count();
    std::uint32_t torn = 0;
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
    }
    m_share = plan.m_alpha;
    m_camera.follow(m_vehicle.frame(), m_car->bodyAt(m_share), m_car->velocity(), m_seconds);
    return torn;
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
