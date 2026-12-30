#include "MeshDraft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <utility>
#include <vector>

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float LEAST_AREA = 1.0e-10f;
constexpr float LEAST_LENGTH = 1.0e-6f;
/// How near the ends of a tube are to each other when it runs back into itself.
constexpr float CLOSED = 1.0e-4f;
/// How dark the bottom of a gap between two panels is.
constexpr float LIP_SHADE = 0.45f;
constexpr float GAP_SHADE = 0.12f;
constexpr float REBATE_SHADE = 0.08f;

ShapeVertex vertexOf(const SheetPoint& point, Dress dress) {
    return {
        point.m_position,
        point.m_normal,
        point.m_place,
        dress.m_finish,
        dress.m_pattern,
        point.m_shade,
        dress.m_colour};
}

/// A direction at a right angle to `direction`.
Vec3 besides(const Vec3& direction) {
    const Vec3 other = std::abs(direction.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    return normalize(cross(other, direction));
}

}  // namespace

void MeshDraft::addFacing(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    const ShapeVertex& first = m_mesh.m_vertices[a];
    const ShapeVertex& second = m_mesh.m_vertices[b];
    const ShapeVertex& third = m_mesh.m_vertices[c];
    const Vec3 across = cross(second.m_position - first.m_position, third.m_position - first.m_position);
    if (dot(across, across) < LEAST_AREA * LEAST_AREA) {
        return;
    }
    const bool isTurned = dot(across, first.m_normal + second.m_normal + third.m_normal) < 0.0f;
    m_mesh.m_indices.insert(m_mesh.m_indices.end(), {a, isTurned ? c : b, isTurned ? b : c});
}

void MeshDraft::add(const Sheet& sheet, Dress dress) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    const auto columns = static_cast<std::uint32_t>(sheet.columnCount());
    for (std::size_t row = 0; row < sheet.rowCount(); ++row) {
        for (std::size_t column = 0; column < sheet.columnCount(); ++column) {
            m_mesh.m_vertices.push_back(vertexOf(sheet.at(column, row), dress));
        }
    }
    for (std::uint32_t row = 0; row + 1 < sheet.rowCount(); ++row) {
        for (std::uint32_t column = 0; column + 1 < columns; ++column) {
            const std::uint32_t a = base + row * columns + column;
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + columns;
            const std::uint32_t d = c + 1;
            const std::vector<ShapeVertex>& vertices = m_mesh.m_vertices;
            const float falling = lengthSquared(vertices[a].m_position - vertices[d].m_position);
            const float rising = lengthSquared(vertices[b].m_position - vertices[c].m_position);
            if (falling < rising) {
                addFacing(a, b, d);
                addFacing(a, d, c);
            } else {
                addFacing(a, b, c);
                addFacing(b, d, c);
            }
        }
    }
}

void MeshDraft::addFlange(const Sheet::Border& border, float depth, Dress dress) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    for (std::size_t index = 0; index < border.m_points.size(); ++index) {
        ShapeVertex vertex = vertexOf(border.m_points[index], dress);
        const Vec3 inwards = -vertex.m_normal;
        vertex.m_normal = border.m_outward[index];
        vertex.m_shade *= LIP_SHADE;
        m_mesh.m_vertices.push_back(vertex);
        vertex.m_position += inwards * depth;
        vertex.m_shade *= GAP_SHADE / LIP_SHADE;
        m_mesh.m_vertices.push_back(vertex);
    }
    for (std::uint32_t index = 0; index + 1 < border.m_points.size(); ++index) {
        const std::uint32_t a = base + 2 * index;
        addFacing(a, a + 1, a + 2);
        addFacing(a + 1, a + 3, a + 2);
    }
}

void MeshDraft::addRebate(const Sheet::Border& border, float depth, float lip, Dress dress) {
    addFlange(border, depth, dress);
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    for (std::size_t index = 0; index < border.m_points.size(); ++index) {
        ShapeVertex vertex = vertexOf(border.m_points[index], dress);
        vertex.m_position -= vertex.m_normal * depth;
        vertex.m_shade *= GAP_SHADE;
        m_mesh.m_vertices.push_back(vertex);
        vertex.m_position += border.m_outward[index] * lip;
        vertex.m_shade *= REBATE_SHADE / GAP_SHADE;
        m_mesh.m_vertices.push_back(vertex);
    }
    for (std::uint32_t index = 0; index + 1 < border.m_points.size(); ++index) {
        const std::uint32_t a = base + 2 * index;
        addFacing(a, a + 1, a + 2);
        addFacing(a + 1, a + 3, a + 2);
    }
}

