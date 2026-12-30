#include "WheelGear.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Driving/DrivingSetup.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;

namespace {

constexpr float GRAVITY = 9.81f;
/// How quickly the wheels turn as the driver steers, in full turns of the wheel a second, and back.
constexpr float STEER_RATE = 3.2f;
constexpr float RETURN_RATE = 5.0f;
/// The sideways acceleration, against gravity, that a driver steers for at most, and how much further they turn the
/// wheels than the curve asks for, in radians.
constexpr float MOST_SIDEWAYS = 1.0f;
constexpr float SLIP = 0.09f;
/// The speed in metres a second below which the air does not count, so that a vehicle at rest may sleep.
constexpr float SLOWEST_DRAG = 1.0f;
/// The speed in metres a second below which a vehicle does not count as moving against the throttle.
constexpr float SLOWEST_BRAKING = 0.3f;
/// How hard the throttle brakes at most when it is against the way the vehicle rolls: about as much as the tyres hold.
constexpr float BRAKES = 0.7f;
/// The speed in metres a second at which a cycle hits something when it no longer keeps its balance, how much of that
/// may come from below, as when it lands, and how far it may tilt before it falls over, as the cosine of the angle.
constexpr float FALLS_FROM = 5.0f;
constexpr float FROM_BELOW = 0.75f;
constexpr float FALLS_BEYOND = 0.35f;
/// How long a cycle lies before its rider picks it up, in seconds, and how fast it still slides then, in metres a
/// second.
constexpr float LIES_SECONDS = 1.0f;
constexpr float SLIDES_ON = 1.5f;
/// How far above and below the middle of a lying cycle the ground is looked for, in metres.
constexpr float GROUND_ABOVE = 0.6f;
constexpr float GROUND_BELOW = 4.0f;
/// How much of the angle of its bent wheels a vehicle pulls aside by, and how much a wheel holds back against the
/// weight on it for each radian that it is bent.
constexpr float PULL = 0.5f;
constexpr float SCRUB = 1.2f;
/// The throttle that keeps a vehicle in gear without driving it on.
constexpr float LEAST_THROTTLE = 0.01f;

EngineLimits limitsOf(const Vehicles::VehicleRecipe& recipe, const Physics::VehicleDesc& desc) {
    return {
        .m_torque = desc.m_engineTorque,
        .m_maxRpm = desc.m_maxRpm,
        .m_power = powerOf(recipe),
        .m_friction = desc.m_engineInertia * desc.m_engineDamping,
        .m_topSpeed = limiterOf(recipe)};
}

}  // namespace

WheelGear::WheelGear(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Physics::VehicleDesc& desc,
    const DrivingSettings& settings) :
        m_world(world),
        m_vehicle(vehicle),
        m_ground(Physics::ALL_LAYERS & ~(Physics::LayerMask{1} << settings.m_looseLayer)),
        m_middle(desc.m_chassis.centerOfMass()),
        m_drag(dragOf(vehicle.recipe(), vehicle.frame())),
        m_rolling(rollingOf(vehicle.recipe())),
        m_weight(desc.m_mass * GRAVITY),
        m_engine(limitsOf(vehicle.recipe(), desc)),
        m_fastestBackwards(fastestBackwardsOf(vehicle.recipe())),
        m_reverseRpm(reverseRpmOf(vehicle.recipe())),
        m_canFall(desc.m_lean.has_value()),
        m_widestSteer(desc.m_wheels.front().m_maxSteerRadians) {
    const Vehicles::VehicleFrame& frame = vehicle.frame();
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        for (const bool isLeft : {true, false}) {
            if (frame.hasWheel(axle, isLeft)) {
                m_wheels.push_back(Vehicles::wheelIndex(axle, isLeft));
            }
        }
    }
    if (Vehicles::isCycle(vehicle.recipe().m_body)) {
        m_traction.emplace(desc);
    }
}

