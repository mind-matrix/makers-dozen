#include "FlightGear.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <tuple>
#include <utility>
#include <vector>

#include "Afloat.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Water/Foil.h"
#include "StyleDriving.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::BodyId;
using Vehicles::AircraftMeasures;
using Vehicles::Part;
using Water::AIR_DENSITY;
using Water::BodyMotion;

namespace {

constexpr float GRAVITY = 9.81f;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float SKIN_FRICTION = 0.35f;
constexpr float SKIN_BOUNCE = 0.05f;
/// How far down an aircraft looks for the ground, in metres.
constexpr float LOOKS_DOWN = 4000.0f;
/// How quickly the pilot opens and closes the throttle, in full ways a second.
constexpr float LEVER_RATE = 0.55f;
/// How quickly rudders and flaps move, and how quickly an undercarriage folds, in one over seconds.
constexpr float FLAPS_RATE = 0.45f;
constexpr float RUDDER_RATE = 6.0f;
constexpr float FOLD_RATE = 0.40f;
/// How much more the undercarriage and the flaps hold it back, against the aircraft without them.
constexpr float GEAR_DRAG = 0.5f;
constexpr float FLAPS_DRAG = 0.6f;
constexpr float AIR_BRAKE = 2.5f;
/// How quickly the pilot comes to the climb that is wanted, in one over seconds.
constexpr float CLIMB_RATE = 0.9f;
/// How much of its weight a wing at least seems to carry where that decides how far the aircraft banks.
constexpr float LEAST_UPRIGHT = 0.3f;
/// The least angle that the pilot has the wings meet the air at, in radians.
constexpr float LEAST_ANGLE = -0.12f;
/// The share of the most lift that the pilot uses.
constexpr float LIFT_USED = 0.92f;
/// How much faster than its slowest an aircraft takes off, comes in with its flaps out and folds its flaps, and the
/// speeds between which it no longer climbs.
constexpr float TAKES_OFF = 1.04f;
constexpr float LIFTS_ITSELF = 1.18f;
constexpr float FLAPS_OUT = 1.25f;
constexpr float FLAPS_IN = 1.65f;
constexpr float CLIMBS_FROM = 1.05f;
constexpr float CLIMBS_FULLY = 1.45f;
/// How high it flies at most above the ground, in metres, and how it levels out there: in one over seconds, and at most
/// in metres a second squared.
constexpr float CEILING = 3000.0f;
constexpr float CEILING_RATE = 0.2f;
constexpr float LEVELS_OUT = 5.0f;
/// From how much below the fastest that its engines drive it they push less, against that speed.
constexpr float HOLDS_BACK = 0.04f;
/// How steeply it dives at most, in radians.
constexpr float DIVES = 0.60f;
/// How high an aircraft climbs by itself after it took off, in metres, and how fast, in metres a second.
constexpr float CLEARS = 15.0f;
constexpr float CLIMBS_OUT = 5.0f;
/// How steeply it sinks at most when it is too slow to hold its height, in radians.
constexpr float GLIDES = 0.11f;
/// The height in metres above which the undercarriage folds and below which it unfolds, and how fast it may be out,
/// against the slowest speed.
constexpr float FOLDS_ABOVE = 45.0f;
constexpr float UNFOLDS_BELOW = 40.0f;
constexpr float GEAR_FASTEST = 2.6f;
/// The most that it turns on the ground, in radians a second, and to the side, against gravity, and how soon it does.
constexpr float FASTEST_TAXI_TURN = 0.55f;
constexpr float MOST_SIDEWAYS = 0.30f;
constexpr float TAXI_AGILITY = 4.0f;
constexpr float WIDEST_STEER = 0.9f;
/// How hard and how fast it is pushed backwards on the ground, in metres a second squared and metres a second, and how
/// much its engines help it to brake, against what they push.
constexpr float BACKING = 0.7f;
constexpr float FASTEST_BACKWARDS = 2.5f;
constexpr float REVERSE = 0.30f;
/// How much harder a pilot pulls to rock a seaplane off the water than in the air.
constexpr float UNSTICKS = 3.0f;
/// How hard water holds a hull from going sideways and from turning, in one over seconds.
constexpr float WATER_HOLDS = 1.1f;
constexpr float WATER_STEERS = 1.8f;
constexpr float PADDLES = 0.35f;
/// How fast a helicopter flies backwards and sideways against its top speed, and how fast it climbs and sinks, in
/// metres a second.
constexpr float BACKWARDS_SHARE = 0.22f;
constexpr float SIDEWAYS_SHARE = 0.18f;
constexpr float RISES = 9.0f;
constexpr float SINKS = 7.0f;
/// How soon it comes to the speed and the climb that are wanted, in one over seconds, and how fast it turns, in radians
/// a second.
constexpr float SPEED_RATE = 0.55f;
constexpr float RISE_RATE = 1.6f;
constexpr float YAW_RATE = 1.1f;
/// How far a helicopter leans at most to fly a curve, against how far it leans to get faster.
constexpr float LEANS_IN_CURVES = 1.6f;
/// How far its nose lags at most behind where its pilot holds it, as the sine of the angle.
constexpr float MOST_LAG = 0.35f;
/// How fast its rotor turns while its engine idles, against full speed.
constexpr float IDLES = 0.30f;
/// From what speed against that at full power blades blur.
constexpr float BLURS_FROM = 0.42f;
/// How much slower blades are shown to turn than they do, so that one sees which way they turn.
constexpr float SHOWN = 0.35f;
/// How many times faster the tail rotor turns than the other.
constexpr float TAIL_ROTOR_RATIO = 5.0f;
/// How hard a helicopter without its tail rotor is turned around, in radians a second squared.
constexpr float UNHELD = 2.2f;
/// The height of its up against the world's at which it lies on its back or its side, how fast it may still move then,
/// how much higher than its roof it is at most, and for how long it lies there before it can be stood up.
constexpr float TIPPED_OVER = 0.35f;
constexpr float LIES_STILL = 3.0f;
constexpr float LIES_LOW = 1.5f;
constexpr float LIES_SECONDS = 1.5f;

float approach(float value, float wanted, float step) {
    return value + std::clamp(wanted - value, -step, step);
}

/// How fast it may climb at `height` metres so as not to come higher than it flies at most, in metres a second.
float climbBelowCeiling(float height) {
    const float room = std::max(CEILING - height, 0.0f);
    return std::min(CEILING_RATE * room, std::sqrt(2.0f * LEVELS_OUT * room));
}

/// `way` without what of it points along `axis`, of length 1; `otherwise` where nothing is left.
Vec3 across(const Vec3& way, const Vec3& axis, const Vec3& otherwise) {
    const Vec3 rest = way - axis * dot(way, axis);
    const float size = length(rest);
    return size > 1.0e-3f ? rest / size : otherwise;
}

/// `vector` as short as `most` at most.
Vec3 limited(const Vec3& vector, float most) {
    const float size = length(vector);
    return size > most ? vector * (most / size) : vector;
}

}  // namespace

