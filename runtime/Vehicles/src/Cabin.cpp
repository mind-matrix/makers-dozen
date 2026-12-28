#include "Cabin.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far the edge of the roof bends over from the wall towards the roof.
constexpr float EDGE_TURN = 0.45f * std::numbers::pi_v<float>;
/// How far the foot of the wall is below what covers the body, and inside its edge.
constexpr float SUNK = 0.012f;
constexpr float INSIDE = 0.018f;
/// How far the windscreen and the rear window are bent back at their sides.
constexpr float WINDSCREEN_BEND = 0.17f;
constexpr float ROOF_FRONT_BEND = 0.12f;
constexpr float REAR_BEND = 0.22f;
constexpr float FLAT_BEND = 0.05f;
/// The least of the bend of the roof that is left inside its rounded edge.
constexpr float LEAST_BEND = 0.03f;
constexpr float WINDSCREEN_SQUARENESS = 3.4f;
constexpr float REAR_SQUARENESS = 3.6f;
/// How far the panes at the sides curve outwards.
constexpr float BULGE = 0.028f;
/// How far the windscreen and a slanted rear window bow outwards, against their length.
constexpr float WINDSCREEN_BOW = 0.032f;
constexpr float REAR_BOW = 0.040f;
/// How much of that is left at the pillars beside them, and how far around the corner of the cabin that fades.
constexpr float PILLAR_BOW = 0.30f;
constexpr float BOW_FADES = 0.34f;
/// The rounded edge of the roof at the sides, and at the ends of a roof that slanted panes run into.
constexpr float EDGE_REACH = 0.080f;
constexpr float EDGE_HEIGHT = 0.052f;
constexpr float END_EDGE_HEIGHT = 0.012f;
constexpr float ROOF_CROWN = 0.032f;
/// A roof shorter than this is flatter.
constexpr float CROWN_LENGTH = 1.3f;
constexpr float FRONT_FALL = 0.070f;
/// Where the roof is highest, as a share of its length from the front.
constexpr float PEAK_AT = 0.42f;
/// How often a search for a place on the wall halves what is left.
constexpr std::size_t SEARCH_STEPS = 18;
/// The first and the last place around the side where an upright line can be.
constexpr float FIRST_UPRIGHT = 1.10f;
constexpr float LAST_UPRIGHT = 1.98f;

float squared(float value) {
    return value * value;
}

}  // namespace

Cabin::Cabin(const VehicleFrame& frame, const Hull& hull) : m_frame(frame), m_hull(hull) {
    m_foot.m_front = frame.m_cowl;
    m_foot.m_frontSquareness = WINDSCREEN_SQUARENESS;
    m_foot.m_frontCorner = frame.m_cowl - WINDSCREEN_BEND;
    m_foot.m_rear = frame.m_rearBase;
    m_top.m_front = frame.m_roofFront;
    m_top.m_frontSquareness = WINDSCREEN_SQUARENESS;
    m_top.m_rear = frame.m_roofRear;
    m_edgeReach = std::min(EDGE_REACH, 0.2f * (frame.m_roofFront - frame.m_roofRear));
    const float roofLength = frame.m_roofFront - frame.m_roofRear;
    m_top.m_frontCorner = frame.m_roofFront - std::min(ROOF_FRONT_BEND, 0.3f * roofLength);
    m_roofMiddle = 0.5f * (frame.m_roofFront + frame.m_roofRear);
    m_isFastAtRear = frame.m_rear == RearKind::BOOT;
    const bool reachesTail = frame.m_rear == RearKind::TAILGATE || frame.m_rear == RearKind::BARN_DOORS;
    const bool isFlat = frame.m_rear != RearKind::BOOT && frame.m_rear != RearKind::TAILGATE;
    if (reachesTail) {
        m_foot.m_rearCorner = hull.tailCorner();
        m_foot.m_rearSquareness = frame.m_tailSquareness;
    } else {
        m_foot.m_rearCorner = frame.m_rearBase + (isFlat ? FLAT_BEND : REAR_BEND);
        m_foot.m_rearSquareness = REAR_SQUARENESS;
    }
    m_roofFall = m_isFastAtRear ? std::min(frame.m_roofFall, flowingFall()) : frame.m_roofFall;
    m_top.m_rearSquareness = m_foot.m_rearSquareness;
    const float bend = isFlat ? FLAT_BEND : std::min(REAR_BEND, m_foot.m_rearCorner - m_foot.m_rear);
    m_top.m_rearCorner =
        frame.m_roofRear + std::max(std::min(0.7f * bend, 0.3f * roofLength), m_edgeReach + LEAST_BEND);
}

