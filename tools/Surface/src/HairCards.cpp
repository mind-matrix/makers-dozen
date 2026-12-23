#include "MakersDozen/Tools/Surface/HairCards.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <unordered_map>

namespace MakersDozen::Tools::Surface {
namespace {

using Vec = std::array<double, 3>;

constexpr float OPAQUE_ROOT = 0.5f;
constexpr float OPAQUE_STEP = 0.25f;
constexpr double SHORTEST_SHARE = 0.6;
constexpr double SHORTEST_STEP_SHARE = 0.5;
constexpr double LOWEST_LIFT_SHARE = 1.0 / 3.0;
constexpr double GRID_CELL_METRES = 0.01;
constexpr double DEGENERATE = 1.0e-12;
constexpr Vec DOWN{0.0, -1.0, 0.0};
constexpr Vec ACROSS{1.0, 0.0, 0.0};
constexpr double STRAND_HALF_WIDTH = 1.0;
constexpr double STRAND_JITTER = 0.3;
constexpr double SHORTEST_STRAND = 0.7;
constexpr double DIMMEST_STRAND = 0.7;
constexpr double STRAND_WAVE_TEXELS = 0.6;
constexpr double MOST_STRAND_WAVES = 2.0;
constexpr double TAPERED_SHARE = 1.0 / 3.0;
constexpr double ROOT_SHADE = 0.8;
constexpr double SHADED_SHARE = 0.3;
constexpr double EDGE_FADE = 1.0;
constexpr double FAINTEST_STRAND = 0.55;
constexpr float NO_SHIFT = 0.5f;
constexpr double WELD_METRES = 1.0e-6;
constexpr std::uint32_t UNWELDED = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint64_t GOLDEN_GAMMA = 0x9e3779b97f4a7c15ULL;
constexpr std::uint64_t MIX_FIRST = 0xbf58476d1ce4e5b9ULL;
constexpr std::uint64_t MIX_SECOND = 0x94d049bb133111ebULL;
constexpr double UNIT_FROM_BITS = 1.0 / 9007199254740992.0;
constexpr int MANTISSA_SHIFT = 11;

/// A splitmix64 stream, so that the same seed scatters the same cards on every platform.
class Random {
public:
    explicit Random(std::uint64_t seed) : m_state(seed) {
    }

