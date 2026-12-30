#include "HullGear.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <tuple>
#include <utility>
#include <vector>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "StyleDriving.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;
using Vehicles::BladeMeasures;
using Vehicles::BoatMeasures;
using Vehicles::BodyStyle;
using Vehicles::StrokeKind;
using Water::BodyMotion;
using Water::Foil;
using Water::foilForce;
using Water::WATER_DENSITY;

namespace {

constexpr float PI = std::numbers::pi_v<float>;
constexpr float GRAVITY = 9.81f;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float HULL_FRICTION = 0.25f;
constexpr float HULL_BOUNCE = 0.15f;
/// How quickly the motor or the rudder turns, in full turns of the helm a second.
constexpr float STEER_RATE = 2.6f;
/// How deep something is under water before it works fully, in metres.
constexpr float DEEP_ENOUGH = 0.10f;
/// How quickly a motor speeds up and slows down, in one over seconds, how fast it turns at rest with the throttle open
/// against its highest speed, and how many times it turns for each turn of the propeller.
constexpr float REVVING = 3.5f;
constexpr float AT_REST = 0.55f;
constexpr float REDUCTION = 2.0f;
/// The fastest that the propeller is shown to turn, in radians a second, so that one still sees the way it turns.
constexpr float SHOWN_TURNING = 24.0f;
/// How well a motor pushes backwards, against forwards.
constexpr float BACKWARDS = 0.45f;
/// How fast the water behind an inboard motor passes the rudder, in metres a second.
constexpr float RUDDER_WASH = 4.0f;
/// How much a jet or a propeller foams the water, in one over seconds, how much more for each metre a second that the
/// boat runs, and how far around.
constexpr float FOAMING = 5.0f;
constexpr float FOAMS_WITH_SPEED = 0.12f;
constexpr float FOAM_REACH = 0.55f;
/// How many puffs of spray a second it throws up behind a boat at 1 m/s, up to what speed that grows, how large they
/// are, in metres, and how fast they fly up. The last is the share of the speed of the boat that they keep.
constexpr float SPRAYING = 9.0f;
constexpr float SPRAYS_MOST_AT = 16.0f;
constexpr float PUFF = 0.10f;
constexpr float SPRAYED_UP = 2.6f;
constexpr float SPRAY_DRAGGED = 0.35f;
/// The sideways acceleration, against gravity, of the hardest turn that a fast boat takes, the fastest that it turns,
/// in radians a second, and how much further it is steered for each radian a second that it turns too slowly.
constexpr float MOST_SIDEWAYS = 0.75f;
constexpr float FASTEST_TURN = 1.0f;
constexpr float HELM = 2.5f;
/// How far from the middle oars push, against the half width of the boat, and a paddle, in metres.
constexpr float OARS_OUT = 1.6f;
constexpr float PADDLE_OUT = 0.85f;
/// How hard a crew under sail paddles to get out of a calm, in newtons, and up to what speed, in metres a second.
constexpr float SCULLING = 60.0f;
constexpr float SCULLED_SPEED = 0.6f;
/// How hard it swings the rudder to turn a slow boat, in radians a second squared, and up to what speed.
constexpr float SCULLED_TURN = 0.25f;
constexpr float TURNED_BELOW = 1.8f;
/// How much a fast hull rights itself for each radian that it is off the angle at which it banks, against the most, and
/// how much more for each radian a second that it goes on tilting.
constexpr float BANKING = 2.5f;
constexpr float BANKING_DAMPS = 0.9f;
/// How far a fast boat rears up or dives, as the sine of the angle, before its crew holds against that, and how hard it
/// does, in radians a second squared for each radian.
constexpr float STEEPEST = 0.22f;
constexpr float LEVELLING = 30.0f;
/// The speed in metres a second at which a boat runs straightest by itself, and the share of that which is left at
/// rest.
constexpr float STEADIEST_AT = 9.0f;
constexpr float LEAST_STEADY = 0.35f;
/// How far the middle of each hull of a boat with two is from the middle of it, against its half width.
constexpr float TWIN_HULLS = 0.84f;
/// How far the sails come in at most, in radians from the middle, and how far they swing out.
constexpr float MAIN_CLOSEST = 0.10f;
constexpr float MAIN_WIDEST = 1.40f;
constexpr float JIB_CLOSEST = 0.18f;
constexpr float JIB_WIDEST = 0.75f;
constexpr float BLADE_DRAG = 0.005f;
constexpr float SAIL_STALL = 0.36f;
constexpr float SAIL_DRAG = 0.05f;
/// How far the main sail covers the jib from the wind when that comes from behind.
constexpr float COVERED = 0.75f;
/// How far a boat heels, as the sine of the angle, before the crew leans out all the way, how much a heel that grows by
/// a radian a second adds, and how fast the crew moves, in metres a second.
constexpr float LEANS_OUT_AT = 0.13f;
constexpr float FORESIGHT = 0.5f;
constexpr float CREW_SPEED = 1.8f;
/// How far a boat heels, as the sine of the angle, when its crew begins to let the sails out, and when they are loose.
constexpr float EASES_FROM = 0.22f;
constexpr float EASED_AT = 0.50f;
/// The cosine of the heel at which a boat has capsized, and at which it is up again, and how long it takes the crew to
/// right it, in seconds.
constexpr float CAPSIZED = 0.15f;
constexpr float RIGHTED = 0.6f;
constexpr float LIES_SECONDS = 1.5f;
/// How hard water holds a keel or a rudder at most before it tears off them, against the weight of the boat.
constexpr float MOST_GRIP = 0.9f;
/// How soon a boat stops pitching, in one over seconds, and how large it is around the axis of that and of its turns,
/// against its length.
constexpr float PITCH_CALMING = 3.0f;
constexpr float GYRATION = 0.27f;

/// The lift of a blade that is `slenderness` times as high as wide, in one over radians.
float slopeOf(float slenderness) {
    return 2.0f * PI / (1.0f + 2.0f / std::max(slenderness, 0.1f));
}

std::vector<Water::HullColumn> columnsOf(const BoatMeasures& boat) {
    std::vector<Water::HullColumn> columns;
    columns.reserve(boat.m_patches.size());
    for (const Vehicles::HullPatch& patch : boat.m_patches) {
        columns.push_back(
            {.m_foot = patch.m_middle, .m_normal = patch.m_normal, .m_area = patch.m_area, .m_height = patch.m_height});
    }
    return columns;
}

/// The way that a motor or a rudder which steers to the left by `angle` pushes, in the space of the boat.
Vec3 headingOf(float angle) {
    return {-std::sin(angle), 0.0f, std::cos(angle)};
}

}  // namespace

