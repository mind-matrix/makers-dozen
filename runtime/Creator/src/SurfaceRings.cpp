#include "MakersDozen/Creator/SurfaceRings.h"

#include <numeric>
#include <utility>

namespace MakersDozen::Creator {

namespace {

constexpr std::size_t CORNERS = 3;

}  // namespace

SurfaceRings::SurfaceRings(std::size_t points, std::span<const std::uint32_t> corners) : m_starts(points + 1, 0) {
    for (const std::uint32_t point : corners) {
        m_starts[point + 1] += CORNERS - 1;
    }
    std::partial_sum(m_starts.begin(), m_starts.end(), m_starts.begin());
    m_neighbours.resize(m_starts.back());
    std::vector<std::uint32_t> next(m_starts.begin(), m_starts.end() - 1);
    for (std::size_t at = 0; at < corners.size(); ++at) {
        const std::size_t first = at - at % CORNERS;
        std::uint32_t& slot = next[corners[at]];
        m_neighbours[slot++] = corners[first + (at + 1) % CORNERS];
        m_neighbours[slot++] = corners[first + (at + 2) % CORNERS];
    }
}

void SurfaceRings::shrink(std::vector<bool>& chosen, int rings) const {
    std::vector<std::uint32_t> edge;
    for (std::uint32_t point = 0; point < chosen.size(); ++point) {
        if (!chosen[point]) {
            edge.push_back(point);
        }
    }
    for (int ring = 0; ring < rings; ++ring) {
        std::vector<std::uint32_t> taken;
        for (const std::uint32_t point : edge) {
            for (std::uint32_t at = m_starts[point]; at < m_starts[point + 1]; ++at) {
                if (chosen[m_neighbours[at]]) {
                    chosen[m_neighbours[at]] = false;
                    taken.push_back(m_neighbours[at]);
                }
            }
        }
        edge = std::move(taken);
    }
}

}  // namespace MakersDozen::Creator
