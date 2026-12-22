#include "MakersDozen/Tools/Surface/HiddenSurfaces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <unordered_map>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Surface {
namespace {

using Common::Vec3d;

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr double WELD_METRES = 1.0e-6;

Vec3d positionOf(const Character::MeshVertex& vertex) {
    return {vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]};
}

/// Whether the segment from `origin` along `direction` (its length the segment's) meets triangle `abc`
/// (Moeller and Trumbore).
bool meets(const Vec3d& origin, const Vec3d& direction, const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    const Vec3d ab = b - a;
    const Vec3d ac = c - a;
    const Vec3d across = Common::cross(direction, ac);
    const double determinant = Common::dot(ab, across);
    if (determinant == 0.0) {
        return false;
    }
    const Vec3d fromA = origin - a;
    const double u = Common::dot(fromA, across) / determinant;
    if (u < 0.0) {
        return false;
    }
    const Vec3d up = Common::cross(fromA, ab);
    const double v = Common::dot(direction, up) / determinant;
    if (v < 0.0 || u + v > 1.0) {
        return false;
    }
    const double along = Common::dot(ac, up) / determinant;
    return along >= 0.0 && along <= 1.0;
}

/// The covering triangles of a mesh, filed under every grid cell their bounds overlap.
class CoverGrid {
public:
    CoverGrid(const SurfacedMesh& mesh, const std::vector<bool>& covering, double cell) : m_mesh(mesh), m_cell(cell) {
        for (std::size_t corner = 0; corner + 2 < mesh.m_mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
            const std::uint32_t surface = mesh.m_vertexSurfaces[mesh.m_mesh.m_indices[corner]];
            if (surface >= covering.size() || !covering[surface]) {
                continue;
            }
            std::array<double, 3> low{};
            std::array<double, 3> high{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                low[axis] = high[axis] = mesh.m_mesh.m_vertices[mesh.m_mesh.m_indices[corner]].m_position[axis];
                for (std::size_t next = 1; next < TRIANGLE_CORNERS; ++next) {
                    const double value = mesh.m_mesh.m_vertices[mesh.m_mesh.m_indices[corner + next]].m_position[axis];
                    low[axis] = std::min(low[axis], value);
                    high[axis] = std::max(high[axis], value);
                }
            }
            forCells(low, high, [&](std::uint64_t key) { m_cells[key].push_back(corner); });
        }
    }

    /// Whether the segment from `origin` along `direction` meets a covering triangle of a surface above `surface`.
    [[nodiscard]] bool hides(const Vec3d& origin, const Vec3d& direction, std::uint32_t surface) const {
        const Vec3d end = origin + direction;
        const std::array<double, 3> low{
            std::min(origin.x, end.x), std::min(origin.y, end.y), std::min(origin.z, end.z)};
        const std::array<double, 3> high{
            std::max(origin.x, end.x), std::max(origin.y, end.y), std::max(origin.z, end.z)};
        bool hidden = false;
        forCells(low, high, [&](std::uint64_t key) {
            const auto cell = m_cells.find(key);
            if (hidden || cell == m_cells.end()) {
                return;
            }
            const std::vector<std::uint32_t>& indices = m_mesh.m_mesh.m_indices;
            for (const std::size_t corner : cell->second) {
                if (m_mesh.m_vertexSurfaces[indices[corner]] > surface &&
                    meets(
                        origin,
                        direction,
                        positionOf(m_mesh.m_mesh.m_vertices[indices[corner]]),
                        positionOf(m_mesh.m_mesh.m_vertices[indices[corner + 1]]),
                        positionOf(m_mesh.m_mesh.m_vertices[indices[corner + 2]]))) {
                    hidden = true;
                    return;
                }
            }
        });
        return hidden;
    }

private:
    template <typename Visit>
    void forCells(const std::array<double, 3>& low, const std::array<double, 3>& high, const Visit& visit) const {
        std::array<std::int64_t, 3> from{};
        std::array<std::int64_t, 3> to{};
        for (std::size_t axis = 0; axis < 3; ++axis) {
            from[axis] = static_cast<std::int64_t>(std::floor(low[axis] / m_cell));
            to[axis] = static_cast<std::int64_t>(std::floor(high[axis] / m_cell));
        }
        constexpr std::uint64_t BITS = 21;
        constexpr std::uint64_t MASK = (std::uint64_t{1} << BITS) - 1;
        for (std::int64_t x = from[0]; x <= to[0]; ++x) {
            for (std::int64_t y = from[1]; y <= to[1]; ++y) {
                for (std::int64_t z = from[2]; z <= to[2]; ++z) {
                    visit(
                        (static_cast<std::uint64_t>(x) & MASK) | ((static_cast<std::uint64_t>(y) & MASK) << BITS) |
                        ((static_cast<std::uint64_t>(z) & MASK) << (2 * BITS)));
                }
            }
        }
    }

    const SurfacedMesh& m_mesh;
    double m_cell;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> m_cells;
};

