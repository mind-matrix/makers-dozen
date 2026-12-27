#include "MakersDozen/Vehicles/VehicleFrame.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Vehicles {

namespace {

/// What is usual for a body style, in metres. Heights are above the ground.
struct StyleMeasures {
    RearKind m_rear = RearKind::BOOT;
    std::uint32_t m_doorsPerSide = 2;
    bool m_hasRearSideGlass = true;
    float m_wheelbase = 2.7f;
    float m_frontOverhang = 0.85f;
    float m_rearOverhang = 1.0f;
    float m_width = 1.8f;
    float m_height = 1.45f;
    float m_clearance = 0.17f;
    float m_wheelRadius = 0.33f;
    float m_rimRadius = 0.225f;
    float m_tyreWidth = 0.215f;
    float m_noseTop = 0.7f;
    float m_cowlTop = 0.93f;
    float m_beltTop = 0.95f;
    float m_tailTop = 0.96f;
    /// How far the foot of the windscreen is behind the front axle, and how far its top is behind its foot.
    float m_dash = 0.5f;
    float m_windscreenRun = 0.65f;
    /// How far the foot of the rear window is behind the last axle, and how far its top is ahead of its foot.
    float m_rearBase = 0.25f;
    float m_rearRun = 0.65f;
    float m_roofShare = 0.68f;
    float m_shoulderReach = 0.06f;
    float m_shoulderHeight = 0.075f;
    float m_noseSquareness = 2.7f;
    float m_tailSquareness = 3.2f;
    float m_noseLean = 0.08f;
    float m_crown = 0.045f;
    float m_roofFall = 0.05f;
};

constexpr std::array<StyleMeasures, static_cast<std::size_t>(BodyStyle::COUNT)> STYLES{{
    {.m_doorsPerSide = 1,
     .m_wheelbase = 2.55f,
     .m_frontOverhang = 0.88f,
     .m_rearOverhang = 0.95f,
     .m_width = 1.90f,
     .m_height = 1.27f,
     .m_clearance = 0.13f,
     .m_wheelRadius = 0.345f,
     .m_rimRadius = 0.250f,
     .m_tyreWidth = 0.255f,
     .m_noseTop = 0.62f,
     .m_cowlTop = 0.86f,
     .m_beltTop = 0.88f,
     .m_tailTop = 0.93f,
     .m_dash = 0.64f,
     .m_windscreenRun = 0.66f,
     .m_rearBase = 0.42f,
     .m_rearRun = 1.02f,
     .m_roofShare = 0.63f,
     .m_shoulderReach = 0.075f,
     .m_noseSquareness = 2.5f,
     .m_tailSquareness = 2.9f,
     .m_noseLean = 0.13f,
     .m_roofFall = 0.09f},
    {.m_wheelbase = 2.80f,
     .m_frontOverhang = 0.86f,
     .m_rearOverhang = 1.05f,
     .m_width = 1.83f,
     .m_height = 1.44f,
     .m_dash = 0.52f,
     .m_windscreenRun = 0.64f,
     .m_rearBase = 0.40f,
     .m_rearRun = 0.66f},
    {.m_rear = RearKind::TAILGATE,
     .m_wheelbase = 2.60f,
     .m_frontOverhang = 0.84f,
     .m_rearOverhang = 0.76f,
     .m_width = 1.79f,
     .m_height = 1.47f,
     .m_wheelRadius = 0.32f,
     .m_noseTop = 0.74f,
     .m_cowlTop = 0.96f,
     .m_beltTop = 0.97f,
     .m_tailTop = 1.0f,
     .m_dash = 0.46f,
     .m_windscreenRun = 0.62f,
     .m_rearBase = 0.66f,
     .m_rearRun = 0.40f,
     .m_roofShare = 0.71f,
     .m_shoulderReach = 0.05f},
    {.m_rear = RearKind::TAILGATE,
     .m_wheelbase = 2.80f,
     .m_frontOverhang = 0.86f,
     .m_rearOverhang = 1.05f,
     .m_width = 1.84f,
     .m_height = 1.48f,
     .m_dash = 0.58f,
     .m_windscreenRun = 0.68f,
     .m_rearBase = 0.94f,
     .m_rearRun = 0.42f,
     .m_roofShare = 0.71f,
     .m_shoulderReach = 0.05f},
    {.m_rear = RearKind::TAILGATE,
     .m_wheelbase = 2.78f,
     .m_frontOverhang = 0.86f,
     .m_rearOverhang = 0.88f,
     .m_width = 1.94f,
     .m_height = 1.76f,
     .m_clearance = 0.25f,
     .m_wheelRadius = 0.385f,
     .m_rimRadius = 0.250f,
     .m_tyreWidth = 0.255f,
     .m_noseTop = 0.98f,
     .m_cowlTop = 1.13f,
     .m_beltTop = 1.15f,
     .m_tailTop = 1.17f,
     .m_dash = 0.56f,
     .m_windscreenRun = 0.52f,
     .m_rearBase = 0.78f,
     .m_rearRun = 0.24f,
     .m_roofShare = 0.74f,
     .m_shoulderReach = 0.05f,
     .m_noseSquareness = 3.6f,
     .m_tailSquareness = 4.2f,
     .m_noseLean = 0.04f,
     .m_crown = 0.035f,
     .m_roofFall = 0.03f},
    {.m_rear = RearKind::BED,
     .m_wheelbase = 3.25f,
     .m_frontOverhang = 0.90f,
     .m_rearOverhang = 1.20f,
     .m_width = 1.96f,
     .m_height = 1.80f,
     .m_clearance = 0.27f,
     .m_wheelRadius = 0.395f,
     .m_rimRadius = 0.235f,
     .m_tyreWidth = 0.265f,
     .m_noseTop = 1.02f,
     .m_cowlTop = 1.16f,
     .m_beltTop = 1.17f,
     .m_tailTop = 1.17f,
     .m_dash = 0.56f,
     .m_windscreenRun = 0.56f,
     .m_rearBase = -0.78f,
     .m_rearRun = 0.12f,
     .m_roofShare = 0.74f,
     .m_shoulderReach = 0.045f,
     .m_noseSquareness = 4.0f,
     .m_tailSquareness = 6.5f,
     .m_noseLean = 0.03f,
     .m_crown = 0.035f,
     .m_roofFall = 0.03f},
    {.m_rear = RearKind::BARN_DOORS,
     .m_doorsPerSide = 1,
     .m_hasRearSideGlass = false,
     .m_wheelbase = 3.15f,
     .m_frontOverhang = 0.92f,
     .m_rearOverhang = 0.98f,
     .m_width = 1.96f,
     .m_height = 2.02f,
     .m_clearance = 0.20f,
     .m_wheelRadius = 0.345f,
     .m_rimRadius = 0.210f,
     .m_noseTop = 0.96f,
     .m_cowlTop = 1.17f,
     .m_beltTop = 1.18f,
     .m_tailTop = 1.18f,
     .m_dash = 0.12f,
     .m_windscreenRun = 0.72f,
     .m_rearBase = 0.90f,
     .m_rearRun = 0.06f,
     .m_roofShare = 0.86f,
     .m_shoulderReach = 0.030f,
     .m_shoulderHeight = 0.055f,
     .m_noseSquareness = 3.0f,
     .m_tailSquareness = 7.0f,
     .m_noseLean = 0.10f,
     .m_roofFall = 0.02f},
    {.m_rear = RearKind::BOX,
     .m_doorsPerSide = 1,
     .m_hasRearSideGlass = false,
     .m_wheelbase = 4.10f,
     .m_frontOverhang = 0.98f,
     .m_rearOverhang = 1.55f,
     .m_width = 2.10f,
     .m_height = 2.28f,
     .m_clearance = 0.32f,
     .m_wheelRadius = 0.42f,
     .m_rimRadius = 0.250f,
     .m_tyreWidth = 0.235f,
     .m_noseTop = 1.10f,
     .m_cowlTop = 1.36f,
     .m_beltTop = 1.38f,
     .m_tailTop = 1.38f,
     .m_dash = 0.10f,
     .m_windscreenRun = 0.58f,
     .m_rearBase = -2.18f,
     .m_rearRun = 0.05f,
     .m_roofShare = 0.86f,
     .m_shoulderReach = 0.030f,
     .m_shoulderHeight = 0.055f,
     .m_noseSquareness = 4.2f,
     .m_tailSquareness = 8.0f,
     .m_noseLean = 0.05f,
     .m_roofFall = 0.015f},
}};

/// The room between a tyre and the edge of its arch, for the wheel to travel in.
constexpr float ARCH_ROOM = 0.048f;
/// How much metal there is at least between an arch and the shoulder above it, and between an arch and a door.
constexpr float OVER_ARCH = 0.035f;
constexpr float BESIDE_ARCH = 0.062f;
/// The cab of a lorry ends this far behind the foot of its rear window.
constexpr float CAB_REACH = 0.06f;
constexpr float LEAST_CABIN = 0.24f;
/// How far the tyres are behind the edges of the arches.
constexpr float TUCK = 0.022f;
/// Half the gap between two tyres next to each other.
constexpr float TWIN_GAP = 0.02f;
/// How much a body of the squareness 1 would draw in towards its ends.
constexpr float TAPER = 0.15f;
/// The least height of the sills above the ground.
constexpr float LEAST_CLEARANCE = 0.085f;
constexpr float LEAST_OVERHANG_ROOM = 0.22f;

/// The bonnet of a one-box body starts this far ahead of the windscreen at least.
constexpr float LEAST_BONNET = 0.30f;

VehicleFrame withWheels(const VehicleRecipe& recipe, const StyleMeasures& style) {
    VehicleFrame frame;
    frame.m_style = recipe.m_body;
    frame.m_rear = style.m_rear;
    frame.m_doorsPerSide = style.m_doorsPerSide;
    frame.m_hasRearSideGlass = style.m_hasRearSideGlass;
    const float size = 1.0f + 0.10f * recipe.m_wheelSize;
    frame.m_wheelRadius = style.m_wheelRadius * size;
    frame.m_rimRadius = std::clamp(
        style.m_rimRadius * size * (1.0f - 0.16f * recipe.m_tyreHeight),
        frame.m_wheelRadius * 0.45f,
        frame.m_wheelRadius * 0.84f);
    frame.m_tyreWidth = style.m_tyreWidth * (1.0f + 0.25f * recipe.m_tyreWidth);
    frame.m_archRadius = frame.m_wheelRadius + ARCH_ROOM + 0.02f * std::max(recipe.m_clearance, 0.0f);
    frame.m_flare = 0.020f + 0.018f * recipe.m_arches + 0.022f * std::max(recipe.m_arches, 0.0f);
    return frame;
}

void layAxles(VehicleFrame& frame, const VehicleRecipe& recipe, const StyleMeasures& style) {
    const float wheelbase = style.m_wheelbase * (1.0f + 0.12f * recipe.m_length);
    frame.m_axles[0] = {.m_along = 0.5f * wheelbase, .m_steers = true, .m_isDriven = recipe.m_drive != Drive::REAR};
    frame.m_axles[1] = {
        .m_along = -0.5f * wheelbase,
        .m_isDriven = recipe.m_drive != Drive::FRONT,
        .m_isTwin = frame.m_rear == RearKind::BOX};
}

/// Sets the wheels as far out as the arches reach.
void spreadWheels(VehicleFrame& frame, const VehicleRecipe& recipe) {
    for (std::size_t index = 0; index < frame.m_axleCount; ++index) {
        Axle& axle = frame.m_axles[index];
        const float body = axle.m_isTwin ? frame.m_halfWidth : frame.halfWidthAt(axle.m_along);
        const float outer = body + frame.m_flare - TUCK * (1.0f - recipe.m_track);
        axle.m_across = outer - 0.5f * frame.m_tyreWidth - (axle.m_isTwin ? 0.5f * frame.m_tyreWidth + TWIN_GAP : 0.0f);
    }
}

void layWaist(VehicleFrame& frame, const VehicleRecipe& recipe, const StyleMeasures& style) {
    const float front = 0.08f * recipe.m_bonnetHeight;
    const float rear = 0.08f * recipe.m_bootHeight;
    const float lift = frame.m_sill - style.m_clearance + 0.3f * (frame.m_wheelRadius - style.m_wheelRadius);
    const float overArch = frame.m_wheelRadius + frame.m_archRadius + frame.m_shoulderHeight + OVER_ARCH;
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
    frame.m_roofRear = std::min(frame.m_rearBase + rear, frame.m_roofFront - LEAST_CABIN);
    frame.m_roofShare = std::clamp(style.m_roofShare - 0.07f * recipe.m_cabinTaper, 0.5f, 0.92f);
}

/// The seams of the doors, as far apart as the arches allow.
void laySeams(VehicleFrame& frame) {
    const float front = frame.frontAxle().m_along - frame.m_archRadius - BESIDE_ARCH;
    const float cabinEnd = frame.m_rear == RearKind::BOX || frame.m_rear == RearKind::BED
                               ? frame.m_hullTail + 0.16f
                               : frame.lastAxle().m_along + frame.m_archRadius + BESIDE_ARCH;
    const float bedEnd = frame.m_rear == RearKind::BED ? frame.m_rearBase + 0.14f : cabinEnd;
    const float rear = std::max(cabinEnd, bedEnd);
    if (frame.m_doorsPerSide == 1) {
        const float door = std::clamp(1.28f, 0.7f, front - rear - 0.04f);
        frame.m_doorSeams = {front, front - door, front - door};
        return;
    }
    frame.m_doorSeams = {front, front - 0.53f * (front - rear), rear};
}

}  // namespace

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
    return m_axles[m_axleCount - 1];
}