    /// A number in [0, 1).
    double next() {
        m_state += GOLDEN_GAMMA;
        std::uint64_t mixed = m_state;
        mixed = (mixed ^ (mixed >> 30U)) * MIX_FIRST;
        mixed = (mixed ^ (mixed >> 27U)) * MIX_SECOND;
        mixed ^= mixed >> 31U;
        return static_cast<double>(mixed >> MANTISSA_SHIFT) * UNIT_FROM_BITS;
    }

private:
    std::uint64_t m_state;
};

Vec add(const Vec& a, const Vec& b) {
    return {a[0] + b[0], a[1] + b[1], a[2] + b[2]};
}

Vec subtract(const Vec& a, const Vec& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Vec scale(const Vec& a, double factor) {
    return {a[0] * factor, a[1] * factor, a[2] * factor};
}

double dot(const Vec& a, const Vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

std::optional<Vec> normalised(const Vec& a) {
    const double length = std::sqrt(dot(a, a));
    if (length < DEGENERATE) {
        return std::nullopt;
    }
    return scale(a, 1.0 / length);
}

Vec onPlane(const Vec& a, const Vec& normal) {
    return subtract(a, scale(normal, dot(a, normal)));
}

Vec positionOf(const Character::MeshVertex& vertex) {
    return {vertex.m_position[0], vertex.m_position[1], vertex.m_position[2]};
}

struct Triangle {
    std::array<std::uint32_t, 3> m_corners{};
    Vec m_normal{};
    /// The direction of increasing v in the triangle's plane.
    Vec m_strand{};
    double m_area = 0.0;
};

struct Hit {
    std::size_t m_triangle = 0;
    Vec m_point{};
    std::array<double, 3> m_weights{};
};

std::optional<Triangle> triangleOf(const Character::CharacterMesh& hair, std::span<const std::uint32_t, 3> corners) {
    const Vec a = positionOf(hair.m_vertices[corners[0]]);
    const Vec ab = subtract(positionOf(hair.m_vertices[corners[1]]), a);
    const Vec ac = subtract(positionOf(hair.m_vertices[corners[2]]), a);
    const Vec perpendicular = cross(ab, ac);
    const std::optional<Vec> normal = normalised(perpendicular);
    if (!normal) {
        return std::nullopt;
    }
    const std::array<float, 2>& uvA = hair.m_vertices[corners[0]].m_uv;
    const std::array<double, 2> du{
        hair.m_vertices[corners[1]].m_uv[0] - uvA[0], hair.m_vertices[corners[2]].m_uv[0] - uvA[0]};
    const std::array<double, 2> dv{
        hair.m_vertices[corners[1]].m_uv[1] - uvA[1], hair.m_vertices[corners[2]].m_uv[1] - uvA[1]};
    const double determinant = du[0] * dv[1] - dv[0] * du[1];
    std::optional<Vec> strand;
    if (std::abs(determinant) > DEGENERATE) {
        strand = normalised(onPlane(scale(subtract(scale(ac, du[0]), scale(ab, du[1])), 1.0 / determinant), *normal));
    }
    if (!strand) {
        strand = normalised(onPlane(DOWN, *normal));
    }
    if (!strand) {
        strand = normalised(onPlane(ACROSS, *normal));
    }
    return Triangle{
        .m_corners = {corners[0], corners[1], corners[2]},
        .m_normal = *normal,
        .m_strand = strand.value_or(ACROSS),
        .m_area = 0.5 * std::sqrt(dot(perpendicular, perpendicular))};
}

/// The point of triangle `abc` nearest `p` and its barycentric weights (Ericson, Real-Time Collision Detection, 5.1.5).
std::pair<Vec, std::array<double, 3>> nearestOnTriangle(const Vec& p, const Vec& a, const Vec& b, const Vec& c) {
    const Vec ab = subtract(b, a);
    const Vec ac = subtract(c, a);
    const Vec ap = subtract(p, a);
    const double d1 = dot(ab, ap);
    const double d2 = dot(ac, ap);
    if (d1 <= 0.0 && d2 <= 0.0) {
        return {a, {1.0, 0.0, 0.0}};
    }
    const Vec bp = subtract(p, b);
    const double d3 = dot(ab, bp);
    const double d4 = dot(ac, bp);
    if (d3 >= 0.0 && d4 <= d3) {
        return {b, {0.0, 1.0, 0.0}};
    }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        const double v = d1 / (d1 - d3);
        return {add(a, scale(ab, v)), {1.0 - v, v, 0.0}};
    }
    const Vec cp = subtract(p, c);
    const double d5 = dot(ab, cp);
    const double d6 = dot(ac, cp);
    if (d6 >= 0.0 && d5 <= d6) {
        return {c, {0.0, 0.0, 1.0}};
    }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double w = d2 / (d2 - d6);
        return {add(a, scale(ac, w)), {1.0 - w, 0.0, w}};
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return {add(b, scale(subtract(c, b), w)), {0.0, 1.0 - w, w}};
    }
    const double denominator = 1.0 / (va + vb + vc);
    const double v = vb * denominator;
    const double w = vc * denominator;
    return {add(a, add(scale(ab, v), scale(ac, w))), {1.0 - v - w, v, w}};
}

/// Finds the nearest point of a set of triangles, looking first in the grid cells around the query.
class NearestTriangles {
public:
    NearestTriangles(const Character::CharacterMesh& hair, const std::vector<Triangle>& triangles) :
            m_hair(hair), m_triangles(triangles) {
        for (std::size_t index = 0; index < triangles.size(); ++index) {
            std::array<std::int64_t, 3> low{};
            std::array<std::int64_t, 3> high{};
            for (std::size_t axis = 0; axis < 3; ++axis) {
                double lowest = std::numeric_limits<double>::max();
                double highest = std::numeric_limits<double>::lowest();
                for (const std::uint32_t corner : triangles[index].m_corners) {
                    lowest = std::min<double>(lowest, hair.m_vertices[corner].m_position[axis]);
                    highest = std::max<double>(highest, hair.m_vertices[corner].m_position[axis]);
                }
                low[axis] = cellOf(lowest);
                high[axis] = cellOf(highest);
            }
            for (std::int64_t x = low[0]; x <= high[0]; ++x) {
                for (std::int64_t y = low[1]; y <= high[1]; ++y) {
                    for (std::int64_t z = low[2]; z <= high[2]; ++z) {
                        m_cells[key(x, y, z)].push_back(index);
                    }
                }
            }
        }
    }

