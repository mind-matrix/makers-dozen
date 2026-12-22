#include "MakersDozen/Tools/Surface/SkinScattering.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr double RAY_START_METRES = 1.0e-4;
constexpr double PARALLEL = 1.0e-12;
constexpr double SHORTEST_EDGE = 1.0e-9;

using Common::Vec3d;

Vec3d toVec(const std::array<float, 3>& value) {
    return Vec3d{value[0], value[1], value[2]};
}

struct Cell {
    std::int64_t m_x = 0;
    std::int64_t m_y = 0;
    std::int64_t m_z = 0;

    friend bool operator==(const Cell&, const Cell&) = default;
};

struct CellHash {
    std::size_t operator()(const Cell& cell) const noexcept {
        constexpr std::uint64_t MIX_X = 73856093;
        constexpr std::uint64_t MIX_Y = 19349663;
        constexpr std::uint64_t MIX_Z = 83492791;
        return static_cast<std::size_t>(
            (static_cast<std::uint64_t>(cell.m_x) * MIX_X) ^ (static_cast<std::uint64_t>(cell.m_y) * MIX_Y) ^
            (static_cast<std::uint64_t>(cell.m_z) * MIX_Z));
    }
};

Cell cellOf(const Vec3d& point, double cellSize) {
    return Cell{
        static_cast<std::int64_t>(std::floor(point.x / cellSize)),
        static_cast<std::int64_t>(std::floor(point.y / cellSize)),
        static_cast<std::int64_t>(std::floor(point.z / cellSize))};
}

std::optional<double> hitDistance(const Vec3d& origin, const Vec3d& direction, const std::array<Vec3d, 3>& triangle) {
    const Vec3d edge1 = triangle[1] - triangle[0];
    const Vec3d edge2 = triangle[2] - triangle[0];
    const Vec3d p = Common::cross(direction, edge2);
    const double determinant = Common::dot(edge1, p);
    if (std::abs(determinant) < PARALLEL) {
        return std::nullopt;
    }
    const Vec3d toOrigin = origin - triangle[0];
    const double u = Common::dot(toOrigin, p) / determinant;
    if (u < 0.0 || u > 1.0) {
        return std::nullopt;
    }
    const Vec3d q = Common::cross(toOrigin, edge1);
    const double v = Common::dot(direction, q) / determinant;
    if (v < 0.0 || u + v > 1.0) {
        return std::nullopt;
    }
    const double distance = Common::dot(edge2, q) / determinant;
    return distance > 0.0 ? std::optional{distance} : std::nullopt;
}

std::vector<float> curvatures(const Character::CharacterMesh& mesh, const std::vector<bool>& skin, double unitRadius) {
    std::vector<double> sums(mesh.m_vertices.size(), 0.0);
    std::vector<std::uint32_t> counts(mesh.m_vertices.size(), 0);
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        for (std::size_t side = 0; side < TRIANGLE_CORNERS; ++side) {
            const std::uint32_t a = mesh.m_indices[corner + side];
            const std::uint32_t b = mesh.m_indices[corner + (side + 1) % TRIANGLE_CORNERS];
            if (!skin[a] || !skin[b]) {
                continue;
            }
            const double length =
                Common::length(toVec(mesh.m_vertices[a].m_position) - toVec(mesh.m_vertices[b].m_position));
            if (length < SHORTEST_EDGE) {
                continue;
            }
            const double turn =
                Common::length(toVec(mesh.m_vertices[a].m_normal) - toVec(mesh.m_vertices[b].m_normal)) / length;
            for (const std::uint32_t end : {a, b}) {
                sums[end] += turn;
                ++counts[end];
            }
        }
    }
    std::vector<float> result(mesh.m_vertices.size(), 0.0f);
    for (std::size_t vertex = 0; vertex < result.size(); ++vertex) {
        if (counts[vertex] > 0) {
            result[vertex] = static_cast<float>(std::clamp(sums[vertex] / counts[vertex] * unitRadius, 0.0, 1.0));
        }
    }
    return result;
}

