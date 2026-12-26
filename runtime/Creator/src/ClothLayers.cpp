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
static_assert(CELL * static_cast<float>(REACH) >= ClothLayers::NEAR);
constexpr std::array<int, 5> NEAREST_FIRST{0, -1, 1, -2, 2};
constexpr float LEAST_AGREEMENT = -0.10f;
constexpr int PASSES = 2;
constexpr int SPREADS = 4;
constexpr float SPREAD_SHARE = 0.8f;
/// How much of a normal points forwards at the front of a limb.
constexpr float LEAST_FRONT = 0.55f;
constexpr float WIDEST_LIMB = 0.18f;
/// Where along a limb its thickness is measured towards either end.
constexpr std::array<std::pair<float, float>, 2> LIMB_ENDS{{{0.25f, 0.50f}, {0.70f, 0.95f}}};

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

std::optional<std::size_t> ClothLayers::nearest(const Vec3& point, const Vec3& normal, std::optional<std::size_t> guess)
    const {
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
    float closest = NEAR * NEAR;
    const auto consider = [&](std::size_t candidate) {
        const Vec3 apart = point - m_points[candidate];
        const float squared = dot(apart, apart);
        if (squared < closest && dot(m_normals[candidate], normal) > LEAST_AGREEMENT) {
            closest = squared;
            found = candidate;
        }
    };
    if (guess.has_value()) {
        consider(*guess);
    }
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
                consider(m_cellPoints[at]);
            }
        }
    }
    return found;
}

ClothLayers::Footing ClothLayers::footing(const Vec3& point, const Vec3& normal) const {
    const std::optional<std::size_t> under = m_points.empty() ? std::nullopt : nearest(point, normal, std::nullopt);
    return {.m_height = under.has_value() ? dot(point - m_points[*under], m_normals[*under]) : NEAR, .m_point = under};
}

std::vector<ClothLayers::Footing> ClothLayers::clear(
    SurfaceShape& cloth,
    std::span<const Vec3> facing,
    std::span<const std::uint32_t> corners,
    float clearance) const {
    std::vector<Footing> footings(cloth.m_positions.size());
    if (m_points.empty()) {
        return footings;
    }
    std::vector<Vec3> pushes(cloth.m_positions.size());
    for (int pass = 0; pass < PASSES; ++pass) {
        for (std::size_t at = 0; at < pushes.size(); ++at) {
            if (pass > 0 && dot(pushes[at], pushes[at]) == 0.0f) {
                continue;
            }
            const std::optional<std::size_t> guess =
                pass > 0 || at == 0 ? footings[at].m_point : footings[at - 1].m_point;
            const std::optional<std::size_t> under = nearest(cloth.m_positions[at], facing[at], guess);
            const float height =
                under.has_value() ? dot(cloth.m_positions[at] - m_points[*under], m_normals[*under]) : NEAR;
            pushes[at] = height < clearance ? m_normals[*under] * (clearance - height) : Vec3{};
            footings[at] = {.m_height = std::max(height, clearance), .m_point = under};
        }
        if (pass + 1 < PASSES) {
            spread(pushes, corners);
        }
        for (std::size_t at = 0; at < pushes.size(); ++at) {
            cloth.m_positions[at] = cloth.m_positions[at] + pushes[at];
        }
    }
    return footings;
}

ClothLimb ClothLayers::limb(const Vec3& from, const Vec3& to) const {
    const Vec3 along = to - from;
    const float size = dot(along, along);
    std::array<float, 2> thickest{};
    for (std::size_t at = 0; at < m_points.size(); ++at) {
        const Vec3 place = m_points[at] - from;
        const float share = dot(place, along) / size;
        const float far = length(place - along * share);
        if (m_normals[at].z < LEAST_FRONT || far > WIDEST_LIMB || place.x * from.x < -from.x * from.x) {
            continue;
        }
        for (std::size_t end = 0; end < thickest.size(); ++end) {
            if (share >= LIMB_ENDS[end].first && share <= LIMB_ENDS[end].second) {
                thickest[end] = std::max(thickest[end], far);
            }
        }
    }
    const float steps = (LIMB_ENDS[1].first + LIMB_ENDS[1].second - LIMB_ENDS[0].first - LIMB_ENDS[0].second) * 0.5f;
    const float slope = (thickest[1] - thickest[0]) / steps;
    const float middle = (LIMB_ENDS[0].first + LIMB_ENDS[0].second) * 0.5f;
    return {
        .m_from = from,
        .m_to = to,
        .m_fromRadius = thickest[0] - slope * middle,
        .m_toRadius = thickest[0] + slope * (1.0f - middle)};
}

}  // namespace MakersDozen::Creator
