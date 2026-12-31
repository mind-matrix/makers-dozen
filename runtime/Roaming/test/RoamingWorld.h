#pragma once

#include <memory>
#include <optional>
#include <stdexcept>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"

namespace MakersDozen::Roaming {

/// A physics world with level ground at height 0, for tests.
class RoamingWorld {
public:
    RoamingWorld() : m_world(Junk::Physics::PhysicsWorld::create()) {
        addBox({0.0f, -0.5f, 0.0f}, {60.0f, 0.5f, 60.0f});
    }

    /// Adds a box that does not move to `layer`, with `half` its size, turned `heading` to the left.
    void
    addBox(const Junk::Core::Vec3& middle, const Junk::Core::Vec3& half, float heading = 0.0f, std::uint8_t layer = 0) {
        const std::optional<Junk::Physics::Shape> shape = Junk::Physics::Shape::box(half);
        if (!m_world
                 ->createBody(
                     {.m_shape = shape.value(),
                      .m_motion = Junk::Physics::MotionType::STATIC,
                      .m_position = middle,
                      .m_rotation = Junk::Core::Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, heading),
                      .m_layer = layer})
                 .has_value()) {
            throw std::runtime_error("the box is not in the world");
        }
    }

    [[nodiscard]] Junk::Physics::PhysicsWorld& physics() const {
        return *m_world;
    }

private:
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
};

}  // namespace MakersDozen::Roaming
