#include "MakersDozen/Driving/DrivingSetup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <vector>

#include "AircraftSections.h"
#include "BoatDriving.h"
#include "CycleSections.h"
#include "FlightDriving.h"
#include "HullSections.h"
#include "Junk/Core/Vec3.h"
#include "StyleDriving.h"

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Physics::Shape;
using Vehicles::RearKind;
using Vehicles::VehicleFrame;
using Vehicles::VehicleRecipe;

namespace {

constexpr float GRAVITY = 9.81f;
constexpr float AIR_DENSITY = 1.2f;
constexpr float WATTS = 1000.0f;
constexpr float KILOMETRES_AN_HOUR = 3.6f;
/// How many times the top speed is brought closer to where the engine and the air are even.
constexpr int ROOT_STEPS = 6;
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// The share of the box around a vehicle that it fills, seen from the front.
constexpr float FRONT_SHARE = 0.85f;
/// How much heavier the longest, the widest and the highest vehicle of a style are than its usual one.
constexpr float MASS_PER_LENGTH = 0.10f;
constexpr float MASS_PER_WIDTH = 0.06f;
constexpr float MASS_PER_HEIGHT = 0.05f;
/// How many times stronger the strongest engine of a style is than its usual one.
constexpr float MOST_POWER = 2.0f;
/// The same for an aircraft, which has to leave the ground with the weakest one.
constexpr float MOST_FLIGHT_POWER = 1.25f;
/// How many times faster the fastest vehicle of a style may go than its usual one.
constexpr float MOST_SPEED = 1.4f;
/// How much the tyres hold back, against the weight on them.
constexpr float ROLLING = 0.012f;
constexpr float MOST_GRIP = 1.25f;
constexpr float STIFFEST = 1.5f;
constexpr float SHORTEST_SPRING = 0.10f;
constexpr float SPRING_DAMPING = 0.55f;
/// What a wheel weighs for each cubic metre that it fills, in kilograms.
constexpr float WHEEL_DENSITY = 270.0f;
constexpr float WIDEST_STEER = 0.60f;
/// How much of its speed an engine loses in a second by itself.
constexpr float ENGINE_DAMPING = 0.3f;
constexpr float HAND_BRAKING = 2.4f;
/// How high the centre of mass is, against the roof, or against the saddle of a cycle on two wheels and on four, whose
/// rider leans into its turns, and how far ahead of the middle, against the wheelbase.
constexpr float MASS_HEIGHT = 0.34f;
constexpr float CYCLE_MASS_HEIGHT = 0.64f;
constexpr float QUAD_MASS_HEIGHT = 0.40f;
constexpr float MASS_FORWARD = 0.03f;
/// The powers to which a boat gets faster with its push, for a rowed one and for the others, and slower with its load.
constexpr float ROWED_GAINS = 0.33f;
constexpr float DRIVEN_GAINS = 0.46f;
constexpr float LOAD_SLOWS = 0.2f;
/// How far the chassis stays inside the body.
constexpr float INSET = 0.02f;
/// How much a stabiliser holds against the weight on its axle, for each metre of difference between its wheels.
constexpr float ANTI_ROLL = 1.6f;

/// The radius in metres of the wheels that `StyleDriving::m_differential` is for.
constexpr float USUAL_RADIUS = 0.33f;
/// The least that an engine may turn in reverse, against how fast it idles.
constexpr float ABOVE_IDLE = 1.15f;
/// Where the gearbox shifts up and down, against the highest engine speed.
constexpr float SHIFT_UP = 0.80f;
constexpr float SHIFT_DOWN = 0.42f;

/// How many times stronger the engine of `recipe` is than the usual one of its style.
float strengthOf(const VehicleRecipe& recipe) {
    return std::pow(Vehicles::isAircraft(recipe.m_body) ? MOST_FLIGHT_POWER : MOST_POWER, recipe.m_power);
}

float gripOf(const VehicleRecipe& recipe) {
    constexpr std::array<float, static_cast<std::size_t>(Vehicles::Tread::COUNT)> TREADS{1.0f, 1.12f, 0.92f};
    return drivingOf(recipe.m_body).m_grip * TREADS[static_cast<std::size_t>(recipe.m_tread)] *
           std::pow(MOST_GRIP, recipe.m_grip);
}

/// The corners of a slice across the vehicle at `along`, from `low` to `high` and `half` to each side.
void addSlice(std::vector<Vec3>& corners, float along, float low, float high, float half) {
    for (const float side : {-1.0f, 1.0f}) {
        corners.push_back({side * half, low, along});
        corners.push_back({side * half, high, along});
    }
}

/// The body below the windows between `from` and `to`, along the vehicle.
std::optional<Shape> bodySection(const VehicleFrame& frame, float from, float to) {
    std::vector<Vec3> corners;
    for (const float share : {0.0f, 0.5f, 1.0f}) {
        const float along = from + (to - from) * share;
        const float end = std::min(frame.m_nose - along, along - frame.m_hullTail);
        const float narrow = 0.16f * std::clamp(1.0f - end / 0.45f, 0.0f, 1.0f);
        addSlice(
            corners,
            along,
            frame.m_sill,
            frame.m_waist.at(along) - INSET,
            frame.halfWidthAt(along) * (1.0f - narrow) - INSET);
    }
    return Shape::convexHull(corners);
}

std::optional<Shape> cabinSection(const VehicleFrame& frame) {
    std::vector<Vec3> corners;
    const float roof = frame.m_roofHeight - INSET;
    for (const float along : {frame.m_cowl, std::max(frame.m_rearBase, frame.m_hullTail + INSET)}) {
        const float waist = frame.m_waist.at(along);
        addSlice(corners, along, waist - 0.2f, waist, frame.halfWidthAt(along) - frame.m_shoulderReach);
    }
    for (const float along : {frame.m_roofFront, frame.m_roofRear}) {
        addSlice(corners, along, roof - 0.1f, roof, frame.m_roofShare * frame.m_halfWidth);
    }
    return Shape::convexHull(corners);
}

/// What a lorry carries: from its cabin to its tail.
std::optional<Shape> loadSection(const VehicleFrame& frame) {
    std::vector<Vec3> corners;
    const float low = 2.0f * frame.lastAxle().m_wheelRadius;
    for (const float along : {frame.m_hullTail - INSET, frame.m_tail}) {
        addSlice(corners, along, low, frame.m_roofHeight, frame.m_halfWidth);
    }
    return Shape::convexHull(corners);
}

/// The shapes that make up anything but a cycle.
std::vector<std::optional<Shape>> carSectionsOf(const VehicleFrame& frame) {
    const float front = std::min(frame.m_cowl, frame.m_nose - 0.3f);
    std::vector<std::optional<Shape>> sections{bodySection(frame, front, frame.m_nose - INSET), cabinSection(frame)};
    if (frame.m_rear == RearKind::BOX) {
        sections.push_back(bodySection(frame, frame.m_hullTail + INSET, front));
        sections.push_back(loadSection(frame));
    } else {
        const float back = std::clamp(frame.m_rearBase, frame.m_hullTail + 0.3f, front - 0.3f);
        sections.push_back(bodySection(frame, back, front));
        sections.push_back(bodySection(frame, frame.m_hullTail + INSET, back));
    }
    return sections;
}

std::vector<std::optional<Shape>> sectionsOf(const VehicleFrame& frame) {
    if (Vehicles::isAircraft(frame.m_style)) {
        return aircraftSectionsOf(frame);
    }
    if (Vehicles::isBoat(frame.m_style)) {
        return hullSectionsOf(frame);
    }
    return Vehicles::isCycle(frame.m_style) ? cycleSectionsOf(frame) : carSectionsOf(frame);
}

/// What the springs of an axle carry and how they take it.
struct AxleLoad {
    /// The share of the weight on one of its wheels.
    float m_share = 0.25f;
    /// How far its springs are in, in metres, while the vehicle stands.
    float m_sag = 0.1f;
};

/// The physics tunes a spring to the mass that moves with its own wheel, which is less than that of the whole vehicle,
/// as pushing one corner up also tilts the rest. It takes the vehicle to tilt around its origin.
AxleLoad loadOf(const VehicleFrame& frame, std::size_t index, const Shape& chassis, float frequency) {
    const Vehicles::Axle& axle = frame.m_axles[index];
    const Vec3 middle = chassis.centerOfMass();
    const Vec3 radii = chassis.gyrationRadii();
    const float base = std::max(frame.wheelbase(), 0.1f);
    const float front = std::clamp((middle.z - frame.lastAxle().m_along) / base, 0.0f, 1.0f);
    const float behind = static_cast<float>(frame.m_axleCount - 1);
    const float share = (axle.m_isSingle ? 1.0f : 0.5f) * (index == 0 ? front : (1.0f - front) / behind);
    const float ahead = axle.m_along / radii.x;
    const float across = axle.m_across / radii.z;
    const float stiffness = TURN * TURN * frequency * frequency / (1.0f + ahead * ahead + across * across);
    return {.m_share = share, .m_sag = share * GRAVITY / stiffness};
}

/// How fast the boat with the measures `frame` goes, in metres a second, against the usual one of its style.
float boatSpeedOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const VehicleRecipe usualRecipe{.m_body = recipe.m_body};
    const Vehicles::BoatMeasures& boat = frame.m_boat;
    const Vehicles::BoatMeasures usual = Vehicles::frameOf(usualRecipe).m_boat;
    const bool isSailed = Vehicles::isSailed(recipe.m_body);
    const float push =
        isSailed ? (boat.m_mainSail.m_area + boat.m_jib.m_area) / (usual.m_mainSail.m_area + usual.m_jib.m_area)
                 : powerOf(recipe) / powerOf(usualRecipe);
    const float gains = Vehicles::isRowed(recipe.m_body) ? ROWED_GAINS : DRIVEN_GAINS;
    const float speed = boatDrivingOf(recipe.m_body).m_topSpeed * std::pow(push, gains) *
                        std::pow(usual.m_load / boat.m_load, LOAD_SLOWS);
    return std::min(speed, limiterOf(recipe));
}