    [[nodiscard]] Hit nearest(const Vec& point) const {
        std::optional<Hit> best;
        double bestDistance = std::numeric_limits<double>::max();
        const auto consider = [&](std::size_t index) {
            const Triangle& triangle = m_triangles[index];
            const auto [nearestPoint, weights] = nearestOnTriangle(
                point,
                positionOf(m_hair.m_vertices[triangle.m_corners[0]]),
                positionOf(m_hair.m_vertices[triangle.m_corners[1]]),
                positionOf(m_hair.m_vertices[triangle.m_corners[2]]));
            const Vec offset = subtract(nearestPoint, point);
            const double distance = dot(offset, offset);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = Hit{.m_triangle = index, .m_point = nearestPoint, .m_weights = weights};
            }
        };
        const std::array<std::int64_t, 3> centre{cellOf(point[0]), cellOf(point[1]), cellOf(point[2])};
        for (std::int64_t x = centre[0] - 1; x <= centre[0] + 1; ++x) {
            for (std::int64_t y = centre[1] - 1; y <= centre[1] + 1; ++y) {
                for (std::int64_t z = centre[2] - 1; z <= centre[2] + 1; ++z) {
                    const auto cell = m_cells.find(key(x, y, z));
                    if (cell == m_cells.end()) {
                        continue;
                    }
                    for (const std::size_t index : cell->second) {
                        consider(index);
                    }
                }
            }
        }
        if (!best || bestDistance > GRID_CELL_METRES * GRID_CELL_METRES) {
            for (std::size_t index = 0; index < m_triangles.size(); ++index) {
                consider(index);
            }
        }
        return *best;
    }

private:
    static std::int64_t cellOf(double coordinate) {
        return static_cast<std::int64_t>(std::floor(coordinate / GRID_CELL_METRES));
    }

    static std::uint64_t key(std::int64_t x, std::int64_t y, std::int64_t z) {
        constexpr std::uint64_t BITS = 21;
        constexpr std::uint64_t MASK = (std::uint64_t{1} << BITS) - 1;
        return (static_cast<std::uint64_t>(x) & MASK) | ((static_cast<std::uint64_t>(y) & MASK) << BITS) |
               ((static_cast<std::uint64_t>(z) & MASK) << (2 * BITS));
    }