void MeshDraft::addStrip(
    std::span<const Vec3> first,
    std::span<const Vec3> second,
    const Vec3& facing,
    Dress dress,
    float shade) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    const auto across = [&](std::size_t at, std::size_t rung) {
        const std::size_t before = at == 0 ? 0 : at - 1;
        const std::size_t after = at + 1 < first.size() ? at + 1 : at;
        return cross(first[after] - first[before], second[rung] - first[rung]);
    };
    for (std::size_t index = 0; index < first.size(); ++index) {
        Vec3 normal = across(index, index);
        for (std::size_t away = 1; dot(normal, normal) < LEAST_AREA * LEAST_AREA && away < first.size(); ++away) {
            normal = across(index, index >= away ? index - away : std::min(index + away, first.size() - 1));
        }
        normal = normalize(dot(normal, facing) < 0.0f ? -normal : normal);
        m_mesh.m_vertices.push_back({first[index], normal, {}, dress.m_finish, dress.m_pattern, shade, dress.m_colour});
        m_mesh.m_vertices.push_back(
            {second[index], normal, {}, dress.m_finish, dress.m_pattern, shade, dress.m_colour});
    }
    for (std::uint32_t index = 0; index + 1 < first.size(); ++index) {
        const std::uint32_t a = base + 2 * index;
        addFacing(a, a + 1, a + 2);
        addFacing(a + 1, a + 3, a + 2);
    }
}

void MeshDraft::addBox(
    const Vec3& middle,
    const Vec3& half,
    float rounding,
    std::size_t steps,
    Dress dress,
    const Quat& turn,
    float shade) {
    const float radius = steps > 0 ? std::min({rounding, half.x, half.y, half.z}) : 0.0f;
    const Vec3 core{half.x - radius, half.y - radius, half.z - radius};
    std::vector<float> stops{-1.0f, 1.0f};
    if (radius > 0.0f) {
        stops.clear();
        for (std::size_t index = 0; index <= steps; ++index) {
            const float angle = 0.125f * TURN * (1.0f - static_cast<float>(index) / static_cast<float>(steps));
            stops.push_back(-1.0f - std::tan(angle));
        }
        for (std::size_t index = stops.size(); index-- > 0;) {
            stops.push_back(-stops[index]);
        }
    }
    const std::array<std::array<Vec3, 3>, 6> faces{{
        {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}},
        {{{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}},
        {{{0, 1, 0}, {0, 0, 1}, {1, 0, 0}}},
        {{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}},
        {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}}},
        {{{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}},
    }};
    const auto corner = [](float stop) { return std::clamp(stop, -1.0f, 1.0f); };
    for (const std::array<Vec3, 3>& face : faces) {
        const auto surface = [&](float across, float up) {
            const Vec3 inner = (face[0] + face[1] * corner(across) + face[2] * corner(up)) * core;
            const Vec3 out = face[0] + face[1] * (across - corner(across)) + face[2] * (up - corner(up));
            const Vec3 normal = normalize(out);
            return SheetPoint{
                middle + rotate(turn, inner + normal * radius),
                rotate(turn, normal),
                {0.5f * (corner(across) + 1.0f), 0.5f * (corner(up) + 1.0f)},
                shade};
        };
        add(Sheet{stops, stops, surface}, dress);
    }
}

void MeshDraft::addTube(std::span<const Vec3> path, float radius, std::size_t sides, Dress dress, float shade) {
    addTube(path, std::vector<float>(path.size(), radius), sides, dress, shade);
}