HullGear::HullGear(Physics::PhysicsWorld& world, Vehicles::Vehicle& vehicle, Water::Lake& lake) :
        m_world(world),
        m_vehicle(vehicle),
        m_lake(lake),
        m_style(boatDrivingOf(vehicle.recipe().m_body)),
        m_hull(columnsOf(vehicle.frame().m_boat), m_style.m_nature),
        m_engine(
            {.m_torque = torqueOf(vehicle.recipe()),
             .m_maxRpm = drivingOf(vehicle.recipe().m_body).m_maxRpm,
             .m_power = powerOf(vehicle.recipe()),
             .m_topSpeed = limiterOf(vehicle.recipe())}),
        m_strokes(vehicle.rig().m_stroke),
        m_main(MAIN_CLOSEST, MAIN_WIDEST),
        m_jib(JIB_CLOSEST, JIB_WIDEST),
        m_power(powerOf(vehicle.recipe())),
        m_drag(dragOf(vehicle.recipe(), vehicle.frame())),
        m_limiter(limiterOf(vehicle.recipe())),
        m_fastestBackwards(fastestBackwardsOf(vehicle.recipe())),
        m_idleRpm(drivingOf(vehicle.recipe().m_body).m_idleRpm),
        m_maxRpm(drivingOf(vehicle.recipe().m_body).m_maxRpm),
        m_rpm(m_idleRpm) {
}

std::unique_ptr<HullGear> HullGear::create(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    const std::optional<Physics::Shape> chassis = chassisOf(vehicle.frame());
    if (settings.m_lake == nullptr || !chassis.has_value()) {
        return nullptr;
    }
    const std::optional<BodyId> body = world.createBody(
        {.m_shape = *chassis,
         .m_position = place.translation,
         .m_rotation = place.rotation,
         .m_mass = massOf(vehicle.recipe()),
         .m_friction = HULL_FRICTION,
         .m_restitution = HULL_BOUNCE,
         .m_linearDamping = 0.0f,
         .m_layer = settings.m_layer,
         .m_allowSleeping = false,
         .m_continuous = true});
    if (!body.has_value()) {
        return nullptr;
    }
    std::unique_ptr<HullGear> gear(new HullGear(world, vehicle, *settings.m_lake));
    gear->m_body = *body;
    const float radius = GYRATION * (vehicle.frame().m_nose - vehicle.frame().m_tail);
    gear->m_inertia = world.mass(*body).value_or(0.0f) * radius * radius;
    return gear;
}

