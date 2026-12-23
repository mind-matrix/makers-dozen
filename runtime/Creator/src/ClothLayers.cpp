#include "MakersDozen/Creator/ClothLayers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <utility>

namespace MakersDozen::Creator {

namespace {

constexpr float CELL = 0.016f;
constexpr int REACH = 2;
constexpr std::array<int, 5> NEAREST_FIRST{0, -1, 1, -2, 2};
constexpr float LEAST_AGREEMENT = -0.10f;
constexpr int PASSES = 2;
constexpr int SPREADS = 4;
constexpr float SPREAD_SHARE = 0.8f;

using Junk::Core::Vec3;

int cellOf(float place) {
    return static_cast<int>(std::floor(place / CELL));
}

/// The square of the distance from `place` to the nearest side of the cell `cell`, along one axis.
float gapTo(int cell, float place) {
    const float least = static_cast<float>(cell) * CELL;
    const float gap = std::max({least - place, place - least - CELL, 0.0f});
    return gap * gap;
}

/// Lets every push reach the points around it, falling off with each step along the triangles.
void spread(std::vector<Vec3>& pushes, std::span<const std::uint32_t> corners) {
    std::vector<Vec3> sums(pushes.size());
    std::vector<float> counts(pushes.size());
    for (int step = 0; step < SPREADS; ++step) {
        std::ranges::fill(sums, Vec3{});
        std::ranges::fill(counts, 0.0f);
        for (std::size_t corner = 0; corner < corners.size(); corner += 3) {
            const std::uint32_t a = corners[corner];
            const std::uint32_t b = corners[corner + 1];
            const std::uint32_t c = corners[corner + 2];
            const Vec3 whole = pushes[a] + pushes[b] + pushes[c];
            for (const std::uint32_t at : {a, b, c}) {
                sums[at] = sums[at] + (whole - pushes[at]) * 0.5f;
                counts[at] += 1.0f;
            }
        }
        for (std::size_t at = 0; at < pushes.size(); ++at) {
            const Vec3 around = sums[at] * (SPREAD_SHARE / std::max(counts[at], 1.0f));
            if (dot(around, around) > dot(pushes[at], pushes[at])) {
                pushes[at] = around;
            }
        }
    }
}

}  // namespace

void ClothLayers::add(const SurfaceShape& shape) {
    m_points.insert(m_points.end(), shape.m_positions.begin(), shape.m_positions.end());
    m_normals.insert(m_normals.end(), shape.m_normals.begin(), shape.m_normals.end());
    sortIntoCells();
}

void ClothLayers::sortIntoCells() {
    constexpr float MOST = std::numeric_limits<float>::max();
    m_least = {MOST, MOST, MOST};
    Vec3 most{-MOST, -MOST, -MOST};
    for (const Vec3& point : m_points) {
        m_least = {std::min(m_least.x, point.x), std::min(m_least.y, point.y), std::min(m_least.z, point.z)};
        most = {std::max(most.x, point.x), std::max(most.y, point.y), std::max(most.z, point.z)};
    }
    const Vec3 size = most - m_least;
    m_size = {cellOf(size.x) + 1, cellOf(size.y) + 1, cellOf(size.z) + 1};
    const auto cell = [&](const Vec3& point) {
        const Vec3 place = point - m_least;
        return (static_cast<std::size_t>(cellOf(place.z)) * static_cast<std::size_t>(m_size[1]) +
                static_cast<std::size_t>(cellOf(place.y))) *
                   static_cast<std::size_t>(m_size[0]) +
               static_cast<std::size_t>(cellOf(place.x));
    };
    m_cellStarts.assign(
        static_cast<std::size_t>(m_size[0]) * static_cast<std::size_t>(m_size[1]) *
                static_cast<std::size_t>(m_size[2]) +
            1,
        0);
    for (const Vec3& point : m_points) {
        ++m_cellStarts[cell(point) + 1];
    }
    std::partial_sum(m_cellStarts.begin(), m_cellStarts.end(), m_cellStarts.begin());
    m_cellPoints.resize(m_points.size());
    std::vector<std::uint32_t> next(m_cellStarts.begin(), m_cellStarts.end() - 1);
    for (std::size_t at = 0; at < m_points.size(); ++at) {
        m_cellPoints[next[cell(m_points[at])]++] = static_cast<std::uint32_t>(at);
    }
}

std::optional<std::size_t> ClothLayers::nearest(const Vec3& point, const Vec3& normal) const {
    const Vec3 place = point - m_least;
    const std::array<int, 3> middle{cellOf(place.x), cellOf(place.y), cellOf(place.z)};
    std::array<std::pair<int, int>, 3> ranges;
    for (std::size_t axis = 0; axis < ranges.size(); ++axis) {
        ranges[axis] = {std::max(middle[axis] - REACH, 0), std::min(middle[axis] + REACH, m_size[axis] - 1)};
        if (ranges[axis].first > ranges[axis].second) {
            return std::nullopt;
        }
    }
    std::optional<std::size_t> found;
    float closest = CELL * CELL * static_cast<float>(REACH * REACH);
    for (const int stepZ : NEAREST_FIRST) {
        const int z = middle[2] + stepZ;
        const float gapZ = gapTo(z, place.z);
        if (z < ranges[2].first || z > ranges[2].second || gapZ >= closest) {
            continue;
        }
        for (const int stepY : NEAREST_FIRST) {
            const int y = middle[1] + stepY;
            if (y < ranges[1].first || y > ranges[1].second || gapZ + gapTo(y, place.y) >= closest) {
                continue;
            }
            const std::size_t row =
                (static_cast<std::size_t>(z) * static_cast<std::size_t>(m_size[1]) + static_cast<std::size_t>(y)) *
                static_cast<std::size_t>(m_size[0]);
            const std::uint32_t first = m_cellStarts[row + static_cast<std::size_t>(ranges[0].first)];
            const std::uint32_t last = m_cellStarts[row + static_cast<std::size_t>(ranges[0].second) + 1];
            for (std::uint32_t at = first; at < last; ++at) {
                const std::uint32_t candidate = m_cellPoints[at];
                const Vec3 apart = point - m_points[candidate];
                const float squared = dot(apart, apart);
                if (squared < closest && dot(m_normals[candidate], normal) > LEAST_AGREEMENT) {
                    closest = squared;
                    found = candidate;
                }
            }
        }
    }
    return found;
}

void ClothLayers::clear(SurfaceShape& cloth, std::span<const std::uint32_t> corners, float clearance) const {
    if (m_points.empty()) {
        return;
    }
    std::vector<Vec3> pushes(cloth.m_positions.size());
    for (int pass = 0; pass < PASSES; ++pass) {
        for (std::size_t at = 0; at < pushes.size(); ++at) {
            const std::optional<std::size_t> under = nearest(cloth.m_positions[at], cloth.m_normals[at]);
            const float height =
                under.has_value() ? dot(cloth.m_positions[at] - m_points[*under], m_normals[*under]) : clearance;
            pushes[at] = height < clearance ? m_normals[*under] * (clearance - height) : Vec3{};
        }
        if (pass + 1 < PASSES) {
            spread(pushes, corners);
        }
        for (std::size_t at = 0; at < pushes.size(); ++at) {
            cloth.m_positions[at] = cloth.m_positions[at] + pushes[at];
        }
    }
}

}  // namespace MakersDozen::Creator