/// The radius of the wheels that the engine turns.
float drivenRadiusOf(const VehicleFrame& frame) {
    const Vehicles::Axle& last = frame.lastAxle();
    return last.m_isDriven ? last.m_wheelRadius : frame.frontAxle().m_wheelRadius;
}

}  // namespace

float massOf(const VehicleRecipe& recipe) {
    if (Vehicles::isBoat(recipe.m_body)) {
        return Vehicles::frameOf(recipe).m_boat.m_load;
    }
    if (Vehicles::isAircraft(recipe.m_body)) {
        return Vehicles::frameOf(recipe).m_aircraft.m_load;
    }
    return drivingOf(recipe.m_body).m_mass * (1.0f + MASS_PER_LENGTH * recipe.m_length) *
           (1.0f + MASS_PER_WIDTH * recipe.m_width) * (1.0f + MASS_PER_HEIGHT * recipe.m_height);
}

float dragOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const float area =
        FRONT_SHARE * 2.0f * frame.m_halfWidth * (frame.m_roofHeight - 0.5f * std::max(frame.m_sill, 0.0f));
    return 0.5f * AIR_DENSITY * drivingOf(recipe.m_body).m_drag * area;
}

float rollingOf(const VehicleRecipe& recipe) {
    return ROLLING * massOf(recipe) * GRAVITY;
}

