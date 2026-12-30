#include "CycleFrame.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// The usual size of a wheel, in metres.
struct WheelMeasures {
    float m_radius = 0.30f;
    float m_rim = 0.216f;
    float m_width = 0.12f;
};

/// What is usual for a cycle, in metres. Heights are above the ground, and places are along the vehicle, ahead of its
/// middle. Each is as large as the real vehicles that the design document names.
struct Measures {
    float m_wheelbase = 1.43f;
    WheelMeasures m_front{};
    WheelMeasures m_rear{};
    /// How far the fork leans back, in radians, and how far ahead of where the front wheel stands its axis meets the
    /// ground.
    float m_rake = 0.42f;
    float m_trail = 0.10f;
    float m_headHeight = 0.80f;
    float m_clearance = 0.13f;
    float m_saddleHeight = 0.83f;
    float m_saddleAlong = -0.30f;
    float m_gripHeight = 0.86f;
    /// How far the grips are behind the upper end of the axis that they turn around.
    float m_gripBehind = 0.0f;
    float m_gripAcross = 0.30f;
    Vec3 m_peg{0.20f, 0.40f, -0.26f};
    /// Where the arm of the rear wheel is hinged: its height, and its place along the vehicle.
    float m_hingeHeight = 0.42f;
    float m_hingeAlong = -0.17f;
    float m_halfBody = 0.16f;
    /// How far bodywork reaches ahead of the front wheel's tyre and behind the rear one's.
    float m_ahead = 0.0f;
    float m_behind = 0.0f;
    /// The highest thing on it, and where a livery divides its colours.
    float m_top = 1.13f;
    float m_division = 0.62f;
    Vec3 m_engine{0.0f, 0.42f, 0.0f};
    /// How far apart the middles of the tyres of an axle are; 0 for one wheel.
    float m_track = 0.0f;
};

constexpr std::size_t FIRST_CYCLE = static_cast<std::size_t>(BodyStyle::SCOOTER);

constexpr std::array<Measures, static_cast<std::size_t>(BodyStyle::COUNT) - FIRST_CYCLE> STYLES{{
    {.m_wheelbase = 1.32f,
     .m_front = {0.236f, 0.152f, 0.115f},
     .m_rear = {0.243f, 0.152f, 0.130f},
     .m_rake = 0.4625f,
     .m_trail = 0.085f,
     .m_headHeight = 0.93f,
     .m_clearance = 0.135f,
     .m_saddleHeight = 0.785f,
     .m_saddleAlong = -0.36f,
     .m_gripHeight = 1.045f,
     .m_gripBehind = 0.07f,
     .m_gripAcross = 0.285f,
     .m_peg = {0.10f, 0.30f, 0.10f},
     .m_hingeHeight = 0.33f,
     .m_hingeAlong = -0.20f,
     .m_halfBody = 0.17f,
     .m_behind = 0.10f,
     .m_top = 1.24f,
     .m_division = 0.46f,
     .m_engine = {0.0f, 0.32f, -0.42f}},
    {.m_wheelbase = 1.43f,
     .m_front = {0.300f, 0.216f, 0.120f},
     .m_rear = {0.320f, 0.216f, 0.190f},
     .m_rake = 0.4189f,
     .m_trail = 0.097f,
     .m_headHeight = 0.83f,
     .m_clearance = 0.125f,
     .m_saddleHeight = 0.835f,
     .m_saddleAlong = -0.30f,
     .m_gripHeight = 0.865f,
     .m_gripBehind = 0.10f,
     .m_gripAcross = 0.275f,
     .m_peg = {0.215f, 0.40f, -0.31f},
     .m_hingeHeight = 0.42f,
     .m_hingeAlong = -0.17f,
     .m_halfBody = 0.17f,
     .m_top = 1.13f,
     .m_division = 0.55f,
     .m_engine = {0.0f, 0.42f, 0.02f}},
    {.m_wheelbase = 1.481f,
     .m_front = {0.347f, 0.267f, 0.080f},
     .m_rear = {0.338f, 0.241f, 0.115f},
     .m_rake = 0.4712f,
     .m_trail = 0.116f,
     .m_headHeight = 1.03f,
     .m_clearance = 0.34f,
     .m_saddleHeight = 0.955f,
     .m_saddleAlong = -0.24f,
     .m_gripHeight = 1.225f,
     .m_gripBehind = 0.08f,
     .m_gripAcross = 0.345f,
     .m_peg = {0.20f, 0.42f, -0.17f},
     .m_hingeHeight = 0.44f,
     .m_hingeAlong = -0.20f,
     .m_halfBody = 0.13f,
     .m_ahead = 0.0f,
     .m_top = 1.29f,
     .m_division = 0.86f,
     .m_engine = {0.0f, 0.52f, 0.04f}},
    {.m_wheelbase = 1.27f,
     .m_front = {0.295f, 0.152f, 0.185f},
     .m_rear = {0.295f, 0.140f, 0.245f},
     .m_rake = 0.42f,
     .m_trail = 0.0f,
     .m_headHeight = 0.95f,
     .m_clearance = 0.22f,
     .m_saddleHeight = 0.845f,
     .m_saddleAlong = -0.22f,
     .m_gripHeight = 1.10f,
     .m_gripBehind = 0.04f,
     .m_gripAcross = 0.345f,
     .m_peg = {0.30f, 0.33f, 0.02f},
     .m_hingeHeight = 0.33f,
     .m_hingeAlong = -0.52f,
     .m_halfBody = 0.17f,
     .m_ahead = 0.04f,
     .m_behind = 0.09f,
     .m_top = 1.19f,
     .m_division = 0.70f,
     .m_engine = {0.0f, 0.42f, -0.04f},
     .m_track = 0.92f},
    {.m_wheelbase = 0.99f,
     .m_front = {0.338f, 0.311f, 0.032f},
     .m_rear = {0.338f, 0.311f, 0.032f},
     .m_rake = 0.288f,
     .m_trail = 0.058f,
     .m_headHeight = 0.835f,
     .m_clearance = 0.268f,
     .m_saddleHeight = 0.96f,
     .m_saddleAlong = -0.29f,
     .m_gripHeight = 0.95f,
     .m_gripBehind = -0.05f,
     .m_gripAcross = 0.23f,
     .m_peg = {0.09f, 0.10f, -0.09f},
     .m_hingeHeight = 0.268f,
     .m_hingeAlong = -0.092f,
     .m_halfBody = 0.05f,
     .m_top = 1.03f,
     .m_division = 0.62f,
     .m_engine = {0.0f, 0.268f, -0.092f}},
}};

