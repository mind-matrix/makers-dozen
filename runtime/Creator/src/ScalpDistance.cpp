#include "MakersDozen/Creator/ScalpDistance.h"

#include <array>
#include <cstddef>
#include <vector>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How many cells beyond the places on the skin what is measured there still counts.
constexpr int BEYOND = 3;

/// The mean of what is measured in a cell.
struct Mean {
    float m_sum = 0.0f;
    float m_count = 0.0f;

    void add(float value) {
        m_sum += value;
        m_count += 1.0f;
    }
    [[nodiscard]] float value() const {
        return m_count > 0.0f ? m_sum / m_count : 0.0f;
    }
};

/// The cells to the left, to the right, above and below each cell, itself where there is none.
[[nodiscard]] std::array<std::size_t, 4> beside(std::size_t cell) {
    const std::size_t row = cell / DirectionMap::COLUMNS;
    const std::size_t column = cell % DirectionMap::COLUMNS;
    const std::size_t start = row * DirectionMap::COLUMNS;
    return {
        start + (column + 1) % DirectionMap::COLUMNS,
        start + (column + DirectionMap::COLUMNS - 1) % DirectionMap::COLUMNS,
        row > 0 ? cell - DirectionMap::COLUMNS : cell,
        row + 1 < DirectionMap::ROWS ? cell + DirectionMap::COLUMNS : cell};
}

/// What `skin` gives on average for the `places` towards each direction from `middle`.
[[nodiscard]] std::vector<float>
straysOf(const SkinDistanceInterface& skin, std::span<const Vec3> places, const Vec3& middle) {
    std::vector<Mean> means(DirectionMap::CELLS);
    for (const Vec3& place : places) {
        const float stray = skin.at(place).m_distance;
        if (stray < FAR_AWAY) {
            for (const std::size_t cell : DirectionMap::cellsAround(place - middle)) {
                means[cell].add(stray);
            }
        }
    }
    for (int step = 0; step < BEYOND; ++step) {
        const std::vector<Mean> before = means;
        for (std::size_t cell = 0; cell < means.size(); ++cell) {
            for (const std::size_t other : beside(cell)) {
                if (before[cell].m_count == 0.0f && before[other].m_count > 0.0f) {
                    means[cell].add(before[other].value());
                }
            }
        }
    }
    std::vector<float> strays;
    strays.reserve(means.size());
    for (const Mean& mean : means) {
        strays.push_back(mean.value());
    }
    return strays;
}

}  // namespace

ScalpDistance::ScalpDistance(const SkinDistanceInterface& skin, std::span<const Vec3> places, const Vec3& middle) :
        m_skin(skin), m_middle(middle), m_strays(straysOf(skin, places, middle)) {
}

SurfaceDistance ScalpDistance::at(const Vec3& point) const {
    SurfaceDistance near = m_skin.at(point);
    if (near.m_distance < FAR_AWAY) {
        near.m_distance -= m_strays.at(point - m_middle);
    }
    return near;
}

}  // namespace MakersDozen::Creator
