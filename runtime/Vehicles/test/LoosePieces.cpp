#include "LoosePieces.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <utility>

namespace MakersDozen::Vehicles::TestSupport {

using Junk::Core::Aabb;
using Junk::Core::Vec3;

namespace {

using Triangle = std::array<Vec3, 3>;

/// Things that are joined to groups step by step.
class Groups final {
public:
    explicit Groups(std::size_t count) : m_next(count) {
        std::iota(m_next.begin(), m_next.end(), std::size_t{0});
    }

    [[nodiscard]] std::size_t groupOf(std::size_t thing) {
        while (m_next[thing] != thing) {
            m_next[thing] = m_next[m_next[thing]];
            thing = m_next[thing];
        }
        return thing;
    }

    void join(std::size_t first, std::size_t second) {
        m_next[groupOf(first)] = groupOf(second);
    }

private:
    std::vector<std::size_t> m_next;
};

struct Piece {
    std::vector<Triangle> m_triangles{};
    Aabb m_bounds{};
};

Aabb boundsOf(const Triangle& triangle) {
    Aabb bounds;
    for (const Vec3& corner : triangle) {
        bounds = merge(bounds, corner);
    }
    return bounds;
}

bool areNear(const Aabb& first, const Aabb& second, float room) {
    return first.min.x <= second.max.x + room && second.min.x <= first.max.x + room &&
           first.min.y <= second.max.y + room && second.min.y <= first.max.y + room &&
           first.min.z <= second.max.z + room && second.min.z <= first.max.z + room;
}

/// The first vertex of `mesh` at the place of each of its vertices.
std::vector<std::size_t> firstsOf(const ShapeMesh& mesh) {
    constexpr float FINENESS = 2.0e4f;
    std::map<std::array<std::int64_t, 3>, std::size_t> places;
    std::vector<std::size_t> firsts;
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        const Vec3& at = mesh.m_vertices[vertex].m_position;
        const std::array place{
            std::int64_t{std::lround(at.x * FINENESS)},
            std::int64_t{std::lround(at.y * FINENESS)},
            std::int64_t{std::lround(at.z * FINENESS)}};
        firsts.push_back(places.try_emplace(place, vertex).first->second);
    }
    return firsts;
}

/// Adds the pieces of `mesh` to `pieces`, turned half around the way up where `isTurned`, with its origin at `origin`.
void addPieces(std::vector<Piece>& pieces, const ShapeMesh& mesh, const Vec3& origin, bool isTurned) {
    Groups groups(mesh.m_vertices.size());
    const std::vector<std::size_t> firsts = firstsOf(mesh);
    for (std::size_t vertex = 0; vertex < firsts.size(); ++vertex) {
        groups.join(vertex, firsts[vertex]);
    }
    for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
        groups.join(mesh.m_indices[first], mesh.m_indices[first + 1]);
        groups.join(mesh.m_indices[first], mesh.m_indices[first + 2]);
    }
    std::map<std::size_t, Piece> found;
    const float way = isTurned ? -1.0f : 1.0f;
    for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
        Triangle triangle;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const Vec3& at = mesh.m_vertices[mesh.m_indices[first + corner]].m_position;
            triangle[corner] = origin + Vec3{way * at.x, at.y, way * at.z};
        }
        Piece& piece = found[groups.groupOf(mesh.m_indices[first])];
        piece.m_triangles.push_back(triangle);
        piece.m_bounds = merge(piece.m_bounds, boundsOf(triangle));
    }
    for (auto& [group, piece] : found) {
        pieces.push_back(std::move(piece));
    }
}

/// How far `point` is from the line between `from` and `to`.
float distanceTo(const Vec3& point, const Vec3& from, const Vec3& to) {
    const Vec3 way = to - from;
    const float share = dot(point - from, way) / std::max(dot(way, way), 1.0e-12f);
    return length(point - from - way * std::clamp(share, 0.0f, 1.0f));
}

float distanceTo(const Vec3& point, const Triangle& triangle) {
    const auto& [a, b, c] = triangle;
    const Vec3 normal = cross(b - a, c - a);
    const float size = dot(normal, normal);
    const bool isAbove = size > 0.0f && dot(cross(b - a, point - a), normal) >= 0.0f &&
                         dot(cross(c - b, point - b), normal) >= 0.0f && dot(cross(a - c, point - c), normal) >= 0.0f;
    if (isAbove) {
        return std::abs(dot(point - a, normal)) / std::sqrt(size);
    }
    return std::min({distanceTo(point, a, b), distanceTo(point, b, c), distanceTo(point, c, a)});
}

bool passesThrough(const Vec3& from, const Vec3& to, const Triangle& triangle) {
    const Vec3 way = to - from;
    const Vec3 across = triangle[1] - triangle[0];
    const Vec3 down = triangle[2] - triangle[0];
    const Vec3 normal = cross(way, down);
    const float size = dot(across, normal);
    if (std::abs(size) < 1.0e-14f) {
        return false;
    }
    const Vec3 start = from - triangle[0];
    const Vec3 side = cross(start, across);
    const float first = dot(start, normal) / size;
    const float second = dot(way, side) / size;
    const float along = dot(down, side) / size;
    return first >= 0.0f && second >= 0.0f && first + second <= 1.0f && along >= 0.0f && along <= 1.0f;
}