std::unique_ptr<WheelGear> WheelGear::create(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    const std::optional<Physics::VehicleDesc> desc = setupOf(vehicle.recipe(), place, settings.m_layer);
    if (!desc.has_value()) {
        return nullptr;
    }
    std::unique_ptr<WheelGear> gear(new WheelGear(world, vehicle, *desc, settings));
    gear->m_physics = Physics::Vehicle::create(world, *desc);
    return gear->m_physics == nullptr ? nullptr : std::move(gear);
}

BodyId WheelGear::body() const noexcept {
    return m_physics->body();
}

/// How far the bent wheels turn the vehicle aside, in radians, to the left when it is positive.
float WheelGear::pull() const {
    const Vehicles::VehicleDamage& damage = m_vehicle.damage();
    const float share = m_vehicle.frame().frontAxle().m_isSingle ? 1.0f : 0.5f;
    return PULL * share * (damage.bendOf(0).m_toe + damage.bendOf(1).m_toe);
}

/// How far the driver steers at most at this speed, from 0 to 1. The physics itself holds a vehicle on two wheels to
/// what it can lean for.
float WheelGear::mostSteer() const {
    if (m_canFall) {
        return 1.0f;
    }
    const float speed = m_physics->forwardSpeed();
    const float curve = MOST_SIDEWAYS * GRAVITY * m_vehicle.frame().wheelbase() / std::max(speed * speed, 1.0f);
    return std::min((std::atan(curve) + SLIP) / m_widestSteer, 1.0f);
}

/// How much its tyres hold it back while it rolls, in newtons.
float WheelGear::rolling() const {
    float bent = 0.0f;
    for (const std::size_t wheel : m_wheels) {
        bent += std::abs(m_vehicle.damage().bendOf(wheel).m_toe);
    }
    return m_rolling + SCRUB * m_weight * bent / static_cast<float>(m_wheels.size());
}

/// Whether a driver who has the throttle at `wanted` wants to stop rather than to go on.
bool WheelGear::isBraking(float wanted) const {
    const float speed = m_physics->forwardSpeed();
    return std::abs(speed) > SLOWEST_BRAKING && wanted * speed < 0.0f;
}

/// What the engine makes of `wanted`, how far the driver opens the throttle, for `seconds`.
float WheelGear::powered(float wanted, float seconds) {
    const float opened = std::min(std::abs(wanted), 1.0f);
    m_vehicle.wearEngine(m_engine.run(seconds, m_vehicle.damage().engineDamage(), opened));
    const float speed = std::abs(m_physics->forwardSpeed());
    if (wanted < 0.0f && speed > m_fastestBackwards) {
        return 0.0f;
    }
    const float rpm = m_physics->engineRpm();
    if (wanted < 0.0f && rpm > m_reverseRpm) {
        return -LEAST_THROTTLE;
    }
    const float most =
        m_traction.has_value() ? m_traction->mostTorque(m_physics->gear()) / m_engine.torqueAt(rpm) : 1.0f;
    return std::copysign(std::min(m_engine.throttle(opened, rpm, speed), most), wanted);
}

void WheelGear::drive(const Controls& controls, float seconds) {
    const float wanted = std::clamp(controls.m_steer, -1.0f, 1.0f) * mostSteer();
    const float step = seconds * (std::abs(wanted) > std::abs(m_steer) ? STEER_RATE : RETURN_RATE);
    m_steer += std::clamp(wanted - m_steer, -step, step);
    if (isDown()) {
        m_physics->setInput({.m_brake = 1.0f});
        return;
    }
    const bool brakes = isBraking(controls.m_throttle);
    m_physics->setInput(
        {.m_forward = powered(brakes ? 0.0f : controls.m_throttle, seconds),
         .m_right = -m_steer - pull() / m_widestSteer,
         .m_brake = std::max(controls.m_brake, brakes ? BRAKES * std::abs(controls.m_throttle) : 0.0f),
         .m_handBrake = controls.m_handBrake});
    const Vec3 velocity = m_world.linearVelocity(body()).value_or(Vec3{});
    if (length(velocity) > SLOWEST_DRAG) {
        m_world.addForce(body(), velocity * (-m_drag * length(velocity) - rolling() / length(velocity)));
    }
}