std::vector<float>
thicknesses(const Character::CharacterMesh& mesh, const std::vector<bool>& skin, double fullThickness) {
    std::unordered_map<Cell, std::vector<std::size_t>, CellHash> cells;
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        const std::array<std::uint32_t, 3> triangle{
            mesh.m_indices[corner], mesh.m_indices[corner + 1], mesh.m_indices[corner + 2]};
        if (!std::ranges::all_of(triangle, [&skin](std::uint32_t vertex) { return skin[vertex]; })) {
            continue;
        }
        Cell low{
            std::numeric_limits<std::int64_t>::max(),
            std::numeric_limits<std::int64_t>::max(),
            std::numeric_limits<std::int64_t>::max()};
        Cell high{
            std::numeric_limits<std::int64_t>::min(),
            std::numeric_limits<std::int64_t>::min(),
            std::numeric_limits<std::int64_t>::min()};
        for (const std::uint32_t vertex : triangle) {
            const Cell cell = cellOf(toVec(mesh.m_vertices[vertex].m_position), fullThickness);
            low = Cell{std::min(low.m_x, cell.m_x), std::min(low.m_y, cell.m_y), std::min(low.m_z, cell.m_z)};
            high = Cell{std::max(high.m_x, cell.m_x), std::max(high.m_y, cell.m_y), std::max(high.m_z, cell.m_z)};
        }
        for (std::int64_t x = low.m_x; x <= high.m_x; ++x) {
            for (std::int64_t y = low.m_y; y <= high.m_y; ++y) {
                for (std::int64_t z = low.m_z; z <= high.m_z; ++z) {
                    cells[Cell{x, y, z}].push_back(corner);
                }
            }
        }
    }
    std::vector<float> result(mesh.m_vertices.size(), 1.0f);
    std::vector<std::size_t> candidates;
    for (std::size_t vertex = 0; vertex < result.size(); ++vertex) {
        if (!skin[vertex]) {
            continue;
        }
        const Vec3d normal = Common::normalize(toVec(mesh.m_vertices[vertex].m_normal));
        const Vec3d inward = -normal;
        const Vec3d origin = toVec(mesh.m_vertices[vertex].m_position) + inward * RAY_START_METRES;
        const Vec3d end = origin + inward * fullThickness;
        const Cell from = cellOf(origin, fullThickness);
        const Cell to = cellOf(end, fullThickness);
        candidates.clear();
        for (std::int64_t x = std::min(from.m_x, to.m_x); x <= std::max(from.m_x, to.m_x); ++x) {
            for (std::int64_t y = std::min(from.m_y, to.m_y); y <= std::max(from.m_y, to.m_y); ++y) {
                for (std::int64_t z = std::min(from.m_z, to.m_z); z <= std::max(from.m_z, to.m_z); ++z) {
                    const auto found = cells.find(Cell{x, y, z});
                    if (found != cells.end()) {
                        candidates.insert(candidates.end(), found->second.begin(), found->second.end());
                    }
                }
            }
        }
        double nearest = fullThickness;
        for (const std::size_t corner : candidates) {
            const std::array<Vec3d, 3> triangle{
                toVec(mesh.m_vertices[mesh.m_indices[corner]].m_position),
                toVec(mesh.m_vertices[mesh.m_indices[corner + 1]].m_position),
                toVec(mesh.m_vertices[mesh.m_indices[corner + 2]].m_position)};
            if (const std::optional<double> distance = hitDistance(origin, inward, triangle)) {
                nearest = std::min(nearest, *distance + RAY_START_METRES);
            }
        }
        result[vertex] = static_cast<float>(std::clamp(nearest / fullThickness, 0.0, 1.0));
    }
    return result;
}

}  // namespace

std::vector<std::array<float, 2>> skinScatteringValues(
    const Character::CharacterMesh& mesh,
    const std::vector<bool>& skin,
    const ScatteringScales& scales) {
    std::vector<std::array<float, 2>> values(mesh.m_vertices.size(), std::array<float, 2>{0.0f, 1.0f});
    if (skin.size() != mesh.m_vertices.size() || scales.m_unitRadius <= 0.0 || scales.m_fullThickness <= 0.0) {
        return values;
    }
    const std::vector<float> curvature = curvatures(mesh, skin, scales.m_unitRadius);
    const std::vector<float> thickness = thicknesses(mesh, skin, scales.m_fullThickness);
    for (std::size_t vertex = 0; vertex < values.size(); ++vertex) {
        values[vertex] = {curvature[vertex], thickness[vertex]};
    }
    return values;
}

}  // namespace MakersDozen::Tools::Surface