FlightGear::FlightGear(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Physics::Shape& chassis,
    const DrivingSettings& settings) :
        m_world(world),
        m_vehicle(vehicle),
        m_lake(settings.m_lake),
        m_style(flightDrivingOf(vehicle.recipe().m_body)),
        m_ground(Physics::ALL_LAYERS & ~(Physics::LayerMask{1} << settings.m_looseLayer)),
        m_legs(vehicle.frame(), chassis.centerOfMass(), massOf(vehicle.recipe()), m_style.m_sag),
        m_engine(
            {.m_torque = torqueOf(vehicle.recipe()),
             .m_maxRpm = drivingOf(vehicle.recipe().m_body).m_maxRpm,
             .m_power = powerOf(vehicle.recipe()),
             .m_topSpeed = limiterOf(vehicle.recipe())}),
        m_wings(vehicle.frame().m_aircraft, mostLiftOf(vehicle.recipe().m_body)),
        m_rudders(chassis.gyrationRadii() * chassis.gyrationRadii() * massOf(vehicle.recipe()), m_style.m_agility),
        m_mass(massOf(vehicle.recipe())),
        m_drag(flightDragOf(vehicle.recipe().m_body)),
        m_topSpeed(topSpeedOf(vehicle.recipe(), vehicle.frame())),
        m_fastest(limiterOf(vehicle.recipe())) {
    if (m_wings.area() > 0.0f) {
        m_slowest = std::sqrt(2.0f * m_mass * GRAVITY / (AIR_DENSITY * m_wings.area() * m_wings.mostWith(1.0f)));
    }
    if (Vehicles::isSeaplane(vehicle.recipe().m_body)) {
        m_hull.emplace(
            columnsOf(vehicle.frame().m_boat),
            Water::HullNature{.m_lift = 0.8f, .m_friction = 0.0010f, .m_waves = 0.09f, .m_waveSpeed = 4.5f});
    }
}

