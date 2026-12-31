#include "MakersDozen/Roaming/Approach.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>

#include "Junk/Core/Vec2.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Animation::Standing;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr float FULL_TURN = 2.0f * std::numbers::pi_v<float>;
/// How far the character stays from the corners of what it goes around, and from its sides, in metres.
constexpr float KEEPS_FROM_CORNERS = 0.45f;
constexpr float KEEPS_FROM_SIDES = 0.30f;
constexpr float TOUCHES = 0.01f;
/// From how far away it turns to where it has to face, and slows down, in metres.
constexpr float TURNS_FROM = 0.7f;
constexpr float SLOWS_FROM = 0.8f;
constexpr float SLOWEST = 0.22f;
/// What counts as there: within these metres and radians, and slower than these metres a second.
constexpr float NEAR_ENOUGH = 0.07f;
constexpr float TURNED_ENOUGH = 0.12f;
constexpr float STILL_ENOUGH = 0.25f;

/// `place` as `footprint` sees it, along its x and z axis.
Vec2 seenFrom(const Footprint& footprint, const Vec3& place) {
    const Vec3 way = place - footprint.m_middle;
    const float sine = std::sin(footprint.m_heading);
    const float cosine = std::cos(footprint.m_heading);
    return {way.x * cosine - way.z * sine, way.x * sine + way.z * cosine};
}

Vec3 inWorld(const Footprint& footprint, const Vec2& place) {
    const float sine = std::sin(footprint.m_heading);
    const float cosine = std::cos(footprint.m_heading);
    return footprint.m_middle + Vec3{place.x * cosine + place.y * sine, 0.0f, place.y * cosine - place.x * sine};
}

/// How far `place` is from a rectangle of the half size `half` around the origin.
float distanceFrom(const Vec2& half, const Vec2& place) {
    return std::hypot(std::max(std::abs(place.x) - half.x, 0.0f), std::max(std::abs(place.y) - half.y, 0.0f));
}

/// Whether the line from `from` to `to` goes through a rectangle of the half size `half` around the origin.
bool crosses(const Vec2& half, const Vec2& from, const Vec2& to) {
    float enters = 0.0f;
    float leaves = 1.0f;
    for (const auto& [size, start, way] :
         {std::array{half.x, from.x, to.x - from.x}, std::array{half.y, from.y, to.y - from.y}}) {
        if (std::abs(way) < 1.0e-6f) {
            if (std::abs(start) >= size) {
                return false;
            }
            continue;
        }
        const auto [first, last] = std::minmax({(-size - start) / way, (size - start) / way});
        enters = std::max(enters, first);
        leaves = std::min(leaves, last);
    }
    return enters < leaves;
}

}  // namespace

Approach::Approach(const Standing& goal, const std::optional<Footprint>& around) : m_goal(goal), m_around(around) {
}

Vec3 Approach::next(const Vec3& from) const {
    if (!m_around.has_value()) {
        return m_goal.m_place;
    }
    constexpr std::size_t START = 0;
    constexpr std::size_t GOAL = 5;
    const Vec2 half{m_around->m_halfAcross, m_around->m_halfAlong};
    const Vec2 corner{half.x + KEEPS_FROM_CORNERS, half.y + KEEPS_FROM_CORNERS};
    const std::array<Vec2, 6> stops{
        seenFrom(*m_around, from),
        Vec2{corner.x, corner.y},
        Vec2{-corner.x, corner.y},
        Vec2{corner.x, -corner.y},
        Vec2{-corner.x, -corner.y},
        seenFrom(*m_around, m_goal.m_place)};
    const float free = std::min(distanceFrom(half, stops[START]), distanceFrom(half, stops[GOAL])) - TOUCHES;
    const float kept = std::clamp(free, 0.0f, KEEPS_FROM_SIDES);
    const Vec2 closed{half.x + kept, half.y + kept};

    std::array<float, stops.size()> far{};
    far.fill(std::numeric_limits<float>::max());
    far[GOAL] = 0.0f;
    std::array<std::size_t, stops.size()> onwards{};
    onwards.fill(GOAL);
    for (std::size_t round = 0; round < stops.size(); ++round) {
        for (std::size_t stop = 0; stop < stops.size(); ++stop) {
            for (std::size_t after = 0; after < stops.size(); ++after) {
                const float length =
                    far[after] + std::hypot(stops[after].x - stops[stop].x, stops[after].y - stops[stop].y);
                if (stop != after && length < far[stop] && !crosses(closed, stops[stop], stops[after])) {
                    far[stop] = length;
                    onwards[stop] = after;
                }
            }
        }
    }
    return onwards[START] == GOAL ? m_goal.m_place : inWorld(*m_around, stops[onwards[START]]);
}

RoamWish Approach::advance(const Standing& standing, const Vec3& velocity, float seconds) {
    m_passed += seconds;
    const Vec3 stop = next(standing.m_place);
    const Vec3 toGoal = m_goal.m_place - standing.m_place;
    const float left = std::hypot(toGoal.x, toGoal.z);
    const float turn = std::remainder(m_goal.m_heading - standing.m_heading, FULL_TURN);
    m_isThere =
        left < NEAR_ENOUGH && std::abs(turn) < TURNED_ENOUGH && std::hypot(velocity.x, velocity.z) < STILL_ENOUGH;

    RoamWish wish;
    const Vec3 way{stop.x - standing.m_place.x, 0.0f, stop.z - standing.m_place.z};
    const float far = length(way);
    if (left < TURNS_FROM) {
        wish.m_facing = m_goal.m_heading;
    }
    if (left > 0.5f * NEAR_ENOUGH && far > 0.0f) {
        wish.m_way = way * (std::clamp(left / SLOWS_FROM, SLOWEST, 1.0f) / far);
    }
    return wish;
}

const Standing& Approach::goal() const noexcept {
    return m_goal;
}

bool Approach::isThere() const noexcept {
    return m_isThere;
}

bool Approach::hasFailed() const noexcept {
    return m_passed > PATIENCE;
}

}  // namespace MakersDozen::Roaming