float powerOf(const VehicleRecipe& recipe) {
    return WATTS * drivingOf(recipe.m_body).m_power * strengthOf(recipe);
}

float torqueOf(const VehicleRecipe& recipe) {
    return drivingOf(recipe.m_body).m_torque * strengthOf(recipe);
}

float fastestBackwardsOf(const VehicleRecipe& recipe) {
    return drivingOf(recipe.m_body).m_backwards / KILOMETRES_AN_HOUR;
}

float reverseRpmOf(const VehicleRecipe& recipe) {
    const StyleDriving& style = drivingOf(recipe.m_body);
    const float turning =
        fastestBackwardsOf(recipe) / USUAL_RADIUS * std::abs(style.m_reverseGear) * style.m_differential;
    return std::max(turning * 60.0f / TURN, ABOVE_IDLE * style.m_idleRpm);
}

float limiterOf(const VehicleRecipe& recipe) {
    return drivingOf(recipe.m_body).m_limiter / KILOMETRES_AN_HOUR * std::pow(MOST_SPEED, recipe.m_topSpeed);
}

float topSpeedOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    if (Vehicles::isBoat(recipe.m_body)) {
        return boatSpeedOf(recipe, frame);
    }
    if (Vehicles::isAircraft(recipe.m_body)) {
        return std::min(flightSpeedOf(recipe), limiterOf(recipe));
    }
    const float power = powerOf(recipe);
    const float drag = dragOf(recipe, frame);
    const float rolling = rollingOf(recipe);
    float speed = std::cbrt(power / drag);
    for (int step = 0; step < ROOT_STEPS; ++step) {
        const float square = speed * speed;
        speed -= (drag * square * speed + rolling * speed - power) / (3.0f * drag * square + rolling);
    }
    const StyleDriving& style = drivingOf(recipe.m_body);
    const float geared = style.m_maxRpm * TURN / 60.0f * USUAL_RADIUS / (style.m_gears.back() * style.m_differential);
    return std::min({speed, geared, limiterOf(recipe)});
}

