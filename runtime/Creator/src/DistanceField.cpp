#include "MakersDozen/Creator/DistanceField.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace MakersDozen::Creator {

namespace {

constexpr std::uint32_t NONE = 0xFFFFFFFF;
/// How many cells from the surface the normal of its nearest point says exactly how far away it is.
constexpr float NEAR_CELLS = 1.5f;

using Junk::Core::Vec3;

struct Step {
    int m_x = 0;
    int m_y = 0;
    int m_z = 0;
};

constexpr std::array<Step, 13> BEFORE{{
    {-1, 0, 0},
    {0, -1, 0},
    {0, 0, -1},
    {-1, -1, 0},
    {1, -1, 0},
    {-1, 0, -1},
    {1, 0, -1},
    {0, -1, -1},
    {0, 1, -1},
    {-1, -1, -1},
    {1, -1, -1},
    {-1, 1, -1},
    {1, 1, -1},
}};

}  // namespace

std::size_t GridBox::count() const noexcept {
    return static_cast<std::size_t>(m_size[0]) * static_cast<std::size_t>(m_size[1]) *
           static_cast<std::size_t>(m_size[2]);
}

std::size_t GridBox::index(int x, int y, int z) const noexcept {
    return (static_cast<std::size_t>(z) * static_cast<std::size_t>(m_size[1]) + static_cast<std::size_t>(y)) *
               static_cast<std::size_t>(m_size[0]) +
           static_cast<std::size_t>(x);
}

DistanceField::DistanceField(
    std::span<const Vec3> positions,
    std::span<const Vec3> normals,
    const std::vector<bool>& kept,
    const Vec3& least,
    const Vec3& most,
    float spacing) :
        m_box{.m_least = least, .m_spacing = spacing} {
    const Vec3 size = most - least;
    m_box.m_size = {
        static_cast<int>(std::ceil(size.x / spacing)) + 1,
        static_cast<int>(std::ceil(size.y / spacing)) + 1,
        static_cast<int>(std::ceil(size.z / spacing)) + 1};
    const std::size_t count = m_box.count();
    std::vector<std::uint32_t> nearest(count, NONE);
    std::vector<float> squares(count, FAR_AWAY * FAR_AWAY);
    const auto offer = [&](std::size_t cell, const Vec3& centre, std::uint32_t vertex) {
        const Vec3 apart = centre - positions[vertex];
        const float square = dot(apart, apart);
        if (square < squares[cell]) {
            squares[cell] = square;
            nearest[cell] = vertex;
        }
    };
    const auto centreOf = [&](int x, int y, int z) {
        return m_box.m_least + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * spacing;
    };
    for (std::uint32_t vertex = 0; vertex < positions.size(); ++vertex) {
        const Vec3 place = (positions[vertex] - m_box.m_least) * (1.0f / spacing);
        const int x = static_cast<int>(std::lround(place.x));
        const int y = static_cast<int>(std::lround(place.y));
        const int z = static_cast<int>(std::lround(place.z));
        const bool inside =
            x >= 0 && y >= 0 && z >= 0 && x < m_box.m_size[0] && y < m_box.m_size[1] && z < m_box.m_size[2];
        if (kept[vertex] && inside) {
            offer(m_box.index(x, y, z), centreOf(x, y, z), vertex);
        }
    }
    const std::ptrdiff_t row = m_box.m_size[0];
    const std::ptrdiff_t slice = row * m_box.m_size[1];
    const auto visit = [&](int x, int y, int z, int sign) {
        const std::size_t cell = m_box.index(x, y, z);
        const Vec3 centre = centreOf(x, y, z);
        const bool atEdge = x == 0 || y == 0 || z == 0 || x + 1 == m_box.m_size[0] || y + 1 == m_box.m_size[1] ||
                            z + 1 == m_box.m_size[2];
        for (const Step& step : BEFORE) {
            const int nx = x + step.m_x * sign;
            const int ny = y + step.m_y * sign;
            const int nz = z + step.m_z * sign;
            if (atEdge && (nx < 0 || ny < 0 || nz < 0 || nx >= m_box.m_size[0] || ny >= m_box.m_size[1] ||
                           nz >= m_box.m_size[2])) {
                continue;
            }
            const std::ptrdiff_t apart = (step.m_z * slice + step.m_y * row + step.m_x) * sign;
            const std::uint32_t vertex = nearest[static_cast<std::size_t>(static_cast<std::ptrdiff_t>(cell) + apart)];
            if (vertex != NONE && vertex != nearest[cell]) {
                offer(cell, centre, vertex);
            }
        }
    };
    for (int z = 0; z < m_box.m_size[2]; ++z) {
        for (int y = 0; y < m_box.m_size[1]; ++y) {
            for (int x = 0; x < m_box.m_size[0]; ++x) {
                visit(x, y, z, 1);
            }
        }
    }
    for (int z = m_box.m_size[2] - 1; z >= 0; --z) {
        for (int y = m_box.m_size[1] - 1; y >= 0; --y) {
            for (int x = m_box.m_size[0] - 1; x >= 0; --x) {
                visit(x, y, z, -1);
            }
        }
    }
    m_distances.assign(count, FAR_AWAY);
    for (int z = 0; z < m_box.m_size[2]; ++z) {
        for (int y = 0; y < m_box.m_size[1]; ++y) {
            for (int x = 0; x < m_box.m_size[0]; ++x) {
                const std::size_t cell = m_box.index(x, y, z);
                if (nearest[cell] == NONE) {
                    continue;
                }
                const float apart = std::sqrt(squares[cell]);
                const float height = dot(centreOf(x, y, z) - positions[nearest[cell]], normals[nearest[cell]]);
                const float close = std::clamp(apart / (spacing * NEAR_CELLS), 0.0f, 1.0f);
                m_distances[cell] = height + (std::copysign(apart, height) - height) * close;
            }
        }
    }
    settleSides();
}

