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

private:
    /// Where the neighbours of each point start, then where the last ones end.
    std::vector<std::uint32_t> m_starts;
    std::vector<std::uint32_t> m_neighbours;
};

}  // namespace MakersDozen::Creator