/// How far each kind of handlebar moves the grips from where the usual one of its style has them.
struct BarShift {
    float m_across = 0.0f;
    float m_up = 0.0f;
    float m_behind = 0.0f;
};

constexpr float LENGTHENING = 0.10f;
constexpr float RAKING = 0.10f;
constexpr float RAISING = 0.10f;
constexpr float BAR_RAISING = 0.08f;
/// How much dents of a cycle, which has no crumple zones, are flatter than those of a car.
constexpr float SOFTNESS = 0.5f;
/// The room between a tyre and what turns around it.
constexpr float TYRE_ROOM = 0.022f;
constexpr float LEAST_CLEARANCE = 0.09f;

BarShift shiftOf(const VehicleRecipe& recipe) {
    const bool isBicycle = recipe.m_body == BodyStyle::BICYCLE;
    switch (recipe.m_handlebars) {
        case Handlebars::LOW:
            return recipe.m_body == BodyStyle::RACING_BIKE ? BarShift{} : BarShift{-0.02f, -0.06f, -0.02f};
        case Handlebars::BRACED:
            return recipe.m_body == BodyStyle::DIRT_BIKE ? BarShift{} : BarShift{0.05f, 0.09f, 0.04f};
        case Handlebars::SWEPT:
            return {isBicycle ? 0.03f : 0.01f, 0.08f, isBicycle ? 0.16f : 0.09f};
        case Handlebars::DROPPED:
            return isBicycle ? BarShift{-0.03f, 0.0f, -0.05f} : BarShift{-0.05f, -0.05f, -0.06f};
        case Handlebars::FLAT:
        case Handlebars::COUNT:
            break;
    }
    const bool isLow = recipe.m_body == BodyStyle::RACING_BIKE;
    return {isLow ? 0.05f : isBicycle ? 0.05f : 0.0f, isLow ? 0.10f : 0.0f, isLow ? 0.02f : 0.0f};
}

Axle axleOf(const VehicleRecipe& recipe, const WheelMeasures& usual, float along, float track) {
    const float size = 1.0f + 0.10f * recipe.m_wheelSize;
    const float radius = usual.m_radius * size;
    const float wall = (usual.m_radius - usual.m_rim) * size * (1.0f + 0.35f * recipe.m_tyreHeight);
    return {
        .m_wheelRadius = radius,
        .m_rimRadius = std::max(radius - wall, 0.45f * radius),
        .m_tyreWidth = usual.m_width * (1.0f + 0.25f * recipe.m_tyreWidth),
        .m_along = along,
        .m_across = 0.5f * track * (1.0f + 0.08f * recipe.m_width + 0.05f * recipe.m_track),
        .m_isSingle = track <= 0.0f};
}

}  // namespace

