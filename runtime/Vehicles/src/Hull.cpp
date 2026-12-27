#include "Hull.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far the shoulder bends over from the wall towards what covers the body.
constexpr float SHOULDER_TURN = 0.46f * std::numbers::pi_v<float>;
/// The longest the corners of the nose and of the tail are, along the vehicle.
constexpr float LONGEST_NOSE = 0.80f;
constexpr float LONGEST_TAIL = 0.70f;
constexpr float BESIDE_ARCH = 0.05f;
/// How much higher the underside of the nose and of the tail is than that of the sills.
constexpr float NOSE_RISE = 0.05f;
constexpr float TAIL_RISE = 0.10f;
/// Below this share of its height the wall turns in under the body, by this much.
constexpr float TUCK_HEIGHT = 0.22f;
constexpr float TUCK = 0.05f;
/// Where the wall is hollowest, below the line under the shoulder, as a share of its height.
constexpr float HOLLOW_AT = 0.26f;
/// The height at which the nose reaches furthest, as a share of the wall's.
constexpr float BUMPER_AT = 0.36f;
constexpr float TAIL_LEAN = 0.05f;

float squared(float value) {
    return value * value;
}

/// How far the side draws in at `up`, for a hollow of 1.
float hollowAt(float up) {
    const float below = (1.0f - up) / HOLLOW_AT;
    return below * std::exp(1.0f - below) * std::clamp(up / 0.35f, 0.0f, 1.0f);
}

float tuckAt(float up) {
    return TUCK * squared(std::max(1.0f - up / TUCK_HEIGHT, 0.0f));
}

/// How far the wall leans back above the bumper, for a lean of 1.
float leanAt(float up) {
    return std::pow(std::max((up - BUMPER_AT) / (1.0f - BUMPER_AT), 0.0f), 1.5f);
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
    const float bend = SHOULDER_TURN * std::clamp(up - 1.0f, 0.0f, 1.0f);
    const float over = m_frame.m_shoulderReach * (1.0f - std::cos(bend)) / (1.0f - std::cos(SHOULDER_TURN));
    const float side = m_frame.m_hollow * hollowAt(wallUp) + tuckAt(wallUp) + over;
    float along = 0.0f;
    float across = 1.0f;
    if (around < 1.0f) {
        const CornerPoint corner = cornerAt(std::abs(around), m_frame.m_noseSquareness);
        const float end = m_frame.m_noseLean * leanAt(wallUp) + tuckAt(wallUp) + over;
        along = m_noseCorner + (m_frame.m_nose - m_noseCorner - end) * corner.m_along;
        across = std::copysign(corner.m_across, around);
    } else if (around > 2.0f) {
        const float share = 3.0f - around;
        const CornerPoint corner = cornerAt(std::abs(share), m_frame.m_tailSquareness);
        const float end = TAIL_LEAN * leanAt(wallUp) + tuckAt(wallUp) + over;
        along = m_tailCorner - (m_tailCorner - m_frame.m_hullTail - end) * corner.m_along;
        across = std::copysign(corner.m_across, share);
    } else {
        along = std::lerp(m_noseCorner, m_tailCorner, around - 1.0f);
    }
    const float top = m_frame.m_waist.at(along);
    const float line = top - m_frame.m_shoulderHeight;
    const float height = up <= 1.0f ? std::lerp(sillAt(along), line, up)
                                    : line + m_frame.m_shoulderHeight * std::sin(bend) / std::sin(SHOULDER_TURN);
    const float out = m_frame.halfWidthAt(along) - side + bulgeAt(along, height);
    return {out * across, height, along};
}

SheetPoint Hull::wall(float around, float up, Side side) const {
    const float middle = around < 1.0f ? m_noseCorner : around > 2.0f ? m_tailCorner : place(around, up).z;
    const Vec3 point = place(around, up);
    const Vec3 outwards{point.x, up > 1.5f ? 0.3f : 0.0f, 1.5f * (point.z - middle)};
    const Stretch down = side == Side::WALL ? Stretch{0.0f, 1.0f} : Stretch{1.0f, 2.0f};
    return surfacePoint([this](float u, float v) { return place(u, v); }, around, up, {-0.5f, 3.5f}, down, outwards);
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
    return m_frame.m_waist.at(along) + m_frame.m_crown * (1.0f - squared(wide)) * (1.0f - squared(far));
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
    const float bottom = place(around, 0.0f).y;
    const float line = place(around, 1.0f).y;
    if (height <= line) {
        return std::max((height - bottom) / (line - bottom), 0.0f);
    }
    const float rise = std::clamp((height - line) / m_frame.m_shoulderHeight, 0.0f, 1.0f);
    return 1.0f + std::asin(rise * std::sin(SHOULDER_TURN)) / SHOULDER_TURN;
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
