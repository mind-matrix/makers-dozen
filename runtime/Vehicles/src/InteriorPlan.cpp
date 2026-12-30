#include "InteriorPlan.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Junk/Core/Quat.h"
#include "Seat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 X{1.0f, 0.0f, 0.0f};
/// The least height of the hips above the floor.
constexpr float HIP_HEIGHT = 0.17f;
/// How far the backs of the seats lean where there is room, and how far at least, in radians.
constexpr float FRONT_LEAN = 0.36f;
constexpr float CAB_LEAN = 0.20f;
constexpr float BACK_LEAN = 0.30f;
constexpr float LEAST_LEAN = 0.12f;
/// The rearmost corners of the head rest and of the back above the hinge, when the back is upright.
constexpr std::array REARMOST{Vec3{0.0f, 0.77f, -0.035f}, Vec3{0.0f, 0.60f, -0.065f}};
/// What is left between a seat and what is behind or beside it.
constexpr float SEAT_ROOM = 0.06f;
constexpr float WHEEL_ROOM = 0.03f;
/// How far a head rest reaches above the hips, and how far below the top of the roof it ends at least.
constexpr float HEAD_REST_TOP = 0.70f;
constexpr float ROOF_ROOM = 0.15f;
constexpr float SIDE_WALL = 0.10f;
/// How far the wall behind the seats of a van is behind its door.
constexpr float PARTITION_BEHIND = 0.18f;
/// How far the dashboard reaches back from the foot of the windscreen, and how far below the waist its top is.
constexpr float DASH_DEPTH = 0.38f;
constexpr float DASH_BELOW = 0.045f;
constexpr float COLUMN_TILT = 0.42f;

/// How far along the vehicle the inside of its cabin ends at `height`: at the wall behind the seats, and above it at a
/// rear window that slants to the end of the roof.
float cabinEndAt(const VehicleFrame& frame, float height) {
    if (frame.m_rear == RearKind::BARN_DOORS) {
        return frame.m_doorSeams[1] - PARTITION_BEHIND;
    }
    const float foot = frame.m_waist.at(frame.m_rearBase);
    const float share = std::clamp((height - foot) / (frame.m_roofHeight - foot), 0.0f, 1.0f);
    return std::lerp(frame.m_rearBase, frame.m_roofRear, share);
}

/// How far a seat at `hips` whose back leans by `lean` is short of room behind it.
float shortageBehind(const VehicleFrame& frame, const Vec3& hips, float lean) {
    float shortage = 0.0f;
    for (const Vec3& corner : REARMOST) {
        const Vec3 at = hips + SEAT_HINGE + rotate(Quat::fromAxisAngle(X, -lean), corner);
        shortage = std::max(shortage, cabinEndAt(frame, at.y) + SEAT_ROOM - at.z);
    }
    return shortage;
}

/// Leans the back of a seat as far as there is room behind it, by `most` at most, and moves its `hips` ahead by what is
/// still missing.
float settle(const VehicleFrame& frame, Vec3& hips, float most) {
    const float lean = std::max(most - shortageBehind(frame, hips, most) / REARMOST[0].y, LEAST_LEAN);
    hips.z += shortageBehind(frame, hips, lean);
    return lean;
}

float wheelRadiusOf(CabinKind kind) {
    switch (kind) {
        case CabinKind::SPORT:
            return 0.178f;
        case CabinKind::CAB:
            return 0.205f;
        case CabinKind::CAR:
        case CabinKind::RUGGED:
            break;
    }
    return 0.185f;
}

}  // namespace

InteriorPlan interiorOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    InteriorPlan plan;
    plan.m_kind = cabinKindOf(frame.m_style);
    plan.m_side = recipe.m_steersFromRight ? -1.0f : 1.0f;
    plan.m_floor = frame.floorHeight();
    plan.m_half = frame.m_halfWidth - SIDE_WALL;
    plan.m_besideWheels = frame.lastAxle().m_across - 0.5f * frame.frontAxle().m_tyreWidth - 0.10f;
    plan.m_hasPartition = frame.m_rear == RearKind::BARN_DOORS;
    plan.m_bulkhead = frame.m_cowl - 0.02f;
    plan.m_dashEdge = frame.m_cowl - DASH_DEPTH;
    plan.m_dashTop = frame.m_waist.at(frame.m_cowl - 0.3f) - DASH_BELOW;
    plan.m_end = plan.m_hasPartition                  ? frame.m_doorSeams[1] - PARTITION_BEHIND
                 : frame.m_rear == RearKind::TAILGATE ? frame.m_hullTail + 0.14f
                                                      : std::max(frame.m_rearBase + 0.045f, frame.m_hullTail + 0.10f);

    const float across = 0.42f * frame.m_halfWidth;
    const float belt = frame.m_waist.at(frame.m_doorSeams[1]);
    const float belowBelt = plan.m_kind == CabinKind::RUGGED ? 0.425f : 0.40f;
    const float hips = std::max(plan.m_floor + HIP_HEIGHT, std::min(belt - belowBelt, frame.m_roofHeight - 0.98f));
    plan.m_seatHalf = std::min(0.255f, 0.29f * frame.m_halfWidth);
    plan.m_backHeight = std::min((frame.m_roofHeight - ROOF_ROOM - hips) / HEAD_REST_TOP, 1.0f);
    plan.m_driver = {plan.m_side * across, hips, frame.m_doorSeams[1] + 0.24f};
    plan.m_frontLean = settle(frame, plan.m_driver, plan.m_kind == CabinKind::CAB ? CAB_LEAN : FRONT_LEAN);
    plan.m_passenger = plan.m_driver * Vec3{-1.0f, 1.0f, 1.0f};
    plan.m_hasBackSeat = frame.m_doorsPerSide > 1;
    plan.m_backSeat = {0.0f, hips + 0.03f, frame.m_doorSeams[2] + 0.02f};
    plan.m_backLean = settle(frame, plan.m_backSeat, BACK_LEAN);
    plan.m_backReach = std::min(0.69f * frame.m_halfWidth, plan.m_besideWheels - WHEEL_ROOM);
    plan.m_wheelRadius = wheelRadiusOf(plan.m_kind);
    plan.m_column = normalize(Vec3{0.0f, std::sin(COLUMN_TILT), -std::cos(COLUMN_TILT)});
    const float high = std::max(std::min(hips + 0.33f, plan.m_dashTop - 0.075f), hips + 0.310f);
    plan.m_steeringWheel = {plan.m_driver.x, high, std::min(plan.m_driver.z + 0.50f, plan.m_dashEdge - 0.07f)};
    return plan;
}

}  // namespace MakersDozen::Vehicles