Junk::Core::Vec3 VehicleFrame::wheelMiddle(std::size_t axle, bool isLeft) const noexcept {
    const Axle& pair = m_axles[axle];
    return {isLeft ? pair.m_across : -pair.m_across, m_wheelRadius, pair.m_along};
}

float VehicleFrame::floorHeight() const noexcept {
    return m_sill + 0.10f;
}

VehicleFrame frameOf(const VehicleRecipe& recipe) {
    const StyleMeasures& style = STYLES[static_cast<std::size_t>(recipe.m_body)];
    VehicleFrame frame = withWheels(recipe, style);
    frame.m_halfWidth = 0.5f * style.m_width * (1.0f + 0.07f * recipe.m_width);
    layAxles(frame, recipe, style);
    const float clearance =
        style.m_clearance * (1.0f + (recipe.m_clearance > 0.0f ? 0.7f : 0.35f) * recipe.m_clearance);
    frame.m_sill = std::max(clearance + 0.5f * (frame.m_wheelRadius - style.m_wheelRadius), LEAST_CLEARANCE);
    const float reach = frame.m_archRadius + LEAST_OVERHANG_ROOM;
    frame.m_nose = frame.frontAxle().m_along + std::max(style.m_frontOverhang + 0.16f * recipe.m_frontOverhang, reach);
    frame.m_tail = frame.lastAxle().m_along - std::max(style.m_rearOverhang + 0.20f * recipe.m_rearOverhang, reach);
    frame.m_hullTail = frame.m_tail;
    frame.m_shoulderReach = style.m_shoulderReach;
    frame.m_shoulderHeight = style.m_shoulderHeight;
    frame.m_hollow = 0.018f * (1.0f + 0.9f * recipe.m_shoulder);
    frame.m_noseSquareness = style.m_noseSquareness * (1.0f - 0.22f * recipe.m_noseRoundness);
    frame.m_tailSquareness = style.m_tailSquareness * (1.0f - 0.22f * recipe.m_tailRoundness);
    frame.m_noseTaper = TAPER / frame.m_noseSquareness;
    frame.m_tailTaper = TAPER / frame.m_tailSquareness;
    frame.m_noseLean = style.m_noseLean;
    frame.m_crown = style.m_crown;
    frame.m_roofFall = style.m_roofFall;
    frame.m_roofHeight = style.m_height * (1.0f + 0.085f * recipe.m_height) + frame.m_sill - style.m_clearance;
    layCabin(frame, recipe, style);
    if (frame.m_rear == RearKind::BOX) {
        frame.m_hullTail = frame.m_rearBase - frame.m_shoulderReach - CAB_REACH;
    }
    spreadWheels(frame, recipe);
    layWaist(frame, recipe, style);
    laySeams(frame);
    return frame;
}

}  // namespace MakersDozen::Vehicles
