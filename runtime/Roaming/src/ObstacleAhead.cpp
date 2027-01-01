#include "MakersDozen/Roaming/ObstacleAhead.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Vec3;

/// How far apart the places are that are measured, in metres, which even a narrow bar is not between, and how closely
/// the front of an obstacle is found.
constexpr float SPACING = 0.04f;
constexpr int HALVINGS = 3;
/// Over how many of these places the front of an obstacle may rise.
constexpr std::size_t RISES_OVER = 2;
/// How far the top of an obstacle goes down before it ends.
constexpr float ENDS_BELOW = 0.3f;

}  // namespace

std::optional<ObstacleAhead>
findObstacle(const PhysicsFloor& floor, const Vec3& feet, const Vec3& way, const ObstacleSearch& search) {
    const Vec3 aside{way.z, 0.0f, -way.x};
    const auto heightIn = [&](float lane, float distance) {
        const Vec3 place = feet + way * distance + aside * (lane * search.m_width);
        const std::optional<Creator::FloorSpot> spot = floor.find(place, search.m_highest);
        return spot.has_value() ? spot->m_height - feet.y : -search.m_highest;
    };
    const auto heightAt = [&](float distance) {
        return std::max({heightIn(-0.5f, distance), heightIn(0.0f, distance), heightIn(0.5f, distance)});
    };

    float front = 0.0f;
    std::array<float, RISES_OVER> passed{};
    float height = 0.0f;
    while (height - passed.back() <= search.m_step) {
        front += SPACING;
        if (front > search.m_farthest) {
            return std::nullopt;
        }
        std::shift_right(passed.begin(), passed.end(), 1);
        passed.front() = height;
        height = heightAt(front);
    }
    const float before = passed.back();
    float nearest = front - SPACING;
    for (int halving = 0; halving < HALVINGS; ++halving) {
        const float middle = 0.5f * (nearest + front);
        (heightAt(middle) - before > search.m_step ? front : nearest) = middle;
    }

    const auto frontIn = [&](float lane) -> std::optional<float> {
        float free = front - SPACING;
        float taken = free;
        while (heightIn(lane, taken) - before <= search.m_step) {
            free = taken;
            taken += SPACING;
            if (taken > front + search.m_askew * search.m_width + SPACING) {
                return std::nullopt;
            }
        }
        for (int halving = 0; halving < HALVINGS; ++halving) {
            const float middle = 0.5f * (free + taken);
            (heightIn(lane, middle) - before > search.m_step ? taken : free) = middle;
        }
        return taken;
    };

    ObstacleAhead found{.m_distance = front, .m_height = heightAt(front + 0.5f * SPACING), .m_straight = way};
    const std::optional<float> one = frontIn(-0.5f);
    const std::optional<float> other = frontIn(0.5f);
    if (one.has_value() && other.has_value() &&
        std::abs(other.value() - one.value()) < search.m_askew * search.m_width) {
        found.m_straight = normalize(way * search.m_width - aside * (other.value() - one.value()));
    }
    found.m_highest = found.m_height;
    float reached = front + SPACING;
    for (; reached < front + search.m_deepest; reached += SPACING) {
        const float here = heightAt(reached);
        if (here < found.m_height - ENDS_BELOW) {
            found.m_behind = here;
            found.m_depth = reached - front;
            return found;
        }
        found.m_highest = std::max(found.m_highest, here);
    }
    found.m_behind = found.m_height;
    found.m_depth = search.m_deepest;
    return found;
}

}  // namespace MakersDozen::Roaming
