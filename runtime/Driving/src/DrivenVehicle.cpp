#include "MakersDozen/Driving/DrivenVehicle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Between.h"
#include "Engine.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Physics/Vehicle.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "SideMirrors.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;
using Vehicles::Part;
using Vehicles::PART_COUNT;
using Vehicles::VehiclePlace;

namespace {

constexpr std::string_view TAG = "Driving";
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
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
/// How wide what hits may count, in metres, and how much wider than where it touches.
constexpr float NARROWEST = 0.2f;
constexpr float WIDEST = 1.1f;
constexpr float AROUND_CONTACT = 0.25f;
/// The speed in metres a second at which something that slides along a vehicle begins to scratch it, that at which it
/// cuts deepest, and the most of the vehicle that touches it at once, in metres.
constexpr float SCRATCHES_FROM = 0.4f;
constexpr float CUTS_DEEPEST_AT = 5.0f;
constexpr float LONGEST_CONTACT = 0.35f;
/// How much of the angle of its bent wheels a vehicle pulls aside by, and how much a wheel holds back against the
/// weight on it for each radian that it is bent.
constexpr float PULL = 0.5f;
constexpr float SCRUB = 1.2f;
/// The mass of loose parts for each cubic metre of the box around them, in kilograms, and its bounds.
constexpr float LOOSE_DENSITY = 45.0f;
constexpr float LIGHTEST = 1.2f;
constexpr float HEAVIEST = 45.0f;
constexpr float THINNEST = 0.03f;
constexpr float LOOSE_FRICTION = 0.5f;
/// How fast a torn part leaves the vehicle, in metres a second.
constexpr float TEARING_SPEED = 1.6f;
/// How far from its middle the weight of a mirror is, in metres, which has it spin when it is hit at one end, and the
/// fastest that it spins, in radians a second.
constexpr float MIRROR_GYRATION = 0.10f;
constexpr float MOST_SPIN = 22.0f;

/// How far `value` is on its way from `none` to `full`, from 0 to 1.
float shareAt(float value, float none, float full) {
    return std::clamp((value - none) / (full - none), 0.0f, 1.0f);
}

/// The hardest hit by one body in a step.
struct Crash {
    BodyId m_other{};
    Vec3 m_point{};
    Vec3 m_velocity{};
    float m_speed = 0.0f;
    /// How far from the point the bodies still touch.
    float m_radius = 0.0f;
};

Vec3 pointIn(const Transform& space, const Vec3& world) {
    return rotate(conjugate(space.rotation), world - space.translation);
}

float mixed(float from, float to, float share) {
    return from + (to - from) * share;
}

}  // namespace

struct DrivenVehicle::State {
    /// A part that a crash tore off.
    struct LoosePart {
        Part m_part = Part::BODY;
        BodyId m_body{};
        Transform m_before{};
        Transform m_now{};
    };

    State(
        Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const DrivingSettings& settings,
        const EngineLimits& limits) :
            m_world(world), m_vehicle(vehicle), m_settings(settings), m_engine(limits) {
    }

    ~State() {
        dropLooseParts();
    }

    State(const State&) = delete;
    State& operator=(const State&) = delete;

    void dropLooseParts() {
        for (const LoosePart& loose : m_loose) {
            m_world.destroyBody(loose.m_body);
        }
        m_loose.clear();
    }

    /// Reads where the chassis and its wheels are.
    void readPlace(float seconds) {
        m_now.m_body = m_world.transform(m_physics->body()).value_or(m_now.m_body);
        for (std::size_t index = 0; index < m_physics->wheelCount(); ++index) {
            const Physics::WheelState wheel = m_physics->wheel(index);
            Vehicles::WheelPlace& place = m_now.m_wheels[index];
            place.m_middle = pointIn(m_now.m_body, wheel.m_transform.translation);
            place.m_steer = wheel.m_steerRadians;
            place.m_roll += wheel.m_angularVelocity * seconds;
        }
    }

    /// How a part leaves the vehicle, in the world.
    struct Leaving {
        /// Where the vehicle is at that moment.
        Transform m_body{};
        /// What the part has on top of the motion of the vehicle.
        Vec3 m_velocity{};
        Vec3 m_spin{};
    };

