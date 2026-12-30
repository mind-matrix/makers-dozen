#include "Hull.h"

#include <algorithm>
#include <cmath>

#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far the shoulder leans in at the sides, as a slope, and at most how much of its reach that takes up.
constexpr float SHOULDER_LEAN = 0.45f;
constexpr float SHOULDER_MOST = 0.88f;
/// How close the shoulder is to its corner under its top edge: at the ends, where it is a part of an ellipse, and at
/// the sides, where it is nearly flat below a tight bend.
constexpr float ROUND_CORNER = 0.7071f;
constexpr float TIGHT_CORNER = 2.6f;
/// The longest the corners of the nose and of the tail are, along the vehicle.
constexpr float LONGEST_NOSE = 0.80f;
constexpr float LONGEST_TAIL = 0.70f;
constexpr float BESIDE_ARCH = 0.05f;
/// How much higher the underside of the nose and of the tail is than that of the sills.
constexpr float NOSE_RISE = 0.05f;
constexpr float TAIL_RISE = 0.10f;
/// Below this share of its height the wall turns in under the body, by this much at the ends and at the sides.
constexpr float TUCK_HEIGHT = 0.22f;
constexpr float TUCK = 0.065f;
constexpr float SIDE_TUCK_HEIGHT = 0.09f;
constexpr float SIDE_TUCK = 0.030f;
/// The creases of a bonnet, from the middle: how far out they are at the windscreen and around the nose, as shares of
/// half the width of the body, how much of what is pressed into the bonnet each one falls, and over what width.
constexpr std::array<float, Hull::CREASES> CREASE_AT_COWL{0.33f, 0.64f};
constexpr std::array<float, Hull::CREASES> CREASE_AT_NOSE{0.15f, 0.47f};
constexpr std::array<float, Hull::CREASES> CREASE_FALLS{0.30f, 0.70f};
constexpr std::array<float, Hull::CREASES> CREASE_WIDTH{0.15f, 0.17f};
/// Over what length the creases end towards the windscreen.
constexpr float CREASE_FADES = 0.12f;
/// How much further the shoulder reaches back over the nose than inwards over the sides, for a bonnet that flows down
/// to its lamps.
constexpr float NOSE_REACH = 2.3f;
/// Where the wall is hollowest, below the line under the shoulder, as a share of its height.
constexpr float HOLLOW_AT = 0.16f;
/// Below the line that is pressed into them, the feet of the doors draw in by this much down to `DOOR_FOOT_AT`. The
/// sills stand out again.
constexpr float DOOR_FOOT = 0.026f;
constexpr float DOOR_FOOT_AT = 0.17f;
constexpr float DOOR_FOOT_BELOW = 0.045f;
/// The feet of the doors begin and are complete at these distances from the wheel arches, along the vehicle.
constexpr float DOOR_FOOT_FROM = 0.02f;
constexpr float DOOR_FOOT_FULL = 0.17f;
/// How much the line in the doors climbs from the middle to the rear axle, as a share of the height of the wall.
constexpr float SWAGE_CLIMB = 0.045f;
/// The height at which the nose reaches furthest, as a share of the wall's.
constexpr float BUMPER_AT = 0.36f;
/// The rounded top edge of a bumper that stands out in front of the nose.
constexpr float BUMPER_EDGE = 0.06f;
constexpr float BUMPER_ROUND = 0.020f;
/// The flares of the arches begin and are complete at these heights, as shares of the radius of a wheel.
constexpr float FLARE_FROM = 0.40f;
constexpr float FLARE_FULL = 1.25f;
/// How far the tail leans ahead towards its top.
constexpr float TAIL_LEAN = 0.05f;
/// How far the tail steps back above its bumper, and how much of that a lip at its top makes good.
constexpr float TAIL_STEP = 0.045f;
constexpr float TAIL_LIP = 0.035f;

float squared(float value) {
    return value * value;
}

/// How far the side draws in at `up`, for a hollow of 1.
float hollowAt(float up) {
    const float below = (1.0f - up) / HOLLOW_AT;
    return below * std::exp(1.0f - below) * std::clamp(up / 0.35f, 0.0f, 1.0f);
}

