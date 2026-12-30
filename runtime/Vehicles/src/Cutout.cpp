#include "Cutout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <utility>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

using Loop = std::vector<Vec2>;
using Triangle = std::array<std::uint32_t, 3>;

/// How far apart the points are whose difference gives a direction.
constexpr float STEP = 0.0008f;
/// The most an inner corner is moved, against the width of the edge.
constexpr float MOST_MITRE = 2.6f;
constexpr float RIM_SHADE = 0.75f;
constexpr float EDGE_SHADE = 0.40f;
constexpr std::size_t MOST_FLIP_PASSES = 24;
constexpr std::size_t MOST_SPLIT_PASSES = 7;
constexpr std::size_t MOST_BEVEL_PASSES = 12;
/// How much of an edge has to be left within its bevel.
constexpr float LEAST_EDGE = 0.2f;
/// How much of a narrow place the bevel at one of its sides may take.
constexpr float MOST_NARROWED = 0.3f;

float turnOf(const Vec2& a, const Vec2& b, const Vec2& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

float lengthOf(const Vec2& way) {
    return std::hypot(way.x, way.y);
}

Vec2 between(const Vec2& a, const Vec2& b, float share) {
    return a + (b - a) * share;
}

float areaOf(const Loop& loop) {
    float area = 0.0f;
    for (std::size_t index = 0; index < loop.size(); ++index) {
        const Vec2& from = loop[index];
        const Vec2& to = loop[(index + 1) % loop.size()];
        area += from.x * to.y - to.x * from.y;
    }
    return 0.5f * area;
}

/// The points along `outline`, with its corners rounded and no two further apart than a cell.
Loop drawn(const Outline& outline, const CutoutMesh& mesh) {
    Loop corners;
    for (std::size_t index = 0; index < outline.size(); ++index) {
        const auto pointOf = [&](std::size_t at) {
            const Corner& corner = outline[at % outline.size()];
            return Vec2{corner.m_along, corner.m_up};
        };
        const Vec2 before = pointOf(index + outline.size() - 1);
        const Vec2 corner = pointOf(index);
        const Vec2 after = pointOf(index + 1);
        const float into = lengthOf(corner - before);
        const float outOf = lengthOf(after - corner);
        const float round = std::min({outline[index].m_round, 0.5f * into, 0.5f * outOf});
        if (mesh.m_turn <= 0.0f || round < 2.0f * mesh.m_bevel || into <= 0.0f || outOf <= 0.0f) {
            corners.push_back(corner);
            continue;
        }
        const Vec2 start = between(corner, before, round / into);
        const Vec2 end = between(corner, after, round / outOf);
        const float bend = std::abs(std::atan2(
            turnOf(before, corner, after),
            (corner.x - before.x) * (after.x - corner.x) + (corner.y - before.y) * (after.y - corner.y)));
        const auto steps = static_cast<std::size_t>(std::ceil(bend / mesh.m_turn));
        if (steps < 2) {
            corners.push_back(corner);
            continue;
        }
        for (std::size_t step = 0; step <= steps; ++step) {
            const float share = static_cast<float>(step) / static_cast<float>(steps);
            corners.push_back(between(between(start, corner, share), between(corner, end, share), share));
        }
    }
    Loop loop;
    for (std::size_t index = 0; index < corners.size(); ++index) {
        const Vec2& from = corners[index];
        const Vec2& to = corners[(index + 1) % corners.size()];
        const float size = lengthOf(to - from);
        if (size < 0.0004f) {
            continue;
        }
        const auto parts = static_cast<std::size_t>(std::ceil(size / mesh.m_cell));
        for (std::size_t part = 0; part < parts; ++part) {
            loop.push_back(between(from, to, static_cast<float>(part) / static_cast<float>(parts)));
        }
    }
    return loop;
}

/// The way out of the sheet at each point of a loop that has the sheet at its left, long enough to move its edges by 1.
std::vector<Vec2> waysOut(const Loop& loop) {
    std::vector<Vec2> ways;
    ways.reserve(loop.size());
    for (std::size_t index = 0; index < loop.size(); ++index) {
        const Vec2 into = loop[index] - loop[(index + loop.size() - 1) % loop.size()];
        const Vec2 outOf = loop[(index + 1) % loop.size()] - loop[index];
        const Vec2 first = Vec2{into.y, -into.x} * (1.0f / lengthOf(into));
        const Vec2 second = Vec2{outOf.y, -outOf.x} * (1.0f / lengthOf(outOf));
        const Vec2 sum = first + second;
        const float size = std::max(lengthOf(sum), 1.0e-4f);
        const float reach = std::min(2.0f / size, MOST_MITRE);
        ways.push_back(sum * (reach / size));
    }
    return ways;
}

/// How far it is from the point `index` of `loop` against `way` to the other side of the sheet.
float widthAt(const Loop& loop, std::size_t index, const Vec2& way) {
    const Vec2& from = loop[index];
    const Vec2 to = from - way * (1.0f / lengthOf(way));
    float width = std::numeric_limits<float>::max();
    for (std::size_t edge = 0; edge < loop.size(); ++edge) {
        const std::size_t next = (edge + 1) % loop.size();
        if (edge == index || next == index) {
            continue;
        }
        const float first = turnOf(from, to, loop[edge]);
        const float second = turnOf(from, to, loop[next]);
        if ((first > 0.0f) == (second > 0.0f)) {
            continue;
        }
        const Vec2 crossing = between(loop[edge], loop[next], first / (first - second));
        const float away = (crossing.x - from.x) * (to.x - from.x) + (crossing.y - from.y) * (to.y - from.y);
        width = away > 0.0f ? std::min(width, away) : width;
    }
    return width;
}

/// `loop`, moved into the sheet by `bevel` against `ways`, and by less where the sheet is narrower than that needs or
/// a corner is tighter.
Loop movedIn(const Loop& loop, const std::vector<Vec2>& ways, float bevel) {
    if (bevel <= 0.0f) {
        return loop;
    }
    const std::size_t count = loop.size();
    std::vector<float> reaches;
    for (std::size_t index = 0; index < count; ++index) {
        reaches.push_back(std::min(bevel, MOST_NARROWED * widthAt(loop, index, ways[index]) / lengthOf(ways[index])));
    }
    const auto limit = [&](std::size_t index, std::size_t beside) {
        reaches[index] = std::min(reaches[index], reaches[beside] + 0.5f * lengthOf(loop[index] - loop[beside]));
    };
    const auto pointAt = [&](std::size_t index) { return loop[index] - ways[index] * reaches[index]; };
    bool isTooFar = true;
    for (std::size_t pass = 0; pass < MOST_BEVEL_PASSES && isTooFar; ++pass) {
        for (std::size_t step = 0; step < 2 * count; ++step) {
            limit((step + 1) % count, step % count);
        }
        for (std::size_t step = 2 * count; step-- > 0;) {
            limit(step % count, (step + 1) % count);
        }
        isTooFar = false;
        for (std::size_t index = 0; index < count; ++index) {
            const std::size_t next = (index + 1) % count;
            const Vec2 edge = loop[next] - loop[index];
            const Vec2 moved = pointAt(next) - pointAt(index);
            if (moved.x * edge.x + moved.y * edge.y < LEAST_EDGE * (edge.x * edge.x + edge.y * edge.y)) {
                reaches[index] *= 0.5f;
                reaches[next] *= 0.5f;
                isTooFar = true;
            }
        }
    }
    Loop inner;
    for (std::size_t index = 0; index < count; ++index) {
        inner.push_back(pointAt(index));
    }
    return inner;
}

/// Fills loops with triangles that are as even as can be.
class Filling final {
public:
    /// The first of `loops` runs around the sheet with it at its left, and the others around its holes.
    Filling(const std::vector<Loop>& loops, float cell) {
        std::vector<std::vector<std::uint32_t>> rings;
        for (const Loop& loop : loops) {
            std::vector<std::uint32_t>& ring = rings.emplace_back();
            for (const Vec2& point : loop) {
                ring.push_back(static_cast<std::uint32_t>(m_points.size()));
                m_points.push_back(point);
            }
        }
        clip(joined(rings));
        even();
        for (std::size_t pass = 0; pass < MOST_SPLIT_PASSES && split(cell); ++pass) {
            even();
        }
    }

    [[nodiscard]] const std::vector<Vec2>& points() const noexcept {
        return m_points;
    }

    [[nodiscard]] const std::vector<Triangle>& triangles() const noexcept {
        return m_triangles;
    }

private:
    using Ring = std::vector<std::uint32_t>;
    using Edge = std::pair<std::uint32_t, std::uint32_t>;

    [[nodiscard]] bool crosses(std::uint32_t a, std::uint32_t b, const Ring& ring) const {
        for (std::size_t index = 0; index < ring.size(); ++index) {
            const std::uint32_t c = ring[index];
            const std::uint32_t d = ring[(index + 1) % ring.size()];
            if (c == a || c == b || d == a || d == b) {
                continue;
            }
            const auto side = [&](std::uint32_t from, std::uint32_t to, std::uint32_t point) {
                return turnOf(m_points[from], m_points[to], m_points[point]) > 0.0f;
            };
            if (side(a, b, c) != side(a, b, d) && side(c, d, a) != side(c, d, b)) {
                return true;
            }
        }
        return false;
    }

    /// Whether the way from the corner `at` of `ring` to `point` starts out on the side of the sheet. A corner that is
    /// on the ring twice has the sheet between other neighbours each time.
    [[nodiscard]] bool isWithin(const Ring& ring, std::size_t at, std::uint32_t point) const {
        const Vec2& before = m_points[ring[(at + ring.size() - 1) % ring.size()]];
        const Vec2& corner = m_points[ring[at]];
        const Vec2& after = m_points[ring[(at + 1) % ring.size()]];
        const bool isLeftOfFirst = turnOf(before, corner, m_points[point]) > 0.0f;
        const bool isLeftOfSecond = turnOf(corner, after, m_points[point]) > 0.0f;
        return turnOf(before, corner, after) > 0.0f ? isLeftOfFirst && isLeftOfSecond : isLeftOfFirst || isLeftOfSecond;
    }

    /// One ring around everything, which runs to each hole and back.
    [[nodiscard]] Ring joined(const std::vector<Ring>& rings) const {
        Ring outer = rings.front();
        for (std::size_t hole = 1; hole < rings.size(); ++hole) {
            const Ring& inner = rings[hole];
            std::array<std::size_t, 2> best{};
            float nearest = std::numeric_limits<float>::max();
            for (std::size_t at = 0; at < outer.size(); ++at) {
                for (std::size_t to = 0; to < inner.size(); ++to) {
                    const float apart = lengthOf(m_points[outer[at]] - m_points[inner[to]]);
                    const auto isFree = [&] {
                        return isWithin(outer, at, inner[to]) && !crosses(outer[at], inner[to], outer) &&
                               std::none_of(rings.begin() + 1, rings.end(), [&](const Ring& ring) {
                                   return crosses(outer[at], inner[to], ring);
                               });
                    };
                    if (apart < nearest && isFree()) {
                        nearest = apart;
                        best = {at, to};
                    }
                }
            }
            Ring bridge;
            for (std::size_t step = 0; step <= inner.size(); ++step) {
                bridge.push_back(inner[(best[1] + step) % inner.size()]);
            }
            bridge.push_back(outer[best[0]]);
            outer.insert(outer.begin() + static_cast<std::ptrdiff_t>(best[0]) + 1, bridge.begin(), bridge.end());
        }
        return outer;
    }

    /// Cuts off one ear after another.
    void clip(Ring ring) {
        while (ring.size() > 3) {
            std::size_t chosen = 0;
            float least = std::numeric_limits<float>::max();
            for (std::size_t index = 0; index < ring.size(); ++index) {
                const std::uint32_t a = ring[(index + ring.size() - 1) % ring.size()];
                const std::uint32_t b = ring[index];
                const std::uint32_t c = ring[(index + 1) % ring.size()];
                const float size = lengthOf(m_points[c] - m_points[a]);
                if (size < least && turnOf(m_points[a], m_points[b], m_points[c]) > 0.0f && isEmpty(a, b, c, ring)) {
                    least = size;
                    chosen = index;
                }
            }
            const std::uint32_t a = ring[(chosen + ring.size() - 1) % ring.size()];
            const std::uint32_t c = ring[(chosen + 1) % ring.size()];
            m_triangles.push_back({a, ring[chosen], c});
            ring.erase(ring.begin() + static_cast<std::ptrdiff_t>(chosen));
        }
        m_triangles.push_back({ring[0], ring[1], ring[2]});
    }

    [[nodiscard]] bool isEmpty(std::uint32_t a, std::uint32_t b, std::uint32_t c, const Ring& ring) const {
        return std::ranges::none_of(ring, [&](std::uint32_t point) {
            if (point == a || point == b || point == c) {
                return false;
            }
            const Vec2& at = m_points[point];
            return turnOf(m_points[a], m_points[b], at) >= 0.0f && turnOf(m_points[b], m_points[c], at) >= 0.0f &&
                   turnOf(m_points[c], m_points[a], at) >= 0.0f;
        });
    }

    /// The triangles at each edge.
    [[nodiscard]] std::map<Edge, std::vector<std::size_t>> edges() const {
        std::map<Edge, std::vector<std::size_t>> edges;
        for (std::size_t index = 0; index < m_triangles.size(); ++index) {
            for (std::size_t side = 0; side < 3; ++side) {
                edges[std::minmax(m_triangles[index][side], m_triangles[index][(side + 1) % 3])].push_back(index);
            }
        }
        return edges;
    }

    [[nodiscard]] static std::uint32_t opposite(const Triangle& triangle, const Edge& edge) {
        return *std::ranges::find_if(
            triangle, [&](std::uint32_t point) { return point != edge.first && point != edge.second; });
    }

    /// How wide the angle at `at` is that looks at the edge from `from` to `to`.
    [[nodiscard]] float angleAt(std::uint32_t at, std::uint32_t from, std::uint32_t to) const {
        const Vec2 first = m_points[from] - m_points[at];
        const Vec2 second = m_points[to] - m_points[at];
        return std::abs(std::atan2(first.x * second.y - first.y * second.x, first.x * second.x + first.y * second.y));
    }

    /// Turns edges between two triangles around where that makes both more even. After Lawson, "Software for C1 Surface
    /// Interpolation".
    void even() {
        for (std::size_t pass = 0; pass < MOST_FLIP_PASSES; ++pass) {
            std::vector<bool> isUsed(m_triangles.size(), false);
            bool hasTurned = false;
            for (const auto& [edge, sides] : edges()) {
                if (sides.size() != 2 || isUsed[sides[0]] || isUsed[sides[1]]) {
                    continue;
                }
                const std::uint32_t c = opposite(m_triangles[sides[0]], edge);
                const std::uint32_t d = opposite(m_triangles[sides[1]], edge);
                const auto& [a, b] = edge;
                const bool isBad = angleAt(c, a, b) + angleAt(d, a, b) > std::numbers::pi_v<float> + 1.0e-3f;
                const bool isAcross =
                    turnOf(m_points[c], m_points[d], m_points[a]) * turnOf(m_points[c], m_points[d], m_points[b]) <
                    0.0f;
                if (!isBad || !isAcross) {
                    continue;
                }
                const bool isLeft = turnOf(m_points[c], m_points[d], m_points[a]) > 0.0f;
                m_triangles[sides[0]] = isLeft ? Triangle{c, d, a} : Triangle{d, c, a};
                m_triangles[sides[1]] = isLeft ? Triangle{d, c, b} : Triangle{c, d, b};
                isUsed[sides[0]] = true;
                isUsed[sides[1]] = true;
                hasTurned = true;
            }
            if (!hasTurned) {
                return;
            }
        }
    }

    /// Halves every edge within the sheet that is longer than `cell`, and returns whether there was one.
    [[nodiscard]] bool split(float cell) {
        std::map<Edge, std::uint32_t> middles;
        for (const auto& [edge, sides] : edges()) {
            if (sides.size() == 2 && lengthOf(m_points[edge.first] - m_points[edge.second]) > cell) {
                middles.emplace(edge, static_cast<std::uint32_t>(m_points.size()));
                m_points.push_back(between(m_points[edge.first], m_points[edge.second], 0.5f));
            }
        }
        if (middles.empty()) {
            return false;
        }
        std::vector<Triangle> finer;
        for (const Triangle& triangle : m_triangles) {
            std::vector<std::uint32_t> ring;
            std::size_t start = 0;
            for (std::size_t side = 0; side < 3; ++side) {
                ring.push_back(triangle[side]);
                const auto middle = middles.find(std::minmax(triangle[side], triangle[(side + 1) % 3]));
                if (middle != middles.end()) {
                    start = ring.size();
                    ring.push_back(middle->second);
                }
            }
            if (ring.size() == 6) {
                finer.push_back({ring[0], ring[1], ring[5]});
                finer.push_back({ring[1], ring[2], ring[3]});
                finer.push_back({ring[3], ring[4], ring[5]});
                finer.push_back({ring[1], ring[3], ring[5]});
                continue;
            }
            for (std::size_t step = 1; step + 1 < ring.size(); ++step) {
                finer.push_back(
                    {ring[start % ring.size()],
                     ring[(start + step) % ring.size()],
                     ring[(start + step + 1) % ring.size()]});
            }
        }
        m_triangles = std::move(finer);
        return true;
    }

    std::vector<Vec2> m_points;
    std::vector<Triangle> m_triangles;
};

/// The surface that a sheet is laid out on.
class Laying final {
public:
    Laying(const CutoutMesh& mesh, const SheetPlace& place, const Loop& outline) : m_mesh(mesh), m_place(place) {
        m_least = outline.front();
        m_most = outline.front();
        for (const Vec2& point : outline) {
            m_least = {std::min(m_least.x, point.x), std::min(m_least.y, point.y)};
            m_most = {std::max(m_most.x, point.x), std::max(m_most.y, point.y)};
        }
    }

    [[nodiscard]] Vec3 normalAt(const Vec2& at) const {
        const Vec3 up = m_place({at.x, at.y + STEP}) - m_place({at.x, at.y - STEP});
        const Vec3 along = m_place({at.x + STEP, at.y}) - m_place({at.x - STEP, at.y});
        return normalize(cross(up, along));
    }

    [[nodiscard]] Vec3 outwardAt(const Vec2& at, const Vec2& way) const {
        const Vec2 step = way * (STEP / std::max(lengthOf(way), 1.0e-6f));
        return normalize(m_place(at + step) - m_place(at - step));
    }

    [[nodiscard]] ShapeVertex vertexAt(const Vec2& at, float depth, Dress dress) const {
        ShapeVertex vertex;
        vertex.m_normal = normalAt(at);
        vertex.m_position = m_place(at) - vertex.m_normal * depth;
        vertex.m_place = at;
        if (m_mesh.m_isLamp) {
            const Vec2 size = m_most - m_least;
            vertex.m_place = {1.0f - 2.0f * (at.x - m_least.x) / size.x, 2.0f * (at.y - m_least.y) / size.y - 1.0f};
        }
        vertex.m_finish = dress.m_finish;
        vertex.m_pattern = dress.m_pattern;
        vertex.m_colour = dress.m_colour;
        vertex.m_shade = m_mesh.m_shade;
        return vertex;
    }

private:
    const CutoutMesh& m_mesh;
    const SheetPlace& m_place;
    Vec2 m_least{};
    Vec2 m_most{};
};

}  // namespace

