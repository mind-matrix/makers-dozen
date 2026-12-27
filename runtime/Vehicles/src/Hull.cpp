#include "Hull.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// Which way the shoulder leans where it begins at the sides, and where it ends at what covers the body.
constexpr float SHOULDER_LEAN = 0.42f;
constexpr float SHOULDER_TURN = 0.47f * std::numbers::pi_v<float>;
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
/// Where the wall is hollowest, below the line under the shoulder, as a share of its height.
/// How much higher the middle of a bonnet is pressed, between which shares of its half width it rises, and over what
/// length that ends towards the windscreen.
constexpr float PRESSED_HEIGHT = 0.017f;
constexpr float PRESSED_FROM = 0.52f;
constexpr float PRESSED_TO = 0.66f;
constexpr float PRESSED_FADES = 0.22f;
constexpr float HOLLOW_AT = 0.20f;
/// The feet of the doors draw in by this much, above sills that stand out again.
constexpr float DOOR_FOOT = 0.022f;
constexpr float DOOR_FOOT_AT = 0.21f;
constexpr float DOOR_FOOT_ABOVE = 0.20f;
constexpr float DOOR_FOOT_BELOW = 0.075f;
/// The height at which the nose reaches furthest, as a share of the wall's.
constexpr float BUMPER_AT = 0.36f;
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

/// How far the lower part of a side draws in.
float sideTuckAt(float up) {
    const float foot = up > DOOR_FOOT_AT ? 1.0f - smooth(DOOR_FOOT_AT, DOOR_FOOT_AT + DOOR_FOOT_ABOVE, up)
                                         : smooth(DOOR_FOOT_AT - DOOR_FOOT_BELOW, DOOR_FOOT_AT, up);
    return SIDE_TUCK * squared(std::max(1.0f - up / SIDE_TUCK_HEIGHT, 0.0f)) + DOOR_FOOT * foot;
}

/// How far the wall leans back above the bumper, for a lean of 1.
float leanAt(float up) {
    return std::pow(std::max((up - BUMPER_AT) / (1.0f - BUMPER_AT), 0.0f), 1.5f);
}

/// How far the tail of a car with a boot is ahead of its bumper.
float tailStepAt(float up) {
    return TAIL_STEP * smooth(0.50f, 0.60f, up) - TAIL_LIP * smooth(0.72f, 1.0f, up);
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
    Vec3 last = place(0.0f, 1.0f);
    for (std::size_t index = 1; index < MEASURED; ++index) {
        const Vec3 next = place(step * static_cast<float>(index), 1.0f);
        m_distances[index] = m_distances[index - 1] + length(next - last);
        last = next;
    }
}

float Hull::sillAt(float along) const noexcept {
    const float nose = std::clamp((along - m_noseCorner) / (m_frame.m_nose - m_noseCorner), 0.0f, 1.0f);
    const float tail = std::clamp((m_tailCorner - along) / (m_tailCorner - m_frame.m_hullTail), 0.0f, 1.0f);
    return m_frame.m_sill + NOSE_RISE * nose * nose + TAIL_RISE * tail * tail;
}

float Hull::bulgeAt(float along, float height) const noexcept {
    float bulge = 0.0f;
    for (std::size_t index = 0; index < m_frame.m_axleCount; ++index) {
        const Axle& axle = m_frame.m_axles[index];
        if (axle.m_isTwin) {
            continue;
        }
        const float away = std::hypot(along - axle.m_along, height - m_frame.m_wheelRadius) - m_frame.m_archRadius;
        const float share = std::clamp(away / m_frame.m_flareWidth, 0.0f, 1.0f);
        bulge = std::max(bulge, m_frame.m_flare * squared(1.0f - share) * (1.0f + 2.0f * share));
    }
    return bulge;
}

Vec3 Hull::place(float around, float up) const {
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
    const float lean = SHOULDER_LEAN * isSide;
    const float bend = std::lerp(lean, SHOULDER_TURN, std::clamp(up - 1.0f, 0.0f, 1.0f));
    const float over =
        m_frame.m_shoulderReach * (std::cos(lean) - std::cos(bend)) / (std::cos(lean) - std::cos(SHOULDER_TURN));
    const float side =
        m_frame.m_hollow * hollowAt(wallUp) + std::lerp(tuckAt(wallUp), sideTuckAt(wallUp), isSide) + over;
    if (around < 1.0f) {
        along -= (m_frame.m_noseLean * leanAt(wallUp) + tuckAt(wallUp) + over) * corner.m_along;
    } else if (around > 2.0f) {
        const float step = m_frame.m_rear == RearKind::BOOT ? tailStepAt(wallUp) : 0.0f;
        along += (TAIL_LEAN * leanAt(wallUp) + tuckAt(wallUp) + step + over) * corner.m_along;
    }
    const float top = m_frame.m_waist.at(along);
    const float shoulder = m_frame.shoulderHeightAt(along);
    const float rise = (std::sin(bend) - std::sin(lean)) / (std::sin(SHOULDER_TURN) - std::sin(lean));
    const float height = std::lerp(sillAt(along), top - shoulder, wallUp) + shoulder * rise;
    const float out = m_frame.halfWidthAt(along) - side + bulgeAt(along, height);
    return {out * across, height, along};
}

