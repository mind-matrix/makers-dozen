#include "MakersDozen/Roaming/ObstacleAhead.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Vec3;

/// How far apart the places are that are measured, in metres, and how closely the front of an obstacle is found.
constexpr float SPACING = 0.1f;
constexpr int HALVINGS = 4;
/// How far the top of an obstacle goes down before it ends.
constexpr float ENDS_BELOW = 0.3f;

}  // namespace

std::optional<ObstacleAhead>
findObstacle(const PhysicsFloor& floor, const Vec3& feet, const Vec3& way, const ObstacleSearch& search) {
    const Vec3 aside{way.z, 0.0f, -way.x};
    const auto heightAt = [&](float distance) {
        float highest = -search.m_highest;
        for (const float lane : {-0.5f, 0.0f, 0.5f}) {
            const Vec3 place = feet + way * distance + aside * (lane * search.m_width);
            const std::optional<Creator::FloorSpot> spot = floor.find(place, search.m_highest);
            highest = std::max(highest, spot.has_value() ? spot->m_height - feet.y : highest);
        }
        return highest;
    };

    float front = 0.0f;
    float before = 0.0f;
    float height = 0.0f;
    while (height - before <= search.m_step) {
        front += SPACING;
        if (front > search.m_farthest) {
            return std::nullopt;
        }
        before = height;
        height = heightAt(front);
    }
    float nearest = front - SPACING;
    for (int halving = 0; halving < HALVINGS; ++halving) {
        const float middle = 0.5f * (nearest + front);
        (heightAt(middle) - before > search.m_step ? front : nearest) = middle;
    }

    ObstacleAhead found{.m_distance = front, .m_height = heightAt(front + 0.5f * SPACING)};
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