void WheelGear::read(Vehicles::VehiclePlace& place, std::span<const Crash> crashes, float seconds) {
    place.m_body = m_world.transform(body()).value_or(place.m_body);
    const Quat toBody = conjugate(place.m_body.rotation);
    for (std::size_t index = 0; index < m_physics->wheelCount(); ++index) {
        const Physics::WheelState wheel = m_physics->wheel(index);
        Vehicles::WheelPlace& at = place.m_wheels[m_wheels[index]];
        at.m_middle = rotate(toBody, wheel.m_transform.translation - place.m_body.translation);
        at.m_steer = wheel.m_steerRadians;
        at.m_roll += wheel.m_angularVelocity * seconds;
    }
    takeFalls(place.m_body, crashes, seconds);
}

/// Has a cycle fall over when it ran into something too hard for its rider to stay up, or tipped too far, or lie where
/// it is for `seconds`.
void WheelGear::takeFalls(const Transform& body, std::span<const Crash> crashes, float seconds) {
    if (isDown()) {
        m_downSeconds += seconds;
        return;
    }
    const Vec3 up = rotate(body.rotation, Vec3{0.0f, 1.0f, 0.0f});
    const bool falls =
        up.y < FALLS_BEYOND || std::ranges::any_of(crashes, [&](const Crash& crash) {
            return crash.m_speed * crash.m_share > FALLS_FROM && dot(crash.m_velocity, up) < FROM_BELOW * crash.m_speed;
        });
    if (m_physics->isBalancing() && falls) {
        m_physics->setBalancing(false);
        m_downSeconds = 0.0f;
    }
}

bool WheelGear::isDown() const {
    return m_canFall && !m_physics->isBalancing();
}

std::optional<Transform> WheelGear::uprightPlace(const Transform& body) const {
    const BodyId own = m_physics->body();
    if (m_downSeconds < LIES_SECONDS || length(m_world.linearVelocity(own).value_or(Vec3{})) > SLIDES_ON) {
        return std::nullopt;
    }
    const Vec3 middle = body.translation + rotate(body.rotation, m_middle);
    const std::optional<Physics::RayHit> ground = m_world.castRay(
        middle + Vec3{0.0f, GROUND_ABOVE, 0.0f},
        Vec3{0.0f, -GROUND_ABOVE - GROUND_BELOW, 0.0f},
        {.m_layers = m_ground, .m_ignore = own});
    if (!ground.has_value()) {
        return std::nullopt;
    }
    const Vec3 ahead = rotate(body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::atan2(ahead.x, ahead.z));
    const Vec3 foot = Vec3{middle.x, ground->m_point.y, middle.z} - rotate(turn, Vec3{0.0f, 0.0f, m_middle.z});
    return Transform{.translation = foot, .rotation = turn};
}

void WheelGear::stand(const Transform& place) {
    const BodyId own = body();
    std::ignore = m_world.setTransform(own, place.translation, place.rotation);
    std::ignore = m_world.setLinearVelocity(own, {});
    std::ignore = m_world.setAngularVelocity(own, {});
    m_physics->setInput({});
    m_physics->setBalancing(true);
    m_steer = 0.0f;
}

void WheelGear::launch(const Vec3& velocity) {
    std::ignore = m_world.setLinearVelocity(body(), velocity);
}

void WheelGear::repair() {
    m_engine.repair();
}

float WheelGear::speed() const {
    return m_physics->forwardSpeed();
}

float WheelGear::height() const {
    return 0.0f;
}

float WheelGear::throttle() const {
    return 0.0f;
}

float WheelGear::engineRpm() const {
    return m_physics->engineRpm();
}

int WheelGear::gear() const {
    return m_physics->gear();
}

const EngineCondition& WheelGear::engine() const noexcept {
    return m_engine.condition();
}

}  // namespace MakersDozen::Driving
