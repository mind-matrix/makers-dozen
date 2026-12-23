#include "MakersDozen/Creator/HairShade.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float SPACING = 0.008f;
constexpr float MARGIN = 0.012f;
constexpr float CELL_VOLUME = SPACING * SPACING * SPACING;
constexpr float BLOCKING = 0.55f;
constexpr std::array<float, 5> STEPS{0.004f, 0.011f, 0.020f, 0.032f, 0.048f};

int cellOf(float place) {
    return static_cast<int>(std::floor(place / SPACING));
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
}

float HairShade::thickness(const Vec3& point) const {
    const Vec3 place = point - m_least;
    const int x = cellOf(place.x);
    const int y = cellOf(place.y);
    const int z = cellOf(place.z);
    if (x < 0 || y < 0 || z < 0 || x >= m_size[0] || y >= m_size[1] || z >= m_size[2]) {
        return 0.0f;
    }
    return m_thickness
        [(static_cast<std::size_t>(z) * static_cast<std::size_t>(m_size[1]) + static_cast<std::size_t>(y)) *
             static_cast<std::size_t>(m_size[0]) +
         static_cast<std::size_t>(x)];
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
