#pragma once

#include <optional>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"

namespace MakersDozen::Roaming {

/// Something in the way of a character that is too high to step onto. Lengths are in metres, heights over the floor of
/// the character.
struct ObstacleAhead {
    /// How far its front is from the character, and how far it reaches from there along the way.
    float m_distance = 0.0f;
    float m_depth = 0.0f;
    /// How high it is, at its front and at the highest.
    float m_height = 0.0f;
    float m_highest = 0.0f;
    /// How high the floor is behind it.
    float m_behind = 0.0f;
    /// The way straight at its front, a level unit vector. Where the front is narrower than the way or more askew than
    /// `ObstacleSearch::m_askew`, it is the way that was looked along.
    Junk::Core::Vec3 m_straight{0.0f, 0.0f, 1.0f};
};

/// Where to look for an obstacle.
struct ObstacleSearch {
    /// The highest step that is no obstacle, and the highest place that is looked for.
    float m_step = 0.35f;
    float m_highest = 2.6f;
    /// How far ahead the front of an obstacle is looked for, and how deep it is followed.
    float m_farthest = 3.0f;
    float m_deepest = 3.0f;
    /// How wide the way is that has to be free.
    float m_width = 0.4f;
    /// How much the front of an obstacle may be askew for the way straight at it to be found, as the tangent of the
    /// angle.
    float m_askew = 1.2f;
};

/// The first obstacle on the way from `feet` along `way`, a level unit vector, or none.
[[nodiscard]] std::optional<ObstacleAhead> findObstacle(
    const PhysicsFloor& floor,
    const Junk::Core::Vec3& feet,
    const Junk::Core::Vec3& way,
    const ObstacleSearch& search = {});

}  // namespace MakersDozen::Roaming