HullGear::~HullGear() {
    m_world.destroyBody(m_body);
}

BodyId HullGear::body() const noexcept {
    return m_body;
}

/// How much of what is at `point` in the world is under water, from 0 to 1.
float HullGear::wetness(const Vec3& point) const {
    return std::clamp((m_lake.at(point.x, point.z).m_height - point.y) / DEEP_ENOUGH, 0.0f, 1.0f);
}

/// Pushes the boat at `at` along `way`, both in its space, with `power` watts, negative ones the other way.
void HullGear::push(const BodyMotion& motion, const Vec3& at, const Vec3& way, float power) {
    const Vec3 along = motion.along(way) * std::copysign(1.0f, power);
    const Vec3 point = motion.at(at);
    const float speed = std::max(dot(motion.velocityAt(point), along), 0.0f);
    m_world.addForceAt(m_body, along * (std::abs(power) * m_style.m_efficiency / (speed + m_style.m_wash)), point);
}

/// Has the motor push the boat with the throttle at `throttle` for `seconds`.
void HullGear::motor(const BodyMotion& motion, float throttle, float seconds) {
    const BoatMeasures& boat = m_vehicle.frame().m_boat;
    const float opened = std::min(std::abs(throttle), 1.0f);
    m_vehicle.wearEngine(m_engine.run(seconds, m_vehicle.damage().engineDamage(), opened));
    m_gear = throttle > 0.0f ? 1 : (throttle < 0.0f ? -1 : 0);
    const Vec3 intake{boat.m_push.x, std::min(boat.m_push.y, m_vehicle.frame().m_bottom), boat.m_push.z};
    const float wet = wetness(motion.at(intake));
    const float ahead = speed();
    const float loaded = std::lerp(AT_REST, 1.0f, std::clamp(std::abs(ahead) / m_limiter, 0.0f, 1.0f));
    const float turning = std::lerp(1.0f, loaded, wet) * opened * m_engine.condition().m_power;
    const float idle = m_engine.condition().m_power > 0.0f ? m_idleRpm : 0.0f;
    m_rpm += (idle + (m_maxRpm - m_idleRpm) * turning - m_rpm) * (1.0f - std::exp(-REVVING * seconds));
    m_propeller = 0.0f;
    const bool isTooFast = throttle < 0.0f && -ahead > m_fastestBackwards;
    if (m_gear == 0 || isTooFast || wet <= 0.0f) {
        return;
    }
    const float turned = m_rpm * PI / 30.0f;
    m_propeller = static_cast<float>(m_gear) * std::min(turned / REDUCTION, SHOWN_TURNING) * seconds;
    const float power = m_engine.throttle(opened, m_rpm, std::abs(ahead)) * m_engine.torqueAt(m_rpm) * turned;
    const float share = m_gear > 0 ? 1.0f : BACKWARDS;
    const bool isInboard = boat.m_rudder.m_area > 0.0f;
    push(motion, boat.m_push, headingOf(isInboard ? 0.0f : m_steer), static_cast<float>(m_gear) * share * wet * power);
    const Vec3 astern = motion.at(boat.m_push) - motion.along(AHEAD) * FOAM_REACH;
    const float running = std::abs(ahead);
    m_lake.wakes().push(
        astern, FOAM_REACH, 0.0f, FOAMING * (1.0f + FOAMS_WITH_SPEED * running) * opened * wet * seconds);
    const Vec3 thrown{astern.x, m_lake.at(astern.x, astern.z).m_height, astern.z};
    const float sprayed = SPRAYING * std::clamp(ahead, 0.0f, SPRAYS_MOST_AT) * opened * wet * seconds;
    m_lake.spray().toss(thrown, motion.m_velocity * SPRAY_DRAGGED + UP * (SPRAYED_UP * opened), PUFF, sprayed);
}

