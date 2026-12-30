#include "MakersDozen/Vehicles/VehicleFrame.h"

#include <algorithm>
#include <cmath>

#include "AircraftPlan.h"
#include "BoatPlan.h"
#include "CycleFrame.h"

namespace MakersDozen::Vehicles {

namespace {

/// What is usual for a body style, in metres. Heights are above the ground. Each style is as large as the real vehicles
/// that the design document names.
struct StyleMeasures {
    RearKind m_rear = RearKind::BOOT;
    std::uint32_t m_doorsPerSide = 2;
    bool m_hasRearSideGlass = true;
    float m_wheelbase = 2.7f;
    float m_frontOverhang = 0.88f;
    float m_rearOverhang = 1.0f;
    float m_width = 1.8f;
    float m_height = 1.45f;
    float m_clearance = 0.145f;
    float m_wheelRadius = 0.32f;
    float m_rimRadius = 0.236f;
    float m_tyreWidth = 0.225f;
    float m_noseTop = 0.76f;
    float m_cowlTop = 0.94f;
    float m_beltTop = 0.95f;
    float m_tailTop = 1.0f;
    /// How far the foot of the windscreen is behind the front axle, and how far its top is behind its foot.
    float m_dash = 0.32f;
    float m_windscreenRun = 0.86f;
    /// How far the foot of the rear window is behind the last axle, and how far its top is ahead of its foot.
    float m_rearBase = 0.25f;
    float m_rearRun = 0.65f;
    float m_roofShare = 0.66f;
    /// How much narrower the roof is at its rear end than in its middle.
    float m_narrowing = 0.07f;
    float m_shoulderReach = 0.062f;
    float m_shoulderHeight = 0.115f;
    float m_noseSquareness = 2.3f;
    float m_tailSquareness = 3.0f;
    float m_noseLean = 0.08f;
    float m_noseStep = 0.0f;
    float m_crown = 0.050f;
    float m_pressed = 0.024f;
    float m_roofFall = 0.05f;
    /// How far the seam behind the last door is ahead of the last axle at the top of the side.
    float m_doorEnd = 0.06f;
    /// How far the side windows end behind the last axle at their foot, and how far ahead of that at their top.
    float m_windowEnd = 0.0f;
    float m_windowEndRun = 0.12f;
};

constexpr std::array<StyleMeasures, static_cast<std::size_t>(BodyStyle::LORRY) + 1> STYLES{{
    {.m_doorsPerSide = 1,
     .m_wheelbase = 2.575f,
     .m_frontOverhang = 0.86f,
     .m_rearOverhang = 0.86f,
     .m_width = 1.80f,
     .m_height = 1.285f,
     .m_clearance = 0.13f,
     .m_wheelRadius = 0.325f,
     .m_rimRadius = 0.243f,
     .m_tyreWidth = 0.235f,
     .m_noseTop = 0.675f,
     .m_cowlTop = 0.865f,
     .m_beltTop = 0.88f,
     .m_tailTop = 0.965f,
     .m_dash = 0.62f,
     .m_windscreenRun = 0.68f,
     .m_rearBase = 0.52f,
     .m_rearRun = 0.96f,
     .m_roofShare = 0.60f,
     .m_narrowing = 0.13f,
     .m_shoulderReach = 0.075f,
     .m_noseSquareness = 2.15f,
     .m_tailSquareness = 2.7f,
     .m_noseLean = 0.12f,
     .m_roofFall = 0.10f,
     .m_windowEnd = 0.08f,
     .m_windowEndRun = 0.42f},
    {.m_wheelbase = 2.686f,
     .m_frontOverhang = 0.90f,
     .m_rearOverhang = 1.11f,
     .m_width = 1.829f,
     .m_height = 1.46f,
     .m_tailTop = 1.055f,
     .m_dash = 0.33f,
     .m_windscreenRun = 0.78f,
     .m_rearBase = 0.74f,
     .m_rearRun = 0.92f,
     .m_narrowing = 0.10f,
     .m_roofFall = 0.085f,
     .m_windowEnd = 0.30f,
     .m_windowEndRun = 0.36f},
    {.m_rear = RearKind::TAILGATE,
     .m_hasRearSideGlass = false,
     .m_wheelbase = 2.636f,
     .m_frontOverhang = 0.84f,
     .m_rearOverhang = 0.808f,
     .m_width = 1.789f,
     .m_height = 1.456f,
     .m_noseTop = 0.755f,
     .m_tailTop = 1.03f,
     .m_dash = 0.29f,
     .m_windscreenRun = 0.77f,
     .m_rearRun = 0.27f,
     .m_shoulderReach = 0.056f,
     .m_doorEnd = 0.05f},
    {.m_rear = RearKind::TAILGATE,
     .m_wheelbase = 2.872f,
     .m_frontOverhang = 0.87f,
     .m_rearOverhang = 1.02f,
     .m_width = 1.85f,
     .m_height = 1.435f,
     .m_wheelRadius = 0.334f,
     .m_rimRadius = 0.243f,
     .m_tyreWidth = 0.235f,
     .m_noseTop = 0.765f,
     .m_tailTop = 1.015f,
     .m_dash = 0.44f,
     .m_windscreenRun = 0.76f,
     .m_rearRun = 0.40f,
     .m_shoulderReach = 0.060f,
     .m_windowEnd = 0.56f,
     .m_windowEndRun = 0.20f},
    {.m_rear = RearKind::TAILGATE,
     .m_wheelbase = 2.75f,
     .m_frontOverhang = 0.86f,
     .m_rearOverhang = 1.05f,
     .m_width = 1.917f,
     .m_height = 1.80f,
     .m_clearance = 0.23f,
     .m_wheelRadius = 0.382f,
     .m_rimRadius = 0.243f,
     .m_tyreWidth = 0.255f,
     .m_noseTop = 1.09f,
     .m_cowlTop = 1.20f,
     .m_beltTop = 1.21f,
     .m_tailTop = 1.225f,
     .m_dash = 0.50f,
     .m_windscreenRun = 0.62f,
     .m_rearRun = 0.17f,
     .m_roofShare = 0.70f,
     .m_narrowing = 0.03f,
     .m_shoulderReach = 0.055f,
     .m_shoulderHeight = 0.125f,
     .m_noseSquareness = 2.9f,
     .m_tailSquareness = 4.2f,
     .m_noseLean = 0.04f,
     .m_noseStep = 0.050f,
     .m_crown = 0.045f,
     .m_pressed = 0.030f,
     .m_roofFall = 0.03f,
     .m_doorEnd = 0.10f,
     .m_windowEnd = 0.72f,
     .m_windowEndRun = 0.10f},
    {.m_rear = RearKind::BED,
     .m_wheelbase = 3.085f,
     .m_frontOverhang = 0.99f,
     .m_rearOverhang = 1.24f,
     .m_width = 1.885f,
     .m_height = 1.815f,
     .m_clearance = 0.26f,
     .m_wheelRadius = 0.388f,
     .m_rimRadius = 0.243f,
     .m_tyreWidth = 0.265f,
     .m_noseTop = 1.10f,
     .m_cowlTop = 1.21f,
     .m_beltTop = 1.22f,
     .m_tailTop = 1.24f,
     .m_dash = 0.52f,
     .m_windscreenRun = 0.74f,
     .m_rearBase = -0.46f,
     .m_rearRun = 0.14f,
     .m_roofShare = 0.70f,
     .m_narrowing = 0.02f,
     .m_shoulderReach = 0.050f,
     .m_shoulderHeight = 0.125f,
     .m_noseSquareness = 3.0f,
     .m_tailSquareness = 6.5f,
     .m_noseLean = 0.03f,
     .m_noseStep = 0.075f,
     .m_crown = 0.045f,
     .m_pressed = 0.034f,
     .m_roofFall = 0.035f},
    {.m_rear = RearKind::BARN_DOORS,
     .m_doorsPerSide = 1,
     .m_hasRearSideGlass = false,
     .m_wheelbase = 3.10f,
     .m_frontOverhang = 0.96f,
     .m_rearOverhang = 0.99f,
     .m_width = 2.032f,
     .m_height = 1.97f,
     .m_clearance = 0.18f,
     .m_wheelRadius = 0.343f,
     .m_rimRadius = 0.211f,
     .m_tyreWidth = 0.215f,
     .m_noseTop = 1.00f,
     .m_cowlTop = 1.17f,
     .m_beltTop = 1.18f,
     .m_tailTop = 1.18f,
     .m_dash = 0.10f,
     .m_windscreenRun = 0.80f,
     .m_rearRun = 0.06f,
     .m_roofShare = 0.83f,
     .m_narrowing = 0.0f,
     .m_shoulderReach = 0.020f,
     .m_shoulderHeight = 0.060f,
     .m_noseSquareness = 2.9f,
     .m_tailSquareness = 7.0f,
     .m_noseLean = 0.09f,
     .m_roofFall = 0.02f},
    {.m_rear = RearKind::BOX,
     .m_doorsPerSide = 1,
     .m_hasRearSideGlass = false,
     .m_wheelbase = 4.10f,
     .m_frontOverhang = 1.00f,
     .m_rearOverhang = 1.60f,
     .m_width = 2.02f,
     .m_height = 2.33f,
     .m_clearance = 0.24f,
     .m_wheelRadius = 0.368f,
     .m_rimRadius = 0.211f,
     .m_tyreWidth = 0.205f,
     .m_noseTop = 1.13f,
     .m_cowlTop = 1.36f,
     .m_beltTop = 1.38f,
     .m_tailTop = 1.38f,
     .m_dash = 0.08f,
     .m_windscreenRun = 0.66f,
     .m_rearBase = -2.32f,
     .m_rearRun = 0.05f,
     .m_roofShare = 0.83f,
     .m_narrowing = 0.0f,
     .m_shoulderReach = 0.020f,
     .m_shoulderHeight = 0.060f,
     .m_noseSquareness = 3.2f,
     .m_tailSquareness = 8.0f,
     .m_noseLean = 0.07f,
     .m_noseStep = 0.040f,
     .m_roofFall = 0.015f},
}};

/// The room between a tyre and the edge of its arch, for the wheel to travel in.
constexpr float ARCH_ROOM = 0.036f;
/// How much metal there is at least between an arch and the shoulder above it, and between an arch and a door.
constexpr float OVER_ARCH = 0.035f;
constexpr float BESIDE_ARCH = 0.062f;
/// The cab of a lorry ends this far behind the foot of its rear window.
constexpr float CAB_REACH = 0.06f;
/// The least length of a roof.
constexpr float LEAST_ROOF = 0.60f;
/// How far the tyres are behind the edges of the arches.
constexpr float TUCK = 0.016f;
/// Half the gap between two tyres next to each other.
constexpr float TWIN_GAP = 0.02f;
/// How much a body of the squareness 1 would draw in towards its ends.
constexpr float TAPER = 0.15f;
/// The least height of the sills above the ground.
constexpr float LEAST_CLEARANCE = 0.085f;
constexpr float LEAST_OVERHANG_ROOM = 0.22f;
/// How high the shoulder is at the nose and at the tail, and how far from their ends that begins to grow.
constexpr float END_SHOULDER = 0.052f;
constexpr float END_ROLL = 0.10f;

/// The share of the front doors in the length of both doors of a side.
constexpr float FRONT_DOOR_SHARE = 0.60f;

/// How much metal there is behind the side windows of a saloon at least, before the rear window.
constexpr float LEAST_REAR_PILLAR = 0.16f;

constexpr float ENGINE_HEIGHT = 0.55f;

/// The bonnet of a one-box body starts this far ahead of the windscreen at least.
constexpr float LEAST_BONNET = 0.30f;

VehicleFrame withWheels(const VehicleRecipe& recipe, const StyleMeasures& style) {
    VehicleFrame frame;
    frame.m_style = recipe.m_body;
    frame.m_rear = style.m_rear;
    frame.m_doorsPerSide = style.m_doorsPerSide;
    frame.m_hasRearSideGlass = style.m_hasRearSideGlass;
    const float size = 1.0f + 0.10f * recipe.m_wheelSize;
    const float radius = style.m_wheelRadius * size;
    for (Axle& axle : frame.m_axles) {
        axle.m_wheelRadius = radius;
        axle.m_rimRadius =
            std::clamp(style.m_rimRadius * size * (1.0f - 0.16f * recipe.m_tyreHeight), radius * 0.45f, radius * 0.84f);
        axle.m_tyreWidth = style.m_tyreWidth * (1.0f + 0.25f * recipe.m_tyreWidth);
    }
    frame.m_archRadius = radius + ARCH_ROOM + 0.02f * std::max(recipe.m_clearance, 0.0f);
    frame.m_flare = 0.020f + 0.018f * recipe.m_arches + 0.022f * std::max(recipe.m_arches, 0.0f);
    return frame;
}

void layAxles(VehicleFrame& frame, const VehicleRecipe& recipe, const StyleMeasures& style) {
    const float wheelbase = style.m_wheelbase * (1.0f + 0.12f * recipe.m_length);
    Axle& front = frame.m_axles[0];
    front.m_along = 0.5f * wheelbase;
    front.m_steers = true;
    front.m_isDriven = recipe.m_drive != Drive::REAR;
    Axle& rear = frame.m_axles[1];
    rear.m_along = -0.5f * wheelbase;
    rear.m_isDriven = recipe.m_drive != Drive::FRONT;
    rear.m_isTwin = frame.m_rear == RearKind::BOX;
}

/// Sets the wheels as far out as the arches reach.
void spreadWheels(VehicleFrame& frame, const VehicleRecipe& recipe) {
    for (std::size_t index = 0; index < frame.m_axleCount; ++index) {
        Axle& axle = frame.m_axles[index];
        const float body = axle.m_isTwin ? frame.m_halfWidth : frame.halfWidthAt(axle.m_along);
        const float outer = body + frame.m_flare - TUCK * (1.0f - recipe.m_track);
        axle.m_across = outer - 0.5f * axle.m_tyreWidth - (axle.m_isTwin ? 0.5f * axle.m_tyreWidth + TWIN_GAP : 0.0f);
    }
}

void layWaist(VehicleFrame& frame, const VehicleRecipe& recipe, const StyleMeasures& style) {
    const float front = 0.08f * recipe.m_bonnetHeight;
    const float rear = 0.08f * recipe.m_bootHeight;
    const float radius = frame.frontAxle().m_wheelRadius;
    const float lift = frame.m_sill - style.m_clearance + 0.3f * (radius - style.m_wheelRadius);
    const float overArch = radius + frame.m_archRadius + frame.m_shoulderHeight + OVER_ARCH;
    const float cowl = std::max(style.m_cowlTop + lift + 0.5f * front, overArch);
    const float belt = std::max(style.m_beltTop + lift + 0.25f * (front + rear), overArch);
    const float tail = std::max(style.m_tailTop + lift + rear, frame.m_sill + 0.45f);
    const float nose = std::max(style.m_noseTop + lift + front, frame.m_sill + 0.38f);
    const float frontAxle = frame.frontAxle().m_along;
    const float share =
        std::clamp((frontAxle - frame.m_nose) / std::min(frame.m_cowl - frame.m_nose, -0.1f), 0.0f, 1.0f);
    const float overWheel = std::max(nose + (cowl - nose) * std::sqrt(share), overArch);
    const float middle = 0.5f * (frame.m_cowl + frame.m_rearBase);
    if (frame.m_rear == RearKind::BOX) {
        frame.m_waist = Curve{
            {frame.m_hullTail, tail},
            {middle, belt},
            {std::min(frame.m_cowl, frontAxle - 0.05f), cowl},
            {frontAxle, std::max(overWheel, overArch)},
            {frame.m_nose, nose}};
        return;
    }
    const float rearAxle = frame.lastAxle().m_along;
    frame.m_waist = Curve{
        {frame.m_hullTail, tail},
        {rearAxle, std::max(0.5f * (tail + belt), overArch)},
        {middle, belt},
        {std::min(frame.m_cowl, frontAxle - 0.05f), cowl},
        {frontAxle, overWheel},
        {frame.m_nose, nose}};
}

void layCabin(VehicleFrame& frame, const VehicleRecipe& recipe, const StyleMeasures& style) {
    const float shift = 0.10f * recipe.m_cabinPlace;
    const float taller = frame.m_roofHeight / style.m_height;
    const float windscreen = style.m_windscreenRun * taller * (1.0f + 0.30f * recipe.m_windscreenRake);
    const float rear = style.m_rearRun * taller * (1.0f + 0.45f * recipe.m_rearRake);
    frame.m_cowl = std::min(
        frame.frontAxle().m_along - style.m_dash + shift + 0.12f * recipe.m_windscreenRake,
        frame.m_nose - LEAST_BONNET);
    frame.m_roofFront = frame.m_cowl - windscreen;
    const bool reachesTail = frame.m_rear == RearKind::TAILGATE || frame.m_rear == RearKind::BARN_DOORS;
    const float base = frame.lastAxle().m_along - style.m_rearBase + (reachesTail ? 0.0f : shift);
    frame.m_rearBase = reachesTail ? frame.m_hullTail + frame.m_shoulderReach + 0.02f : base;
    frame.m_roofRear = std::min(frame.m_rearBase + rear, frame.m_roofFront - LEAST_ROOF);
    frame.m_roofShare = std::clamp(style.m_roofShare - 0.07f * recipe.m_cabinTaper, 0.5f, 0.92f);
    frame.m_narrowing = style.m_narrowing;
}

/// The seams of the doors, as far apart as the arches allow, and the end of the side windows.
void laySeams(VehicleFrame& frame, const StyleMeasures& style) {
    const float front = frame.frontAxle().m_along - frame.m_archRadius - BESIDE_ARCH;
    const float lastAxle = frame.lastAxle().m_along;
    const float cabinEnd = frame.m_rear == RearKind::BOX || frame.m_rear == RearKind::BED
                               ? frame.m_hullTail + 0.16f
                               : lastAxle + frame.m_archRadius + BESIDE_ARCH;
    const float bedEnd = frame.m_rear == RearKind::BED
                             ? std::max(frame.m_rearBase + 0.14f, lastAxle + frame.m_archRadius + BESIDE_ARCH)
                             : cabinEnd;
    const float rear = std::max(cabinEnd, bedEnd);
    if (frame.m_doorsPerSide == 1) {
        const float door = std::clamp(1.28f, 0.7f, front - rear - 0.04f);
        frame.m_doorSeams = {front, front - door, front - door};
        frame.m_doorEndTop = front - door;
    } else {
        frame.m_doorSeams = {front, front - FRONT_DOOR_SHARE * (front - rear), rear};
        const bool bendsBack = frame.m_rear == RearKind::BOOT || frame.m_rear == RearKind::TAILGATE;
        frame.m_doorEndTop = bendsBack ? std::min(lastAxle + style.m_doorEnd, rear) : rear;
    }
    const float furthest = frame.m_rearBase + (frame.m_rear == RearKind::BOOT ? LEAST_REAR_PILLAR : 0.0f);
    frame.m_windowEnd = std::clamp(lastAxle - style.m_windowEnd, furthest, frame.m_doorEndTop);
    frame.m_windowEndTop = frame.m_windowEnd + style.m_windowEndRun;
}

}  // namespace

float VehicleFrame::sideShareAt(float along) const noexcept {
    const float front = (m_nose - END_ROLL - along) / std::max(m_nose - END_ROLL - frontAxle().m_along, 0.1f);
    const float rear = (along - m_hullTail - END_ROLL) / std::max(lastAxle().m_along - m_hullTail - END_ROLL, 0.1f);
    const float share = std::clamp(std::min(front, m_rear == RearKind::BOX ? 1.0f : rear), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

float VehicleFrame::shoulderHeightAt(float along) const noexcept {
    return std::lerp(std::min(END_SHOULDER, m_shoulderHeight), m_shoulderHeight, sideShareAt(along));
}

float VehicleFrame::halfWidthAt(float along) const noexcept {
    const float middle = 0.5f * (m_nose + m_hullTail);
    const float share = (along - middle) / (0.5f * (m_nose - m_hullTail));
    return m_halfWidth * (1.0f - (share > 0.0f ? m_noseTaper : m_tailTaper) * share * share);
}

float VehicleFrame::wheelbase() const noexcept {
    return frontAxle().m_along - lastAxle().m_along;
}

const Axle& VehicleFrame::frontAxle() const noexcept {
    return m_axles[0];
}

const Axle& VehicleFrame::lastAxle() const noexcept {
    return m_axles[std::max(m_axleCount, std::size_t{1}) - 1];
}

Junk::Core::Aabb VehicleFrame::extent() const noexcept {
    const AircraftMeasures& flies = m_aircraft;
    const float side = std::max({m_halfWidth, flies.m_halfSpan, flies.m_rotorRadius, flies.m_tailReach});
    const float top = std::max(
        {m_roofHeight,
         m_boat.m_mastTop.y,
         flies.m_finTop.y,
         flies.m_rotor.y,
         flies.m_tailRotor.y + flies.m_tailRotorRadius});
    const float rear =
        std::min({m_tail, flies.m_rotor.z - flies.m_rotorRadius, flies.m_tailRotor.z - flies.m_tailRotorRadius});
    const float front = std::max(m_nose, flies.m_rotor.z + flies.m_rotorRadius);
    return {.min = {-side, 0.0f, rear}, .max = {side, top, front}};
}

Junk::Core::Vec3 VehicleFrame::wheelMiddle(std::size_t axle, bool isLeft) const noexcept {
    const Axle& pair = m_axles[axle];
    return {isLeft ? pair.m_across : -pair.m_across, pair.m_wheelRadius, pair.m_along};
}

bool VehicleFrame::hasWheel(std::size_t axle, bool isLeft) const noexcept {
    return axle < m_axleCount && (isLeft || !m_axles[axle].m_isSingle);
}

float VehicleFrame::floorHeight() const noexcept {
    return m_sill + 0.10f;
}

VehicleFrame frameOf(const VehicleRecipe& recipe) {
    if (isCycle(recipe.m_body)) {
        return cycleFrameOf(recipe);
    }
    if (isBoat(recipe.m_body)) {
        return boatPlanOf(recipe).m_frame;
    }
    if (isAircraft(recipe.m_body)) {
        return aircraftPlanOf(recipe).m_frame;
    }
    const StyleMeasures& style = STYLES[static_cast<std::size_t>(recipe.m_body)];
    VehicleFrame frame = withWheels(recipe, style);
    frame.m_halfWidth = 0.5f * style.m_width * (1.0f + 0.07f * recipe.m_width);
    layAxles(frame, recipe, style);
    const float clearance =
        style.m_clearance * (1.0f + (recipe.m_clearance > 0.0f ? 0.7f : 0.35f) * recipe.m_clearance);
    frame.m_sill =
        std::max(clearance + 0.5f * (frame.frontAxle().m_wheelRadius - style.m_wheelRadius), LEAST_CLEARANCE);
    const float reach = frame.m_archRadius + LEAST_OVERHANG_ROOM;
    frame.m_nose = frame.frontAxle().m_along + std::max(style.m_frontOverhang + 0.16f * recipe.m_frontOverhang, reach);
    frame.m_tail = frame.lastAxle().m_along - std::max(style.m_rearOverhang + 0.20f * recipe.m_rearOverhang, reach);
    frame.m_hullTail = frame.m_tail;
    frame.m_shoulderReach = style.m_shoulderReach;
    frame.m_shoulderHeight = style.m_shoulderHeight;
    frame.m_hollow = 0.014f * (1.0f + 0.9f * recipe.m_shoulder);
    frame.m_noseSquareness = style.m_noseSquareness * (1.0f - 0.22f * recipe.m_noseRoundness);
    frame.m_tailSquareness = style.m_tailSquareness * (1.0f - 0.22f * recipe.m_tailRoundness);
    frame.m_noseTaper = TAPER / frame.m_noseSquareness;
    frame.m_tailTaper = TAPER / frame.m_tailSquareness;
    frame.m_noseLean = style.m_noseLean;
    frame.m_noseStep = style.m_noseStep;
    frame.m_crown = style.m_crown;
    frame.m_pressed = style.m_pressed;
    frame.m_roofFall = style.m_roofFall;
    frame.m_roofHeight = style.m_height * (1.0f + 0.085f * recipe.m_height) + frame.m_sill - style.m_clearance;
    layCabin(frame, recipe, style);
    if (frame.m_rear == RearKind::BOX) {
        frame.m_hullTail = frame.m_rearBase - frame.m_shoulderReach - CAB_REACH;
    }
    spreadWheels(frame, recipe);
    layWaist(frame, recipe, style);
    laySeams(frame, style);
    frame.m_engine = {0.0f, ENGINE_HEIGHT, 0.5f * (frame.m_nose + frame.m_cowl)};
    return frame;
}

}  // namespace MakersDozen::Vehicles