std::unique_ptr<FlightGear> FlightGear::create(
    Physics::PhysicsWorld& world,
    Vehicles::Vehicle& vehicle,
    const Transform& place,
    const DrivingSettings& settings) {
    const std::optional<Physics::Shape> chassis = chassisOf(vehicle.frame());
    if (!chassis.has_value() || (Vehicles::isSeaplane(vehicle.recipe().m_body) && settings.m_lake == nullptr)) {
        return nullptr;
    }
    const std::optional<BodyId> body = world.createBody(
        {.m_shape = *chassis,
         .m_position = place.translation,
         .m_rotation = place.rotation,
         .m_mass = massOf(vehicle.recipe()),
         .m_friction = SKIN_FRICTION,
         .m_restitution = SKIN_BOUNCE,
         .m_linearDamping = 0.0f,
         .m_angularDamping = 0.0f,
         .m_layer = settings.m_layer,
         .m_allowSleeping = false,
         .m_continuous = true});
    if (!body.has_value()) {
        return nullptr;
    }
    std::unique_ptr<FlightGear> gear(new FlightGear(world, vehicle, *chassis, settings));
    gear->m_body = *body;
    return gear;
}

FlightGear::~FlightGear() {
    m_world.destroyBody(m_body);
}

BodyId FlightGear::body() const noexcept {
    return m_body;
}

/// How high its feet, or its floats, are above what is below it.
float FlightGear::heightOf(const BodyMotion& motion) const {
    const std::optional<Physics::RayHit> ground =
        m_world.castRay(motion.m_middle, UP * -LOOKS_DOWN, {.m_layers = m_ground, .m_ignore = m_body});
    float low = ground.has_value() ? ground->m_point.y : motion.m_middle.y - LOOKS_DOWN;
    if (m_lake != nullptr) {
        low = std::max(low, m_lake->at(motion.m_middle.x, motion.m_middle.z).m_height);
    }
    return std::max(motion.m_place.translation.y - low, 0.0f);
}

HeightKeeper::Place FlightGear::placeOf(const BodyMotion& motion) const {
    return {
        .m_height = motion.m_place.translation.y,
        .m_above = m_height,
        .m_climbs = motion.m_velocity.y,
        .m_isLanding = m_fold < 0.5f};
}

float FlightGear::authorityAt(float pressure) const {
    const float slowest = m_slowest;
    const float whole = 0.25f * AIR_DENSITY * slowest * slowest;
    return std::min(pressure / whole, 1.0f) * (m_vehicle.isOff(Part::TAIL) ? 0.05f : 1.0f);
}

