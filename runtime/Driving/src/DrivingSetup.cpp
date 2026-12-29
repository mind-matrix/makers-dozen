#include "MakersDozen/Driving/DrivingSetup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <vector>

#include "Junk/Core/Vec3.h"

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
/// How many times faster the fastest vehicle of a style may go than its usual one.
constexpr float MOST_SPEED = 1.4f;
/// How much the tyres hold back, against the weight on them.
constexpr float ROLLING = 0.012f;
constexpr float MOST_GRIP = 1.25f;
constexpr float STIFFEST = 1.5f;
/// How far a wheel moves up from where it rests before its spring is fully in, in metres.
constexpr float BUMP_TRAVEL = 0.075f;
constexpr float SHORTEST_SPRING = 0.10f;
constexpr float SPRING_FREQUENCY = 1.6f;
constexpr float SPRING_DAMPING = 0.55f;
/// What a wheel weighs for each cubic metre that it fills, in kilograms.
constexpr float WHEEL_DENSITY = 270.0f;
constexpr float WIDEST_STEER = 0.60f;
/// How much an engine resists being revved up, in kg m^2 for each newton metre that it gives, and how much of its speed
/// it loses in a second by itself.
constexpr float INERTIA_PER_TORQUE = 0.0008f;
constexpr float ENGINE_DAMPING = 0.3f;
/// How much faster an engine turns at full torque than the gearbox, in radians a second.
constexpr float CLUTCH_SLIP = 6.0f;
/// The deceleration that the brakes manage, against gravity, and the share of the front ones.
constexpr float BRAKING = 1.5f;
constexpr float FRONT_BRAKES = 0.6f;
constexpr float HAND_BRAKING = 2.4f;
/// How high the centre of mass is, against the roof, and how far ahead of the middle, against the wheelbase.
constexpr float MASS_HEIGHT = 0.34f;
constexpr float MASS_FORWARD = 0.03f;
/// How far the chassis stays inside the body.
constexpr float INSET = 0.02f;
/// How much more easily a vehicle tilts than a box of its size and weight, as it is lower at its ends.
constexpr float SLENDER = 1.12f;
/// How much a stabiliser holds against the weight on its axle, for each metre of difference between its wheels.
constexpr float ANTI_ROLL = 1.6f;

/// What a body style drives like.
struct StyleDriving {
    float m_mass = 1500.0f;
    float m_torque = 300.0f;
    /// What its engine gives at most, in kilowatts.
    float m_power = 110.0f;
    /// The speed that its engine is limited to, in kilometres an hour.
    float m_limiter = 250.0f;
    float m_maxRpm = 6400.0f;
    float m_differential = 3.7f;
    /// How well the air flows around it: the drag coefficient.
    float m_drag = 0.30f;
};

constexpr std::array<StyleDriving, static_cast<std::size_t>(Vehicles::BodyStyle::COUNT)> STYLES{{
    {.m_mass = 1450.0f, .m_torque = 420.0f, .m_power = 220.0f, .m_maxRpm = 7200.0f, .m_drag = 0.30f},
    {.m_mass = 1550.0f, .m_torque = 330.0f, .m_power = 110.0f, .m_drag = 0.28f},
    {.m_mass = 1250.0f, .m_torque = 230.0f, .m_power = 90.0f, .m_differential = 4.0f, .m_drag = 0.31f},
    {.m_mass = 1650.0f, .m_torque = 340.0f, .m_power = 125.0f, .m_drag = 0.30f},
    {.m_mass = 2100.0f,
     .m_torque = 460.0f,
     .m_power = 130.0f,
     .m_limiter = 210.0f,
     .m_maxRpm = 5400.0f,
     .m_differential = 4.1f,
     .m_drag = 0.40f},
    {.m_mass = 2100.0f,
     .m_torque = 470.0f,
     .m_power = 125.0f,
     .m_limiter = 180.0f,
     .m_maxRpm = 5200.0f,
     .m_differential = 4.1f,
     .m_drag = 0.42f},
    {.m_mass = 2000.0f,
     .m_torque = 380.0f,
     .m_power = 96.0f,
     .m_limiter = 170.0f,
     .m_maxRpm = 4600.0f,
     .m_differential = 4.0f,
     .m_drag = 0.36f},
    {.m_mass = 4200.0f,
     .m_torque = 780.0f,
     .m_power = 110.0f,
     .m_limiter = 110.0f,
     .m_maxRpm = 3400.0f,
     .m_differential = 4.6f,
     .m_drag = 0.62f},
}};