void MeshDraft::addTube(
    std::span<const Vec3> path,
    std::span<const float> radii,
    std::size_t sides,
    Dress dress,
    float shade) {
    if (path.size() < 2) {
        return;
    }
    const std::size_t end = path.size() - 1;
    const bool isClosed = length(path.front() - path.back()) < CLOSED;
    std::vector<Vec3> ways;
    for (std::size_t index = 0; index < path.size(); ++index) {
        const std::size_t before = index > 0 ? index - 1 : isClosed ? end - 1 : 0;
        const std::size_t after = index < end ? index + 1 : isClosed ? 1 : end;
        ways.push_back(normalize(path[after] - path[before]));
    }
    std::vector<Vec3> beside{besides(ways.front())};
    for (std::size_t index = 1; index < path.size(); ++index) {
        const Vec3 last = beside.back();
        beside.push_back(normalize(last - ways[index] * dot(last, ways[index])));
    }
    const auto angles = evenly(0.0f, TURN, sides);
    const auto stations = evenly(0.0f, static_cast<float>(path.size() - 1), path.size() - 1);
    const auto surface = [&](float angle, float station) {
        const auto index = static_cast<std::size_t>(std::lround(station));
        const Vec3 out = beside[index] * std::cos(angle) + cross(ways[index], beside[index]) * std::sin(angle);
        const std::size_t before = index > 0 ? index - 1 : 0;
        const std::size_t after = std::min(index + 1, end);
        const float slope = (radii[after] - radii[before]) / length(path[after] - path[before]);
        return SheetPoint{path[index] + out * radii[index], normalize(out - ways[index] * slope), {}, shade};
    };
    add(Sheet{angles, stations, surface}, dress);
    if (isClosed) {
        return;
    }
    for (const std::size_t last : {std::size_t{0}, end}) {
        const Vec3 out = last == 0 ? -ways[last] : ways[last];
        const auto cap = [&](float angle, float share) {
            const Vec3 side = beside[last] * std::cos(angle) + cross(ways[last], beside[last]) * std::sin(angle);
            return SheetPoint{path[last] + side * (radii[last] * share), out, {}, shade};
        };
        add(Sheet{angles, std::array{0.0f, 1.0f}, cap}, dress);
    }
}

void MeshDraft::addLathe(
    const Vec3& origin,
    const Vec3& axis,
    std::span<const LathePoint> outline,
    std::size_t segments,
    Dress dress) {
    for (std::size_t index = 0; index + 1 < outline.size(); ++index) {
        addSmoothLathe(origin, axis, outline.subspan(index, 2), segments, dress);
    }
}

void MeshDraft::addSmoothLathe(
    const Vec3& origin,
    const Vec3& axis,
    std::span<const LathePoint> outline,
    std::size_t segments,
    Dress dress) {
    const Vec3 up = besides(axis);
    const Vec3 side = cross(axis, up);
    const auto wayOut = [&](std::size_t index) {
        const LathePoint& before = outline[index == 0 ? 0 : index - 1];
        const LathePoint& after = outline[index + 1 < outline.size() ? index + 1 : index];
        const float along = after.m_along - before.m_along;
        const float outwards = after.m_radius - before.m_radius;
        const float size = std::max(std::sqrt(along * along + outwards * outwards), LEAST_LENGTH);
        return std::array{along / size, -outwards / size};
    };
    const auto surface = [&](float angle, float station) {
        const auto index = static_cast<std::size_t>(std::lround(station));
        const LathePoint& point = outline[index];
        const auto [outwards, along] = wayOut(index);
        const Vec3 out = up * std::cos(angle) + side * std::sin(angle);
        return SheetPoint{
            origin + axis * point.m_along + out * point.m_radius,
            out * outwards + axis * along,
            {angle / TURN, point.m_radius},
            point.m_shade};
    };
    const auto stations = evenly(0.0f, static_cast<float>(outline.size() - 1), outline.size() - 1);
    add(Sheet{evenly(0.0f, TURN, segments), stations, surface}, dress);
}

void MeshDraft::addTriangle(const ShapeVertex& a, const ShapeVertex& b, const ShapeVertex& c) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    m_mesh.m_vertices.insert(m_mesh.m_vertices.end(), {a, b, c});
    addFacing(base, base + 1, base + 2);
}

void MeshDraft::addMesh(const ShapeMesh& mesh) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    m_mesh.m_vertices.insert(m_mesh.m_vertices.end(), mesh.m_vertices.begin(), mesh.m_vertices.end());
    for (std::size_t index = 0; index + 2 < mesh.m_indices.size(); index += 3) {
        addFacing(base + mesh.m_indices[index], base + mesh.m_indices[index + 1], base + mesh.m_indices[index + 2]);
    }
}

void MeshDraft::append(const MeshDraft& other) {
    appendPlaced(other, {}, {});
}

void MeshDraft::appendMirrored(const MeshDraft& other) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    for (ShapeVertex vertex : other.m_mesh.m_vertices) {
        vertex.m_position.x = -vertex.m_position.x;
        vertex.m_normal.x = -vertex.m_normal.x;
        m_mesh.m_vertices.push_back(vertex);
    }
    const std::vector<std::uint32_t>& indices = other.m_mesh.m_indices;
    for (std::size_t index = 0; index + 2 < indices.size(); index += 3) {
        m_mesh.m_indices.insert(
            m_mesh.m_indices.end(), {base + indices[index], base + indices[index + 2], base + indices[index + 1]});
    }
}