/// Has the crew row or paddle for `seconds`: harder on the one side than on the other to steer.
void HullGear::row(const BodyMotion& motion, const Controls& controls, float seconds) {
    const BoatMeasures& boat = m_vehicle.frame().m_boat;
    const float steer = std::clamp(controls.m_steer, -1.0f, 1.0f);
    m_strokes.advance(controls.m_throttle - steer, controls.m_throttle + steer, seconds);
    const bool isPaddled = m_vehicle.rig().m_stroke == StrokeKind::PADDLED;
    const float out = isPaddled ? PADDLE_OUT : OARS_OUT * m_vehicle.frame().m_halfWidth;
    for (std::size_t side = 0; side < 2; ++side) {
        const Vec3 at = boat.m_push + LEFT * (side == 0 ? out : -out);
        const float effort = m_strokes.pushes()[side];
        if (effort != 0.0f && wetness(motion.at(at) - Vec3{0.0f, DEEP_ENOUGH, 0.0f}) > 0.0f) {
            push(motion, at, AHEAD, 0.5f * effort * m_power);
        }
    }
}

/// Has the wind press on a sail that turns around the mast at `pivot` ahead of the middle, hauled in by `hauled`.
void HullGear::drawSail(
    const BodyMotion& motion,
    const BladeMeasures& blade,
    SailTrim& trim,
    float pivot,
    float hauled,
    float seconds) {
    if (blade.m_area <= 0.0f) {
        return;
    }
    const Vec3 wind = m_lake.wind() - motion.velocityAt(motion.at(blade.m_middle));
    const Vec3 flow = rotate(conjugate(motion.m_place.rotation), wind);
    trim.advance(flow, hauled, seconds);
    const float sine = std::sin(trim.angle());
    const float cosine = std::cos(trim.angle());
    const float back = pivot - blade.m_middle.z;
    const Vec3 middle{back * sine, blade.m_middle.y, pivot - back * cosine};
    const Foil foil{
        .m_area = blade.m_area, .m_slope = slopeOf(blade.m_slenderness), .m_stall = SAIL_STALL, .m_drag = SAIL_DRAG};
    const Vec3 along = motion.along({-sine, 0.0f, cosine});
    const Vec3 across = motion.along({cosine, 0.0f, sine});
    const float fullness = std::min(std::abs(trim.fill()), 1.0f);
    const bool isCovered = &trim == &m_jib && flow.z > 0.0f;
    const float share = isCovered ? 1.0f - COVERED * flow.z / std::max(length(flow), flow.z) : 1.0f;
    m_world.addForceAt(
        m_body, foilForce(foil, wind, along, across, Water::AIR_DENSITY) * (fullness * share), motion.at(middle));
}

/// Has the wind drive the boat while the throttle is open, and the crew paddle in a calm.
void HullGear::sail(const BodyMotion& motion, const Controls& controls, float seconds) {
    const BoatMeasures& boat = m_vehicle.frame().m_boat;
    const float throttle = std::clamp(controls.m_throttle, -1.0f, 1.0f);
    const float heel = std::abs(motion.along(LEFT).y);
    const float eased = std::clamp((heel - EASES_FROM) / (EASED_AT - EASES_FROM), 0.0f, 1.0f);
    const float hauled = std::max(throttle, 0.0f) * (1.0f - eased);
    const float mast = boat.m_mastFoot.z;
    drawSail(motion, boat.m_mainSail, m_main, mast, hauled, seconds);
    drawSail(motion, boat.m_jib, m_jib, 2.0f * boat.m_jib.m_middle.z - mast, hauled, seconds);
    const float ahead = speed();
    const float lacks = std::clamp(1.0f - ahead * std::copysign(1.0f, throttle) / SCULLED_SPEED, 0.0f, 1.0f);
    m_world.addForce(m_body, motion.along(AHEAD) * (SCULLING * throttle * lacks));
    const float slow = 1.0f - std::clamp(std::abs(ahead) / TURNED_BELOW, 0.0f, 1.0f);
    m_world.addTorque(m_body, UP * (controls.m_steer * slow * SCULLED_TURN * m_inertia));
}

