#include "MakersDozen/Creator/DirectionMap.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float PI = std::numbers::pi_v<float>;
constexpr float NOWHERE = 1.0e-9f;

/// Where a direction is in the grid, counted from the middle of the first cell; the column from 0 to twice around.
struct Place {
    float m_row = 0.0f;
    float m_column = 0.0f;
};

/// The angle of the point `x`, `y` from the x axis, from minus to plus half a turn, to a hundredth of a degree.
float angleOf(float y, float x) {
    const float wide = std::abs(x);
    const float high = std::abs(y);
    const float ratio = std::min(wide, high) / std::max({wide, high, NOWHERE});
    const float square = ratio * ratio;
    const float inner =
        ratio *
        (0.99997726f +
         square * (-0.33262347f +
                   square * (0.19354346f + square * (-0.11643287f + square * (0.05265332f - square * 0.01172120f)))));
    const float upper = high > wide ? PI * 0.5f - inner : inner;
    return std::copysign(x < 0.0f ? PI - upper : upper, y);
}

Place placeOf(const Vec3& way) {
    const float rise = angleOf(way.y, std::sqrt(way.x * way.x + way.z * way.z));
    const float turn = angleOf(way.x, way.z);
    return {
        (rise / PI + 0.5f) * static_cast<float>(DirectionMap::ROWS) - 0.5f,
        (turn / (2.0f * PI) + 1.0f) * static_cast<float>(DirectionMap::COLUMNS) - 0.5f};
}

/// The cells around a direction: the lower left, lower right, upper left and upper right, and how far towards the right
/// and the upper ones it is.
struct Corners {
    std::array<std::size_t, 4> m_cells{};
    float m_along = 0.0f;
    float m_up = 0.0f;
};

Corners cornersOf(const Vec3& way) {
    const Place place = placeOf(way);
    const float row = std::clamp(place.m_row, 0.0f, static_cast<float>(DirectionMap::ROWS - 1));
    const auto low = static_cast<std::size_t>(row);
    const auto left = static_cast<std::size_t>(place.m_column);
    const auto cell = [](std::size_t atRow, std::size_t atColumn) {
        return std::min(atRow, DirectionMap::ROWS - 1) * DirectionMap::COLUMNS + atColumn % DirectionMap::COLUMNS;
    };
    return {
        .m_cells = {cell(low, left), cell(low, left + 1), cell(low + 1, left), cell(low + 1, left + 1)},
        .m_along = place.m_column - static_cast<float>(left),
        .m_up = row - static_cast<float>(low)};
}

}  // namespace

DirectionMap::DirectionMap(std::vector<float> values) : m_values(std::move(values)) {
}

std::size_t DirectionMap::cellOf(const Vec3& way) {
    const Place place = placeOf(way);
    const auto row = static_cast<std::size_t>(std::max(place.m_row + 0.5f, 0.0f));
    return std::min(row, ROWS - 1) * COLUMNS + static_cast<std::size_t>(place.m_column + 0.5f) % COLUMNS;
}

std::array<std::size_t, 4> DirectionMap::cellsAround(const Vec3& way) {
    return cornersOf(way).m_cells;
}

float DirectionMap::at(const Vec3& way) const {
    const Corners corners = cornersOf(way);
    const auto value = [&](std::size_t corner) { return m_values[corners.m_cells[corner]]; };
    return std::lerp(
        std::lerp(value(0), value(1), corners.m_along), std::lerp(value(2), value(3), corners.m_along), corners.m_up);
}

}  // namespace MakersDozen::Creator
