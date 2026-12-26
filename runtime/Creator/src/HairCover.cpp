#include "MakersDozen/Creator/HairCover.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// Only every so many strands are measured, and of those every so many points, which tells the outline well enough.
constexpr std::size_t STRANDS_APART = 6;
constexpr std::size_t POINTS_APART = 2;

std::vector<float> reachesOf(const Strands& strands, const Vec3& middle) {
    std::vector<float> furthest(DirectionMap::CELLS, 0.0f);
    for (std::size_t strand = 0; strand < strands.count(); strand += STRANDS_APART) {
        const std::span<const Vec3> points = strands.strand(strand);
        for (std::size_t at = 0; at < points.size(); at += POINTS_APART) {
            const Vec3 away = points[at] - middle;
            float& cell = furthest[DirectionMap::cellOf(away)];
            cell = std::max(cell, length(away));
        }
    }
    std::vector<float> even(furthest.size());
    for (std::size_t row = 0; row < DirectionMap::ROWS; ++row) {
        for (std::size_t column = 0; column < DirectionMap::COLUMNS; ++column) {
            float sum = 0.0f;
            float count = 0.0f;
            for (std::size_t up = std::max<std::size_t>(row, 1) - 1; up <= std::min(row + 1, DirectionMap::ROWS - 1);
                 ++up) {
                for (const std::size_t along : {DirectionMap::COLUMNS - 1, std::size_t{0}, std::size_t{1}}) {
                    const float reach = furthest[up * DirectionMap::COLUMNS + (column + along) % DirectionMap::COLUMNS];
                    sum += reach;
                    count += reach > 0.0f ? 1.0f : 0.0f;
                }
            }
            even[row * DirectionMap::COLUMNS + column] = sum / std::max(count, 1.0f);
        }
    }
    return even;
}

}  // namespace

HairCover::HairCover(const Strands& strands, const Vec3& middle) : m_reaches(reachesOf(strands, middle)) {
}

float HairCover::over(const Vec3& place, const Vec3& middle) const {
    const Vec3 away = place - middle;
    return m_reaches.at(away) - length(away);
}

Vec3 HairCover::outward(const Vec3& place, const Vec3& way, const Vec3& middle, float reach) const {
    const Vec3 across = normalize(cross(std::abs(way.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}, way));
    const Vec3 up = cross(way, across);
    const auto outside = [&](const Vec3& step) {
        const Vec3 beside = place + step * reach;
        const Vec3 away = beside - middle;
        return middle + away * (std::max(m_reaches.at(away), length(away)) / length(away));
    };
    const Vec3 found = cross(outside(across) - outside(-across), outside(up) - outside(-up));
    return dot(found, way) > 0.0f ? normalize(found) : way;
}

}  // namespace MakersDozen::Creator