void MeshDraft::appendPlaced(const MeshDraft& other, const Quat& turn, const Vec3& move) {
    const auto base = static_cast<std::uint32_t>(m_mesh.m_vertices.size());
    for (ShapeVertex vertex : other.m_mesh.m_vertices) {
        vertex.m_position = rotate(turn, vertex.m_position) + move;
        vertex.m_normal = rotate(turn, vertex.m_normal);
        m_mesh.m_vertices.push_back(vertex);
    }
    for (const std::uint32_t index : other.m_mesh.m_indices) {
        m_mesh.m_indices.push_back(base + index);
    }
}

void MeshDraft::place(const Quat& turn, const Vec3& move) {
    for (ShapeVertex& vertex : m_mesh.m_vertices) {
        vertex.m_position = rotate(turn, vertex.m_position) + move;
        vertex.m_normal = rotate(turn, vertex.m_normal);
    }
}

const ShapeMesh& MeshDraft::mesh() const noexcept {
    return m_mesh;
}

void MeshDraft::split(float longest) {
    while (splitOnce(longest)) {
    }
}

bool MeshDraft::splitOnce(float longest) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> middles;
    std::vector<std::uint32_t> indices;
    indices.reserve(m_mesh.m_indices.size());
    const auto middleOf = [&](std::uint32_t from, std::uint32_t to) {
        const auto [found, isNew] =
            middles.try_emplace(std::minmax({from, to}), static_cast<std::uint32_t>(m_mesh.m_vertices.size()));
        if (isNew) {
            const ShapeVertex& start = m_mesh.m_vertices[from];
            const ShapeVertex& end = m_mesh.m_vertices[to];
            ShapeVertex middle = start;
            middle.m_position = lerp(start.m_position, end.m_position, 0.5f);
            const Vec3 normal = start.m_normal + end.m_normal;
            middle.m_normal = length(normal) > LEAST_LENGTH ? normalize(normal) : start.m_normal;
            middle.m_place = (start.m_place + end.m_place) * 0.5f;
            middle.m_shade = 0.5f * (start.m_shade + end.m_shade);
            m_mesh.m_vertices.push_back(middle);
        }
        return found->second;
    };
    for (std::size_t first = 0; first < m_mesh.m_indices.size(); first += 3) {
        const std::array corners{m_mesh.m_indices[first], m_mesh.m_indices[first + 1], m_mesh.m_indices[first + 2]};
        std::array<bool, 3> isLong{};
        for (std::size_t side = 0; side < 3; ++side) {
            const Vec3 edge =
                m_mesh.m_vertices[corners[(side + 1) % 3]].m_position - m_mesh.m_vertices[corners[side]].m_position;
            isLong[side] = lengthSquared(edge) > longest * longest;
        }
        const auto count = std::ranges::count(isLong, true);
        if (count == 0) {
            indices.insert(indices.end(), corners.begin(), corners.end());
            continue;
        }
        const auto start = static_cast<std::size_t>(std::ranges::find(isLong, count != 2) - isLong.begin());
        const std::uint32_t a = corners[start];
        const std::uint32_t b = corners[(start + 1) % 3];
        const std::uint32_t c = corners[(start + 2) % 3];
        if (count == 1) {
            const std::uint32_t ab = middleOf(a, b);
            indices.insert(indices.end(), {a, ab, c, ab, b, c});
        } else if (count == 2) {
            const std::uint32_t bc = middleOf(b, c);
            const std::uint32_t ca = middleOf(c, a);
            indices.insert(indices.end(), {a, b, bc, a, bc, ca, ca, bc, c});
        } else {
            const std::uint32_t ab = middleOf(a, b);
            const std::uint32_t bc = middleOf(b, c);
            const std::uint32_t ca = middleOf(c, a);
            indices.insert(indices.end(), {a, ab, ca, ab, b, bc, ca, bc, c, ab, bc, ca});
        }
    }
    m_mesh.m_indices = std::move(indices);
    return !middles.empty();
}

ShapeMesh MeshDraft::take() noexcept {
    return std::exchange(m_mesh, {});
}

}  // namespace MakersDozen::Vehicles