float smooth(float from, float to, float at) {
    const float share = std::clamp((at - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

float tuckAt(float up) {
    return TUCK * squared(std::max(1.0f - up / TUCK_HEIGHT, 0.0f));
}

/// How far the lower part of a side draws in, for feet of the doors that draw in by `footDepth`.
float sideTuckAt(float up, float footDepth) {
    const float above = std::clamp((up - DOOR_FOOT_AT) / (Hull::SWAGE - DOOR_FOOT_AT), 0.0f, 1.0f);
    const float foot =
        up > DOOR_FOOT_AT ? 1.0f - squared(above) : smooth(DOOR_FOOT_AT - DOOR_FOOT_BELOW, DOOR_FOOT_AT, up);
    return SIDE_TUCK * squared(std::max(1.0f - up / SIDE_TUCK_HEIGHT, 0.0f)) + footDepth * foot;
}

/// How far the wall leans back above the bumper, for a lean of 1.
float leanAt(float up) {
    return std::pow(std::max((up - BUMPER_AT) / (1.0f - BUMPER_AT), 0.0f), 1.5f);
}

/// How far the tail of a car with a boot is ahead of its bumper.
float tailStepAt(float up) {
    return TAIL_STEP * smooth(0.50f, 0.60f, up) - TAIL_LIP * smooth(0.72f, 1.0f, up);
}

/// How much of the climb of the line in the doors a place `up` the wall takes part in.
float climbAt(float up) {
    return up < Hull::SWAGE ? std::max((up - DOOR_FOOT_AT) / (Hull::SWAGE - DOOR_FOOT_AT), 0.0f)
                            : (1.0f - up) / (1.0f - Hull::SWAGE);
}

/// The outline of a shoulder from its foot to its top edge, as a curve that a corner between them pulls at.
struct ShoulderCurve {
    /// How far the corner is in, as a share of the reach of the shoulder. It is as high as the top edge.
    float m_corner = 0.0f;
    float m_pull = 1.0f;

    struct Place {
        float m_in = 0.0f;
        float m_rise = 0.0f;
    };

    [[nodiscard]] Place at(float share) const noexcept {
        const float foot = squared(1.0f - share);
        const float corner = 2.0f * m_pull * share * (1.0f - share);
        const float top = squared(share);
        const float all = foot + corner + top;
        return {(corner * m_corner + top) / all, (corner + top) / all};
    }

    /// The share of the way along the curve at which it is at `rise`.
    [[nodiscard]] float shareAt(float rise) const noexcept {
        if (rise >= 1.0f) {
            return 1.0f;
        }
        const float part = std::sqrt(squared(m_pull) + rise / (1.0f - rise)) - m_pull;
        return part / (1.0f + part);
    }

    [[nodiscard]] static ShoulderCurve of(const VehicleFrame& frame, float along) noexcept {
        const float isSide = frame.sideShareAt(along);
        const float lean = SHOULDER_LEAN * isSide * frame.shoulderHeightAt(along) / frame.m_shoulderReach;
        return {std::min(lean, SHOULDER_MOST), std::lerp(ROUND_CORNER, TIGHT_CORNER, isSide)};
    }
};

/// Where the lower line of the wall is, up it.
float lineAt(float around) {
    return around < 1.0f || around > 2.0f ? Hull::BUMPER_TOP : Hull::SWAGE;
}

/// The stretch up the wall that a piece of it takes up, with `up` in it.
Stretch stretchOf(float around, float up, Hull::Side side) {
    switch (side) {
        case Hull::Side::FOOT:
            return {0.0f, std::max(lineAt(around), up)};
        case Hull::Side::WALL:
            return {std::min(lineAt(around), up), 1.0f};
        case Hull::Side::SHOULDER:
            break;
    }
    return {1.0f, 2.0f};
}

}  // namespace

Hull::Hull(const VehicleFrame& frame) : m_frame(frame) {
    const float front = frame.frontAxle().m_along + frame.m_archRadius + BESIDE_ARCH;
    m_noseCorner = std::max(front, frame.m_nose - LONGEST_NOSE);
    const bool hasRearArch = frame.m_rear != RearKind::BOX;
    const float rear =
        hasRearArch ? frame.lastAxle().m_along - frame.m_archRadius - BESIDE_ARCH : frame.m_hullTail + 0.18f;
    m_tailCorner = std::min(rear, frame.m_hullTail + LONGEST_TAIL);
    const float step = 3.0f / static_cast<float>(MEASURED - 1);
    Vec3 last = place(0.0f, 1.0f, Side::WALL);
    for (std::size_t index = 1; index < MEASURED; ++index) {
        const Vec3 next = place(step * static_cast<float>(index), 1.0f, Side::WALL);
        m_distances[index] = m_distances[index - 1] + length(next - last);
        last = next;
    }
    for (std::size_t index = 0; index < CREASES; ++index) {
        Crease& crease = m_creases[index];
        crease.m_end = aroundFromNose(CREASE_AT_NOSE[index] * frame.m_halfWidth);
        crease.m_atCowl = CREASE_AT_COWL[index] * edgeAt(frame.m_cowl);
        const Vec3 end = edge(crease.m_end);
        crease.m_spread = (crease.m_atCowl - end.x) / (end.z - frame.m_cowl);
    }
}

float Hull::sillAt(float along) const noexcept {
    const float nose = std::clamp((along - m_noseCorner) / (m_frame.m_nose - m_noseCorner), 0.0f, 1.0f);
    const float tail = std::clamp((m_tailCorner - along) / (m_tailCorner - m_frame.m_hullTail), 0.0f, 1.0f);
    return m_frame.m_sill + NOSE_RISE * nose * nose + TAIL_RISE * tail * tail;
}

float Hull::heightAt(float along, float up) const {
    const float line = m_frame.m_waist.at(along) - m_frame.shoulderHeightAt(along);
    const float behind = std::clamp(-along / m_frame.frontAxle().m_along, -1.0f, 1.0f);
    const float climb = SWAGE_CLIMB * behind * m_frame.sideShareAt(along);
    return std::lerp(sillAt(along), line, up + climb * climbAt(up));
}

float Hull::footDepthAt(float along) const noexcept {
    const auto clearOf = [this](float away) {
        return smooth(DOOR_FOOT_FROM, DOOR_FOOT_FULL, away - m_frame.m_archRadius);
    };
    const Axle& last = m_frame.lastAxle();
    const float behind = last.m_isTwin ? 1.0f : clearOf(along - last.m_along);
    return DOOR_FOOT * clearOf(m_frame.frontAxle().m_along - along) * behind;
}

float Hull::bulgeAt(float along, float height) const noexcept {
    float bulge = 0.0f;
    for (std::size_t index = 0; index < m_frame.m_axleCount; ++index) {
        const Axle& axle = m_frame.m_axles[index];
        if (axle.m_isTwin) {
            continue;
        }
        const float away =
            std::hypot(along - axle.m_along, height - m_frame.frontAxle().m_wheelRadius) - m_frame.m_archRadius;
        const float share = std::clamp(away / m_frame.m_flareWidth, 0.0f, 1.0f);
        const float low = smooth(FLARE_FROM, FLARE_FULL, height / m_frame.frontAxle().m_wheelRadius);
        bulge = std::max(bulge, m_frame.m_flare * low * squared(1.0f - share) * (1.0f + 2.0f * share));
    }
    return bulge;
}

Vec3 Hull::place(float around, float up, Side side) const {
    const float wallUp = std::min(up, 1.0f);
    float along = 0.0f;
    float across = 1.0f;
    CornerPoint corner{1.0f, 0.0f};
    if (around < 1.0f) {
        corner = cornerAt(std::abs(around), m_frame.m_noseSquareness);
        along = m_noseCorner + (m_frame.m_nose - m_noseCorner) * corner.m_along;
        across = std::copysign(corner.m_across, around);
    } else if (around > 2.0f) {
        corner = cornerAt(std::abs(3.0f - around), m_frame.m_tailSquareness);
        along = m_tailCorner - (m_tailCorner - m_frame.m_hullTail) * corner.m_along;
        across = std::copysign(corner.m_across, 3.0f - around);
    } else {
        along = std::lerp(m_noseCorner, m_tailCorner, around - 1.0f);
    }
    const float isSide = m_frame.sideShareAt(along);
    const ShoulderCurve::Place shoulder = ShoulderCurve::of(m_frame, along).at(std::clamp(up - 1.0f, 0.0f, 1.0f));
    const float over = m_frame.m_shoulderReach * shoulder.m_in;
    const float inwards = m_frame.m_hollow * hollowAt(wallUp) +
                          std::lerp(tuckAt(wallUp), sideTuckAt(wallUp, footDepthAt(along)), isSide) + over;
    if (around < 1.0f) {
        const float edge = std::max(1.0f - (BUMPER_TOP - wallUp) / BUMPER_EDGE, 0.0f);
        const float step =
            side == Side::FOOT ? std::min(BUMPER_ROUND, m_frame.m_noseStep) * squared(edge) : m_frame.m_noseStep;
        along -= (m_frame.m_noseLean * leanAt(wallUp) + tuckAt(wallUp) + step + NOSE_REACH * over) * corner.m_along;
    } else if (around > 2.0f) {
        const float step = m_frame.m_rear == RearKind::BOOT ? tailStepAt(wallUp) : 0.0f;
        along += (TAIL_LEAN * leanAt(wallUp) + tuckAt(wallUp) + step + over) * corner.m_along;
    }
    const float height = heightAt(along, wallUp) + m_frame.shoulderHeightAt(along) * shoulder.m_rise;
    const float out = m_frame.halfWidthAt(along) - inwards + bulgeAt(along, height);
    return {out * across, height, along};
}

SheetPoint Hull::wall(float around, float up, Side side) const {
    const Vec3 point = place(around, up, side);
    const float middle = around < 1.0f ? m_noseCorner : around > 2.0f ? m_tailCorner : point.z;
    const Vec3 outwards{point.x, up > 1.5f ? 0.3f : 0.0f, 1.5f * (point.z - middle)};
    const auto surface = [this, side](float u, float v) { return place(u, v, side); };
    return surfacePoint(surface, around, up, {-1.0f, 4.0f}, stretchOf(around, up, side), outwards);
}

SheetPoint Hull::wall(float around, float up) const {
    return wall(around, up, up > 1.0f ? Side::SHOULDER : up > lineAt(around) ? Side::WALL : Side::FOOT);
}

Vec3 Hull::edge(float around) const {
    return place(around, 2.0f, Side::SHOULDER);
}

float Hull::insideAt(float along, float height) const {
    constexpr std::size_t STEPS = 14;
    float ahead = along > m_noseCorner ? 0.0f : along > m_tailCorner ? 1.0f : 2.0f;
    float behind = ahead + 1.0f;
    Vec3 found;
    for (std::size_t step = 0; step < STEPS; ++step) {
        const float middle = 0.5f * (ahead + behind);
        found = wall(middle, upAt(middle, height)).m_position;
        (found.z > along ? ahead : behind) = middle;
    }
    return found.x;
}

float Hull::edgeAt(float along) const noexcept {
    return m_frame.halfWidthAt(along) - m_frame.m_shoulderReach;
}

float Hull::creaseAt(std::size_t crease, float along) const noexcept {
    return m_creases[crease].m_atCowl + m_creases[crease].m_spread * (m_frame.m_cowl - along);
}

float Hull::creaseEnd(std::size_t crease) const noexcept {
    return m_creases[crease].m_end;
}

std::size_t Hull::stripAt(float across, float along) const noexcept {
    std::size_t strip = 0;
    while (strip < CREASES && std::abs(across) > creaseAt(strip, along)) {
        ++strip;
    }
    return strip;
}

float Hull::coverHeight(float across, float along, std::size_t strip) const {
    const float wide = std::min(std::abs(across) / edgeAt(along), 1.0f);
    const float middle = 0.5f * (m_frame.m_nose + m_frame.m_hullTail);
    const bool isFront = along > middle;
    const float corner = isFront ? m_noseCorner : m_tailCorner;
    const float lean = isFront ? m_frame.m_noseLean + m_frame.m_noseStep : -TAIL_LEAN;
    const float reach = isFront ? NOSE_REACH * m_frame.m_shoulderReach : -m_frame.m_shoulderReach;
    const float longest = (isFront ? m_frame.m_nose : m_frame.m_hullTail) - corner - lean - reach;
    const float power = isFront ? m_frame.m_noseSquareness : m_frame.m_tailSquareness;
    const float end = corner + longest * std::pow(1.0f - std::pow(wide, power), 1.0f / power);
    const float far = std::min((along - middle) / (end - middle), 1.0f);
    float pressed = 1.0f;
    for (std::size_t crease = 0; crease < strip; ++crease) {
        const float away = std::min((std::abs(across) - creaseAt(crease, along)) / CREASE_WIDTH[crease], 1.0f);
        pressed -= CREASE_FALLS[crease] * away * (2.0f - away);
    }
    pressed *= m_frame.m_pressed * smooth(m_frame.m_cowl, m_frame.m_cowl + CREASE_FADES, along) *
               (1.0f - squared(squared(far)));
    return m_frame.m_waist.at(along) + m_frame.m_crown * (1.0f - squared(wide)) * (1.0f - squared(far)) + pressed;
}

float Hull::coverHeight(float across, float along) const {
    return coverHeight(across, along, stripAt(across, along));
}

SheetPoint Hull::cover(float across, float along) const {
    return cover(across, along, stripAt(across, along));
}

SheetPoint Hull::cover(float across, float along, std::size_t strip) const {
    return surfacePoint(
        [this, strip](float x, float z) { return Vec3{x, coverHeight(x, z, strip), z}; },
        across,
        along,
        {across - 1.0f, across + 1.0f},
        {along - 1.0f, along + 1.0f},
        {0.0f, 1.0f, 0.0f});
}

SheetPoint Hull::coverTowards(float around, float share) const {
    const Vec3 end = edge(around);
    const float middle = around < 1.0f ? m_noseCorner : around > 2.0f ? m_tailCorner : end.z;
    return cover(end.x * share, std::lerp(middle, end.z, share));
}

float Hull::aroundAt(float along) const noexcept {
    return 1.0f + (m_noseCorner - along) / (m_noseCorner - m_tailCorner);
}

float Hull::upAt(float around, float height) const {
    constexpr std::array KNOTS{0.0f, DOOR_FOOT_AT, SWAGE, 1.0f};
    const float along = place(around, 0.5f, Side::WALL).z;
    float below = heightAt(along, 0.0f);
    for (std::size_t knot = 1; knot < KNOTS.size(); ++knot) {
        const float above = heightAt(along, KNOTS[knot]);
        if (height <= above) {
            return std::max(std::lerp(KNOTS[knot - 1], KNOTS[knot], (height - below) / (above - below)), 0.0f);
        }
        below = above;
    }
    const float rise = std::min((height - below) / m_frame.shoulderHeightAt(along), 1.0f);
    return 1.0f + ShoulderCurve::of(m_frame, along).shareAt(rise);
}

float Hull::aroundFromNose(float distance) const {
    const auto after = std::upper_bound(m_distances.begin(), m_distances.end() - 1, std::abs(distance));
    const auto index = static_cast<std::size_t>(std::max<std::ptrdiff_t>(after - m_distances.begin(), 1));
    const float share = (std::abs(distance) - m_distances[index - 1]) / (m_distances[index] - m_distances[index - 1]);
    return std::copysign(3.0f * (static_cast<float>(index - 1) + share) / static_cast<float>(MEASURED - 1), distance);
}

float Hull::aroundFromTail(float distance) const {
    const float around = aroundFromNose(m_distances.back() - std::abs(distance));
    return distance < 0.0f ? 6.0f - around : around;
}

float Hull::distanceAt(float around) const noexcept {
    const float place = std::clamp(around / 3.0f, 0.0f, 1.0f) * static_cast<float>(MEASURED - 1);
    const auto index = std::min(static_cast<std::size_t>(place), MEASURED - 2);
    return std::lerp(m_distances[index], m_distances[index + 1], place - static_cast<float>(index));
}

float Hull::archEnd(const Axle& axle, float radius, float ahead, float room) const {
    constexpr std::size_t ROUNDS = 6;
    float angle = 0.0f;
    for (std::size_t round = 0; round < ROUNDS; ++round) {
        const float along = axle.m_along + ahead * radius * std::cos(angle);
        const float foot = place(aroundAt(along), 0.0f, Side::FOOT).y + room;
        angle = std::asin(std::clamp((foot - m_frame.frontAxle().m_wheelRadius) / radius, -1.0f, 1.0f));
    }
    return angle;
}

float Hull::noseCorner() const noexcept {
    return m_noseCorner;
}

float Hull::tailCorner() const noexcept {
    return m_tailCorner;
}

}  // namespace MakersDozen::Vehicles