    const Character::CharacterMesh& m_hair;
    const std::vector<Triangle>& m_triangles;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> m_cells;
};

float alphaAt(
    const Character::CharacterMesh& hair,
    const Triangle& triangle,
    const std::array<double, 3>& weights,
    const RgbaImage& texture) {
    std::array<double, 2> uv{};
    for (std::size_t corner = 0; corner < 3; ++corner) {
        uv[0] += hair.m_vertices[triangle.m_corners[corner]].m_uv[0] * weights[corner];
        uv[1] += hair.m_vertices[triangle.m_corners[corner]].m_uv[1] * weights[corner];
    }
    return sampleBilinear(texture, static_cast<float>(uv[0]), static_cast<float>(uv[1]))[3];
}

std::uint32_t nearestCorner(const Triangle& triangle, const std::array<double, 3>& weights) {
    const auto largest = std::ranges::max_element(weights);
    return triangle.m_corners[static_cast<std::size_t>(largest - weights.begin())];
}

/// Which direction of the hair's triangles `smoothedDirections` smooths.
enum class Field : std::uint8_t {
    /// The triangles' normals.
    NORMAL,
    /// The strands' direction across the triangles, whose sign is turned to agree with its neighbours' wherever a
    /// texture is mirrored.
    FLOW,
};

/// `value` turned to point the same way as `towards` when `field` is the flow, else as it is.
Vec agreeing(const Vec& value, const Vec& towards, Field field) {
    return field == Field::FLOW && dot(value, towards) < 0.0 ? scale(value, -1.0) : value;
}

/// The smoothed `field` of each vertex of `hair` that `triangles` use: the area-weighted directions of the triangles
/// around its position, averaged `rounds` times with those of the positions next to it. Other vertices get zero.
std::vector<Vec> smoothedDirections(
    const Character::CharacterMesh& hair,
    const std::vector<Triangle>& triangles,
    std::uint32_t rounds,
    Field field) {
    std::map<std::array<std::int64_t, 3>, std::uint32_t> positions;
    std::vector<std::uint32_t> welded(hair.m_vertices.size(), UNWELDED);
    for (const Triangle& triangle : triangles) {
        for (const std::uint32_t corner : triangle.m_corners) {
            if (welded[corner] == UNWELDED) {
                const std::array<float, 3>& position = hair.m_vertices[corner].m_position;
                const auto quantised = [](float value) {
                    return static_cast<std::int64_t>(std::llround(static_cast<double>(value) / WELD_METRES));
                };
                welded[corner] = positions
                                     .try_emplace(
                                         {quantised(position[0]), quantised(position[1]), quantised(position[2])},
                                         static_cast<std::uint32_t>(positions.size()))
                                     .first->second;
            }
        }
    }
    std::vector<Vec> normals(positions.size(), Vec{});
    std::vector<std::vector<std::uint32_t>> neighbours(positions.size());
    for (const Triangle& triangle : triangles) {
        for (const std::uint32_t corner : triangle.m_corners) {
            const std::uint32_t position = welded[corner];
            const Vec& direction = field == Field::FLOW ? triangle.m_strand : triangle.m_normal;
            normals[position] =
                add(normals[position], scale(agreeing(direction, normals[position], field), triangle.m_area));
            for (const std::uint32_t other : triangle.m_corners) {
                if (welded[other] != position) {
                    neighbours[position].push_back(welded[other]);
                }
            }
        }
    }
    for (std::vector<std::uint32_t>& next : neighbours) {
        std::ranges::sort(next);
        next.erase(std::unique(next.begin(), next.end()), next.end());
    }
    for (std::uint32_t round = 0; round < rounds; ++round) {
        std::vector<Vec> averaged = normals;
        for (std::size_t position = 0; position < normals.size(); ++position) {
            const Vec own = normalised(normals[position]).value_or(Vec{});
            Vec sum = own;
            for (const std::uint32_t neighbour : neighbours[position]) {
                sum = add(sum, agreeing(normalised(normals[neighbour]).value_or(Vec{}), own, field));
            }
            averaged[position] = sum;
        }
        normals = std::move(averaged);
    }
    std::vector<Vec> smoothed(hair.m_vertices.size(), Vec{});
    for (std::size_t vertex = 0; vertex < welded.size(); ++vertex) {
        if (welded[vertex] != UNWELDED) {
            smoothed[vertex] = normalised(normals[welded[vertex]]).value_or(Vec{});
        }
    }
    return smoothed;
}

/// The points one card passes through, from its root.
struct CardPath {
    std::vector<Vec> m_points;
    std::vector<Vec> m_normals;
    std::vector<std::uint32_t> m_sources;
};

void addRibbon(
    const Character::CharacterMesh& hair,
    const CardPath& path,
    const HairCardLayout& layout,
    std::uint32_t band,
    HairCards& cards) {
    const std::size_t count = path.m_points.size();
    const auto first = static_cast<std::uint32_t>(cards.m_mesh.m_vertices.size());
    const float lowV = static_cast<float>(band) / static_cast<float>(layout.m_bands);
    const float highV = static_cast<float>(band + 1) / static_cast<float>(layout.m_bands);
    for (std::size_t point = 0; point < count; ++point) {
        const Vec along =
            subtract(path.m_points[std::min(point + 1, count - 1)], path.m_points[point == 0 ? 0 : point - 1]);
        const Vec side = normalised(cross(path.m_normals[point], along)).value_or(ACROSS);
        const double share = static_cast<double>(point) / static_cast<double>(count - 1);
        const double halfWidth = 0.5 * (layout.m_rootWidth + (layout.m_tipWidth - layout.m_rootWidth) * share);
        const Character::MeshVertex& source = hair.m_vertices[path.m_sources[point]];
        for (const double sign : {-1.0, 1.0}) {
            const Vec position = add(path.m_points[point], scale(side, sign * halfWidth));
            Character::MeshVertex vertex = source;
            vertex.m_position = {
                static_cast<float>(position[0]), static_cast<float>(position[1]), static_cast<float>(position[2])};
            vertex.m_normal = {
                static_cast<float>(path.m_normals[point][0]),
                static_cast<float>(path.m_normals[point][1]),
                static_cast<float>(path.m_normals[point][2])};
            vertex.m_uv = {static_cast<float>(share), sign < 0.0 ? lowV : highV};
            cards.m_mesh.m_vertices.push_back(vertex);
            cards.m_sourceVertices.push_back(path.m_sources[point]);
        }
    }
    for (std::uint32_t segment = 0; segment + 1 < count; ++segment) {
        const std::uint32_t right = first + 2 * segment;
        const std::uint32_t left = right + 1;
        const std::uint32_t nextRight = right + 2;
        const std::uint32_t nextLeft = right + 3;
        cards.m_mesh.m_indices.insert(
            cards.m_mesh.m_indices.end(), {right, nextRight, nextLeft, right, nextLeft, left});
    }
}

}  // namespace