/// Has the water flow past the keel and past what steers the boat.
void HullGear::steer(const BodyMotion& motion) {
    const BoatMeasures& boat = m_vehicle.frame().m_boat;
    const float most = MOST_GRIP * GRAVITY * m_world.mass(m_body).value_or(0.0f);
    const auto press = [&](const BladeMeasures& blade, float angle, float wash) {
        const Vec3 point = motion.at(blade.m_middle);
        const float wet = blade.m_area > 0.0f ? wetness(point) : 0.0f;
        if (wet <= 0.0f) {
            return;
        }
        const Foil foil{.m_area = blade.m_area * wet, .m_slope = slopeOf(blade.m_slenderness), .m_drag = BLADE_DRAG};
        const Vec3 along = motion.along(headingOf(angle));
        const Vec3 across = motion.along({std::cos(angle), 0.0f, std::sin(angle)});
        const Vec3 flow = motion.velocityAt(point) * -1.0f - motion.along(AHEAD) * wash;
        const Vec3 force = foilForce(foil, flow, along, across, WATER_DENSITY);
        m_world.addForceAt(m_body, force * std::min(most / std::max(length(force), 1.0f), 1.0f), point);
    };
    const float wash = m_gear > 0 ? RUDDER_WASH : 0.0f;
    if (m_vehicle.recipe().m_body == BodyStyle::CATAMARAN) {
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 aside = LEFT * (side * TWIN_HULLS * m_vehicle.frame().m_halfWidth);
            for (const auto& [blade, angle] : {std::pair(boat.m_keel, 0.0f), std::pair(boat.m_rudder, m_steer)}) {
                press({blade.m_middle + aside, 0.5f * blade.m_area, blade.m_slenderness}, angle, 0.0f);
            }
        }
    } else {
        press(boat.m_keel, 0.0f, 0.0f);
        press(boat.m_rudder, m_steer, wash);
    }
    press({.m_middle = boat.m_push, .m_area = m_style.m_skeg, .m_slenderness = 1.5f}, m_steer, 0.0f);
}

/// Has the crew move to the side that keeps the boat upright, and a fast boat bank into its turns.
void HullGear::balance(const BodyMotion& motion, float seconds) {
    const float reach = std::max(m_vehicle.frame().m_boat.m_hiking, m_style.m_lean);
    const float heel = motion.along(LEFT).y;
    const float growing = dot(motion.m_spin, motion.along(AHEAD));
    const float wanted = reach * std::clamp((heel + FORESIGHT * growing) / LEANS_OUT_AT, -1.0f, 1.0f);
    m_crew += std::clamp(wanted - m_crew, -CREW_SPEED * seconds, CREW_SPEED * seconds);
    const Vec3 weight{0.0f, -m_style.m_crew * GRAVITY, 0.0f};
    m_world.addTorque(m_body, cross(motion.along(LEFT * m_crew), weight));
    const float fast = std::clamp(speed() / STEADIEST_AT, 0.0f, 1.0f);
    const float sideways = speed() * dot(motion.m_spin, UP) / (MOST_SIDEWAYS * GRAVITY);
    const float tilted = heel + m_style.m_banks * std::clamp(sideways, -1.0f, 1.0f);
    const float holds = m_style.m_banks > 0.0f ? fast * m_vehicle.frame().m_halfWidth : 0.0f;
    const float aside = holds * std::clamp(BANKING * tilted + BANKING_DAMPS * growing, -1.0f, 1.0f);
    const float back = fast * m_style.m_trims;
    const float reared = motion.along(AHEAD).y;
    const float beyond = holds > 0.0f ? reared - std::clamp(reared, -STEEPEST, STEEPEST) : 0.0f;
    m_world.addTorque(m_body, motion.along(LEFT) * (LEVELLING * m_inertia * beyond));
    const Vec3 load{0.0f, -m_world.mass(m_body).value_or(0.0f) * GRAVITY, 0.0f};
    m_world.addTorque(m_body, cross(motion.along(LEFT * aside - AHEAD * back), load));
}

/// Has the air hold the boat back, or drive it off, and the water slow its turning and its pitching.
void HullGear::resist(const BodyMotion& motion) {
    const Vec3 wind = m_lake.wind() - motion.m_velocity;
    m_world.addForce(m_body, wind * (m_drag * length(wind)));
    const Vehicles::VehicleFrame& frame = m_vehicle.frame();
    const float inertia = m_inertia * wetness(motion.at({0.0f, frame.m_bottom, 0.0f}));
    const float fast = std::clamp(std::abs(speed()) / STEADIEST_AT, LEAST_STEADY, 1.0f);
    const Vec3 up = motion.along(UP);
    const Vec3 left = motion.along(LEFT);
    m_world.addTorque(
        m_body,
        up * (-m_style.m_steadies * fast * inertia * dot(motion.m_spin, up)) -
            left * (PITCH_CALMING * m_inertia * dot(motion.m_spin, left)));
}

