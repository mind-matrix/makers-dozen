#include "MakersDozen/Export/MeshLayers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MakersDozen::Export {

namespace {

using Junk::Core::Vec3;

/// How often the mesh is looked over, since pulling one place in moves those next to it.
constexpr int ROUNDS = 4;
/// How far apart the places that are looked at may be, in metres, and into how many parts the sides of a triangle are
/// cut for that at most.
constexpr float SPACING = 0.012f;
constexpr int MOST_PARTS = 12;
/// The side of the cubes of space that triangles are sorted into, in metres.
constexpr float CELL = 0.02f;
/// The least cosine of the angle between two layers that face the same way.
constexpr float ALIKE = 0.3f;
/// How far out of its cover a point may be and still count as under it, in metres.
constexpr float HARDLY_OUT = 0.002f;
/// How much of a pull goes into the cover at least, however slanting that is.
constexpr float LEAST_STRAIGHT = 0.5f;
/// The least cosine of the angle between straight inwards and the way from a cover to what is under it.
constexpr float STRAIGHT = 0.6f;
/// How many times the gap between two layers they may be apart for the lower one to move like the upper one.
constexpr float CLOSE = 2.0f;
/// A share of a triangle's corner below which a place lies on the side across from it.
constexpr float ON_SIDE = 1.0e-4f;

/// How much of a place in a triangle comes from each of its corners.
using Shares = std::array<float, 3>;

/// The place in the triangle of `corners` that is closest to `place`.
Shares closestIn(const std::array<Vec3, 3>& corners, const Vec3& place) {
    const Vec3 ab = corners[1] - corners[0];
    const Vec3 ac = corners[2] - corners[0];
    const Vec3 ap = place - corners[0];
    const float d1 = dot(ab, ap);
    const float d2 = dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) {
        return {1.0f, 0.0f, 0.0f};
    }
    const Vec3 bp = place - corners[1];
    const float d3 = dot(ab, bp);
    const float d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) {
        return {0.0f, 1.0f, 0.0f};
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float share = d1 / (d1 - d3);
        return {1.0f - share, share, 0.0f};
    }
    const Vec3 cp = place - corners[2];
    const float d5 = dot(ab, cp);
    const float d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) {
        return {0.0f, 0.0f, 1.0f};
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float share = d2 / (d2 - d6);
        return {1.0f - share, 0.0f, share};
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 >= d3 && d5 >= d6) {
        const float share = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return {0.0f, 1.0f - share, share};
    }
    const float all = va + vb + vc;
    return {va / all, vb / all, vc / all};
}

Vec3 mixedOf(const std::array<Vec3, 3>& corners, const Shares& shares) {
    return corners[0] * shares[0] + corners[1] * shares[1] + corners[2] * shares[2];
}

/// The points at the corners of the triangle `triangle` of `mesh`.
std::array<std::uint32_t, 3> pointsOf(const Mesh& mesh, std::size_t triangle) {
    std::array<std::uint32_t, 3> points{};
    for (std::size_t corner = 0; corner < 3; ++corner) {
        points[corner] = mesh.m_vertices[mesh.m_triangles[triangle * 3 + corner]].m_point;
    }
    return points;
}

std::array<Vec3, 3> cornersOf(const std::vector<Vec3>& values, const std::array<std::uint32_t, 3>& points) {
    return {values[points[0]], values[points[1]], values[points[2]]};
}

/// Finds the place of a mesh that is closest to another.
class Cover final {
public:
    struct Place {
        Vec3 m_place{};
        /// Which way the mesh faces there.
        Vec3 m_out{};
        bool m_isOnEdge = false;
        std::size_t m_triangle = 0;
        Shares m_shares{};
    };