/// For each vertex, the first vertex of its surface at the same position.
std::vector<std::uint32_t> weldedVertices(const SurfacedMesh& mesh) {
    std::map<std::tuple<std::uint32_t, std::int64_t, std::int64_t, std::int64_t>, std::uint32_t> first;
    std::vector<std::uint32_t> welded(mesh.m_mesh.m_vertices.size());
    for (std::uint32_t vertex = 0; vertex < welded.size(); ++vertex) {
        const std::array<float, 3>& position = mesh.m_mesh.m_vertices[vertex].m_position;
        const auto quantised = [](float value) { return std::llround(static_cast<double>(value) / WELD_METRES); };
        welded[vertex] = first
                             .try_emplace(
                                 {mesh.m_vertexSurfaces[vertex],
                                  quantised(position[0]),
                                  quantised(position[1]),
                                  quantised(position[2])},
                                 vertex)
                             .first->second;
    }
    return welded;
}

/// Which welded positions of a mesh the layers over them cover, and which positions are next to which.
struct Coverage {
    std::vector<std::uint32_t> m_welded;
    std::vector<bool> m_covered;
    std::vector<std::vector<std::uint32_t>> m_neighbours;
};

Coverage coverageOf(const SurfacedMesh& mesh, const std::vector<bool>& covering, double reach) {
    const std::vector<Character::MeshVertex>& vertices = mesh.m_mesh.m_vertices;
    Coverage coverage{
        .m_welded = weldedVertices(mesh),
        .m_covered = std::vector<bool>(vertices.size(), true),
        .m_neighbours = std::vector<std::vector<std::uint32_t>>(vertices.size())};
    const CoverGrid grid(mesh, covering, reach);
    for (std::uint32_t vertex = 0; vertex < vertices.size(); ++vertex) {
        const Vec3d normal = Common::normalize(
            Vec3d{vertices[vertex].m_normal[0], vertices[vertex].m_normal[1], vertices[vertex].m_normal[2]});
        if (!grid.hides(positionOf(vertices[vertex]), normal * reach, mesh.m_vertexSurfaces[vertex])) {
            coverage.m_covered[coverage.m_welded[vertex]] = false;
        }
    }
    const std::vector<std::uint32_t>& indices = mesh.m_mesh.m_indices;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        for (std::size_t from = 0; from < TRIANGLE_CORNERS; ++from) {
            for (std::size_t to = 0; to < TRIANGLE_CORNERS; ++to) {
                if (from != to) {
                    coverage.m_neighbours[coverage.m_welded[indices[corner + from]]].push_back(
                        coverage.m_welded[indices[corner + to]]);
                }
            }
        }
    }
    for (std::vector<std::uint32_t>& next : coverage.m_neighbours) {
        std::ranges::sort(next);
        next.erase(std::unique(next.begin(), next.end()), next.end());
    }
    return coverage;
}

}  // namespace

void hideCoveredSurfaces(SurfacedMesh& mesh, const std::vector<bool>& covering, const CoverTest& test) {
    const std::size_t vertexCount = mesh.m_mesh.m_vertices.size();
    const Coverage coverage = coverageOf(mesh, covering, test.m_reach);
    std::vector<bool> covered = coverage.m_covered;
    for (std::uint32_t ring = 0; ring < test.m_margin; ++ring) {
        std::vector<bool> eroded = covered;
        for (std::uint32_t vertex = 0; vertex < vertexCount; ++vertex) {
            if (covered[vertex]) {
                eroded[vertex] = std::ranges::all_of(
                    coverage.m_neighbours[vertex], [&](std::uint32_t next) { return covered[next]; });
            }
        }
        covered = std::move(eroded);
    }
    const std::vector<std::uint32_t>& welded = coverage.m_welded;
    const std::vector<std::uint32_t>& indices = mesh.m_mesh.m_indices;
    std::vector<std::uint32_t> kept;
    kept.reserve(indices.size());
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        const bool hidden = covered[welded[indices[corner]]] && covered[welded[indices[corner + 1]]] &&
                            covered[welded[indices[corner + 2]]];
        if (!hidden) {
            kept.insert(
                kept.end(),
                indices.begin() + static_cast<std::ptrdiff_t>(corner),
                indices.begin() + static_cast<std::ptrdiff_t>(corner + TRIANGLE_CORNERS));
        }
    }
    mesh.m_mesh.m_indices = std::move(kept);
}

std::vector<float>
coveredShares(const SurfacedMesh& mesh, const std::vector<bool>& covering, double reach, std::uint32_t softening) {
    const Coverage coverage = coverageOf(mesh, covering, reach);
    std::vector<float> shares(coverage.m_covered.size(), 0.0f);
    for (std::size_t vertex = 0; vertex < shares.size(); ++vertex) {
        shares[vertex] = coverage.m_covered[vertex] ? 1.0f : 0.0f;
    }
    for (std::uint32_t round = 0; round < softening; ++round) {
        std::vector<float> softened = shares;
        for (std::size_t vertex = 0; vertex < shares.size(); ++vertex) {
            float sum = shares[vertex];
            for (const std::uint32_t next : coverage.m_neighbours[vertex]) {
                sum += shares[next];
            }
            softened[vertex] = sum / static_cast<float>(coverage.m_neighbours[vertex].size() + 1);
        }
        shares = std::move(softened);
    }
    std::vector<float> result(shares.size());
    for (std::size_t vertex = 0; vertex < result.size(); ++vertex) {
        result[vertex] = shares[coverage.m_welded[vertex]];
    }
    return result;
}

}  // namespace MakersDozen::Tools::Surface