void DistanceField::settleSides() {
    const float least = m_box.m_spacing * NEAR_CELLS;
    const std::ptrdiff_t row = m_box.m_size[0];
    const std::ptrdiff_t slice = row * m_box.m_size[1];
    const std::array<std::ptrdiff_t, 6> beside{-1, 1, -row, row, -slice, slice};
    const auto isClear = [&](std::size_t cell) {
        return std::abs(m_distances[cell]) > least && m_distances[cell] < FAR_AWAY;
    };
    std::vector<bool> isDone(m_distances.size());
    for (std::size_t first = 0; first < m_distances.size(); ++first) {
        if (isDone[first] || !isClear(first)) {
            continue;
        }
        std::vector<std::size_t> room{first};
        std::ptrdiff_t outside = 0;
        isDone[first] = true;
        for (std::size_t at = 0; at < room.size(); ++at) {
            const auto cell = static_cast<std::ptrdiff_t>(room[at]);
            outside += m_distances[room[at]] > 0.0f ? 1 : -1;
            for (const std::ptrdiff_t apart : beside) {
                const std::ptrdiff_t next = cell + apart;
                const bool isBeside = next >= 0 && next < static_cast<std::ptrdiff_t>(m_distances.size()) &&
                                      (std::abs(apart) != 1 || next / row == cell / row) &&
                                      (std::abs(apart) != row || next / slice == cell / slice);
                if (isBeside && !isDone[static_cast<std::size_t>(next)] && isClear(static_cast<std::size_t>(next))) {
                    isDone[static_cast<std::size_t>(next)] = true;
                    room.push_back(static_cast<std::size_t>(next));
                }
            }
        }
        for (const std::size_t cell : room) {
            m_distances[cell] = std::copysign(m_distances[cell], outside > 0 ? 1.0f : -1.0f);
        }
    }
}

DistanceField::DistanceField(const GridBox& box, std::vector<float> distances) :
        m_box(box), m_distances(std::move(distances)) {
    m_distances.resize(box.count(), FAR_AWAY);
}

const GridBox& DistanceField::box() const noexcept {
    return m_box;
}

std::span<const float> DistanceField::distances() const noexcept {
    return m_distances;
}

SurfaceDistance DistanceField::at(const Vec3& point) const {
    const Vec3 place = (point - m_box.m_least) * (1.0f / m_box.m_spacing);
    const bool held =
        place.x >= 0.0f && place.y >= 0.0f && place.z >= 0.0f && place.x < static_cast<float>(m_box.m_size[0] - 1) &&
        place.y < static_cast<float>(m_box.m_size[1] - 1) && place.z < static_cast<float>(m_box.m_size[2] - 1);
    if (!held) {
        return {.m_distance = FAR_AWAY, .m_outward = Vec3{0.0f, 1.0f, 0.0f}};
    }
    const int x = static_cast<int>(place.x);
    const int y = static_cast<int>(place.y);
    const int z = static_cast<int>(place.z);
    const float fx = place.x - static_cast<float>(x);
    const float fy = place.y - static_cast<float>(y);
    const float fz = place.z - static_cast<float>(z);
    const auto row = static_cast<std::size_t>(m_box.m_size[0]);
    const std::size_t slice = row * static_cast<std::size_t>(m_box.m_size[1]);
    const std::span<const float> here = std::span(m_distances).subspan(m_box.index(x, y, z), slice + row + 2);
    const std::array<float, 8> corner{
        here[0],
        here[1],
        here[row],
        here[row + 1],
        here[slice],
        here[slice + 1],
        here[slice + row],
        here[slice + row + 1]};
    const auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
    const float x00 = mix(corner[0], corner[1], fx);
    const float x10 = mix(corner[2], corner[3], fx);
    const float x01 = mix(corner[4], corner[5], fx);
    const float x11 = mix(corner[6], corner[7], fx);
    const Vec3 slope{
        mix(mix(corner[1] - corner[0], corner[3] - corner[2], fy),
            mix(corner[5] - corner[4], corner[7] - corner[6], fy),
            fz),
        mix(x10 - x00, x11 - x01, fz),
        mix(x01 - x00, x11 - x10, fy)};
    return {
        .m_distance = mix(mix(x00, x10, fy), mix(x01, x11, fy), fz),
        .m_outward = dot(slope, slope) > 0.0f ? normalize(slope) : Vec3{0.0f, 1.0f, 0.0f}};
}

}  // namespace MakersDozen::Creator