    /// Prepares `mesh`, which must outlive the cover, for places no further than `reach` metres from it.
    Cover(const Mesh& mesh, float reach) : m_mesh(mesh), m_reach(reach) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> sides;
        for (std::size_t triangle = 0; triangle < mesh.m_triangles.size() / 3; ++triangle) {
            const std::array<std::uint32_t, 3> points = pointsOf(mesh, triangle);
            for (std::size_t corner = 0; corner < 3; ++corner) {
                ++sides[std::minmax(points[(corner + 1) % 3], points[(corner + 2) % 3])];
            }
            const std::array<Vec3, 3> corners = cornersOf(mesh.m_points, points);
            const std::array<std::int32_t, 3> from = cellOf(
                {std::min({corners[0].x, corners[1].x, corners[2].x}),
                 std::min({corners[0].y, corners[1].y, corners[2].y}),
                 std::min({corners[0].z, corners[1].z, corners[2].z})});
            const std::array<std::int32_t, 3> to = cellOf(
                {std::max({corners[0].x, corners[1].x, corners[2].x}),
                 std::max({corners[0].y, corners[1].y, corners[2].y}),
                 std::max({corners[0].z, corners[1].z, corners[2].z})});
            for (std::int32_t x = from[0]; x <= to[0]; ++x) {
                for (std::int32_t y = from[1]; y <= to[1]; ++y) {
                    for (std::int32_t z = from[2]; z <= to[2]; ++z) {
                        m_cells[keyOf({x, y, z})].push_back(static_cast<std::uint32_t>(triangle));
                    }
                }
            }
        }
        for (std::size_t triangle = 0; triangle < mesh.m_triangles.size() / 3; ++triangle) {
            const std::array<std::uint32_t, 3> points = pointsOf(mesh, triangle);
            for (std::size_t corner = 0; corner < 3; ++corner) {
                m_isOpen.push_back(sides[std::minmax(points[(corner + 1) % 3], points[(corner + 2) % 3])] == 1);
            }
        }
    }

    /// The closest place to `place` that faces about the same way as `facing`, if any is within reach.
    [[nodiscard]] std::optional<Place> closest(const Vec3& place, const Vec3& facing) const {
        const std::array<std::int32_t, 3> middle = cellOf(place);
        std::optional<Place> best;
        float least = m_reach;
        for (std::int32_t ring = 0; static_cast<float>(ring - 1) * CELL < least; ++ring) {
            for (std::int32_t x = -ring; x <= ring; ++x) {
                for (std::int32_t y = -ring; y <= ring; ++y) {
                    const bool isWall = std::abs(x) == ring || std::abs(y) == ring;
                    for (std::int32_t z = -ring; z <= ring; z += isWall ? 1 : 2 * ring) {
                        const auto cell = m_cells.find(keyOf({middle[0] + x, middle[1] + y, middle[2] + z}));
                        if (cell == m_cells.end()) {
                            continue;
                        }
                        for (const std::uint32_t triangle : cell->second) {
                            consider(triangle, place, facing, least, best);
                        }
                    }
                }
            }
        }
        return best;
    }

    /// How the mesh moves at `place`.
    [[nodiscard]] Influences influencesAt(const Place& place) const {
        const std::array<std::uint32_t, 3> points = pointsOf(m_mesh, place.m_triangle);
        const auto& [first, second, third] = place.m_shares;
        const std::vector<Influences>& all = m_mesh.m_influences;
        const float both = first + second;
        const Influences side = both > 0.0f ? mixed(all[points[0]], all[points[1]], second / both) : all[points[0]];
        return mixed(side, all[points[2]], third);
    }