HairCards growHairCards(
    const Character::CharacterMesh& hair,
    std::span<const std::uint32_t> indices,
    const RgbaImage& texture,
    const HairCardLayout& layout) {
    HairCards cards;
    if (texture.m_width == 0 || texture.m_height == 0 || layout.m_segments == 0 || layout.m_bands == 0) {
        return cards;
    }
    std::vector<Triangle> triangles;
    std::vector<double> cumulativeArea;
    double area = 0.0;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += 3) {
        if (const std::optional<Triangle> triangle = triangleOf(hair, indices.subspan(corner).first<3>())) {
            area += triangle->m_area;
            triangles.push_back(*triangle);
            cumulativeArea.push_back(area);
        }
    }
    if (triangles.empty()) {
        return cards;
    }
    const NearestTriangles nearest(hair, triangles);
    const std::vector<Vec> smoothed = smoothedDirections(hair, triangles, layout.m_normalSmoothing, Field::NORMAL);
    const std::vector<Vec> flows = smoothedDirections(hair, triangles, layout.m_flowSmoothing, Field::FLOW);
    const auto flowAt = [&](const Hit& hit, const Vec& towards) {
        const Triangle& triangle = triangles[hit.m_triangle];
        Vec blended{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            blended =
                add(blended,
                    scale(agreeing(flows[triangle.m_corners[corner]], towards, Field::FLOW), hit.m_weights[corner]));
        }
        return normalised(onPlane(blended, triangle.m_normal))
            .value_or(agreeing(triangle.m_strand, towards, Field::FLOW));
    };
    const auto normalAt = [&](const Hit& hit) {
        const Triangle& triangle = triangles[hit.m_triangle];
        Vec blended{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            blended = add(blended, scale(smoothed[triangle.m_corners[corner]], hit.m_weights[corner]));
        }
        return normalised(blended).value_or(triangle.m_normal);
    };
    Random random(layout.m_seed);
    const auto roots = static_cast<std::size_t>(std::llround(area * layout.m_cardsPerSquareMetre));
    for (std::size_t root = 0; root < roots; ++root) {
        const double pick = random.next() * area;
        const std::size_t start = std::min(
            static_cast<std::size_t>(std::ranges::upper_bound(cumulativeArea, pick) - cumulativeArea.begin()),
            triangles.size() - 1);
        double first = random.next();
        double second = random.next();
        if (first + second > 1.0) {
            first = 1.0 - first;
            second = 1.0 - second;
        }
        const double length = layout.m_length * (SHORTEST_SHARE + (1.0 - SHORTEST_SHARE) * random.next());
        const double lift = layout.m_lift * (LOWEST_LIFT_SHARE + (1.0 - LOWEST_LIFT_SHARE) * random.next());
        const auto band = std::min(
            static_cast<std::uint32_t>(random.next() * static_cast<double>(layout.m_bands)), layout.m_bands - 1);
        const double strayLift = random.next() < layout.m_strays ? layout.m_strayLift * layout.m_length : 0.0;
        const Triangle& rootTriangle = triangles[start];
        const std::array<double, 3> rootWeights{1.0 - first - second, first, second};
        if (alphaAt(hair, rootTriangle, rootWeights, texture) < OPAQUE_ROOT) {
            continue;
        }
        Vec rootPoint{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            rootPoint =
                add(rootPoint, scale(positionOf(hair.m_vertices[rootTriangle.m_corners[corner]]), rootWeights[corner]));
        }
        Hit hit{.m_triangle = start, .m_point = rootPoint, .m_weights = rootWeights};
        CardPath path;
        Vec direction = flowAt(hit, rootTriangle.m_strand);
        const double step = length / static_cast<double>(layout.m_segments);
        for (std::uint32_t segment = 0; segment <= layout.m_segments; ++segment) {
            if (segment > 0) {
                const Vec previous = hit.m_point;
                hit = nearest.nearest(add(hit.m_point, scale(direction, step)));
                const Vec moved = subtract(hit.m_point, previous);
                if (dot(moved, moved) < SHORTEST_STEP_SHARE * SHORTEST_STEP_SHARE * step * step ||
                    alphaAt(hair, triangles[hit.m_triangle], hit.m_weights, texture) < OPAQUE_STEP) {
                    break;
                }
                const Vec strand = flowAt(hit, direction);
                direction = normalised(onPlane(add(direction, strand), triangles[hit.m_triangle].m_normal))
                                .value_or(triangles[hit.m_triangle].m_strand);
            }
            const Vec normal = normalAt(hit);
            const double share = static_cast<double>(segment) / static_cast<double>(layout.m_segments);
            path.m_points.push_back(add(hit.m_point, scale(normal, lift + strayLift * share * share)));
            path.m_normals.push_back(normal);
            path.m_sources.push_back(nearestCorner(triangles[hit.m_triangle], hit.m_weights));
        }
        if (path.m_points.size() >= 2) {
            addRibbon(hair, path, layout, band, cards);
        }
    }
    return cards;
}