Cabin::RingPoint Cabin::ringAt(const Ring& ring, float around) {
    if (around < 1.0f) {
        const CornerPoint corner = cornerAt(std::abs(around), ring.m_frontSquareness);
        return {
            ring.m_frontCorner + (ring.m_front - ring.m_frontCorner) * corner.m_along,
            std::copysign(corner.m_across, around),
            corner.m_along};
    }
    if (around > 2.0f) {
        const CornerPoint corner = cornerAt(std::abs(3.0f - around), ring.m_rearSquareness);
        return {
            ring.m_rearCorner - (ring.m_rearCorner - ring.m_rear) * corner.m_along,
            std::copysign(corner.m_across, 3.0f - around),
            -corner.m_along};
    }
    return {std::lerp(ring.m_frontCorner, ring.m_rearCorner, around - 1.0f), 1.0f, 0.0f};
}

float Cabin::flowingFall() const noexcept {
    const float behindPeak = (1.0f - PEAK_AT) * (m_frame.m_roofFront - m_frame.m_roofRear);
    const float run = m_frame.m_roofRear - m_frame.m_rearBase;
    const float height = m_frame.m_roofHeight - ROOF_CROWN - EDGE_HEIGHT - m_frame.m_waist.at(m_frame.m_rearBase);
    const float slope = height / run - 4.0f * REAR_BOW;
    return std::max(slope * behindPeak / (2.0f + behindPeak / run), 0.0f);
}

float Cabin::roofLine(float along) const noexcept {
    const float peak = std::lerp(m_frame.m_roofFront, m_frame.m_roofRear, PEAK_AT);
    const float fall = along > peak ? FRONT_FALL * squared((along - peak) / (m_frame.m_roofFront - peak))
                                    : m_roofFall * squared((peak - along) / (peak - m_frame.m_roofRear));
    return m_frame.m_roofHeight - ROOF_CROWN - EDGE_HEIGHT - fall;
}

float Cabin::roofHalfWidth(float along) const noexcept {
    const float behind = std::clamp((m_roofMiddle - along) / (m_roofMiddle - m_frame.m_roofRear), 0.0f, 1.0f);
    return m_frame.m_roofShare * m_frame.halfWidthAt(along) * (1.0f - m_frame.m_narrowing * squared(behind));
}

float Cabin::edgeHeight(const RingPoint& top) const noexcept {
    const bool isUpright = top.m_outAlong < 0.0f && !m_isFastAtRear;
    return isUpright ? EDGE_HEIGHT : std::lerp(EDGE_HEIGHT, END_EDGE_HEIGHT, squared(top.m_outAlong));
}

float Cabin::bowAt(float around) const noexcept {
    const bool isAhead = around < 1.5f;
    if (!isAhead && !m_isFastAtRear) {
        return 0.0f;
    }
    const float fromMiddle = std::abs(isAhead ? around : 3.0f - around);
    const float left = fromMiddle < 1.0f ? std::lerp(1.0f, PILLAR_BOW, squared(fromMiddle))
                                         : PILLAR_BOW * squared(std::max(1.0f - (fromMiddle - 1.0f) / BOW_FADES, 0.0f));
    return left * (isAhead ? WINDSCREEN_BOW : REAR_BOW);
}

Vec3 Cabin::place(float around, float up) const {
    const RingPoint foot = ringAt(m_foot, around);
    const RingPoint top = ringAt(m_top, around);
    const float footWide = m_frame.halfWidthAt(foot.m_along) - m_frame.m_shoulderReach - INSIDE;
    const float footAcross = foot.m_across * footWide;
    const float rounding = edgeHeight(top);
    const float topHeight = roofLine(top.m_along) + EDGE_HEIGHT - rounding;
    const Vec3 low{footAcross, m_hull.cover(footAcross, foot.m_along).m_position.y - SUNK, foot.m_along};
    const Vec3 high{top.m_across * roofHalfWidth(top.m_along), topHeight, top.m_along};
    const float share = std::min(up, 1.0f);
    const float curve = 4.0f * share * (1.0f - share);
    const Vec3 slope{0.0f, high.y - low.y, high.z - low.z};
    const float ahead = around < 1.5f ? 1.0f : -1.0f;
    const Vec3 outwards = normalize(Vec3{0.0f, -ahead * slope.z, ahead * slope.y});
    Vec3 point = lerp(low, high, share) + outwards * (curve * bowAt(around) * length(slope));
    point.x += curve * BULGE * foot.m_across;
    if (up > 1.0f) {
        const float bend = EDGE_TURN * (up - 1.0f);
        const float over = m_edgeReach * (1.0f - std::cos(bend)) / (1.0f - std::cos(EDGE_TURN));
        point.x -= over * top.m_across;
        point.z -= over * top.m_outAlong;
        point.y = roofLine(point.z) + EDGE_HEIGHT - rounding * (1.0f - std::sin(bend) / std::sin(EDGE_TURN));
    }
    return point;
}