private:
    /// Makes the place of `triangle` that is closest to `place` the `best` if it is less than `least` metres away.
    void consider(
        std::uint32_t triangle,
        const Vec3& place,
        const Vec3& facing,
        float& least,
        std::optional<Place>& best) const {
        const std::array<std::uint32_t, 3> points = pointsOf(m_mesh, triangle);
        const std::array<Vec3, 3> corners = cornersOf(m_mesh.m_points, points);
        const Shares shares = closestIn(corners, place);
        const Vec3 near = mixedOf(corners, shares);
        const float away = length(place - near);
        const Vec3 out = mixedOf(cornersOf(m_mesh.m_normals, points), shares);
        const float size = length(out);
        if (away >= least || dot(out, facing) < ALIKE * size) {
            return;
        }
        bool isOnEdge = false;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            isOnEdge = isOnEdge || (shares[corner] < ON_SIDE && m_isOpen[std::size_t{triangle} * 3 + corner]);
        }
        least = away;
        best = Place{
            .m_place = near,
            .m_out = out * (1.0f / std::max(size, 1.0e-6f)),
            .m_isOnEdge = isOnEdge,
            .m_triangle = triangle,
            .m_shares = shares};
    }

    static std::array<std::int32_t, 3> cellOf(const Vec3& place) {
        return {
            static_cast<std::int32_t>(std::floor(place.x / CELL)),
            static_cast<std::int32_t>(std::floor(place.y / CELL)),
            static_cast<std::int32_t>(std::floor(place.z / CELL))};
    }

    static std::uint64_t keyOf(const std::array<std::int32_t, 3>& cell) {
        constexpr std::uint64_t MASK = (1u << 21) - 1;
        return (static_cast<std::uint64_t>(cell[0]) & MASK) << 42 | (static_cast<std::uint64_t>(cell[1]) & MASK) << 21 |
               (static_cast<std::uint64_t>(cell[2]) & MASK);
    }

    const Mesh& m_mesh;
    float m_reach;
    /// The triangles that may be in a cube of space.
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> m_cells{};
    /// For each corner of each triangle, whether no other triangle shares the side across from it.
    std::vector<bool> m_isOpen{};
};

/// How the joints of a mesh have turned what is around each of its points at a moment.
class Movement final {
public:
    Movement(const Mesh& mesh, const JointMoments& moments, std::size_t moment) {
        for (std::size_t point = 0; point < mesh.m_points.size(); ++point) {
            const auto placeOf = [&](const Vec3& offset) {
                return carried(mesh.m_influences[point], mesh.m_points[point] + offset, moments, moment);
            };
            const Vec3 middle = placeOf({});
            m_places.push_back(middle);
            m_sides.push_back(
                {placeOf({1.0f, 0.0f, 0.0f}) - middle,
                 placeOf({0.0f, 1.0f, 0.0f}) - middle,
                 placeOf({0.0f, 0.0f, 1.0f}) - middle});
        }
    }

    /// `mesh`, which must be the one this was made for, as it is at the moment.
    [[nodiscard]] Mesh moved(const Mesh& mesh) const {
        Mesh moved = mesh;
        moved.m_points = m_places;
        for (std::size_t point = 0; point < m_sides.size(); ++point) {
            const Vec3& normal = mesh.m_normals[point];
            const Vec3 turned = mixedOf(m_sides[point], {normal.x, normal.y, normal.z});
            moved.m_normals[point] = turned * (1.0f / std::max(length(turned), 1.0e-6f));
        }
        return moved;
    }

    /// What `way` from the point `point` at the moment is at rest.
    [[nodiscard]] Vec3 atRest(std::size_t point, const Vec3& way) const {
        const auto& [right, up, forward] = m_sides[point];
        return {dot(right, way), dot(up, way), dot(forward, way)};
    }

private:
    std::vector<Vec3> m_places{};
    /// Where the three axes at each point show.
    std::vector<std::array<Vec3, 3>> m_sides{};
};