/// Has the engines push with the throttle at `throttle`, from 0 to 1, backwards for one below 0.
void FlightGear::push(const BodyMotion& motion, float throttle) {
    const AircraftMeasures& aircraft = m_vehicle.frame().m_aircraft;
    const bool hasTwo = aircraft.m_thrust.x > 0.0f;
    const bool hasLeft = !m_vehicle.isOff(Part::PROPELLER) && !(hasTwo && m_vehicle.isOff(Part::WING_LEFT));
    const bool hasRight = hasTwo && !m_vehicle.isOff(Part::PROPELLER_RIGHT) && !m_vehicle.isOff(Part::WING_RIGHT);
    const float whole = thrustAt(m_vehicle.recipe(), speed()) * throttle;
    const Vec3 ahead = motion.along(AHEAD);
    const float each = hasTwo ? 0.5f * whole : whole;
    if (hasLeft) {
        m_world.addForce(m_body, ahead * each);
    }
    if (hasRight) {
        m_world.addForce(m_body, ahead * each);
    }
    if (hasTwo && hasLeft != hasRight) {
        m_world.addTorque(
            m_body, cross(motion.along(LEFT * (hasLeft ? aircraft.m_thrust.x : -aircraft.m_thrust.x)), ahead * each));
    }
}

/// Steers it on the ground or in the water.
void FlightGear::taxi(const BodyMotion& motion, const Controls& controls, float pressure) {
    const float ahead = speed();
    const float running = std::abs(ahead);
    const float wheels = std::min(m_stands, 1.0f);
    const float water = std::min(m_floats * 3.0f, 1.0f);
    const float most =
        std::min({MOST_SIDEWAYS * GRAVITY / std::max(running, 1.0f), FASTEST_TAXI_TURN, 0.12f * running});
    const float turning = dot(motion.m_spin, UP);
    const float paddled = water * PADDLES * m_spool;
    const float wanted = controls.m_steer * std::copysign(std::max(most, paddled), ahead < -0.3f ? -1.0f : 1.0f);
    const float holds =
        (std::max(wheels * TAXI_AGILITY, water * WATER_STEERS) + 2.0f * authorityAt(pressure) * m_style.m_agility) *
        std::min(running + 4.0f * paddled, 1.0f);
    m_world.addTorque(m_body, UP * (holds * (wanted - turning) * m_rudders.inertia().y));
    m_rudders.level(m_world, m_body, motion, authorityAt(pressure));
    if (water > 0.0f) {
        const Vec3 left = across(motion.along(LEFT), UP, LEFT);
        m_world.addForce(m_body, left * (-WATER_HOLDS * water * m_mass * dot(motion.m_velocity, left)));
    }
    const bool goesBack = controls.m_throttle < 0.0f && m_lever <= 0.0f;
    const float share = std::max(wheels, water);
    if (goesBack && ahead > 1.0f) {
        push(motion, REVERSE * controls.m_throttle * m_engine.condition().m_power);
    } else if (goesBack && ahead > -FASTEST_BACKWARDS) {
        m_world.addForce(m_body, motion.along(AHEAD) * (BACKING * m_mass * controls.m_throttle * share));
    }
}

