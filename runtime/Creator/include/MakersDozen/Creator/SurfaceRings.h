#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace MakersDozen::Creator {

/// Which points of a surface are neighbours, to step over it ring by ring.
class SurfaceRings final {
public:
    /// For a surface of `points`, with three `corners` for each triangle.
    SurfaceRings(std::size_t points, std::span<const std::uint32_t> corners);

    /// Takes the `chosen` points that are at most `rings` edges away from one that is not chosen out of them. `chosen`
    /// has a value for each point.
    void shrink(std::vector<bool>& chosen, int rings) const;

    /// How deep each point lies among the `chosen` ones: 0 for those that are not chosen, rising with every edge
    /// inwards to 1 from `rings` edges on.
    [[nodiscard]] std::vector<float> depths(const std::vector<bool>& chosen, int rings) const;

    /// The points that share an edge with `point`.
    [[nodiscard]] std::span<const std::uint32_t> neighbours(std::size_t point) const;

private:
    /// How many edges each point lies away from the closest one that is not `chosen`, no more than `most`.
    [[nodiscard]] std::vector<int> edgesInwards(const std::vector<bool>& chosen, int most) const;

    /// Where the neighbours of each point start, then where the last ones end.
    std::vector<std::uint32_t> m_starts;
    std::vector<std::uint32_t> m_neighbours;
};

}  // namespace MakersDozen::Creator