/// Moves the points of `under` until all triangles with a point that is `covered` lie under `cover` as `tuck` tells, or
/// for as long as that is worth it.
void pullUnder(Mesh& under, const Cover& cover, const std::vector<bool>& covered, const Tuck& tuck) {
    for (int round = 0; round < ROUNDS; ++round) {
        std::vector<Vec3> pulls(under.m_points.size());
        bool isDone = true;
        for (std::size_t triangle = 0; triangle < under.m_triangles.size() / 3; ++triangle) {
            const std::array<std::uint32_t, 3> points = pointsOf(under, triangle);
            if (std::ranges::none_of(points, [&](std::uint32_t point) { return covered[point]; })) {
                continue;
            }
            const std::array<Vec3, 3> corners = cornersOf(under.m_points, points);
            const std::array<Vec3, 3> normals = cornersOf(under.m_normals, points);
            const float longest = std::max(
                {length(corners[1] - corners[0]), length(corners[2] - corners[1]), length(corners[0] - corners[2])});
            const int parts = std::clamp(static_cast<int>(std::ceil(longest / SPACING)), 1, MOST_PARTS);
            for (int first = 0; first <= parts; ++first) {
                for (int second = 0; first + second <= parts; ++second) {
                    const float part = 1.0f / static_cast<float>(parts);
                    const Shares shares{
                        static_cast<float>(first) * part,
                        static_cast<float>(second) * part,
                        static_cast<float>(parts - first - second) * part};
                    const Vec3 place = mixedOf(corners, shares);
                    const Vec3 mean = mixedOf(normals, shares);
                    const Vec3 facing = mean * (1.0f / std::max(length(mean), 1.0e-6f));
                    const std::optional<Cover::Place> near = cover.closest(place, facing);
                    if (!near.has_value() || near->m_isOnEdge) {
                        continue;
                    }
                    const float missing = dot(place - near->m_place, near->m_out) + tuck.m_gap;
                    if (missing <= 0.0f || missing > tuck.m_most) {
                        continue;
                    }
                    isDone = false;
                    const float straight = missing / std::max(dot(facing, near->m_out), LEAST_STRAIGHT);
                    const float greatest = std::max({shares[0], shares[1], shares[2]});
                    for (std::size_t corner = 0; corner < 3; ++corner) {
                        const Vec3 pull = facing * (-straight * shares[corner] / greatest);
                        Vec3& most = pulls[points[corner]];
                        most = dot(pull, pull) > dot(most, most) ? pull : most;
                    }
                }
            }
        }
        if (isDone) {
            return;
        }
        for (std::size_t point = 0; point < pulls.size(); ++point) {
            under.m_points[point] = under.m_points[point] + pulls[point];
        }
    }
}

}  // namespace

std::vector<bool> coveredBy(const Mesh& under, const Mesh& over, float reach) {
    const Cover cover(over, reach);
    std::vector<bool> covered;
    for (std::size_t point = 0; point < under.m_points.size(); ++point) {
        const std::optional<Cover::Place> near = cover.closest(under.m_points[point], under.m_normals[point]);
        if (!near.has_value() || near->m_isOnEdge) {
            covered.push_back(false);
            continue;
        }
        const Vec3 way = near->m_place - under.m_points[point];
        const float depth = dot(way, near->m_out);
        const float away = length(way);
        covered.push_back(depth > -HARDLY_OUT && (away < HARDLY_OUT || depth > STRAIGHT * away));
    }
    return covered;
}

CoveredLayer::CoveredLayer(const Mesh& under, std::vector<bool> covered, const Tuck& tuck) :
        m_home(under.m_points), m_covered(std::move(covered)), m_tuck(tuck) {
}

void CoveredLayer::tuck(Mesh& under, const Mesh& over) const {
    const Cover cover(over, m_tuck.m_reach);
    pullUnder(under, cover, m_covered, m_tuck);
    limit(under);
    for (std::size_t point = 0; point < under.m_points.size(); ++point) {
        const std::optional<Cover::Place> near =
            m_covered[point] ? cover.closest(under.m_points[point], under.m_normals[point]) : std::nullopt;
        if (near.has_value() && !near->m_isOnEdge &&
            length(under.m_points[point] - near->m_place) < CLOSE * m_tuck.m_gap) {
            under.m_influences[point] = cover.influencesAt(*near);
        }
    }
}

void CoveredLayer::keep(Mesh& under, const Mesh& over, const JointMoments& moments, std::size_t moment) const {
    const Mesh movedOver = Movement(over, moments, moment).moved(over);
    const Movement movement(under, moments, moment);
    Mesh moved = movement.moved(under);
    const std::vector<Vec3> before = moved.m_points;
    pullUnder(moved, Cover(movedOver, m_tuck.m_reach), m_covered, m_tuck);
    for (std::size_t point = 0; point < before.size(); ++point) {
        under.m_points[point] = under.m_points[point] + movement.atRest(point, moved.m_points[point] - before[point]);
    }
    limit(under);
}

void CoveredLayer::limit(Mesh& under) const {
    for (std::size_t point = 0; point < m_home.size(); ++point) {
        const Vec3 way = under.m_points[point] - m_home[point];
        const float far = length(way);
        if (far > m_tuck.m_most) {
            under.m_points[point] = m_home[point] + way * (m_tuck.m_most / far);
        }
    }
}

}  // namespace MakersDozen::Export
