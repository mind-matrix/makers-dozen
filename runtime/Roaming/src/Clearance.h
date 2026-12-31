#pragma once

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"

namespace MakersDozen::Roaming {

/// Finds out whether a character fits through a physics world on foot, from a step over its soles up to its height.
class Clearance {
public:
    /// `world` has to outlive this. The character is `radius` wide to each side and `height` tall and goes up steps of
    /// `step`, all in metres.
    Clearance(const Junk::Physics::PhysicsWorld& world, float radius, float height, float step);

    /// Bodies that `filter` leaves out are in nobody's way.
    void setFilter(const Junk::Physics::QueryFilter& filter) noexcept;

    /// Whether there is room to stand at `feet`.
    [[nodiscard]] bool isAt(const Junk::Core::Vec3& feet) const;
    /// Whether nothing is in the way straight from `from` to `to`.
    [[nodiscard]] bool isBetween(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to) const;

private:
    const Junk::Physics::PhysicsWorld& m_world;
    Junk::Physics::QueryFilter m_filter{};
    Junk::Physics::Shape m_shape;
    /// How far the middle of the shape is over the soles.
    float m_middle = 0.0f;
};

}  // namespace MakersDozen::Roaming