constexpr std::array GEARS{3.60f, 2.19f, 1.41f, 1.00f, 0.76f, 0.60f};
constexpr float REVERSE_GEAR = -3.40f;
/// The radius in metres of the wheels that `StyleDriving::m_differential` is for.
constexpr float USUAL_RADIUS = 0.33f;
constexpr float IDLE_RPM = 900.0f;
/// Where the gearbox shifts up and down, against the highest engine speed.
constexpr float SHIFT_UP = 0.80f;
constexpr float SHIFT_DOWN = 0.42f;

const StyleDriving& drivingOf(Vehicles::BodyStyle style) {
    return STYLES[static_cast<std::size_t>(style)];
}

float gripOf(const VehicleRecipe& recipe) {
    constexpr std::array<float, static_cast<std::size_t>(Vehicles::Tread::COUNT)> TREADS{1.0f, 1.12f, 0.92f};
    return TREADS[static_cast<std::size_t>(recipe.m_tread)] * std::pow(MOST_GRIP, recipe.m_grip);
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
    const float low = 2.0f * frame.m_wheelRadius;
    for (const float along : {frame.m_hullTail - INSET, frame.m_tail}) {
        addSlice(corners, along, low, frame.m_roofHeight, frame.m_halfWidth);
    }
    return Shape::convexHull(corners);
}

/// What the springs of an axle carry and how they take it.
struct AxleLoad {
    /// The share of the weight on one of its wheels.
    float m_share = 0.25f;
    /// How far its springs are in, in metres, while the vehicle stands.
    float m_sag = 0.1f;
};

/// `middle` is the centre of mass. The physics tunes a spring to the mass that moves with its own wheel, which is less
/// than that of the whole vehicle, as pushing one corner up also tilts the rest.
AxleLoad loadOf(const VehicleFrame& frame, std::size_t index, const Vec3& middle, const Vec3& size, float frequency) {
    const Vehicles::Axle& axle = frame.m_axles[index];
    const float base = std::max(frame.wheelbase(), 0.1f);
    const float front = std::clamp((middle.z - frame.lastAxle().m_along) / base, 0.0f, 1.0f);
    const float behind = static_cast<float>(frame.m_axleCount - 1);
    const float share = 0.5f * (index == 0 ? front : (1.0f - front) / behind);
    const float ahead = axle.m_along - middle.z;
    const float tilt = 12.0f * SLENDER *
                       (ahead * ahead / (size.y * size.y + size.z * size.z) +
                        axle.m_across * axle.m_across / (size.x * size.x + size.y * size.y));
    const float stiffness = TURN * TURN * frequency * frequency / (1.0f + tilt);
    return {.m_share = share, .m_sag = share * GRAVITY / stiffness};
}

}  // namespace

float massOf(const VehicleRecipe& recipe) {
    return drivingOf(recipe.m_body).m_mass * (1.0f + MASS_PER_LENGTH * recipe.m_length) *
           (1.0f + MASS_PER_WIDTH * recipe.m_width) * (1.0f + MASS_PER_HEIGHT * recipe.m_height);
}

float dragOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const float area = FRONT_SHARE * 2.0f * frame.m_halfWidth * (frame.m_roofHeight - 0.5f * frame.m_sill);
    return 0.5f * AIR_DENSITY * drivingOf(recipe.m_body).m_drag * area;
}

float rollingOf(const VehicleRecipe& recipe) {
    return ROLLING * massOf(recipe) * GRAVITY;
}

float powerOf(const VehicleRecipe& recipe) {
    return WATTS * drivingOf(recipe.m_body).m_power * std::pow(MOST_POWER, recipe.m_power);
}

float limiterOf(const VehicleRecipe& recipe) {
    return drivingOf(recipe.m_body).m_limiter / KILOMETRES_AN_HOUR * std::pow(MOST_SPEED, recipe.m_topSpeed);
}

float topSpeedOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const float power = powerOf(recipe);
    const float drag = dragOf(recipe, frame);
    const float rolling = rollingOf(recipe);
    float speed = std::cbrt(power / drag);
    for (int step = 0; step < ROOT_STEPS; ++step) {
        const float square = speed * speed;
        speed -= (drag * square * speed + rolling * speed - power) / (3.0f * drag * square + rolling);
    }
    const StyleDriving& style = drivingOf(recipe.m_body);
    const float geared = style.m_maxRpm * TURN / 60.0f * USUAL_RADIUS / (GEARS.back() * style.m_differential);
    return std::min({speed, geared, limiterOf(recipe)});
}

