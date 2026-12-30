#include "MakersDozen/Driving/DrivenVehicle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Afloat.h"
#include "Between.h"
#include "FlightGear.h"
#include "HullGear.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "RunningGearInterface.h"
#include "SideMirrors.h"
#include "WheelGear.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;
using Vehicles::Part;
using Vehicles::PART_COUNT;
using Vehicles::PartSet;
using Vehicles::setOf;
using Vehicles::VehiclePlace;

namespace {

constexpr std::string_view TAG = "Driving";
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// How wide what hits may count, in metres, and how much wider than where it touches.
constexpr float NARROWEST = 0.2f;
constexpr float WIDEST = 1.1f;
constexpr float AROUND_CONTACT = 0.25f;
/// The speed in metres a second at which something that slides along a vehicle begins to scratch it, that at which it
/// cuts deepest, and the most of the vehicle that touches it at once, in metres.
constexpr float SCRATCHES_FROM = 0.4f;
constexpr float CUTS_DEEPEST_AT = 5.0f;
constexpr float LONGEST_CONTACT = 0.35f;
/// The mass of loose parts for each cubic metre of the box around them, in kilograms, and its bounds.
constexpr float LOOSE_DENSITY = 45.0f;
constexpr float LIGHTEST = 1.2f;
constexpr float HEAVIEST = 45.0f;
constexpr float THINNEST = 0.03f;
constexpr float LOOSE_FRICTION = 0.5f;
/// How much of its height a loose part has under water, and how soon that stops it, in one over seconds.
constexpr float LOOSE_DRAUGHT = 0.7f;
constexpr float WATER_DAMPING = 1.5f;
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

Vec3 pointIn(const Transform& space, const Vec3& world) {
    return rotate(conjugate(space.rotation), world - space.translation);
}

float mixed(float from, float to, float share) {
    return from + (to - from) * share;
}

/// What carries `vehicle`; `nullptr` when the physics cannot build it.
std::unique_ptr<RunningGearInterface> gearOf(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    if (Vehicles::isBoat(vehicle.recipe().m_body)) {
        return HullGear::create(world, vehicle, place, settings);
    }
    if (Vehicles::isAircraft(vehicle.recipe().m_body)) {
        return FlightGear::create(world, vehicle, place, settings);
    }
    return WheelGear::create(world, vehicle, place, settings);
}

}  // namespace

struct DrivenVehicle::State {
    /// A part that a crash tore off.
    struct LoosePart {
        Part m_part = Part::BODY;
        BodyId m_body{};
        Transform m_before{};
        Transform m_now{};
        /// Set where there is a lake for it to float on.
        std::optional<Water::FloatingHull> m_float{};
    };

    State(Physics::PhysicsWorld& world, Vehicles::Vehicle& vehicle, const DrivingSettings& settings) :
            m_world(world), m_vehicle(vehicle), m_settings(settings) {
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
        const BodyId own = m_gear->body();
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
        for (Crash& crash : found) {
            crash.m_share = shareOf(crash.m_other);
        }
        return found;
    }