/// Flies a plane.
void FlightGear::fly(const BodyMotion& motion, const Controls& controls, float seconds) {
    const float speed = length(motion.m_velocity);
    const float pressure = 0.5f * AIR_DENSITY * speed * speed;
    const float slowest = m_slowest;
    const bool isLow = m_stands > 0.0f || m_floats > 0.02f;
    const float ahead = this->speed();
    const bool liftsOff = (controls.m_climb > 0.0f && ahead > TAKES_OFF * slowest) ||
                          (controls.m_climb == 0.0f && m_lever > 0.5f && ahead > LIFTS_ITSELF * slowest);
    const float holds = std::clamp((m_fastest - ahead) / (HOLDS_BACK * m_fastest), 0.0f, 1.0f);
    push(motion, m_spool * m_engine.condition().m_power * holds);
    const Wings::Still still{
        .m_left = !m_vehicle.isOff(Part::WING_LEFT), .m_right = !m_vehicle.isOff(Part::WING_RIGHT)};
    m_wings.push(m_world, m_body, motion, pressure, m_flaps, still);
    const bool slowsDown = controls.m_throttle < 0.0f && m_lever <= 0.0f;
    const float brakes = std::max({controls.m_brake, controls.m_handBrake, slowsDown ? -controls.m_throttle : 0.0f});
    const bool hasLegs = m_vehicle.rig()[Part::GEAR_LEFT].m_isThere;
    const float extra =
        (hasLegs ? GEAR_DRAG * (1.0f - m_fold) : 0.0f) + FLAPS_DRAG * m_flaps + (isLow ? 0.0f : AIR_BRAKE * brakes);
    m_world.addForce(m_body, motion.m_velocity * (-m_drag * (1.0f + extra) * speed));
    if (isLow) {
        taxi(motion, controls, pressure);
        if (!liftsOff) {
            m_rudder = approach(m_rudder, controls.m_steer, RUDDER_RATE * seconds);
            m_rudders.rest(std::max(controls.m_climb, 0.0f));
            return;
        }
    }
    const Vec3 way = speed > 1.0f ? motion.m_velocity / speed : motion.along(AHEAD);
    const float whole = pressure * m_wings.area();
    const float most = whole * m_wings.mostWith(m_flaps);
    const float weight = m_mass * GRAVITY;
    const float load = std::min(m_style.m_mostLoad, LIFT_USED * most / weight);
    const float carries = std::clamp((speed / slowest - CLIMBS_FROM) / (CLIMBS_FULLY - CLIMBS_FROM), 0.0f, 1.0f);
    const float steepest = std::sin(m_style.m_climbs) * speed;
    const float dives = std::sin(std::min(m_style.m_climbs, DIVES)) * speed;
    const bool climbsOut =
        controls.m_climb == 0.0f && m_lever > 0.5f && m_height < CLEARS && ahead > LIFTS_ITSELF * slowest;
    const float climbs = std::min(steepest * carries, climbBelowCeiling(m_height));
    const float asked = climbsOut ? std::min(CLIMBS_OUT / std::max(climbs, CLIMBS_OUT), 1.0f) : controls.m_climb;
    const float climb = m_keeper.climbFor(placeOf(motion), asked, climbs, dives);
    const float lost = isLow ? 0.0f : (1.0f - std::min(3.0f * carries, 1.0f)) * GLIDES * speed;
    const float wanted = std::max(climb - lost, HeightKeeper::floorAt(placeOf(motion)));
    const float upright = std::clamp(
        1.0f + CLIMB_RATE * (wanted - motion.m_velocity.y) / GRAVITY,
        m_style.m_leastLoad,
        std::max(load, m_style.m_leastLoad));
    const float reach = std::max(m_vehicle.frame().m_aircraft.m_halfSpan, 1.0f);
    const float widest = std::min(m_style.m_banks, std::asin(std::clamp((m_height + 0.5f) / reach, 0.0f, 1.0f)));
    const float left = std::sqrt(std::max(load * load - upright * upright, 0.0f));
    const float sideways = std::clamp(controls.m_steer * std::tan(widest) * std::max(upright, 0.3f), -left, left);
    const Vec3 aside = across(cross(UP, way), way, motion.along(LEFT));
    const Vec3 up = across(UP * std::max(upright, LEAST_UPRIGHT) + aside * sideways, way, motion.along(UP));
    const Vec3 lifted = up * (dot(UP * upright + aside * sideways, up) * GRAVITY);
    const float coefficient = pressure > 1.0f ? m_mass * dot(lifted, up) / whole : 0.0f;
    const float angle = std::clamp(m_wings.angleFor(coefficient, m_flaps), LEAST_ANGLE, m_style.m_mostAngle);
    const Vec3 curve = speed > 1.0f ? cross(way, lifted - (UP * dot(UP, up) * GRAVITY)) / speed : Vec3{};
    m_rudders.turn(
        m_world,
        m_body,
        motion,
        {.m_ahead = way * std::cos(angle) + up * std::sin(angle),
         .m_up = up * std::cos(angle) - way * std::sin(angle),
         .m_spin = limited(curve, 1.5f)},
        authorityAt(pressure) * (m_floats > 0.0f ? UNSTICKS : 1.0f));
    m_rudder = approach(m_rudder, 0.4f * controls.m_steer, RUDDER_RATE * seconds);
}