std::optional<Shape> chassisOf(const VehicleFrame& frame) {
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
    std::vector<Physics::ShapePart> parts;
    for (const std::optional<Shape>& section : sections) {
        if (!section.has_value()) {
            return std::nullopt;
        }
        parts.push_back({.m_shape = *section});
    }
    const std::optional<Shape> whole = Shape::compound(parts);
    if (!whole.has_value()) {
        return std::nullopt;
    }
    const Vec3 middle{0.0f, MASS_HEIGHT * frame.m_roofHeight + 0.2f * frame.m_sill, MASS_FORWARD * frame.wheelbase()};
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
    const float torque = style.m_torque * std::pow(MOST_POWER, recipe.m_power);
    Physics::VehicleDesc desc{
        .m_chassis = *chassis,
        .m_mass = mass,
        .m_position = place.translation,
        .m_rotation = place.rotation,
        .m_layer = layer,
        .m_engineTorque = torque,
        .m_minRpm = IDLE_RPM,
        .m_maxRpm = style.m_maxRpm,
        .m_engineInertia = INERTIA_PER_TORQUE * torque,
        .m_engineDamping = ENGINE_DAMPING,
        .m_clutchStrength = torque / CLUTCH_SLIP,
        .m_shiftUpRpm = SHIFT_UP * style.m_maxRpm,
        .m_shiftDownRpm = SHIFT_DOWN * style.m_maxRpm,
        .m_gearRatios = {GEARS.begin(), GEARS.end()},
        .m_reverseGearRatios = {REVERSE_GEAR},
        .m_differentialRatio = style.m_differential * frame.m_wheelRadius / USUAL_RADIUS,
        .m_linearDamping = 0.0f};
    const float frequency = SPRING_FREQUENCY * std::pow(STIFFEST, recipe.m_suspension);
    const Junk::Core::Aabb bounds = chassis->localBounds();
    for (std::size_t index = 0; index < frame.m_axleCount; ++index) {
        const Vehicles::Axle& axle = frame.m_axles[index];
        const AxleLoad load = loadOf(frame, index, chassis->centerOfMass(), bounds.max - bounds.min, frequency);
        const float brakes = 2.0f * (index == 0 ? FRONT_BRAKES : 1.0f - FRONT_BRAKES);
        const float atWheel = weight * frame.m_wheelRadius / static_cast<float>(2 * frame.m_axleCount);
        const float width = frame.m_tyreWidth * (axle.m_isTwin ? 2.0f : 1.0f);
        const float square = frame.m_wheelRadius * frame.m_wheelRadius;
        const float inertia = 0.5f * WHEEL_DENSITY * std::numbers::pi_v<float> * square * width * square;
        const float rest = SHORTEST_SPRING + BUMP_TRAVEL;
        for (const bool isLeft : {true, false}) {
            desc.m_wheels.push_back(
                {.m_position = frame.wheelMiddle(index, isLeft) + Vec3{0.0f, rest, 0.0f},
                 .m_radius = frame.m_wheelRadius,
                 .m_width = width,
                 .m_suspensionMinLength = SHORTEST_SPRING,
                 .m_suspensionMaxLength = rest + load.m_sag,
                 .m_suspensionFrequency = frequency,
                 .m_suspensionDamping = SPRING_DAMPING,
                 .m_maxSteerRadians = axle.m_steers ? WIDEST_STEER : 0.0f,
                 .m_maxBrakeTorque = BRAKING * brakes * atWheel,
                 .m_maxHandBrakeTorque = axle.m_steers ? 0.0f : HAND_BRAKING * atWheel,
                 .m_grip = gripOf(recipe),
                 .m_inertia = inertia,
                 .m_damping = 0.0f});
        }
        desc.m_axles.push_back(
            {.m_left = static_cast<std::uint32_t>(2 * index),
             .m_right = static_cast<std::uint32_t>(2 * index + 1),
             .m_driven = axle.m_isDriven,
             .m_antiRollStiffness = ANTI_ROLL * 2.0f * load.m_share * weight});
    }
    return desc;
}

}  // namespace MakersDozen::Driving