bool touches(const Triangle& first, const Triangle& second, float room) {
    for (std::size_t corner = 0; corner < 3; ++corner) {
        if (distanceTo(first[corner], second) <= room ||
            passesThrough(first[corner], first[(corner + 1) % 3], second)) {
            return true;
        }
    }
    return false;
}

/// The triangles of `piece` that are near `bounds`.
std::vector<Triangle> trianglesNear(const Piece& piece, const Aabb& bounds, float room) {
    std::vector<Triangle> near;
    std::ranges::copy_if(piece.m_triangles, std::back_inserter(near), [&](const Triangle& triangle) {
        return areNear(boundsOf(triangle), bounds, room);
    });
    return near;
}

bool touches(const Piece& first, const Piece& second, float room) {
    if (!areNear(first.m_bounds, second.m_bounds, room)) {
        return false;
    }
    const std::vector<Triangle> others = trianglesNear(second, first.m_bounds, room);
    return std::ranges::any_of(trianglesNear(first, second.m_bounds, room), [&](const Triangle& triangle) {
        const Aabb bounds = boundsOf(triangle);
        return std::ranges::any_of(others, [&](const Triangle& other) {
            return areNear(bounds, boundsOf(other), room) &&
                   (touches(triangle, other, room) || touches(other, triangle, room));
        });
    });
}

}  // namespace

std::vector<LoosePieces> loosePiecesOf(const VehicleFrame& frame, const VehicleShape& shape, float room) {
    std::vector<Piece> pieces;
    for (const ShapePart& part : shape.m_parts) {
        addPieces(pieces, part.m_solid, {}, false);
        addPieces(pieces, part.m_glass, {}, false);
    }
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        for (const bool isLeft : {true, false}) {
            if (isLeft || !frame.m_axles[axle].m_isSingle) {
                const Vec3 middle = frame.wheelMiddle(axle, isLeft);
                addPieces(pieces, shape.wheelAt(axle), middle, !isLeft);
                addPieces(pieces, shape.hubAt(axle), middle, !isLeft);
            }
        }
    }
    Groups groups(pieces.size());
    for (std::size_t first = 0; first < pieces.size(); ++first) {
        for (std::size_t second = first + 1; second < pieces.size(); ++second) {
            if (groups.groupOf(first) != groups.groupOf(second) && touches(pieces[first], pieces[second], room)) {
                groups.join(first, second);
            }
        }
    }
    std::map<std::size_t, LoosePieces> found;
    for (std::size_t piece = 0; piece < pieces.size(); ++piece) {
        LoosePieces& group = found[groups.groupOf(piece)];
        group.m_bounds = merge(group.m_bounds, pieces[piece].m_bounds);
        group.m_triangles += pieces[piece].m_triangles.size();
    }
    std::vector<LoosePieces> loose;
    for (const auto& [group, joined] : found) {
        loose.push_back(joined);
    }
    if (!loose.empty()) {
        loose.erase(std::ranges::max_element(loose, {}, &LoosePieces::m_triangles));
    }
    return loose;
}

std::vector<Vec3> piecesInsideOut(const VehicleShape& shape) {
    struct Hollow {
        Vec3 m_at{};
        float m_volume = 0.0f;
        bool m_isClosed = true;
    };
    std::vector<Vec3> found;
    for (const ShapePart& part : shape.m_parts) {
        const ShapeMesh& mesh = part.m_solid;
        const std::vector<std::size_t> firsts = firstsOf(mesh);
        Groups groups(firsts.size());
        std::map<std::pair<std::size_t, std::size_t>, int> edges;
        for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const std::size_t from = firsts[mesh.m_indices[first + corner]];
                const std::size_t to = firsts[mesh.m_indices[first + (corner + 1) % 3]];
                groups.join(from, to);
                ++edges[{from, to}];
                --edges[{to, from}];
            }
        }
        std::map<std::size_t, Hollow> pieces;
        for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
            const Vec3& a = mesh.m_vertices[mesh.m_indices[first]].m_position;
            const Vec3& b = mesh.m_vertices[mesh.m_indices[first + 1]].m_position;
            const Vec3& c = mesh.m_vertices[mesh.m_indices[first + 2]].m_position;
            Hollow& piece = pieces.try_emplace(groups.groupOf(firsts[mesh.m_indices[first]]), Hollow{a}).first->second;
            piece.m_volume += dot(a - piece.m_at, cross(b - piece.m_at, c - piece.m_at)) / 6.0f;
        }
        for (const auto& [ends, balance] : edges) {
            if (balance != 0) {
                pieces.at(groups.groupOf(ends.first)).m_isClosed = false;
            }
        }
        for (const auto& [group, piece] : pieces) {
            if (piece.m_isClosed && piece.m_volume < -1.0e-8f) {
                found.push_back(piece.m_at);
            }
        }
    }
    return found;
}

}  // namespace MakersDozen::Vehicles::TestSupport
