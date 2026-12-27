#include "SheetMesh.h"

#include <algorithm>
#include <utility>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// The most of the way to the next point that a side draws back.
constexpr float MOST_DRAWN_BACK = 0.45f;
/// The least square of a distance, in square metres, that has a direction.
constexpr float LEAST_APART = 1.0e-10f;

}  // namespace

Sheet::Sheet(std::span<const float> columns, std::span<const float> rows, const Surface& surface) :
        m_columns(columns.size()), m_rows(rows.size()) {
    m_points.reserve(m_columns * m_rows);
    for (const float row : rows) {
        for (const float column : columns) {
            m_points.push_back(surface(column, row));
        }
    }
}

std::size_t Sheet::columnCount() const noexcept {
    return m_columns;
}

std::size_t Sheet::rowCount() const noexcept {
    return m_rows;
}

const SheetPoint& Sheet::at(std::size_t column, std::size_t row) const noexcept {
    return m_points[row * m_columns + column];
}

SheetPoint& Sheet::at(std::size_t column, std::size_t row) noexcept {
    return m_points[row * m_columns + column];
}

Sheet::Border Sheet::border(SheetSide side) const {
    const bool isRow = side == SheetSide::FIRST_ROW || side == SheetSide::LAST_ROW;
    const bool isFirst = side == SheetSide::FIRST_ROW || side == SheetSide::FIRST_COLUMN;
    const std::size_t across = isRow ? m_rows : m_columns;
    const std::size_t edge = isFirst ? 0 : across - 1;
    Border border;
    for (std::size_t index = 0; index < (isRow ? m_columns : m_rows); ++index) {
        const SheetPoint& point = isRow ? at(index, edge) : at(edge, index);
        Vec3 outward;
        for (std::size_t step = 1; step < across && lengthSquared(outward) < LEAST_APART; ++step) {
            const std::size_t inner = isFirst ? step : edge - step;
            const Vec3 apart = point.m_position - (isRow ? at(index, inner) : at(inner, index)).m_position;
            outward = apart - point.m_normal * dot(apart, point.m_normal);
        }
        border.m_points.push_back(point);
        border.m_outward.push_back(normalize(outward));
    }
    const auto isKnown = [](const Vec3& outward) { return lengthSquared(outward) > 0.0f; };
    for (std::size_t index = 1; index < border.m_outward.size(); ++index) {
        if (!isKnown(border.m_outward[index])) {
            border.m_outward[index] = border.m_outward[index - 1];
        }
    }
    const auto known = std::ranges::find_if(border.m_outward, isKnown);
    if (known != border.m_outward.end()) {
        std::fill(border.m_outward.begin(), known, *known);
    }
    return border;
}

void Sheet::drawBack(SheetSide side, float distance) {
    const bool isRow = side == SheetSide::FIRST_ROW || side == SheetSide::LAST_ROW;
    const bool isFirst = side == SheetSide::FIRST_ROW || side == SheetSide::FIRST_COLUMN;
    const std::size_t across = isRow ? m_rows : m_columns;
    const std::size_t edge = isFirst ? 0 : across - 1;
    const std::size_t inner = isFirst ? 1 : across - 2;
    for (std::size_t index = 0; index < (isRow ? m_columns : m_rows); ++index) {
        SheetPoint& point = isRow ? at(index, edge) : at(edge, index);
        const SheetPoint& next = isRow ? at(index, inner) : at(inner, index);
        const Vec3 apart = next.m_position - point.m_position;
        const float gap = length(apart);
        if (gap > 0.0f) {
            point.m_position += apart * std::min(distance / gap, MOST_DRAWN_BACK);
        }
    }
}

void Sheet::lift(float distance) noexcept {
    for (SheetPoint& point : m_points) {
        point.m_position += point.m_normal * distance;
    }
}

Sheet Sheet::turned() const {
    Sheet turned = *this;
    for (SheetPoint& point : turned.m_points) {
        point.m_normal = -point.m_normal;
    }
    return turned;
}

void Sheet::setShade(float shade) noexcept {
    for (SheetPoint& point : m_points) {
        point.m_shade = shade;
    }
}

std::vector<float> evenly(float first, float last, std::size_t count) {
    std::vector<float> numbers;
    numbers.reserve(count + 1);
    for (std::size_t index = 0; index < count; ++index) {
        numbers.push_back(first + (last - first) * static_cast<float>(index) / static_cast<float>(count));
    }
    numbers.push_back(last);
    return numbers;
}

std::function<Vec3(float, float)> between(
    std::function<Vec3(float)> top,
    std::function<Vec3(float)> bottom,
    std::function<Vec3(float)> left,
    std::function<Vec3(float)> right) {
    return [top = std::move(top), bottom = std::move(bottom), left = std::move(left), right = std::move(right)](
               float along, float down) {
        const Vec3 rows = lerp(top(along), bottom(along), down);
        const Vec3 columns = lerp(left(down), right(down), along);
        const Vec3 corners = lerp(lerp(top(0.0f), top(1.0f), along), lerp(bottom(0.0f), bottom(1.0f), along), down);
        return rows + columns - corners;
    };
}

}  // namespace MakersDozen::Vehicles