    /// The hardest hit of the last step by each body.
    [[nodiscard]] std::vector<Crash> crashes() const {
        std::vector<Crash> found;
        const BodyId own = m_physics->body();
        for (const Physics::ContactEvent& event : m_world.contactEvents()) {
            const bool isFirst = event.m_bodyA == own;
            if (event.m_type == Physics::ContactEventType::REMOVED || event.m_sensor || event.m_approachSpeed <= 0.0f ||
                (!isFirst && event.m_bodyB != own)) {
                continue;
            }
            const Crash crash{
                .m_other = isFirst ? event.m_bodyB : event.m_bodyA,
                .m_point = event.m_point,
                .m_velocity = event.m_normal * (isFirst ? -event.m_approachSpeed : event.m_approachSpeed),
                .m_speed = event.m_approachSpeed,
                .m_radius = event.m_radius};
            const auto same = std::ranges::find(found, crash.m_other, &Crash::m_other);
            if (same == found.end()) {
                found.push_back(crash);
            } else if (same->m_speed < crash.m_speed) {
                *same = crash;
            }
        }
        return found;
    }

    /// How much of the speed of a crash the vehicle itself takes: all of it from a wall, and little from what is light.
    [[nodiscard]] float shareOf(BodyId other) const {
        const float mass = m_world.mass(other).value_or(0.0f);
        const float own = m_world.mass(m_physics->body()).value_or(0.0f);
        return mass <= 0.0f ? 1.0f : mass / (mass + own);
    }

    [[nodiscard]] float widthOf(BodyId other) const {
        const std::optional<Physics::Shape> shape = m_world.shape(other);
        if (!shape.has_value()) {
            return WIDEST;
        }
        const Vec3 half = halfExtents(shape->localBounds());
        std::array sizes{half.x, half.y, half.z};
        std::ranges::sort(sizes);
        return std::clamp(sizes[1], NARROWEST, WIDEST);
    }

    std::uint32_t takeCrashes() {
        std::uint32_t torn = 0;
        if (m_settings.m_damage <= 0.0f) {
            return torn;
        }
        for (const Crash& crash : crashes()) {
            const float share = shareOf(crash.m_other) * m_settings.m_damage;
            torn |= m_vehicle.hit(
                {.m_point = pointIn(m_before.m_body, crash.m_point),
                 .m_velocity = rotate(conjugate(m_before.m_body.rotation), crash.m_velocity) * share,
                 .m_radius = std::clamp(crash.m_radius + AROUND_CONTACT, NARROWEST, widthOf(crash.m_other))});
        }
        for (std::size_t part = 0; part < PART_COUNT; ++part) {
            if ((torn >> part & 1U) != 0) {
                tearOff(static_cast<Part>(part));
            }
        }
        return torn;
    }

    /// Scratches the vehicle where something slid along it in the last step, which took `seconds`.
    void takeScrapes(float seconds) {
        if (m_settings.m_damage <= 0.0f) {
            return;
        }
        const BodyId own = m_physics->body();
        const Quat toBody = conjugate(m_now.m_body.rotation);
        for (const Physics::ContactEvent& event : m_world.contactEvents()) {
            const bool isFirst = event.m_bodyA == own;
            const float speed = length(event.m_slide);
            if (event.m_type == Physics::ContactEventType::REMOVED || event.m_sensor || speed <= SCRATCHES_FROM ||
                (!isFirst && event.m_bodyB != own)) {
                continue;
            }
            const Vec3 slide = rotate(toBody, event.m_slide);
            const Vec3 normal = rotate(toBody, event.m_normal);
            m_vehicle.scrape(
                {.m_point = pointIn(m_now.m_body, event.m_point),
                 .m_slide = slide * (isFirst ? -seconds : seconds),
                 .m_normal = isFirst ? normal : normal * -1.0f,
                 .m_radius = std::min(event.m_radius, LONGEST_CONTACT),
                 .m_force = shareAt(speed, 0.0f, CUTS_DEEPEST_AT) * std::min(m_settings.m_damage, 1.0f)});
        }
    }

    /// How far the bent wheels turn the vehicle aside, in radians, to the left when it is positive.
    [[nodiscard]] float pull() const {
        const Vehicles::VehicleDamage& damage = m_vehicle.damage();
        return PULL * 0.5f * (damage.bendOf(0).m_toe + damage.bendOf(1).m_toe);
    }

