#include "Fuselage.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "Junk/Core/Vec2.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// How far apart the points are whose difference gives a direction: in turns, and in metres.
constexpr float AROUND_STEP = 0.004f;
constexpr float ALONG_STEP = 0.004f;
/// How closely the rows are set where a fuselage closes, against evenly spaced ones.
constexpr float GATHERED = 2.0f;

/// The other share of an outline with these exponents where one is `share`: of its breadth where that is of its height.
float restOf(float share, float squareness) {
    return std::pow(std::max(1.0f - std::pow(share, squareness), 0.0f), 1.0f / squareness);
}

/// How much of its breadth a round end of the length `length` has `away` from its tip.
float roundedAt(float away, float length) {
    if (length <= 0.0f || away >= length) {
        return 1.0f;
    }
    const float rest = 1.0f - std::max(away, 0.0f) / length;
    return std::sqrt(std::max(1.0f - rest * rest, 0.0f));
}

}  // namespace

Fuselage::Fuselage(const FuselageLines& lines) : m_lines(lines) {
    float widest = 0.0f;
    for (const float along : evenly(lines.m_tail.m_along, lines.m_nose.m_along, 24)) {
        widest = std::max(widest, lines.m_halfWidth.at(along));
    }
    m_girth = TURN * widest;
}

float Fuselage::shareAt(float along) const {
    return std::min(
        roundedAt(m_lines.m_nose.m_along - along, m_lines.m_nose.m_length),
        roundedAt(along - m_lines.m_tail.m_along, m_lines.m_tail.m_length));
}

Vec3 Fuselage::at(float around, float along) const {
    const float share = shareAt(along);
    const float middle = 0.5f * (m_lines.m_nose.m_along + m_lines.m_tail.m_along);
    const float tip = along > middle ? m_lines.m_nose.m_height : m_lines.m_tail.m_height;
    const float waist = m_lines.m_waist.at(along);
    const float angle = TURN * around;
    const bool isUpper = std::sin(angle) >= 0.0f;
    const float squareness = (isUpper ? m_lines.m_upper : m_lines.m_lower).at(along);
    const float reach = isUpper ? m_lines.m_top.at(along) - waist : waist - m_lines.m_foot.at(along);
    const float up = std::sin(angle);
    const float aside = std::cos(angle);
    const float out =
        std::pow(std::pow(std::abs(up), squareness) + std::pow(std::abs(aside), squareness), -1.0f / squareness);
    const float height = waist + up * out * std::max(reach, 0.0f);
    return {aside * out * std::max(m_lines.m_halfWidth.at(along), 0.0f) * share, tip + (height - tip) * share, along};
}

SheetPoint Fuselage::faceAt(float around, float along) const {
    const float before = std::max(along - ALONG_STEP, m_lines.m_tail.m_along);
    const float beyond = std::min(along + ALONG_STEP, m_lines.m_nose.m_along);
    const Vec3 across = at(around + AROUND_STEP, along) - at(around - AROUND_STEP, along);
    const Vec3 ahead = at(around, beyond) - at(around, before);
    const Vec3 facing = cross(across, ahead);
    const float size = length(facing);
    const Vec3 end{0.0f, 0.0f, along > 0.5f * (m_lines.m_nose.m_along + m_lines.m_tail.m_along) ? 1.0f : -1.0f};
    return {at(around, along), size > 1.0e-9f ? facing / size : end, {along, around * m_girth}};
}

float Fuselage::aroundAt(float along, float height) const {
    const float waist = m_lines.m_waist.at(along);
    const bool isUpper = height >= waist;
    const float reach = isUpper ? m_lines.m_top.at(along) - waist : waist - m_lines.m_foot.at(along);
    const float share = std::clamp(std::abs(height - waist) / std::max(reach, 1.0e-4f), 0.0f, 1.0f);
    const float squareness = (isUpper ? m_lines.m_upper : m_lines.m_lower).at(along);
    const float around = std::atan2(share, restOf(share, squareness)) / TURN;
    return isUpper ? around : -around;
}

float Fuselage::aroundAside(float along, float aside) const {
    const float share = std::clamp(aside / std::max(m_lines.m_halfWidth.at(along), 1.0e-4f), 0.0f, 1.0f);
    return std::atan2(restOf(share, m_lines.m_upper.at(along)), share) / TURN;
}

const FuselageLines& Fuselage::lines() const noexcept {
    return m_lines;
}

float Fuselage::girth() const noexcept {
    return m_girth;
}

void Fuselage::addTo(MeshDraft& draft, const FuselageMesh& mesh) const {
    std::vector<float> rows = evenly(mesh.m_first, mesh.m_last, mesh.m_along);
    const float reach = mesh.m_last - mesh.m_first;
    const bool closesAhead = m_lines.m_nose.m_length > 0.0f && mesh.m_last >= m_lines.m_nose.m_along;
    const bool closesBehind = m_lines.m_tail.m_length > 0.0f && mesh.m_first <= m_lines.m_tail.m_along;
    for (float& row : rows) {
        const float share = (row - mesh.m_first) / reach;
        if (closesAhead) {
            row = mesh.m_last - reach * std::pow(1.0f - share, GATHERED);
        } else if (closesBehind) {
            row = mesh.m_first + reach * std::pow(share, GATHERED);
        }
    }
    const auto surface = [&](float around, float along) {
        SheetPoint point = faceAt(around, along);
        point.m_position += point.m_normal * mesh.m_proud;
        point.m_shade = mesh.m_shade;
        return point;
    };
    draft.add(Sheet{evenly(mesh.m_from, mesh.m_to, mesh.m_around), rows, surface}, mesh.m_dress);
}

SheetPlace Fuselage::laying(float proud) const {
    return [this, proud](const Vec2& place) {
        if (proud == 0.0f) {
            return at(place.y / m_girth, place.x);
        }
        const SheetPoint point = faceAt(place.y / m_girth, place.x);
        return point.m_position + point.m_normal * proud;
    };
}

Corner Fuselage::corner(float along, float height, float round) const {
    return {along, aroundAt(along, height) * m_girth, round};
}

Corner Fuselage::cornerAside(float along, float aside, float round) const {
    return {along, aroundAside(along, aside) * m_girth, round};
}

Outline acrossTop(const Outline& outline, float girth) {
    Outline other;
    for (auto corner = outline.rbegin(); corner != outline.rend(); ++corner) {
        other.push_back({corner->m_along, 0.5f * girth - corner->m_up, corner->m_round});
    }
    return other;
}

Outline drawnIn(const Outline& outline, float distance) {
    Outline inner;
    const std::size_t count = outline.size();
    const auto wayFrom = [&](std::size_t from, std::size_t to) {
        const Vec2 way{outline[to].m_along - outline[from].m_along, outline[to].m_up - outline[from].m_up};
        const float size = std::max(std::hypot(way.x, way.y), 1.0e-6f);
        return Vec2{way.x / size, way.y / size};
    };
    for (std::size_t index = 0; index < count; ++index) {
        const Vec2 before = wayFrom((index + count - 1) % count, index);
        const Vec2 after = wayFrom(index, (index + 1) % count);
        const Vec2 inwards{-before.y - after.y, before.x + after.x};
        const float size = std::max(inwards.x * inwards.x + inwards.y * inwards.y, 0.4f);
        const float reach = 2.0f * distance / size;
        inner.push_back(
            {outline[index].m_along + inwards.x * reach,
             outline[index].m_up + inwards.y * reach,
             outline[index].m_round});
    }
    return inner;
}

}  // namespace MakersDozen::Vehicles
