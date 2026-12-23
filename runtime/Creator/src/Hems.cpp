#include "MakersDozen/Creator/Hems.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How high over the ground trousers count as reaching the ankles, in heights of the ankle.
constexpr float HIGHEST = 3.0f;
/// How far over the end of a leg its width is measured, in metres.
constexpr float WIDTH_UP_TO = 0.03f;
/// How far outside of the cloth a point still counts as inside, in metres.
constexpr float OUTSIDE = 0.012f;

}  // namespace

Hems::Hems(std::span<const Vec3> trousers, const std::array<Vec3, 2>& ankles) : m_ankles(ankles) {
    const auto eachPoint = [&](const auto& visit) {
        for (const Vec3& point : trousers) {
            const std::size_t side = sideOf(point);
            if (point.y < m_ankles[side].y * HIGHEST) {
                visit(m_ends[side][directionOf(side, point)], side, point);
            }
        }
    };
    eachPoint([](End& end, std::size_t, const Vec3& point) { end.m_height = std::min(end.m_height, point.y); });
    eachPoint([&](End& end, std::size_t side, const Vec3& point) {
        if (point.y < end.m_height + WIDTH_UP_TO) {
            end.m_radius = std::max(end.m_radius, radiusOf(side, point));
        }
    });
}

bool Hems::hides(const Vec3& point) const {
    const std::size_t side = sideOf(point);
    const End& end = m_ends[side][directionOf(side, point)];
    return point.y > end.m_height && radiusOf(side, point) < end.m_radius + OUTSIDE;
}

float Hems::cover(const Vec3& point, float reach) const {
    const float lowest = std::ranges::min(m_ends[sideOf(point)], {}, &End::m_height).m_height;
    return std::clamp((point.y - lowest) / reach + 1.0f, 0.0f, 1.0f);
}

std::size_t Hems::sideOf(const Vec3& point) const {
    return std::abs(point.x - m_ankles[0].x) < std::abs(point.x - m_ankles[1].x) ? 0 : 1;
}

std::size_t Hems::directionOf(std::size_t side, const Vec3& point) const {
    const float turn =
        std::atan2(point.x - m_ankles[side].x, point.z - m_ankles[side].z) * 0.5f * std::numbers::inv_pi_v<float>;
    const auto directions = static_cast<float>(DIRECTIONS);
    return std::min(static_cast<std::size_t>((turn - std::floor(turn)) * directions), DIRECTIONS - 1);
}

float Hems::radiusOf(std::size_t side, const Vec3& point) const {
    return std::hypot(point.x - m_ankles[side].x, point.z - m_ankles[side].z);
}

}  // namespace MakersDozen::Creator