    /// How much its tyres hold it back while it rolls, in newtons.
    [[nodiscard]] float rolling() const {
        float bent = 0.0f;
        for (std::size_t wheel = 0; wheel < m_physics->wheelCount(); ++wheel) {
            bent += std::abs(m_vehicle.damage().bendOf(wheel).m_toe);
        }
        return m_rolling + SCRUB * m_weight * bent / static_cast<float>(m_physics->wheelCount());
    }

    /// Whether a driver who has the throttle at `wanted` wants to stop rather than to go on.
    [[nodiscard]] bool isBraking(float wanted) const {
        const float speed = m_physics->forwardSpeed();
        return std::abs(speed) > SLOWEST_BRAKING && wanted * speed < 0.0f;
    }

    /// What the engine makes of `wanted`, how far the driver opens the throttle, for `seconds`.
    [[nodiscard]] float powered(float wanted, float seconds) {
        const float opened = std::min(std::abs(wanted), 1.0f);
        m_vehicle.wearEngine(m_engine.run(seconds, m_vehicle.damage().engineDamage(), opened));
        const float speed = std::abs(m_physics->forwardSpeed());
        return std::copysign(m_engine.throttle(opened, m_physics->engineRpm(), speed), wanted);
    }

    /// Knocks off the mirrors that ran into something in the last step.
    std::uint32_t loseMirrors(float seconds) {
        std::uint32_t lost = 0;
        if (m_settings.m_damage <= 0.0f) {
            return lost;
        }
        for (const MirrorKnock& knock : m_mirrors->advance(m_before.m_body, m_now.m_body, seconds)) {
            const Transform body = between(m_before.m_body, m_now.m_body, knock.m_share);
            const Vec3 middle = body.translation + rotate(body.rotation, center(m_vehicle.boundsOf(knock.m_part)));
            const Vec3 spin =
                cross(knock.m_point - middle, knock.m_change) * (1.0f / (MIRROR_GYRATION * MIRROR_GYRATION));
            leave(
                knock.m_part,
                {.m_body = body,
                 .m_velocity = knock.m_change + Vec3{0.0f, TEARING_SPEED, 0.0f},
                 .m_spin = spin * std::min(MOST_SPIN / std::max(length(spin), MOST_SPIN), 1.0f)});
            lost |= 1U << static_cast<std::uint32_t>(knock.m_part);
        }
        return lost;
    }

    void tearOff(Part part) {
        const Transform& body = m_now.m_body;
        const Vec3 away = center(m_vehicle.boundsOf(part)) - m_middle;
        const Vec3 outwards = normalize(Vec3{away.x, 0.4f * length(away), away.z});
        m_mirrors->remove(part);
        leave(
            part,
            {.m_body = body,
             .m_velocity = rotate(body.rotation, outwards * TEARING_SPEED),
             .m_spin = rotate(body.rotation, cross(Vec3{0.0f, 1.0f, 0.0f}, outwards) * TEARING_SPEED)});
    }

    /// Has `part` fall to the ground.
    void leave(Part part, const Leaving& leaving) {
        const Junk::Core::Aabb& bounds = m_vehicle.boundsOf(part);
        const Vec3 half = componentMax(halfExtents(bounds), Vec3{THINNEST, THINNEST, THINNEST});
        const Vec3 middle = center(bounds);
        const std::optional<Physics::Shape> box = Physics::Shape::box(half);
        const std::optional<Physics::Shape> shape =
            box.has_value() ? Physics::Shape::offset(*box, middle) : std::nullopt;
        if (!shape.has_value()) {
            return;
        }
        const Transform& body = leaving.m_body;
        const BodyId own = m_physics->body();
        const Vec3 spin = m_world.angularVelocity(own).value_or(Vec3{});
        const std::optional<BodyId> made = m_world.createBody(
            {.m_shape = *shape,
             .m_position = body.translation,
             .m_rotation = body.rotation,
             .m_linearVelocity = m_world.linearVelocity(own).value_or(Vec3{}) +
                                 cross(spin, rotate(body.rotation, middle - m_middle)) + leaving.m_velocity,
             .m_angularVelocity = spin + leaving.m_spin,
             .m_mass = std::clamp(8.0f * half.x * half.y * half.z * LOOSE_DENSITY, LIGHTEST, HEAVIEST),
             .m_friction = LOOSE_FRICTION,
             .m_layer = m_settings.m_looseLayer});
        if (made.has_value()) {
            m_vehicle.takeOff(part);
            m_loose.push_back({.m_part = part, .m_body = *made, .m_before = body, .m_now = body});
        }
    }