std::optional<Shape> chassisOf(const VehicleFrame& frame) {
    const bool isCycle = Vehicles::isCycle(frame.m_style);
    const bool isBoat = Vehicles::isBoat(frame.m_style);
    std::vector<Physics::ShapePart> parts;
    for (const std::optional<Shape>& section : sectionsOf(frame)) {
        if (!section.has_value()) {
            return std::nullopt;
        }
        parts.push_back({.m_shape = *section});
    }
    const std::optional<Shape> whole = Shape::compound(parts);
    if (!whole.has_value()) {
        return std::nullopt;
    }
    if (isBoat) {
        const Vec3 middle{0.0f, boatDrivingOf(frame.m_style).m_massHeight, frame.m_boat.m_buoyancy.z};
        return Shape::ballasted(*whole, middle - whole->centerOfMass());
    }
    if (Vehicles::isAircraft(frame.m_style)) {
        return Shape::ballasted(*whole, aircraftMiddleOf(frame) - whole->centerOfMass());
    }
    const float saddle = frame.frontAxle().m_isSingle ? CYCLE_MASS_HEIGHT : QUAD_MASS_HEIGHT;
    const float height =
        isCycle ? saddle * frame.m_cycle.m_saddle.y : MASS_HEIGHT * frame.m_roofHeight + 0.2f * frame.m_sill;
    const Vec3 middle{0.0f, height, MASS_FORWARD * frame.wheelbase()};
    return Shape::ballasted(*whole, middle - whole->centerOfMass());
}

