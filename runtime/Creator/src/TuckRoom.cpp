#include "MakersDozen/Creator/TuckRoom.h"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How far inside of the garment what is tucked in stays, and the least that is left of its distance to the skin, in
/// metres.
constexpr float MARGIN = 0.0025f;
constexpr float LEAST = 0.0012f;
/// How fast the room widens beyond the edges, in metres for each metre along the skin.
constexpr float WIDENS = 0.7f;
/// Cloth further from the skin than this hangs over the garment rather than in it, in metres.
constexpr float FURTHEST = 0.09f;
/// How often the way that each point is drawn in is evened out with those around it.
constexpr int EVENING_PASSES = 4;
constexpr std::size_t CORNERS = 3;
constexpr float NOWHERE = std::numeric_limits<float>::infinity();

/// Evens `moves` out along the triangles `corners`.
void even(std::vector<Vec3>& moves, std::span<const std::uint32_t> corners) {
    std::vector<Vec3> sums = moves;
    std::vector<float> counts(moves.size(), 1.0f);
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        const std::size_t first = corner - corner % CORNERS;
        const std::uint32_t next = corners[first + (corner + 1) % CORNERS];
        sums[corners[corner]] = sums[corners[corner]] + moves[next];
        sums[next] = sums[next] + moves[corners[corner]];
        counts[corners[corner]] += 1.0f;
        counts[next] += 1.0f;
    }
    for (std::size_t point = 0; point < moves.size(); ++point) {
        moves[point] = sums[point] * (1.0f / counts[point]);
    }
}

}  // namespace

TuckRoom::TuckRoom(
    const SurfaceShape& skin,
    const SurfaceRings& rings,
    std::span<const ClothLayers::Footing> footings) :
        m_skin(skin.m_positions), m_normals(skin.m_normals), m_most(skin.m_positions.size(), NOWHERE) {
    using Reached = std::pair<float, std::size_t>;
    std::priority_queue<Reached, std::vector<Reached>, std::greater<>> reached;
    for (const ClothLayers::Footing& footing : footings) {
        if (footing.m_point.has_value() && footing.m_height < m_most[*footing.m_point]) {
            m_most[*footing.m_point] = footing.m_height;
            reached.emplace(footing.m_height, *footing.m_point);
        }
    }
    while (!reached.empty()) {
        const auto [room, point] = reached.top();
        reached.pop();
        if (room > m_most[point]) {
            continue;
        }
        for (const std::uint32_t next : rings.neighbours(point)) {
            const float further = room + length(m_skin[next] - m_skin[point]) * WIDENS;
            if (further < m_most[next] && further < FURTHEST) {
                m_most[next] = further;
                reached.emplace(further, next);
            }
        }
    }
}

float TuckRoom::most(std::size_t point) const {
    return std::max(m_most[point] - MARGIN, LEAST);
}

void TuckRoom::tuck(SurfaceShape& cloth, std::span<const std::uint32_t> corners, std::span<const std::size_t> below)
    const {
    const auto moveOf = [&](std::size_t point) {
        const std::size_t skin = below[point];
        if (skin == NO_SKIN) {
            return Vec3{};
        }
        const float height = dot(cloth.m_positions[point] - m_skin[skin], m_normals[skin]);
        const float room = most(skin);
        return height > room && height < FURTHEST ? m_normals[skin] * (room - height) : Vec3{};
    };
    std::vector<Vec3> moves(cloth.m_positions.size());
    for (std::size_t point = 0; point < moves.size(); ++point) {
        moves[point] = moveOf(point);
    }
    if (std::ranges::all_of(moves, [](const Vec3& move) { return dot(move, move) == 0.0f; })) {
        return;
    }
    for (int pass = 0; pass < EVENING_PASSES; ++pass) {
        even(moves, corners);
    }
    for (std::size_t point = 0; point < moves.size(); ++point) {
        cloth.m_positions[point] = cloth.m_positions[point] + moves[point];
        cloth.m_positions[point] = cloth.m_positions[point] + moveOf(point);
    }
}

}  // namespace MakersDozen::Creator