    Physics::PhysicsWorld& m_world;
    Vehicles::Vehicle& m_vehicle;
    DrivingSettings m_settings{};
    std::unique_ptr<Physics::Vehicle> m_physics;
    std::unique_ptr<SideMirrors> m_mirrors;
    std::vector<LoosePart> m_loose;
    /// Where the vehicle was before the last step, and after it.
    VehiclePlace m_before{};
    VehiclePlace m_now{};
    /// The centre of mass, in the space of the `VehicleFrame`.
    Vec3 m_middle{};
    float m_drag = 0.0f;
    /// How much sound tyres hold it back, and what it weighs, in newtons.
    float m_rolling = 0.0f;
    float m_weight = 0.0f;
    Engine m_engine;
    float m_widestSteer = 0.0f;
    /// How far the wheels are turned, from -1 for right to 1 for left.
    float m_steer = 0.0f;
};

DrivenVehicle::DrivenVehicle(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

DrivenVehicle::~DrivenVehicle() = default;

std::unique_ptr<DrivenVehicle> DrivenVehicle::create(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    const std::optional<Physics::VehicleDesc> desc = setupOf(vehicle.recipe(), place, settings.m_layer);
    if (!desc.has_value() || settings.m_looseLayer >= Physics::LAYER_COUNT) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=setup");
        return nullptr;
    }
    const Vehicles::VehicleRecipe& recipe = vehicle.recipe();
    auto state = std::make_unique<State>(
        world,
        vehicle,
        settings,
        EngineLimits{
            .m_torque = desc->m_engineTorque,
            .m_maxRpm = desc->m_maxRpm,
            .m_power = powerOf(recipe),
            .m_friction = desc->m_engineInertia * desc->m_engineDamping,
            .m_topSpeed = limiterOf(recipe)});
    state->m_physics = Physics::Vehicle::create(world, *desc);
    if (state->m_physics == nullptr) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=physics");
        return nullptr;
    }
    world.reportLastingContacts(state->m_physics->body(), true);
    state->m_mirrors = SideMirrors::create(world, vehicle, state->m_physics->body(), settings);
    if (state->m_mirrors == nullptr) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=mirrors");
        return nullptr;
    }
    state->m_middle = desc->m_chassis.centerOfMass();
    state->m_drag = dragOf(recipe, vehicle.frame());
    state->m_rolling = rollingOf(recipe);
    state->m_weight = desc->m_mass * GRAVITY;
    state->m_widestSteer = desc->m_wheels.front().m_maxSteerRadians;
    if (settings.m_looseLayer != settings.m_layer) {
        world.setLayersCollide(settings.m_looseLayer, settings.m_layer, false);
    }
    state->m_now = levelPlace(vehicle.frame(), place);
    state->m_before = state->m_now;
    return std::unique_ptr<DrivenVehicle>(new DrivenVehicle(std::move(state)));
}

void DrivenVehicle::drive(const Controls& controls, float seconds) {
    State& state = *m_state;
    const float speed = std::abs(state.m_physics->forwardSpeed());
    const float curve = MOST_SIDEWAYS * GRAVITY * state.m_vehicle.frame().wheelbase() / std::max(speed * speed, 1.0f);
    const float most = std::min((std::atan(curve) + SLIP) / state.m_widestSteer, 1.0f);
    const float wanted = std::clamp(controls.m_steer, -1.0f, 1.0f) * most;
    const float step = seconds * (std::abs(wanted) > std::abs(state.m_steer) ? STEER_RATE : RETURN_RATE);
    state.m_steer += std::clamp(wanted - state.m_steer, -step, step);
    const bool isBraking = state.isBraking(controls.m_throttle);
    state.m_physics->setInput(
        {.m_forward = state.powered(isBraking ? 0.0f : controls.m_throttle, seconds),
         .m_right = -state.m_steer - state.pull() / state.m_widestSteer,
         .m_brake = std::max(controls.m_brake, isBraking ? BRAKES * std::abs(controls.m_throttle) : 0.0f),
         .m_handBrake = controls.m_handBrake});
    const BodyId own = state.m_physics->body();
    const Vec3 velocity = state.m_world.linearVelocity(own).value_or(Vec3{});
    if (length(velocity) > SLOWEST_DRAG) {
        state.m_world.addForce(own, velocity * (-state.m_drag * length(velocity) - state.rolling() / length(velocity)));
    }
}