/// How far to steer, in radians, for a turn as hard as `wanted`, from -1 for right to 1 for left. Whoever steers a fast
/// boat holds it to the curve that it takes without skidding.
float HullGear::helm(const BodyMotion& motion, float wanted) const {
    const float ahead = speed();
    const float widest = m_style.m_widestSteer;
    if (m_style.m_banks <= 0.0f) {
        return wanted * widest;
    }
    const float fast = std::clamp(ahead / STEADIEST_AT, 0.0f, 1.0f);
    const float most = std::min(MOST_SIDEWAYS * GRAVITY / std::max(std::abs(ahead), 1.0f), FASTEST_TURN);
    const float missing = wanted * most - fast * dot(motion.m_spin, UP);
    return std::clamp(HELM * missing + wanted * most, -widest, widest);
}

void HullGear::drive(const Controls& controls, float seconds) {
    const BodyMotion motion = BodyMotion::of(m_world, m_body);
    std::ignore = m_hull.push(m_world, m_body, m_lake);
    const float step = STEER_RATE * m_style.m_widestSteer * seconds;
    m_steer += std::clamp(helm(motion, std::clamp(controls.m_steer, -1.0f, 1.0f)) - m_steer, -step, step);
    resist(motion);
    if (m_isDown) {
        m_gear = 0;
        m_rpm = m_idleRpm;
        m_strokes.advance(0.0f, 0.0f, seconds);
        return;
    }
    steer(motion);
    balance(motion, seconds);
    const BodyStyle style = m_vehicle.recipe().m_body;
    if (Vehicles::isSailed(style)) {
        sail(motion, controls, seconds);
    } else if (Vehicles::isRowed(style)) {
        row(motion, controls, seconds);
    } else {
        motor(motion, std::clamp(controls.m_throttle, -1.0f, 1.0f), seconds);
    }
}

void HullGear::read(Vehicles::VehiclePlace& place, std::span<const Crash> /*crashes*/, float seconds) {
    place.m_body = m_world.transform(m_body).value_or(place.m_body);
    place.m_boat = {
        .m_steer = m_steer,
        .m_propeller = place.m_boat.m_propeller + m_propeller,
        .m_boom = m_main.angle(),
        .m_jib = m_jib.angle(),
        .m_mainFill = m_main.fill(),
        .m_jibFill = m_jib.fill(),
        .m_oars = m_strokes.oars()};
    m_hull.stir(m_world, m_body, m_lake, seconds);
    const float upright = rotate(place.m_body.rotation, UP).y;
    m_downSeconds = m_isDown ? m_downSeconds + seconds : 0.0f;
    m_isDown = upright < (m_isDown ? RIGHTED : CAPSIZED);
}

bool HullGear::isDown() const {
    return m_isDown;
}

std::optional<Transform> HullGear::uprightPlace(const Transform& body) const {
    if (m_downSeconds < LIES_SECONDS) {
        return std::nullopt;
    }
    const Vec3 ahead = rotate(body.rotation, AHEAD);
    const Vec3& at = body.translation;
    return Transform{
        .translation = {at.x, m_lake.at(at.x, at.z).m_height, at.z},
        .rotation = Quat::fromAxisAngle(UP, std::atan2(ahead.x, ahead.z))};
}

void HullGear::stand(const Transform& place) {
    std::ignore = m_world.setTransform(m_body, place.translation, place.rotation);
    std::ignore = m_world.setLinearVelocity(m_body, {});
    std::ignore = m_world.setAngularVelocity(m_body, {});
    m_isDown = false;
    m_downSeconds = 0.0f;
    m_steer = 0.0f;
    m_crew = 0.0f;
    m_rpm = m_idleRpm;
}

void HullGear::repair() {
    m_engine.repair();
}

float HullGear::speed() const {
    const BodyMotion motion = BodyMotion::of(m_world, m_body);
    return dot(motion.m_velocity, motion.along(AHEAD));
}

float HullGear::engineRpm() const {
    return m_rpm;
}

int HullGear::gear() const {
    return m_gear;
}

const EngineCondition& HullGear::engine() const noexcept {
    return m_engine.condition();
}

}  // namespace MakersDozen::Driving