std::optional<Physics::VehicleDesc> setupOf(const VehicleRecipe& recipe, const Transform& place, std::uint8_t layer) {
    const VehicleFrame frame = Vehicles::frameOf(recipe);
    const std::optional<Shape> chassis = chassisOf(frame);
    if (!chassis.has_value()) {
        return std::nullopt;
    }
    const StyleDriving& style = drivingOf(recipe.m_body);
    const float mass = massOf(recipe);
    const float weight = mass * GRAVITY;
    const float torque = torqueOf(recipe);
    Physics::VehicleDesc desc{
        .m_chassis = *chassis,
        .m_mass = mass,
        .m_position = place.translation,
        .m_rotation = place.rotation,
        .m_layer = layer,
        .m_engineTorque = torque,
        .m_minRpm = style.m_idleRpm,
        .m_maxRpm = style.m_maxRpm,
        .m_engineInertia = style.m_inertia * torque,
        .m_engineDamping = ENGINE_DAMPING,
        .m_clutchStrength = torque / style.m_clutchSlip,
        .m_shiftUpRpm = SHIFT_UP * style.m_maxRpm,
        .m_shiftDownRpm = SHIFT_DOWN * style.m_maxRpm,
        .m_shiftSeconds = style.m_shiftSeconds,
        .m_gearRatios = {style.m_gears.begin(), style.m_gears.end()},
        .m_reverseGearRatios = {style.m_reverseGear},
        .m_differentialRatio = style.m_differential * drivenRadiusOf(frame) / USUAL_RADIUS,
        .m_linearDamping = 0.0f};
    const float frequency = style.m_springFrequency * std::pow(STIFFEST, recipe.m_suspension);
    const float axles = static_cast<float>(frame.m_axleCount);
    for (std::size_t index = 0; index < frame.m_axleCount; ++index) {
        const Vehicles::Axle& axle = frame.m_axles[index];
        const AxleLoad load = loadOf(frame, index, *chassis, frequency);
        const float wheels = axle.m_isSingle ? 1.0f : 2.0f;
        const float brakes = 2.0f * (index == 0 ? style.m_frontBrakes : 1.0f - style.m_frontBrakes) / axles;
        const float width = axle.m_tyreWidth * (axle.m_isTwin ? 2.0f : 1.0f);
        const float square = axle.m_wheelRadius * axle.m_wheelRadius;
        const float inertia = 0.5f * WHEEL_DENSITY * std::numbers::pi_v<float> * square * width * square;
        const float rest = SHORTEST_SPRING + style.m_travel;
        const auto first = static_cast<std::uint32_t>(desc.m_wheels.size());
        for (const bool isLeft : {true, false}) {
            if (!frame.hasWheel(index, isLeft)) {
                continue;
            }
            desc.m_wheels.push_back(
                {.m_position = frame.wheelMiddle(index, isLeft) + Vec3{0.0f, rest, 0.0f},
                 .m_radius = axle.m_wheelRadius,
                 .m_width = width,
                 .m_suspensionMinLength = SHORTEST_SPRING,
                 .m_suspensionMaxLength = rest + load.m_sag,
                 .m_suspensionFrequency = frequency,
                 .m_suspensionDamping = SPRING_DAMPING,
                 .m_maxSteerRadians = axle.m_steers ? WIDEST_STEER : 0.0f,
                 .m_maxBrakeTorque = style.m_braking * brakes * weight * axle.m_wheelRadius / wheels,
                 .m_maxHandBrakeTorque =
                     axle.m_steers ? 0.0f : HAND_BRAKING * weight * axle.m_wheelRadius / (wheels * axles),
                 .m_grip = gripOf(recipe),
                 .m_inertia = inertia,
                 .m_damping = 0.0f});
        }
        desc.m_axles.push_back(
            {.m_left = first,
             .m_right = axle.m_isSingle ? Physics::AxleDesc::NO_WHEEL : first + 1,
             .m_driven = axle.m_isDriven,
             .m_antiRollStiffness = axle.m_isSingle ? 0.0f : ANTI_ROLL * 2.0f * load.m_share * weight});
    }
    if (style.m_lean > 0.0f) {
        desc.m_lean = Physics::LeanDesc{.m_maxRadians = style.m_lean};
    }
    return desc;
}

}  // namespace MakersDozen::Driving