std::uint32_t DrivenVehicle::advance(float seconds) {
    State& state = *m_state;
    for (Vehicles::WheelPlace& wheel : state.m_now.m_wheels) {
        wheel.m_roll = std::fmod(wheel.m_roll, TURN);
    }
    state.m_before = state.m_now;
    state.readPlace(seconds);
    for (State::LoosePart& loose : state.m_loose) {
        loose.m_before = loose.m_now;
        loose.m_now = state.m_world.transform(loose.m_body).value_or(loose.m_now);
    }
    const std::uint32_t lost = state.loseMirrors(seconds);
    state.takeScrapes(seconds);
    return lost | state.takeCrashes();
}

void DrivenVehicle::draw(float seconds, const Vec3& viewer, float pixelsPerMetre, float share) {
    State& state = *m_state;
    VehiclePlace place{.m_body = between(state.m_before.m_body, state.m_now.m_body, share)};
    for (std::size_t index = 0; index < place.m_wheels.size(); ++index) {
        const Vehicles::WheelPlace& before = state.m_before.m_wheels[index];
        const Vehicles::WheelPlace& now = state.m_now.m_wheels[index];
        place.m_wheels[index] = {
            .m_middle = lerp(before.m_middle, now.m_middle, share),
            .m_steer = mixed(before.m_steer, now.m_steer, share),
            .m_roll = mixed(before.m_roll, now.m_roll, share)};
    }
    for (const State::LoosePart& loose : state.m_loose) {
        state.m_vehicle.placeOff(loose.m_part, between(loose.m_before, loose.m_now, share));
    }
    state.m_vehicle.update(seconds, place, viewer, pixelsPerMetre);
}

Transform DrivenVehicle::bodyAt(float share) const {
    return between(m_state->m_before.m_body, m_state->m_now.m_body, share);
}

void DrivenVehicle::reset(const Transform& place) {
    State& state = *m_state;
    state.dropLooseParts();
    state.m_vehicle.repair();
    const BodyId own = state.m_physics->body();
    std::ignore = state.m_world.setTransform(own, place.translation, place.rotation);
    std::ignore = state.m_world.setLinearVelocity(own, {});
    std::ignore = state.m_world.setAngularVelocity(own, {});
    state.m_steer = 0.0f;
    state.m_engine.repair();
    state.m_physics->setInput({});
    state.m_now = levelPlace(state.m_vehicle.frame(), place);
    state.m_before = state.m_now;
    if (!state.m_mirrors->restore(place)) {
        JUNK_LOG_ERROR(TAG, "resetVehicleFailed: reason=mirrors");
    }
}

void DrivenVehicle::launch(float speed) {
    State& state = *m_state;
    const Vec3 ahead = rotate(state.m_now.m_body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    std::ignore = state.m_world.setLinearVelocity(state.m_physics->body(), ahead * speed);
}

void DrivenVehicle::setDamage(float damage) noexcept {
    m_state->m_settings.m_damage = damage;
}

Vec3 DrivenVehicle::velocity() const {
    return m_state->m_world.linearVelocity(m_state->m_physics->body()).value_or(Vec3{});
}

const VehiclePlace& DrivenVehicle::place() const noexcept {
    return m_state->m_now;
}

float DrivenVehicle::speed() const {
    return m_state->m_physics->forwardSpeed();
}

float DrivenVehicle::engineRpm() const {
    return m_state->m_physics->engineRpm();
}

const EngineCondition& DrivenVehicle::engine() const noexcept {
    return m_state->m_engine.condition();
}

int DrivenVehicle::gear() const {
    return m_state->m_physics->gear();
}

BodyId DrivenVehicle::body() const noexcept {
    return m_state->m_physics->body();
}

}  // namespace MakersDozen::Driving
