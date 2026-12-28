#include "Loft.h"

#include <cmath>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

Loft::Loft(std::size_t columns, std::size_t rows, const std::function<SheetPoint(std::size_t, std::size_t)>& place) :
        m_columns(columns), m_rows(rows) {
    m_points.reserve(columns * rows);
    for (std::size_t row = 0; row < rows; ++row) {
        for (std::size_t column = 0; column < columns; ++column) {
            m_points.push_back(place(column, row));
        }
    }
    std::vector<Vec3> normals(m_points.size(), Vec3{});
    for (std::size_t row = 0; row + 1 < rows; ++row) {
        for (std::size_t column = 0; column + 1 < columns; ++column) {
            const std::size_t first = row * columns + column;
            const Vec3 falling = m_points[first + columns + 1].m_position - m_points[first].m_position;
            const Vec3 rising = m_points[first + 1].m_position - m_points[first + columns].m_position;
            const Vec3 facing = cross(rising, falling);
            for (const std::size_t corner : {first, first + 1, first + columns, first + columns + 1}) {
                normals[corner] += facing;
            }
        }
    }
    for (std::size_t point = 0; point < m_points.size(); ++point) {
        const float size = length(normals[point]);
        m_points[point].m_normal = size > 0.0f ? normals[point] / size : Vec3{0.0f, 1.0f, 0.0f};
    }
}

Sheet Loft::whole() const {
    return columns(0, m_columns - 1);
}

Sheet Loft::columns(std::size_t first, std::size_t last) const {
    const auto surface = [this](float column, float row) {
        return at(static_cast<std::size_t>(std::lround(column)), static_cast<std::size_t>(std::lround(row)));
    };
    return Sheet{
        evenly(static_cast<float>(first), static_cast<float>(last), last - first),
        evenly(0.0f, static_cast<float>(m_rows - 1), m_rows - 1),
        surface};
}

const SheetPoint& Loft::at(std::size_t column, std::size_t row) const noexcept {
    return m_points[row * m_columns + column];
}

}  // namespace MakersDozen::Vehicles