VehicleFrame cycleFrameOf(const VehicleRecipe& recipe) {
    const Measures& usual = STYLES[static_cast<std::size_t>(recipe.m_body) - FIRST_CYCLE];
    const bool isQuad = usual.m_track > 0.0f;
    VehicleFrame frame;
    frame.m_style = recipe.m_body;
    frame.m_doorsPerSide = 0;
    frame.m_hasRearSideGlass = false;
    frame.m_softness = SOFTNESS;
    const float wheelbase = usual.m_wheelbase * (1.0f + LENGTHENING * recipe.m_length);
    const float longer = 0.5f * (wheelbase - usual.m_wheelbase);
    Axle& front = frame.m_axles[0];
    Axle& rear = frame.m_axles[1];
    front = axleOf(recipe, usual.m_front, 0.5f * wheelbase, usual.m_track);
    front.m_steers = true;
    front.m_isDriven = isQuad && recipe.m_drive != Drive::REAR;
    rear = axleOf(recipe, usual.m_rear, -0.5f * wheelbase, isQuad ? usual.m_track - 0.06f : 0.0f);
    rear.m_isDriven = !isQuad || recipe.m_drive != Drive::FRONT;

    const float grown =
        0.5f * (front.m_wheelRadius + rear.m_wheelRadius - usual.m_front.m_radius - usual.m_rear.m_radius);
    const float lift =
        grown + 0.5f * usual.m_clearance * recipe.m_clearance * (recipe.m_clearance > 0.0f ? 0.7f : 0.4f);
    frame.m_sill = std::max(usual.m_clearance + lift, LEAST_CLEARANCE);
    frame.m_flare = 0.0f;
    frame.m_archRadius = front.m_wheelRadius + TYRE_ROOM;

    CycleMeasures& cycle = frame.m_cycle;
    const float rake = usual.m_rake + RAKING * recipe.m_forkRake;
    cycle.m_headAxis = {0.0f, std::cos(rake), -std::sin(rake)};
    const float head = usual.m_headHeight + lift;
    const float foot = front.m_along + usual.m_trail - (isQuad ? 0.32f : 0.0f);
    cycle.m_head = {0.0f, head, foot - head * std::tan(isQuad ? 0.0f : rake)};
    const BarShift shift = shiftOf(recipe);
    cycle.m_grip = {
        (usual.m_gripAcross + shift.m_across) * (1.0f + 0.12f * recipe.m_width),
        usual.m_gripHeight + lift + shift.m_up + BAR_RAISING * recipe.m_barHeight,
        cycle.m_head.z - usual.m_gripBehind - shift.m_behind};
    cycle.m_saddle = {
        0.0f, usual.m_saddleHeight * (1.0f + RAISING * recipe.m_height) + lift, usual.m_saddleAlong - 0.4f * longer};
    cycle.m_saddle.y = std::max(cycle.m_saddle.y, 2.0f * rear.m_wheelRadius + 0.10f);
    cycle.m_peg = usual.m_peg + Vec3{0.0f, lift, 0.0f};
    cycle.m_halfBody = usual.m_halfBody * (1.0f + 0.10f * recipe.m_width);
    const float hinge = std::max(usual.m_hingeAlong - 0.4f * longer, rear.m_along + rear.m_wheelRadius + TYRE_ROOM);
    cycle.m_rearHinge = {isQuad ? 0.13f : 0.0f, usual.m_hingeHeight + lift, isQuad ? rear.m_along : hinge};
    if (recipe.m_body == BodyStyle::BICYCLE) {
        cycle.m_rearHinge.z = usual.m_hingeAlong - longer + 0.03f * recipe.m_wheelSize;
    }
    cycle.m_frontHinge = {0.14f, usual.m_hingeHeight + lift, front.m_along};

    const float gripEnd = cycle.m_grip.x + 0.065f;
    frame.m_halfWidth = isQuad ? std::max(front.m_across, rear.m_across) + 0.5f * rear.m_tyreWidth : gripEnd + 0.01f;
    frame.m_nose = front.m_along + front.m_wheelRadius + usual.m_ahead;
    frame.m_tail = rear.m_along - rear.m_wheelRadius - usual.m_behind;
    frame.m_hullTail = frame.m_tail;
    frame.m_roofHeight = std::max(usual.m_top + lift, cycle.m_grip.y + 0.05f);
    frame.m_waist = Curve{{0.0f, usual.m_division + lift + frame.m_shoulderHeight}};
    frame.m_cowl = front.m_along - 0.2f;
    frame.m_roofFront = cycle.m_head.z;
    frame.m_roofRear = cycle.m_saddle.z;
    frame.m_rearBase = rear.m_along + 0.2f;
    frame.m_engine = usual.m_engine + Vec3{0.0f, lift, 0.0f};
    return frame;
}

}  // namespace MakersDozen::Vehicles