/// Flies a helicopter: its rotor leans the way that it is to go.
void FlightGear::hover(const BodyMotion& motion, const Controls& controls, float seconds) {
    const bool isLow = m_stands > 0.0f;
    const float speed = length(motion.m_velocity);
    m_world.addForce(m_body, motion.m_velocity * (-m_drag * speed));
    const float climb = controls.m_climb != 0.0f ? controls.m_climb
                        : isLow ? std::min(std::abs(controls.m_throttle) + std::abs(controls.m_slide), 0.4f)
                                : 0.0f;
    m_rudder = approach(m_rudder, controls.m_steer, RUDDER_RATE * seconds);
    const bool hasBlades = !m_vehicle.isOff(Part::ROTOR_BLADES);
    if ((isLow && climb <= 0.0f) || !hasBlades) {
        m_heading.reset();
        m_rudders.rest();
        return;
    }
    const float turning = std::clamp((m_spool - IDLES) / (1.0f - IDLES), 0.0f, 1.0f);
    const Vec3 nose = across(motion.along(AHEAD), UP, AHEAD);
    const Vec3 left = cross(UP, nose);
    const float fast = controls.m_throttle * m_topSpeed * (controls.m_throttle < 0.0f ? BACKWARDS_SHARE : 1.0f);
    const Vec3 level{motion.m_velocity.x, 0.0f, motion.m_velocity.z};
    const Vec3 goal = isLow ? Vec3{} : nose * fast + left * (controls.m_slide * SIDEWAYS_SHARE * m_topSpeed);
    const Vec3 held = level * (m_drag * speed / m_mass);
    const float rises = m_keeper.climbFor(placeOf(motion), climb, std::min(RISES, climbBelowCeiling(m_height)), SINKS);
    const float upwards =
        std::clamp(GRAVITY + RISE_RATE * (rises - motion.m_velocity.y), 0.35f * GRAVITY, 1.6f * GRAVITY);
    const float curve = GRAVITY * std::tan(LEANS_IN_CURVES * m_style.m_banks);
    const float yaw = controls.m_steer * std::min(YAW_RATE, curve / std::max(length(level), 1.0f));
    const Vec3 along =
        limited((goal - level) * SPEED_RATE + held, upwards * std::tan(m_style.m_banks)) + cross(UP * yaw, level);
    const Vec3 pull = along + UP * upwards;
    const Vec3 up = normalize(pull);
    const float most = thrustAt(m_vehicle.recipe(), 0.0f) * m_engine.condition().m_power * turning * turning;
    const float gives = std::max(most, m_engine.condition().m_power > 0.0f ? 0.0f : 0.75f * m_mass * GRAVITY * turning);
    m_world.addForce(m_body, motion.along(UP) * std::min(m_mass * length(pull), gives));
    const bool isHeld = !m_vehicle.isOff(Part::TAIL_ROTOR) && !m_vehicle.isOff(Part::TAIL);
    const Vec3 spin = UP * (isHeld ? yaw : dot(motion.m_spin, UP));
    const Vec3 heldNose = m_heading.value_or(nose);
    const bool lags = std::abs(dot(cross(nose, heldNose), UP)) > MOST_LAG || dot(nose, heldNose) < 0.0f;
    m_heading = isHeld && !lags ? normalize(heldNose + cross(UP, heldNose) * (yaw * seconds)) : nose;
    const Vec3 ahead = across(*m_heading, up, nose);
    m_rudders.turn(m_world, m_body, motion, {.m_ahead = ahead, .m_up = up, .m_spin = spin}, turning);
    if (!isHeld) {
        m_world.addTorque(m_body, UP * (UNHELD * turning * m_rudders.inertia().y));
    }
}

