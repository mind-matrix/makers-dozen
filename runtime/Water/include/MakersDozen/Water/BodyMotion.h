#pragma once

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"

namespace MakersDozen::Water {

/// How a body moves at one moment.
struct BodyMotion {
    Junk::Core::Transform m_place{};
    /// Its centre of mass, in the world.
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_velocity{};
    Junk::Core::Vec3 m_spin{};

    /// The motion of `body`; at rest for one that `world` does not have.
    [[nodiscard]] static BodyMotion of(const Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId body);

    /// Where what is at `local` in the space of the body is in the world.
    [[nodiscard]] Junk::Core::Vec3 at(const Junk::Core::Vec3& local) const noexcept;
    /// The way that `local` points in the world.
    [[nodiscard]] Junk::Core::Vec3 along(const Junk::Core::Vec3& local) const noexcept;
    /// How fast the body moves at `point` in the world.
    [[nodiscard]] Junk::Core::Vec3 velocityAt(const Junk::Core::Vec3& point) const noexcept;
};

}  // namespace MakersDozen::Water
