#pragma once

#include <optional>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/Shape.h"
#include "MakersDozen/Driving/Course.h"

namespace MakersDozen::Driving {

/// A corner of a triangle.
struct ObstacleCorner {
    Junk::Core::Vec3 m_position{};
    Junk::Core::Vec3 m_normal{};
};

/// The triangles of an obstacle that have one colour: three corners each, anticlockwise from outside.
struct ObstaclePiece {
    std::vector<ObstacleCorner> m_corners{};
    /// Linear.
    Junk::Core::Vec3 m_colour{};
    float m_roughness = 0.8f;
};

/// What an obstacle looks like, with its origin where it stands on the road.
[[nodiscard]] std::vector<ObstaclePiece> piecesOf(ObstacleKind kind);

/// What of an obstacle collides, or `std::nullopt` when the physics cannot build it.
[[nodiscard]] std::optional<Junk::Physics::Shape> collisionOf(ObstacleKind kind);

/// What an obstacle weighs in kilograms; 0 for one that does not move.
[[nodiscard]] float weightOf(ObstacleKind kind) noexcept;

/// How much of the height of an obstacle that moves is under water where it floats.
[[nodiscard]] float draughtOf(ObstacleKind kind) noexcept;

}  // namespace MakersDozen::Driving