    /// The `Crash::m_share` of a crash with `other`.
    [[nodiscard]] float shareOf(BodyId other) const {
        const float mass = m_world.mass(other).value_or(0.0f);
        const float own = m_world.mass(m_gear->body()).value_or(0.0f);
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

    PartSet takeCrashes(std::span<const Crash> crashes) {
        PartSet torn = 0;
        if (m_settings.m_damage <= 0.0f) {
            return torn;
        }
        for (const Crash& crash : crashes) {
            const float share = crash.m_share * m_settings.m_damage;
            torn |= m_vehicle.hit(
                {.m_point = pointIn(m_before.m_body, crash.m_point),
                 .m_velocity = rotate(conjugate(m_before.m_body.rotation), crash.m_velocity) * share,
                 .m_radius = std::clamp(crash.m_radius + AROUND_CONTACT, NARROWEST, widthOf(crash.m_other))});
        }
        for (std::size_t part = 0; part < PART_COUNT; ++part) {
            if ((torn & setOf(static_cast<Part>(part))) != 0) {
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
        const BodyId own = m_gear->body();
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

    /// Has it stand still at `place`, upright.
    void standAt(const Transform& place) {
        m_gear->stand(place);
        m_now = levelPlace(m_vehicle.frame(), place);
        m_before = m_now;
    }

    /// Knocks off the mirrors that ran into something in the last step.
    PartSet loseMirrors(float seconds) {
        PartSet lost = 0;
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
            lost |= setOf(knock.m_part);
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
        const BodyId own = m_gear->body();
        const Vec3 spin = m_world.angularVelocity(own).value_or(Vec3{});
        const float mass = std::clamp(8.0f * half.x * half.y * half.z * LOOSE_DENSITY, LIGHTEST, HEAVIEST);
        const bool floats = m_settings.m_lake != nullptr;
        const std::optional<BodyId> made = m_world.createBody(
            {.m_shape = *shape,
             .m_position = body.translation,
             .m_rotation = body.rotation,
             .m_linearVelocity = m_world.linearVelocity(own).value_or(Vec3{}) +
                                 cross(spin, rotate(body.rotation, middle - m_middle)) + leaving.m_velocity,
             .m_angularVelocity = spin + leaving.m_spin,
             .m_mass = mass,
             .m_friction = LOOSE_FRICTION,
             .m_linearDamping = floats ? WATER_DAMPING : Physics::BodyDesc{}.m_linearDamping,
             .m_layer = m_settings.m_looseLayer});
        if (made.has_value()) {
            m_vehicle.takeOff(part);
            m_loose.push_back({.m_part = part, .m_body = *made, .m_before = body, .m_now = body});
            if (floats) {
                m_loose.back().m_float = boxAfloat(bounds, mass, LOOSE_DRAUGHT);
            }
        }
    }

    Physics::PhysicsWorld& m_world;
    Vehicles::Vehicle& m_vehicle;
    DrivingSettings m_settings{};
    std::unique_ptr<RunningGearInterface> m_gear;
    std::unique_ptr<SideMirrors> m_mirrors;
    std::vector<LoosePart> m_loose;
    /// Where the vehicle was before the last step, and after it.
    VehiclePlace m_before{};
    VehiclePlace m_now{};
    /// The centre of mass, in the space of the `VehicleFrame`.
    Vec3 m_middle{};
};

DrivenVehicle::DrivenVehicle(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

DrivenVehicle::~DrivenVehicle() = default;

std::unique_ptr<DrivenVehicle> DrivenVehicle::create(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    if (settings.m_looseLayer >= Physics::LAYER_COUNT) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=layer");
        return nullptr;
    }
    auto state = std::make_unique<State>(world, vehicle, settings);
    state->m_gear = gearOf(world, vehicle, place, settings);
    if (state->m_gear == nullptr) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=physics");
        return nullptr;
    }
    const BodyId body = state->m_gear->body();
    world.reportLastingContacts(body, true);
    state->m_mirrors = SideMirrors::create(world, vehicle, body, settings);
    if (state->m_mirrors == nullptr) {
        JUNK_LOG_ERROR(TAG, "createVehicleFailed: reason=mirrors");
        return nullptr;
    }
    state->m_middle = world.shape(body).value_or(Physics::Shape{}).centerOfMass();
    if (settings.m_looseLayer != settings.m_layer) {
        world.setLayersCollide(settings.m_looseLayer, settings.m_layer, false);
    }
    state->m_now = levelPlace(vehicle.frame(), place);
    state->m_before = state->m_now;
    return std::unique_ptr<DrivenVehicle>(new DrivenVehicle(std::move(state)));
}

void DrivenVehicle::drive(const Controls& controls, float seconds) {
    State& state = *m_state;
    if (state.m_gear->isDown() && controls.m_throttle != 0.0f) {
        if (const std::optional<Transform> place = state.m_gear->uprightPlace(state.m_now.m_body)) {
            state.standAt(*place);
        }
    }
    state.m_gear->drive(controls, seconds);
    for (const State::LoosePart& loose : state.m_loose) {
        if (loose.m_float.has_value()) {
            std::ignore = loose.m_float->push(state.m_world, loose.m_body, *state.m_settings.m_lake);
        }
    }
}

Vehicles::PartSet DrivenVehicle::advance(float seconds) {
    State& state = *m_state;
    for (Vehicles::WheelPlace& wheel : state.m_now.m_wheels) {
        wheel.m_roll = std::fmod(wheel.m_roll, TURN);
    }
    state.m_now.m_boat.m_propeller = std::fmod(state.m_now.m_boat.m_propeller, TURN);
    Vehicles::AircraftPlace& aircraft = state.m_now.m_aircraft;
    for (Vehicles::SpinPlace* spin :
         {&aircraft.m_rotor, &aircraft.m_tailRotor, &aircraft.m_propellers[0], &aircraft.m_propellers[1]}) {
        spin->m_turned = std::fmod(spin->m_turned, TURN);
    }
    state.m_before = state.m_now;
    const std::vector<Crash> crashes = state.crashes();
    state.m_gear->read(state.m_now, crashes, seconds);
    for (State::LoosePart& loose : state.m_loose) {
        loose.m_before = loose.m_now;
        loose.m_now = state.m_world.transform(loose.m_body).value_or(loose.m_now);
    }
    const PartSet lost = state.loseMirrors(seconds);
    state.takeScrapes(seconds);
    return lost | state.takeCrashes(crashes);
}

void DrivenVehicle::draw(float seconds, const Vec3& viewer, float pixelsPerMetre, float share) {
    State& state = *m_state;
    for (const State::LoosePart& loose : state.m_loose) {
        state.m_vehicle.placeOff(loose.m_part, between(loose.m_before, loose.m_now, share));
    }
    state.m_vehicle.update(seconds, placeAt(share), viewer, pixelsPerMetre);
}

VehiclePlace DrivenVehicle::placeAt(float share) const {
    const VehiclePlace& before = m_state->m_before;
    const VehiclePlace& now = m_state->m_now;
    VehiclePlace place{
        .m_body = bodyAt(share),
        .m_boat = between(before.m_boat, now.m_boat, share),
        .m_aircraft = between(before.m_aircraft, now.m_aircraft, share)};
    for (std::size_t index = 0; index < place.m_wheels.size(); ++index) {
        const Vehicles::WheelPlace& from = before.m_wheels[index];
        const Vehicles::WheelPlace& to = now.m_wheels[index];
        place.m_wheels[index] = {
            .m_middle = lerp(from.m_middle, to.m_middle, share),
            .m_steer = mixed(from.m_steer, to.m_steer, share),
            .m_roll = mixed(from.m_roll, to.m_roll, share)};
    }
    return place;
}

Transform DrivenVehicle::bodyAt(float share) const {
    return between(m_state->m_before.m_body, m_state->m_now.m_body, share);
}

void DrivenVehicle::reset(const Transform& place) {
    State& state = *m_state;
    state.dropLooseParts();
    state.m_vehicle.repair();
    state.m_gear->repair();
    state.standAt(place);
    if (!state.m_mirrors->restore(place)) {
        JUNK_LOG_ERROR(TAG, "resetVehicleFailed: reason=mirrors");
    }
}

void DrivenVehicle::launch(float speed) {
    State& state = *m_state;
    const Vec3 ahead = rotate(state.m_now.m_body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    state.m_gear->launch(ahead * speed);
}

void DrivenVehicle::move(const Vec3& by) {
    State& state = *m_state;
    const BodyId body = state.m_gear->body();
    const Transform at = state.m_world.transform(body).value_or(state.m_now.m_body);
    std::ignore = state.m_world.setTransform(body, at.translation + by, at.rotation);
    for (VehiclePlace* place : {&state.m_before, &state.m_now}) {
        place->m_body.translation = place->m_body.translation + by;
    }
}

void DrivenVehicle::setDamage(float damage) noexcept {
    m_state->m_settings.m_damage = damage;
}

Vec3 DrivenVehicle::velocity() const {
    return m_state->m_world.linearVelocity(m_state->m_gear->body()).value_or(Vec3{});
}

const VehiclePlace& DrivenVehicle::place() const noexcept {
    return m_state->m_now;
}

float DrivenVehicle::speed() const {
    return m_state->m_gear->speed();
}

float DrivenVehicle::height() const {
    return m_state->m_gear->height();
}

float DrivenVehicle::throttle() const {
    return m_state->m_gear->throttle();
}

float DrivenVehicle::engineRpm() const {
    return m_state->m_gear->engineRpm();
}

const EngineCondition& DrivenVehicle::engine() const noexcept {
    return m_state->m_gear->engine();
}

int DrivenVehicle::gear() const {
    return m_state->m_gear->gear();
}

bool DrivenVehicle::isDown() const {
    return m_state->m_gear->isDown();
}

BodyId DrivenVehicle::body() const noexcept {
    return m_state->m_gear->body();
}

}  // namespace MakersDozen::Driving