/// Moves the throttle, the flaps and the undercarriage as the pilot has them now.
void FlightGear::configure(const BodyMotion& motion, const Controls& controls, float seconds) {
    const bool isHelicopter = Vehicles::isHelicopter(m_vehicle.recipe().m_body);
    const float throttle = std::clamp(controls.m_throttle, -1.0f, 1.0f);
    m_vehicle.wearEngine(m_engine.run(seconds, m_vehicle.damage().engineDamage(), m_spool));
    const bool runs = m_engine.condition().m_power > 0.0f;
    float wanted = 0.0f;
    if (isHelicopter) {
        const bool isUsed = controls.m_climb > 0.0f || throttle != 0.0f || controls.m_slide != 0.0f || m_stands <= 0.0f;
        wanted = isUsed ? 1.0f : IDLES;
        m_lever = wanted;
    } else {
        m_lever = std::clamp(m_lever + throttle * LEVER_RATE * seconds, 0.0f, 1.0f);
        wanted = m_lever;
    }
    m_spool += ((runs ? wanted : 0.0f) - m_spool) * (1.0f - std::exp(-m_style.m_spooling * seconds));
    const float speed = length(motion.m_velocity);
    const float slowest = m_slowest;
    const bool isMoving = m_lever > 0.0f || speed > 0.5f * slowest;
    const float out = isMoving && !isHelicopter
                          ? std::clamp((FLAPS_IN * slowest - speed) / ((FLAPS_IN - FLAPS_OUT) * slowest), 0.0f, 1.0f)
                          : 0.0f;
    m_flaps = approach(m_flaps, out, FLAPS_RATE * seconds);
    if (m_vehicle.rig()[Part::GEAR_LEFT].m_isThere) {
        const bool folds = m_height > (m_fold > 0.0f ? UNFOLDS_BELOW : FOLDS_ABOVE) || speed > GEAR_FASTEST * slowest;
        const bool stays = m_stands > 0.0f;
        m_fold = approach(m_fold, folds && !stays ? 1.0f : 0.0f, FOLD_RATE * seconds);
    }
}

void FlightGear::drive(const Controls& controls, float seconds) {
    const BodyMotion motion = BodyMotion::of(m_world, m_body);
    m_height = heightOf(motion);
    configure(motion, controls, seconds);
    const float steer = std::clamp(controls.m_steer, -1.0f, 1.0f);
    m_steer = approach(m_steer, steer * WIDEST_STEER / (1.0f + 0.12f * std::abs(speed())), seconds);
    const bool isIdle = m_lever <= 0.0f || Vehicles::isHelicopter(m_vehicle.recipe().m_body);
    const bool isParked = isIdle && controls.m_throttle == 0.0f;
    const bool stops = controls.m_throttle < 0.0f && m_lever <= 0.0f && speed() > 1.0f;
    const float brake =
        std::max({controls.m_brake, controls.m_handBrake, stops ? 1.0f : 0.0f, isParked ? 0.35f : 0.0f});
    m_stands = m_fold < 0.3f ? m_legs.push(m_world, m_body, motion, {m_steer, brake}, m_ground, seconds) : 0.0f;
    m_floats = m_hull.has_value() ? m_hull->push(m_world, m_body, *m_lake).m_share : 0.0f;
    m_gear = m_lever > 0.0f ? 1 : (controls.m_throttle < 0.0f && speed() < 0.5f ? -1 : 0);
    if (m_isDown) {
        m_lever = 0.0f;
        return;
    }
    Controls held = controls;
    held.m_steer = steer;
    held.m_climb = std::clamp(controls.m_climb, -1.0f, 1.0f);
    held.m_throttle = std::clamp(controls.m_throttle, -1.0f, 1.0f);
    held.m_slide = std::clamp(controls.m_slide, -1.0f, 1.0f);
    if (Vehicles::isHelicopter(m_vehicle.recipe().m_body)) {
        hover(motion, held, seconds);
    } else {
        fly(motion, held, seconds);
    }
}

