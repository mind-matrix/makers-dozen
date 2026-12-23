#include "MakersDozen/Creator/Soles.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How many places are kept along a foot.
constexpr std::size_t PLACES = 12;
/// How far out from the ankle a foot reaches at most, in heights of the ankle over the ground.
constexpr float WIDEST = 1.8f;

}  // namespace

float Soles::ground() const {
    float lowest = std::numeric_limits<float>::max();
    for (const std::vector<Vec3>& foot : m_points) {
        for (const Vec3& point : foot) {
            lowest = std::min(lowest, point.y);
        }
    }
    return lowest == std::numeric_limits<float>::max() ? 0.0f : lowest;
}

Soles solesOf(std::span<const Vec3> surface, const std::array<Vec3, 2>& ankles) {
    Soles soles;
    for (std::size_t side = 0; side < ankles.size(); ++side) {
        const Vec3& ankle = ankles[side];
        std::vector<Vec3> foot;
        std::ranges::copy_if(surface, std::back_inserter(foot), [&](const Vec3& point) {
            return point.y < ankle.y && std::abs(point.x - ankle.x) < ankle.y * WIDEST;
        });
        if (foot.empty()) {
            continue;
        }
        const auto [back, front] = std::ranges::minmax(foot, {}, &Vec3::z);
        const float longest = std::max(front.z - back.z, std::numeric_limits<float>::min());
        std::array<std::optional<Vec3>, PLACES> lowest{};
        for (const Vec3& point : foot) {
            const float along = (point.z - back.z) / longest * static_cast<float>(PLACES);
            std::optional<Vec3>& place = lowest[std::min(static_cast<std::size_t>(along), PLACES - 1)];
            if (!place.has_value() || point.y < place->y) {
                place = point;
            }
        }
        for (const std::optional<Vec3>& place : lowest) {
            if (place.has_value()) {
                soles.m_points[side].push_back(*place);
            }
        }
    }
    return soles;
}

}  // namespace MakersDozen::Creator
