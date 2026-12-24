#include "MakersDozen/Creator/SurfaceRings.h"

#include <algorithm>
#include <cstddef>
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
    const std::vector<int> edges = edgesInwards(chosen, rings + 1);
    for (std::size_t point = 0; point < edges.size(); ++point) {
        chosen[point] = edges[point] > rings;
    }
}

std::vector<float> SurfaceRings::depths(const std::vector<bool>& chosen, int rings) const {
    const std::vector<int> edges = edgesInwards(chosen, rings);
    std::vector<float> depths(edges.size());
    std::ranges::transform(
        edges, depths.begin(), [&](int count) { return static_cast<float>(count) / static_cast<float>(rings); });
    return depths;
}

std::vector<int> SurfaceRings::edgesInwards(const std::vector<bool>& chosen, int most) const {
    std::vector<int> edges(chosen.size());
    std::vector<std::uint32_t> reached;
    for (std::uint32_t point = 0; point < chosen.size(); ++point) {
        if (chosen[point]) {
            edges[point] = most;
        } else {
            reached.push_back(point);
        }
    }
    for (int count = 1; count < most; ++count) {
        std::vector<std::uint32_t> next;
        for (const std::uint32_t point : reached) {
            for (std::uint32_t at = m_starts[point]; at < m_starts[point + 1]; ++at) {
                int& neighbour = edges[m_neighbours[at]];
                if (neighbour > count) {
                    neighbour = count;
                    next.push_back(m_neighbours[at]);
                }
            }
        }
        reached = std::move(next);
    }
    return edges;
}

}  // namespace MakersDozen::Creator