void FlightGear::read(Vehicles::VehiclePlace& place, std::span<const Crash> /*crashes*/, float seconds) {
    place.m_body = m_world.transform(m_body).value_or(place.m_body);
    const Vehicles::VehicleFrame& frame = m_vehicle.frame();
    const float ahead = speed();
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        const float rolled = m_stands > 0.0f ? ahead * seconds / frame.m_axles[axle].m_wheelRadius : 0.0f;
        for (const bool isLeft : {true, false}) {
            Vehicles::WheelPlace& wheel = place.m_wheels[Vehicles::wheelIndex(axle, isLeft)];
            wheel.m_roll += rolled;
            wheel.m_steer = frame.m_axles[axle].m_steers ? m_steer : 0.0f;
        }
    }
    Vehicles::AircraftPlace& own = place.m_aircraft;
    const bool isFast = m_spool > BLURS_FROM;
    const float turned = m_spool * m_style.m_turning * (isFast ? SHOWN : 1.0f) * seconds;
    own.m_rotor = {.m_turned = own.m_rotor.m_turned + turned, .m_isFast = isFast};
    own.m_tailRotor = {.m_turned = own.m_tailRotor.m_turned + TAIL_ROTOR_RATIO * turned, .m_isFast = isFast};
    for (Vehicles::SpinPlace& propeller : own.m_propellers) {
        propeller = {.m_turned = propeller.m_turned + turned, .m_isFast = isFast};
    }
    own.m_lean = std::clamp(-0.25f * m_rudders.elevators(), -0.1f, 0.1f);
    own.m_leanLeft = std::clamp(0.25f * m_rudders.ailerons(), -0.1f, 0.1f);
    own.m_ailerons = m_rudders.ailerons();
    own.m_elevators = m_rudders.elevators();
    own.m_rudder = m_rudder;
    own.m_flaps = m_flaps;
    own.m_fold = m_fold;
    if (m_hull.has_value()) {
        m_hull->stir(m_world, m_body, *m_lake, seconds);
    }
    const bool isTipped = rotate(place.m_body.rotation, UP).y < TIPPED_OVER;
    m_isDown = isTipped && m_height < m_vehicle.frame().m_roofHeight + LIES_LOW &&
               (m_isDown || length(m_world.linearVelocity(m_body).value_or(Vec3{})) < LIES_STILL);
    m_downSeconds = m_isDown ? m_downSeconds + seconds : 0.0f;
}

bool FlightGear::isDown() const {
    return m_isDown;
}

std::optional<Transform> FlightGear::uprightPlace(const Transform& body) const {
    if (m_downSeconds < LIES_SECONDS) {
        return std::nullopt;
    }
    const Vec3 ahead = rotate(body.rotation, AHEAD);
    const Vec3& at = body.translation;
    return Transform{
        .translation = {at.x, at.y - m_height, at.z},
        .rotation = Quat::fromAxisAngle(UP, std::atan2(ahead.x, ahead.z))};
}

void FlightGear::stand(const Transform& place) {
    std::ignore = m_world.setTransform(m_body, place.translation, place.rotation);
    std::ignore = m_world.setLinearVelocity(m_body, {});
    std::ignore = m_world.setAngularVelocity(m_body, {});
    m_lever = 0.0f;
    m_spool = 0.0f;
    m_flaps = 0.0f;
    m_fold = 0.0f;
    m_steer = 0.0f;
    m_rudder = 0.0f;
    m_rudders.rest();
    m_keeper.reset();
    m_heading.reset();
    m_isDown = false;
    m_downSeconds = 0.0f;
}

void FlightGear::launch(const Vec3& velocity) {
    std::ignore = m_world.setLinearVelocity(m_body, velocity);
    m_spool = Vehicles::isHelicopter(m_vehicle.recipe().m_body) ? 1.0f : 0.0f;
}

void FlightGear::repair() {
    m_engine.repair();
}

float FlightGear::speed() const {
    const BodyMotion motion = BodyMotion::of(m_world, m_body);
    return dot(motion.m_velocity, motion.along(AHEAD));
}

float FlightGear::height() const {
    return m_height;
}

float FlightGear::throttle() const {
    return m_lever;
}

float FlightGear::engineRpm() const {
    const StyleDriving& style = drivingOf(m_vehicle.recipe().m_body);
    return m_engine.condition().m_power > 0.0f ? std::lerp(style.m_idleRpm, style.m_maxRpm, m_spool) : 0.0f;
}

int FlightGear::gear() const {
    return m_gear;
}

const EngineCondition& FlightGear::engine() const noexcept {
    return m_engine.condition();
}

}  // namespace MakersDozen::Driving
