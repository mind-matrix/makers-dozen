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

Place placeOf(const Vec3& way) {
    const float rise = std::asin(std::clamp(way.y / std::max(length(way), NOWHERE), -1.0f, 1.0f));
    const float turn = std::atan2(way.x, way.z);
    return {
        (rise / PI + 0.5f) * static_cast<float>(DirectionMap::ROWS) - 0.5f,
        (turn / (2.0f * PI) + 1.0f) * static_cast<float>(DirectionMap::COLUMNS) - 0.5f};
}

}  // namespace

DirectionMap::DirectionMap(std::vector<float> values) : m_values(std::move(values)) {
}

std::size_t DirectionMap::cellOf(const Vec3& way) {
    const Place place = placeOf(way);
    const auto row = static_cast<std::size_t>(std::max(place.m_row + 0.5f, 0.0f));
    return std::min(row, ROWS - 1) * COLUMNS + static_cast<std::size_t>(place.m_column + 0.5f) % COLUMNS;
}

float DirectionMap::at(const Vec3& way) const {
    const Place place = placeOf(way);
    const float row = std::clamp(place.m_row, 0.0f, static_cast<float>(ROWS - 1));
    const auto low = static_cast<std::size_t>(row);
    const auto left = static_cast<std::size_t>(place.m_column);
    const auto value = [&](std::size_t atRow, std::size_t atColumn) {
        return m_values[std::min(atRow, ROWS - 1) * COLUMNS + atColumn % COLUMNS];
    };
    const float along = place.m_column - static_cast<float>(left);
    return std::lerp(
        std::lerp(value(low, left), value(low, left + 1), along),
        std::lerp(value(low + 1, left), value(low + 1, left + 1), along),
        row - static_cast<float>(low));
}

}  // namespace MakersDozen::Creator