SheetPoint Hull::wall(float around, float up, Side side) const {
    const float middle = around < 1.0f ? m_noseCorner : around > 2.0f ? m_tailCorner : place(around, up).z;
    const Vec3 point = place(around, up);
    const Vec3 outwards{point.x, up > 1.5f ? 0.3f : 0.0f, 1.5f * (point.z - middle)};
    const Stretch down = side == Side::WALL ? Stretch{0.0f, 1.0f} : Stretch{1.0f, 2.0f};
    return surfacePoint([this](float u, float v) { return place(u, v); }, around, up, {-1.0f, 4.0f}, down, outwards);
}

SheetPoint Hull::wall(float around, float up) const {
    return wall(around, up, up > 1.0f ? Side::SHOULDER : Side::WALL);
}

Vec3 Hull::edge(float around) const {
    return place(around, 2.0f);
}

float Hull::insideAt(float along) const noexcept {
    const bool isFront = along > m_noseCorner;
    const float corner = isFront ? m_noseCorner : m_tailCorner;
    const float end = isFront ? m_frame.m_nose - m_frame.m_noseLean : m_frame.m_hullTail + TAIL_LEAN;
    const float power = isFront ? m_frame.m_noseSquareness : m_frame.m_tailSquareness;
    const float share =
        isFront || along < m_tailCorner ? std::clamp((along - corner) / (end - corner), 0.0f, 1.0f) : 0.0f;
    const float inside = m_frame.halfWidthAt(along) - m_frame.m_hollow - TUCK;
    return inside * std::pow(1.0f - std::pow(share, power), 1.0f / power);
}

float Hull::edgeAt(float along) const noexcept {
    return m_frame.halfWidthAt(along) - m_frame.m_shoulderReach;
}

float Hull::coverHeight(float across, float along) const {
    const float wide = std::min(std::abs(across) / edgeAt(along), 1.0f);
    const float middle = 0.5f * (m_frame.m_nose + m_frame.m_hullTail);
    const bool isFront = along > middle;
    const float corner = isFront ? m_noseCorner : m_tailCorner;
    const float lean = isFront ? m_frame.m_noseLean : -TAIL_LEAN;
    const float reach = isFront ? m_frame.m_shoulderReach : -m_frame.m_shoulderReach;
    const float longest = (isFront ? m_frame.m_nose : m_frame.m_hullTail) - corner - lean - reach;
    const float power = isFront ? m_frame.m_noseSquareness : m_frame.m_tailSquareness;
    const float end = corner + longest * std::pow(1.0f - std::pow(wide, power), 1.0f / power);
    const float far = std::min((along - middle) / (end - middle), 1.0f);
    const float pressed = PRESSED_HEIGHT * smooth(PRESSED_TO, PRESSED_FROM, wide) *
                          smooth(m_frame.m_cowl, m_frame.m_cowl + PRESSED_FADES, along) * (1.0f - squared(far));
    return m_frame.m_waist.at(along) + m_frame.m_crown * (1.0f - squared(wide)) * (1.0f - squared(far)) + pressed;
}

SheetPoint Hull::cover(float across, float along) const {
    return surfacePoint(
        [this](float x, float z) { return Vec3{x, coverHeight(x, z), z}; },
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
    const Vec3 bottom = place(around, 0.0f);
    const Vec3 line = place(around, 1.0f);
    if (height <= line.y) {
        return std::max((height - bottom.y) / (line.y - bottom.y), 0.0f);
    }
    const float lean = SHOULDER_LEAN * m_frame.sideShareAt(line.z);
    const float rise = std::clamp((height - line.y) / m_frame.shoulderHeightAt(line.z), 0.0f, 1.0f);
    const float sine = std::lerp(std::sin(lean), std::sin(SHOULDER_TURN), rise);
    return 1.0f + (std::asin(sine) - lean) / (SHOULDER_TURN - lean);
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

float Hull::noseCorner() const noexcept {
    return m_noseCorner;
}

float Hull::tailCorner() const noexcept {
    return m_tailCorner;
}

}  // namespace MakersDozen::Vehicles
