#include "MakersDozen/Creator/HairShade.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float SPACING = 0.008f;
constexpr float MARGIN = 0.020f;
constexpr float CELL_VOLUME = SPACING * SPACING * SPACING;
constexpr float BLOCKING = 0.55f;
constexpr std::array<float, 5> STEPS{0.004f, 0.011f, 0.020f, 0.032f, 0.048f};

int cellOf(float place) {
    return static_cast<int>(std::floor(place / SPACING));
}

/// Blends each of `values` with the two `stride` before and after it, along rows that are `count` long. Values past the
/// ends of a row are 0.
void blurAlong(std::vector<float>& values, std::size_t stride, std::size_t count) {
    for (std::size_t first = 0; first < values.size(); first += stride * count) {
        for (std::size_t row = first; row < first + stride; ++row) {
            float before = 0.0f;
            for (std::size_t at = 0; at < count; ++at) {
                float& value = values[row + at * stride];
                const float after = at + 1 < count ? values[row + (at + 1) * stride] : 0.0f;
                const float own = value;
                value = 0.5f * own + 0.25f * (before + after);
                before = own;
            }
        }
    }
}

}  // namespace

HairShade::HairShade(const Strands& strands) {
    if (strands.m_points.empty()) {
        return;
    }
    constexpr float MOST = std::numeric_limits<float>::max();
    Vec3 least{MOST, MOST, MOST};
    Vec3 most{-MOST, -MOST, -MOST};
    for (const Vec3& point : strands.m_points) {
        least = {std::min(least.x, point.x), std::min(least.y, point.y), std::min(least.z, point.z)};
        most = {std::max(most.x, point.x), std::max(most.y, point.y), std::max(most.z, point.z)};
    }
    m_least = least - Vec3{MARGIN, MARGIN, MARGIN};
    const Vec3 size = most - m_least + Vec3{MARGIN, MARGIN, MARGIN};
    m_size = {cellOf(size.x) + 1, cellOf(size.y) + 1, cellOf(size.z) + 1};
    m_thickness.assign(
        static_cast<std::size_t>(m_size[0]) * static_cast<std::size_t>(m_size[1]) * static_cast<std::size_t>(m_size[2]),
        0.0f);
    for (std::size_t strand = 0; strand < strands.count(); ++strand) {
        for (std::uint32_t at = strands.m_starts[strand]; at + 1 < strands.m_starts[strand + 1]; ++at) {
            const Vec3 middle = (strands.m_points[at] + strands.m_points[at + 1]) * 0.5f - m_least;
            const float area = length(strands.m_points[at + 1] - strands.m_points[at]) * strands.m_width;
            const std::size_t cell = (static_cast<std::size_t>(cellOf(middle.z)) * static_cast<std::size_t>(m_size[1]) +
                                      static_cast<std::size_t>(cellOf(middle.y))) *
                                         static_cast<std::size_t>(m_size[0]) +
                                     static_cast<std::size_t>(cellOf(middle.x));
            m_thickness[cell] += area / CELL_VOLUME;
        }
    }
    const auto row = static_cast<std::size_t>(m_size[0]);
    const std::size_t slice = row * static_cast<std::size_t>(m_size[1]);
    blurAlong(m_thickness, 1, row);
    blurAlong(m_thickness, row, static_cast<std::size_t>(m_size[1]));
    blurAlong(m_thickness, slice, static_cast<std::size_t>(m_size[2]));
}

float HairShade::thickness(const Vec3& point) const {
    const Vec3 place = (point - m_least) * (1.0f / SPACING) - Vec3{0.5f, 0.5f, 0.5f};
    const std::array<int, 3> cell{
        static_cast<int>(std::floor(place.x)),
        static_cast<int>(std::floor(place.y)),
        static_cast<int>(std::floor(place.z))};
    for (std::size_t axis = 0; axis < cell.size(); ++axis) {
        if (cell[axis] < 0 || cell[axis] + 1 >= m_size[axis]) {
            return 0.0f;
        }
    }
    const float x = place.x - static_cast<float>(cell[0]);
    const float y = place.y - static_cast<float>(cell[1]);
    const float z = place.z - static_cast<float>(cell[2]);
    const auto row = static_cast<std::size_t>(m_size[0]);
    const std::size_t slice = row * static_cast<std::size_t>(m_size[1]);
    const float* const first = m_thickness.data() + static_cast<std::size_t>(cell[2]) * slice +
                               static_cast<std::size_t>(cell[1]) * row + static_cast<std::size_t>(cell[0]);
    const auto edge = [&](std::size_t at) { return std::lerp(first[at], first[at + 1], x); };
    return std::lerp(std::lerp(edge(0), edge(row), y), std::lerp(edge(slice), edge(slice + row), y), z);
}

float HairShade::seen(const Vec3& point, const Vec3& outward) const {
    if (m_thickness.empty()) {
        return 1.0f;
    }
    const Vec3 upwards = normalize(outward + Vec3{0.0f, 0.8f, 0.0f});
    float share = 0.0f;
    for (const Vec3& direction : {outward, upwards}) {
        float depth = 0.0f;
        float before = 0.0f;
        for (const float step : STEPS) {
            depth += thickness(point + direction * step) * (step - before);
            before = step;
        }
        share += 0.5f * std::exp(-depth * BLOCKING);
    }
    return share;
}

}  // namespace MakersDozen::Creator