StrandTiles strandCardTiles(
    std::uint32_t length,
    std::uint32_t width,
    std::uint32_t bands,
    std::uint32_t strandsPerBand,
    std::uint32_t seed) {
    StrandTiles tiles{
        .m_colour = makeImage(length, width, Colour{0.0f, 0.0f, 0.0f, 0.0f}),
        .m_shift = makeImage(length, width, Colour{NO_SHIFT, NO_SHIFT, NO_SHIFT, 1.0f})};
    std::vector<float> alpha(static_cast<std::size_t>(length) * width, 0.0f);
    std::vector<float> grey(alpha.size(), 0.0f);
    std::vector<float> shift(alpha.size(), NO_SHIFT);
    Random random(seed);
    for (std::uint32_t band = 0; band < bands; ++band) {
        const double bandWidth = static_cast<double>(width) / static_cast<double>(bands);
        for (std::uint32_t strand = 0; strand < strandsPerBand; ++strand) {
            const double spacing = bandWidth / static_cast<double>(strandsPerBand);
            const double offset =
                (static_cast<double>(strand) + 0.5) * spacing + (random.next() - 0.5) * 2.0 * STRAND_JITTER * spacing;
            const double centre = static_cast<double>(band) * bandWidth + offset;
            const double fromMiddle = std::abs(2.0 * offset / bandWidth - 1.0);
            const double edge = 1.0 - EDGE_FADE * fromMiddle * fromMiddle;
            const double reach = SHORTEST_STRAND + (1.0 - SHORTEST_STRAND) * random.next();
            const double brightness = DIMMEST_STRAND + (1.0 - DIMMEST_STRAND) * random.next();
            const double opacity = FAINTEST_STRAND + (1.0 - FAINTEST_STRAND) * random.next();
            const auto strandShift = static_cast<float>(random.next());
            const double phase = random.next() * 2.0 * std::numbers::pi;
            const double waves = 1.0 + (MOST_STRAND_WAVES - 1.0) * random.next();
            for (std::uint32_t x = 0; x < length; ++x) {
                const double along = (static_cast<double>(x) + 0.5) / static_cast<double>(length);
                if (along > reach) {
                    break;
                }
                const double taperStart = reach * (1.0 - TAPERED_SHARE);
                const double halfWidth =
                    along > taperStart ? STRAND_HALF_WIDTH * (reach - along) / (reach - taperStart) : STRAND_HALF_WIDTH;
                const double shade = ROOT_SHADE + (1.0 - ROOT_SHADE) * std::min(along / SHADED_SHARE, 1.0);
                const double middle =
                    centre + STRAND_WAVE_TEXELS * std::sin(2.0 * std::numbers::pi * waves * along + phase);
                const auto top = static_cast<std::int64_t>(std::floor(middle - halfWidth - 1.0));
                const auto bottom = static_cast<std::int64_t>(std::ceil(middle + halfWidth + 1.0));
                for (std::int64_t y = std::max<std::int64_t>(top, 0);
                     y <= std::min<std::int64_t>(bottom, static_cast<std::int64_t>(width) - 1);
                     ++y) {
                    const auto coverage = static_cast<float>(
                        edge * opacity *
                        std::clamp(halfWidth + 0.5 - std::abs(static_cast<double>(y) + 0.5 - middle), 0.0, 1.0));
                    const std::size_t index = static_cast<std::size_t>(y) * length + x;
                    if (coverage > alpha[index]) {
                        alpha[index] = coverage;
                        grey[index] = static_cast<float>(brightness * shade);
                        shift[index] = strandShift;
                    }
                }
            }
        }
    }
    for (std::uint32_t y = 0; y < width; ++y) {
        for (std::uint32_t x = 0; x < length; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) * length + x;
            setPixel(tiles.m_colour, x, y, Colour{grey[index], grey[index], grey[index], alpha[index]});
            setPixel(tiles.m_shift, x, y, Colour{shift[index], NO_SHIFT, NO_SHIFT, 1.0f});
        }
    }
    return tiles;
}

}  // namespace MakersDozen::Tools::Surface