SheetPoint Cabin::wall(float around, float up, bool isEdge) const {
    const Vec3 point = place(around, up);
    const float middle = std::clamp(point.z, m_top.m_rearCorner, m_top.m_frontCorner);
    const Vec3 outwards{point.x, 0.2f, 1.5f * (point.z - middle)};
    return surfacePoint(
        [this](float u, float v) { return place(u, v); },
        around,
        up,
        {-0.5f, 3.5f},
        isEdge ? Stretch{1.0f, 2.0f} : Stretch{0.0f, 1.0f},
        outwards);
}

SheetPoint Cabin::wall(float around, float up) const {
    return wall(around, up, up > 1.0f);
}

Vec3 Cabin::edge(float around) const {
    return place(around, 2.0f);
}

float Cabin::roofHeight(float across, float along) const {
    const float wide = std::min(std::abs(across) / (roofHalfWidth(along) - m_edgeReach), 1.0f);
    const float middle = 0.5f * (m_top.m_front + m_top.m_rear);
    const bool isFront = along > middle;
    const float corner = isFront ? m_top.m_frontCorner : m_top.m_rearCorner;
    const float longest = (isFront ? m_top.m_front - m_edgeReach : m_top.m_rear + m_edgeReach) - corner;
    const float power = isFront ? m_top.m_frontSquareness : m_top.m_rearSquareness;
    const float end = corner + longest * std::pow(1.0f - std::pow(wide, power), 1.0f / power);
    const float far = std::min((along - middle) / (end - middle), 1.0f);
    const float crown = ROOF_CROWN * std::min((m_top.m_front - m_top.m_rear) / CROWN_LENGTH, 1.0f);
    return roofLine(along) + EDGE_HEIGHT + crown * (1.0f - squared(wide)) * (1.0f - squared(far));
}

SheetPoint Cabin::roof(float across, float along) const {
    return surfacePoint(
        [this](float x, float z) { return Vec3{x, roofHeight(x, z), z}; },
        across,
        along,
        {across - 1.0f, across + 1.0f},
        {along - 1.0f, along + 1.0f},
        {0.0f, 1.0f, 0.0f});
}

float Cabin::aroundAtTop(float along) const noexcept {
    return 1.0f + (m_top.m_frontCorner - along) / (m_top.m_frontCorner - m_top.m_rearCorner);
}

float Cabin::aroundAt(float along, float up) const {
    float ahead = 1.0f;
    float behind = 2.0f;
    for (std::size_t step = 0; step < SEARCH_STEPS; ++step) {
        const float between = 0.5f * (ahead + behind);
        (place(between, up).z > along ? ahead : behind) = between;
    }
    return 0.5f * (ahead + behind);
}

Curve Cabin::upright(float foot, float top) const {
    const auto onSide = [this](float along, float up) {
        return std::clamp(along, place(LAST_UPRIGHT, up).z, place(FIRST_UPRIGHT, up).z);
    };
    const float low = onSide(foot, 0.0f);
    const float high = onSide(top, 1.0f);
    const auto knot = [&](float up) { return Curve::Knot{up, aroundAt(std::lerp(low, high, up), up)}; };
    return Curve{
        knot(0.0f),
        knot(0.2f),
        knot(0.4f),
        knot(0.55f),
        knot(0.68f),
        knot(0.78f),
        knot(0.86f),
        knot(0.92f),
        knot(0.97f),
        knot(1.0f)};
}

float Cabin::footAlong(float across, float middle) const {
    float inner = middle;
    float outer = middle < 1.0f ? 1.0f : 2.0f;
    for (std::size_t step = 0; step < SEARCH_STEPS; ++step) {
        const float between = 0.5f * (inner + outer);
        (place(between, 0.0f).x < across ? inner : outer) = between;
    }
    return place(0.5f * (inner + outer), 0.0f).z;
}

float Cabin::windscreenFoot(float across) const {
    return footAlong(across, 0.0f);
}

float Cabin::rearWindowFoot(float across) const {
    return footAlong(across, 3.0f);
}

float Cabin::footFront() const noexcept {
    return m_foot.m_frontCorner;
}

float Cabin::topFront() const noexcept {
    return m_top.m_frontCorner;
}

float Cabin::footRear() const noexcept {
    return m_foot.m_rearCorner;
}

}  // namespace MakersDozen::Vehicles