std::vector<Vec2> edgeOf(const Outline& outline, const CutoutMesh& mesh) {
    return drawn(outline, mesh);
}

void addCutout(
    MeshDraft& draft,
    const Outline& outline,
    std::span<const Outline> holes,
    const CutoutMesh& mesh,
    const SheetPlace& place) {
    std::vector<Loop> loops{drawn(outline, mesh)};
    for (const Outline& hole : holes) {
        loops.push_back(drawn(hole, mesh));
    }
    std::vector<std::vector<Vec2>> ways;
    std::vector<Loop> inner;
    for (std::size_t index = 0; index < loops.size(); ++index) {
        const bool isRight = (areaOf(loops[index]) > 0.0f) == (index == 0);
        if (!isRight) {
            std::ranges::reverse(loops[index]);
        }
        ways.push_back(waysOut(loops[index]));
        inner.push_back(movedIn(loops[index], ways[index], mesh.m_bevel));
    }
    const Laying laying(mesh, place, loops.front());
    const Filling filling(inner, mesh.m_cell);
    ShapeMesh sheet;
    const auto addFace = [&](float depth, Dress dress, bool isBack) {
        const auto base = static_cast<std::uint32_t>(sheet.m_vertices.size());
        std::vector<Vec2> points = filling.points();
        if (isBack) {
            auto edge = points.begin();
            for (const Loop& loop : loops) {
                edge = std::ranges::copy(loop, edge).out;
            }
        }
        for (const Vec2& point : points) {
            ShapeVertex vertex = laying.vertexAt(point, depth, dress);
            if (isBack) {
                vertex.m_normal = -vertex.m_normal;
                vertex.m_shade *= EDGE_SHADE;
            }
            sheet.m_vertices.push_back(vertex);
        }
        for (const Triangle& triangle : filling.triangles()) {
            sheet.m_indices.insert(sheet.m_indices.end(), {base + triangle[0], base + triangle[1], base + triangle[2]});
        }
    };
    addFace(0.0f, mesh.m_outside, false);
    if (mesh.m_hasBack) {
        addFace(mesh.m_thickness, mesh.m_inside, true);
    }
    const auto addStrip = [&](std::size_t loop, const auto& first, const auto& second) {
        const auto base = static_cast<std::uint32_t>(sheet.m_vertices.size());
        const auto count = static_cast<std::uint32_t>(loops[loop].size());
        for (std::uint32_t point = 0; point < count; ++point) {
            sheet.m_vertices.push_back(first(point));
            sheet.m_vertices.push_back(second(point));
        }
        for (std::uint32_t point = 0; point < count; ++point) {
            const std::uint32_t a = base + 2 * point;
            const std::uint32_t b = base + 2 * ((point + 1) % count);
            sheet.m_indices.insert(sheet.m_indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    };
    for (std::size_t loop = 0; loop < loops.size() && mesh.m_thickness > 0.0f; ++loop) {
        const auto rim = [&](std::uint32_t point, float depth, float lean, float shade) {
            ShapeVertex vertex = laying.vertexAt(loops[loop][point], depth, mesh.m_outside);
            const Vec3 out = laying.outwardAt(loops[loop][point], ways[loop][point]);
            vertex.m_normal = normalize(out + vertex.m_normal * lean);
            vertex.m_shade *= shade;
            return vertex;
        };
        if (mesh.m_bevel > 0.0f) {
            addStrip(
                loop,
                [&](std::uint32_t point) { return laying.vertexAt(inner[loop][point], 0.0f, mesh.m_outside); },
                [&](std::uint32_t point) { return rim(point, 0.7f * mesh.m_bevel, 0.35f, RIM_SHADE); });
        }
        addStrip(
            loop,
            [&](std::uint32_t point) { return rim(point, 0.7f * mesh.m_bevel, 0.35f, RIM_SHADE); },
            [&](std::uint32_t point) { return rim(point, mesh.m_thickness, 0.0f, EDGE_SHADE); });
    }
    draft.addMesh(sheet);
}

}  // namespace MakersDozen::Vehicles
